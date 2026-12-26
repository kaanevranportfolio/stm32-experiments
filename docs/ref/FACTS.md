# FACTS

A fact enters here on its second lookup. Format: `fact | value | [V doc, page, table/section]`. Keep under 150 lines.
STM32F411xC/xE only (RM0383 Rev 4, DS10314 Rev 8, ES0287 Rev 6).

Timer clock, TIMPRE = 0 (reset) | = HCLK if the APB prescaler is 1, else 2 x PCLKx | [V RM0383, p.95, 6.2; p.136, 6.3.21]
GPIOAEN | RCC_AHB1ENR bit 0 | [V RM0383, p.119, 6.3.9]
UG | TIMx_EGR bit 0 (TIM2-5) | [V RM0383, p.358, 13.4.6]
ADC with DMA, DDS = 0 | no DMA request after the last transfer; the DMA bit must go 0 then 1 for a new transfer | [V RM0383, p.225, 11.8.1; p.233, 11.12.3]
Trigger order | ADC clock on before the timer gives its first TRGO | [V ES0287, p.14, 2.6.2; RM0383, p.352, 13.4.2]
DEV_ID | 0x431 for STM32F411xC/E | [V RM0383, p.810]
PA1 | pin 11 on UFQFPN48, FT, ADC1_1 | [V DS10314, p.41, Table 8]
PA1 timer functions | AF01 = TIM2_CH2, AF02 = TIM5_CH2 (both timers 32-bit) | [V DS10314, p.48, Table 9; RM0383, p.313, 13.2]
TIM5EN | RCC_APB1ENR bit 3 | [V RM0383, p.120, 6.3.11]
FPU enable | SCB_CPACR bits 23:20 = 1111, then DSB and ISB; off after reset | [V PM0214, p.253, 4.6.1; p.257, 4.6.6]
