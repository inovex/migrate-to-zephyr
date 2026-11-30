/*
 * Environmental data processing for 03_i2c_bme680, shared by all variants
 * (bare-metal, FreeRTOS, ThreadX, Zephyr). Plain C, no RTOS, HAL or driver
 * dependencies: each variant only fills a struct env_sample from its own
 * sensor driver.
 *
 *   Task A: reads the BME680 every ENV_PERIOD_MS, sends a struct env_sample
 *   Task B: env_add() / env_report() - smoothing, derived values, gas baseline
 */
#ifndef APP_ENV_PROC_H
#define APP_ENV_PROC_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define ENV_PERIOD_MS      1000U /* Task A: one forced measurement per period */
#define ENV_AVG_WINDOW     5U    /* moving average length (samples) */
#define ENV_TREND_SLOTS    10U   /* pressure trend: one slot per minute */
#define ENV_BURN_IN_S      300U  /* gas sensor warm-up before the baseline */
#define ENV_REF_PRESS_PA   101325.0f /* sea-level reference for the altitude */

/* env_sample.status */
#define ENV_GAS_VALID 0x01U /* gas measurement valid and heater stable */

/* SI units, the same in every variant (the drivers differ, the data not). */
struct env_sample {
    uint32_t seq;     /* running sample number, gaps = missed samples */
    uint32_t t_ms;    /* uptime when the measurement was triggered */
    float temp_c;     /* temperature, degC */
    float press_pa;   /* pressure, Pa */
    float hum_pct;    /* relative humidity, % */
    float gas_ohm;    /* gas sensor resistance, Ohm */
    uint32_t meas_ms; /* trigger -> data available, ms */
    uint32_t status;  /* ENV_* flags */
};

struct env_avg {
    float buf[ENV_AVG_WINDOW];
    uint32_t len;
    uint32_t idx;
};

struct env_proc {
    struct env_avg temp, press, hum, gas;
    float temp_min;
    float temp_max;

    /* Pressure trend: averaged pressure once per minute. */
    float trend_buf[ENV_TREND_SLOTS];
    uint32_t trend_len;
    uint32_t trend_idx;
    uint32_t trend_next_ms;

    /* Gas baseline: established after ENV_BURN_IN_S. */
    uint32_t t_start_ms;
    float gas_baseline;
    float gas_burn_in_sum;
    uint32_t gas_burn_in_n;

    uint32_t expected_seq;
    uint32_t missed; /* samples lost (read errors or full queue) */
    struct env_sample last;
    bool started;
};

void env_init(struct env_proc *p);
void env_add(struct env_proc *p, const struct env_sample *s);

/* Format the current state into `buf` (one line, no trailing newline). */
void env_report(const struct env_proc *p, char *buf, size_t len);

#endif /* APP_ENV_PROC_H */
