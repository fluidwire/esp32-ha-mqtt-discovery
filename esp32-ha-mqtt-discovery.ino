/*
 * ESP32 Home Assistant MQTT Auto-Discovery
 * ----------------------------------------
 * Publishes Home Assistant MQTT discovery config topics so a DHT22 sensor
 * shows up automatically in Home Assistant -- no manual YAML. After announcing
 * itself, the device publishes temperature & humidity to a shared state topic
 * every 30 seconds.
 *
 * Required libraries (install via Library Manager):
 *   - "PubSubClient" by Nick O'Leary
 *   - "ArduinoJson" by Benoit Blanchon (v7)
 *   - "DHT sensor library" by Adafruit
 *   - "Adafruit Unified Sensor" by Adafruit (pulled in by DHT lib)
 *
 * Board: any ESP32 dev board (ESP32 core for Arduino installed via Boards Mgr)
 *
 * Wiring:
 *   DHT22 VCC  -> ESP32 3V3
 *   DHT22 GND  -> ESP32 GND
 *   DHT22 DATA -> ESP32 GPIO4 (with 10k pull-up to 3V3)
 *
 * Setup:
 *   1. Copy config.h.example to config.h
 *   2. Edit config.h with your WiFi creds + MQTT broker details
 *   3. Flash. Open Serial Monitor at 115200.
 *
 * Home Assistant (with the MQTT integration + a broker) auto-creates a device
 * named "Fluidwire ESP32 Sensor" with Temperature and Humidity entities.
 *
 * (c) 2026 Fluidwire. Released under the MIT License.
 * https://github.com/fluidwire
 */

#include <WiFi.h>
#include <PubSubClient.h>
#include <ArduinoJson.h>
#include <DHT.h>
#include "config.h"

#define DHT_PIN  4
#define DHT_TYPE DHT22

const uint32_t PUBLISH_INTERVAL_MS = 30000;

WiFiClient   wifiClient;
PubSubClient mqtt(wifiClient);
DHT          dht(DHT_PIN, DHT_TYPE);

uint32_t lastPublish = 0;

// Unique per-device id derived from the ESP32's factory MAC.
char deviceId[24];
char stateTopic[64];

void buildIds() {
  uint64_t mac = ESP.getEfuseMac();
  snprintf(deviceId, sizeof(deviceId), "fluidwire_%04x%08x",
           (uint16_t)(mac >> 32), (uint32_t)mac);
  snprintf(stateTopic, sizeof(stateTopic), "fluidwire/%s/state", deviceId);
}

void connectWiFi() {
  Serial.printf("WiFi: connecting to %s ", WIFI_SSID);
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  Serial.printf(" OK, ip=%s\n", WiFi.localIP().toString().c_str());
}

void connectMQTT() {
  mqtt.setServer(MQTT_HOST, MQTT_PORT);
  mqtt.setBufferSize(512);   // discovery payloads exceed the 256-byte default
  while (!mqtt.connected()) {
    Serial.printf("MQTT: connecting to %s:%u as %s ... ",
                  MQTT_HOST, MQTT_PORT, deviceId);
    bool ok = strlen(MQTT_USER) > 0
      ? mqtt.connect(deviceId, MQTT_USER, MQTT_PASSWORD)
      : mqtt.connect(deviceId);
    if (ok) {
      Serial.println("OK");
    } else {
      Serial.printf("FAIL rc=%d, retry in 5s\n", mqtt.state());
      delay(5000);
    }
  }
}

// Publish one Home Assistant discovery config topic (retained).
void publishDiscovery(const char *kind, const char *name,
                      const char *devClass, const char *unit,
                      const char *valueKey) {
  char configTopic[96];
  snprintf(configTopic, sizeof(configTopic),
           "%s/sensor/%s_%s/config", HA_DISCOVERY_PREFIX, deviceId, kind);

  char valueTemplate[48];
  snprintf(valueTemplate, sizeof(valueTemplate),
           "{{ value_json.%s }}", valueKey);

  char uniqueId[40];
  snprintf(uniqueId, sizeof(uniqueId), "%s_%s", deviceId, kind);

  JsonDocument doc;
  doc["name"]                = name;
  doc["unique_id"]           = uniqueId;
  doc["state_topic"]         = stateTopic;
  doc["device_class"]        = devClass;
  doc["unit_of_measurement"] = unit;
  doc["value_template"]      = valueTemplate;

  JsonObject device = doc["device"].to<JsonObject>();
  device["identifiers"].to<JsonArray>().add(deviceId);
  device["name"]         = "Fluidwire ESP32 Sensor";
  device["manufacturer"] = "Fluidwire";
  device["model"]        = "ESP32 + DHT22";

  char payload[512];
  size_t n = serializeJson(doc, payload, sizeof(payload));
  if (mqtt.publish(configTopic, (const uint8_t *)payload, n, true)) {
    Serial.printf("HA discovery -> %s\n", configTopic);
  } else {
    Serial.printf("HA discovery publish FAILED for %s (payload %u bytes)\n",
                  configTopic, (unsigned)n);
  }
}

void announce() {
  publishDiscovery("temp", "Temperature", "temperature", "\xC2\xB0""C", "temperature");
  publishDiscovery("hum",  "Humidity",    "humidity",    "%",  "humidity");
}

void setup() {
  Serial.begin(115200);
  delay(200);
  buildIds();
  dht.begin();
  connectWiFi();
  connectMQTT();
  announce();
}

void loop() {
  if (WiFi.status() != WL_CONNECTED) connectWiFi();
  if (!mqtt.connected()) {
    connectMQTT();
    announce();   // re-announce after a reconnect so HA stays in sync
  }
  mqtt.loop();

  uint32_t now = millis();
  if (now - lastPublish < PUBLISH_INTERVAL_MS) return;
  lastPublish = now;

  float t = dht.readTemperature();
  float h = dht.readHumidity();
  if (isnan(t) || isnan(h)) {
    Serial.println("DHT read failed, skipping publish");
    return;
  }

  char payload[96];
  snprintf(payload, sizeof(payload),
           "{\"temperature\":%.1f,\"humidity\":%.1f}", t, h);

  if (mqtt.publish(stateTopic, payload)) {
    Serial.printf("state %s -> %s\n", stateTopic, payload);
  } else {
    Serial.println("state publish failed");
  }
}
