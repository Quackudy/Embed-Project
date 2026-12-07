"""Check the production command and telemetry handlers with a host C++ compiler."""
from pathlib import Path
import subprocess
import tempfile

source = (Path(__file__).resolve().parents[1] / "NetpieBridge.ino").read_text()
handlers = source[source.index("constexpr const char *COMMAND_TOPIC"):source.index("void readStm32()")]
stub = r'''
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
using byte = uint8_t;
static uint32_t now = 10000;
uint32_t millis() { return now; }
struct HardwareSerial {
  std::string sent;
  unsigned reports = 0;
  HardwareSerial(int) {}
  void write(byte *p, unsigned n) { sent.append((char *)p, n); }
  void write(char c) { sent += c; }
  void println(const char *) { reports++; }
  void printf(const char *, ...) {}
};
HardwareSerial Serial0(0);
using esp_mqtt_client_handle_t = void *;
using QueueHandle_t = void *;
std::vector<std::string> topics, messages;
int esp_mqtt_client_publish(void *, const char *topic, const char *message, int, int, bool) {
  topics.push_back(topic); messages.push_back(message); return 1;
}
'''
checks = r'''
void command(const char *s) {
  onCommand((char *)COMMAND_TOPIC, (byte *)s, strlen(s));
}
int main() {
  brokerConnected = true;
  command("POWER 1"); assert(messages.back() == "ERR STM32_OFFLINE");
  assert(stm32.sent.empty());
  handleUartLine("Mode=0 Button=RELEASED Light=4095/4095 ADC=0 LED=OFF");
  assert(topics.back() == STATUS_TOPIC);
  assert(Serial0.reports == 1);
  const size_t published = messages.size();
  handleUartLine("Mode=0 Button=RELEASED Light=4095/4095 ADC=0 LED=OFF");
  assert(Serial0.reports == 1 && messages.size() == published);
  now += 1000;
  handleUartLine("Mode=0 Button=RELEASED Light=4095/4095 ADC=0 LED=OFF");
  assert(Serial0.reports == 1 && messages.size() == published + 1);
  command("MODE MANUAL"); assert(stm32.sent == "MODE MANUAL\n");
  assert(awaitingReply);
  command("POWER 1"); assert(messages.back() == "ERR BUSY");
  handleUartLine("OK"); assert(!awaitingReply && messages.back() == "OK");
  command("POWER 1\nMODE AUTO"); assert(messages.back() == "ERR COMMAND");
  command("POWER 2"); assert(messages.back() == "ERR COMMAND");
  const byte embeddedNull[] = {'P','O','W','E','R',' ', '1', 0};
  assert(!allowedCommand(embeddedNull, sizeof(embeddedNull)));
  assert(!allowedCommand((const byte *)"POWER", 5));
  assert(allowedCommand((const byte *)"POWER 0", 7));
  command("POWER 1"); assert(awaitingReply);
  handleUartLine("ERR MANUAL_REQUIRED"); assert(!awaitingReply);
  assert(messages.back() == "ERR MANUAL_REQUIRED");
  now += 3001;
  command("MODE AUTO"); assert(messages.back() == "ERR STM32_OFFLINE");
  for (const char *s : {"BRIGHTNESS 0", "BRIGHTNESS 1", "BRIGHTNESS 25", "BRIGHTNESS 100"})
    assert(allowedCommand((const byte *)s, strlen(s)));
  for (const char *s : {"BRIGHTNESS ", "BRIGHTNESS -1", "BRIGHTNESS 101", "BRIGHTNESS 1000", "BRIGHTNESS 1x", "BRIGHTNESS 2 extra"})
    assert(!allowedCommand((const byte *)s, strlen(s)));
  now += 1;
  handleUartLine("Mode=1 Button=RELEASED Light=100/4095 ADC=3995 LED=OFF Brightness=25");
  command("BRIGHTNESS 100"); assert(awaitingReply);
  assert(stm32.sent.find("BRIGHTNESS 100\n") != std::string::npos);
  assert(sizeof(Command::payload) >= strlen("BRIGHTNESS 100"));
  handleUartLine("OK");
  for (const char *s : {"COLOR 0 0", "COLOR 0 100", "COLOR 100 0", "COLOR 25 50"})
    assert(allowedCommand((const byte *)s, strlen(s)));
  for (const char *s : {"COLOR ", "COLOR 1", "COLOR -1 5", "COLOR 100 1", "COLOR 50 51", "COLOR 101 0", "COLOR 0 1000", "COLOR 1 2 extra", "COLOR 1.5 2", "COLOR 1  2"})
    assert(!allowedCommand((const byte *)s, strlen(s)));
  command("COLOR 25 50"); assert(awaitingReply);
  assert(stm32.sent.find("COLOR 25 50\n") != std::string::npos);
  puts("NETPIE handler tests passed");
}
'''
with tempfile.TemporaryDirectory() as directory:
    path = Path(directory)
    (path / "test.cpp").write_text(stub + handlers + checks)
    subprocess.run(["c++", "-std=c++17", "-Wall", "-Wextra", str(path / "test.cpp"), "-o", str(path / "test")], check=True)
    subprocess.run([str(path / "test")], check=True)
