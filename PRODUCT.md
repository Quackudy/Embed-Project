# Night light

<!-- impeccable:product-schema 1 -->

## Platform
web

## Stack
Plain HTML, CSS, and JavaScript connected through NETPIE, selected by the user.
ESP32-S3 bridges MQTT commands and STM32 UART telemetry.

## Users
The student building and testing this embedded night-light project.

## Product Purpose
Show actual light status and switch between automatic sensor control and manual website control.

## Capabilities and Constraints
The current version includes Auto/Manual, ON/OFF, and live status.
RGB color and brightness are requested for the next implementation step, after the organized baseline is committed.
STM32 uses KY-018 on PA0, KY-004 on PA10, and the KY-016 red channel on PB4.
Commands are newline-terminated MODE AUTO, MODE MANUAL, POWER 0, and POWER 1.
Manual command reception has not yet been confirmed on hardware. Website success must follow reported state, never a click alone.
The website and ESP32 need separate NETPIE devices in the same group.
The user identified missing/different device groups during setup; cross-device telemetry must be verified after grouping.
The user authorized saving website credentials in website/config.json, ignored by Git.
Both clients use secure MQTT WebSocket on port 443; firmware uses the platform ESP-MQTT client.

## Operating Context
The ESP32 connects to the phone hotspot for internet access. Both boards remain powered over USB.
Assumption: the page is used from a laptop or phone while testing the hardware.

## Product Principles
Show connection freshness. Keep credentials out of committed source and browser storage.
Disable manual power controls in Auto mode. Give recoverable errors.
