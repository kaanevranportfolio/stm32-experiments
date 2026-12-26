/*
 * T-005: low-pass filter on the T-001 PWM at PA1 (ADC1 channel 1), STM32F411CE. TIM2 sets the sampling rate, DMA2
 * stream 0 fills one block (as in T-002). CMSIS-DSP filters it twice, in float on the FPU and in q15 with the integer
 * DSP instructions, and an FFT shows the harmonics before and after. Registers directly, no HAL calls.
 * Pages and sections: RM0383 Rev 4 unless another document is named. Numbers: fir_config.h.
 * TIM5 measures the filter times: its clock equals HCLK here, so one count is one CPU cycle.
 * SysTick is never enabled here, so no SysTick_Handler is needed (CLAUDE.md gotcha 6). No interrupts are used, so the
 * VDIV/VSQRT erratum [ES0287 p.5, 2.1.2] cannot occur.
 * SystemInit() of the CMSIS startup writes no RCC register, so after reset the clock is HSI 16 MHz [p.45, 3.4.1].
 */
#include <math.h>
#include <stdint.h>
#include "stm32f4xx.h"
#include "arm_math.h"
#include "fir_config.h"

#define READY_TIMEOUT   1000000U        /* loop passes, far above any start-up time and above one capture [A] */

/* Results, for Cortex Live Watch. Amplitudes are peak values in ADC counts: 4095 = VDDA of the F411. */
volatile uint32_t firmware_id;                      /* 411005 = this build is running */
volatile float    fund_freq_hz;                     /* fundamental before the filter; 0 = no signal */
/* [1] = fundamental, [2] to [9] = harmonics; [0] is not used */
volatile float    harmonics_before[HARMONICS + 1U];
volatile float    harmonics_float[HARMONICS + 1U];
volatile float    harmonics_q15[HARMONICS + 1U];
volatile uint32_t fir_float_cycles;                 /* CPU cycles of arm_fir_f32() for SAMPLE_COUNT samples */
volatile uint32_t fir_q15_cycles;                   /* the same for arm_fir_q15() */
volatile float    fir_float_us;
volatile float    fir_q15_us;
volatile uint32_t q15_saturated;                    /* 1 = an output reached the end of the q15 range; kept */
volatile uint32_t q15_peak;                         /* largest |output| of the last block in q15 steps, limit 32767 */
volatile uint32_t block_count;                      /* good blocks; must keep rising */

/* One whole block that stays unchanged for SNAPSHOT_SECONDS, for reading out while the program runs.
 * Valid if snapshot_id is not 0 and has the same value before and after reading. The first 198 outputs are not valid. */
volatile uint32_t snapshot_id;                      /* 0 = being written */
volatile uint16_t snapshot_raw[SAMPLE_COUNT];       /* ADC counts */
volatile float    snapshot_float[SAMPLE_COUNT];     /* counts around ADC_MID */
volatile int16_t  snapshot_q15[SAMPLE_COUNT];       /* Q15_STEPS_PER_COUNT steps per count, around ADC_MID */

/* Errors */
volatile uint32_t clock_error;          /* 0 = fine; 1 = HSE, 2 = PLL, 3 = voltage scale, 4 = clock switch not ready */
volatile uint32_t capture_error;        /* last capture error, kept: 1 = ADC overrun, 2 = DMA transfer error, 3 = timeout */
volatile uint32_t capture_error_count;
volatile uint32_t fft_init_error;       /* 1 = CMSIS-DSP refused FFT_LENGTH */
volatile uint32_t fir_init_error;       /* 1 = CMSIS-DSP refused FIR_NUM_TAPS */

volatile uint16_t sample_buffer[SAMPLE_COUNT];

static arm_rfft_fast_instance_f32 fft;
static float hann[FFT_LENGTH];
static float fft_in[FFT_LENGTH];
static float fft_out[FFT_LENGTH];

static arm_fir_instance_f32 fir_f32;
static float in_f32[SAMPLE_COUNT];
static float out_f32[SAMPLE_COUNT];
static float state_f32[FIR_NUM_TAPS + SAMPLE_COUNT - 1U];   /* length: arm_fir_init_f32.c */
static arm_fir_instance_q15 fir_q15;
static q15_t in_q15[SAMPLE_COUNT];
static q15_t out_q15[SAMPLE_COUNT];
static q15_t state_q15[FIR_NUM_TAPS + SAMPLE_COUNT];        /* length: arm_fir_init_q15.c */

static float work[FFT_LENGTH];          /* the 1024 samples that go into one FFT */
static uint32_t timer_overhead;         /* cycles between two TIM5 readings with nothing in between */

static void fpu_enable(void)
{
    /* SCB_CPACR: CP10 = CP11 = 11 (full access) [PM0214 p.253, 4.6.1], then DSB and ISB [PM0214 p.257, 4.6.6].
     * SystemInit() already sets the same bits before main(), without the barriers. */
    SCB->CPACR |= 0xFU << 20;
    __DSB();
    __ISB();
}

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
    DMA2_Stream0->NDTR = SAMPLE_COUNT;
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

/* TIM5 as a free-running CPU cycle counter, 32 bits [p.313, 13.2] */
static void cycle_counter_init(void)
{
    /* RCC_APB1ENR: TIM5EN (bit 3) [p.120, 6.3.11]; read back, errata delay after a clock enable [ES0287 p.9, 2.2.7] */
    RCC->APB1ENR |= RCC_APB1ENR_TIM5EN;
    (void)RCC->APB1ENR;
    /* TIM5_PSC = 0 and TIM5_ARR = all ones [p.364, 13.4.11 and 13.4.12]; TIM5_EGR: UG = 1 loads them [p.358, 13.4.6];
     * TIM5_CR1: CEN = 1 [p.351, 13.4.1] */
    TIM5->PSC = 0U;
    TIM5->ARR = 0xFFFFFFFFU;
    TIM5->EGR = TIM_EGR_UG;
    TIM5->CR1 = TIM_CR1_CEN;

    /* TIM5_CNT [p.364, 13.4.10] */
    uint32_t start = TIM5->CNT;
    timer_overhead = TIM5->CNT - start;
}

/* How much of its amplitude a sine shows in a bin that is d bins away (Hann window, |d| <= 0.5) [C, fft_config.h] */
static float hann_response(float d)
{
    float x = PI * d;
    if (fabsf(d) < 0.001f) {
        return 1.0f;
    }
    return sinf(x) / (x * (1.0f - d * d));
}

/* Harmonics of the 1024 values in work[], in counts; same method as T-004 (src/fft_pa1). Returns the frequency. */
static float spectrum(volatile float *harmonics)
{
    float mean = 0.0f;
    for (uint32_t i = 0; i < FFT_LENGTH; i++) {
        mean += work[i];
    }
    mean /= (float)FFT_LENGTH;
    /* DC off before the window; the rest of it stays in bins 0 and 1 */
    for (uint32_t i = 0; i < FFT_LENGTH; i++) {
        fft_in[i] = (work[i] - mean) * hann[i];
    }

    /* Forward FFT, plain sum without scaling; fft_in is overwritten [arm_rfft_fast_f32.c] */
    arm_rfft_fast_f32(&fft, fft_in, fft_out, 0U);
    /* X[N/2] is stored in fft_out[1]; taken out, or it would count as part of bin 0 */
    fft_out[1] = 0.0f;
    arm_cmplx_mag_f32(fft_out, fft_in, FFT_LENGTH / 2U);
    uint32_t peak = FIRST_PEAK_BIN;
    for (uint32_t k = 1U; k < FFT_LENGTH / 2U; k++) {
        fft_in[k] *= COUNTS_PER_X;
        if (k > FIRST_PEAK_BIN && k < FFT_LENGTH / 2U - 1U && fft_in[k] > fft_in[peak]) {
            peak = k;
        }
    }

    float freq = 0.0f;
    if (fft_in[peak] >= MIN_FUND_COUNTS) {
        /* position between the peak and its larger neighbour, d = (2 r - 1) / (r + 1) [C, fir_config.h] */
        float below = fft_in[peak - 1U];
        float above = fft_in[peak + 1U];
        float r = (above > below ? above : below) / fft_in[peak];
        float d = (2.0f * r - 1.0f) / (r + 1.0f);
        freq = ((float)peak + (above > below ? d : -d)) * BIN_HZ;
    }

    /* Each harmonic: the bin nearest to n x fundamental, corrected for its distance from that bin */
    for (uint32_t n = 1U; n <= HARMONICS; n++) {
        float position = (float)n * freq / BIN_HZ;
        uint32_t k = (uint32_t)(position + 0.5f);
        float amplitude = 0.0f;
        if (freq > 0.0f && k < FFT_LENGTH / 2U) {
            amplitude = fft_in[k] / hann_response(position - (float)k);
        }
        harmonics[n] = amplitude;
    }
    return freq;
}

static void filter_block(void)
{
    for (uint32_t i = 0; i < SAMPLE_COUNT; i++) {
        int32_t centred = (int32_t)sample_buffer[i] - ADC_MID;
        in_q15[i] = (q15_t)centred;
        in_f32[i] = (float)centred;
    }

    uint32_t start = TIM5->CNT;
    arm_fir_f32(&fir_f32, in_f32, out_f32, SAMPLE_COUNT);
    uint32_t float_cycles = TIM5->CNT - start - timer_overhead;

    /* 64-bit sum, then >> 15 and saturation to 16 bits [arm_fir_q15.c] */
    start = TIM5->CNT;
    arm_fir_q15(&fir_q15, in_q15, out_q15, SAMPLE_COUNT);
    uint32_t q15_cycles = TIM5->CNT - start - timer_overhead;

    fir_float_cycles = float_cycles;
    fir_q15_cycles = q15_cycles;
    fir_float_us = (float)float_cycles / ((float)SYSCLK_HZ / 1000000.0f);
    fir_q15_us = (float)q15_cycles / ((float)SYSCLK_HZ / 1000000.0f);

    /* A saturated output has exactly one of the two end values, so looking for them finds every saturation */
    uint32_t peak = 0U;
    for (uint32_t i = 0; i < SAMPLE_COUNT; i++) {
        int32_t value = out_q15[i];
        uint32_t size = (uint32_t)(value < 0 ? -value : value);
        if (size > peak) {
            peak = size;
        }
        if (value == INT16_MAX || value == INT16_MIN) {
            q15_saturated = 1U;
        }
    }
    q15_peak = peak;
}

static void all_spectra(void)
{
    for (uint32_t i = 0; i < FFT_LENGTH; i++) {
        work[i] = in_f32[FIRST_RAW + i];
    }
    fund_freq_hz = spectrum(harmonics_before);
    for (uint32_t i = 0; i < FFT_LENGTH; i++) {
        work[i] = out_f32[FIRST_VALID + i];
    }
    (void)spectrum(harmonics_float);
    for (uint32_t i = 0; i < FFT_LENGTH; i++) {
        work[i] = (float)out_q15[FIRST_VALID + i] / (float)Q15_STEPS_PER_COUNT;
    }
    (void)spectrum(harmonics_q15);
}

static void take_snapshot(void)
{
    static uint32_t number;
    static uint32_t taken_at;

    if (number != 0U && TIM5->CNT - taken_at < SNAPSHOT_SECONDS * SYSCLK_HZ) {
        return;
    }
    snapshot_id = 0U;
    for (uint32_t i = 0; i < SAMPLE_COUNT; i++) {
        snapshot_raw[i] = sample_buffer[i];
        snapshot_float[i] = out_f32[i];
        snapshot_q15[i] = out_q15[i];
    }
    number++;
    snapshot_id = number;
    taken_at = TIM5->CNT;
}

int main(void)
{
    fpu_enable();
    firmware_id = FIRMWARE_ID;
    clock_error = clock_init();
    if (clock_error != 0U) {
        while (1) {
            /* no sampling rather than a wrong sampling rate; read clock_error */
        }
    }
    if (arm_rfft_fast_init_f32(&fft, FFT_LENGTH) != ARM_MATH_SUCCESS) {
        fft_init_error = 1U;
        while (1) {
            /* no results rather than wrong ones; read fft_init_error */
        }
    }
    arm_fir_init_f32(&fir_f32, FIR_NUM_TAPS, fir_coeffs_f32, state_f32, SAMPLE_COUNT);
    if (arm_fir_init_q15(&fir_q15, FIR_NUM_TAPS, fir_coeffs_q15, state_q15, SAMPLE_COUNT) != ARM_MATH_SUCCESS) {
        fir_init_error = 1U;
        while (1) {
            /* no results rather than wrong ones; read fir_init_error */
        }
    }
    for (uint32_t i = 0; i < FFT_LENGTH; i++) {
        hann[i] = 0.5f - 0.5f * cosf(2.0f * PI * (float)i / (float)FFT_LENGTH);
    }
    sampling_init();
    cycle_counter_init();
    while (1) {
        uint32_t error = capture();
        if (error == 0U) {
            filter_block();
            all_spectra();
            take_snapshot();
            block_count++;
        } else {
            capture_error = error;
            capture_error_count++;
        }
    }
}
