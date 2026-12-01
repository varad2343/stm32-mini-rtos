# Mini RTOS for Cortex-M0+

![stm32-mini-rtos technical overview](docs/figure.jpg)

A small preemptive kernel in bare-metal C for the NUCLEO-G0B1RE. No HAL, no vendor RTOS.

> **Status: compiles without warnings; not yet tested on hardware.**

## Features
- Priority scheduling with 1 ms round-robin among equal priorities
- Context switch in `PendSV` (Thumb-1: R8-R11 saved through low registers)
- First task launched through `SVC`; tasks run on the process stack
- `os_delay`, counting semaphores with direct hand-off to the highest-priority waiter
- Idle task using `WFI`

## Demo
Producer/consumer over an 8-slot queue, a mutex-protected UART, an LED blinker and a low-priority busy task. Expected on the serial port (115200 8N1): `consumed=...`, `errors=0`, `tick_ms=...`.

## Build
Needs the Arm GNU Toolchain and Python; OpenOCD for flashing.
```bash
python build.py
python build.py --flash
```

## Limitations
No priority inheritance, stack-overflow detection or task deletion; at most 8 tasks including idle.
