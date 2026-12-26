# Reference documents

The PDFs are vendor documents and are **not stored in git** (`docs/ref/*.pdf`). Downloaded from st.com on 2026-12-26; PM0214 copied from the electronics-lab project.
Number, revision and device were read on page 1. Page numbers = PDF page indexes.

| Tag | Document | Revision | Covers | Local file | Page check |
|-----|----------|----------|--------|------------|------------|
| RM0383 | Reference manual, STM32F411xC/E | Rev 4, May 2025 | STM32F411xC/xE only | `rm0383-...-stmicroelectronics.pdf` | printed 1, 421, 842 = PDF 1, 421, 842 (of 842) |
| DS10314 | Datasheet, STM32F411xC / STM32F411xE | Rev 8, January 2024 | STM32F411xC/xE only | `ds10314-...-stmicroelectronics.pdf` | printed 1, 76, 151 = PDF 1, 76, 151 (of 151) |
| ES0287 | Errata sheet, STM32F411xC/xE | Rev 6, February 2025 | silicon revisions A, 1, 2 | `es0287-...-stmicroelectronics.pdf` | printed 17, 33 = PDF 17, 33 (of 33); p.1 has no printed number |
| PM0214 | Programming manual, STM32 Cortex-M4 | Rev 10, March 2020 | Cortex-M4 of STM32F3, F4, G4, L4 and others; core registers and FPU | `pm0214-...-stmicroelectronics.pdf` | printed 1, 131, 262 = PDF 1, 131, 262 (of 262) |

Links: [RM0383](https://www.st.com/resource/en/reference_manual/rm0383-stm32f411xce-advanced-armbased-32bit-mcus-stmicroelectronics.pdf),
[DS10314](https://www.st.com/resource/en/datasheet/stm32f411ce.pdf),
[ES0287](https://www.st.com/resource/en/errata_sheet/es0287-stm32f411xcxe-device-errata-stmicroelectronics.pdf).

Chapter indexes (PDF outline, 5 entries spot-checked each): `docs/ref/index/`.
The F103 code of this repository cites RM0008 Rev 21, which is not stored here.
Used by: T-002 (`src/adc_pa1/`), T-003 (`src/pwm_in_pa1/`), T-004 (`src/fft_pa1/`).
