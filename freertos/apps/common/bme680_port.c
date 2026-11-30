#include "bme680_port.h"

#include "board.h"

#define HEATER_TEMP_C  320
#define HEATER_TIME_MS 197

static struct bme68x_dev dev;
static struct bme68x_conf conf;
static uint8_t dev_addr;

/* Bosch interface callbacks -> BSP I2C. intf_ptr carries the address. */
static BME68X_INTF_RET_TYPE i2c_read(uint8_t reg, uint8_t *data, uint32_t len, void *intf_ptr)
{
    return board_i2c_read_regs(*(uint8_t *)intf_ptr, reg, data, len) == 0 ? BME68X_INTF_RET_SUCCESS : -1;
}

static BME68X_INTF_RET_TYPE i2c_write(uint8_t reg, const uint8_t *data, uint32_t len, void *intf_ptr)
{
    return board_i2c_write_regs(*(uint8_t *)intf_ptr, reg, data, len) == 0 ? BME68X_INTF_RET_SUCCESS : -1;
}

static int8_t configure(void)
{
    struct bme68x_heatr_conf heatr = {0};
    int8_t rslt;

    conf.os_temp = BME68X_OS_2X;
    conf.os_pres = BME68X_OS_16X;
    conf.os_hum  = BME68X_OS_1X;
    conf.filter  = BME68X_FILTER_OFF;
    conf.odr     = BME68X_ODR_NONE;
    rslt = bme68x_set_conf(&conf, &dev);
    if (rslt != BME68X_OK) {
        return rslt;
    }

    heatr.enable     = BME68X_ENABLE;
    heatr.heatr_temp = HEATER_TEMP_C;
    heatr.heatr_dur  = HEATER_TIME_MS;
    return bme68x_set_heatr_conf(BME68X_FORCED_MODE, &heatr, &dev);
}

int bme680_port_init(bme68x_delay_us_fptr_t delay_us)
{
    static const uint8_t addrs[] = {BME68X_I2C_ADDR_HIGH, BME68X_I2C_ADDR_LOW};
    int8_t rslt = BME68X_E_DEV_NOT_FOUND;

    dev.intf     = BME68X_I2C_INTF;
    dev.read     = i2c_read;
    dev.write    = i2c_write;
    dev.delay_us = delay_us;
    dev.intf_ptr = &dev_addr;
    dev.amb_temp = 25; /* initial guess for the heater calculation */

    for (unsigned i = 0; i < sizeof(addrs); i++) {
        dev_addr = addrs[i];
        rslt = bme68x_init(&dev);
        if (rslt == BME68X_OK) {
            break;
        }
    }
    if (rslt == BME68X_OK) {
        rslt = configure();
    }
    return rslt == BME68X_OK ? dev_addr : rslt;
}

int bme680_port_trigger(uint32_t *wait_ms)
{
    int8_t rslt = bme68x_set_op_mode(BME68X_FORCED_MODE, &dev);

    /* TPH conversion time (us) + heater time, rounded up. */
    *wait_ms = (bme68x_get_meas_dur(BME68X_FORCED_MODE, &conf, &dev) + 999U) / 1000U + HEATER_TIME_MS;
    return rslt;
}

int bme680_port_read(struct env_sample *s)
{
    struct bme68x_data data;
    uint8_t n_fields = 0;
    int8_t rslt = bme68x_get_data(BME68X_FORCED_MODE, &data, &n_fields, &dev);

    if (rslt != BME68X_OK || n_fields == 0) {
        return rslt != BME68X_OK ? rslt : BME68X_W_NO_NEW_DATA;
    }

    /* The library already delivers SI units (float build). */
    s->temp_c   = data.temperature;
    s->press_pa = data.pressure;
    s->hum_pct  = data.humidity;
    s->gas_ohm  = data.gas_resistance;
    s->status   = ((data.status & BME68X_GASM_VALID_MSK) && (data.status & BME68X_HEAT_STAB_MSK))
                      ? ENV_GAS_VALID : 0U;
    return 0;
}
