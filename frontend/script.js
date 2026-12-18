
// ==========================================
// AGROSMART AI - MAIN FRONTEND JAVASCRIPT
// ==========================================

const API = "";

// HTML elements
const crop = document.getElementById("crop");
const stage = document.getElementById("stage");

const autoBtn = document.getElementById("autoBtn");
const manualBtn = document.getElementById("manualBtn");
const fieldPurposeBtn = document.getElementById("fieldPurposeBtn");
const pondPurposeBtn = document.getElementById("pondPurposeBtn");
const pumpBtn = document.getElementById("pumpBtn");
const refreshWeatherBtn = document.getElementById("refreshWeatherBtn");
const weatherLocationSelect =
    document.getElementById("weatherLocationSelect");

// Current system state
let currentMode = "AUTOMATIC";
let currentPumpPurpose = "FIELD";
let currentPump = "OFF";
let backendOnline = false;

// ==========================================
// DISPLAY HELPER
// ==========================================

function display(id, value) {
    const element = document.getElementById(id);

    if (element) {
        element.textContent = value;
    }
}

function displayCropProfile(cropName, stageName) {
    const profile = `${cropName} | ${stageName}`;

    display("cropInfo", profile);
    display("activeCropProfile", profile);
}

// ==========================================
// MANUAL PUMP BUTTON
// ==========================================

function updatePumpButton() {
    if (!pumpBtn) return;

    pumpBtn.disabled =
        !backendOnline || currentMode !== "MANUAL";

    pumpBtn.textContent =
        currentPump === "ON"
            ? "Turn Pump OFF"
            : "Turn Pump ON";

    pumpBtn.classList.toggle(
        "active",
        currentPump === "ON"
    );
}

// ==========================================
// MODE BUTTONS
// ==========================================

function updateModeButtons() {
    if (autoBtn) {
        autoBtn.classList.toggle(
            "active",
            currentMode === "AUTOMATIC"
        );
    }

    if (manualBtn) {
        manualBtn.classList.toggle(
            "active",
            currentMode === "MANUAL"
        );
    }
}

function updatePurposeButtons() {
    if (fieldPurposeBtn) {
        fieldPurposeBtn.classList.toggle(
            "active",
            currentPumpPurpose === "FIELD"
        );
    }

    if (pondPurposeBtn) {
        pondPurposeBtn.classList.toggle(
            "active",
            currentPumpPurpose === "POND"
        );
    }
}

// ==========================================
// CROP CONFIGURATION
// ==========================================

async function updateConfiguration() {
    try {
        const response = await fetch(`${API}/api/config`, {
            method: "POST",
            headers: {
                "Content-Type": "application/json"
            },
            body: JSON.stringify({
                crop: crop.value,
                stage: stage.value,
                mode: currentMode
            })
        });

        const data = await response.json();

        if (!response.ok) {
            throw new Error(
                data.error || "Configuration failed"
            );
        }

        display(
            "controlMessage",
            "Configuration updated successfully."
        );

        await updateDashboard();

    } catch (error) {
        display(
            "controlMessage",
            "Could not update configuration."
        );

        console.error("Configuration error:", error);
    }
}

// Crop and stage selection
function updateCrop() {
    displayCropProfile(crop.value, stage.value);

    updateConfiguration();
}

if (crop) {
    crop.addEventListener("change", updateCrop);
}

if (stage) {
    stage.addEventListener("change", updateCrop);
}

// ==========================================
// CHANGE IRRIGATION MODE
// ==========================================

async function setMode(mode) {
    try {
        const response = await fetch(`${API}/api/config`, {
            method: "POST",
            headers: {
                "Content-Type": "application/json"
            },
            body: JSON.stringify({
                crop: crop.value,
                stage: stage.value,
                mode: mode
            })
        });

        const data = await response.json();

        if (!response.ok) {
            throw new Error(
                data.error || "Mode update failed"
            );
        }

        currentMode = data.configuration.mode;
        currentPump = data.configuration.pump;

        display("mode", currentMode);
        display("selectedMode", currentMode);
        display("pump", currentPump);

        display(
            "controlMessage",
            "Configuration updated successfully."
        );

        updateModeButtons();
        updatePumpButton();

        await updateDashboard();

    } catch (error) {
        display("controlMessage", error.message);
        console.error("Mode error:", error);
    }
}

async function setPumpPurpose(purpose) {
    try {
        const response = await fetch(`${API}/api/config`, {
            method: "POST",
            headers: {
                "Content-Type": "application/json"
            },
            body: JSON.stringify({
                pump_purpose: purpose
            })
        });

        const data = await response.json();

        if (!response.ok) {
            throw new Error(data.error || "Pump purpose update failed");
        }

        currentPumpPurpose = data.configuration.pump_purpose;
        currentPump = data.configuration.pump;
        updatePurposeButtons();
        display("pump", currentPump);
        display(
            "controlMessage",
            currentPumpPurpose === "FIELD"
                ? "Field irrigation selected."
                : "Pond refill selected."
        );
        await updateDashboard();
    } catch (error) {
        display("controlMessage", error.message);
        console.error("Pump purpose error:", error);
    }
}

// Mode button events
if (autoBtn) {
    autoBtn.addEventListener(
        "click",
        () => setMode("AUTOMATIC")
    );
}

if (manualBtn) {
    manualBtn.addEventListener(
        "click",
        () => setMode("MANUAL")
    );
}

if (fieldPurposeBtn) {
    fieldPurposeBtn.addEventListener(
        "click",
        () => setPumpPurpose("FIELD")
    );
}

if (pondPurposeBtn) {
    pondPurposeBtn.addEventListener(
        "click",
        () => setPumpPurpose("POND")
    );
}

// ==========================================
// MANUAL PUMP CONTROL
// ==========================================

async function toggleManualPump() {
    if (
        currentMode !== "MANUAL" ||
        !backendOnline
    ) {
        return;
    }

    const nextCommand =
        currentPump === "ON" ? "OFF" : "ON";

    try {
        const response = await fetch(
            `${API}/api/manual-pump`,
            {
                method: "POST",
                headers: {
                    "Content-Type": "application/json"
                },
                body: JSON.stringify({
                    pump: nextCommand
                })
            }
        );

        const data = await response.json();

        if (!response.ok) {
            throw new Error(
                data.error || "Pump command failed"
            );
        }

        currentPump = data.pump;

        display("pump", currentPump);

        display(
            "controlMessage",
            "Manual pump command updated."
        );

        updatePumpButton();

    } catch (error) {
        display("controlMessage", error.message);
        console.error("Pump error:", error);
    }
}

if (pumpBtn) {
    pumpBtn.addEventListener(
        "click",
        toggleManualPump
    );
}

// ==========================================
// AI IRRIGATION RECOMMENDATION
// ==========================================

async function updateRecommendation() {
    try {
        // Correct API variable: API, not API_BASE
        const response = await fetch(
            `${API}/api/recommendation`,
            { cache: "no-store" }
        );

        if (!response.ok) {
            throw new Error(
                "Recommendation API unavailable"
            );
        }

        const data = await response.json();

        // Main recommendation
        display(
            "recommendation",
            data.decision || "WAITING"
        );

        display(
            "priority",
            data.priority || "UNKNOWN"
        );

        display(
            "cropGuidance",
            data.crop_guidance || "Waiting for crop guidance..."
        );

        display(
            "recommendationMessage",
            data.message || "Waiting for recommendation..."
        );

        // Weather impact on AI recommendation
        display(
            "weatherDecisionStatus",
            data.weather_status || "WAITING"
        );

        display(
            "decisionRainProbability",
            data.rain_probability_24h != null
                ? `${data.rain_probability_24h}%`
                : "--%"
        );

        display(
            "decisionExpectedRainfall",
            data.expected_rainfall_24h != null
                ? `${data.expected_rainfall_24h} mm`
                : "-- mm"
        );

    } catch (error) {
        console.error(
            "Recommendation error:",
            error
        );
    }
}

// ==========================================
// LIVE WEATHER
// ==========================================

async function loadWeather() {

    if (refreshWeatherBtn) {
        refreshWeatherBtn.disabled = true;
        refreshWeatherBtn.textContent =
            "Loading weather...";
    }

    display(
        "weatherStatus",
        "Fetching latest weather data..."
    );

    try {
        const locationKey = weatherLocationSelect
            ? weatherLocationSelect.value
            : "Guntur";

        const response = await fetch(
            `${API}/api/weather?location=${encodeURIComponent(locationKey)}`,
            { cache: "no-store" }
        );

        const data = await response.json();

        if (!response.ok) {
            throw new Error(
                data.message || "Weather service unavailable"
            );
        }

        if (
            weatherLocationSelect &&
            data.location_key
        ) {
            weatherLocationSelect.value = data.location_key;
        }

        // Temperature
        display(
            "weatherTemperature",
            data.temperature != null
                ? `${data.temperature}°C`
                : "--°C"
        );

        // Humidity
        display(
            "weatherHumidity",
            data.humidity != null
                ? `${data.humidity}%`
                : "--%"
        );

        // Wind speed
        display(
            "weatherWindSpeed",
            data.wind_speed != null
                ? `${data.wind_speed} km/h`
                : "-- km/h"
        );

        // Current rainfall
        display(
            "currentRainfall",
            data.current_rainfall != null
                ? `${data.current_rainfall} mm`
                : "-- mm"
        );

        // Rain probability
        display(
            "rainProbability",
            data.rain_probability_24h != null
                ? `${data.rain_probability_24h}%`
                : "--%"
        );

        // Expected rainfall
        display(
            "expectedRainfall",
            data.expected_rainfall_24h != null
                ? `${data.expected_rainfall_24h} mm`
                : "-- mm"
        );

        // Last updated time
        let updatedTime = "--";

        if (data.updated_at) {
            const date = new Date(data.updated_at);

            if (!Number.isNaN(date.getTime())) {
                updatedTime = date.toLocaleString(
                    "en-IN",
                    {
                        dateStyle: "medium",
                        timeStyle: "short"
                    }
                );
            }
        }

        display(
            "weatherUpdated",
            `Last updated: ${updatedTime}`
        );

        display(
            "weatherStatus",
            "Weather service connected | Source: " +
            (data.source || "Weather API")
        );

        await updateRecommendation();

    } catch (error) {

        display(
            "weatherStatus",
            "Weather unavailable: " + error.message
        );

        console.error(
            "Weather error:",
            error
        );

    } finally {

        if (refreshWeatherBtn) {
            refreshWeatherBtn.disabled = false;

            refreshWeatherBtn.textContent =
                "Refresh weather";
        }

    }
}

// Manual weather refresh
if (refreshWeatherBtn) {
    refreshWeatherBtn.addEventListener(
        "click",
        loadWeather
    );
}

if (weatherLocationSelect) {
    weatherLocationSelect.addEventListener(
        "change",
        loadWeather
    );
}

// ==========================================
// MAIN DASHBOARD UPDATE
// ==========================================

async function updateDashboard() {
    try {
        const response = await fetch(
            `${API}/api/status`,
            { cache: "no-store" }
        );

        if (!response.ok) {
            throw new Error("Backend unavailable");
        }

        const data = await response.json();

        backendOnline = true;

        currentMode = data.mode;
        currentPumpPurpose = data.pump_purpose;
        currentPump = data.pump;

        // Backend status
        display("backendStatus", "Backend online");

        // Soil moisture
        if (data.soil_moisture === null) {

            display("moisture", "--%");

            display(
                "sensorStatus",
                "Waiting for ESP32"
            );

        } else {

            display(
                "moisture",
                Number(data.soil_moisture).toFixed(1) + "%"
            );

            const lastUpdated = data.sensor_last_updated
                ? new Date(data.sensor_last_updated).toLocaleString()
                : "time unavailable";

            display(
                "sensorStatus",
                `ESP32 Data Received — ${lastUpdated}`
            );
        }

        display(
            "theftStatus",
            data.theft_detected ? "ALARM - Object detected" : "Clear"
        );

        display(
            "theftStatusDetail",
            `IR1 ${data.ir_theft_1 ? "ALARM" : "Clear"} | ` +
            `IR2 ${data.ir_theft_2 ? "ALARM" : "Clear"}`
        );

        display(
            "pumpStatus",
            data.pump_running
                ? "ESP32 reports pump running"
                : "ESP32 reports pump stopped"
        );

        display(
            "pumpRuntime",
            data.pump_runtime_sec != null
                ? `${Number(data.pump_runtime_sec).toFixed(0)} sec`
                : "-- sec"
        );

        display(
            "pumpRuntimeStatus",
            data.pump_running
                ? "Current pump run time"
                : "Last reported run time"
        );

        display(
            "endMoisture",
            data.soil_moisture_end != null
                ? Number(data.soil_moisture_end).toFixed(1) + "%"
                : "--%"
        );

        display(
            "pondLevel",
            data.pond_water_level != null
                ? Number(data.pond_water_level).toFixed(1) + "%"
                : "--%"
        );

        display(
            "dhtReading",
            data.temperature != null && data.humidity != null
                ? `${Number(data.temperature).toFixed(1)}°C / ${Number(data.humidity).toFixed(1)}%`
                : "-- / --"
        );

        const safetyParts = [];
        safetyParts.push(
            data.float_switch_dry ? "Borewell dry" : "Borewell OK"
        );
        safetyParts.push(
            data.rain_detected ? "Rain" : "No rain"
        );
        display("safetyStatus", safetyParts.join(" | "));

        display(
            "rainAnalog",
            data.rain_analog != null
                ? String(data.rain_analog)
                : "--"
        );

        display(
            "deviceId",
            data.device_id || "--"
        );

        display(
            "telemetryTimestamp",
            data.telemetry_timestamp
                ? `ESP32 time: ${new Date(
                    Number(data.telemetry_timestamp)
                ).toLocaleString()}`
                : "Waiting for telemetry"
        );

        // Pump and mode
        display("pump", currentPump);
        display("mode", currentMode);
        display("selectedMode", currentMode);

        // Crop and growth stage
        if (crop && crop.value !== data.crop) {
            crop.value = data.crop;
        }

        if (stage && stage.value !== data.stage) {
            stage.value = data.stage;
        }

        displayCropProfile(data.crop, data.stage);

        // Irrigation thresholds
        display(
            "startThreshold",
            data.threshold + "%"
        );

        display(
            "stopThreshold",
            data.stop_threshold + "%"
        );

        // Update controls
        updateModeButtons();
        updatePurposeButtons();
        updatePumpButton();

        // AI recommendation
        await updateRecommendation();

    } catch (error) {

        backendOnline = false;

        display("backendStatus", "Backend offline");

        display(
            "sensorStatus",
            "Backend connection unavailable"
        );

        display(
            "recommendation",
            "Unavailable"
        );

        display(
            "priority",
            "UNKNOWN"
        );

        display(
            "cropGuidance",
            "Backend connection unavailable."
        );

        display(
            "weatherDecisionStatus",
            "UNAVAILABLE"
        );

        display(
            "decisionRainProbability",
            "--%"
        );

        display(
            "decisionExpectedRainfall",
            "-- mm"
        );

        display(
            "recommendationMessage",
            "Backend connection failed."
        );

        updatePumpButton();

        console.error(
            "Dashboard error:",
            error
        );
    }
}

// ==========================================
// INITIALIZE DASHBOARD
// ==========================================

async function initializeDashboard() {

    display(
        "backendStatus",
        "Connecting..."
    );

    // Load dashboard and weather together
    await Promise.all([
        updateDashboard(),
        loadWeather()
    ]);

    // Hardware dashboard refresh every second
    setInterval(
        updateDashboard,
        1000
    );

    // Weather refresh every 10 minutes
    setInterval(
        loadWeather,
        600000
    );
}

// ==========================================
// START APPLICATION
// ==========================================

initializeDashboard();

// ==========================================
// IRRIGATION SCENARIO SIMULATOR
// SEPARATE FROM LIVE HARDWARE
// ==========================================

const runSimulationBtn = document.getElementById("runSimulationBtn");

async function runIrrigationSimulation() {
    display("simError", "");

    const simulationData = {
        crop: document.getElementById("simCrop").value,
        stage: document.getElementById("simStage").value,
        soil_moisture: Number(
            document.getElementById("simMoisture").value
        ),
        rain_probability: Number(
            document.getElementById("simRainProbability").value
        ),
        expected_rainfall: Number(
            document.getElementById("simRainfall").value
        )
    };

    if (
        !Number.isFinite(simulationData.soil_moisture) ||
        !Number.isFinite(simulationData.rain_probability) ||
        !Number.isFinite(simulationData.expected_rainfall)
    ) {
        display("simError", "Enter valid numeric values.");
        return;
    }

    if (
        simulationData.soil_moisture < 0 ||
        simulationData.soil_moisture > 100 ||
        simulationData.rain_probability < 0 ||
        simulationData.rain_probability > 100 ||
        simulationData.expected_rainfall < 0
    ) {
        display("simError", "Check the input ranges.");
        return;
    }

    runSimulationBtn.disabled = true;
    runSimulationBtn.textContent = "Running simulation...";

    try {
        const response = await fetch(
            `${API}/api/simulate-recommendation`,
            {
                method: "POST",
                headers: {
                    "Content-Type": "application/json"
                },
                body: JSON.stringify(simulationData)
            }
        );

        const data = await response.json();

        if (!response.ok) {
            throw new Error(data.error || "Simulation failed");
        }

        display("simDecision", data.decision || "--");
        display("simPriority", data.priority || "--");
        display("simWeatherStatus", data.weather_status || "--");
        display("simCropGuidance", data.crop_guidance || "--");
        display("simMessage", data.message || "--");
        display(
            "simPumpStatus",
            data.pump_control || "DISABLED - SIMULATION ONLY"
        );

    } catch (error) {
        display("simError", error.message);
        console.error("Simulation error:", error);

    } finally {
        runSimulationBtn.disabled = false;
        runSimulationBtn.textContent = "Run AI simulation";
    }
}


if (runSimulationBtn) {
    runSimulationBtn.addEventListener("click", runIrrigationSimulation);
}

async function compareAllCrops() {
    const button = document.getElementById("compareCropsBtn");
    const output = document.getElementById("comparisonResults");
    const error = document.getElementById("compareError");

    const stage = document.getElementById("compareStage").value;
    const moisture = document.getElementById("compareMoisture").value;
    const rain = document.getElementById("compareRain").value;
    const rainfall = document.getElementById("compareRainfall").value;

    if ([moisture, rain, rainfall].some(v => v.trim() === "")) {
        error.textContent = "Please fill in all values.";
        return;
    }

    const soil = Number(moisture);
    const probability = Number(rain);
    const expected = Number(rainfall);

    if (
        !Number.isFinite(soil) || soil < 0 || soil > 100 ||
        !Number.isFinite(probability) || probability < 0 || probability > 100 ||
        !Number.isFinite(expected) || expected < 0
    ) {
        error.textContent = "Please enter valid values.";
        return;
    }

    error.textContent = "";
    button.disabled = true;
    output.textContent = "Comparing crops...";

    try {
        const response = await fetch(`${API}/api/compare-crops`, {
            method: "POST",
            headers: { "Content-Type": "application/json" },
            body: JSON.stringify({
                stage,
                soil_moisture: soil,
                rain_probability: probability,
                expected_rainfall: expected
            })
        });

        const data = await response.json();

        if (!response.ok) {
            throw new Error(data.error || "Comparison failed");
        }

        updateCropComparisonChart(data.results);
        output.innerHTML = `
            <h3>Comparison Results</h3>
            <table>
                <thead>
                    <tr>
                        <th>Crop</th>
                        <th>Threshold</th>
                        <th>Decision</th>
                    </tr>
                </thead>
                <tbody>
                    ${data.results.map(item => `
                        <tr>
                            <td>${item.crop}</td>
                            <td>${item.start_threshold}%</td>
                            <td>${item.decision}</td>
                        </tr>
                    `).join("")}
                </tbody>
            </table>
            <p><strong>Simulation only:</strong> Pump control disabled.</p>
        `;
    } catch (err) {
        error.textContent = err.message;
        output.textContent = "Comparison unavailable.";
    } finally {
        button.disabled = false;
    }
}

const compareButton = document.getElementById("compareCropsBtn");

if (compareButton) {
    compareButton.addEventListener("click", compareAllCrops);
}

let cropChart = null;

function updateCropComparisonChart(results) {
    const canvas = document.getElementById("cropComparisonChart");

    if (!canvas || typeof Chart === "undefined") {
        console.error("Chart.js or chart canvas not found.");
        return;
    }

    const labels = results.map(item => item.crop);

    const startThresholds = results.map(
        item => item.start_threshold
    );

    const stopThresholds = results.map(
        item => item.stop_threshold
    );

    if (cropChart) {
        cropChart.destroy();
    }

    cropChart = new Chart(canvas, {
        type: "bar",

        data: {
            labels: labels,

            datasets: [
                {
                    label: "Start threshold (%)",
                    data: startThresholds,
                    backgroundColor: "#2f6f4e"
                },
                {
                    label: "Stop threshold (%)",
                    data: stopThresholds,
                    backgroundColor: "#9daf9f"
                }
            ]
        },

        options: {
            responsive: true,
            maintainAspectRatio: false,

            plugins: {
                legend: {
                    position: "top"
                },
                title: {
                    display: true,
                    text: "Crop-wise irrigation thresholds"
                }
            },

            scales: {
                y: {
                    beginAtZero: true,
                    max: 100,
                    title: {
                        display: true,
                        text: "Soil Moisture (%)"
                    }
                }
            }
        }
    });
}

function calculateWaterRequirement() {
    const crop = document.getElementById("waterCrop").value;
    const stage = document.getElementById("waterStage").value;

    const area = Number(document.getElementById("landArea").value);
    const depth = Number(document.getElementById("waterDepth").value);

    const result = document.getElementById("waterResult");

    if (
        !Number.isFinite(area) ||
        !Number.isFinite(depth) ||
        area <= 0 ||
        depth < 0
    ) {
        result.textContent = "Please enter a valid area and water depth.";
        return;
    }

    // 1 acre = 4046.8564224 square metres
    // 1 mm water over 1 square metre = 1 litre
    const areaInSquareMetres = area * 4046.8564224;
    const waterLitres = areaInSquareMetres * depth;

    result.innerHTML = `
        <h3>Estimated Water Requirement</h3>
        <p><strong>Crop:</strong> ${crop}</p>
        <p><strong>Growth Stage:</strong> ${stage}</p>
        <p><strong>Land Area:</strong> ${area} acres</p>
        <p><strong>Water Depth:</strong> ${depth} mm</p>
        <h2>${waterLitres.toLocaleString("en-IN", {
            maximumFractionDigits: 0
        })} Litres</h2>
        <p>Equivalent to ${(waterLitres / 1000).toFixed(2)} kL.</p>
        <small>Estimate based on the entered water depth.</small>
    `;
}

const calculateWaterBtn =
    document.getElementById("calculateWaterBtn");

if (calculateWaterBtn) {
    calculateWaterBtn.addEventListener(
        "click",
        calculateWaterRequirement
    );
}
