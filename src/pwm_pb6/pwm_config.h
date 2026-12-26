/*
 * All numbers of the PB6 PWM env in one place. Change PWM_FREQ_HZ and PWM_DUTY_PERCENT here;
 * PSC, ARR and CCR1 follow, and values that cannot be produced exactly stop the build.
 * Pages: RM0008 Rev 21. Labels: [V] document, [C] calculated, [A] assumption.
 */
#ifndef PWM_CONFIG_H
#define PWM_CONFIG_H

/* What the user may change */
#define PWM_FREQ_HZ         1000U       /* [A] ticket T-001 */
#define PWM_DUTY_PERCENT    50U         /* [A] ticket T-001; 0..100 */

/* Clock tree, as programmed in clock_init() */
#define HSE_HZ              8000000U    /* [A] crystal marking not read; a 1 kHz reading confirms it */
#define PLL_MUL             9U          /* PLLMUL = 0111 [V p.102, 7.3.2] */
#define APB1_DIV            2U          /* PPRE1 = 100 [V p.103, 7.3.2] */

#define SYSCLK_HZ           (HSE_HZ * PLL_MUL)              /* [C] 8 MHz x 9 = 72 MHz */
#define PCLK1_HZ            (SYSCLK_HZ / APB1_DIV)          /* [C] 72 MHz / 2 = 36 MHz (AHB prescaler 1) */
#define TIM4CLK_HZ          (PCLK1_HZ * 2U)                 /* [C] 36 MHz x 2 = 72 MHz: timer clock is
                                                               2 x PCLK1 when APB1 prescaler != 1 [V p.94, 7.2] */

/* f_PWM = TIM4CLK / ((PSC + 1) x (ARR + 1)): prescaler [V p.419, 15.4.11], counts 0..ARR [V p.369, 15.3.2]
 * [C] 72 000 000 / 1000 = 72 000 timer clocks per period, more than the 16-bit counter's 65 536,
 *     so PSC = 1 (smallest that fits, best duty resolution): 36 MHz counter clock, 36 000 counts, ARR = 35 999.
 * [C] CCR1 = 36 000 x 50 / 100 = 18 000: high while CNT < CCR1 [V p.414, 15.4.7]. */
#define PWM_TICKS           (TIM4CLK_HZ / PWM_FREQ_HZ)
#define PWM_PSC             ((PWM_TICKS - 1U) / 65536U)
#define PWM_COUNTS          (PWM_TICKS / (PWM_PSC + 1U))
#define PWM_ARR             (PWM_COUNTS - 1U)
#define PWM_CCR1            (PWM_COUNTS * PWM_DUTY_PERCENT / 100U)

#if SYSCLK_HZ > 72000000U || PCLK1_HZ > 36000000U
#error "SYSCLK max 72 MHz (RM0008 p.102), PCLK1 max 36 MHz (p.103)"
#endif
#if (PWM_PSC + 1U) * PWM_COUNTS * PWM_FREQ_HZ != TIM4CLK_HZ
#error "PWM_FREQ_HZ is not an exact division of the timer clock"
#endif
#if PWM_PSC > 65535U || PWM_CCR1 > 65535U
#error "PSC or CCR1 does not fit in 16 bits"
#endif
#if PWM_DUTY_PERCENT > 100U || (PWM_COUNTS * PWM_DUTY_PERCENT) % 100U != 0U
#error "PWM_DUTY_PERCENT is above 100 or not an exact number of counts"
#endif

#endif
