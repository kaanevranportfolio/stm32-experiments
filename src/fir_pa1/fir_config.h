/*
 * All numbers of the PA1 filter env in one place; values that cannot work stop the build.
 * Pages: RM = RM0383 Rev 4, DS = DS10314 Rev 8 (STM32F411xC/xE).
 * Labels: [V] document, [C] calculated, [A] assumption.
 */
#ifndef FIR_CONFIG_H
#define FIR_CONFIG_H

#include "fir_coeffs.h"          /* written by scripts/fir_design.py */

/* What the user may change */
#define SAMPLE_RATE_HZ      100000U     /* [A] ticket T-005; the filter is designed for this rate */
#define FFT_LENGTH          1024U       /* [A] ticket T-005; 512, 1024 or 2048 (tables in cmsis_dsp.c) */
#define HARMONICS           9U          /* highest harmonic that is reported */
#define MIN_FUND_COUNTS     200.0f      /* [A] a peak below this (about 0.16 V) is not taken as a signal */
#define FIRST_PEAK_BIN      3U          /* [C] the rest of the mean, spread by the window, sits in bins 0 and 1; the
                                           search starts at 3 so that its lower neighbour is clean too */
#define SNAPSHOT_SECONDS    10U         /* [A] a snapshot for reading out stays this long; below 42 s (TIM5 wraps) */

/* Read this in Live Watch: 411005 = the T-005 build runs on the F411 */
#define FIRMWARE_ID         411005U

/* Block and filter delay [C]
 * The first FIR_TAPS - 1 = 198 outputs still contain samples from before the block and are not used. FIR_NUM_TAPS = 200
 * more samples than the FFT needs leave 1024 valid outputs; 1224 is a multiple of 4, the step of the unrolled filters.
 * Output n belongs to input n - 99 (linear phase), so the unfiltered FFT block starts 99 samples earlier: both spectra
 * show the same piece of the signal. */
#define SAMPLE_COUNT        (FFT_LENGTH + FIR_NUM_TAPS)
#define FIRST_VALID         FIR_NUM_TAPS
#define FIRST_RAW           (FIRST_VALID - FIR_DELAY_SAMPLES)

/* q15 scaling [C]
 * Input: sample - 2048, one q15 step per ADC count, so nothing of the 12 bits is lost and nothing is rounded.
 * Coefficients: stored times 8, so their rounding error is 8 times smaller. Output: 8 steps per count.
 *   fundamental of a 0 to 4095 square wave: 2607 x 8 = 20 856 of 32 767, headroom 1.57 = 3.9 dB
 *   largest possible output for any input:  2048 x sum of |b| = 22 711, headroom 1.44 = 3.2 dB; it cannot saturate
 * With 16 steps per count (input shifted to full scale) the fundamental would need 41 711 and overflow. */
#define ADC_MID             2048
#define Q15_STEPS_PER_COUNT FIR_Q15_GAIN

/* Bins [C]: width 100 000 / 1024 = 97.65625 Hz, FFT block 1024 / 100 000 = 10.24 ms.
 * 1 kHz = bin 10.24, between bins 10 and 11.
 *
 * Window: Hann, periodic form w[i] = 0.5 - 0.5 cos(2 pi i / N). [C], from its Fourier transform:
 *   - its mean (coherent gain) is 0.5, so a sine of amplitude A on a bin gives |X| = A x N / 2 x 0.5 = A x N / 4
 *   - a sine d bins beside a bin (|d| <= 0.5) reads lower there by W(d) = sin(pi d) / (pi d (1 - d^2)):
 *     W(0.24) = 0.9634, so bin 10 shows 3.7 % too little; the worst case is W(0.5) = 0.8488
 *   - it covers 4 bins; with r = |X[next]| / |X[peak]| the distance is d = (2 r - 1) / (r + 1) */
#define HANN_GAIN           0.5f
#define BIN_HZ              ((float)SAMPLE_RATE_HZ / (float)FFT_LENGTH)
#define COUNTS_PER_X        (2.0f / ((float)FFT_LENGTH * HANN_GAIN))    /* [C] |X| -> amplitude in counts */

/* Clock tree, as programmed in clock_init(); same values as T-002 (src/adc_pa1) */
#define HSE_HZ              25000000U   /* [A] crystal marking not read; the T-002 readings support it */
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
#define TIMCLK_HZ           (PCLK1_HZ * 2U)                 /* [C] TIM2 and TIM5: 2 x 50 = 100 MHz, 2 x PCLK1 when the
                                                               APB1 prescaler is not 1 and TIMPRE = 0 [V RM p.95, 6.2] */
#define ADCCLK_HZ           (PCLK2_HZ / ADC_DIV)            /* [C] 100 / 4 = 25 MHz; limit 0.6 to 36 MHz at
                                                               VDDA 2.4 to 3.6 V [V DS p.114, Table 65] */

/* Trigger: one TIM2 update event per sample [V RM p.364, 13.4.11 and 13.4.12; counts 0..ARR: p.316, 13.3.2]
 * [C] 100 000 000 / 100 000 = 1000 timer clocks per sample, ARR = 999. */
#define TRIGGER_TICKS       (TIMCLK_HZ / SAMPLE_RATE_HZ)
#define TRIGGER_ARR         (TRIGGER_TICKS - 1U)

/* Sampling time as in T-002: SMP = 011, 56 ADCCLK cycles [V RM p.234, 11.12.4] = 2.24 us [C]; good for a source of up to
 * 26.7 kOhm [C, V DS p.116, Equation 1], here 1 kOhm plus the F103 pin driver. */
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
#if TIMCLK_HZ != SYSCLK_HZ
#error "TIM5 counts CPU cycles only while its clock equals HCLK"
#endif
#if ADCCLK_HZ < 600000U || ADCCLK_HZ > 36000000U
#error "ADCCLK outside 0.6 to 36 MHz (DS10314 p.114, Table 65)"
#endif
#if TRIGGER_TICKS * SAMPLE_RATE_HZ != TIMCLK_HZ
#error "SAMPLE_RATE_HZ is not an exact division of the timer clock"
#endif
#if ADC_CONV_CYCLES >= ADCCLK_HZ / SAMPLE_RATE_HZ
#error "the conversion does not end before the next trigger"
#endif
#if SAMPLE_RATE_HZ > 333333U
#error "the first trigger comes before the ADC is stable: tSTAB 3 us (DS10314 p.115, Table 65)"
#endif
#if FFT_LENGTH != 512U && FFT_LENGTH != 1024U && FFT_LENGTH != 2048U
#error "FFT_LENGTH: 512, 1024 or 2048; other lengths need their tables in cmsis_dsp.c"
#endif
#if SAMPLE_RATE_HZ != FIR_DESIGN_FS_HZ
#error "the filter was designed for another sample rate; change FS in scripts/fir_design.py and run it"
#endif
#if FIR_NUM_TAPS % 4U != 0U
#error "FIR_NUM_TAPS must be a multiple of 4 (block length; arm_fir_q15 itself needs an even number)"
#endif
#if (ADC_MID * FIR_Q15_ABS_SUM) / 32768 > 32767
#error "the q15 output can overflow; lower Q15_GAIN_LOG2 in scripts/fir_design.py"
#endif

#endif
