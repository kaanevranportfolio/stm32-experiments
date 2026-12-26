# Devlog

## 2026-09-11 — PC13 blink working

**What was built:** Basic STM32F103C8T6 (Blue Pill) firmware toggling the onboard PC13 LED every 250ms, using the `stm32cube` HAL framework via PlatformIO.

**What failed:** Initial flash reported SUCCESS and the chip reset normally, but the LED never blinked — it stayed in its initial off state.

**What fixed it:** Traced the hang to the CMSIS startup file (`startup_stm32f103xb.s`), which weak-aliases `SysTick_Handler` to `Default_Handler` (an infinite loop). The project had no `stm32f1xx_it.c`, so nothing overrode `SysTick_Handler`. As soon as `HAL_Init()` enabled the SysTick interrupt, the first tick trapped the CPU in that infinite loop before the main blink loop could ever run. Fixed by adding a `SysTick_Handler` in `src/blink/main.c` that calls `HAL_IncTick()`. Rebuilt with `pio run` → SUCCESS. The rest of the code (HAL_Init/SystemClock_Config ordering, GPIOC clock enable, active-low PC13 logic, HSE+PLL clock config) was already correct.

**What is next:** Reflash and visually confirm the LED blinks at the expected ~500ms on/off cycle; then move on to the next experiment (TBD).

## 2026-09-11 — Live Watch (Cortex-Debug) working

**What was built:** Real-time variable watching for `blink_counter` (a `volatile uint32_t` global incremented on every LED toggle in `src/blink/main.c`), using Cortex-Debug's Live Watch — polls SRAM while the CPU runs, no breakpoint needed. Added a standalone `"type": "cortex-debug"` config in `.vscode/launch.json` (name "Cortex Debug (Live Watch)") so it survives PlatformIO's automatic `launch.json` regeneration.

**What failed, in order:**
1. `liveWatch` key added to the `platformio-debug` configs kept getting silently stripped on regeneration, and turned out to do nothing anyway — PlatformIO's own debug adapter doesn't implement Live Watch at all (that's a `marus25.cortex-debug`-extension-only feature, which wasn't installed).
2. After installing the extension and adding a proper `cortex-debug` config, the session flashed a `1` badge and died instantly with no output — extension wasn't activated yet.
3. After a window reload, got as far as a VS Code error dialog: `GDB could not start... Must be >= 9` — the config was pointing at a toolchain with GDB 8.0 (2017).
4. After repointing to a newer installed toolchain (GDB 13.2), GDB connected but `print blink_counter` returned "unknown type" — the build had no `-g`/DWARF debug info at all.
5. After fixing the build, the user added `blink_counter` to the plain **Watch** panel and saw "not available" — turned out to be the wrong panel (plain Watch only evaluates while halted); the **Cortex Live Watch** panel was the right one all along.

**What fixed it:**
- New `cortex-debug`-typed config in `launch.json` (immune to PlatformIO's regeneration, unlike edits to its own `platformio-debug` configs).
- `armToolchainPath`/`gdbPath` repointed to the unversioned `toolchain-gccarmnoneeabi` package (GDB 13.2) instead of the versioned one used for building (GDB 8.0).
- Added `build_type = debug` to `platformio.ini` so the ELF carries full DWARF info.
- Used the **Cortex Live Watch** panel, not plain Watch, to add `blink_counter`.
- Full step-by-step writeup: [docs/live-watch.md](docs/live-watch.md).

**What is next:** Add more live-watched variables as needed for future experiments (e.g. timer/ADC values); consider whether `build_type = debug` should be swapped back for release-size measurements before any final flash.

## 2026-12-26 — T-001: 1 kHz PWM on PB6, register level (measured)

**What was built:** New env `pwm_pb6` (`src/pwm_pb6/`): TIM4_CH1 on PB6, 1 kHz, 50 %, CMSIS registers only, each write cited to RM0008 Rev 21. Frequency and duty are constants in `src/pwm_pb6/pwm_config.h`. `default_envs` keeps a plain `pio run` on the blink env; the PWM env needs `-e pwm_pb6`.

| Env | Build type | Flash | RAM |
|---|---|---|---|
| `pwm_pb6` | release | 464 of 65536 bytes (0.7 %) | 32 of 20480 bytes (0.2 %) |
| `bluepill_f103c8` (blink) | debug | 2912 of 65536 bytes (4.4 %) | 48 of 20480 bytes (0.2 %) |

**Measured on PB6:** 1000.12 Hz and 50.00 % (logic analyzer, D3, 4 MS/s, 999 periods); 49.9 % duty on the multimeter. Calculated: 1000 Hz, 50.0 %. Supply: USB hub; GND to GND about 50 mV before connecting the analyzer (user). ST-Link state and 3V3 rail were not reported.

**What failed:** The first analysis gave 1006.5 Hz. sigrok-cli `-O binary` had appended the text `FRAME-END`, `FRAME-BEGIN` (22 bytes) after the samples, and it was read as edges. Fixed by using only the first 4 000 000 bytes.

**What is next:** The F411 side (ADC on PA1); measure GND to GND between the boards before joining them.

## 2026-12-26 — T-002: PWM sampled on PA1 of the F411, register level (running, readings match)

**What was built:** New env `adc_pa1` (`src/adc_pa1/`) for the STM32F411CE Black Pill: TIM2 triggers ADC1 channel 1 at 100 kS/s, DMA2 stream 0 fills 1000 samples, then the CPU calculates mean, min, max, duty and frequency. CMSIS registers only, each write cited to RM0383 Rev 4. Rate and buffer size are constants in `src/adc_pa1/adc_config.h`. New debug configuration "Cortex Debug F411 adc_pa1 (Live Watch)" in `.vscode/launch.json`.

| Env | Build type | Flash | RAM |
|---|---|---|---|
| `adc_pa1` | debug | 2404 of 524288 bytes (0.5 %) | 2068 of 131072 bytes (1.6 %), 2000 of them the sample buffer |
| `pwm_pb6` | release | 464 of 65536 bytes (0.7 %) | 32 of 20480 bytes (0.2 %) |
| `bluepill_f103c8` (blink) | debug | 2912 of 65536 bytes (4.4 %) | 48 of 20480 bytes (0.2 %) |

**Documents:** RM0383, DS10314 and the errata ES0287 are in `docs/ref` (PDFs not in git, list in `docs/ref/INDEX.md`).

**Read from the running F411 (ST-Link, 12 readings):** mean 2047.5 counts, min 0, max 4095, duty 50.0 %, 1000.0 Hz (steps of 1.1 Hz), no overrun or DMA error. Calculated: 2048, 0, 4095, 50.0 %, 1000 Hz. GND to GND between the boards: 6 mV (user, before flashing, same hub). 3V3 rails were not reported. The user watched `pwm_freq_hz` in Cortex Live Watch: 1000 Hz.

**What failed:** "Failed to launch GDB" in VS Code. The F103 configuration "Cortex Debug (Live Watch)" was selected; with its settings OpenOCD does not recognise the F411. Choosing "Cortex Debug F411 adc_pa1 (Live Watch)" fixed it. An expression in the plain Watch panel shows "not available" while the program runs; it belongs in Cortex Live Watch.

**What is next:** Filter and FFT are a later ticket.

## 2026-12-26 — T-003: PWM measured with timer input capture on the F411, register level (measured)

**What was built:** New env `pwm_in_pa1` (`src/pwm_in_pa1/`) for the STM32F411CE Black Pill: TIM5 channels 1 and 2 in PWM input mode on PA1, 100 MHz timer clock (10 ns steps), counter reset by each rising edge. It gives period, high time, frequency, duty, min and max over 100 periods, with overcapture and no-signal flags. CMSIS registers only, each write cited to RM0383 Rev 4. New debug configuration "Cortex Debug F411 pwm_in_pa1 (Live Watch)".

| Env | Build type | Flash | RAM |
|---|---|---|---|
| `pwm_in_pa1` | debug | 3212 of 524288 bytes (0.6 %) | 104 of 131072 bytes (0.1 %) |
| `adc_pa1` | debug | 2404 of 524288 bytes (0.5 %) | 2068 of 131072 bytes (1.6 %) |
| `pwm_pb6` | release | 464 of 65536 bytes (0.7 %) | 32 of 20480 bytes (0.2 %) |
| `bluepill_f103c8` (blink) | debug | 2912 of 65536 bytes (4.4 %) | 48 of 20480 bytes (0.2 %) |

**Measured on PA1:** 1000.1452 Hz and 49.999 % (365 readings in 20 s; period 99 985 or 99 986 counts of 10 ns, no overcapture). The user saw the same frequency in Cortex Live Watch. The F103 runs 145 ppm fast as seen by the F411; T-001 gave 120 ppm against the logic analyzer. ST-Link attached; F103 on the USB hub, F411 from the 3.3 V of the ST-Link; 3V3 rails not reported.

**What failed:** The first readings came from the old `adc_pa1` firmware: the green arrow in VS Code flashes the configuration selected in the list next to it. The reset vector read from the chip showed which build was running.

**Open:** the capture offset of 1 count comes from RM0383 Figure 115 and is not verified on the chip (1 count = 10 ppm at 1 kHz).

## 2026-12-26 — T-004: spectrum of the PWM with the CMSIS-DSP FFT on the F411 (running, readings match)

**What was built:** New env `fft_pa1` (`src/fft_pa1/`) for the STM32F411CE Black Pill: 1024 samples at 100 kS/s with the TIM2, ADC and DMA chain of T-002, mean off, Hann window, `arm_rfft_fast_f32` on the hardware FPU, then the fundamental (interpolated between bins) and harmonics 2 to 9 in ADC counts. CMSIS-DSP V1.10.0 is compiled from the STM32CubeF4 package; nothing was downloaded. `scripts/fpu_hard.py` gives the FPU flags to compiler and linker. New debug configuration "Cortex Debug F411 fft_pa1 (Live Watch)"; `firmware_id` = 411004 shows that this build is running.

| Env | Build type | Flash | RAM |
|---|---|---|---|
| `fft_pa1` | debug | 19024 of 524288 bytes (3.6 %) | 16520 of 131072 bytes (12.6 %) |
| `pwm_in_pa1` | debug | 3212 of 524288 bytes (0.6 %) | 104 of 131072 bytes (0.1 %) |
| `adc_pa1` | debug | 2404 of 524288 bytes (0.5 %) | 2068 of 131072 bytes (1.6 %) |
| `pwm_pb6` | release | 464 of 65536 bytes (0.7 %) | 32 of 20480 bytes (0.2 %) |
| `bluepill_f103c8` (blink) | debug | 2912 of 65536 bytes (4.4 %) | 48 of 20480 bytes (0.2 %) |

**Calculated:** fundamental 2607 counts, odd harmonics about 1/n of it, even harmonics near 0. One block will mostly read 1000.00 Hz although the PWM is 1000.145 Hz on this clock: the period is almost exactly 100 samples, so most blocks contain no edge that moves to the next sample.

**Read from the running F411 (556 readings in 20 s, read only, through the open Live Watch session):** fundamental 2607.4 counts, harmonics 3, 5, 7, 9 = 870.3, 523.5, 375.4, 293.6, even harmonics below 1 (at most 9.0); all as calculated. Frequency 1000.00 Hz in most blocks, mean 1000.131 Hz. FFT 86 626 CPU cycles = 866 us (debug build). No clock, ADC or DMA error. ST-Link attached; F103 on the USB hub, F411 from the 3.3 V of the ST-Link (as in the ticket, not checked again); 3V3 rails not measured.

**What failed:** "Not available" in Live Watch: env names (`fft_pa1`, `pwm_in_pa1`) had been entered as expressions. Only variables of the build that is running can be watched. The first build stopped with "can't create ... .o": `.pio/build` was cleared while it ran, just after `platformio.ini` had changed. Probably the PlatformIO extension in VS Code did it (not proven). The second run passed. An open Live Watch session also locks its `firmware.elf`, and `pio run` then prints that it cannot remove the folder.

**What is next:** Nothing open in this ticket.

## 2026-12-26 — T-005: FIR low-pass on the PWM, float and q15, on the F411 (running, readings match)

**What was built:** New env `fir_pa1` (`src/fir_pa1/`) for the STM32F411CE Black Pill: 1224 samples at 100 kS/s, one 199-tap low-pass from CMSIS-DSP run twice (`arm_fir_f32` on the FPU, `arm_fir_q15` with SMLALD), then the harmonics before and after. `scripts/fir_design.py` calculates the coefficients and writes `fir_coeffs.h`. New debug configuration "Cortex Debug F411 fir_pa1 (Live Watch)"; `firmware_id` = 411005 shows that this build is running.

| Env | Build type | Flash | RAM |
|---|---|---|---|
| `fir_pa1` | debug | 22692 of 524288 bytes (4.3 %) | 52120 of 131072 bytes (39.8 %) |
| `fft_pa1` | debug | 19024 of 524288 bytes (3.6 %) | 16520 of 131072 bytes (12.6 %) |
| `pwm_in_pa1` | debug | 3212 of 524288 bytes (0.6 %) | 104 of 131072 bytes (0.1 %) |
| `adc_pa1` | debug | 2404 of 524288 bytes (0.5 %) | 2068 of 131072 bytes (1.6 %) |
| `pwm_pb6` | release | 464 of 65536 bytes (0.7 %) | 32 of 20480 bytes (0.2 %) |
| `bluepill_f103c8` (blink) | debug | 2912 of 65536 bytes (4.4 %) | 48 of 20480 bytes (0.2 %) |

**Calculated:** gain 1 at 1 kHz, at least 62 dB from 3 to 50 kHz, delay 99 samples = 990 us. The 3rd harmonic falls from 870 to about 0.16 counts, the fundamental stays at 2607. The q15 coefficients are stored times 8 and the ADC samples are not shifted, so the output cannot saturate (3.2 dB headroom in the worst case).

**Read from the running F411 (825 readings in 20 s, read only, through the open Live Watch session):** fundamental 2607.3 counts before and after the filter, 3rd harmonic 870.3 before and 0.16 after (float and q15), no saturation, no clock, ADC or DMA error. Filter time for 1224 samples: float 919 538 cycles = 9195 us, q15 892 434 cycles = 8924 us (debug build), so q15 is only 2.9 % faster. One block checked on the PC: every valid q15 output is identical to the calculation. Figure: `docs/figures/t005-fir.svg`. ST-Link attached; F103 on the USB hub, F411 from the 3.3 V of the ST-Link (as in the ticket, not checked again); 3V3 rails not measured.

**What failed:** The first build stopped because the generated header did not include `<stdint.h>`. `arm_fir_q15` contains SMLALD only if `ARM_MATH_LOOPUNROLL` is defined; without it the source is a plain C loop.

**What is next:** Nothing open in this ticket; the user confirmed the readings.

## 2026-12-26 — T-006: repository tidied, README rewritten

**What changed:** The blink source moved to `src/blink/main.c` and the Live Watch log to `docs/live-watch.md`. The README now has the table of experiments, the filter figure and the crystal finding. New drawing of the bench wiring: `docs/figures/bench-wiring.svg`.

**Checked:** All six envs build; the binaries are identical to the ones before the move, so the sizes in the T-005 table still hold.

**What is next:** Nothing open; pushed to origin.

## 2026-12-26 — T-007: README as an index, one page per experiment

**What changed:** The README is a short front page with an index in time order. Each experiment has its own page under `docs/`, including the two of 2026-09-11 (blink, Live Watch). New figure of the clock errors: `docs/figures/clock-offsets.svg`.

**Checked:** All relative links exist; no code changed and the binaries are identical.
