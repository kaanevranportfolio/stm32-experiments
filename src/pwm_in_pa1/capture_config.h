/*
 * All numbers of the PWM input capture env in one place; values that cannot work stop the build.
 * Pages: RM = RM0383 Rev 4, DS = DS10314 Rev 8 (STM32F411xC/xE).
 * Labels: [V] document, [C] calculated, [A] assumption.
 */
#ifndef CAPTURE_CONFIG_H
#define CAPTURE_CONFIG_H

/* What the user may change */
#define PERIODS_PER_WINDOW      100U    /* [A] periods per result: mean, min and max; 0.1 s at 1 kHz */
#define NO_SIGNAL_TIMEOUT_MS    1000U   /* [A] no rising edge for this long = no signal; also sets the lowest frequency */
#define INPUT_FILTER_CODE       3U      /* IC2F = 0011: 8 equal samples at the timer clock [V RM p.360, 13.4.7] = 80 ns [C].
                                           It delays both edges alike, so period and high time keep their length. */

/* Fixed offset: the counter is captured at the edge and set to 0 one count later, so a register holds one count less
 * than the time between the edges. In Figure 115 the counter runs 0, 1, 2, 3, 4 (5 counts) and CCR reads 4; the pulse
 * covers 0, 1, 2 (3 counts) and CCR reads 2 [V RM p.331, 13.3.6].
 * The input synchronisation delays capture and reset; RM p.341 (13.3.14) names it but gives no number of clocks. A delay
 * that is the same for every edge cancels. NOT VERIFIED on the chip: one count more or less here is 10 ppm at 1 kHz. */
#define CAPTURE_OFFSET_COUNTS   1U

/* Clock tree, as programmed in clock_init(); same values as T-002 (src/adc_pa1) */
#define HSE_HZ              25000000U   /* [A] crystal marking not read; the T-002 readings near 1000 Hz support it */
#define PLL_M               25U         /* [C] VCO input 25 / 25 = 1 MHz; allowed 1 to 2 MHz [V RM p.106, 6.3.2] */
#define PLL_N               200U        /* [C] VCO 1 x 200 = 200 MHz; allowed 100 to 432 MHz [V RM p.106, 6.3.2] */
#define PLL_P               2U          /* [C] SYSCLK 200 / 2 = 100 MHz; PLLP = 00 [V RM p.106, 6.3.2] */
#define APB1_DIV            2U          /* PPRE1 = 100 [V RM p.108, 6.3.3] */

#define VCO_IN_HZ           (HSE_HZ / PLL_M)
#define VCO_HZ              (VCO_IN_HZ * PLL_N)
#define SYSCLK_HZ           (VCO_HZ / PLL_P)            /* [C] 100 MHz = HCLK (HPRE not divided) */
#define PCLK1_HZ            (SYSCLK_HZ / APB1_DIV)      /* [C] 50 MHz */
#define TIM5CLK_HZ          (PCLK1_HZ * 2U)             /* [C] 2 x 50 = 100 MHz: 2 x PCLK1 when the APB1 prescaler is
                                                           not 1 and TIMPRE = 0 [V RM p.95, 6.2] */

/* Counter: PSC = 0, so one count = 1 / 100 MHz = 10 ns [C; RM p.364, 13.4.11].
 * Expected at 1 kHz and 50 % [C]: period 100 000 counts, high time 50 000 counts (registers: 99 999 and 49 999).
 * One count of one period = 10 ppm = 0.01 Hz; the mean of 100 periods in a row has steps of 0.0001 Hz.
 *
 * Lowest frequency [C]: the counter must not overflow within a period, so just above 1 / 1 s = 1 Hz with this timeout.
 *   With the full 32 bits (timeout 42.9 s) it would be 0.023 Hz.
 * Highest frequency: the timer input takes up to 50 MHz [V DS p.105, Table 57], and the filter needs each level for more
 *   than 80 ns. The program is the real limit: it must read every period before the next one. Its limit was not
 *   measured; above it overcapture_flag becomes 1. The step also grows: f x f / 100 MHz for one period. */
#define TIMEOUT_TICKS       (TIM5CLK_HZ / 1000U * NO_SIGNAL_TIMEOUT_MS)
#define TIMEOUT_ARR         (TIMEOUT_TICKS - 1U)        /* counts 0..ARR [V RM p.316, 13.3.2] */

#if VCO_IN_HZ < 1000000U || VCO_IN_HZ > 2000000U || VCO_HZ < 100000000U || VCO_HZ > 432000000U
#error "PLL outside the VCO limits of RM0383 p.106"
#endif
#if SYSCLK_HZ > 100000000U || PCLK1_HZ > 50000000U
#error "SYSCLK max 100 MHz, PCLK1 max 50 MHz (RM0383 p.95)"
#endif
#if NO_SIGNAL_TIMEOUT_MS < 1U || NO_SIGNAL_TIMEOUT_MS > 42949U
#error "the timeout must fit the 32-bit counter at 100 MHz: 1 to 42949 ms"
#endif
#if PERIODS_PER_WINDOW < 1U
#error "PERIODS_PER_WINDOW must be at least 1"
#endif
#if INPUT_FILTER_CODE > 15U
#error "IC2F has 4 bits (RM0383 p.360)"
#endif

#endif
