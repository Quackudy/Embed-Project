# Local night-light website + NETPIE

The page runs on your laptop. NETPIE relays commands and live reports over the internet:

```text
Local website ⇄ NETPIE ⇄ ESP32-S3 ⇄ STM32 ⇄ red LED / sensor / button
```

This version includes Auto/Manual, red LED ON/OFF, Manual brightness (0–100%), RGB ratio selection, light-sensor readings, and button state.
Brightness and RGB require uploading the current STM32 firmware and ESP32 sketch.
The website cannot fix a disconnected ESP32-to-STM32 command wire: a timeout is shown instead
of pretending the light changed.

## 1. NETPIE setup

At https://portal.netpie.io/ create a project and two devices:

- `nightlight-esp32`: used only by the ESP32 sketch.
- `nightlight-web`: used only by the website.

Put both devices in the **same Device Group**. Keep their Client IDs, Tokens, and Secrets separate.
Do not connect the ESP32 and browser using the same Client ID; they would disconnect each other.
The devices need permission to publish/subscribe to the topics below.

## 2. Upload the ESP32 NETPIE bridge

1. In `esp32/NetpieBridge`, copy `config.example.h` to `config.h`.
2. Fill in the hotspot SSID/password and the **ESP32 device's** Client ID/Token/Secret.
   `config.h` is ignored by Git. Do not put it in the website directory.
3. Use Arduino-ESP32 **3.3.12 or newer**. The sketch uses the core’s built-in ESP-MQTT
   client over secure WebSocket and trusted CA bundle. No extra MQTT library is needed.
4. Open `NetpieBridge.ino`, select your ESP32-S3 board and its port, and upload.
5. Open the ESP32 Serial Monitor at **115200**. Expect `NETPIE connected` after Wi-Fi
   connection and clock synchronization. Wi-Fi and clock wait messages identify stalled setup;
   serial sensor reports are limited to once every five seconds. Internet and outbound port **443** must be available.

Keep the existing wiring and power both boards by USB:

| STM32 Nucleo | ESP32-S3 |
|---|---|
| PC6 (USART6 TX) | GPIO18 (RX) |
| PC7 (USART6 RX) | GPIO17 (TX) |
| GND | GND |

PC6 and PC7 are STM32 pin names, not Arduino D6/D7. The ESP32 pins labeled TX/RX are not used.
Only use GPIO17/18 if exposed and unused on your board.
For the LED, keep R → STM32 PB4 and common − → GND; add G → PB5 and B → PB0.
See the [RGB wiring and resistor instructions](../README.md#rgb-spectrum-and-wiring).

## 3. Run the website locally

From `/home/passa/EmbedProject`:

```bash
python3 -m http.server 8000 --bind 127.0.0.1 --directory website
```

Open http://localhost:8000. Enter the **website device's** Client ID, Token, and Secret, then click Connect.
Alternatively, fill in `website/config.json` and reload: the form loads those values automatically.
This local credential file is ignored by Git. Anyone who can access the web server can read it,
so keep the server bound to `127.0.0.1` when using saved credentials.
The page uses secure MQTT WebSocket at `wss://mqtt.netpie.io:443/mqtt`.
It does not save form entries in browser storage. Use one control page at a time.
The ESP32 also uses `wss://mqtt.netpie.io:443/mqtt`; the old raw-MQTT port 1884 is not used.

For access from a phone, bind the server to `0.0.0.0` and open `http://<laptop-IP>:8000`
from the same network. This makes the page reachable on that network; use the loopback command
above for laptop-only use.

## 4. Test

1. Wait for **Live board report**. If NETPIE connects but no report arrives, check the device group,
   ESP32 configuration, internet connection, and STM32 → ESP32 wiring.
2. Click **Manual**. The reported mode changes only after the board confirms it.
3. Click **Turn off**, then **Turn on**. Wait for confirmation between commands.
4. In Manual, move the brightness slider and release it. Check **Board setting** follows after confirmation.
   0% turns the LED off, and a nonzero value turns it on at that brightness.
5. In either Auto or Manual, choose a spectrum point or adjust Red/Green. Verify Blue is the remainder and **Board mix** updates after confirmation.
6. Choose **Auto** and cover/uncover KY-018. Press KY-004 and check the mode updates on the page.

Without a board report for five seconds, readings are marked stale and controls are disabled.
Sensor ADC errors appear as unavailable readings, not zero. The light scale is relative, not lux.

## Topics and protocol

| Topic | Publisher → receiver | Payload |
|---|---|---|
| `@msg/nightlight/command` | Website → ESP32 | `MODE AUTO`, `MODE MANUAL`, `POWER 0`, `POWER 1`, `BRIGHTNESS 0` through `BRIGHTNESS 100`, `COLOR R G` (0–100 each, R+G≤100) |
| `@msg/nightlight/status` | ESP32 → website | STM32 `Mode=... Button=... Light=... ADC=... LED=... Brightness=... R=... G=... B=...` line |
| `@msg/nightlight/reply` | ESP32 → website | `OK` or `ERR ...` |

Commands are sent without retention, one at a time. Manual mode is required for power and brightness commands. Color editing is available in both Auto and Manual. Blue is computed on the board as 100−R−G. Color changes preserve power/brightness. Auto uses 100%; Manual retains its selected setting.
The browser requires both an `OK` reply and matching reported state before showing confirmation.
No shadow schema or NETPIE built-in dashboard is required for this live-only page.

## Checks

```bash
node --test website/tests/protocol.test.mjs
python3 esp32/NetpieBridge/tests/test_netpie.py
python3 stm32/PROJECT/tests/test_uart.py
```

The optional browser test requires Playwright and Chromium:
`python3 website/tests/test_browser.py`. It simulates MQTT and never controls a real device.

Sources: [NETPIE MQTT](https://docs.netpie.io/en/mqtt-api.html),
[NETPIE WebSocket tutorial](https://netpie.io/tutorials/en/WebsocketWithNodeMCU),
[Eclipse Paho](https://eclipse.dev/paho/clients/js/).
The vendored Paho MQTT JavaScript 1.1.0 client retains its license header; it was downloaded from
https://cdnjs.cloudflare.com/ajax/libs/paho-mqtt/1.1.0/paho-mqtt.min.js.
