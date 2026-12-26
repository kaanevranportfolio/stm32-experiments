[Index](../README.md) | Previous: [Sampling the PWM with the ADC](adc-sampling.md) | Next: [The crystal finding](crystal-finding.md)

# Measuring the PWM with a timer

2026-12-26 | STM32F411CE Black Pill | env `pwm_in_pa1` | code: [src/pwm_in_pa1/](../src/pwm_in_pa1/) | record: [T-003](../tickets/T-003.md)

**Goal.** Measure the same signal on the same pin, in much finer steps than with the ADC.

## How it works

A timer runs at 100 MHz, one count every 10 ns. The hardware itself notes the count at each edge: the rising edge gives the period and sets the counter back to 0, the falling edge gives the high time. The program only collects the values, so its speed does not blur the edges.

| Method | Step of the frequency |
|---|---|
| ADC, samples between edges | 1.1 Hz |
| Input capture, one period | 0.01 Hz |
| Input capture, mean of 100 periods | 0.0001 Hz |

A fine step is not the same as accuracy: every method here is only as right as the clock of the device that measures.

## Result

365 readings in 20 s:

| | Expected [C] | Read [M] |
|---|---|---|
| Period | 100 000 counts | 99 985 or 99 986 |
| High time | half of the period | 49 991 to 49 993 |
| Frequency | 1000 Hz | 1000.145 Hz |
| Duty | 50 % | 49.999 % |

The period is steady to one count, but it is 14.5 counts too short. Finding out why became [its own story](crystal-finding.md).

## What went wrong

The first report, "a stable 1000 Hz", came from the old firmware: the green arrow in VS Code had flashed the configuration that was still selected. The reset vector read from the chip showed which build was running.

## Not verified

- The firmware adds 1 count to each value, because a figure in the manual shows the counter being captured before it is reset. This was not tested on the chip; one count would be 10 ppm.
- The highest frequency the program can follow, and the 3.3 V rails.

---

[Index](../README.md) | Previous: [Sampling the PWM with the ADC](adc-sampling.md) | Next: [The crystal finding](crystal-finding.md)
