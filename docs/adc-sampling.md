[Index](../README.md) | Previous: [A 1 kHz PWM, register by register](pwm-output.md) | Next: [Measuring the PWM with a timer](input-capture.md)

# Sampling the PWM with the ADC

2026-12-26 | STM32F411CE Black Pill | env `adc_pa1` | code: [src/adc_pa1/](../src/adc_pa1/) | record: [T-002](../tickets/T-002.md)

**Goal.** Let the second board see the signal of the first one: sample it at a steady rate and calculate level, duty and frequency.

## Hardware

PB6 of the F103 goes through 1 kOhm to PA1 of the F411, with a common GND. The resistor limits the current if only one board has power. Before the boards were joined, the difference between their GNDs was measured: 6 mV [M]. In this experiment both boards had their own USB cable from the same hub ([checked wiring](wiring/t002_pwm_adc.png), labels in Turkish).

## How it works

A timer triggers the ADC every 10 us, and the DMA stores each result without the CPU. So the time between samples does not depend on the program. After 1000 samples (10 ms) the CPU calculates the mean, the minimum and maximum, and finds the edges.

## Result

| | Calculated [C] | Read from the chip [M] |
|---|---|---|
| Mean | 2048 counts | 2047.5 |
| Minimum, maximum | 0, 4095 | 0, 4095 |
| Duty | 50.0 % | 50.0 % |
| Frequency | 1000 Hz | 1000.0, sometimes 1001.1 |

**Lesson.** The jump to 1001.1 Hz is not a fault. The method counts samples between edges, so its result moves in steps of about 1.1 Hz. That is too coarse to see a crystal error of a tenth of a hertz. The next experiment uses a timer instead.

## What went wrong

VS Code reported "Failed to launch GDB". The debug configuration of the F103 was still selected, and with it OpenOCD does not recognise an F411.

## Not explained, not measured

- `pwm_freq_hz` was reported once as 1000.2134 Hz in Live Watch. The formula in this firmware cannot give that value, and 302 later readings did not contain it.
- The 3.3 V rails of the two boards.

---

[Index](../README.md) | Previous: [A 1 kHz PWM, register by register](pwm-output.md) | Next: [Measuring the PWM with a timer](input-capture.md)
