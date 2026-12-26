/*
 * T-005: the parts of CMSIS-DSP that the filters and the FFT need, compiled from the source in the STM32CubeF4 package 1.28.3 of
 * PlatformIO (Drivers/CMSIS/DSP, V1.10.0, Apache-2.0). Nothing is copied into this repository and no ready-made
 * library is linked. The package puts DSP/Include on the include path, so "../Source" is the source folder next to it.
 */
#include "fir_config.h"

/* Without this arm_fir_q15() is a plain C loop; only the unrolled version calls __SMLALD() and __SMLALDX()
 * [arm_fir_q15.c]. It also unrolls arm_fir_f32(). */
#define ARM_MATH_LOOPUNROLL

/* Only the tables of one FFT length; without this all tables from 32 to 4096 points are linked.
 * A real FFT of N points uses the complex FFT of N / 2 points [arm_rfft_fast_init_f32.c]. */
#define ARM_DSP_CONFIG_TABLES
#define ARM_FFT_ALLOW_TABLES
#if FFT_LENGTH == 512U
#define ARM_TABLE_TWIDDLECOEF_F32_256
#define ARM_TABLE_BITREVIDX_FLT_256
#define ARM_TABLE_TWIDDLECOEF_RFFT_F32_512
#elif FFT_LENGTH == 1024U
#define ARM_TABLE_TWIDDLECOEF_F32_512
#define ARM_TABLE_BITREVIDX_FLT_512
#define ARM_TABLE_TWIDDLECOEF_RFFT_F32_1024
#elif FFT_LENGTH == 2048U
#define ARM_TABLE_TWIDDLECOEF_F32_1024
#define ARM_TABLE_BITREVIDX_FLT_1024
#define ARM_TABLE_TWIDDLECOEF_RFFT_F32_2048
#endif

#include "../Source/CommonTables/arm_common_tables.c"
#include "../Source/CommonTables/arm_const_structs.c"
#include "../Source/TransformFunctions/arm_bitreversal2.c"
#include "../Source/TransformFunctions/arm_cfft_radix8_f32.c"
#include "../Source/TransformFunctions/arm_cfft_f32.c"
#include "../Source/TransformFunctions/arm_cfft_init_f32.c"
#include "../Source/TransformFunctions/arm_rfft_fast_f32.c"
#include "../Source/TransformFunctions/arm_rfft_fast_init_f32.c"
#include "../Source/ComplexMathFunctions/arm_cmplx_mag_f32.c"
#include "../Source/FilteringFunctions/arm_fir_f32.c"
#include "../Source/FilteringFunctions/arm_fir_init_f32.c"
#include "../Source/FilteringFunctions/arm_fir_q15.c"
#include "../Source/FilteringFunctions/arm_fir_init_q15.c"
