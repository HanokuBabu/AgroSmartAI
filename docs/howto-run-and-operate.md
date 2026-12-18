# How to run and operate AgroSmart AI

Use this guide to start the server, configure the dashboard, test a sensor payload,
and diagnose common problems.

## Prerequisites

- Python 3.12
- The packages in [`backend/requirements.txt`](../backend/requirements.txt)
- An ESP32 with the current firmware, or a test client such as `curl`
- Optional: `ESP32_API_KEY` for authenticated sensor writes

## Start the server locally

From the repository root:

```powershell
python -m venv backend\venv
backend\venv\Scripts\python.exe -m pip install -r backend\requirements.txt
backend\venv\Scripts\python.exe backend\app.py
```

Open:

http://127.0.0.1:5000/

Verify the server:

```powershell
curl.exe http://127.0.0.1:5000/api/status
```

The response is the current in-memory `system_config` object.

## Configure crop, stage, and mode

Use the dashboard controls, or call the API:

```powershell
curl.exe -X POST http://127.0.0.1:5000/api/config `
  -H "Content-Type: application/json" `
  -d "{\"crop\":\"Rice\",\"stage\":\"Flowering\",\"mode\":\"AUTOMATIC\"}"
```

Supported crops are Rice, Cotton, Chilli, Maize, Groundnut, and Sugarcane.
Supported stages are Seedling, Vegetative, Flowering, and Maturity.

## Select field or pond operation

```powershell
curl.exe -X POST http://127.0.0.1:5000/api/config `
  -H "Content-Type: application/json" `
  -d "{\"pump_purpose\":\"POND\"}"
```

Changing pump purpose turns the server's pump command OFF before the new purpose
is applied.

## Send a test sensor reading

Without an API key:

```powershell
curl.exe -X POST http://127.0.0.1:5000/api/sensor `
  -H "Content-Type: application/json" `
  -d "{\"soil_moisture_start\":20,\"soil_moisture_end\":30,\"pond_water_level\":60,\"temperature\":28,\"humidity\":70,\"ir_theft_1\":false,\"ir_theft_2\":false,\"rain_detected\":false,\"float_switch_dry\":false}"
```

If `ESP32_API_KEY` is set, add:

```text
X-ESP32-Key: your-configured-key
```

The server validates the sensor ranges and returns the selected pump state.

## Use manual pump control

1. Set the mode to `MANUAL`.
2. Send the command:

```powershell
curl.exe -X POST http://127.0.0.1:5000/api/manual-pump `
  -H "Content-Type: application/json" `
  -d "{\"pump\":\"ON\"}"
```

The server rejects ON while the float switch reports dry or rain is detected.
The server rejects every command unless the mode is MANUAL.

## Verify the live system

Check these URLs:

- `/api/status` - current state
- `/api/recommendation` - crop and weather recommendation
- `/api/weather?location=Guntur` - current weather and 24-hour forecast
- `/` - browser dashboard

The dashboard reads `/api/status` every second and refreshes weather every 10 minutes.

## Troubleshooting

### Sensor POST returns 401

The server has `ESP32_API_KEY` configured. Set the same value in the firmware
`ESP32_API_KEY` constant and upload again.

### Sensor POST returns 400

Check the JSON field types and ranges. Start/end moisture and pond level must be
numeric, and Boolean sensor states must be JSON Booleans.

### Dashboard says Backend offline

Confirm the server is running and that `SERVER_URL` is correct. For HTTPS hosting,
the ESP32 uses `WiFiClientSecure.setInsecure()` in the current firmware.

### Pump stays OFF

Check:

- The server mode is `AUTOMATIC`
- `float_switch_dry` is false
- `rain_detected` is false
- Sensor readings have arrived
- The selected purpose is FIELD or POND

### Pump does not react to crop thresholds

This is expected in the current implementation. Automatic pump control uses
hard-coded 25%/75% bands. Crop-stage thresholds are used by recommendation and
simulation logic.

### State disappears after restart

The server stores state in memory. Restarting the process resets crop, sensor,
mode, and pump state to defaults.

For exact fields and endpoint behavior, read the
[System reference](reference-system.md).
