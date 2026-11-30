# ThreadX kernel + board glue, shared by all apps.
#
# The app must set TX_USER_FILE (path to its tx_user.h) before including this
# file, then link against `rtos`.

set(THREADX_ARCH      cortex_m4)
set(THREADX_TOOLCHAIN gnu)
add_subdirectory(${CMAKE_CURRENT_LIST_DIR}/../third_party/threadx threadx)

add_library(rtos INTERFACE)
target_sources(rtos INTERFACE ${CMAKE_CURRENT_LIST_DIR}/tx_initialize_low_level.c)
target_link_libraries(rtos INTERFACE threadx bsp)
