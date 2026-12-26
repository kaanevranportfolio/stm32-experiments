# stm32-experiments

Two STM32 boards on a breadboard. A Blue Pill (STM32F103) makes a 1 kHz square wave; a Black Pill (STM32F411) measures it, takes its spectrum and filters the sine out of it. Built with PlatformIO, without CubeIDE. The first experiment uses the ST HAL, the later ones are written at register level, with the manual page next to each register write.

Every number below is marked: **[M]** measured, **[C]** calculated, **[A]** assumed.

![Square wave and filtered sine on one time axis, with the spectra before and after the filter](docs/figures/t005-fir.svg)

*One block read from the running F411 (T-005) [M]. Top: the square wave as sampled (blue) and the filter output (red: float, dashed: q15). Bottom: the spectra before and after the filter.*

## Experiments

| Ticket | Env | What it does | Main result | What was learnt |
|---|---|---|---|---|
| - | `bluepill_f103c8` | Blinks PC13, HAL, 72 MHz | A counter visible live in VS Code | [SysTick and Live Watch](#the-first-experiment-a-blink-that-would-not-blink) |
| [T-001](tickets/T-001.md) | `pwm_pb6` | F103: 1 kHz, 50 % PWM on PB6 with TIM4 | 1000.12 Hz, 50.00 % on a logic analyzer [M] | `sigrok-cli -O binary` appended 22 bytes of text to the samples; read as edges they gave a false 1006.5 Hz |
| [T-002](tickets/T-002.md) | `adc_pa1` | F411: timer, ADC and DMA sample the PWM at 100 kS/s | 1000.0 Hz, 50.0 %, mean 2047.5 counts [M] | Counting edges in 1000 samples gives steps of 1.1 Hz: too coarse to see a crystal error |
| [T-003](tickets/T-003.md) | `pwm_in_pa1` | F411: timer input capture in steps of 10 ns | 1000.145 Hz, 49.999 %, steady [M] | [The crystal finding](#the-crystal-finding-why-1000145-hz-and-not-1000) |
| [T-004](tickets/T-004.md) | `fft_pa1` | F411: 1024 point FFT with CMSIS-DSP on the FPU | Fundamental 2607 counts, harmonics 3, 5, 7, 9 at 870, 524, 375, 294; 866 us per FFT [M] | The FPU flags must reach the linker as well as the compiler |
| [T-005](tickets/T-005.md) | `fir_pa1` | F411: 199 tap low-pass, in float and in q15 | 3rd harmonic from 870 to 0.16 counts, 1 kHz unchanged [M] | q15 was only 2.9 % faster than float in this debug build |

Each ticket holds the request, the calculation, the readings and what was not verified. [DEVLOG.md](DEVLOG.md) has the flash and RAM sizes and what failed on the way.

## What the figure shows

- **A square wave is a sum of sines.** At 50 % duty only odd harmonics appear, each about 1/n of the fundamental: 2607, 870, 524, 375, 294 counts.
- **The filter keeps one of them.** The low-pass lets 1 kHz pass and weakens everything from 3 kHz up by at least 62 dB [C]. What is left is the 1 kHz sine.
- **The sine is taller than the square wave.** The fundamental of a square wave has 4/pi = 1.27 times its amplitude. In q15 that can overflow, so the scaling keeps 3.2 dB of headroom in the worst case [C].
- **Filtering costs time.** The delay is 99 samples, 990 us [C]. That is almost one period, so the sine only looks as if it were in step with the square wave.
- **Float and q15 lie on each other.** They differ by at most 0.14 counts in this block.

The wide feet of the peaks are leakage of the Hann window, not signal. To draw the figure again from [the data](docs/figures/t005-fir-snapshot.csv): `python scripts/fir_figure.py`. The filter comes from `scripts/fir_design.py`. Both need only the Python standard library.

## The crystal finding: why 1000.145 Hz and not 1000?

The F103 is set to exactly 1000 Hz. The F411 read **1000.145 Hz**, and it did not move: 365 readings in 20 s stayed within 0.0001 Hz [M]. A steady error of 145 ppm looks like a bug.

**Was it the code?** One count in the F103 timer is 28 ppm, so 145 ppm would be 5.2 counts, which is not a whole number. One count in the F411 capture is 10 ppm, so the capture would have to be wrong by about 14 counts. The usual off-by-one does not explain it [C].

**Asking a third clock.** Two boards can only say that they disagree, not who is right. So the F411 counted PWM periods for one hour while the PC took the elapsed time from three NTP servers. No new wiring and no new firmware were needed.

| | Value | |
|---|---|---|
| F103 against NTP time | **+53 ppm** (1000.053 Hz), limit +-4 ppm | [M] |
| The same PWM as seen by the F411 | +146 ppm in that hour | [M] |
| Left over for the F411 side | **-93 ppm** (+-4 ppm from NTP, +-10 ppm from an unverified capture offset) | [C] |

The F103 runs a little fast and the F411 side a little slow; the two add up. About one third of the difference comes from the F103.

**What is not proven.** The -93 ppm is a remainder. The F411 clock was not measured directly, so an error of the capture method could still hide in it. The markings and datasheets of the crystals were not read either, so whether these values are within tolerance is open. The crystal explanation fits the numbers, but only the F103 half is measured.

**The first guess was wrong.** A logic analyzer had also seen the F103 fast (+120 ppm), so the F103 looked guilty. The hour against NTP showed otherwise: the analyzer clock is itself about 67 ppm slow [C]. Two witnesses that agree can both be off.

**Why nobody sees this in class.** There, one board makes the PWM and measures it. Both timers run from the same crystal, so its error cancels and the display shows exactly 1000 Hz, however far off the crystal is. The error appears only between two boards with a crystal each. For PWM or a UART link 145 ppm does no harm; for keeping time it is about 12.5 s per day.

The full record is in [T-003](tickets/T-003.md), under "Open question".

## Hardware and wiring

- STM32F103C8 Blue Pill (a clone) and STM32F411CE Black Pill
- ST-Link, USB hub, one 1 kOhm resistor; a logic analyzer for T-001

![Wiring: F103 PB6 through 1 kOhm to F411 PA1, common GND, F103 fed by USB, F411 fed by the ST-Link](docs/figures/bench-wiring.svg)

Feed each board from one source only. The resistor limits the current into PA1 when only one board has power.

## Build, flash and watch

Requires [PlatformIO](https://platformio.org/) and an ST-Link. Live Watch also needs the [Cortex-Debug](https://marketplace.visualstudio.com/items?itemName=marus25.cortex-debug) extension for VS Code.

```bash
pio run -e fir_pa1              # build one env
pio run -e fir_pa1 -t upload    # flash it
```

Without `-e`, only the blink env is built or flashed.

To watch variables while the chip runs:

1. In Run & Debug, choose the configuration of the env **next to the green arrow**, for example "Cortex Debug F411 fir_pa1 (Live Watch)". The arrow flashes whatever is selected there.
2. Press the arrow, then Continue.
3. Add variables in the **Cortex Live Watch** panel, not in the normal Watch panel. In T-004 and T-005 start with `firmware_id`: 411004 or 411005 shows that the right build is running.

There is no Live Watch configuration for `pwm_pb6`. The Blue Pill is a clone, so `platformio.ini` disables OpenOCD's CPUTAPID check for it.

## The first experiment: a blink that would not blink

The first build flashed fine, but the LED never moved. In the CMSIS startup file `SysTick_Handler` falls back to `Default_Handler`, an infinite loop, unless the project defines its own. The first timer tick after `HAL_Init()` froze the CPU before the main loop ran. A `SysTick_Handler` that calls `HAL_IncTick()` fixed it.

Live Watch, the counterpart of "Live Expressions" in STM32CubeIDE, needed several fixes: a separate `cortex-debug` configuration, GDB 9 or newer, a build with debug information, and the right panel. [docs/live-watch.md](docs/live-watch.md) goes through them one by one.

## Folders

| Folder | Content |
|---|---|
| `src/<experiment>/` | one folder per experiment; the constants to change are in its `*_config.h` |
| `scripts/` | filter design, figure, FPU build flags |
| `docs/figures/` | figures and the data behind them |
| `docs/wiring/` | checked wiring of T-002 |
| `docs/ref/` | list of the ST documents used, with revision, and the facts taken from them; the PDFs are not in the repository |
| `tickets/` | one file per experiment: request, calculation, readings, open points |
