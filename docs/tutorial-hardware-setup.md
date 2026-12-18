# Build the AgroSmart AI hardware system

This tutorial takes you from an ESP32 and the listed sensors to a working dashboard
connection. By the end, the ESP32 will send sensor readings to the Flask server and
the server will control the relay through `/api/status`.

## What you'll need

- ESP32 development board
- 2 soil-moisture sensor modules
- 1 relay module rated for 5 V
- 1 DC water motor
- 2 IR sensors
- 1 buzzer
- 1 ultrasonic distance sensor
- 1 DHT11 sensor
- 1 float switch
- 1 rain sensor module
- 5 V and 3.3 V supplies as appropriate
- Breadboard, jumper wires, and a 1 kΩ / 2 kΩ voltage-divider pair
- Arduino IDE or Arduino CLI with ESP32 board support
- Arduino libraries: `DHT`, `WiFi`, `WiFiClientSecure`, and `HTTPClient`

The current firmware is
[`esp32/AgroSmartAI_ESP32.ino`](../esp32/AgroSmartAI_ESP32.ino).

## Step 1: Connect the sensors

Use the pin table in [System reference](reference-system.md#hardware-pin-map).

The important wiring rules are:

- Put the ultrasonic ECHO output through a 1 kΩ / 2 kΩ voltage divider before
  GPIO4.
- Never connect the motor directly to GPIO26.
- Use the relay to switch a separate motor supply.
- Connect every component ground to the ESP32 ground.
- Use a transistor or a suitable 3.3 V buzzer if the buzzer needs more current
  than the ESP32 GPIO can provide.

The relay is active-low in the current firmware:

```text
GPIO26 LOW  -> relay ON  -> motor ON
GPIO26 HIGH -> relay OFF -> motor OFF
```

## Step 2: Configure the firmware

Open [`esp32/AgroSmartAI_ESP32.ino`](../esp32/AgroSmartAI_ESP32.ino).

Set:

```cpp
const char* WIFI_SSID = "YOUR_WIFI_SSID";
const char* WIFI_PASSWORD = "YOUR_WIFI_PASSWORD";
const char* SERVER_URL =
    "https://agrosmartai-kf4x.onrender.com";
const char* ESP32_API_KEY = "";
```

The current sketch reads these values directly from the `.ino` file. The
`secrets.h.example` file is a template but is not currently included by the
firmware.

If the server has `ESP32_API_KEY` configured, set the same key in the firmware.
If the server does not have that environment variable, leave the firmware key empty.

## Step 3: Upload and observe the serial output

1. Select your ESP32 board and the correct USB port.
2. Compile and upload `AgroSmartAI_ESP32.ino`.
3. Open the Serial Monitor at 115200 baud.
4. Confirm that Wi-Fi connects and the ESP32 displays its IP address.
5. Confirm that the sketch prints `Sensor POST` messages once per second.

A successful sensor POST looks like this:

```text
Sensor POST: 200, start 42.0%, end 38.0%, pond 67.0%
```

If the POST returns a 401 response, the firmware and server API keys do not match.
If it returns a connection error, verify `SERVER_URL`, Wi-Fi, and internet access.

## Step 4: Confirm live dashboard updates

Open:

https://agrosmartai-kf4x.onrender.com/

The dashboard should show:

- Field start moisture from soil sensor 1
- Field end moisture from soil sensor 2
- Pond water level from the ultrasonic sensor
- DHT11 temperature and humidity
- IR theft states
- Float-switch and rain states
- Server-selected pump state

The dashboard refreshes the `/api/status` endpoint once per second.

## Step 5: Test each safety function

Test with the motor disconnected or with the relay removed from the motor supply.

1. Set the dashboard to **Automatic**.
2. Hold soil sensor 1 below 25% and confirm the server requests the pump ON.
3. Raise both soil sensors above 75% and confirm the server requests the pump OFF.
4. Trigger the float switch's dry state and confirm the pump is OFF.
5. Trigger the rain sensor and confirm the pump is OFF.
6. Trigger one IR sensor and confirm the buzzer sounds.

For the full control rules and current limitations, read
[Control design](explanation-control-design.md).

## What you built

You now have an ESP32 that reads the farm sensors, sends readings to the server,
and applies the server's pump command. The next step is to learn the operating
procedures in [How to run and operate AgroSmart AI](howto-run-and-operate.md).
