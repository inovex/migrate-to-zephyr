# Application code shared by all example apps.
#
#   include(${WS_ROOT}/apps/common/common.cmake)
#   target_link_libraries(<app> PRIVATE app_common)   # 01, 02: sensor.h
#   target_link_libraries(<app> PRIVATE app_env)      # 03: env_proc.h

option(APP_MEASURE_LATENCY "Measure the Task A -> Task B notification latency" ON)

add_library(app_common INTERFACE)
target_sources(app_common INTERFACE ${CMAKE_CURRENT_LIST_DIR}/sensor.c)
target_include_directories(app_common INTERFACE ${CMAKE_CURRENT_LIST_DIR})
target_link_libraries(app_common INTERFACE m)
if(APP_MEASURE_LATENCY)
    # Same macro name as the Zephyr Kconfig option, so the C code is identical.
    target_compile_definitions(app_common INTERFACE CONFIG_APP_MEASURE_LATENCY=1)
endif()

add_library(app_env INTERFACE)
target_sources(app_env INTERFACE ${CMAKE_CURRENT_LIST_DIR}/env_proc.c)
target_include_directories(app_env INTERFACE ${CMAKE_CURRENT_LIST_DIR})
target_link_libraries(app_env INTERFACE m)
