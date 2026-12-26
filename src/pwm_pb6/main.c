/*
 * T-001: PWM on PB6 (TIM4_CH1), STM32F103C8, register level: only the CMSIS device header, no HAL calls.
 * Pages and sections: RM0008 Rev 21 (low-, medium-, high-density chapters). Numbers: pwm_config.h.
 * SysTick is never enabled here, so no SysTick_Handler is needed (CLAUDE.md gotcha 6).
 * SystemInit() of the CMSIS startup writes no RCC register for this part, so after reset the clock is
 * HSI 8 MHz [p.97, 7.2.6].
 */
#include <stdint.h>
#include "stm32f1xx.h"
#include "pwm_config.h"

#define READY_TIMEOUT   1000000U        /* loop passes, far above any normal start-up time [A] */

/* 0 = running from the PLL; 1 = HSE, 2 = PLL, 3 = clock switch did not become ready.
 * On failure PB6 stays a floating input: no PWM rather than a wrong frequency. */
volatile uint32_t clock_error;

static int wait_set(volatile const uint32_t *reg, uint32_t mask, uint32_t value)
{
    for (uint32_t n = 0; n < READY_TIMEOUT; n++) {
        if ((*reg & mask) == value) {
            return 1;
        }
    }
    return 0;
}

static uint32_t clock_init(void)
{
    /* RCC_CR: HSEON (bit 16) = 1 [p.100, 7.3.1]; wait for HSERDY (bit 17) [p.99, 7.3.1] */
    RCC->CR |= RCC_CR_HSEON;
    if (!wait_set(&RCC->CR, RCC_CR_HSERDY, RCC_CR_HSERDY)) {
        return 1;
    }

    /* FLASH_ACR: LATENCY = 010, two wait states for 48 MHz < SYSCLK <= 72 MHz [p.60, 3.3.3].
     * Written before the clock is raised. */
    FLASH->ACR = (FLASH->ACR & ~FLASH_ACR_LATENCY) | (2U << FLASH_ACR_LATENCY_Pos);

    /* RCC_CFGR, PLL still off as PLLMUL, PLLXTPRE and PLLSRC require [p.102, 7.3.2]:
     * PLLSRC = 1 (HSE), PLLXTPRE = 0 (HSE not divided), PLLMUL = n - 2 (0111 = x9) [p.102, 7.3.2];
     * PPRE2 = 0xx (PCLK2 = HCLK) [p.102, 7.3.2]; PPRE1 = 100 (HCLK / 2), HPRE = 0xxx (not divided) [p.103, 7.3.2] */
    RCC->CFGR = (RCC->CFGR & ~(RCC_CFGR_PLLMULL | RCC_CFGR_PLLXTPRE | RCC_CFGR_PLLSRC |
                               RCC_CFGR_PPRE2 | RCC_CFGR_PPRE1 | RCC_CFGR_HPRE))
              | RCC_CFGR_PLLSRC
              | ((PLL_MUL - 2U) << RCC_CFGR_PLLMULL_Pos)
              | (4U << RCC_CFGR_PPRE1_Pos);

    /* RCC_CR: PLLON (bit 24) = 1, wait for PLLRDY (bit 25) [p.99, 7.3.1] */
    RCC->CR |= RCC_CR_PLLON;
    if (!wait_set(&RCC->CR, RCC_CR_PLLRDY, RCC_CR_PLLRDY)) {
        return 2;
    }

    /* RCC_CFGR: SW = 10 (PLL), wait for SWS = 10 [p.103, 7.3.2] */
    RCC->CFGR = (RCC->CFGR & ~RCC_CFGR_SW) | (2U << RCC_CFGR_SW_Pos);
    if (!wait_set(&RCC->CFGR, RCC_CFGR_SWS, 2U << RCC_CFGR_SWS_Pos)) {
        return 3;
    }
    return 0;
}

static void pwm_init(void)
{
    /* RCC_APB1ENR: TIM4EN (bit 2) = 1 [p.117, 7.3.8] */
    RCC->APB1ENR |= RCC_APB1ENR_TIM4EN;
    /* RCC_APB2ENR: IOPBEN (bit 3) = 1 [p.114, 7.3.7] */
    RCC->APB2ENR |= RCC_APB2ENR_IOPBEN;
    (void)RCC->APB2ENR;                 /* read back so both clocks run before the first access [A] */

    /* AFIO_MAPR is not touched: TIM4_REMAP = 0 after reset puts TIM4_CH1 on PB6 [p.178, Table 43; p.184-185, 9.4.2].
     * Its SWJ_CFG bits read as undefined [p.184, 9.4.2], so a read-modify-write could switch SWD off. */

    TIM4->PSC = PWM_PSC;                /* CK_CNT = f / (PSC + 1) [p.419, 15.4.11] */
    TIM4->ARR = PWM_ARR;                /* counter runs 0..ARR [p.369, 15.3.2; p.419, 15.4.12] */
    TIM4->CCR1 = PWM_CCR1;              /* high time in counts [p.419, 15.4.13] */

    /* TIM4_CCMR1: CC1S = 00 (output), OC1M = 110 (PWM mode 1), OC1PE = 1 (CCR1 preload) [p.414, 15.4.7] */
    TIM4->CCMR1 = (6U << TIM_CCMR1_OC1M_Pos) | TIM_CCMR1_OC1PE;
    /* TIM4_CCER: CC1P = 0 (active high), CC1E = 1 (output on) [p.418, 15.4.9] */
    TIM4->CCER = TIM_CCER_CC1E;
    /* TIM4_CR1: ARPE = 1 (ARR preload), CMS = 00 (edge-aligned), DIR = 0 (up) [p.404, 15.4.1] */
    TIM4->CR1 = TIM_CR1_ARPE;
    /* TIM4_EGR: UG = 1 loads the preloaded registers before the start [p.412, 15.4.6; required by p.387, 15.3.9] */
    TIM4->EGR = TIM_EGR_UG;
    /* TIM4_CR1: CEN = 1, counter on [p.405, 15.4.1] */
    TIM4->CR1 |= TIM_CR1_CEN;

    /* GPIOB_CRL, pin 6, last so that PB6 never drives an undefined level: CNF6 = 10 (alternate function push-pull),
     * MODE6 = 10 (output, 2 MHz) [p.171, 9.2.1]; push-pull AF required for a timer output [p.166, Table 23] */
    GPIOB->CRL = (GPIOB->CRL & ~(GPIO_CRL_CNF6 | GPIO_CRL_MODE6))
               | (2U << GPIO_CRL_CNF6_Pos) | (2U << GPIO_CRL_MODE6_Pos);
}

int main(void)
{
    clock_error = clock_init();
    if (clock_error == 0U) {
        pwm_init();
    }
    while (1) {
        /* the timer makes the PWM without the CPU */
    }
}
