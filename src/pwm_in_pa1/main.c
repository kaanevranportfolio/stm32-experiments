/*
 * T-003: measures period and high time of the T-001 PWM on PA1 with TIM5 in PWM input mode, STM32F411CE, register
 * level: only the CMSIS device header, no HAL calls.
 * PA1 = TIM5_CH2 (AF02) [DS10314 p.48, Table 9]; TIM5 has 32 bits [p.313, 13.2]. Both channels listen to PA1 (TI2):
 *   channel 2, rising edge:  CCR2 = period, and the same edge sets the counter to 0
 *   channel 1, falling edge: CCR1 = high time
 * Pages and sections: RM0383 Rev 4 unless another document is named. Numbers: capture_config.h.
 * SysTick is never enabled here, so no SysTick_Handler is needed (CLAUDE.md gotcha 6).
 * SystemInit() of the CMSIS startup writes no RCC register, so after reset the clock is HSI 16 MHz [p.45, 3.4.1].
 */
#include <stdint.h>
#include "stm32f4xx.h"
#include "capture_config.h"

#define READY_TIMEOUT   1000000U        /* loop passes, far above any start-up time [A] */

/* Results, for Cortex Live Watch. One count = 10 ns. All are 0 while there is no signal. */
volatile uint32_t period_counts;        /* last period, offset included */
volatile uint32_t high_counts;          /* last high time, offset included */
volatile float    pwm_freq_hz;          /* mean over the last full window of PERIODS_PER_WINDOW periods */
volatile float    pwm_duty_percent;     /* same window */
volatile uint32_t period_min_counts;    /* same window */
volatile uint32_t period_max_counts;    /* same window */

/* State */
volatile uint32_t capture_count;        /* good periods; must keep rising */
volatile uint32_t no_signal = 1U;       /* 1 = no rising edge within NO_SIGNAL_TIMEOUT_MS (also at 0 % and 100 % duty) */
volatile uint32_t overcapture_flag;     /* 1 = at least one period was not read in time; kept until reset.
                                           Halting the CPU with the debugger also sets it: the timer runs on. */
volatile uint32_t overcapture_count;
volatile uint32_t clock_error;          /* 0 = fine; 1 = HSE, 2 = PLL, 3 = voltage scale, 4 = clock switch not ready */

/* Window being filled */
static uint64_t period_sum;
static uint64_t high_sum;
static uint32_t window_min;
static uint32_t window_max;
static uint32_t window_periods;

static int wait_set(volatile const uint32_t *reg, uint32_t mask, uint32_t value)
{
    for (uint32_t n = 0; n < READY_TIMEOUT; n++) {
        if ((*reg & mask) == value) {
            return 1;
        }
    }
    return 0;
}

/* The clock setup of T-002 (src/adc_pa1/main.c), copied so that the T-002 env stays as it is. */
static uint32_t clock_init(void)
{
    /* RCC_CR: HSEON (bit 16) = 1, wait for HSERDY (bit 17) [p.104, 6.3.1] */
    RCC->CR |= RCC_CR_HSEON;
    if (!wait_set(&RCC->CR, RCC_CR_HSERDY, RCC_CR_HSERDY)) {
        return 1;
    }

    /* RCC_APB1ENR: PWREN (bit 28) = 1 [p.120, 6.3.11]; read back, errata delay after a clock enable [ES0287 p.9, 2.2.7] */
    RCC->APB1ENR |= RCC_APB1ENR_PWREN;
    (void)RCC->APB1ENR;
    /* PWR_CR: VOS = 11, scale 1 for HCLK up to 100 MHz; writable only while the PLL is off [p.86, 5.4.1] */
    PWR->CR |= PWR_CR_VOS;

    /* RCC_PLLCFGR, PLL still off as required [p.105-106, 6.3.2]: PLLSRC = 1 (HSE), PLLM = 25, PLLN = 200,
     * PLLP = 00 (/2). PLLQ keeps its reset value 4: its 48 MHz output is not used. */
    RCC->PLLCFGR = (RCC->PLLCFGR & ~(RCC_PLLCFGR_PLLM | RCC_PLLCFGR_PLLN | RCC_PLLCFGR_PLLP))
                 | RCC_PLLCFGR_PLLSRC
                 | (PLL_M << RCC_PLLCFGR_PLLM_Pos)
                 | (PLL_N << RCC_PLLCFGR_PLLN_Pos)
                 | ((PLL_P / 2U - 1U) << RCC_PLLCFGR_PLLP_Pos);

    /* RCC_CR: PLLON (bit 24) = 1, wait for PLLRDY (bit 25) [p.103, 6.3.1] */
    RCC->CR |= RCC_CR_PLLON;
    if (!wait_set(&RCC->CR, RCC_CR_PLLRDY, RCC_CR_PLLRDY)) {
        return 2;
    }
    /* PWR_CSR: wait for VOSRDY (bit 14) [p.88, 5.4.2]; the new scale is active only with the PLL on [p.86, 5.4.1] */
    if (!wait_set(&PWR->CSR, PWR_CSR_VOSRDY, PWR_CSR_VOSRDY)) {
        return 3;
    }

    /* FLASH_ACR: LATENCY = 3 wait states for 90 < HCLK <= 100 MHz at 2.7 to 3.6 V [p.45, Table 5], written before the
     * clock is raised and read back [p.45, 3.4.1]. ICEN and DCEN on, PRFTEN off as in T-002 [p.59, 3.8.1]. */
    FLASH->ACR = FLASH_ACR_ICEN | FLASH_ACR_DCEN | (3U << FLASH_ACR_LATENCY_Pos);
    (void)FLASH->ACR;

    /* RCC_CFGR: PPRE1 = 100 (HCLK / 2), PPRE2 = 0xx (HCLK) [p.108, 6.3.3], HPRE = 0xxx (not divided) [p.109, 6.3.3] */
    RCC->CFGR = (RCC->CFGR & ~(RCC_CFGR_PPRE1 | RCC_CFGR_PPRE2 | RCC_CFGR_HPRE)) | (4U << RCC_CFGR_PPRE1_Pos);
    /* RCC_CFGR: SW = 10 (PLL), wait for SWS = 10 [p.109, 6.3.3] */
    RCC->CFGR = (RCC->CFGR & ~RCC_CFGR_SW) | (2U << RCC_CFGR_SW_Pos);
    if (!wait_set(&RCC->CFGR, RCC_CFGR_SWS, 2U << RCC_CFGR_SWS_Pos)) {
        return 4;
    }
    return 0;
}

static void capture_init(void)
{
    /* RCC_AHB1ENR: GPIOAEN (bit 0) [p.119, 6.3.9]; RCC_APB1ENR: TIM5EN (bit 3) [p.120, 6.3.11];
     * read back: errata delay after a clock enable [ES0287 p.9, 2.2.7] */
    RCC->AHB1ENR |= RCC_AHB1ENR_GPIOAEN;
    RCC->APB1ENR |= RCC_APB1ENR_TIM5EN;
    (void)RCC->AHB1ENR;
    (void)RCC->APB1ENR;

    /* GPIOA_PUPDR: PUPDR1 = 10 (pull-down) [p.159-160, 8.4.4], so that an open wire reads as "no signal".
     * 30 to 50 kOhm [DS10314 p.99, Table 53] against the 1 kOhm series resistor: at least 0.96 x the high level [C],
     * above the 0.7 x VDD that the input needs [DS10314 p.98, Table 53]. */
    GPIOA->PUPDR = (GPIOA->PUPDR & ~GPIO_PUPDR_PUPD1) | (2U << GPIO_PUPDR_PUPD1_Pos);
    /* GPIOA_AFRL: AFRL1 = 0010 (AF2 = TIM5_CH2) [p.162, 8.4.9; DS10314 p.48, Table 9], before the pin is switched */
    GPIOA->AFR[0] = (GPIOA->AFR[0] & ~GPIO_AFRL_AFSEL1) | (2U << GPIO_AFRL_AFSEL1_Pos);
    /* GPIOA_MODER: MODER1 = 10 (alternate function) [p.158, 8.4.1] */
    GPIOA->MODER = (GPIOA->MODER & ~GPIO_MODER_MODER1) | (2U << GPIO_MODER_MODER1_Pos);

    /* TIM5_CR1: URS = 1, so UIF means counter overflow only, not the reset by each rising edge [p.351, 13.4.1;
     * p.357, 13.4.5]. DIR = 0 (up), CKD = 00, CEN = 0 for now [p.350-351, 13.4.1]. */
    TIM5->CR1 = TIM_CR1_URS;
    /* TIM5_PSC = 0: counter clock = timer clock [p.364, 13.4.11]. TIM5_ARR: overflow = timeout [p.364, 13.4.12] */
    TIM5->PSC = 0U;
    TIM5->ARR = TIMEOUT_ARR;

    /* TIM5_CCMR1, written while CC1E = CC2E = 0 [p.360, 13.4.7]: CC2S = 01 (IC2 on TI2), CC1S = 10 (IC1 on TI2),
     * no capture prescaler. IC2F filters TI2 for both channels: channel 1 takes TI2F from channel 2
     * [p.328, Figure 112]. */
    TIM5->CCMR1 = (INPUT_FILTER_CODE << TIM_CCMR1_IC2F_Pos)
                | (1U << TIM_CCMR1_CC2S_Pos)
                | (2U << TIM_CCMR1_CC1S_Pos);
    /* TIM5_CCER: CC2NP/CC2P = 00 (rising), CC1NP/CC1P = 01 (falling) [p.363, 13.4.9]; captures still off */
    TIM5->CCER = TIM_CCER_CC1P;
    /* TIM5_SMCR: TS = 110 (TI2FP2) while SMS = 000, then SMS = 100 (reset mode) [p.354, 13.4.3; p.331, 13.3.6] */
    TIM5->SMCR = 6U << TIM_SMCR_TS_Pos;
    TIM5->SMCR |= 4U << TIM_SMCR_SMS_Pos;

    /* TIM5_EGR: UG = 1 clears the counter and loads the registers [p.358, 13.4.6] */
    TIM5->EGR = TIM_EGR_UG;
    /* TIM5_SR: all flags cleared by writing 0 [p.356, 13.4.5] */
    TIM5->SR = 0U;
    /* TIM5_CCER: CC1E = CC2E = 1 [p.363, 13.4.9]; TIM5_CR1: CEN = 1 [p.351, 13.4.1] */
    TIM5->CCER |= TIM_CCER_CC1E | TIM_CCER_CC2E;
    TIM5->CR1 |= TIM_CR1_CEN;
}

static void window_restart(void)
{
    period_sum = 0U;
    high_sum = 0U;
    window_min = 0xFFFFFFFFU;
    window_max = 0U;
    window_periods = 0U;
}

static void window_add(uint32_t period, uint32_t high)
{
    period_sum += period;
    high_sum += high;
    if (period < window_min) { window_min = period; }
    if (period > window_max) { window_max = period; }
    window_periods++;

    if (window_periods == PERIODS_PER_WINDOW) {
        double sum = (double)period_sum;
        /* the periods follow each other without a gap, so their sum is exact to one count */
        pwm_freq_hz = (float)((double)TIM5CLK_HZ * (double)PERIODS_PER_WINDOW / sum);
        pwm_duty_percent = (float)(100.0 * (double)high_sum / sum);
        period_min_counts = window_min;
        period_max_counts = window_max;
        window_restart();
    }
}

int main(void)
{
    uint32_t skip = 1U;     /* the first capture after the start or after a timeout is not a whole period */

    clock_error = clock_init();
    if (clock_error != 0U) {
        while (1) {
            /* no measurement rather than one with a wrong time base; read clock_error */
        }
    }
    window_restart();
    capture_init();

    while (1) {
        /* TIM5_SR: UIF (bit 0) [p.357, 13.4.5], CC2IF (bit 2) [p.356, 13.4.5] */
        uint32_t status = TIM5->SR;

        if (status & TIM_SR_UIF) {
            /* overflow: no rising edge within the timeout. Flags are cleared by writing 0, 1 has no effect
             * [p.356, 13.4.5, rc_w0]. A capture seen in the same pass came after the overflow, so it is skipped too. */
            TIM5->SR = ~TIM_SR_UIF;
            skip = 1U;
            window_restart();
            period_counts = 0U;
            high_counts = 0U;
            pwm_freq_hz = 0.0f;
            pwm_duty_percent = 0.0f;
            period_min_counts = 0U;
            period_max_counts = 0U;
            no_signal = 1U;
        }

        if (status & TIM_SR_CC2IF) {
            /* TIM5_CCR2, TIM5_CCR1: reading clears CC2IF and CC1IF [p.357, 13.4.5; p.365, 13.4.13 and 13.4.14].
             * Data first, overcapture flags after it [p.330, 13.3.5]. */
            uint32_t period = TIM5->CCR2 + CAPTURE_OFFSET_COUNTS;
            uint32_t high = TIM5->CCR1 + CAPTURE_OFFSET_COUNTS;
            /* TIM5_SR: CC1OF (bit 9), CC2OF (bit 10) [p.356, 13.4.5] */
            uint32_t over = TIM5->SR & (TIM_SR_CC1OF | TIM_SR_CC2OF);

            if (over != 0U) {
                /* a period was lost, or the two values belong to different periods: start the window again */
                TIM5->SR = ~(TIM_SR_CC1OF | TIM_SR_CC2OF);
                overcapture_flag = 1U;
                overcapture_count++;
                window_restart();
            } else if (skip == 0U) {
                period_counts = period;
                high_counts = high;
                window_add(period, high);
                capture_count++;
                no_signal = 0U;
            }
            skip = 0U;
        }
    }
}
