| ID | Title | Assignee | Status | Depends |
|----|-------|----------|--------|---------|
| T-001 | PWM output on PB6 (STM32F103) | A | DONE | - |
| T-002 | Sample the PWM on PA1 (STM32F411) | A | DONE | T-001 |
| T-003 | Measure the PWM with timer input capture (STM32F411) | A | DONE | T-002 |
| T-004 | Spectrum of the PWM with CMSIS-DSP FFT (STM32F411) | A | DONE | T-002, T-003 |
| T-005 | FIR low-pass: 1 kHz sine out of the square wave, float and q15 (STM32F411) | A | DONE | T-004 |
| T-006 | Tidy up the repository, README with figures and the crystal finding | A | DONE | T-001 to T-005 |
| T-007 | README as an index with one page per experiment | A | PAUSED | T-006 |
