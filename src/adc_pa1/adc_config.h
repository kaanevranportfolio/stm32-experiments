/*
 * All numbers of the PA1 sampling env in one place. Change SAMPLE_RATE_HZ and BUFFER_SAMPLES here;
 * the TIM2 reload value follows, and values that cannot work stop the build.
 * Pages: RM = RM0383 Rev 4, DS = DS10314 Rev 8 (STM32F411xC/xE).
 * Labels: [V] document, [C] calculated, [A] assumption.
 */
#ifndef ADC_CONFIG_H
#define ADC_CONFIG_H

/* What the user may change */
#define SAMPLE_RATE_HZ      100000U     /* [A] ticket T-002 */
#define BUFFER_SAMPLES      1000U       /* [A] ticket T-002; 10 periods of 1 kHz at 100 kS/s */
#define MIN_SWING_COUNTS    400U        /* [A] max - min below this (about 0.3 V) is not taken as a PWM signal */

/* Clock tree, as programmed in clock_init() */
#define HSE_HZ              25000000U   /* [A] crystal marking not read; a reading near 1000 Hz confirms it */
#define PLL_M               25U         /* [C] VCO input 25 / 25 = 1 MHz; allowed 1 to 2 MHz [V RM p.106, 6.3.2] */
#define PLL_N               200U        /* [C] VCO 1 x 200 = 200 MHz; allowed 100 to 432 MHz [V RM p.106, 6.3.2] */
#define PLL_P               2U          /* [C] SYSCLK 200 / 2 = 100 MHz; PLLP = 00 [V RM p.106, 6.3.2] */
#define APB1_DIV            2U          /* PPRE1 = 100 [V RM p.108, 6.3.3] */
#define APB2_DIV            1U          /* PPRE2 = 0xx [V RM p.108, 6.3.3] */
#define ADC_DIV             4U          /* ADCPRE = 01 [V RM p.240, 11.12.15] */

#define VCO_IN_HZ           (HSE_HZ / PLL_M)
#define VCO_HZ              (VCO_IN_HZ * PLL_N)
#define SYSCLK_HZ           (VCO_HZ / PLL_P)                /* [C] 100 MHz = HCLK (HPRE not divided) */
#define PCLK1_HZ            (SYSCLK_HZ / APB1_DIV)          /* [C] 50 MHz */
#define PCLK2_HZ            (SYSCLK_HZ / APB2_DIV)          /* [C] 100 MHz */
#define TIM2CLK_HZ          (PCLK1_HZ * 2U)                 /* [C] 2 x 50 = 100 MHz: 2 x PCLK1 when the APB1
                                                               prescaler is not 1 and TIMPRE = 0 [V RM p.95, 6.2] */
#define ADCCLK_HZ           (PCLK2_HZ / ADC_DIV)            /* [C] 100 / 4 = 25 MHz; limit 0.6 to 36 MHz at
                                                               VDDA 2.4 to 3.6 V [V DS p.114, Table 65] */

/* Trigger: one TIM2 update event per sample, f = TIM2CLK / (ARR + 1) with PSC = 0
 * [V RM p.364, 13.4.11 and 13.4.12; counts 0..ARR: p.316, 13.3.2]
 * [C] 100 000 000 / 100 000 = 1000 timer clocks per sample, ARR = 999. */
#define TRIGGER_TICKS       (TIM2CLK_HZ / SAMPLE_RATE_HZ)
#define TRIGGER_ARR         (TRIGGER_TICKS - 1U)

/* Sampling time: SMP = 011, 56 ADCCLK cycles [V RM p.234, 11.12.4] = 2.24 us [C].
 * Highest source resistance for an error below 1/4 LSB [V DS p.116, Equation 1]:
 *   RAIN = (k - 0.5) / (fADC x CADC x ln(2^14)) - RADC, CADC 7 pF max, RADC 6 kOhm max [V DS p.114, Table 65]
 *   [C] 55.5 / (25 MHz x 7 pF x 9.704) - 6 kOhm = 26.7 kOhm. The source is the 1 kOhm series resistor plus the
 *       F103 pin driver, so there is a margin of more than 20. (15 cycles would allow 2.5 kOhm.)
 * Conversion: 56 + 12 = 68 cycles [V RM p.222, 11.5] = 2.72 us [C], far below the 10 us between two triggers. */
#define ADC_SMP_CODE        3U
#define ADC_SMP_CYCLES      56U
#define ADC_CONV_CYCLES     (ADC_SMP_CYCLES + 12U + 3U)     /* + 2 ADCCLK + 1 PCLK2 trigger latency
                                                               [V DS p.115, Table 65 and note 5], rounded up */

#if VCO_IN_HZ < 1000000U || VCO_IN_HZ > 2000000U || VCO_HZ < 100000000U || VCO_HZ > 432000000U
#error "PLL outside the VCO limits of RM0383 p.106"
#endif
#if SYSCLK_HZ > 100000000U || PCLK1_HZ > 50000000U || PCLK2_HZ > 100000000U
#error "SYSCLK and PCLK2 max 100 MHz, PCLK1 max 50 MHz (RM0383 p.95)"
#endif
#if ADCCLK_HZ < 600000U || ADCCLK_HZ > 36000000U
#error "ADCCLK outside 0.6 to 36 MHz (DS10314 p.114, Table 65)"
#endif
#if TRIGGER_TICKS * SAMPLE_RATE_HZ != TIM2CLK_HZ
#error "SAMPLE_RATE_HZ is not an exact division of the timer clock"
#endif
#if ADC_CONV_CYCLES >= ADCCLK_HZ / SAMPLE_RATE_HZ
#error "the conversion does not end before the next trigger"
#endif
#if SAMPLE_RATE_HZ > 333333U
#error "the first trigger comes before the ADC is stable: tSTAB 3 us (DS10314 p.115, Table 65)"
#endif
#if BUFFER_SAMPLES < 2U || BUFFER_SAMPLES > 65535U
#error "the DMA counter has 16 bits (RM0383 p.194)"
#endif

#endif
