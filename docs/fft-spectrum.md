[Index](../README.md) | Previous: [The crystal finding](crystal-finding.md) | Next: [Filtering a sine out of a square wave](fir-filter.md)

# The spectrum of a square wave

2026-12-26 | STM32F411CE Black Pill | env `fft_pa1` | code: [src/fft_pa1/](../src/fft_pa1/) | record: [T-004](../tickets/T-004.md)

**Goal.** See which frequencies the square wave is made of, calculated on the chip itself.

## How it works

The sampling is the one of the [ADC experiment](adc-sampling.md), with 1024 samples at 100 kS/s. Then:

1. The mean is removed.
2. A Hann window fades the block in and out. The block holds 10.24 periods, so without a window the cut ends would smear the spectrum.
3. The FFT of ARM's CMSIS-DSP library runs on the floating point unit.
4. The lines of the spectrum are 97.66 Hz apart, and 1 kHz lies between two of them. The firmware calculates the true position and height from neighbouring lines.

## Result

Amplitudes in ADC counts, median of 556 readings:

| Harmonic | Expected [C] | Read [M] |
|---|---|---|
| 1 (1 kHz) | 2607.4 | 2607.4 |
| 3 | 870.3 | 870.3 |
| 5 | 523.5 | 523.5 |
| 7 | 375.4 | 375.4 |
| 9 | 293.6 | 293.6 |
| 2, 4, 6, 8 | below 1 | 0.1 to 0.8 |

A square wave with 50 % duty has only odd harmonics, each about 1/n of the first. The expected values include aliasing: there is no filter before the ADC, so harmonics above 50 kHz fold back. That lifts the 9th by 1.35 %.

One FFT takes 86 626 CPU cycles = 866 us in the debug build [M].

**Why does it show 1000.00 Hz here, and not 1000.145?** A single block of 10 ms cannot tell the two apart, because the sampled edges move in steps of 10 us. The mean of all 556 readings was 1000.131 Hz [M].

## What went wrong

- `build_flags` in PlatformIO reaches the compiler but not the linker. Both need the flags for the floating point unit, so [scripts/fpu_hard.py](../scripts/fpu_hard.py) sets them.
- "Not available" in Live Watch: names of envs had been entered instead of variables.

## Not verified

The result was not compared with a second FFT, and the 3.3 V rails were not measured.

---

[Index](../README.md) | Previous: [The crystal finding](crystal-finding.md) | Next: [Filtering a sine out of a square wave](fir-filter.md)
