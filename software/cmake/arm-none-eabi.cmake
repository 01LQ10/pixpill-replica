set(CMAKE_SYSTEM_NAME Generic)
set(CMAKE_SYSTEM_PROCESSOR cortex-m0plus)
set(CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY)

find_program(ARM_NONE_EABI_GCC NAMES arm-none-eabi-gcc REQUIRED)
get_filename_component(ARM_NONE_EABI_BIN_DIR "${ARM_NONE_EABI_GCC}" DIRECTORY)

# CPU/ISA 标志对所有目标生效（含 add_subdirectory 进来的 BSP 静态库）。
# 注意：只在根 CMakeLists 用 target_compile_options 的话，BSP 库会按默认 ARMv4T
# 编译，链接时报 "Unknown destination type (ARM/Thumb)"，必须在这里统一。
add_compile_options(-mcpu=cortex-m0plus -mthumb)

set(CMAKE_C_COMPILER "${ARM_NONE_EABI_GCC}")
set(CMAKE_ASM_COMPILER "${ARM_NONE_EABI_GCC}")
find_program(ARM_NONE_EABI_OBJCOPY NAMES arm-none-eabi-objcopy REQUIRED)
set(CMAKE_OBJCOPY "${ARM_NONE_EABI_OBJCOPY}")

set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)
