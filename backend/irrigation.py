
# AgroSmart AI - Crop-wise and Weather-aware Irrigation Guidance

# Initial demonstration settings.
# These are not scientifically validated irrigation limits.
RAIN_PROBABILITY_LIMIT = 70
EXPECTED_RAINFALL_LIMIT = 5.0


CROP_GUIDANCE = {
    "Rice": {
        "critical_stages": ["Flowering"],
        "guidance": "Heading and flowering are important moisture-sensitive periods."
    },
    "Cotton": {
        "critical_stages": ["Flowering"],
        "guidance": "Monitor soil moisture carefully during flowering and boll development."
    },
    "Chilli": {
        "critical_stages": ["Flowering", "Maturity"],
        "guidance": "Monitor moisture during flowering and fruit development."
    },
    "Maize": {
        "critical_stages": ["Flowering"],
        "guidance": "Tasseling and silking are important moisture-sensitive periods."
    },
    "Groundnut": {
        "critical_stages": ["Flowering", "Maturity"],
        "guidance": "Pay close attention during flowering and pod development."
    },
    "Sugarcane": {
        "critical_stages": ["Vegetative", "Flowering"],
        "guidance": "Sugarcane has a long growing period and substantial seasonal water needs."
    }
}


CROP_THRESHOLDS = {
    "Rice": {
        "Seedling": (35, 55),
        "Vegetative": (40, 60),
        "Flowering": (45, 65),
        "Maturity": (30, 50)
    },
    "Cotton": {
        "Seedling": (30, 50),
        "Vegetative": (35, 55),
        "Flowering": (45, 65),
        "Maturity": (35, 55)
    },
    "Chilli": {
        "Seedling": (35, 55),
        "Vegetative": (40, 60),
        "Flowering": (45, 65),
        "Maturity": (40, 60)
    },
    "Maize": {
        "Seedling": (30, 50),
        "Vegetative": (40, 60),
        "Flowering": (45, 65),
        "Maturity": (30, 50)
    },
    "Groundnut": {
        "Seedling": (30, 50),
        "Vegetative": (35, 55),
        "Flowering": (45, 65),
        "Maturity": (40, 60)
    },
    "Sugarcane": {
        "Seedling": (35, 55),
        "Vegetative": (45, 65),
        "Flowering": (40, 60),
        "Maturity": (35, 55)
    }
}


def get_crop_thresholds(crop, stage):
    return CROP_THRESHOLDS.get(
        crop, {}
    ).get(stage, (40, 60))


def get_irrigation_recommendation(
    soil_moisture,
    threshold,
    crop,
    stage,
    weather=None
):
    profile = CROP_GUIDANCE.get(crop)

    if profile is None:
        return {
            "decision": "INVALID_CROP",
            "priority": "UNKNOWN",
            "message": "Select a supported crop."
        }

    critical = stage in profile["critical_stages"]

    result = {
        "priority": "UNKNOWN",
        "crop_guidance": profile["guidance"],
        "weather_status": "UNAVAILABLE",
        "rain_probability_24h": None,
        "expected_rainfall_24h": None,
        "message": ""
    }

    # Check sensor availability
    if soil_moisture is None:
        result.update({
            "decision": "WAITING",
            "message": "Waiting for soil moisture sensor data."
        })
        return result

    # Check threshold availability
    if threshold is None:
        result.update({
            "decision": "CALIBRATION_REQUIRED",
            "message": "Set a calibrated moisture threshold first."
        })
        return result

    # Read weather information if available
    rain_probability = None
    expected_rainfall = None

    if isinstance(weather, dict):
        try:
            rain_probability = weather.get(
                "rain_probability_24h"
            )

            expected_rainfall = weather.get(
                "expected_rainfall_24h"
            )

            if rain_probability is not None:
                rain_probability = float(rain_probability)

            if expected_rainfall is not None:
                expected_rainfall = float(expected_rainfall)

            probability_valid = (
                rain_probability is not None
                and 0 <= rain_probability <= 100
            )

            rainfall_valid = (
                expected_rainfall is not None
                and expected_rainfall >= 0
            )

            if probability_valid or rainfall_valid:
                result["weather_status"] = "AVAILABLE"

                if probability_valid:
                    result["rain_probability_24h"] = (
                        rain_probability
                    )

                if rainfall_valid:
                    result["expected_rainfall_24h"] = (
                        expected_rainfall
                    )

        except (TypeError, ValueError):
            pass

    # Check soil moisture
    if soil_moisture < threshold:

        rain_expected = (
            result["weather_status"] == "AVAILABLE"
            and rain_probability is not None
            and expected_rainfall is not None
            and rain_probability >= RAIN_PROBABILITY_LIMIT
            and expected_rainfall >= EXPECTED_RAINFALL_LIMIT
        )

        if rain_expected and critical:
            result.update({
                "decision": "IRRIGATION_ASSESSMENT_REQUIRED",
                "priority": "HIGH",
                "message": (
                    "Soil moisture is low during a critical growth stage. "
                    "Rain is forecast, but do not rely on the forecast alone. "
                    "Assess crop water needs and reassess soil moisture."
                )
            })

        elif rain_expected:
            result.update({
                "decision": "RAIN_EXPECTED_REASSESS",
                "priority": "NORMAL",
                "message": (
                    "Soil moisture is below the demonstration threshold, "
                    "but rain is forecast. Recheck soil moisture after "
                    "the expected rainfall before deciding on irrigation."
                )
            })

        else:
            if critical:
                message = (
                    "Low soil moisture during an important growth stage. "
                    "Irrigation assessment is urgent."
                )
                priority = "HIGH"
            else:
                message = (
                    "Soil moisture is below the demonstration threshold. "
                    "Irrigation assessment is required."
                )
                priority = "NORMAL"

            result.update({
                "decision": "IRRIGATION_REQUIRED",
                "priority": priority,
                "message": message
            })

    else:
        result.update({
            "decision": "SOIL_MOISTURE_OK",
            "priority": "NORMAL",
            "message": (
                "Soil moisture is above the demonstration threshold."
            )
        })

    return result
