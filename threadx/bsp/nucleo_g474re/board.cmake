# Board support for the ST NUCLEO-G474RE (STM32G474RET6, Cortex-M4F @ 170 MHz).
#
# Include this from an application's CMakeLists.txt *after* project().
# It sets the CPU flags for everything defined afterwards (including the
# RTOS kernel) and provides two targets:
#
#   stm32g4_hal  - ST HAL + CMSIS (static library)
#   bsp          - startup code, clock/UART/LED/I2C setup, newlib syscalls
#                  (INTERFACE library, sources are compiled into the app so the
#                  vector table and strong handler overrides are always linked)

set(BOARD_NAME "NUCLEO-G474RE")
set(BSP_DIR    ${CMAKE_CURRENT_LIST_DIR})
set(TP_DIR     ${BSP_DIR}/../../third_party)

set(MCU_FLAGS -mcpu=cortex-m4 -mthumb -mfpu=fpv4-sp-d16 -mfloat-abi=hard)

add_compile_options(
    ${MCU_FLAGS}
    -ffunction-sections -fdata-sections
    -Wall -Wextra
    $<$<CONFIG:Debug>:-Og>
    -g3
)
add_compile_definitions(STM32G474xx USE_HAL_DRIVER)

add_link_options(
    ${MCU_FLAGS}
    -T${BSP_DIR}/STM32G474RETX_FLASH.ld
    --specs=nano.specs
    -Wl,--gc-sections
    -Wl,--print-memory-usage
    -Wl,-Map=$<TARGET_PROPERTY:NAME>.map
)

# --- ST HAL + CMSIS ---------------------------------------------------------
set(HAL_DIR ${TP_DIR}/stm32g4xx_hal_driver)
add_library(stm32g4_hal STATIC
    ${HAL_DIR}/Src/stm32g4xx_hal.c
    ${HAL_DIR}/Src/stm32g4xx_hal_cortex.c
    ${HAL_DIR}/Src/stm32g4xx_hal_dma.c
    ${HAL_DIR}/Src/stm32g4xx_hal_dma_ex.c
    ${HAL_DIR}/Src/stm32g4xx_hal_exti.c
    ${HAL_DIR}/Src/stm32g4xx_hal_flash.c
    ${HAL_DIR}/Src/stm32g4xx_hal_flash_ex.c
    ${HAL_DIR}/Src/stm32g4xx_hal_flash_ramfunc.c
    ${HAL_DIR}/Src/stm32g4xx_hal_gpio.c
    ${HAL_DIR}/Src/stm32g4xx_hal_i2c.c
    ${HAL_DIR}/Src/stm32g4xx_hal_i2c_ex.c
    ${HAL_DIR}/Src/stm32g4xx_hal_pwr.c
    ${HAL_DIR}/Src/stm32g4xx_hal_pwr_ex.c
    ${HAL_DIR}/Src/stm32g4xx_hal_rcc.c
    ${HAL_DIR}/Src/stm32g4xx_hal_rcc_ex.c
    ${HAL_DIR}/Src/stm32g4xx_hal_uart.c
    ${HAL_DIR}/Src/stm32g4xx_hal_uart_ex.c
    ${TP_DIR}/cmsis_device_g4/Source/Templates/system_stm32g4xx.c
)
target_include_directories(stm32g4_hal SYSTEM PUBLIC
    ${BSP_DIR}                          # stm32g4xx_hal_conf.h
    ${HAL_DIR}/Inc
    ${TP_DIR}/cmsis_device_g4/Include
    ${TP_DIR}/cmsis_core/Include
)
# Vendor code: don't drown our own warnings in theirs.
target_compile_options(stm32g4_hal PRIVATE -w)

# --- Board support ----------------------------------------------------------
add_library(bsp INTERFACE)
target_sources(bsp INTERFACE
    ${TP_DIR}/cmsis_device_g4/Source/Templates/gcc/startup_stm32g474xx.s
    ${BSP_DIR}/board.c
    ${BSP_DIR}/stm32g4xx_it.c
    ${BSP_DIR}/syscalls.c
)
target_include_directories(bsp INTERFACE ${BSP_DIR})
target_compile_definitions(bsp INTERFACE BOARD_NAME="${BOARD_NAME}")
target_link_libraries(bsp INTERFACE stm32g4_hal)

# Flashing via the on-board ST-LINK: `cmake --build <build-dir> --target flash`
find_program(OPENOCD openocd)
set(OPENOCD_BOARD_CFG board/st_nucleo_g4.cfg CACHE STRING "OpenOCD board config")

# RAM/ROM usage per file and symbol, like Zephyr's ram_report/rom_report
find_package(Python3 COMPONENTS Interpreter)
set(SIZE_REPORT ${BSP_DIR}/../../cmake/size_report.py)

# Helper: produce .hex/.bin next to the .elf, print the size and add
# `flash`, `ram_report`, `rom_report` and `footprint` targets for it.
function(board_add_outputs target)
    if(OPENOCD)
        add_custom_target(flash
            COMMAND ${OPENOCD} -f ${OPENOCD_BOARD_CFG}
                    -c "program $<TARGET_FILE:${target}> verify reset exit"
            DEPENDS ${target}
            USES_TERMINAL
            VERBATIM)
    else()
        add_custom_target(flash
            COMMAND ${CMAKE_COMMAND} -E echo "openocd not found, install it (dnf install openocd) and re-run cmake"
            COMMAND ${CMAKE_COMMAND} -E false
            VERBATIM)
    endif()

    foreach(report ram rom)
        add_custom_target(${report}_report
            COMMAND ${Python3_EXECUTABLE} ${SIZE_REPORT}
                    --nm ${CMAKE_NM} --readelf ${CMAKE_READELF}
                    --root ${BSP_DIR}/../.. ${report} $<TARGET_FILE:${target}>
            DEPENDS ${target}
            USES_TERMINAL
            VERBATIM)
    endforeach()
    add_custom_target(footprint DEPENDS ram_report rom_report)

    add_custom_command(TARGET ${target} POST_BUILD
        COMMAND ${CMAKE_OBJCOPY} -O ihex   $<TARGET_FILE:${target}> $<TARGET_FILE_DIR:${target}>/${target}.hex
        COMMAND ${CMAKE_OBJCOPY} -O binary $<TARGET_FILE:${target}> $<TARGET_FILE_DIR:${target}>/${target}.bin
        COMMAND ${CMAKE_SIZE} $<TARGET_FILE:${target}>
        VERBATIM)
    set_target_properties(${target} PROPERTIES
        SUFFIX ".elf"
        LINK_DEPENDS ${BSP_DIR}/STM32G474RETX_FLASH.ld)
endfunction()
