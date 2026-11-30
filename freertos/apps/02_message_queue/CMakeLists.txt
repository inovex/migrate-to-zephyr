cmake_minimum_required(VERSION 3.22)

set(WS_ROOT ${CMAKE_CURRENT_LIST_DIR}/../..)
if(NOT CMAKE_TOOLCHAIN_FILE)
    set(CMAKE_TOOLCHAIN_FILE ${WS_ROOT}/cmake/arm-none-eabi.cmake)
endif()

project(message_queue C ASM)

set(CMAKE_C_STANDARD 11)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Debug)
endif()

# Board: CPU flags, linker script, HAL, startup code
include(${WS_ROOT}/bsp/nucleo_g474re/board.cmake)

# FreeRTOS kernel: FreeRTOSConfig.h lives in this directory
add_library(freertos_config INTERFACE)
target_include_directories(freertos_config SYSTEM INTERFACE ${CMAKE_CURRENT_LIST_DIR})
include(${WS_ROOT}/rtos/freertos.cmake)

# Application (+ shared sensor/stats code in apps/common)
include(${WS_ROOT}/apps/common/common.cmake)
add_executable(${PROJECT_NAME}
    main.c
)
target_link_libraries(${PROJECT_NAME} PRIVATE bsp rtos app_common)
board_add_outputs(${PROJECT_NAME})
