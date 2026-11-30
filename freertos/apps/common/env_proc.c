#include "env_proc.h"

#include <inttypes.h>
#include <math.h>
#include <stdio.h>

/* Gas "air quality" score, after the Pimoroni BME680 example: 75 % from the
 * gas resistance relative to the clean-air baseline, 25 % from the distance
 * to 40 %RH. A relative indicator, NOT Bosch's IAQ index (that needs the
 * closed-source BSEC library). */
#define HUM_BASELINE_PCT 40.0f
#define HUM_WEIGHT       0.25f
#define GAS_BASELINE_S   60U /* baseline = mean of the last 60 s of burn-in */

#define TREND_SLOT_MS 60000U

#define NUM_LEN 24 /* one formatted number: sign, 10 + 3 digits, '.', NUL */

/* ------------------------------------------------------------- helpers */

static void avg_add(struct env_avg *a, float v)
{
    a->buf[a->idx] = v;
    a->idx = (a->idx + 1U) % ENV_AVG_WINDOW;
    if (a->len < ENV_AVG_WINDOW) {
        a->len++;
    }
}

static float avg_get(const struct env_avg *a)
{
    float sum = 0.0f;

    for (uint32_t i = 0; i < a->len; i++) {
        sum += a->buf[i];
    }
    return a->len ? sum / (float)a->len : 0.0f;
}

/* Dew point, Magnus formula (Sonntag 1990 constants), degC. */
static float dew_point_c(float temp_c, float hum_pct)
{
    const float a = 17.62f;
    const float b = 243.12f;
    float gamma = logf(hum_pct / 100.0f) + a * temp_c / (b + temp_c);

    return b * gamma / (a - gamma);
}

/* Altitude from pressure, international barometric formula, m. */
static float altitude_m(float press_pa)
{
    return 44330.0f * (1.0f - powf(press_pa / ENV_REF_PRESS_PA, 1.0f / 5.255f));
}

static float air_quality_pct(float gas_ohm, float gas_baseline, float hum_pct)
{
    float hum_offset = hum_pct - HUM_BASELINE_PCT;
    float hum_score, gas_score;

    if (hum_offset > 0.0f) {
        hum_score = (100.0f - HUM_BASELINE_PCT - hum_offset) / (100.0f - HUM_BASELINE_PCT);
    } else {
        hum_score = (HUM_BASELINE_PCT + hum_offset) / HUM_BASELINE_PCT;
    }
    hum_score *= HUM_WEIGHT * 100.0f;

    gas_score = (1.0f - HUM_WEIGHT) * 100.0f;
    if (gas_ohm < gas_baseline) {
        gas_score *= gas_ohm / gas_baseline;
    }
    return hum_score + gas_score;
}

/*
 * Fixed-point formatting: keeps printf free of float support (newlib-nano,
 * Zephyr's minimal cbprintf). `decimals` 0..3, `plus` prints a '+' sign.
 */
static const char *fixed(char *out, size_t len, float v, unsigned decimals, bool plus)
{
    static const uint32_t scale[] = {1, 10, 100, 1000};
    bool neg = v < 0.0f;
    uint32_t x = (uint32_t)((neg ? -v : v) * (float)scale[decimals] + 0.5f);
    const char *sign = neg ? "-" : (plus ? "+" : "");

    if (decimals == 0) {
        snprintf(out, len, "%s%" PRIu32, sign, x);
    } else {
        snprintf(out, len, "%s%" PRIu32 ".%0*" PRIu32, sign, x / scale[decimals],
                 (int)decimals, x % scale[decimals]);
    }
    return out;
}

/* ------------------------------------------------------------- Task B */

void env_init(struct env_proc *p)
{
    *p = (struct env_proc){0};
    p->temp_min = INFINITY;
    p->temp_max = -INFINITY;
}

void env_add(struct env_proc *p, const struct env_sample *s)
{
    if (!p->started) {
        p->started = true;
        p->t_start_ms = s->t_ms;
        p->trend_next_ms = s->t_ms;
        p->expected_seq = s->seq;
    }
    if (s->seq != p->expected_seq) {
        p->missed += s->seq - p->expected_seq;
    }
    p->expected_seq = s->seq + 1U;
    p->last = *s;

    avg_add(&p->temp, s->temp_c);
    avg_add(&p->press, s->press_pa);
    avg_add(&p->hum, s->hum_pct);
    p->temp_min = fminf(p->temp_min, s->temp_c);
    p->temp_max = fmaxf(p->temp_max, s->temp_c);

    /* Pressure trend: smoothed pressure, once per minute. */
    if ((int32_t)(s->t_ms - p->trend_next_ms) >= 0) {
        p->trend_next_ms += TREND_SLOT_MS;
        p->trend_buf[p->trend_idx] = avg_get(&p->press);
        p->trend_idx = (p->trend_idx + 1U) % ENV_TREND_SLOTS;
        if (p->trend_len < ENV_TREND_SLOTS) {
            p->trend_len++;
        }
    }

    if (!(s->status & ENV_GAS_VALID)) {
        return;
    }
    avg_add(&p->gas, s->gas_ohm);

    /* Gas baseline: the sensor needs a burn-in; average the end of it, then
     * follow clean air (the highest resistance seen). */
    uint32_t age_s = (s->t_ms - p->t_start_ms) / 1000U;

    if (age_s < ENV_BURN_IN_S) {
        if (age_s >= ENV_BURN_IN_S - GAS_BASELINE_S) {
            p->gas_burn_in_sum += s->gas_ohm;
            p->gas_burn_in_n++;
        }
    } else if (p->gas_baseline == 0.0f && p->gas_burn_in_n > 0) {
        p->gas_baseline = p->gas_burn_in_sum / (float)p->gas_burn_in_n;
    } else if (p->gas_baseline > 0.0f && avg_get(&p->gas) > p->gas_baseline) {
        p->gas_baseline = avg_get(&p->gas);
    }
}

void env_report(const struct env_proc *p, char *buf, size_t len)
{
    char t[NUM_LEN], tmin[NUM_LEN], tmax[NUM_LEN], rh[NUM_LEN], pr[NUM_LEN];
    char trend[NUM_LEN], dew[NUM_LEN], alt[NUM_LEN], gas[NUM_LEN];
    char air[NUM_LEN + 8];
    float temp = avg_get(&p->temp);
    float press = avg_get(&p->press);
    float hum = avg_get(&p->hum);

    /* Trend over the available history (needs at least two slots). */
    if (p->trend_len >= 2) {
        uint32_t newest = (p->trend_idx + ENV_TREND_SLOTS - 1U) % ENV_TREND_SLOTS;
        uint32_t oldest = (p->trend_idx + ENV_TREND_SLOTS - p->trend_len) % ENV_TREND_SLOTS;
        float hpa_per_h = (p->trend_buf[newest] - p->trend_buf[oldest]) / 100.0f
                          * 60.0f / (float)(p->trend_len - 1U);

        fixed(trend, sizeof(trend), hpa_per_h, 1, true);
    } else {
        snprintf(trend, sizeof(trend), "--");
    }

    if (p->gas.len == 0) {
        snprintf(gas, sizeof(gas), "--");
        snprintf(air, sizeof(air), "no gas data");
    } else {
        fixed(gas, sizeof(gas), avg_get(&p->gas) / 1000.0f, 1, false);
        if (p->gas_baseline > 0.0f) {
            char q[NUM_LEN];

            snprintf(air, sizeof(air), "air=%s %%",
                     fixed(q, sizeof(q), air_quality_pct(avg_get(&p->gas), p->gas_baseline, hum), 0, false));
        } else {
            uint32_t age_s = (p->last.t_ms - p->t_start_ms) / 1000U;

            snprintf(air, sizeof(air), "burn-in %" PRIu32 " s",
                     age_s < ENV_BURN_IN_S ? ENV_BURN_IN_S - age_s : 0U);
        }
    }

    snprintf(buf, len,
             "[%6" PRIu32 " ms] #%-4" PRIu32 " T=%s C (%s..%s)  RH=%s %%  p=%s hPa (%s hPa/h)"
             "  dew=%s C  alt=%s m  gas=%s kOhm  %s  meas=%" PRIu32 " ms  missed=%" PRIu32,
             p->last.t_ms, p->last.seq + 1U,
             fixed(t, sizeof(t), temp, 2, false),
             fixed(tmin, sizeof(tmin), p->temp_min, 2, false),
             fixed(tmax, sizeof(tmax), p->temp_max, 2, false),
             fixed(rh, sizeof(rh), hum, 1, false),
             fixed(pr, sizeof(pr), press / 100.0f, 2, false),
             trend,
             fixed(dew, sizeof(dew), dew_point_c(temp, hum), 1, false),
             fixed(alt, sizeof(alt), altitude_m(press), 0, false),
             gas, air, p->last.meas_ms, p->missed);
}
