# ESP32-HA-MQTT-DISCOVERY — auto-register an ESP32 sensor in Home Assistant via MQTT discovery

IoT example by [Fluidwire](https://fluidwire.com/).

Announces a DHT22 temperature/humidity sensor to Home Assistant using MQTT discovery, then streams readings to a shared state topic. Home Assistant picks up the device automatically — no manual `configuration.yaml` edits, no restart.

## What it does

- Connects to WiFi using credentials in `config.h`
- Connects to the same MQTT broker Home Assistant uses (e.g. the Mosquitto add-on)
- On boot, publishes two retained discovery config topics under `homeassistant/sensor/.../config` — one for temperature, one for humidity — sharing a single HA "device"
- Every 30 s, publishes JSON to a shared state topic: `{"temperature": 24.5, "humidity": 58.2}`
- Re-announces after any reconnect so Home Assistant stays in sync
- Derives a stable unique device id from the ESP32's factory MAC, so multiple boards don't collide

## Required hardware

- 1x ESP32 dev board (DevKitC, NodeMCU-32, WROOM, S3 — anything with WiFi)
- 1x DHT22 (AM2302) temperature/humidity sensor
- 1x 10 kΩ resistor (DATA-to-VCC pull-up)
- Jumper wires, breadboard

## Required libraries

Install via the Arduino IDE Library Manager (**Sketch → Include Library → Manage Libraries…**):

- **PubSubClient** by Nick O'Leary
- **ArduinoJson** by Benoit Blanchon (v7)
- **DHT sensor library** by Adafruit
- **Adafruit Unified Sensor** by Adafruit (pulled in by DHT lib)

You also need the ESP32 core installed via **Boards Manager**: search for `esp32` by Espressif Systems.

## Wiring

| DHT22 pin | ESP32 pin                         |
|-----------|-----------------------------------|
| VCC (1)   | 3V3                               |
| DATA (2)  | GPIO4 (with 10 kΩ pull-up to 3V3) |
| NC (3)    | not connected                     |
| GND (4)   | GND                               |

The 10 kΩ pull-up on DATA is required. Some DHT22 breakout boards have it on board — check before adding your own.

## Setup

1. Copy `config.h.example` to `config.h`.
2. Edit `config.h` with your WiFi SSID/password and the MQTT broker your Home Assistant talks to. For the Mosquitto add-on, that's your HA host IP on port 1883 with the MQTT username/password you configured.
3. Make sure the **MQTT integration** is enabled in Home Assistant (**Settings → Devices & Services → MQTT**) and that discovery is on (it is by default, prefix `homeassistant`).
4. In the Arduino IDE, select **Tools → Board → ESP32 Dev Module** (or your specific ESP32 board) and the correct COM port.
5. Click **Upload**.

## Expected output

Open **Tools → Serial Monitor**, baud rate **115200**:

```
WiFi: connecting to your-wifi-ssid .... OK, ip=192.168.1.42
MQTT: connecting to 192.168.1.10:1883 as fluidwire_a1b2c3d4e5f6 ... OK
HA discovery -> homeassistant/sensor/fluidwire_a1b2c3d4e5f6_temp/config
HA discovery -> homeassistant/sensor/fluidwire_a1b2c3d4e5f6_hum/config
state fluidwire/fluidwire_a1b2c3d4e5f6/state -> {"temperature":24.5,"humidity":58.2}
```

In Home Assistant, look under **Settings → Devices & Services → MQTT → devices** for **Fluidwire ESP32 Sensor**, with Temperature and Humidity entities. Confirm the raw flow with `mosquitto_sub` if needed:

```
mosquitto_sub -h 192.168.1.10 -u mqtt-user -P mqtt-password -t 'homeassistant/#' -v
```

## Troubleshooting

- **Device never appears in Home Assistant** — discovery prefix mismatch. The sketch uses `HA_DISCOVERY_PREFIX` (default `homeassistant`); it must match the MQTT integration's discovery prefix.
- **`HA discovery publish FAILED ... (payload NNN bytes)`** — the discovery JSON is bigger than the MQTT client buffer. The sketch calls `mqtt.setBufferSize(512)`; if you add fields, raise it further.
- **`DHT read failed, skipping publish`** — pull-up resistor missing, wrong pin, or DHT22 wired backwards. DHT22 needs 1–2 s between reads; the 30 s interval is comfortable.
- **`MQTT: connecting ... FAIL rc=5`** — auth refused. The broker rejected your username/password, or it requires auth and you sent none.
- **Entities show up but stay "unavailable"** — state topic mismatch or the device hasn't published a reading yet. Wait one interval; the config `state_topic` must match what the sketch publishes (it does by construction).
- **WiFi connect spins forever** — `WIFI_SSID` is wrong, or the network is 5 GHz only. ESP32 (non-S3) is 2.4 GHz only.

## Security note

Don't commit `config.h`. The `.gitignore` in this repo already excludes it; only `config.h.example` is tracked. For production use, prefer TLS (`WiFiClientSecure` + port 8883) and a dedicated, least-privilege MQTT user for the device.

## License

MIT — see [LICENSE](LICENSE).

## Got stuck?

Drop by [fluidwire.com](https://fluidwire.com/) — we ship IoT building blocks and are happy to help.
