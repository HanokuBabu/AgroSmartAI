
from flask import Flask, jsonify, request

import requests
import time
import hmac
import os
from datetime import datetime, timezone
from pathlib import Path

from irrigation import (
    get_irrigation_recommendation,
    get_crop_thresholds
)

app = Flask(
    __name__,
    static_folder=str(Path(__file__).resolve().parent.parent / "frontend"),
    static_url_path=""
)


# ==========================================
# AGROSMART AI CONFIGURATION
# ==========================================

system_config = {
    "crop": "Rice",
    "stage": "Seedling",
    "mode": "AUTOMATIC",
    "pump_purpose": "FIELD",
    "pump": "OFF",
    "pump_running": False,
    "pump_runtime_sec": 0.0,
    "pump_reason": "Waiting for sensor data",
    "device_id": None,
    "telemetry_timestamp": None,
    "rain_analog": None,
    "soil_moisture": None,
    "soil_moisture_start": None,
    "soil_moisture_end": None,
    "threshold": 35.0,
    "stop_threshold": 55.0,
    "sensor_last_updated": None,
    "pond_water_level": None,
    "temperature": None,
    "humidity": None,
    "rain_detected": False,
    "float_switch_dry": False,
    "ir_theft_1": False,
    "ir_theft_2": False,
    "theft_detected": False,
    "theft_last_updated": None,
    "local_button": "RELEASED",
    "weather_location": "Guntur"
}


# ==========================================
# LIVE WEATHER CONFIGURATION
# ==========================================

WEATHER_LOCATIONS = {
    "Guntur": {
        "label": "Guntur, Andhra Pradesh",
        "latitude": 16.3067,
        "longitude": 80.4365
    },
    "Hyderabad": {
        "label": "Hyderabad, Telangana",
        "latitude": 17.3850,
        "longitude": 78.4867
    },
    "Vijayawada": {
        "label": "Vijayawada, Andhra Pradesh",
        "latitude": 16.5062,
        "longitude": 80.6480
    },
    "Visakhapatnam": {
        "label": "Visakhapatnam, Andhra Pradesh",
        "latitude": 17.6868,
        "longitude": 83.2185
    },
    "Chennai": {
        "label": "Chennai, Tamil Nadu",
        "latitude": 13.0827,
        "longitude": 80.2707
    },
    "Bengaluru": {
        "label": "Bengaluru, Karnataka",
        "latitude": 12.9716,
        "longitude": 77.5946
    }
}

WEATHER_CACHE_SECONDS = 600

weather_cache = {
    "location": None,
    "data": None,
    "updated_at": 0
}


# ==========================================
# AUTOMATIC IRRIGATION CONTROLLER
# ==========================================

def automatic_irrigation_control():

    if system_config["mode"] != "AUTOMATIC":
        return

    if system_config["float_switch_dry"]:
        system_config["pump"] = "OFF"
        system_config["pump_reason"] = "Borewell is dry"
        return

    if system_config["rain_detected"]:
        system_config["pump"] = "OFF"
        system_config["pump_reason"] = "Rain detected"
        return

    if system_config["pump_purpose"] == "POND":
        level = system_config["pond_water_level"]

        if level is None:
            system_config["pump"] = "OFF"
            system_config["pump_reason"] = "Waiting for pond level"
            return

        if level <= 25:
            system_config["pump"] = "ON"
            system_config["pump_reason"] = "Pond water level is low"

        elif level >= 75:
            system_config["pump"] = "OFF"
            system_config["pump_reason"] = "Pond water level is full"

        return

    start_moisture = system_config["soil_moisture_start"]
    end_moisture = system_config["soil_moisture_end"]

    if start_moisture is None and end_moisture is None:
        system_config["pump"] = "OFF"
        system_config["pump_reason"] = "Waiting for soil sensors"
        return

    if end_moisture is not None and end_moisture >= 75:
        system_config["pump"] = "OFF"
        system_config["pump_reason"] = "Field end moisture is sufficient"
        return

    if (
        (start_moisture is not None and start_moisture <= 25)
        or (end_moisture is not None and end_moisture <= 25)
    ):
        system_config["pump"] = "ON"
        system_config["pump_reason"] = "Soil moisture is low"

    elif (
        start_moisture is not None
        and start_moisture >= 75
        and end_moisture is not None
        and end_moisture >= 75
    ):
        system_config["pump"] = "OFF"
        system_config["pump_reason"] = "Field moisture is sufficient"

    # Between thresholds, retain the previous pump state.


# ==========================================
# LOAD CROP-STAGE THRESHOLDS
# ==========================================

def update_crop_thresholds():

    start, stop = get_crop_thresholds(
        system_config["crop"],
        system_config["stage"]
    )

    system_config["threshold"] = float(start)
    system_config["stop_threshold"] = float(stop)


# ==========================================
# HOME
# ==========================================

@app.route("/")
def home():

    return app.send_static_file("index.html")


# ==========================================
# DASHBOARD STATUS
# ==========================================

@app.route("/api/status")
def status():

    return jsonify(system_config)


# ==========================================
# CROP AND STAGE CONFIGURATION
# ==========================================

@app.route("/api/config", methods=["POST"])
def update_config():

    data = request.get_json(silent=True) or {}

    valid_crops = [
        "Rice", "Cotton", "Chilli",
        "Maize", "Groundnut", "Sugarcane"
    ]

    valid_stages = [
        "Seedling", "Vegetative",
        "Flowering", "Maturity"
    ]

    if data.get("crop") in valid_crops:
        system_config["crop"] = data["crop"]

    if data.get("stage") in valid_stages:
        system_config["stage"] = data["stage"]

    if data.get("mode") in ["AUTOMATIC", "MANUAL"]:
        system_config["mode"] = data["mode"]

    if data.get("pump_purpose") in ["FIELD", "POND"]:
        if data["pump_purpose"] != system_config["pump_purpose"]:
            system_config["pump"] = "OFF"
            system_config["pump_reason"] = "Pump purpose changed"

        system_config["pump_purpose"] = data["pump_purpose"]

    update_crop_thresholds()
    automatic_irrigation_control()

    return jsonify({
        "message": "Configuration updated successfully",
        "configuration": system_config
    })


def apply_sensor_payload(data):
    start_moisture = data.get("soil_moisture_start")
    if start_moisture is None:
        start_moisture = data.get("soil_moisture")

    if (
        isinstance(start_moisture, bool)
        or not isinstance(start_moisture, (int, float))
        or not 0 <= start_moisture <= 100
    ):
        raise ValueError("Start moisture must be between 0 and 100.")

    end_moisture = data.get("soil_moisture_end")
    if (
        end_moisture is not None
        and (
            isinstance(end_moisture, bool)
            or not isinstance(end_moisture, (int, float))
            or not 0 <= end_moisture <= 100
        )
    ):
        raise ValueError("End moisture must be between 0 and 100.")

    pond_level = data.get("pond_water_level")
    if (
        pond_level is not None
        and (
            isinstance(pond_level, bool)
            or not isinstance(pond_level, (int, float))
            or not -1 <= pond_level <= 100
        )
    ):
        raise ValueError("Pond water level must be between 0 and 100.")

    temperature = data.get("temperature")
    if (
        temperature is not None
        and (
            isinstance(temperature, bool)
            or not isinstance(temperature, (int, float))
            or not -999 <= temperature <= 100
        )
    ):
        raise ValueError("Temperature is outside the supported range.")

    humidity = data.get("humidity")
    if (
        humidity is not None
        and (
            isinstance(humidity, bool)
            or not isinstance(humidity, (int, float))
            or not -999 <= humidity <= 100
        )
    ):
        raise ValueError("Humidity must be between 0 and 100.")

    rain_analog = data.get("rain_analog")
    if (
        rain_analog is not None
        and (
            isinstance(rain_analog, bool)
            or not isinstance(rain_analog, (int, float))
            or not 0 <= rain_analog <= 4095
        )
    ):
        raise ValueError("Rain analog value must be between 0 and 4095.")

    bool_fields = [
        "ir_theft_1",
        "ir_theft_2",
        "rain_detected",
        "float_switch_dry"
    ]

    for field in bool_fields:
        if field in data and not isinstance(data[field], bool):
            raise ValueError(f"{field} must be a boolean.")

    system_config["soil_moisture"] = float(start_moisture)
    system_config["soil_moisture_start"] = float(start_moisture)
    system_config["soil_moisture_end"] = (
        float(end_moisture)
        if end_moisture is not None
        else None
    )
    system_config["pond_water_level"] = (
        float(pond_level)
        if pond_level is not None and pond_level >= 0
        else None
    )
    system_config["temperature"] = (
        float(temperature)
        if temperature is not None and temperature > -999
        else None
    )
    system_config["humidity"] = (
        float(humidity)
        if humidity is not None and humidity > -999
        else None
    )
    system_config["rain_analog"] = (
        int(rain_analog)
        if rain_analog is not None
        else None
    )

    system_config["sensor_last_updated"] = datetime.now(timezone.utc).isoformat()

    for field in bool_fields:
        if field in data:
            system_config[field] = data[field]

    if "ir_theft" in data:
        if not isinstance(data["ir_theft"], bool):
            raise ValueError("ir_theft must be a boolean.")

        system_config["ir_theft_1"] = data["ir_theft"]
        system_config["ir_theft_2"] = data["ir_theft"]

    theft_detected = (
        system_config["ir_theft_1"]
        or system_config["ir_theft_2"]
    )
    system_config["theft_detected"] = theft_detected
    system_config["theft_last_updated"] = (
        datetime.now(timezone.utc).isoformat()
        if theft_detected
        else None
    )

    if data.get("local_button") in ["PRESSED", "RELEASED"]:
        system_config["local_button"] = data["local_button"]

    automatic_irrigation_control()


# ==========================================
# RECEIVE ESP32 SENSOR DATA
# ==========================================

@app.route("/api/sensor", methods=["POST"])
def update_sensor():

    data = request.get_json(silent=True) or {}

    expected_api_key = os.getenv("ESP32_API_KEY")
    if expected_api_key:
        supplied_api_key = request.headers.get("X-ESP32-Key", "")
        if not hmac.compare_digest(supplied_api_key, expected_api_key):
            return jsonify({
                "error": "Invalid ESP32 API key."
            }), 401

    try:
        apply_sensor_payload(data)
    except ValueError as error:
        return jsonify({"error": str(error)}), 400

    return jsonify({
        "message": "Sensor reading received",
        "soil_moisture_start": system_config["soil_moisture_start"],
        "soil_moisture_end": system_config["soil_moisture_end"],
        "pond_water_level": system_config["pond_water_level"],
        "pump": system_config["pump"]
    })


@app.route("/api/irrigation/data", methods=["POST"])
def update_irrigation_data():

    data = request.get_json(silent=True) or {}

    expected_api_key = os.getenv("ESP32_API_KEY")
    if expected_api_key:
        supplied_api_key = request.headers.get("X-ESP32-Key", "")
        if not hmac.compare_digest(supplied_api_key, expected_api_key):
            return jsonify({
                "error": "Invalid ESP32 API key."
            }), 401

    sensors = data.get("sensors")
    pump = data.get("pump")

    if not isinstance(sensors, dict):
        return jsonify({
            "error": "sensors must be an object."
        }), 400

    if pump is not None and not isinstance(pump, dict):
        return jsonify({
            "error": "pump must be an object."
        }), 400

    device_id = data.get("device_id")
    if not isinstance(device_id, str) or not device_id.strip():
        return jsonify({
            "error": "device_id must be a non-empty string."
        }), 400

    timestamp = data.get("timestamp")
    if (
        isinstance(timestamp, bool)
        or not isinstance(timestamp, (int, float))
        or timestamp < 0
    ):
        return jsonify({
            "error": "timestamp must be a non-negative number."
        }), 400

    mode = data.get("mode")
    if mode not in ["STANDARD", "AQUACULTURE"]:
        return jsonify({
            "error": "mode must be STANDARD or AQUACULTURE."
        }), 400

    running = None
    runtime = None

    if pump is not None:
        running = pump.get("running")
        runtime = pump.get("runtime_sec")

        if not isinstance(running, bool):
            return jsonify({
                "error": "pump.running must be a boolean."
            }), 400

        if (
            isinstance(runtime, bool)
            or not isinstance(runtime, (int, float))
            or runtime < 0
        ):
            return jsonify({
                "error": "pump.runtime_sec must be a non-negative number."
            }), 400

    transformed = {
        "soil_moisture_start": sensors.get("soil_moisture_1_pct"),
        "soil_moisture_end": sensors.get("soil_moisture_2_pct"),
        "pond_water_level": sensors.get("pond_level_pct"),
        "temperature": sensors.get("temperature_c"),
        "humidity": sensors.get("humidity_pct"),
        "ir_theft_1": sensors.get("ir_sensor_1"),
        "ir_theft_2": sensors.get("ir_sensor_2"),
        "float_switch_dry": sensors.get("float_switch_dry"),
        "rain_detected": sensors.get("rain_detected"),
        "rain_analog": sensors.get("rain_analog")
    }

    try:
        apply_sensor_payload(transformed)
    except ValueError as error:
        return jsonify({"error": str(error)}), 400

    system_config["pump_purpose"] = (
        "POND" if mode == "AQUACULTURE" else "FIELD"
    )
    automatic_irrigation_control()
    system_config["device_id"] = device_id
    system_config["telemetry_timestamp"] = float(timestamp)

    if pump is not None:
        system_config["pump_running"] = running
        system_config["pump_runtime_sec"] = float(runtime)

    return jsonify({
        "message": "Irrigation data received",
        "device_id": data.get("device_id"),
        "pump": system_config["pump"],
        "pump_purpose": system_config["pump_purpose"]
    })


# ==========================================
# MANUAL THRESHOLD CONFIGURATION
# ==========================================

@app.route("/api/threshold", methods=["POST"])
def set_threshold():

    data = request.get_json(silent=True) or {}

    threshold = data.get("threshold")
    stop_threshold = data.get("stop_threshold")

    if (
        isinstance(threshold, bool)
        or not isinstance(threshold, (int, float))
        or not 0 <= threshold <= 100
    ):
        return jsonify({
            "error": "Start threshold must be between 0 and 100."
        }), 400

    if (
        isinstance(stop_threshold, bool)
        or not isinstance(stop_threshold, (int, float))
        or not 0 <= stop_threshold <= 100
    ):
        return jsonify({
            "error": "Stop threshold must be between 0 and 100."
        }), 400

    if threshold >= stop_threshold:
        return jsonify({
            "error": "Start threshold must be lower than stop threshold."
        }), 400

    system_config["threshold"] = float(threshold)
    system_config["stop_threshold"] = float(stop_threshold)

    automatic_irrigation_control()

    return jsonify({
        "message": "Thresholds updated successfully",
        "start_threshold": system_config["threshold"],
        "stop_threshold": system_config["stop_threshold"],
        "pump": system_config["pump"]
    })


# ==========================================
# MANUAL PUMP CONTROL
# ==========================================

@app.route("/api/manual-pump", methods=["POST"])
def manual_pump():

    data = request.get_json(silent=True) or {}
    command = data.get("pump")

    if system_config["mode"] != "MANUAL":
        return jsonify({
            "error": "Switch to MANUAL mode first."
        }), 400

    if command not in ["ON", "OFF"]:
        return jsonify({
            "error": "Pump command must be ON or OFF."
        }), 400

    if command == "ON" and system_config["float_switch_dry"]:
        return jsonify({
            "error": "Pump cannot run while the borewell is dry."
        }), 400

    if command == "ON" and system_config["rain_detected"]:
        return jsonify({
            "error": "Pump cannot run while rain is detected."
        }), 400

    system_config["pump"] = command

    return jsonify({
        "message": "Manual pump command updated",
        "mode": system_config["mode"],
        "pump": system_config["pump"]
    })


# ==========================================
# WEATHER-AWARE AI RECOMMENDATION
# ==========================================

@app.route("/api/recommendation", methods=["GET"])
def recommendation():

    current_time = time.time()

    # Only use recent cached weather data.
    weather = None

    if (
        weather_cache["location"] == system_config["weather_location"]
        and weather_cache["data"] is not None
        and current_time - weather_cache["updated_at"]
        < WEATHER_CACHE_SECONDS
    ):
        weather = weather_cache["data"]

    result = get_irrigation_recommendation(
        soil_moisture=system_config["soil_moisture"],
        threshold=system_config["threshold"],
        crop=system_config["crop"],
        stage=system_config["stage"],
        weather=weather
    )

    return jsonify({
        "crop": system_config["crop"],
        "stage": system_config["stage"],
        "mode": system_config["mode"],
        "start_threshold": system_config["threshold"],
        "stop_threshold": system_config["stop_threshold"],
        **result,
        "pump": system_config["pump"]
    })


# ==========================================
# LIVE WEATHER API - OPEN METEO
# ==========================================

def fetch_met_weather(location_key, location):
    url = "https://api.met.no/weatherapi/locationforecast/2.0/complete"

    response = requests.get(
        url,
        params={
            "lat": location["latitude"],
            "lon": location["longitude"]
        },
        headers={
            "User-Agent": (
                "AgroSmartAI/1.0 "
                "(https://agrosmartai-kf4x.onrender.com)"
            )
        },
        timeout=10
    )

    response.raise_for_status()

    data = response.json()
    timeseries = data["properties"]["timeseries"]

    if not timeseries:
        raise ValueError("MET weather response has no forecast data.")

    current_entry = timeseries[0]
    current_data = current_entry["data"]
    current = current_data["instant"]["details"]
    current_hour = current_data.get(
        "next_1_hours",
        {}
    ).get("details", {})

    rainfall = []

    for entry in timeseries[:24]:
        hour_details = entry.get(
            "data",
            {}
        ).get("next_1_hours", {}).get("details", {})
        amount = hour_details.get("precipitation_amount")

        if amount is not None:
            rainfall.append(float(amount))

    current_rainfall = current_hour.get(
        "precipitation_amount"
    )

    return {
        "location": location["label"],
        "location_key": location_key,
        "temperature": current["air_temperature"],
        "humidity": current["relative_humidity"],
        "wind_speed": round(
            current["wind_speed"] * 3.6,
            1
        ),
        "current_rainfall": current_rainfall,
        "current_precipitation": current_rainfall,
        "weather_code": (
            current_data.get("next_1_hours", {})
            .get("summary", {})
            .get("symbol_code")
        ),
        "rain_probability_24h": None,
        "expected_rainfall_24h": round(sum(rainfall), 2),
        "forecast_hours": 24,
        "timezone": "Asia/Kolkata",
        "updated_at": current_entry["time"],
        "source": "MET Norway",
        "status": "success"
    }


@app.route("/api/weather", methods=["GET"])
def get_weather():

    current_time = time.time()
    location_key = request.args.get(
        "location",
        system_config["weather_location"]
    )

    location = WEATHER_LOCATIONS.get(location_key)

    if location is None:
        return jsonify({
            "status": "error",
            "message": "Select a valid location."
        }), 400

    system_config["weather_location"] = location_key

    # Return cached weather data when available.
    if (
        weather_cache["location"] == location_key
        and weather_cache["data"] is not None
        and current_time - weather_cache["updated_at"]
        < WEATHER_CACHE_SECONDS
    ):
        return jsonify(weather_cache["data"])

    url = "https://api.open-meteo.com/v1/forecast"

    params = {
        "latitude": location["latitude"],
        "longitude": location["longitude"],

        "current": (
            "temperature_2m,"
            "relative_humidity_2m,"
            "wind_speed_10m,"
            "precipitation,"
            "rain,"
            "weather_code"
        ),

        "hourly": (
            "precipitation_probability,"
            "precipitation"
        ),

        "forecast_hours": 24,
        "timezone": "Asia/Kolkata"
    }

    try:

        response = requests.get(
            url,
            params=params,
            timeout=10
        )

        response.raise_for_status()

        data = response.json()

        current = data["current"]
        hourly = data["hourly"]

        probabilities = [
            value
            for value in hourly["precipitation_probability"]
            if value is not None
        ]

        rainfall = [
            value
            for value in hourly["precipitation"]
            if value is not None
        ]

        weather_result = {
            "location": location["label"],
            "location_key": location_key,

            "temperature": current["temperature_2m"],

            "humidity": current["relative_humidity_2m"],

            "wind_speed": current["wind_speed_10m"],

            "current_rainfall": current["rain"],

            "current_precipitation": current["precipitation"],

            "weather_code": current["weather_code"],

            "rain_probability_24h": (
                max(probabilities)
                if probabilities else None
            ),

            "expected_rainfall_24h": round(
                sum(rainfall), 2
            ),

            "forecast_hours": 24,

            "timezone": data.get("timezone"),

            "updated_at": current["time"],

            "source": "Open-Meteo",

            "status": "success"
        }

        weather_cache["location"] = location_key
        weather_cache["data"] = weather_result
        weather_cache["updated_at"] = current_time

        return jsonify(weather_result)

    except (
        requests.RequestException,
        KeyError,
        TypeError,
        ValueError
    ) as error:

        app.logger.error(
            "Weather request failed for %s: %s",
            location_key,
            error
        )

        try:
            weather_result = fetch_met_weather(
                location_key,
                location
            )
        except (
            requests.RequestException,
            KeyError,
            TypeError,
            ValueError
        ) as fallback_error:

            app.logger.error(
                "MET weather fallback failed for %s: %s",
                location_key,
                fallback_error
            )

            return jsonify({
                "status": "error",
                "message": "Weather data is temporarily unavailable."
            }), 503

        weather_cache["location"] = location_key
        weather_cache["data"] = weather_result
        weather_cache["updated_at"] = current_time

        return jsonify(weather_result)



# ==========================================
# AGROSMART AI - SCENARIO SIMULATOR API
# SIMULATION ONLY - NO HARDWARE CONTROL
# ==========================================

@app.route("/api/simulate-recommendation", methods=["POST"])
def simulate_recommendation():
    try:
        data = request.get_json(silent=True) or {}

        sim_crop = data.get("crop", "Rice")
        sim_stage = data.get("stage", "Seedling")

        soil = float(data["soil_moisture"])
        rain_probability = float(data["rain_probability"])
        expected_rainfall = float(data["expected_rainfall"])

        valid_crops = [
            "Rice", "Cotton", "Chilli",
            "Maize", "Groundnut", "Sugarcane"
        ]

        valid_stages = [
            "Seedling", "Vegetative",
            "Flowering", "Maturity"
        ]

        if sim_crop not in valid_crops:
            return jsonify({"error": "Invalid crop"}), 400

        if sim_stage not in valid_stages:
            return jsonify({"error": "Invalid growth stage"}), 400

        if not 0 <= soil <= 100:
            return jsonify({"error": "Soil moisture must be 0-100"}), 400

        if not 0 <= rain_probability <= 100:
            return jsonify({"error": "Rain probability must be 0-100"}), 400

        if expected_rainfall < 0:
            return jsonify({"error": "Rainfall cannot be negative"}), 400

        start_threshold, stop_threshold = get_crop_thresholds(
            sim_crop, sim_stage
        )

        simulated_weather = {
            "rain_probability_24h": rain_probability,
            "expected_rainfall_24h": expected_rainfall
        }

        result = get_irrigation_recommendation(
            soil,
            start_threshold,
            sim_crop,
            sim_stage,
            weather=simulated_weather
        )

        return jsonify({
            "simulation": True,
            "crop": sim_crop,
            "stage": sim_stage,
            "soil_moisture": soil,
            "start_threshold": start_threshold,
            "stop_threshold": stop_threshold,
            "rain_probability_24h": rain_probability,
            "expected_rainfall_24h": expected_rainfall,
            "decision": result.get("decision"),
            "priority": result.get("priority"),
            "crop_guidance": result.get("crop_guidance"),
            "weather_status": result.get("weather_status"),
            "message": result.get("message"),
            "pump_control": "DISABLED - SIMULATION ONLY"
        })

    except (KeyError, TypeError, ValueError):
        return jsonify({
            "error": "Invalid or missing simulation inputs."
        }), 400


@app.route("/api/compare-crops", methods=["POST"])
def compare_crops():
    try:
        data = request.get_json(silent=True) or {}

        stage = data.get("stage", "Seedling")
        soil = float(data["soil_moisture"])
        rain_probability = float(data["rain_probability"])
        rainfall = float(data["expected_rainfall"])

        crops = [
            "Rice", "Cotton", "Chilli",
            "Maize", "Groundnut", "Sugarcane"
        ]

        stages = [
            "Seedling", "Vegetative",
            "Flowering", "Maturity"
        ]

        if stage not in stages:
            return jsonify({"error": "Invalid growth stage"}), 400

        if not 0 <= soil <= 100:
            return jsonify({"error": "Invalid soil moisture"}), 400

        if not 0 <= rain_probability <= 100 or rainfall < 0:
            return jsonify({"error": "Invalid weather values"}), 400

        weather = {
            "rain_probability_24h": rain_probability,
            "expected_rainfall_24h": rainfall
        }

        comparisons = []

        for crop in crops:
            start, stop = get_crop_thresholds(crop, stage)

            result = get_irrigation_recommendation(
                soil,
                start,
                crop,
                stage,
                weather=weather
            )

            comparisons.append({
                "crop": crop,
                "stage": stage,
                "soil_moisture": soil,
                "start_threshold": start,
                "stop_threshold": stop,
                "decision": result.get("decision"),
                "priority": result.get("priority"),
                "message": result.get("message")
            })

        return jsonify({
            "comparison": True,
            "results": comparisons,
            "pump_control": "DISABLED - SIMULATION ONLY"
        })

    except (KeyError, TypeError, ValueError):
        return jsonify({
            "error": "Invalid or missing comparison inputs"
        }), 400

# ==========================================
# START SERVER
# ==========================================

if __name__ == "__main__":

    update_crop_thresholds()

    app.run(
        host="0.0.0.0",
        port=5000,
        debug=False
    )
