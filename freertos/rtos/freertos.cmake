# FreeRTOS kernel + board glue, shared by all apps.
#
# The app must define the `freertos_config` INTERFACE target (pointing at the
# directory holding its FreeRTOSConfig.h) before including this file, then
# link against `rtos`.

set(FREERTOS_PORT GCC_ARM_CM4F CACHE STRING "FreeRTOS port")
set(FREERTOS_HEAP 4            CACHE STRING "FreeRTOS heap implementation")
add_subdirectory(${CMAKE_CURRENT_LIST_DIR}/../third_party/FreeRTOS-Kernel freertos_kernel)

add_library(rtos INTERFACE)
target_sources(rtos INTERFACE ${CMAKE_CURRENT_LIST_DIR}/freertos_hooks.c)
target_link_libraries(rtos INTERFACE freertos_kernel bsp)
