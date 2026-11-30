# Night light

STM32 Nucleo-F411RE night light with a KY-018 light sensor, KY-004 mode button,
and KY-016 LED. An ESP32-S3 connects the board to NETPIE; a local website displays
the reported state and sends Auto/Manual and ON/OFF commands.

RGB selection and brightness are the next planned feature; they are not implemented in this commit.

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
