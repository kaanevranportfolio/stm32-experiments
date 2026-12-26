[Index](../README.md) | Previous: [Measuring the PWM with a timer](input-capture.md) | Next: [The spectrum of a square wave](fft-spectrum.md)

# The crystal finding: why 1000.145 Hz and not 1000?

2026-12-26 | both boards | env `pwm_in_pa1` | record: [T-003](../tickets/T-003.md), "Open question"

The F103 is set to exactly 1000 Hz. The F411 read **1000.145 Hz**, and it did not move: 365 readings in 20 s stayed within 0.0001 Hz [M]. An error of 145 ppm (parts per million) that is this steady looks like a bug.

## Was it the code?

- One count in the F103 timer is 28 ppm. 145 ppm would be 5.2 counts, which is not a whole number.
- One count in the F411 capture is 10 ppm. The capture would have to be wrong by about 14 counts.

The usual off-by-one does not explain it [C].

## Asking a third clock

Two boards can only say that they disagree, not who is right. So the F411 counted PWM periods for one hour, while the PC took the elapsed time from three NTP time servers. This needed no new wiring and no new firmware; the count was read through Live Watch.

| | Value | |
|---|---|---|
| F103 against NTP time | **+53 ppm** (1000.053 Hz), limit +-4 ppm | [M] |
| The same PWM as seen by the F411 | +146 ppm in that hour | [M] |
| Left over for the F411 side | **-93 ppm** (+-4 ppm from NTP, +-10 ppm from the unverified capture offset) | [C] |

![The clocks on one scale: F411 side at -93 ppm, logic analyzer at about -67, NTP time at 0, F103 at +53](figures/clock-offsets.svg)

The F103 runs a little fast and the F411 side a little slow, and the two add up. About one third of the difference comes from the F103.

## The first guess was wrong

A logic analyzer had also seen the F103 fast, by 120 ppm. Two witnesses against one: the F103 looked guilty. The hour against NTP showed otherwise. The analyzer clock is itself about 67 ppm slow [C], so both witnesses were off in the same direction.

## Why nobody sees this in class

There, one board makes the PWM and measures it. Both timers run from the same crystal, so its error cancels, and the display shows exactly 1000 Hz however far off the crystal is. The error appears only between two boards with a crystal each.

For a PWM or a UART link 145 ppm does no harm. For keeping time it is about 12.5 s per day.

## What is not proven

- The -93 ppm is a remainder. The F411 clock was not measured directly, so an error of the capture method could still hide in it.
- The markings and datasheets of the crystals were not read, so whether these values are within tolerance is open.

The crystal explanation fits the numbers, but only the F103 half is measured. A direct test would compare the F411's own cycle counter with NTP time.

---

[Index](../README.md) | Previous: [Measuring the PWM with a timer](input-capture.md) | Next: [The spectrum of a square wave](fft-spectrum.md)
