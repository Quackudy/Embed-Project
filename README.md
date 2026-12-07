# Night light

STM32 Nucleo-F411RE night light with a KY-018 light sensor, KY-004 mode button,
and KY-016 LED. An ESP32-S3 connects the board to NETPIE; a local website displays
the reported state and sends Auto/Manual, ON/OFF, brightness, and RGB ratio commands.

Manual brightness (0–100%) and RGB color mixing are supported. Choose a spectrum point or set Red and Green percentages; Blue is the remainder.

## Layout

```text
stm32/PROJECT/          STM32CubeIDE project, firmware, IOC configuration, UART tests
esp32/NetpieBridge/     ESP32-S3 Wi-Fi / NETPIE / UART bridge and handler tests
website/               Local HTML/CSS/JavaScript control page and browser tests
docs/reference/        Lab assignment, older NodeMCU tutorial, and example report
PRODUCT.md             Product behavior and constraints
DESIGN.md              Website design system
archive/               Original project ZIP, kept locally and ignored by Git
tools/                 Arduino IDE installer, kept locally and ignored by Git
```

CubeIDE's workspace remains `stm32`; import the project at `stm32/PROJECT`.
Workspace metadata and generated builds are ignored. The old ESP8266 tutorial is
reference material; the actual Wi-Fi board is ESP32-S3.

## Setup

See [website/README.md](website/README.md) for NETPIE devices, wiring, and upload instructions.
Both NETPIE devices must be in the **same Device Group**.

### STM32CubeIDE

Install STM32CubeIDE and select `<repository>/stm32` as the workspace. Use
**File → Import → General → Existing Projects into Workspace**, select
`stm32/PROJECT`, and leave **Copy projects into workspace** unchecked.
Connect the Nucleo's ST-LINK USB port, clean/build `PROJECT`, then flash it using Run/Debug.
The project targets **NUCLEO-F411RE**. Its linker scripts support the GCC 10.3 toolchain
used during development; if regenerating code restores `(READONLY)` attributes and linking
fails, remove those attributes or use a newer compatible toolchain.

### Arduino IDE setup for ESP32-S3

1. Install **Arduino IDE 2.x** from [Arduino's downloads](https://www.arduino.cc/en/software).
   Development used IDE **2.3.11**. On Linux, make the downloaded AppImage executable
   using its file properties before opening it. The installer is not included in Git.
2. Open **File → Preferences** and add this under **Additional Boards Manager URLs**:

   ```text
   https://espressif.github.io/arduino-esp32/package_esp32_index.json
   ```

3. Open **Tools → Board → Boards Manager**, search `esp32`, and install
   **esp32 by Espressif Systems**, version **3.3.12**. This is the tested core version.
   The current sketch uses its built-in ESP-MQTT and certificate bundle; no additional
   Arduino libraries are required. The older lab PDF's ESP8266 package is for a different board.
4. Connect the ESP32-S3 with a **USB data cable**. Use its **USB-to-UART connector**
   if it has two USB connectors: the sketch's PC diagnostic output uses `Serial0`.
   Select **Tools → Board → esp32 → ESP32S3 Dev Module**, or the exact board model if known.
5. Select the ESP32 under **Tools → Port**. On Linux, identify it with:

   ```bash
   ls -l /dev/serial/by-id/
   ```

   The Nucleo is labeled `STM32_STLink`; select the other adapter belonging to the ESP32.
   Device numbers such as `/dev/ttyACM0` can change after reconnecting. On Windows, select
   the ESP32's COM port. If no device appears, first check the cable and your board's USB driver.
6. Open **File → Open** and select `esp32/NetpieBridge/NetpieBridge.ino` from this repository.
   Create `config.h` using the example, as described below. Enter a **2.4 GHz hotspot's**
   name/password and the **ESP32 NETPIE device's** Client ID, Token, and Secret.
   The hotspot must have internet access. Use different NETPIE credentials for the website.
7. Click **Upload →**. The **✓ Verify** button only compiles. Successful upload includes
   `Hash of data verified` or a message that the binary already matches flash.
8. Open **Tools → Serial Monitor**, set **115200 baud**, and press **RESET/EN** on the ESP32.
   Look for Wi-Fi/clock messages followed by `NETPIE connected`. Upload progress appears
   in the Output panel, not in Serial Monitor. Turn **Autoscroll** off to inspect a message.

If uploading stops at `Connecting...`, close other serial terminals. With power off,
temporarily remove the wires between the ESP32 and STM32, then power the ESP32 over USB.
Hold **BOOT**, press/release **RESET/EN**, release **BOOT**, and retry Upload.
Reconnect the UART wiring with power off after upload succeeds. Keep the ESP32 pins
labeled RX/TX free; this project uses **GPIO17/GPIO18** for the STM32 link.

For Linux permission errors, inspect the serial device's owning group using `ls -l /dev/ttyACM*`.
Add your user to that group and log out/back in. Common commands are
`sudo usermod -aG dialout "$USER"` on Ubuntu/Debian or
`sudo usermod -aG uucp "$USER"` on Arch-based systems; use the group actually shown.

Official references: [ESP32 Arduino installation](https://docs.espressif.com/projects/arduino-esp32/en/latest/installing.html),
[ESP32-S3 upload troubleshooting](https://docs.espressif.com/projects/esptool/en/latest/esp32s3/troubleshooting.html).

### Credentials and local website

Local credentials are intentionally excluded from Git:

- Copy `esp32/NetpieBridge/config.example.h` to `config.h` and enter the hotspot and ESP32 credentials.
- Copy `website/config.example.json` to `config.json` and enter the separate website credentials.

Existing local credential files are preserved when reorganizing this checkout.

Run the local page from the repository root:

```bash
python3 -m http.server 8000 --bind 127.0.0.1 --directory website
```

Open http://localhost:8000. Saved website credentials are readable by anyone who can access
the server, so keep it bound to loopback for local use.

## Brightness slider

Upload the current STM32 project and `esp32/NetpieBridge/NetpieBridge.ino`, then hard-refresh
http://localhost:8000. The KY-016 red channel stays on **PB4**; add green and blue as described below for RGB control.
Choose **Manual**, move **Set brightness**, and release it to send one command.
0% switches the light off; a higher setting switches it on at that brightness. Turn off preserves
nonzero brightness; Turn on restores it (or 100% after a 0% setting).
Auto mode uses full brightness when the light sensor calls for light. Returning to Manual
restores its previous brightness setting. Settings reset to 100% on MCU restart.

The board reports `Brightness=0` through `Brightness=100`. The page distinguishes the slider's
requested value from **Board setting**, and confirms only after the board replies and reports
the requested value. Old STM32 firmware still displays status but leaves the slider disabled.

PWM uses **TIM3 channels 1/2/3 on PB4/PB5/PB0**, at 1 kHz with the current 84 MHz timer clock. Initialization
uses CMSIS registers in the `InitLedPwm` user-code section; the IOC reserves the same PWM pin.
Keep that user section when regenerating CubeMX code. PWM brightness is duty cycle, not a
calibrated measurement of perceived brightness.

## RGB spectrum and wiring

Power off both boards before wiring. For a **common-cathode KY-016**, connect:

| KY-016 signal | STM32 Nucleo-F411RE |
|---|---|
| R (red) | **PB4**, TIM3 channel 1 — existing wire |
| G (green) | **PB5**, TIM3 channel 2 — add this wire |
| B (blue) | **PB0**, TIM3 channel 3 — add this wire |
| − / common cathode / GND | **GND** — keep the existing connection |

**PB0 uses a zero and is different from PA0**, which remains connected to the light sensor.
Use the module's printed labels rather than assuming a header order. This firmware expects
active-high color channels and a common cathode. Do not connect the common pin to 5 V.
Use the KY-016's per-channel current-limiting resistors; if your board has none, add a
**330 Ω series resistor on each R/G/B signal** before connecting it to the MCU.

Leave the sensor, button, and ESP32 wiring unchanged:

| Connection | STM32 | ESP32-S3 |
|---|---|---|
| STM32 → ESP32 UART | PC6 (TX) | GPIO18 (RX) |
| ESP32 → STM32 UART | PC7 (RX) | GPIO17 (TX) |
| Common ground | GND | GND |

Upload the updated STM32 firmware **and** `esp32/NetpieBridge/NetpieBridge.ino`, then
hard-refresh the website. In **Auto or Manual**, choose a spectrum point or move Red and Green.
Release to apply. The sliders enforce **R + G ≤ 100%** and calculate **B = 100 − R − G**.
Increasing Red reduces Green if needed to keep the total at 100%. For example, R=25%,
G=50% gives B=25%. Reduce Red first if you want to increase Green beyond its available share.

The spectrum uses the same ratios as the sliders; Green is top-left, Blue bottom-left,
and Red bottom-right. The preview is approximate, not a calibrated LED color measurement.
Brightness scales all three channel duties; at 40% brightness and a 25/50/25 mix,
red/green/blue PWM duties are 10%/20%/10%. Ratios represent shares of the mix, not
three independent 0–100% channel sliders.

Color is always selectable in either mode. Changes preserve power and brightness, including when the light is off. Auto uses the
selected color at its usual 100% brightness when dark. Color and brightness reset to red
(100/0/0) and 100% on MCU restart. The reported **Board mix** changes only after actual
telemetry; older firmware without color fields leaves RGB controls disabled.

Reference: [KY-016 manufacturer pinout and common cathode](https://joy-it.net/en/products/COM-KY016RGBLED).

## Checks

```bash
python3 stm32/PROJECT/tests/test_uart.py
python3 esp32/NetpieBridge/tests/test_netpie.py
node --test website/tests/protocol.test.mjs
```

With Playwright and Chromium installed:

```bash
python3 website/tests/test_browser.py
```

Firmware builds require STM32CubeIDE's ARM toolchain and Arduino-ESP32 3.3.12 or newer.
Browser tests simulate MQTT and do not operate the hardware.
