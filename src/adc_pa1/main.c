/*
 * T-002: samples the T-001 PWM on PA1 (ADC1 channel 1), STM32F411CE, register level: only the CMSIS device header,
 * no HAL calls. TIM2 sets the sampling rate, DMA2 stream 0 fills the buffer, the CPU then calculates the results.
 * Pages and sections: RM0383 Rev 4 unless another document is named. Numbers: adc_config.h.
 * SysTick is never enabled here, so no SysTick_Handler is needed (CLAUDE.md gotcha 6).
 * SystemInit() of the CMSIS startup writes no RCC register, so after reset the clock is HSI 16 MHz [p.45, 3.4.1].
 */
#include <stdint.h>
#include "stm32f4xx.h"
#include "adc_config.h"

#define READY_TIMEOUT   1000000U        /* loop passes, far above any start-up time and above one capture [A] */

/* Results, for Cortex Live Watch. ADC values are in counts: 4095 = VDDA of the F411. */
volatile float    pwm_mean;             /* mean over whole periods (whole buffer when no PWM is found) */
volatile uint32_t pwm_min;
volatile uint32_t pwm_max;
volatile float    pwm_duty_percent;     /* over whole periods; 0 when no PWM is found */
volatile float    pwm_freq_hz;          /* 0 when no PWM is found */
volatile uint32_t period_count;         /* whole periods used; 0 = no PWM found, duty and frequency mean nothing */
volatile uint32_t capture_count;        /* good captures; must keep rising */

/* Errors */
volatile uint32_t clock_error;          /* 0 = fine; 1 = HSE, 2 = PLL, 3 = voltage scale, 4 = clock switch not ready */
volatile uint32_t capture_error;        /* last capture error, kept: 1 = ADC overrun, 2 = DMA transfer error, 3 = timeout */
volatile uint32_t capture_error_count;

volatile uint16_t sample_buffer[BUFFER_SAMPLES];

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
     * clock is raised and read back [p.45, 3.4.1]. ICEN and DCEN on, PRFTEN off [p.59, 3.8.1]: the errata setting for
     * the least ADC noise [ES0287 p.9, 2.2.8]. */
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

static void sampling_init(void)
{
    /* RCC_AHB1ENR: GPIOAEN (bit 0) [p.119, 6.3.9], DMA2EN (bit 22) [p.118, 6.3.9] */
    RCC->AHB1ENR |= RCC_AHB1ENR_GPIOAEN | RCC_AHB1ENR_DMA2EN;
    /* RCC_APB2ENR: ADC1EN (bit 8) [p.123, 6.3.12]. On before TIM2 gives its first trigger, or the
     * triggering may fail [ES0287 p.14, 2.6.2; RM p.352, 13.4.2] */
    RCC->APB2ENR |= RCC_APB2ENR_ADC1EN;
    /* RCC_APB1ENR: TIM2EN (bit 0) [p.121, 6.3.11] */
    RCC->APB1ENR |= RCC_APB1ENR_TIM2EN;
    /* read back: errata delay after a clock enable [ES0287 p.9, 2.2.7] */
    (void)RCC->AHB1ENR;
    (void)RCC->APB2ENR;
    (void)RCC->APB1ENR;

    /* GPIOA_MODER: MODER1 = 11 (analog) [p.158, 8.4.1]. PA1 = ADC1_1 [DS10314 p.41, Table 8].
     * No pull-up or pull-down after reset [p.159, 8.4.4]. */
    GPIOA->MODER |= 3U << GPIO_MODER_MODER1_Pos;

    /* TIM2, stopped until capture() starts it. PSC = 0 and ARR [p.364, 13.4.11 and 13.4.12] */
    TIM2->PSC = 0U;
    TIM2->ARR = TRIGGER_ARR;
    /* TIM2_EGR: UG = 1 loads PSC and ARR [p.358, 13.4.6; p.316, 13.3.2]. This also gives a TRGO pulse; the ADC
     * ignores it because its trigger is still off (EXTEN = 00). */
    TIM2->EGR = TIM_EGR_UG;
    /* TIM2_CR2: MMS = 010, every update event gives a TRGO pulse [p.352, 13.4.2] */
    TIM2->CR2 = 2U << TIM_CR2_MMS_Pos;

    /* ADC_CCR: ADCPRE = 01 (PCLK2 / 4) [p.240, 11.12.15] */
    ADC1_COMMON->CCR = 1U << ADC_CCR_ADCPRE_Pos;
    /* ADC_SMPR2: SMP1 = 011 (56 cycles) [p.234, 11.12.4 and 11.12.5] */
    ADC1->SMPR2 = ADC_SMP_CODE << ADC_SMPR2_SMP1_Pos;
    /* ADC_SQR1: L = 0000 (one conversion) [p.236, 11.12.9]; ADC_SQR3: SQ1 = channel 1 [p.237, 11.12.11] */
    ADC1->SQR1 = 0U;
    ADC1->SQR3 = 1U << ADC_SQR3_SQ1_Pos;
    /* ADC_CR1: RES = 00 (12 bits) [p.230, 11.12.2], no scan, no interrupts [p.231, 11.12.2] */
    ADC1->CR1 = 0U;
    /* ADC_CR2: EXTEN = 01 (rising edge), EXTSEL = 0110 (TIM2 TRGO) [p.232, 11.12.3], ALIGN = 0 (right),
     * DDS = 0 (no DMA request after the last transfer) [p.233, 11.12.3], CONT = 0, ADON = 1 [p.234, 11.12.3].
     * Stable after 3 us at most [DS10314 p.115, Table 65]; the first trigger comes one TIM2 period (10 us) later. */
    ADC1->CR2 = (1U << ADC_CR2_EXTEN_Pos) | (6U << ADC_CR2_EXTSEL_Pos) | ADC_CR2_ADON;
}

/* Fills the buffer once. Returns 0, or the capture_error code. */
static uint32_t capture(void)
{
    uint32_t error = 3;

    /* DMA2_S0CR: EN = 0, then wait until it reads 0 [p.185, 9.3.17 step 1] */
    DMA2_Stream0->CR &= ~DMA_SxCR_EN;
    if (!wait_set(&DMA2_Stream0->CR, DMA_SxCR_EN, 0U)) {
        return error;
    }
    /* ADC_CR2: DMA = 0, set to 1 again below, needed for each new transfer [p.225, 11.8.1] */
    ADC1->CR2 &= ~ADC_CR2_DMA;
    /* ADC_SR: all flags are cleared by writing 0, also OVR [p.229, 11.12.1] */
    ADC1->SR = 0U;
    /* DMA2_LIFCR: clear all stream 0 flags before EN = 1 [p.190, 9.5.3; p.194, 9.5.5 note] */
    DMA2->LIFCR = DMA_LIFCR_CTCIF0 | DMA_LIFCR_CHTIF0 | DMA_LIFCR_CTEIF0 | DMA_LIFCR_CDMEIF0 | DMA_LIFCR_CFEIF0;

    /* DMA2_S0PAR: ADC_DR [p.195, 9.5.7; p.239, 11.12.14]; DMA2_S0M0AR: buffer [p.195, 9.5.8]; DMA2_S0NDTR [p.194, 9.5.6] */
    DMA2_Stream0->PAR = (uint32_t)&ADC1->DR;
    DMA2_Stream0->M0AR = (uint32_t)sample_buffer;
    DMA2_Stream0->NDTR = BUFFER_SAMPLES;
    /* DMA2_S0CR: CHSEL = 000, ADC1 on DMA2 stream 0 [p.191, 9.5.5; p.171, Table 28]; MSIZE = PSIZE = 01 (16 bits),
     * MINC = 1 [p.192, 9.5.5]; PINC = 0, CIRC = 0, DIR = 00 (peripheral to memory) [p.193, 9.5.5].
     * DMA2_S0FCR keeps its reset value: DMDIS = 0, direct mode [p.196, 9.5.10]. */
    DMA2_Stream0->CR = (1U << DMA_SxCR_MSIZE_Pos) | (1U << DMA_SxCR_PSIZE_Pos) | DMA_SxCR_MINC;
    /* DMA2_S0CR: EN = 1 [p.186, 9.3.17 step 10] */
    DMA2_Stream0->CR |= DMA_SxCR_EN;
    /* ADC_CR2: DMA = 1 [p.233, 11.12.3] */
    ADC1->CR2 |= ADC_CR2_DMA;

    /* TIM2_CNT = 0 [p.364, 13.4.10], TIM2_CR1: CEN = 1 [p.351, 13.4.1]: from here the hardware samples alone */
    TIM2->CNT = 0U;
    TIM2->CR1 = TIM_CR1_CEN;

    for (uint32_t n = 0; n < READY_TIMEOUT; n++) {
        /* DMA2_LISR: TEIF0 (bit 3), TCIF0 (bit 5) [p.188, 9.5.1]; ADC_SR: OVR (bit 5) [p.229, 11.12.1] */
        uint32_t dma = DMA2->LISR;
        if (ADC1->SR & ADC_SR_OVR) {
            error = 1;
            break;
        }
        if (dma & DMA_LISR_TEIF0) {
            error = 2;
            break;
        }
        if (dma & DMA_LISR_TCIF0) {
            error = 0;
            break;
        }
    }
    /* TIM2_CR1: CEN = 0 [p.351, 13.4.1] */
    TIM2->CR1 = 0U;
    return error;
}

/* Rising edges are searched with hysteresis at 1/4 and 3/4 of the swing. Mean, duty and frequency use the samples from
 * the first rising edge up to the last one (not included), which is a whole number of periods. */
static void analyse(void)
{
    uint32_t min = 0xFFFFU, max = 0U, total = 0U;

    for (uint32_t i = 0; i < BUFFER_SAMPLES; i++) {
        uint32_t s = sample_buffer[i];
        total += s;
        if (s < min) { min = s; }
        if (s > max) { max = s; }
    }

    uint32_t swing = max - min;
    uint32_t rises = 0U, first = 0U, last = 0U;
    uint32_t sum = 0U, high = 0U;               /* since the first rising edge */
    uint32_t sum_last = 0U, high_last = 0U;     /* the same, up to the last rising edge */

    if (swing >= MIN_SWING_COUNTS) {
        uint32_t low_level = min + swing / 4U;
        uint32_t high_level = max - swing / 4U;
        uint32_t is_high = sample_buffer[0] >= min + swing / 2U;

        for (uint32_t i = 0; i < BUFFER_SAMPLES; i++) {
            uint32_t s = sample_buffer[i];
            if (!is_high && s >= high_level) {
                is_high = 1U;
                if (rises == 0U) { first = i; }
                rises++;
                last = i;
                sum_last = sum;
                high_last = high;
            } else if (is_high && s <= low_level) {
                is_high = 0U;
            }
            if (rises > 0U) {
                sum += s;
                high += is_high;
            }
        }
    }

    pwm_min = min;
    pwm_max = max;
    if (rises >= 2U) {
        float span = (float)(last - first);
        pwm_mean = (float)sum_last / span;
        pwm_duty_percent = 100.0f * (float)high_last / span;
        pwm_freq_hz = (float)(rises - 1U) * (float)SAMPLE_RATE_HZ / span;
        period_count = rises - 1U;
    } else {
        pwm_mean = (float)total / (float)BUFFER_SAMPLES;
        pwm_duty_percent = 0.0f;
        pwm_freq_hz = 0.0f;
        period_count = 0U;
    }
}

int main(void)
{
    clock_error = clock_init();
    if (clock_error != 0U) {
        while (1) {
            /* no sampling rather than a wrong sampling rate; read clock_error */
        }
    }
    sampling_init();
    while (1) {
        uint32_t error = capture();
        if (error == 0U) {
            analyse();
            capture_count++;
        } else {
            capture_error = error;
            capture_error_count++;
        }
    }
}
