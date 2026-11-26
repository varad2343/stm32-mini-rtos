/* Demo for NUCLEO-G0B1RE: producer/consumer on semaphores, a mutex-protected UART and a blinker.
   UART: USART2 on PA2 (ST-LINK virtual COM port), 115200 8N1. LED: PA5. Clock: 16 MHz HSI. */
#include "rtos.h"

#define REG(a)        (*(volatile uint32_t *)(a))
#define RCC_IOPENR    REG(0x40021034u)
#define RCC_APBENR1   REG(0x4002103Cu)
#define GPIOA_MODER   REG(0x50000000u)
#define GPIOA_ODR     REG(0x50000014u)
#define GPIOA_AFRL    REG(0x50000020u)
#define USART2_CR1    REG(0x40004400u)
#define USART2_BRR    REG(0x4000440Cu)
#define USART2_ISR    REG(0x4000441Cu)
#define USART2_TDR    REG(0x40004428u)
#define CPU_HZ        16000000u

static sem_t uart_lock, items, spaces;
static uint32_t queue[8], head, tail;

static void put_char(char c)
{
    while (!(USART2_ISR & (1u << 7))) { }
    USART2_TDR = (uint32_t)c;
}

static void print(const char *label, uint32_t value)
{
    char digits[10];
    int n = 0;
    sem_wait(&uart_lock);
    while (*label) put_char(*label++);
    do { digits[n++] = (char)('0' + value % 10u); value /= 10u; } while (value);
    while (n) put_char(digits[--n]);
    put_char('\r');
    put_char('\n');
    sem_post(&uart_lock);
}

static void producer(void)
{
    for (uint32_t value = 0;; value++) {
        sem_wait(&spaces);
        queue[head++ % 8u] = value;
        sem_post(&items);
        os_delay(100);
    }
}

static void consumer(void)
{
    uint32_t expected = 0, errors = 0;
    for (;;) {
        sem_wait(&items);
        uint32_t value = queue[tail++ % 8u];
        sem_post(&spaces);
        if (value != expected++) errors++;
        if (value % 10u == 0) { print("consumed=", value); print("errors=", errors); }
    }
}

static void blinker(void)
{
    for (;;) {
        GPIOA_ODR ^= 1u << 5;
        os_delay(500);
        print("tick_ms=", os_ticks());
    }
}

/* Never blocks: shows that higher-priority tasks preempt it. */
static void busy(void)
{
    volatile uint32_t spins = 0;
    for (;;) spins++;
}

int main(void)
{
    RCC_IOPENR  |= 1u;
    RCC_APBENR1 |= 1u << 17;
    /* PA2 = alternate function 1 (USART2 TX), PA5 = output */
    GPIOA_MODER = (GPIOA_MODER & ~((3u << 4) | (3u << 10))) | (2u << 4) | (1u << 10);
    GPIOA_AFRL  = (GPIOA_AFRL & ~(0xFu << 8)) | (1u << 8);
    USART2_BRR  = (CPU_HZ + 57600u) / 115200u;
    USART2_CR1  = (1u << 3) | 1u;

    sem_init(&uart_lock, 1);
    sem_init(&items, 0);
    sem_init(&spaces, 8);
    os_task_create(consumer, 3);
    os_task_create(producer, 2);
    os_task_create(blinker, 2);
    os_task_create(busy, 1);
    os_start(CPU_HZ);
    return 0;
}
