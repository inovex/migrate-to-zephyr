#include "sensor.h"

#include <inttypes.h>
#include <math.h>
#include <stdio.h>

#define PI_F 3.14159265f

/* ---------------------------------------------------------------- Task A */

/* xorshift32: small deterministic PRNG for the sensor noise. */
static uint32_t prng_state = 0x2545F491U;

static uint32_t prng_next(void)
{
    uint32_t x = prng_state;

    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    prng_state = x;
    return x;
}

void sensor_read(struct sample *s, uint32_t seq, uint32_t t_ms)
{
    /* 25 degC +/- 5 degC sine with a 5 s period, plus +/- 0.5 degC noise. */
    float phase = 2.0f * PI_F * (float)(seq % 50U) / 50.0f;
    float noise = (float)(prng_next() & 0xFFFFU) / 65535.0f - 0.5f;

    s->seq = seq;
    s->t_ms = t_ms;
    s->value = 25.0f + 5.0f * sinf(phase) + noise;
    s->t_cycles = 0;
}

/* ---------------------------------------------------------------- Task B */

static void report_window_reset(struct stats *st)
{
    st->count = 0;
    st->min = INFINITY;
    st->max = -INFINITY;
#ifdef CONFIG_APP_MEASURE_LATENCY
    st->lat_min = UINT32_MAX;
    st->lat_max = 0;
#endif
}

void stats_init(struct stats *st)
{
    st->window_len = 0;
    st->window_idx = 0;
    st->expected_seq = 0;
    st->missed = 0;
    report_window_reset(st);
}

void stats_add(struct stats *st, const struct sample *s)
{
    if (s->seq != st->expected_seq) {
        st->missed += s->seq - st->expected_seq;
    }
    st->expected_seq = s->seq + 1U;
    st->last = *s;

    st->window[st->window_idx] = s->value;
    st->window_idx = (st->window_idx + 1U) % AVG_WINDOW;
    if (st->window_len < AVG_WINDOW) {
        st->window_len++;
    }

    st->min = fminf(st->min, s->value);
    st->max = fmaxf(st->max, s->value);
    st->count++;
}

#ifdef CONFIG_APP_MEASURE_LATENCY
void stats_add_latency(struct stats *st, uint32_t cycles)
{
    if (cycles < st->lat_min) {
        st->lat_min = cycles;
    }
    if (cycles > st->lat_max) {
        st->lat_max = cycles;
    }
}
#endif

static float moving_average(const struct stats *st)
{
    float sum = 0.0f;

    for (uint32_t i = 0; i < st->window_len; i++) {
        sum += st->window[i];
    }
    return st->window_len ? sum / (float)st->window_len : 0.0f;
}

/* Fixed-point formatting (2 decimals): keeps printf free of float support. */
static int32_t centi(float v)
{
    return (int32_t)(v * 100.0f + (v >= 0.0f ? 0.5f : -0.5f));
}

#define CENTI_FMT        "%s%" PRId32 ".%02" PRId32
#define CENTI_ARGS(c)    ((c) < 0 ? "-" : ""), (((c) < 0 ? -(c) : (c)) / 100), (((c) < 0 ? -(c) : (c)) % 100)

bool stats_report(struct stats *st, char *buf, size_t len)
{
    int32_t avg, min, max;

    if (st->count < REPORT_EVERY) {
        return false;
    }

    avg = centi(moving_average(st));
    min = centi(st->min);
    max = centi(st->max);

    snprintf(buf, len,
             "[%6" PRIu32 " ms] #%-4" PRIu32 " avg=" CENTI_FMT " min=" CENTI_FMT
             " max=" CENTI_FMT " missed=%" PRIu32
#ifdef CONFIG_APP_MEASURE_LATENCY
             " lat=%" PRIu32 "..%" PRIu32 " cyc"
#endif
             ,
             st->last.t_ms, st->last.seq + 1U, CENTI_ARGS(avg), CENTI_ARGS(min),
             CENTI_ARGS(max), st->missed
#ifdef CONFIG_APP_MEASURE_LATENCY
             , st->lat_min, st->lat_max
#endif
    );

    report_window_reset(st);
    return true;
}
