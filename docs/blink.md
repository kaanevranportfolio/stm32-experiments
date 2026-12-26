[Index](../README.md) | Next: [Live Watch in VS Code](live-watch.md)

# A blink that would not blink

2026-09-11 | STM32F103C8 Blue Pill | env `bluepill_f103c8` | code: [src/blink/main.c](../src/blink/main.c)

**Goal.** Toggle the LED on PC13 every 250 ms with the ST HAL, built with PlatformIO and without CubeIDE. The chip is set to 72 MHz: 8 MHz crystal, times 9 in the PLL.

**Hardware.** A Blue Pill clone and an ST-Link. The LED on PC13 is active-low: pin low means LED on.

## How it works

1. `HAL_Init()` starts SysTick, a timer in the CPU core that interrupts once per millisecond.
2. `SystemClock_Config()` switches from the internal 8 MHz oscillator to the crystal and the PLL.
3. The main loop compares `HAL_GetTick()` with the time of the last toggle and toggles the LED after 250 ms. One full on and off cycle takes 500 ms.

The loop needs `HAL_GetTick()` to move, and that needs the SysTick interrupt to be handled.

## What went wrong

Build and flash reported SUCCESS and the chip reset, but the LED never changed.

The usual suspects were checked first, and all were correct: the order of `HAL_Init()` and the clock setup, the clock of GPIO port C, and the active-low logic.

The cause was in ST's startup code, `startup_stm32f103xb.s`, which PlatformIO adds to the build. It gives the SysTick interrupt a default handler, and that handler is an endless loop. A project replaces it by defining a function with the right name, usually in a file called `stm32f1xx_it.c`. This project had no such file. So the first SysTick interrupt after `HAL_Init()` sent the CPU into the endless loop, before the main loop ever ran.

## The fix

```c
void SysTick_Handler(void)
{
    HAL_IncTick();
}
```

## Result

The program runs: the counter that is raised at every toggle was later seen counting on the running chip ([Live Watch](live-watch.md)).

**Lesson.** "Flash SUCCESS" says that the bytes arrived, not that the program runs. When a program with interrupts stops without a sign, look for an interrupt without a handler.

## Not recorded

- A sighting of the blinking LED on that day. The [devlog](../DEVLOG.md) names it as the next step; asked in December, the author was confident that it had blinked, but from memory.
- The first commit (`a15a04c`) is titled "status: working", but its code has no `SysTick_Handler`, and the devlog says that the first flash did not blink. The records do not explain the title.
- The supply of the board and the marking of its crystal.

---

[Index](../README.md) | Next: [Live Watch in VS Code](live-watch.md)
