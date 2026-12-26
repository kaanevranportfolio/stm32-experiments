# stm32-experiments

Experiments with STM32 boards on a breadboard, from the first blinking LED to digital signal processing. Built with PlatformIO, without CubeIDE. Each page tells what was tried, what went wrong, how it was found, and what was measured.

![Square wave and filtered sine on one time axis, with the spectra before and after the filter](docs/figures/t005-fir.svg)

*A 1 kHz square wave made by one board, and the sine that the other board filters out of it ([how](docs/fir-filter.md)).*

## Index

| Date | Experiment | Board | Result |
|---|---|---|---|
| 2026-09-11 | [A blink that would not blink](docs/blink.md) | F103 | A missing interrupt handler froze the CPU after a successful flash |
| 2026-09-11 | [Live Watch in VS Code](docs/live-watch.md) | F103 | A variable updates 4 times a second while the chip runs; five problems on the way |
| 2026-12-26 | [A 1 kHz PWM, register by register](docs/pwm-output.md) | F103 | 1000.12 Hz and 50.00 % on a logic analyzer |
| 2026-12-26 | [Sampling the PWM with the ADC](docs/adc-sampling.md) | F411 | 1000.0 Hz and 50.0 %, in steps of 1.1 Hz |
| 2026-12-26 | [Measuring the PWM with a timer](docs/input-capture.md) | F411 | 1000.145 Hz, steady to 0.0001 Hz |
| 2026-12-26 | [The crystal finding](docs/crystal-finding.md) | both | Why it is not 1000 Hz: an hour against NTP time puts the F103 at +53 ppm |
| 2026-12-26 | [The spectrum of a square wave](docs/fft-spectrum.md) | F411 | Harmonics as calculated; one FFT takes 866 us |
| 2026-12-26 | [Filtering a sine out of a square wave](docs/fir-filter.md) | F411 | 3rd harmonic from 870 to 0.16 counts; float and integer version agree |

On the pages, **[M]** means measured, **[C]** calculated and **[A]** assumed.

## Hardware

An STM32F103C8 Blue Pill (a clone), an STM32F411CE Black Pill, an ST-Link, a USB hub and one 1 kOhm resistor; a logic analyzer for the first PWM measurement. The two September experiments need only the Blue Pill and the ST-Link. The wiring with both boards:

![Wiring: F103 PB6 through 1 kOhm to F411 PA1, common GND, F103 fed by USB, F411 fed by the ST-Link](docs/figures/bench-wiring.svg)

Feed each board from one source only.

## Build, flash and watch

Requires [PlatformIO](https://platformio.org/) and an ST-Link. Live Watch also needs the [Cortex-Debug](https://marketplace.visualstudio.com/items?itemName=marus25.cortex-debug) extension for VS Code.

```bash
pio run -e fir_pa1              # build one env
pio run -e fir_pa1 -t upload    # flash it
```

The name of the env is on each page. Without `-e`, only the blink env is built or flashed. The Blue Pill is a clone, so `platformio.ini` disables OpenOCD's CPUTAPID check for it.

To watch variables while the chip runs, choose the configuration of the env in Run & Debug **next to the green arrow**, press the arrow, then Continue, and add the variables in the **Cortex Live Watch** panel. The arrow flashes whatever is selected there. There is no such configuration for `pwm_pb6`.

## Where things are

| Place | Content |
|---|---|
| `src/<experiment>/` | the code, one folder per experiment |
| `docs/` | the pages above; figures and their data in `docs/figures/`, the list of ST documents in [docs/ref/INDEX.md](docs/ref/INDEX.md) |
| `tickets/` | the raw record of the December experiments: request, calculation, readings, open points |
| [DEVLOG.md](DEVLOG.md) | what was built when, flash and RAM sizes |
| `scripts/` | filter design, figure, FPU build flags |

## Related projects

- [stm32-pcd8544](https://github.com/kaanevranportfolio/stm32-pcd8544): a driver for the Nokia 5110 LCD, written from scratch with the ST HAL on a Blue Pill.
- [ir-vibration-detector](https://github.com/kaanevranportfolio/ir-vibration-detector): measuring the frequency of a vibrating object with an IR sensor and a Blue Pill. Design notes so far, no firmware yet.
- [electronics-lab](https://github.com/kemechial/electronics-lab): electronics experiments with a Black Pill (STM32F401) and a Blue Pill, such as an RC step response, a DHT11 sensor and a transistor as a switch.
