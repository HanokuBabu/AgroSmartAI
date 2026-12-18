# AgroSmart AI

AgroSmart AI is a Flask-based irrigation dashboard and ESP32 hardware controller for field irrigation and pond refill.

The live dashboard is available at:

https://agrosmartai-kf4x.onrender.com/

## Documentation

This documentation follows the Diataxis structure used by
[gstack](https://github.com/garrytan/gstack):

| Reader intent | Document | Use it when |
|---|---|---|
| Learning | [Hardware setup tutorial](docs/tutorial-hardware-setup.md) | You are assembling and connecting the ESP32 system for the first time |
| Doing | [How to run and operate AgroSmart AI](docs/howto-run-and-operate.md) | You need to start the server, configure the dashboard, or troubleshoot an operation |
| Looking up facts | [System reference](docs/reference-system.md) | You need exact pins, API fields, thresholds, or endpoint behavior |
| Understanding | [Control design](docs/explanation-control-design.md) | You want to understand the automatic-control and safety architecture |

## Project map

- [`backend/app.py`](backend/app.py) - Flask application, API endpoints, control state, weather, and server-side safety logic
- [`backend/irrigation.py`](backend/irrigation.py) - Crop-stage thresholds and weather-aware recommendation logic
- [`frontend/`](frontend/) - Browser dashboard and simulation tools
- [`esp32/AgroSmartAI_ESP32.ino`](esp32/AgroSmartAI_ESP32.ino) - ESP32 sensor reading, server polling, and relay control
- [`esp32/connections.txt`](esp32/connections.txt) - Hardware pin and power notes
- [`render.yaml`](render.yaml) - Render deployment configuration

## Quick start

1. Read the [hardware setup tutorial](docs/tutorial-hardware-setup.md).
2. Install the Arduino libraries `WiFi`, `WiFiClientSecure`, `HTTPClient`, and `DHT`.
3. Set `WIFI_SSID`, `WIFI_PASSWORD`, `SERVER_URL`, and `ESP32_API_KEY` in
   [`esp32/AgroSmartAI_ESP32.ino`](esp32/AgroSmartAI_ESP32.ino).
4. Upload the sketch to an ESP32.
5. Open the live dashboard and confirm that sensor values begin updating.

For local server commands and operating procedures, see
[How to run and operate AgroSmart AI](docs/howto-run-and-operate.md).

## Current implementation boundaries

- The current ESP32 sketch sends sensor data to `POST /api/sensor`.
- The server stores live state in memory. Restarting the server resets the state.
- Automatic pump decisions use the implemented 25%/75% control bands.
- Crop-stage thresholds shown in the dashboard are used by the recommendation and
  simulation logic, not by the automatic relay controller.
- Weather is used for irrigation recommendations and monitoring. It does not directly
  control the pump.

These boundaries are documented in [System reference](docs/reference-system.md).
