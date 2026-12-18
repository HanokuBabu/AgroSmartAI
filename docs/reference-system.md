# AgroSmart AI system reference

This is the factual reference for the current repository. It describes the
implemented firmware, Flask API, dashboard behavior, and configuration.

## System overview

```text
ESP32 sensors
     |
     | POST /api/sensor every 1 second
     v
Flask server / in-memory system_config
     |
     | GET /api/status every 2 seconds
     v
ESP32 relay and buzzer

Browser dashboard
     |
     +--> GET /api/status every 1 second
     +--> GET /api/weather every 10 minutes
     +--> POST /api/config and /api/manual-pump
```

## Hardware pin map

| Component | ESP32 pin | Firmware behavior |
|---|---:|---|
| Soil sensor 1 | GPIO34 | 12-bit ADC, 20-sample average, converted to 0-100% |
| Soil sensor 2 | GPIO35 | 12-bit ADC, 20-sample average, converted to 0-100% |
| IR sensor 1 | GPIO27 | Input pull-up; LOW means theft detected |
| IR sensor 2 | GPIO14 | Input pull-up; LOW means theft detected |
| Relay IN | GPIO26 | Active-low; LOW turns the relay ON |
| Buzzer | GPIO18 | HIGH turns the buzzer ON |
| Ultrasonic TRIG | GPIO5 | Output trigger pulse |
| Ultrasonic ECHO | GPIO4 | Input; use a 1 kΩ / 2 kΩ voltage divider |
| DHT11 DATA | GPIO19 | Temperature and humidity |
| Float switch | GPIO25 | Input pull-up; LOW means dry |
| Rain sensor | GPIO33 | Input pull-up; LOW means rain detected |

### Soil conversion

The firmware uses:

```text
ADC_DRY = 4095
ADC_WET = 1400
```

The ADC value is mapped from dry-to-wet to 0-100%. The result is constrained to
0-100%.

### Ultrasonic conversion

The firmware assumes a 100 cm tank height:

```text
level = ((100 cm - measured distance cm) / 100 cm) * 100
```

The result is constrained to 0-100%. A zero pulse duration is sent as `-1`, which
the server converts to `None`.

### Rain sensor note

The current firmware uses `digitalRead(GPIO33)` for rain detection. It does not
send `rain_analog`. The `connections.txt` analog-output description is therefore
not the behavior of the current `.ino` file.

## ESP32 network behavior

- Wi-Fi mode: station
- Sensor POST interval: 1 second
- Server status GET interval: 2 seconds
- Sensor endpoint: `POST /api/sensor`
- Status endpoint: `GET /api/status`
- Server URL: configured in `AgroSmartAI_ESP32.ino`
- API key header: `X-ESP32-Key`, when the firmware key is non-empty
- HTTPS client: `WiFiClientSecure.setInsecure()`

The current sketch does not use `POST /api/irrigation/data`. As a result, it does
not currently send `device_id`, telemetry timestamp, pump running state, or pump
runtime.

## Server state

`system_config` is an in-memory Python dictionary. It includes:

| Field | Meaning |
|---|---|
| `crop`, `stage` | Selected crop profile |
| `mode` | `AUTOMATIC` or `MANUAL` |
| `pump_purpose` | `FIELD` or `POND` |
| `pump` | Server pump command, `ON` or `OFF` |
| `pump_reason` | Why the current pump command was selected |
| `soil_moisture_start` | Soil sensor 1 percentage |
| `soil_moisture_end` | Soil sensor 2 percentage |
| `pond_water_level` | Ultrasonic level percentage or `null` |
| `temperature`, `humidity` | DHT11 values or `null` |
| `rain_detected` | Rain Boolean |
| `float_switch_dry` | Dry-borewell Boolean |
| `ir_theft_1`, `ir_theft_2` | Individual IR states |
| `theft_detected` | OR of the two IR states |
| `threshold`, `stop_threshold` | Crop recommendation thresholds |
| `device_id`, `telemetry_timestamp` | Production telemetry fields |
| `pump_running`, `pump_runtime_sec` | Production pump telemetry fields |

The server has no database. A process restart resets this state.

## Automatic control rules

Automatic control runs after sensor updates and configuration changes.

The precedence is:

1. If mode is not `AUTOMATIC`, do nothing.
2. If `float_switch_dry` is true, set pump OFF.
3. If `rain_detected` is true, set pump OFF.
4. If pump purpose is `POND`, apply pond rules.
5. Otherwise apply field-moisture rules.

### Pond rules

| Pond level | Pump command |
|---:|---|
| `<= 25` | ON |
| `>= 75` | OFF |
| Between 25 and 75 | Retain the previous command |
| Missing | OFF, reason `Waiting for pond level` |

### Field rules

| Moisture condition | Pump command |
|---|---|
| Both sensors missing | OFF |
| End sensor `>= 75` | OFF |
| Start sensor `<= 25` or end sensor `<= 25` | ON |
| Start and end sensors both `>= 75` | OFF |
| Between the bands | Retain the previous command |

The crop-stage `threshold` and `stop_threshold` values do not drive the relay
controller. They are used by recommendation and simulation logic.

## Manual control rules

Manual control is available only when `mode` is `MANUAL`.

- `pump=ON` is rejected when `float_switch_dry` is true.
- `pump=ON` is rejected when `rain_detected` is true.
- `pump=OFF` is allowed.
- Invalid commands return HTTP 400.

## API endpoints

### `GET /api/status`

Returns the current `system_config` object.

### `POST /api/config`

Accepts any subset of:

```json
{
  "crop": "Rice",
  "stage": "Flowering",
  "mode": "AUTOMATIC",
  "pump_purpose": "FIELD"
}
```

Invalid values are ignored. Changing pump purpose turns the pump OFF.

### `POST /api/sensor`

Accepts the sensor payload used by the current ESP32 sketch:

```json
{
  "soil_moisture_start": 20,
  "soil_moisture_end": 30,
  "pond_water_level": 60,
  "temperature": 28,
  "humidity": 70,
  "ir_theft_1": false,
  "ir_theft_2": false,
  "rain_detected": false,
  "float_switch_dry": false
}
```

Numeric ranges:

- Moisture: 0-100
- Pond level: `-1` for unavailable, otherwise 0-100
- Temperature: `-999` for unavailable, otherwise -999 to 100
- Humidity: `-999` for unavailable, otherwise 0-100
- `rain_analog`: 0-4095, when supplied

The endpoint requires `X-ESP32-Key` when `ESP32_API_KEY` is set on the server.

### `POST /api/irrigation/data`

Accepts a production telemetry envelope:

```json
{
  "device_id": "ESP32-01",
  "timestamp": 1730000000,
  "mode": "STANDARD",
  "sensors": {
    "soil_moisture_1_pct": 20,
    "soil_moisture_2_pct": 30,
    "pond_level_pct": 60,
    "temperature_c": 28,
    "humidity_pct": 70,
    "ir_sensor_1": false,
    "ir_sensor_2": false,
    "float_switch_dry": false,
    "rain_detected": false,
    "rain_analog": 2000
  },
  "pump": {
    "running": true,
    "runtime_sec": 120
  }
}
```

`mode` must be `STANDARD` or `AQUACULTURE`. `AQUACULTURE` sets pump purpose
to `POND`; `STANDARD` sets it to `FIELD`.

### `POST /api/threshold`

Accepts a start threshold and stop threshold:

```json
{
  "threshold": 35,
  "stop_threshold": 55
}
```

Both values must be 0-100, and start must be lower than stop.

### `POST /api/manual-pump`

Accepts:

```json
{"pump":"ON"}
```

or:

```json
{"pump":"OFF"}
```

### `GET /api/recommendation`

Returns the selected crop, stage, mode, crop thresholds, recommendation decision,
weather status, and current pump command.

### `GET /api/weather?location=Guntur`

Supported location keys:

- Guntur
- Hyderabad
- Vijayawada
- Visakhapatnam
- Chennai
- Bengaluru

The server uses Open-Meteo first and MET Norway as a fallback. Weather responses
are cached for 600 seconds.

### `POST /api/simulate-recommendation`

Runs a recommendation without changing live sensor values or pump controls.

### `POST /api/compare-crops`

Compares all supported crops for one stage and one simulated soil/weather condition.

## Crop-stage recommendation thresholds

| Crop | Seedling | Vegetative | Flowering | Maturity |
|---|---:|---:|---:|---:|
| Rice | 35/55 | 40/60 | 45/65 | 30/50 |
| Cotton | 30/50 | 35/55 | 45/65 | 35/55 |
| Chilli | 35/55 | 40/60 | 45/65 | 40/60 |
| Maize | 30/50 | 40/60 | 45/65 | 30/50 |
| Groundnut | 30/50 | 35/55 | 45/65 | 40/60 |
| Sugarcane | 35/55 | 45/65 | 40/60 | 35/55 |

Each cell is start/stop threshold. These values are used for recommendation and
simulation logic, not automatic relay control.

## Deployment

[`render.yaml`](../render.yaml) defines:

- Runtime: Python
- Build: `pip install -r backend/requirements.txt`
- Start: `gunicorn --chdir backend app:app`
- Health check: `/api/status`

## Related

- [Hardware setup tutorial](tutorial-hardware-setup.md)
- [Operating how-to](howto-run-and-operate.md)
- [Control design](explanation-control-design.md)
