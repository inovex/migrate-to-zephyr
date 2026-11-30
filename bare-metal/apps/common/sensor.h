/*
 * Application logic shared by all variants (bare-metal, FreeRTOS, ThreadX,
 * Zephyr). Plain C, no RTOS or HAL dependencies: only the glue around it
 * changes between the variants.
 *
 *   Task A: sensor_read()  - simulated sensor, one sample per period
 *   Task B: stats_*()      - moving average, min/max, sequence check
 *
 * Optional: define CONFIG_APP_MEASURE_LATENCY to also report the time from
 * Task A publishing a sample until Task B has it (in CPU cycles).
 */
#ifndef APP_SENSOR_H
#define APP_SENSOR_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define SAMPLE_PERIOD_MS 100U /* Task A period */
#define REPORT_EVERY     10U  /* Task B prints every N samples */
#define AVG_WINDOW       8U   /* moving average length */

struct sample {
    uint32_t seq;      /* running sample number */
    uint32_t t_ms;     /* uptime when sampled */
    float value;       /* simulated temperature in degC */
    uint32_t t_cycles; /* cycle counter when published (latency measurement) */
};

/* Task A: produce sample number `seq`, taken at uptime `t_ms`. */
void sensor_read(struct sample *s, uint32_t seq, uint32_t t_ms);

struct stats {
    float window[AVG_WINDOW];
    uint32_t window_len;
    uint32_t window_idx;

    uint32_t count; /* samples since last report */
    float min;
    float max;

    uint32_t expected_seq;
    uint32_t missed; /* total samples lost (gaps in seq) */
    struct sample last;

#ifdef CONFIG_APP_MEASURE_LATENCY
    uint32_t lat_min;
    uint32_t lat_max;
#endif
};

/* Task B */
void stats_init(struct stats *st);
void stats_add(struct stats *st, const struct sample *s);
#ifdef CONFIG_APP_MEASURE_LATENCY
void stats_add_latency(struct stats *st, uint32_t cycles);
#endif

/*
 * Every REPORT_EVERY samples: format a report line into `buf` (no trailing
 * newline), start a new report window and return true. Otherwise false.
 */
bool stats_report(struct stats *st, char *buf, size_t len);

#endif /* APP_SENSOR_H */
