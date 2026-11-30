# Eclipse ThreadX on NUCLEO-G474RE

"Legacy" reference firmware for the *migrate to Zephyr* examples: upstream
Eclipse ThreadX + ST HAL, built with plain CMake and `arm-none-eabi-gcc`.

The board support (`bsp/`, `cmake/`) and `apps/common/` are identical to
`../freertos` and `../bare-metal`; only the RTOS and the application glue differ.

## Apps

| App | What it shows |
|---|---|
| `hello_world` | Toolchain, BSP, `tx_kernel_enter()` |
| `01_semaphore` | Two threads: periodic Task A signals Task B with a semaphore (ceiling 1), shared sample protected by a mutex |
| `02_message_queue` | Same, but the sample is passed by value through a queue (message size in 32-bit words) |
| `03_i2c_bme680` | BME680 over I2C via the Bosch SensorAPI; Task A sleeps (`tx_thread_sleep`) while the gas heater runs, Task B processes and prints |

## Layout

```
third_party/            git submodules, pinned
  threadx               v6.5.2.202603_rel
  stm32g4xx_hal_driver  v1.2.7
  cmsis_device_g4       v1.2.6   (startup, system_stm32g4xx.c)
  cmsis_core            v5.9.0_20250520
  BME68x_SensorAPI      v4.4.8   (Bosch BME680 driver, BSD-3-Clause)
cmake/arm-none-eabi.cmake   toolchain file
cmake/size_report.py    ram_report/rom_report (like Zephyr's), stdlib-only Python
bsp/nucleo_g474re/      RTOS-agnostic board support (same in all legacy folders)
rtos/                   ThreadX kernel build + tx_initialize_low_level.c (all apps)
apps/common/            shared application code + `APP_MEASURE_LATENCY` option,
                        env_proc (03, all four folders), bme680_port + bme680.cmake (03)
apps/<app>/             main.c, tx_user.h, CMakeLists.txt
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

Latency measurement is on by default; disable with
`-DAPP_MEASURE_LATENCY=OFF`.

Expected output of 01/02, LD2 toggling every second:

```
01_semaphore: ThreadX 6.5.2 on NUCLEO-G474RE
[  1000 ms] #10   avg=27.95 min=25.21 max=29.47 missed=0 lat=... cyc
```

## Notes

- `rtos/tx_initialize_low_level.c` replaces the port's assembly template
  (`ports/cortex_m4/gnu/example_build/tx_initialize_low_level.S`, which
  hard-codes a 6 MHz clock / 100 Hz tick).
- SysTick is shared: `SysTick_Handler` feeds `HAL_IncTick()` always and
  `_tx_timer_interrupt()` once ThreadX is initialised. ST's own ThreadX
  examples move the HAL time base to TIM6 instead.
- `PendSV_Handler` comes from the ThreadX port (`tx_thread_schedule.S`).
- ThreadX has no newlib reentrancy hook; only one thread calls `printf()`.
