# Migrating firmware to Zephyr: one application, four stacks

Reference examples for the talk and article *Firmware erfolgreich nach
Zephyr migrieren* (Embedded Systems Engineering Kongress 2026). The same
small applications are implemented four times: as bare-metal super loop,
on FreeRTOS, on Eclipse ThreadX and on Zephyr. Board: ST NUCLEO-G474RE
(STM32G474RE, Cortex-M4F, 170 MHz).

## Where to start

Each folder is self-contained: its own board support, build files and
pinned dependencies. Some files are therefore duplicated on purpose, so a
reader coming from one technology only sees what they already know.

| Coming from | Read first | Then compare with |
|---|---|---|
| Bare metal, super loop | [`bare-metal/`](bare-metal/) | [`zephyr/`](zephyr/) |
| FreeRTOS | [`freertos/`](freertos/) | [`zephyr/`](zephyr/) |
| Eclipse ThreadX (Azure RTOS) | [`threadx/`](threadx/) | [`zephyr/`](zephyr/) |

The application logic in `apps/common/` (`sensor.c`, `env_proc.c`) is
byte-identical in all four folders. Only `main.c` and the infrastructure
around it differ, so a `diff` between two folders shows exactly what a
migration touches.

## Applications

| App | What it shows |
|---|---|
| `hello_world` | Toolchain, board support, scheduler start (legacy folders only) |
| `01_semaphore` | Periodic task A signals task B with a semaphore, shared data behind a mutex |
| `02_message_queue` | Same, but the sample travels by value through a message queue |
| `03_i2c_bme680` | Bosch BME680 environmental sensor over I2C: vendor library + port layer + board I2C code in the legacy folders, devicetree node + generic sensor API in Zephyr |

## Hardware

- NUCLEO-G474RE (ST-LINK on board, console on the virtual COM port, 115200 baud)
- for `03_i2c_bme680`: any BME680 breakout

| BME680 breakout | NUCLEO-G474RE |
|---|---|
| VCC / VIN | 3V3 |
| GND | GND |
| SCL | D15 (PB8) |
| SDA | D14 (PB9) |

## Getting the sources

The legacy folders pin their dependencies (ST HAL, CMSIS, FreeRTOS,
ThreadX, Bosch SensorAPI) as git submodules. Fetch only those of the
folder you need:

```sh
git clone https://github.com/<owner>/migrate-to-zephyr.git
cd migrate-to-zephyr/freertos
git submodule update --init .
```

The Zephyr folder uses a west manifest instead; see
[`zephyr/README.md`](zephyr/README.md).

## Results at a glance

Measured with `03_i2c_bme680` unless noted; details in the folder READMEs.

| | bare metal | FreeRTOS | ThreadX | Zephyr |
|---|---|---|---|---|
| Own infrastructure code (lines: BSP, linker script, startup glue, RTOS config, sensor port, build files) | 1277 | 1417 | 1652 | 42 |
| RAM (bytes, incl. stacks and heap) | 7360 | 23792 | 14216 | 11520 |
| Additional boards | new BSP | new BSP | new BSP | one devicetree overlay (3 boards included, build-tested) |

Line counts include comments; 380 lines of each legacy BSP are ST's HAL
configuration template. The legacy BSP is written by hand and kept
minimal; a generated vendor project is considerably larger.

Wake-up latency (task A publishes, task B has the sample; CPU cycles at
170 MHz, `-Os`, apps 01 / 02):

| | 01_semaphore | 02_message_queue |
|---|---|---|
| FreeRTOS | 1534 | 1658 |
| ThreadX | 1151 | 945 |
| Zephyr, defaults | 2634 | 2774 |
| Zephyr, no time slicing, no MPU stack guard | 1003 | 1078 |

Zephyr's defaults favour safety (MPU stack guard, time slicing); the
Kconfig overlays in `zephyr/apps/0*/` switch them off one at a time.

## Known issue: Zephyr BME680 driver

Zephyr's in-tree BME680 driver (since v3.7.0) returns the *previous*
measurement from `sensor_sample_fetch()` in steady state. The bug is open
upstream at the time of writing; `zephyr/patches/` contains a fix that
`west patch apply` applies. Details in [`zephyr/README.md`](zephyr/README.md#03_i2c_bme680).

## Toolchains

- Legacy folders: Arm GNU toolchain (`arm-none-eabi-gcc`, newlib-nano),
  CMake >= 3.20, Ninja, OpenOCD. Tested with GCC 15.2 on Fedora 44.
- Zephyr: Zephyr SDK 1.0.1, west.
