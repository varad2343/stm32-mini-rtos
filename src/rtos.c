#include "rtos.h"

#define REG(a)    (*(volatile uint32_t *)(a))
#define SYST_CSR  REG(0xE000E010u)
#define SYST_RVR  REG(0xE000E014u)
#define SYST_CVR  REG(0xE000E018u)
#define SCB_ICSR  REG(0xE000ED04u)
#define SCB_SHPR3 REG(0xE000ED20u)
#define PENDSVSET (1u << 28)

typedef struct {
    uint32_t *sp;        /* must stay first: the assembly handlers rely on it */
    uint32_t  wake;      /* tick at which a delayed task becomes ready */
    sem_t    *waiting;   /* semaphore the task is blocked on */
    uint8_t   priority;
    uint8_t   delayed;
} tcb_t;

static tcb_t    tasks[MAX_TASKS];
static uint32_t stacks[MAX_TASKS][STACK_WORDS] __attribute__((aligned(8)));
static uint32_t task_count, running;
static volatile uint32_t ticks;
tcb_t *volatile os_current;

static inline uint32_t lock(void)
{
    uint32_t primask;
    __asm volatile ("mrs %0, primask\n cpsid i" : "=r" (primask) :: "memory");
    return primask;
}

static inline void unlock(uint32_t primask)
{
    __asm volatile ("msr primask, %0\n isb" :: "r" (primask) : "memory");
}

static void request_switch(void)
{
    SCB_ICSR = PENDSVSET;
    __asm volatile ("dsb\n isb" ::: "memory");
}

static void task_exit_trap(void) { for (;;) { } }

void os_task_create(void (*entry)(void), uint8_t priority)
{
    if (task_count >= MAX_TASKS) task_exit_trap();   /* configuration error: stop here */
    uint32_t *sp = &stacks[task_count][STACK_WORDS];
    /* frame the hardware pops on exception return */
    *--sp = 0x01000000u;                  /* xPSR: Thumb bit */
    *--sp = (uint32_t)entry;              /* PC */
    *--sp = (uint32_t)task_exit_trap;     /* LR */
    for (int i = 0; i < 5; i++) *--sp = 0;   /* R12, R3, R2, R1, R0 */
    for (int i = 0; i < 8; i++) *--sp = 0;   /* R4-R11, saved by software */
    tasks[task_count].sp = sp;
    tasks[task_count].priority = priority;
    task_count++;
}

static int is_ready(const tcb_t *t) { return !t->delayed && !t->waiting; }

/* Pick the highest-priority ready task, searching after the running one for round-robin. */
void os_schedule(void)
{
    uint32_t best = MAX_TASKS;
    for (uint32_t n = 1; n <= task_count; n++) {
        uint32_t i = (running + n) % task_count;
        if (is_ready(&tasks[i]) && (best == MAX_TASKS || tasks[i].priority > tasks[best].priority))
            best = i;
    }
    running = best;               /* the idle task is always ready, so best is valid */
    os_current = &tasks[best];
}

static void idle_task(void)
{
    for (;;) __asm volatile ("wfi");
}

void os_start(uint32_t cpu_hz)
{
    os_task_create(idle_task, 0);
    running = task_count - 1;
    os_schedule();
    SCB_SHPR3 = 0xC0C00000u;      /* PendSV and SysTick at the lowest priority */
    SYST_RVR = cpu_hz / 1000u - 1u;
    SYST_CVR = 0;
    __asm volatile ("cpsid i");
    SYST_CSR = 7u;
    __asm volatile ("cpsie i\n svc 0");
    for (;;) { }
}

void SysTick_Handler(void)
{
    ticks++;
    for (uint32_t i = 0; i < task_count; i++)
        if (tasks[i].delayed && (int32_t)(ticks - tasks[i].wake) >= 0) tasks[i].delayed = 0;
    request_switch();
}

uint32_t os_ticks(void) { return ticks; }

void os_delay(uint32_t ms)
{
    if (ms == 0) return;
    uint32_t key = lock();
    os_current->wake = ticks + ms;
    os_current->delayed = 1;
    request_switch();
    unlock(key);                  /* the switch happens here */
}

void sem_init(sem_t *s, int32_t count) { s->count = count; }

void sem_wait(sem_t *s)
{
    uint32_t key = lock();
    if (s->count > 0) {
        s->count--;
    } else {
        os_current->waiting = s;  /* sem_post hands the token straight to us */
        request_switch();
    }
    unlock(key);
}

void sem_post(sem_t *s)
{
    uint32_t key = lock();
    tcb_t *best = 0;
    for (uint32_t i = 0; i < task_count; i++)
        if (tasks[i].waiting == s && (!best || tasks[i].priority > best->priority)) best = &tasks[i];
    if (best) {
        best->waiting = 0;
        request_switch();
    } else {
        s->count++;
    }
    unlock(key);
}

/* First task: skip the software-saved registers and return to thread mode on PSP. */
__attribute__((naked)) void SVC_Handler(void)
{
    __asm volatile (
        ".syntax unified\n"
        "ldr   r0, =os_current\n"
        "ldr   r1, [r0]\n"
        "ldr   r0, [r1]\n"
        "adds  r0, #32\n"
        "msr   psp, r0\n"
        "ldr   r0, =0xFFFFFFFD\n"
        "bx    r0\n"
        ".ltorg\n");
}

/* Context switch. Thumb-1 cannot store R8-R11 directly, so they go through R4-R7. */
__attribute__((naked)) void PendSV_Handler(void)
{
    __asm volatile (
        ".syntax unified\n"
        "cpsid i\n"
        "mrs   r0, psp\n"
        "subs  r0, #32\n"
        "ldr   r2, =os_current\n"
        "ldr   r1, [r2]\n"
        "str   r0, [r1]\n"
        "stmia r0!, {r4-r7}\n"
        "mov   r4, r8\n"
        "mov   r5, r9\n"
        "mov   r6, r10\n"
        "mov   r7, r11\n"
        "stmia r0!, {r4-r7}\n"
        "push  {r2, lr}\n"
        "bl    os_schedule\n"
        "pop   {r2, r3}\n"
        "ldr   r1, [r2]\n"
        "ldr   r0, [r1]\n"
        "adds  r0, #16\n"
        "ldmia r0!, {r4-r7}\n"
        "mov   r8, r4\n"
        "mov   r9, r5\n"
        "mov   r10, r6\n"
        "mov   r11, r7\n"
        "msr   psp, r0\n"
        "subs  r0, #32\n"
        "ldmia r0!, {r4-r7}\n"
        "cpsie i\n"
        "bx    r3\n"
        ".ltorg\n");
}
