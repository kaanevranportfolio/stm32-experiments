# T-004: hardware FPU for the env that names this script (platformio.ini, extra_scripts).
# build_flags would reach only the compiler. The linker needs the same two flags, or it picks the soft-float libraries.
# FPU of the STM32F411: Cortex-M4 with single precision FPU, fpv4-sp-d16.
Import("env")

FPU_FLAGS = ["-mfpu=fpv4-sp-d16", "-mfloat-abi=hard"]
env.Append(CCFLAGS=FPU_FLAGS, LINKFLAGS=FPU_FLAGS)
