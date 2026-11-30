# FreeRTOS on NUCLEO-G474RE

"Legacy" reference firmware for the *migrate to Zephyr* examples: upstream
FreeRTOS kernel + ST HAL, built with plain CMake and `arm-none-eabi-gcc`.

## Apps

| App | What it shows |
|---|---|
| `hello_world` | Toolchain, BSP, scheduler start |
| `01_semaphore` | Two tasks: periodic Task A signals Task B with a binary semaphore, shared sample protected by a mutex |
| `02_message_queue` | Same, but the sample is passed by value through a queue |
| `03_i2c_bme680` | BME680 over I2C via the Bosch SensorAPI; Task A sleeps (`vTaskDelay`) while the gas heater runs, Task B processes and prints |

01 and 02 use the shared application code in `apps/common/sensor.{c,h}`
(simulated sensor, moving average, min/max), identical in all four
folders. Only `main.c` differs, so it shows the kernel APIs side by side.

## Layout

```
third_party/            git submodules, pinned
  FreeRTOS-Kernel       V11.3.1
  stm32g4xx_hal_driver  v1.2.7
  cmsis_device_g4       v1.2.6   (startup, system_stm32g4xx.c)
  cmsis_core            v5.9.0_20250520
  BME68x_SensorAPI      v4.4.8   (Bosch BME680 driver, BSD-3-Clause)
cmake/arm-none-eabi.cmake   toolchain file
cmake/size_report.py    ram_report/rom_report (like Zephyr's), stdlib-only Python
bsp/nucleo_g474re/      RTOS-agnostic board support (identical in all legacy folders)
  board.cmake           CPU flags, HAL library, `bsp` target, `flash` target
  board.c/.h            170 MHz clock (HSI+PLL), LD2 (PA5), LPUART1 console,
                        DWT cycle counter, I2C1 (PB8/PB9, 400 kHz, blocking)
  syscalls.c            newlib: printf -> UART (LF -> CRLF), bounded _sbrk
  stm32g4xx_it.c        fault handlers
  STM32G474RETX_FLASH.ld
rtos/                   FreeRTOS kernel build + SysTick/hook glue (all apps)
apps/common/            shared application code + `APP_MEASURE_LATENCY` option,
                        env_proc (03, all four folders), bme680_port + bme680.cmake (03)
apps/<app>/             main.c, FreeRTOSConfig.h, CMakeLists.txt
```

## BME680 wiring (03_i2c_bme680)

| BME680 breakout | NUCLEO-G474RE |
|---|---|
| VCC / VIN | 3V3 |
| GND | GND |
| SCL | D15 (PB8, I2C1) |
| SDA | D14 (PB9, I2C1) |

The sensor is probed at 0x77, then 0x76 (set by the breakout's SDO pin).
Settings match Zephyr's driver defaults: oversampling T x2 / P x16 / H x1,
filter off, gas heater 320 degC for 197 ms, forced mode once per second.

## Prerequisites (Fedora)

```sh
sudo dnf install arm-none-eabi-gcc-cs arm-none-eabi-gcc-cs-c++ \
                 arm-none-eabi-binutils-cs arm-none-eabi-newlib cmake ninja-build openocd
git submodule update --init .   # from this folder: fetches only its submodules
```

## Build, flash, run

```sh
cmake -S apps/01_semaphore -B build/01_semaphore -G Ninja
cmake --build build/01_semaphore                  # -> build/01_semaphore/semaphore.{elf,hex,bin}
cmake --build build/01_semaphore --target flash   # builds, then flashes via ST-LINK/OpenOCD
cmake --build build/01_semaphore --target rom_report  # ROM per file/symbol (also ram_report, footprint)
tio -b 115200 /dev/ttyACM0
```

Latency measurement (Task A publish -> Task B has the sample, in CPU
cycles) is on by default; disable with `-DAPP_MEASURE_LATENCY=OFF`.

The `flash` target runs `openocd -f board/st_nucleo_g4.cfg -c "program
<app>.elf verify reset exit"`. Override the config with
`-DOPENOCD_BOARD_CFG=...` if needed.

Expected output of 01/02, LD2 toggling every second:

```
01_semaphore: FreeRTOS V11.3.1 on NUCLEO-G474RE
[  1000 ms] #10   avg=27.95 min=25.21 max=29.47 missed=0 lat=... cyc
[  2000 ms] #20   avg=29.58 min=28.88 max=30.25 missed=0 lat=... cyc
```

## Notes

- SysTick is shared: `SysTick_Handler` (in `rtos/freertos_hooks.c`) feeds
  both `HAL_IncTick()` and `xPortSysTickHandler()` at 1 kHz, the same pattern
  CubeMX produces when the HAL time base is left on SysTick.
- `SVC_Handler` / `PendSV_Handler` are the FreeRTOS port handlers, mapped by
  `#define`s in `FreeRTOSConfig.h`.
- `configUSE_NEWLIB_REENTRANT=1` gives every task its own newlib `_reent`.
