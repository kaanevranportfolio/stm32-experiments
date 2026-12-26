[Index](../README.md) | Previous: [Live Watch in VS Code](live-watch.md) | Next: [Sampling the PWM with the ADC](adc-sampling.md)

# A 1 kHz PWM, register by register

2026-12-26 | STM32F103C8 Blue Pill | env `pwm_pb6` | code: [src/pwm_pb6/](../src/pwm_pb6/) | record: [T-001](../tickets/T-001.md)

**Goal.** Make a known test signal for the second board: 1 kHz, 50 % duty, on pin PB6. No HAL this time; each register write names its page in the reference manual RM0008.

## How it works

A timer counts up and starts again. The pin is high while the count is below a limit. After the setup the CPU has nothing to do.

| Step | Value [C] |
|---|---|
| Timer clock | 8 MHz crystal x 9 = 72 MHz |
| One period of 1 kHz | 72 000 clocks, too many for a 16 bit counter (65 536) |
| Clock divided by 2 | 36 000 counts per period: `PSC` = 1, `ARR` = 35 999 |
| 50 % duty | high for 18 000 counts: `CCR1` = 18 000 |

Frequency and duty are constants in `pwm_config.h`. Values that cannot be reached exactly stop the build.

## Result

| | Calculated [C] | Measured [M] |
|---|---|---|
| Frequency | 1000 Hz | 1000.12 Hz (logic analyzer, 4 MS/s, 999 periods) |
| Duty | 50.0 % | 50.00 % (analyzer), 49.9 % (multimeter) |

The 0.12 Hz looked harmless. It was the first sign of [the crystal finding](crystal-finding.md).

## What went wrong

The first analysis said 1006.5 Hz. The signal was fine, the file was not: `sigrok-cli -O binary` had added 22 bytes of text (`FRAME-END`, `FRAME-BEGIN`) after the samples, and the text was read as edges.

**Lesson.** When one period is far shorter than all the others, suspect the file before the signal.

## Not recorded

The 3.3 V rail, whether the ST-Link was attached, and the marking of the crystal.

---

[Index](../README.md) | Previous: [Live Watch in VS Code](live-watch.md) | Next: [Sampling the PWM with the ADC](adc-sampling.md)
