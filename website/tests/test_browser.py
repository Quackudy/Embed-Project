"""Run with Playwright installed: python3 website/tests/test_browser.py.

Uses a simulated MQTT client; never connects to a live device or broker.
"""
from functools import partial
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
import os
import threading
from playwright.sync_api import sync_playwright

website = Path(__file__).resolve().parents[1]
screenshots = website.parent / ".impeccable/review"
screenshots.mkdir(parents=True, exist_ok=True)
server = ThreadingHTTPServer(("127.0.0.1", 0), partial(SimpleHTTPRequestHandler, directory=str(website)))
threading.Thread(target=server.serve_forever, daemon=True).start()
url = f"http://127.0.0.1:{server.server_port}"
mock = """
window.sent = [];
window.Paho = {
  Client: class {
    constructor() { window.mqttClient = this; this.online = false; }
    connect(options) { this.online = true; options.onSuccess(); }
    subscribe(topic, options) { options.onSuccess(); }
    isConnected() { return this.online; }
    disconnect() { this.online = false; this.onConnectionLost({errorCode: 0}); }
    send(message) { window.sent.push({topic: message.destinationName, payload: message.payloadString}); }
  },
  Message: class { constructor(text) { this.payloadString = text; } }
};
window.report = text => window.mqttClient.onMessageArrived({
  destinationName: '@msg/nightlight/status', payloadString: text
});
window.reply = text => window.mqttClient.onMessageArrived({
  destinationName: '@msg/nightlight/reply', payloadString: text
});
"""

try:
    with sync_playwright() as p:
        options = {"headless": True, "args": ["--no-sandbox"]}
        if os.environ.get("CHROMIUM_PATH"):
            options["executable_path"] = os.environ["CHROMIUM_PATH"]
        browser = p.chromium.launch(**options)
        page = browser.new_page(viewport={"width": 1440, "height": 1000})
        errors = []
        page.on("pageerror", lambda error: errors.append(str(error)))
        page.route("**/vendor/paho-mqtt-1.1.0.min.js", lambda route: route.fulfill(body=mock, content_type="text/javascript"))
        page.route("**/config.json", lambda route: route.fulfill(
            body='{"clientId":"simulated-test-credential","token":"simulated-token","secret":"simulated-secret"}',
            content_type="application/json"))
        page.clock.install()
        page.goto(url)
        page.wait_for_function("document.getElementById('client-id').value === 'simulated-test-credential'")
        assert page.locator("#token").input_value() == "simulated-token"
        assert page.locator("#secret").input_value() == "simulated-secret"
        assert page.locator("#light-state").inner_text() == "Unknown"
        assert page.locator("#manual").is_disabled()
        for field in ["client-id", "token", "secret"]:
            page.locator(f"#{field}").fill("simulated-test-credential")
        page.locator("#connect-button").click()
        assert page.locator("#connection").inner_text() == "NETPIE connected"
        assert page.locator("#manual").is_disabled()
        page.evaluate("report('Mode=0 Button=RELEASED Light=3200/4095 ADC=895 LED=ON')")
        assert page.locator("#light-on").is_disabled()
        page.locator("#manual").click()
        assert page.locator("#mode-state").inner_text() == "Auto"
        assert page.locator("#manual").is_disabled()
        page.evaluate("reply('OK')")
        assert page.locator("#mode-state").inner_text() == "Auto"
        page.evaluate("report('Mode=1 Button=RELEASED Light=3200/4095 ADC=895 LED=ON')")
        assert page.locator("#mode-state").inner_text() == "Manual"
        assert page.locator("#light-off").is_enabled()
        page.locator("#light-off").click()
        assert page.locator("#light-state").inner_text() == "On"
        page.evaluate("reply('ERR STM32_TIMEOUT')")
        assert page.locator("#page-error").is_visible()
        assert page.locator("#light-state").inner_text() == "On"
        page.locator("#light-off").click()
        page.evaluate("reply('OK'); report('Mode=1 Button=RELEASED Light=3200/4095 ADC=895 LED=OFF')")
        assert page.locator("#light-state").inner_text() == "Off"
        assert page.locator("#page-error").is_hidden()
        assert page.evaluate("sent.map(x => x.payload)") == ["MODE MANUAL", "POWER 0", "POWER 0"]
        assert not page.evaluate("localStorage.length || sessionStorage.length")
        # Captures contain simulated board readings, not hardware evidence.
        page.screenshot(path=str(screenshots / "desktop.png"), full_page=True)
        page.set_viewport_size({"width": 390, "height": 844})
        page.screenshot(path=str(screenshots / "mobile.png"), full_page=True)
        assert page.evaluate("document.documentElement.scrollWidth <= window.innerWidth")
        page.clock.fast_forward(5500)
        assert page.locator("#manual").is_disabled()
        assert "stale" in page.locator("#freshness").inner_text()
        page.evaluate("report('Mode=0 Button=PRESSED Light=ERR ADC=ERR LED=OFF')")
        assert page.locator("#sensor-value").inner_text() == "Sensor unavailable"
        assert page.locator("#light-meter").is_hidden()
        assert page.locator("#light-off").is_disabled()
        page.locator("#manual").click()
        page.clock.fast_forward(7000)
        assert "not confirmed" in page.locator("#command-message").inner_text()
        page.locator("#disconnect-button").click()
        assert page.locator("#connection").inner_text() == "Not connected"
        assert page.locator("#manual").is_disabled()
        assert not errors, errors
        browser.close()
        print("Browser tests passed: confirmation, errors, stale data, responsive layout, no stored credentials")
finally:
    server.shutdown()
    server.server_close()
