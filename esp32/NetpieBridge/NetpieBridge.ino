#include <Arduino.h>
#include <WiFi.h>
#include <mqtt_client.h>
#include <esp_crt_bundle.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <time.h>

#if __has_include("config.h")
#include "config.h"
#else
#include "config.example.h"
#endif

constexpr const char *COMMAND_TOPIC = "@msg/nightlight/command";
constexpr const char *STATUS_TOPIC = "@msg/nightlight/status";
constexpr const char *REPLY_TOPIC = "@msg/nightlight/reply";
HardwareSerial stm32(1);
esp_mqtt_client_handle_t mqtt = nullptr;
volatile bool brokerConnected = false;
QueueHandle_t commandQueue;
struct Command { byte payload[16]; unsigned int length; };
int commandSubscription = -1;
char uartLine[128];
size_t uartLength = 0;
bool discardLine = false;
bool awaitingReply = false;
bool hasStatus = false;
uint32_t commandSentAt = 0;
uint32_t lastStatusAt = 0;
uint32_t lastPublishedAt = 0;
uint32_t lastSerialReportAt = 0;
uint32_t lastNetworkReportAt = 0;
bool clockStarted = false;
volatile bool publishNextStatus = true;

bool readPercent(const byte *payload, unsigned int length, unsigned int &index, unsigned int &value) {
  const unsigned int start = index;
  value = 0;
  while (index < length && payload[index] >= '0' && payload[index] <= '9') {
    if (index - start >= 3) return false;
    value = value * 10U + payload[index++] - '0';
  }
  return index > start && value <= 100U;
}

bool allowedCommand(const byte *payload, unsigned int length) {
  const char *commands[] = {"MODE AUTO", "MODE MANUAL", "POWER 0", "POWER 1"};
  for (const char *command : commands) {
    if (length == strlen(command) && memcmp(payload, command, length) == 0) return true;
  }
  if (length >= 12U && length <= 14U && memcmp(payload, "BRIGHTNESS ", 11U) == 0) {
    unsigned int index = 11, percent;
    return readPercent(payload, length, index, percent) && index == length;
  }
  if (length >= 9U && length <= 13U && memcmp(payload, "COLOR ", 6U) == 0) {
    unsigned int index = 6, r, g;
    return readPercent(payload, length, index, r) && index < length && payload[index++] == ' ' &&
           readPercent(payload, length, index, g) && index == length && r + g <= 100U;
  }
  return false;
}

void onCommand(char *topic, byte *payload, unsigned int length) {
  if (strcmp(topic, COMMAND_TOPIC) != 0) return;
  const char *error = nullptr;
  if (!allowedCommand(payload, length)) error = "ERR COMMAND";
  else if (awaitingReply) error = "ERR BUSY";
  else if (!hasStatus || millis() - lastStatusAt > 3000) error = "ERR STM32_OFFLINE";
  if (error) {
    esp_mqtt_client_publish(mqtt, REPLY_TOPIC, error, 0, 0, false);
    return;
  }
  stm32.write(payload, length);
  stm32.write('\n');
  awaitingReply = true;
  commandSentAt = millis();
}

void handleUartLine(const char *line) {
  if (strncmp(line, "Mode=", 5) == 0) {
    if (millis() - lastSerialReportAt >= 5000) {
      Serial0.println(line);
      lastSerialReportAt = millis();
    }
    hasStatus = true;
    lastStatusAt = millis();
    if (brokerConnected &&
        (publishNextStatus || millis() - lastPublishedAt >= 1000)) {
      if (esp_mqtt_client_publish(mqtt, STATUS_TOPIC, line, 0, 0, false) >= 0) {
        publishNextStatus = false;
        lastPublishedAt = millis();
      }
    }
  } else if (awaitingReply && (strcmp(line, "OK") == 0 || strncmp(line, "ERR ", 4) == 0)) {
    if (brokerConnected) esp_mqtt_client_publish(mqtt, REPLY_TOPIC, line, 0, 0, false);
    awaitingReply = false;
    // Publish the next status even if its state is unchanged.
    publishNextStatus = true;
  }
}

void readStm32() {
  while (stm32.available() > 0) {
    const int value = stm32.read();
    if (value == '\n') {
      if (!discardLine) {
        uartLine[uartLength] = '\0';
        handleUartLine(uartLine);
      }
      uartLength = 0;
      discardLine = false;
    } else if (value != '\r' && !discardLine) {
      if (value < 32 || value > 126 || uartLength >= sizeof(uartLine) - 1) discardLine = true;
      else uartLine[uartLength++] = static_cast<char>(value);
    }
  }
}

void onMqttEvent(void *, esp_event_base_t, int32_t eventId, void *data) {
  const auto event = static_cast<esp_mqtt_event_handle_t>(data);
  if (eventId == MQTT_EVENT_CONNECTED) {
    commandSubscription = esp_mqtt_client_subscribe(mqtt, COMMAND_TOPIC, 0);
    if (commandSubscription < 0) Serial0.println("NETPIE subscription failed");
  } else if (eventId == MQTT_EVENT_SUBSCRIBED && event->msg_id == commandSubscription) {
    if (event->error_handle && event->error_handle->error_type == MQTT_ERROR_TYPE_SUBSCRIBE_FAILED) {
      Serial0.println("NETPIE refused the command subscription; check device permissions.");
      return;
    }
    publishNextStatus = true;
    brokerConnected = true;
    Serial0.println("NETPIE connected");
  } else if (eventId == MQTT_EVENT_DISCONNECTED) {
    brokerConnected = false;
    xQueueReset(commandQueue);
    Serial0.println("NETPIE disconnected; retrying automatically");
  } else if (eventId == MQTT_EVENT_DATA) {
    if (event->current_data_offset != 0 || event->topic_len != strlen(COMMAND_TOPIC) ||
        memcmp(event->topic, COMMAND_TOPIC, event->topic_len) != 0) return;
    if (event->total_data_len != event->data_len ||
        !allowedCommand(reinterpret_cast<const byte *>(event->data), event->data_len)) {
      esp_mqtt_client_publish(mqtt, REPLY_TOPIC, "ERR COMMAND", 0, 0, false);
      return;
    }
    Command command = {};
    command.length = event->data_len;
    memcpy(command.payload, event->data, command.length);
    if (xQueueSend(commandQueue, &command, 0) != pdTRUE)
      esp_mqtt_client_publish(mqtt, REPLY_TOPIC, "ERR BUSY", 0, 0, false);
  } else if (eventId == MQTT_EVENT_ERROR && event->error_handle) {
    const auto error = event->error_handle;
    Serial0.printf("NETPIE error: type=%d auth=%d tls=0x%x socket=%d\n",
                   error->error_type, error->connect_return_code,
                   error->esp_tls_stack_err, error->esp_transport_sock_errno);
  }
}

void setup() {
  Serial0.begin(115200);
  stm32.setRxBufferSize(8192);
  stm32.begin(115200, SERIAL_8N1, 18, 17);
  if (!*WIFI_SSID || !*NETPIE_CLIENT_ID || !*NETPIE_TOKEN) {
    Serial0.println("Fill in config.h credentials, then upload again.");
    return;
  }
  commandQueue = xQueueCreate(1, sizeof(Command));
  if (!commandQueue) {
    Serial0.println("Could not allocate command queue; restart the ESP32.");
    return;
  }
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  Serial0.println("NETPIE bridge started; waiting for Wi-Fi.");
}

void loop() {
  readStm32();
  if (awaitingReply && millis() - commandSentAt >= 3000) {
    if (brokerConnected)
      esp_mqtt_client_publish(mqtt, REPLY_TOPIC, "ERR STM32_TIMEOUT", 0, 0, false);
    awaitingReply = false;
  }
  if (!commandQueue) return;
  Command command;
  if (xQueueReceive(commandQueue, &command, 0) == pdTRUE && brokerConnected)
    onCommand(const_cast<char *>(COMMAND_TOPIC), command.payload, command.length);
  if (WiFi.status() != WL_CONNECTED) {
    if (millis() - lastNetworkReportAt >= 5000) {
      Serial0.printf("Waiting for Wi-Fi (status %d). Check hotspot is on and uses 2.4 GHz.\n", WiFi.status());
      lastNetworkReportAt = millis();
    }
    return;
  }
  if (!clockStarted) {
    Serial0.println("Wi-Fi connected; starting clock sync.");
    configTime(0, 0, "pool.ntp.org", "time.google.com");
    clockStarted = true;
  }
  if (time(nullptr) < 1700000000) {
    if (millis() - lastNetworkReportAt >= 5000) {
      Serial0.println("Waiting for clock sync; hotspot needs internet access.");
      lastNetworkReportAt = millis();
    }
    return;
  }
  if (mqtt) return;
  Serial0.println("Clock synced; connecting to NETPIE over secure WebSocket.");

  // Use the same verified WebSocket endpoint as the browser; no extra Arduino library.
  esp_mqtt_client_config_t config = {};
  config.broker.address.uri = "wss://mqtt.netpie.io:443/mqtt";
  config.broker.verification.crt_bundle_attach = esp_crt_bundle_attach;
  config.credentials.client_id = NETPIE_CLIENT_ID;
  config.credentials.username = NETPIE_TOKEN;
  config.credentials.authentication.password = NETPIE_SECRET;
  config.network.reconnect_timeout_ms = 5000;
  mqtt = esp_mqtt_client_init(&config);
  if (!mqtt) {
    Serial0.println("Could not initialize NETPIE client");
    return;
  }
  if (esp_mqtt_client_register_event(mqtt, MQTT_EVENT_ANY, onMqttEvent, nullptr) != ESP_OK ||
      esp_mqtt_client_start(mqtt) != ESP_OK) {
    Serial0.println("Could not start NETPIE client");
    esp_mqtt_client_destroy(mqtt);
    mqtt = nullptr;
  }
}
