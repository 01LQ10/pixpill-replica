cmake_minimum_required(VERSION 3.21)

project(pixpill C ASM)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

set(CMSIS_DEVICE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/Drivers/CMSIS/Device/PY32F0xx")
set(HAL_DRIVER_DIR "${CMAKE_CURRENT_SOURCE_DIR}/Drivers/PY32F0xx_HAL_Driver")

add_executable(pixpill
    User/Src/main.c
    User/Src/py32f0xx_hal_msp.c
    User/Src/py32f0xx_it.c
    User/Src/syscalls.c
    User/Src/sysmem.c
    User/Src/uart.c
    User/Src/i2c.c
    User/Src/spi.c
    User/Src/driver_sc7a20h_interface.c
    User/Src/driver_c8724_interface.c
    # ---- App 应用层（架构骨架：port(L2)/core(L3)/sys(L4)，正式实现随 P2~P6 落地）----
    App/port/pill_gravity.c
    App/port/pill_gamma.c
    App/port/pill_render.c
    App/port/pill_power.c
    App/port/pill_persist.c
    App/core/pill_sim.c
    App/core/pill_shake.c
    App/core/pill_anim.c
    App/core/pill_anim_data.c
    App/sys/pill_fsm.c
    App/sys/pill_app.c
    # ---- L1 可移植算法核心（sim/，与宿主自测同源；example_host.c 为宿主专用不纳入）----
    sim/liquid_sim.c
    sim/sand_sim.c
    sim/snake_sim.c
    sim/dice_sim.c
    sim/tetris_sim.c
    sim/life_sim.c
    sim/candle_sim.c
    sim/pill_geometry.c
    sim/pill_digits.c
    sim/inv_sqrt.c
    # ---- BSP/nPM1100 电源管理（直调 HAL：CHG/ERR/SHPACT）----
    BSP/nPM1100/npm1100.c
    "${CMSIS_DEVICE_DIR}/Source/system_py32f0xx.c"
    "${CMSIS_DEVICE_DIR}/Source/startup_py32f030x8.S"
    "${HAL_DRIVER_DIR}/Src/py32f0xx_hal.c"
    "${HAL_DRIVER_DIR}/Src/py32f0xx_hal_cortex.c"
    "${HAL_DRIVER_DIR}/Src/py32f0xx_hal_dma.c"
    "${HAL_DRIVER_DIR}/Src/py32f0xx_hal_flash.c"
    "${HAL_DRIVER_DIR}/Src/py32f0xx_hal_gpio.c"
    "${HAL_DRIVER_DIR}/Src/py32f0xx_hal_i2c.c"
    "${HAL_DRIVER_DIR}/Src/py32f0xx_hal_iwdg.c"
    "${HAL_DRIVER_DIR}/Src/py32f0xx_hal_pwr.c"
    "${HAL_DRIVER_DIR}/Src/py32f0xx_hal_rcc.c"
    "${HAL_DRIVER_DIR}/Src/py32f0xx_hal_rcc_ex.c"
    "${HAL_DRIVER_DIR}/Src/py32f0xx_hal_spi.c"
    "${HAL_DRIVER_DIR}/Src/py32f0xx_hal_uart.c"
)

target_include_directories(pixpill PRIVATE
    User/Inc
    # ---- App 应用层（按层挂头文件目录）----
    App/port
    App/core
    App/sys
    # ---- L1 可移植算法核心（pill_geometry.h 等）----
    sim
    # ---- BSP/nPM1100 ----
    BSP/nPM1100
    "${CMSIS_DEVICE_DIR}/Include"
    Drivers/CMSIS/Include
    "${HAL_DRIVER_DIR}/Inc"
)

target_compile_definitions(pixpill PRIVATE
    PY32F030x8
    USE_HAL_DRIVER
    FORBID_VECT_TAB_MIGRATION
)

target_compile_options(pixpill PRIVATE
    -mcpu=cortex-m0plus
    -mthumb
    -ffunction-sections
    -fdata-sections
    -Wall
    -Wextra
)


set(LINKER_SCRIPT "${CMAKE_CURRENT_SOURCE_DIR}/cmake/py32f030x8_flash.ld")
set_property(TARGET pixpill APPEND PROPERTY LINK_DEPENDS "${LINKER_SCRIPT}")
target_link_options(pixpill PRIVATE
    -mcpu=cortex-m0plus
    -mthumb
    --specs=nano.specs
    --specs=nosys.specs
    "-T${LINKER_SCRIPT}"
    "-Wl,--gc-sections"
    "-Wl,-Map,${CMAKE_CURRENT_BINARY_DIR}/pixpill.map"
    "-Wl,--print-memory-usage"
    "-Wl,-z,noexecstack"
)
set_target_properties(pixpill PROPERTIES SUFFIX ".elf")

if(NOT CMAKE_OBJCOPY)
    find_program(CMAKE_OBJCOPY NAMES arm-none-eabi-objcopy REQUIRED)
endif()

add_custom_command(TARGET pixpill POST_BUILD
    COMMAND "${CMAKE_OBJCOPY}" -O ihex "$<TARGET_FILE:pixpill>"
            "${CMAKE_CURRENT_BINARY_DIR}/pixpill.hex"
    COMMAND "${CMAKE_OBJCOPY}" -O binary "$<TARGET_FILE:pixpill>"
            "${CMAKE_CURRENT_BINARY_DIR}/pixpill.bin"
    BYPRODUCTS
        "${CMAKE_CURRENT_BINARY_DIR}/pixpill.hex"
        "${CMAKE_CURRENT_BINARY_DIR}/pixpill.bin"
    COMMENT "Generating HEX and BIN firmware images"
)

# ===================== BSP 芯片驱动库 =====================
# 各子工程自带 option 开关（SC7A20H_BUILD_TEST / C8724_BUILD_TEST 等），
# 可在根工程配置时用 -D 覆盖；链接别名：SC7A20H::SC7A20H / C8724::C8724
add_subdirectory(BSP/SC7A20H)
add_subdirectory(BSP/C8724)

# 固件链接用到的 BSP 驱动（src 与 interface 头文件路径随目标 PUBLIC 传递）
target_link_libraries(pixpill PRIVATE
    C8724::C8724
    SC7A20H::SC7A20H
)

# 浮点 printf（-u _printf_float）已移除（2026-10-09，P7 App 落地时 FLASH 超限 5KB）：
# 该开关会强拉 _printf_float/_dtoa_r/_strtod_l/__gethex 与双精度 libgcc ≈18KB，
# 而全工程 printf 均为 %d/%u/%s（原唯一 %.3f 在 Vofa FireWater 路径，
# Middlewares/Vofa-Lib 已于 2026-10-09 整体删除）。若将来确需 %f：重新加回本行并先跑
# memory-analysis 复核 FLASH（加回后 64KB 会再度告急，需同步做 -Os 等裁剪）。
# target_link_options(pixpill PRIVATE -u _printf_float )
