# BME680 via the Bosch BME68x SensorAPI on the BSP's I2C bus (see
# bme680_port.h). Include after board.cmake and common.cmake, then
#
#   target_link_libraries(<app> PRIVATE bme680)

set(BME68X_DIR ${CMAKE_CURRENT_LIST_DIR}/../../third_party/BME68x_SensorAPI)

# Vendor library, float API (BME68X_USE_FPU is the default)
add_library(bme68x STATIC ${BME68X_DIR}/bme68x.c)
target_include_directories(bme68x SYSTEM PUBLIC ${BME68X_DIR})
target_compile_options(bme68x PRIVATE -w)

add_library(bme680 INTERFACE)
target_sources(bme680 INTERFACE ${CMAKE_CURRENT_LIST_DIR}/bme680_port.c)
target_include_directories(bme680 INTERFACE ${CMAKE_CURRENT_LIST_DIR})
target_link_libraries(bme680 INTERFACE bme68x bsp)
