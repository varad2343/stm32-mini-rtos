/* Minimal preemptive priority kernel for Cortex-M0+. */
#ifndef RTOS_H
#define RTOS_H
#include <stdint.h>

#define MAX_TASKS   8
#define STACK_WORDS 128

typedef struct { volatile int32_t count; } sem_t;

/* Higher priority number runs first; equal priorities share the CPU in 1 ms slices.
   Task functions must never return. Create all tasks before os_start(). */
void     os_task_create(void (*entry)(void), uint8_t priority);
void     os_start(uint32_t cpu_hz);          /* does not return */
void     os_delay(uint32_t ms);
uint32_t os_ticks(void);
void     sem_init(sem_t *s, int32_t count);
void     sem_wait(sem_t *s);                 /* tasks only */
void     sem_post(sem_t *s);                 /* tasks or interrupts */

#endif
