# Why AgroSmart AI separates safety, control, and advice

AgroSmart AI has three different responsibilities:

1. Read physical sensors and apply a pump command.
2. Decide whether the pump should run.
3. Explain irrigation risk and forecast context.

Keeping these responsibilities separate prevents weather advice and dashboard
simulation from directly changing physical hardware.

## The problem

An irrigation system has conflicting failure modes:

- A dry borewell can damage the motor.
- Rain can make irrigation unnecessary.
- A field can have different moisture at the start and end.
- A pond can need refill even when field moisture is sufficient.
- A recommendation can be useful without being safe to execute.
- A browser or API client can fail or become disconnected.

A single "AI decision" is not enough. The system needs deterministic safety rules,
a clear operating mode, and an advisory layer that can be tested independently.

## The approach

```text
Sensors --> server state --> safety gates --> pump purpose rules --> pump command
                                      |
                                      +--> recommendation/advice
                                      +--> dashboard
                                      +--> simulation
```

### Safety gates run first

The server checks the float switch and rain sensor before field or pond logic:

- Dry borewell -> pump OFF
- Rain detected -> pump OFF

This precedence means a low moisture reading cannot override a physical safety
condition.

### Pump purpose selects the control model

The server supports two purposes:

- `FIELD` uses soil sensors 1 and 2.
- `POND` uses the ultrasonic pond level.

Changing purpose resets the pump command to OFF. This prevents an old field decision
from being reused for a pond-refill operation.

### 25%/75% control bands are intentionally simple

The current automatic controller uses:

- ON at 25% or below
- OFF at 75% or above
- Retain the previous command between the bands

The hysteresis band prevents rapid ON/OFF oscillation when moisture is close to a
single threshold.

For field irrigation, the end sensor has a special rule: if it reaches 75%, the
server turns the pump OFF. This allows sensor 2 to act as a field-end check after
sensor 1 has requested irrigation.

### Manual mode is still safety-constrained

Manual mode gives the dashboard operator direct ON/OFF control, but ON remains
blocked by dry-borewell and rain rules.

This is a deliberate trade-off: manual control is useful for testing and
operator intervention, but it does not bypass hardware safety conditions.

### Advice is separate from control

The recommendation engine uses:

- Crop
- Growth stage
- Soil moisture
- Crop-stage threshold
- Weather probability and rainfall

The dashboard simulation endpoints use the same recommendation engine but set
`pump_control` to disabled. Weather is currently advisory and does not directly
control the relay.

## Trade-offs

### In-memory state

The server uses `system_config` in memory because the project is small and the
dashboard needs immediate state.

Benefits:

- Simple deployment
- Low latency
- No database setup

Cost:

- Restarting the server resets all live state.
- Multiple server instances would not share state.
- Historical readings are not retained.

### Server-side pump command, ESP32-side application

The ESP32 sends readings and polls `/api/status`. The server decides, and the ESP32
applies the relay command.

Benefits:

- The dashboard and ESP32 share the same server decision.
- Control logic can be changed without rewriting the firmware.

Cost:

- Network loss can delay a command.
- The ESP32 currently polls every 2 seconds.
- The relay state is not acknowledged back through the current `/api/sensor`
  payload.

### Crop thresholds and automatic bands are different

The dashboard crop-stage thresholds are used for recommendation. The automatic
relay controller uses hard-coded 25%/75% bands.

This keeps recommendation thresholds flexible without changing the physical
control bands, but it can confuse an operator because the UI threshold values do
not directly configure the relay.

### Weather fallback

Open-Meteo is the primary provider and MET Norway is the fallback. The server
caches weather for 600 seconds.

Benefits:

- Reduces API calls
- Keeps the dashboard responsive if the primary provider fails

Cost:

- Weather can be up to 10 minutes old
- A fallback provider may expose a different data shape
- Weather remains advisory rather than a direct pump input

## Current limitations

- The current firmware sends sensor data through `/api/sensor`, not
  `/api/irrigation/data`.
- The current firmware does not send device ID, timestamp, pump running state, or
  pump runtime.
- The current rain sensor uses GPIO33 as a digital input.
- `secrets.h.example` is not included by the current firmware.
- The server has no persistent history or database.
- The automatic controller has no explicit pump-runtime limit.
- The dashboard recommendation uses weather, but the relay does not.

These limitations are important because they separate the implemented system
from the full production concept.

## Related

- [Hardware setup tutorial](tutorial-hardware-setup.md)
- [Operating how-to](howto-run-and-operate.md)
- [System reference](reference-system.md)
