# Zephyr on NUCLEO-G474RE

Zephyr versions of the *migrate to Zephyr* examples, written the way a
Zephyr developer would (static kernel objects, devicetree, Kconfig).

This folder holds the applications plus a west manifest (`west.yml`) that
pins the Zephyr version all measurements were taken with
(v4.5.0-rc1+297, `653d367889f`), and one patch for a driver bug
(see [03_i2c_bme680](#03_i2c_bme680)).

## Setup

Prerequisites: the [Zephyr SDK](https://docs.zephyrproject.org/latest/develop/getting_started/index.html)
(tested with 1.0.1) and `west` (`pip install west`). Then create a
workspace; this repository becomes its manifest repository, Zephyr and
the needed modules are cloned next to it:

```sh
west init -m https://github.com/<owner>/migrate-to-zephyr --mf zephyr/west.yml zephyr-ws
cd zephyr-ws
west update                      # Zephyr + cmsis_6, hal_stm32, hal_nxp, hal_silabs
west patch apply                 # applies patches/ as listed in patches.yml
pip install -r zephyr/scripts/requirements.txt
cd migrate-to-zephyr/zephyr      # this folder
```

`west patch list` shows the patch with its upstream status, `west patch
reverse` reverts it.

## Apps

| App | What it shows |
|---|---|
| `01_semaphore` | `K_THREAD_DEFINE`, `K_TIMER_DEFINE` periodic wake, `K_SEM_DEFINE` signal, `K_MUTEX_DEFINE` protecting shared data |
| `02_message_queue` | Same, with `K_MSGQ_DEFINE` passing the sample by value |
| `03_i2c_bme680` | BME680 over I2C with the in-tree driver: a devicetree overlay node + the generic sensor API, device found via its node label `bme680` |

For hello world use Zephyr's own `samples/hello_world`.

`apps/common/sensor.{c,h}` (01, 02) and `apps/common/env_proc.{c,h}` (03) are
byte-identical to the other three folders; `apps/common/Kconfig` provides
`CONFIG_APP_MEASURE_LATENCY` (01, 02).

## Layout

```
west.yml                west manifest: Zephyr revision + module allowlist
patches.yml             patch list for `west patch` (with upstream status)
patches/zephyr/         the patch itself
apps/common/            shared application code + Kconfig option
apps/<app>/
  CMakeLists.txt
  Kconfig               app options (sources ../common/Kconfig)
  prj.conf              GPIO, FPU, FPU sharing
  overlay-*.conf        optional Kconfig fragments, see below
  boards/<board>.overlay         devicetree additions (03: BME680 node)
  src/main.c
```

## Build, flash, run

```sh
west build -b nucleo_g474re apps/01_semaphore -d build/01_semaphore
west flash -d build/01_semaphore -r openocd   # default runner is STM32CubeProgrammer
tio -b 115200 /dev/ttyACM0
```

Disable the latency measurement with
`west build ... -- -DCONFIG_APP_MEASURE_LATENCY=n` (or in `prj.conf`).
It uses Zephyr's timing API (`timing_counter_get()`), which on Cortex-M
reads the DWT cycle counter like the other folders do.

Expected output, LD2 toggling every second:

```
01_semaphore: Zephyr 4.5.0-rc1 on nucleo_g474re/stm32g474xx
[  1000 ms] #10   avg=27.95 min=25.21 max=29.47 missed=0 lat=... cyc
```

## Overlays: what Zephyr's defaults cost

`prj.conf` keeps Zephyr's defaults. Each app has Kconfig overlays that turn
off one default at a time, so its cost can be measured:

| Overlay | Sets | Why it matters |
|---|---|---|
| `overlay-no-timeslicing.conf` | `CONFIG_TIMESLICING=n` | Tickless kernel re-arms the slice timeout on every context switch |
| `overlay-no-stack-guard.conf` | `CONFIG_HW_STACK_PROTECTION=n` | MPU guard region is reprogrammed on every context switch |
| `overlay-speed.conf` | `CONFIG_SPEED_OPTIMIZATIONS=y` | `-O2` instead of `-Os` |

Combine them with `EXTRA_CONF_FILE` (paths relative to the app):

```sh
west build -p -b nucleo_g474re apps/01_semaphore -d build/01_semaphore -- \
    -DEXTRA_CONF_FILE="overlay-no-timeslicing.conf;overlay-no-stack-guard.conf"
```

Measured latency (Task A publish -> Task B has the sample, CPU cycles at
170 MHz, Zephyr 4.5.0-rc1):

| Overlays | 01_semaphore | 02_message_queue |
|---|---|---|
| none (defaults) | 2634 | 2774 |
| no-timeslicing | 1343 | 1418 |
| no-timeslicing + no-stack-guard | 1003 | 1078 |
| no-timeslicing + no-stack-guard + speed | 992 | 960 |

## 03_i2c_bme680

Wiring: VCC -> 3V3, GND -> GND, SCL -> D15 (PB8), SDA -> D14 (PB9). The
overlay places the sensor at 0x77; change `reg` and the node address for a
breakout strapped to 0x76. The driver's oversampling, filter and heater
settings are Kconfig options (`CONFIG_BME680_*`, defaults used here).

**Known driver issue (open upstream at the time of writing):**
`sensor_sample_fetch()` triggers a measurement, then polls the `new_data`
status bit after 1 ms. That bit is still set from the previous measurement
(it stays set until the status register is read), so the driver returns
after ~2 ms with the result of the *previous* fetch, one period old
(`meas=2 ms` in the output instead of ~240 ms). Measured on hardware;
introduced by b67185b90d8 (v3.7.0). Enabling the driver's debug logging
hides the bug, because the log output delays the first poll.

`patches/zephyr/0001-bme680-wait-for-the-measurement-in-sample_fetch.patch`
fixes it: the fetch sleeps for the expected conversion time (240 ms with
the default settings) before polling, as the driver's async path already
does. `west patch apply` applies it; without the patch the app runs, but
prints `meas=2 ms` and lags one sample behind.

### Other boards

The application code does not know the board: `main.c`, `prj.conf` and
`CMakeLists.txt` are the same for every board, only the devicetree overlay
in `boards/` differs. Overlays for three more boards are included; they are
**build-tested only**:

| Board | `-b` | Overlay |
|---|---|---|
| NXP FRDM-K64F | `frdm_k64f` | identical to the NUCLEO one (`&arduino_i2c`) |
| NXP FRDM-MCXN947 | `frdm_mcxn947/mcxn947/cpu0` | identical to the NUCLEO one (`&arduino_i2c`) |
| Silicon Labs xG24-DK2601B | `xg24_dk2601b` | `&i2c0`, address 0x76: the board's BMP384 already sits at 0x77 |

```sh
west build -p -b frdm_k64f apps/03_i2c_bme680 -d build/03_frdm_k64f
```
