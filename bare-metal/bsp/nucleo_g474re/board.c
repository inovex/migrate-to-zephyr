#include "board.h"

#define LED_PORT GPIOA
#define LED_PIN  GPIO_PIN_5

#define I2C_TIMEOUT_MS 10

static UART_HandleTypeDef console_uart;
static I2C_HandleTypeDef sensor_i2c;

static void error_handler(void)
{
    __disable_irq();
    for (;;) {
    }
}

/*
 * SYSCLK = 170 MHz from HSI16 via PLL (16 MHz / 4 * 85 / 2).
 * Same settings STM32CubeMX generates for this board.
 */
static void system_clock_config(void)
{
    RCC_OscInitTypeDef osc = {0};
    RCC_ClkInitTypeDef clk = {0};

    HAL_PWREx_ControlVoltageScaling(PWR_REGULATOR_VOLTAGE_SCALE1_BOOST);

    osc.OscillatorType      = RCC_OSCILLATORTYPE_HSI;
    osc.HSIState            = RCC_HSI_ON;
    osc.HSICalibrationValue = RCC_HSICALIBRATION_DEFAULT;
    osc.PLL.PLLState        = RCC_PLL_ON;
    osc.PLL.PLLSource       = RCC_PLLSOURCE_HSI;
    osc.PLL.PLLM            = RCC_PLLM_DIV4;
    osc.PLL.PLLN            = 85;
    osc.PLL.PLLP            = RCC_PLLP_DIV2;
    osc.PLL.PLLQ            = RCC_PLLQ_DIV2;
    osc.PLL.PLLR            = RCC_PLLR_DIV2;
    if (HAL_RCC_OscConfig(&osc) != HAL_OK) {
        error_handler();
    }

    clk.ClockType      = RCC_CLOCKTYPE_HCLK | RCC_CLOCKTYPE_SYSCLK |
                         RCC_CLOCKTYPE_PCLK1 | RCC_CLOCKTYPE_PCLK2;
    clk.SYSCLKSource   = RCC_SYSCLKSOURCE_PLLCLK;
    clk.AHBCLKDivider  = RCC_SYSCLK_DIV1;
    clk.APB1CLKDivider = RCC_HCLK_DIV1;
    clk.APB2CLKDivider = RCC_HCLK_DIV1;
    if (HAL_RCC_ClockConfig(&clk, FLASH_LATENCY_4) != HAL_OK) {
        error_handler();
    }
}

static void led_init(void)
{
    GPIO_InitTypeDef gpio = {0};

    __HAL_RCC_GPIOA_CLK_ENABLE();
    HAL_GPIO_WritePin(LED_PORT, LED_PIN, GPIO_PIN_RESET);

    gpio.Pin   = LED_PIN;
    gpio.Mode  = GPIO_MODE_OUTPUT_PP;
    gpio.Pull  = GPIO_NOPULL;
    gpio.Speed = GPIO_SPEED_FREQ_LOW;
    HAL_GPIO_Init(LED_PORT, &gpio);
}

static void console_init(void)
{
    console_uart.Instance            = LPUART1;
    console_uart.Init.BaudRate       = 115200;
    console_uart.Init.WordLength     = UART_WORDLENGTH_8B;
    console_uart.Init.StopBits       = UART_STOPBITS_1;
    console_uart.Init.Parity         = UART_PARITY_NONE;
    console_uart.Init.Mode           = UART_MODE_TX_RX;
    console_uart.Init.HwFlowCtl      = UART_HWCONTROL_NONE;
    console_uart.Init.OneBitSampling = UART_ONE_BIT_SAMPLE_DISABLE;
    console_uart.Init.ClockPrescaler = UART_PRESCALER_DIV1;
    if (HAL_UART_Init(&console_uart) != HAL_OK) {
        error_handler();
    }
}

/* Called by HAL_UART_Init(): clocks and pins for LPUART1. */
void HAL_UART_MspInit(UART_HandleTypeDef *huart)
{
    RCC_PeriphCLKInitTypeDef periph = {0};
    GPIO_InitTypeDef gpio = {0};

    if (huart->Instance != LPUART1) {
        return;
    }

    periph.PeriphClockSelection = RCC_PERIPHCLK_LPUART1;
    periph.Lpuart1ClockSelection = RCC_LPUART1CLKSOURCE_PCLK1;
    if (HAL_RCCEx_PeriphCLKConfig(&periph) != HAL_OK) {
        error_handler();
    }

    __HAL_RCC_LPUART1_CLK_ENABLE();
    __HAL_RCC_GPIOA_CLK_ENABLE();

    gpio.Pin       = GPIO_PIN_2 | GPIO_PIN_3;
    gpio.Mode      = GPIO_MODE_AF_PP;
    gpio.Pull      = GPIO_NOPULL;
    gpio.Speed     = GPIO_SPEED_FREQ_LOW;
    gpio.Alternate = GPIO_AF12_LPUART1;
    HAL_GPIO_Init(GPIOA, &gpio);
}

/* Called by HAL_Init(). */
void HAL_MspInit(void)
{
    __HAL_RCC_SYSCFG_CLK_ENABLE();
    __HAL_RCC_PWR_CLK_ENABLE();
    /* Disable the internal pull-up on UCPD dead-battery pins (CubeMX default). */
    HAL_PWREx_DisableUCPDDeadBattery();
}

static void cycle_counter_init(void)
{
    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
    DWT->CYCCNT = 0;
    DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;
}

void board_init(void)
{
    HAL_Init();
    system_clock_config();
    cycle_counter_init();
    led_init();
    console_init();
}

void board_led_set(bool on)
{
    HAL_GPIO_WritePin(LED_PORT, LED_PIN, on ? GPIO_PIN_SET : GPIO_PIN_RESET);
}

void board_led_toggle(void)
{
    HAL_GPIO_TogglePin(LED_PORT, LED_PIN);
}

void board_console_write(const char *buf, size_t len)
{
    HAL_UART_Transmit(&console_uart, (const uint8_t *)buf, (uint16_t)len, HAL_MAX_DELAY);
}

/*
 * I2C1, 400 kHz (Fast-mode) from PCLK1 = 170 MHz:
 *   PRESC=3  -> t_presc = 4 / 170 MHz = 23.5 ns
 *   SCLL=59  -> t_low   = 60 * 23.5 ns = 1.41 us (min 1.3 us)
 *   SCLH=33  -> t_high  = 34 * 23.5 ns = 0.80 us (min 0.6 us)
 *   SDADEL=2, SCLDEL=4 (data hold 47 ns, setup 118 ns)
 * plus rise times and synchronisation: ~400 kHz.
 */
#define I2C1_TIMING_400KHZ 0x3042213BU

int board_i2c_init(void)
{
    sensor_i2c.Instance              = I2C1;
    sensor_i2c.Init.Timing           = I2C1_TIMING_400KHZ;
    sensor_i2c.Init.OwnAddress1      = 0;
    sensor_i2c.Init.AddressingMode   = I2C_ADDRESSINGMODE_7BIT;
    sensor_i2c.Init.DualAddressMode  = I2C_DUALADDRESS_DISABLE;
    sensor_i2c.Init.OwnAddress2      = 0;
    sensor_i2c.Init.OwnAddress2Masks = I2C_OA2_NOMASK;
    sensor_i2c.Init.GeneralCallMode  = I2C_GENERALCALL_DISABLE;
    sensor_i2c.Init.NoStretchMode    = I2C_NOSTRETCH_DISABLE;
    if (HAL_I2C_Init(&sensor_i2c) != HAL_OK ||
        HAL_I2CEx_ConfigAnalogFilter(&sensor_i2c, I2C_ANALOGFILTER_ENABLE) != HAL_OK) {
        return -1;
    }
    return 0;
}

/* Called by HAL_I2C_Init(): clocks and pins for I2C1. */
void HAL_I2C_MspInit(I2C_HandleTypeDef *hi2c)
{
    RCC_PeriphCLKInitTypeDef periph = {0};
    GPIO_InitTypeDef gpio = {0};

    if (hi2c->Instance != I2C1) {
        return;
    }

    periph.PeriphClockSelection = RCC_PERIPHCLK_I2C1;
    periph.I2c1ClockSelection   = RCC_I2C1CLKSOURCE_PCLK1;
    if (HAL_RCCEx_PeriphCLKConfig(&periph) != HAL_OK) {
        error_handler();
    }

    __HAL_RCC_GPIOB_CLK_ENABLE();

    /* Open drain; the internal pull-ups only help, sensor breakouts bring
     * their own (same as Zephyr's pinctrl for these pins). */
    gpio.Pin       = GPIO_PIN_8 | GPIO_PIN_9;
    gpio.Mode      = GPIO_MODE_AF_OD;
    gpio.Pull      = GPIO_PULLUP;
    gpio.Speed     = GPIO_SPEED_FREQ_HIGH;
    gpio.Alternate = GPIO_AF4_I2C1;
    HAL_GPIO_Init(GPIOB, &gpio);

    __HAL_RCC_I2C1_CLK_ENABLE();
}

/* HAL addresses are the 7-bit address shifted left by one. */
int board_i2c_read_regs(uint8_t addr, uint8_t reg, uint8_t *buf, size_t len)
{
    return HAL_I2C_Mem_Read(&sensor_i2c, (uint16_t)(addr << 1), reg, I2C_MEMADD_SIZE_8BIT,
                            buf, (uint16_t)len, I2C_TIMEOUT_MS) == HAL_OK ? 0 : -1;
}

int board_i2c_write_regs(uint8_t addr, uint8_t reg, const uint8_t *buf, size_t len)
{
    /* The HAL takes a non-const buffer but only reads from it. */
    return HAL_I2C_Mem_Write(&sensor_i2c, (uint16_t)(addr << 1), reg, I2C_MEMADD_SIZE_8BIT,
                             (uint8_t *)buf, (uint16_t)len, I2C_TIMEOUT_MS) == HAL_OK ? 0 : -1;
}
