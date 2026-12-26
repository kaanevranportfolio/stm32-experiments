[Index](../README.md) | Previous: [The spectrum of a square wave](fft-spectrum.md)

# Filtering a sine out of a square wave

2026-12-26 | STM32F411CE Black Pill | env `fir_pa1` | code: [src/fir_pa1/](../src/fir_pa1/) | record: [T-005](../tickets/T-005.md)

**Goal.** Keep the 1 kHz part of the square wave and remove the rest. The same filter runs twice, in floating point and in 16 bit integers (q15), to compare result and speed.

![Square wave and filtered sine on one time axis, with the spectra before and after the filter](figures/t005-fir.svg)

*One block read from the running chip [M]. Top: the samples (blue) and the filter output (red: float, dashed: q15). Bottom: the spectra before and after.*

## What the figure shows

- **The filter keeps one harmonic.** 1 kHz passes unchanged; from 3 kHz up everything is weakened by at least 62 dB [C]. What is left is a sine.
- **The sine is taller than the square wave.** The first harmonic of a square wave has 4/pi = 1.27 times its amplitude.
- **Filtering costs time.** The delay is 99 samples = 990 us [C]. That is almost one period, so the sine only looks as if it were in step.
- **Float and q15 lie on each other.** They differ by at most 0.14 counts in this block.

The wide feet of the peaks are leakage of the Hann window, not signal.

## How it works

A FIR filter replaces each sample by a weighted sum of the last 199 samples. The weights come from [scripts/fir_design.py](../scripts/fir_design.py). They are symmetrical, so all frequencies are delayed equally.

In q15 the taller sine could overflow. The samples are therefore not scaled up; a gain of 8 sits in the weights instead. That leaves 3.2 dB of room in the worst case [C].

## Result

Median of 825 readings:

| | Before | After, float | After, q15 |
|---|---|---|---|
| 1 kHz, counts [M] | 2607.3 | 2607.3 | 2607.3 |
| 3 kHz, counts [M] | 870.3 | 0.16 | 0.16 |
| Time for 1224 samples [M] | - | 9195 us | 8924 us |

**Lesson.** q15 was only 2.9 % faster. On a chip with a floating point unit, integers are not automatically the fast way. This holds for the debug build; another optimisation level can change it.

## What went wrong

The library's q15 filter contains DSP instructions only if `ARM_MATH_LOOPUNROLL` is defined. Without it the source is a plain C loop.

## Draw the figure again

`python scripts/fir_figure.py` reads [the recorded block](figures/t005-fir-snapshot.csv). It needs only the Python standard library.

## Not verified

The 3.3 V rails, and the filter times at another optimisation level.

---

[Index](../README.md) | Previous: [The spectrum of a square wave](fft-spectrum.md)
