/*
 * BME680 on the BSP's I2C bus, via the Bosch BME68x SensorAPI
 * (third_party/BME68x_SensorAPI). Legacy variants only: Zephyr has an
 * in-tree driver.
 *
 * Forced mode, split into trigger and read so the caller decides how to
 * wait for the measurement (sleep in an RTOS thread, state machine in a
 * super loop):
 *
 *   bme680_port_init(delay)        once; probes 0x77, then 0x76
 *   bme680_port_trigger(&wait_ms)  start one measurement
 *   ... wait at least wait_ms ...
 *   bme680_port_read(&sample)      fetch and compensate the result
 *
 * Settings match Zephyr's driver defaults: oversampling T x2, P x16, H x1,
 * IIR filter off, gas heater 320 degC for 197 ms.
 */
#ifndef APP_BME680_PORT_H
#define APP_BME680_PORT_H

#include <stdint.h>

#include "bme68x.h"
#include "env_proc.h"

/*
 * `delay_us` is called by the Bosch library for the soft reset at init and
 * when polling for data that is not ready yet. Each variant passes its own
 * (busy-wait, vTaskDelay, tx_thread_sleep, ...).
 * Returns the I2C address the sensor was found at, or a negative BME68X_E_*.
 */
int bme680_port_init(bme68x_delay_us_fptr_t delay_us);

/* Start a forced measurement; *wait_ms = time until the data is ready. */
int bme680_port_trigger(uint32_t *wait_ms);

/* Read the finished measurement into the measurement fields of `s`
 * (temp_c, press_pa, hum_pct, gas_ohm, status). */
int bme680_port_read(struct env_sample *s);

#endif /* APP_BME680_PORT_H */
