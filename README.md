# BLE Telemetry Lite

[English](./README.md) | [Russian](./README_RU.md)

Firmware for **ESP32-C3**, **ESP32-S3**, and similar microcontrollers, enabling telemetry broadcast from Crossfire and ELRS radio systems over Bluetooth or Wi-Fi.

## Features

* Transmits Crossfire/ELRS telemetry from RC transmitters to phones, tablets, or laptops via Bluetooth or Wi-Fi
* Compatible with transmitters using Aux-serial output as well as direct connection to internal modules (e.g. Jumper RC up to T15)
* Telemetry display supported via [TelemetryViewer](https://github.com/RomanLut/android-taranis-smartport-telemetry/releases), [WebTelemetry](http://telemetry.skydevices.ru), or the built-in web interface

## Hardware

Development boards **ESP32-C3-SuperMini** (recommended) or **ESP32-S3-SuperMini**.
Other ESP32-based boards with BLE and Wi-Fi support may also work, but compatibility is untested and not guaranteed.

<img src="https://github.com/BushlanovDev/ble-telemetry-lite/blob/main/images/esp32-c3_esp32-s3.jpg?raw=true" width="60%" alt="ESP32-C3-SuperMini & ESP32-S3-SuperMini"/>

These boards are compact, affordable, and free from unnecessary components.
If using a different **ESP32-C3** or **ESP32-S3** board, note that pin numbering may differ from the microcontroller's internal pin numbers.
Refer to your board’s datasheet to identify correct pin mappings.

## Wiring

The module connects to the transmitter’s SerialAUX interface using 3 wires:

* 5V
* GND
* Transmitter TX → Module RX pin: GPIO3 on ESP32-C3, GPIO16 on ESP32-S3

The module only receives telemetry, so the transmitter’s RX line is not used and does not need to be connected.

Wiring to a RadioMaster Pocket transmitter example

<img src="https://github.com/BushlanovDev/ble-telemetry-lite/blob/main/images/esp32-c3-supermini_to_rm_pocket.jpg?raw=true" width="50%" alt="Connection to RadioMaster Pocket" title="Connection to RadioMaster Pocket" />

If the transmitter lacks SerialAUX, connect the ELRS/Crossfire internal module’s TX pin directly to the module’s RX pin (GPIO3 on ESP32-C3, GPIO16 on ESP32-S3).

Connection to internal TX on a Jumper T20 transmitter example

<img src="https://github.com/BushlanovDev/ble-telemetry-lite/blob/main/images/esp32-c3-supermini_to_jumper-t20.jpg?raw=true" width="50%" alt="Connection to Jumper T20 internal TX" title="Connection to Jumper T20 internal TX" />

## Automatic sleep

If nothing connects to the module within 2 minutes after power-up or reboot (over Bluetooth in BLE mode, or to the access point in Wi-Fi mode), the module goes into deep sleep and is no longer visible.  
To wake it up, press the RST button on the board or power-cycle it.  
Once a client has connected, the timer stays off until the next reboot.

## Flashing

Download the archive matching your board from [Releases](https://github.com/BushlanovDev/ble-telemetry-lite/releases) and unpack it.
It contains `bootloader.bin`, `partitions.bin`, `boot_app0.bin`, `firmware.bin`, and `merged.bin` (all four files as a single image).  
The bootloaders differ between boards - use the archive for your chip only.

### Firmware via web interface

Switch between BLE and Wi-Fi modes by pressing the **Boot** button on the module.

In Wi-Fi mode, connect to the **BLE Telemetry Lite** access point using the password: **12345678**.  
The web interface is accessible at [http://192.168.4.1](http://192.168.4.1).  
Open the web interface, go to the **Update** tab and upload `firmware.bin` from the release ZIP
matching your chip (`esp32c3-supermini-*.zip` for ESP32-C3, `esp32s3-supermini-*.zip` for ESP32-S3).   
OTA updates the application only and preserves your settings. The remaining files
in the ZIP (`bootloader.bin`, `partitions.bin`, `boot_app0.bin`, `merged.bin`) are only needed
for wired flashing of a blank chip or one that needs recovery.

<img src="https://github.com/BushlanovDev/ble-telemetry-lite/blob/main/images/web-interface.png?raw=true" alt="Web Interface" title="Web Interface" />

### Firmware via Flash Download Tool

Download [Flash Download Tool](https://docs.espressif.com/projects/esp-test-tools/en/latest/esp32c3/production_stage/tools/flash_download_tool.html), set the settings as shown in the screenshot and don't forget to specify your COM port.

<img src="https://github.com/BushlanovDev/ble-telemetry-lite/blob/main/images/flasher-tool.png?raw=true" alt="Flash Download Tool" />

### Flashing via esptool

**Option 1: browser, nothing to install**

1. Open [esp.huhn.me](https://esp.huhn.me/) in Chrome, Edge, or Opera.
2. Select `merged.bin`, connect the board via USB, pick the serial port, and click **Connect**.
3. Click **Erase** (full chip erase), then **Program**.

**Option 2: esptool, single file**

```bash
pip install esptool
esptool --chip esp32c3 write_flash 0x0 merged.bin
```

**Option 3: esptool, separate files**

```bash
esptool --chip esp32c3 write_flash 0x0 bootloader.bin 0x8000 partitions.bin 0xE000 boot_app0.bin 0x10000 firmware.bin
```

For the S3 board use `--chip esp32s3` instead of `--chip esp32c3`. In esptool 4.x and older the command is called `esptool.py`.

If the board was running other firmware before, erase the flash first:

```bash
esptool --chip esp32c3 erase_flash
```

Flashing `merged.bin` (or erasing the flash) resets device settings (mode, baudrate, name) to factory defaults - this is normal when flashing for the first time.

## UART speed and diagnostics

**Auto** waits for input at 115200 on a new device. An upgrade preserves an existing manual setting. Select **Settings → Auto → Save** or use `baud auto` over BLE.

```sh
python -m pip install bleak
python tools/ble_config.py baud auto
python tools/ble_config.py baud 115200
python tools/ble_config.py diagnostics
python tools/ble_config.py mode web
```

Auto tries the last confirmed rate first, then 115200, 57600, 400000, 921600, 1870000, 3750000 and 5250000 once each per pass. Three CRC-valid frames within two seconds lock the rate until reboot or a settings change. 5250000 exceeds the SDK's stated maximum. Verify it on your board.

| State | Behavior |
|---|---|
| WAITING | No cycling without bytes. The sleep timer still applies. |
| DETECTING | Checking rates. Two seconds of silence return the device to WAITING. |
| LOCKED | Rate saved. Signal loss does not start another search. |
| FAILED | Two unsuccessful passes. Wait for two seconds of silence followed by new bytes, or select Auto again. |
| MANUAL | Fixed rate. |

If a mismatched rate yields no UART bytes, select the speed manually. NVS keys `auto_baud`, `last_auto` and `serial_baudrate` store the mode, last confirmed automatic rate and manual speed. Probe rates are never persisted.

In Wi-Fi mode, **Diagnostics** reads `GET /diagnostics` once per second while visible. In BLE mode use `diagnostics` or a long GATT read of FFF5 in service FFF1. Reading characteristic FFF1 returns the actual speed as a little-endian uint32. Write zero for Auto. HTTP accepts `POST /settings?serial_baudrate=auto` or a number. The `auto_baud` flag in `GET /settings` identifies the selected mode.

| JSON fields | Meaning |
|---|---|
| version, state, baud, uart_status | Format version 1, detection state, baud rate, UART status (1 OK, 2 no input, 3 bad data) |
| rx_bytes_s, valid_frames_s | Bytes and CRC-valid frames per second, including filtered frames |
| crc_errors, length_errors, resyncs, overflows | CRC and length errors, successful resyncs, UART FIFO or buffer overflow events since boot |
| clients, sent_frames_s | Wi-Fi only. WebSocket connections and frames queued per second |
| mtu, notifications_s | BLE only. MTU in bytes and successful telemetry notifications per second |
| dropped, free_heap, uptime_s | Failed sends since boot, free heap bytes and uptime in seconds |

Send statistics exclude idle frames. Queue acceptance does not confirm delivery.

In **Telemetry**, stale values turn red. Only the warning pulses. Loss of GPS retains the last valid coordinates. Distance integrates average speed over intervals up to 15 seconds and skips link outages. **Disconnect** or a page reload clears the readings.

## Developer checks

Run from the repository root with Python 3.10+, g++ with C++11 support, Node.js 22 and PlatformIO.

```sh
python tests/run.py
python -m unittest discover -s tests
node --test tests/web.test.js
pio run -e esp32c3supermini -e esp32s3supermini -j 2
python tests/check_images.py
```

The final step checks the application and bootloader headers for both targets and compares the embedded gzip page with its source. GitHub Actions runs the checks on pushes and pull requests.

On hardware, boot without a model, start telemetry later (use `tools/crsf_mock` on a second ESP32), interrupt and restore the stream, and read FFF5 at MTU 23 and 67. In Wi-Fi mode verify the last position persists, select an incompatible image, interrupt an upload and retry with the correct firmware.bin.

## License

This repository's source code is available under the [MIT License](LICENSE).
