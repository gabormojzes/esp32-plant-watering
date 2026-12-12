# Commands

The device takes settings changes and pump requests as JSON commands, the same over every
transport ([MQTT](mqtt.md), [HTTP API](http-api.md)).

## Fields

| Field | Type | Range | Effect |
|---|---|---|---|
| `sensor.calibration.adcMin` | integer | `0` or more, below `adcMax` | Raw reading of the sensor in water, read as 100% |
| `sensor.calibration.adcMax` | integer | Above `adcMin`, up to `4095` (`8191` on the ESP32-S2) | Raw reading of the dry sensor, read as 0% |
| `irrigation.moistureTarget` | number | `0` to `100`, rounded to a tenth | Moisture target, % |
| `irrigation.moistureDeadband` | number | `0` to `100`, rounded to a tenth | Hysteresis either side of the target, % |
| `irrigation.automatic` | boolean | `true` or `false` | Water whenever the soil calls for it. `false` starts no automatic run and stops one in progress |
| `irrigation.runLength` | integer | `1` to `300` (5 min) | Run length, seconds |
| `irrigation.waitTime` | integer | `0` to `86400` (1 day) | Wait between runs, seconds |
| `irrigation.quietWindow.enabled` | boolean | `true` or `false` | Hold automatic irrigation off inside the window every day. `true` starts no automatic run inside it and stops one in progress |
| `irrigation.quietWindow.start` | string | `"HH:MM"`, `00:00` to `23:59` | Where the window starts, on the local clock |
| `irrigation.quietWindow.end` | string | `"HH:MM"`, `00:00` to `23:59`, not `start` | Where the window ends, on the local clock |

```json
{
  "sensor": {
    "calibration": {
      "adcMin": 0,
      "adcMax": 2900
    }
  },
  "irrigation": {
    "moistureTarget": 50,
    "moistureDeadband": 0.5,
    "automatic": true,
    "runLength": 60,
    "waitTime": 3600,
    "quietWindow": {
      "enabled": true,
      "start": "22:00",
      "end": "06:00"
    }
  }
}
```

A group with nothing to set can be left out entirely. A field this page does not list is ignored.

## Requests

These fields act once and are never stored.

| Field | Type | Effect |
|---|---|---|
| `pump.run` | boolean | `true` runs the pump for `irrigation.runLength`, whatever the soil reads |
| `pump.stop` | boolean | `true` ends the run in progress, automatic or manual |
| `device.time.local` | integer | Sets the clock: seconds since 1970-01-01 00:00:00 local time, up to 9999-12-31 23:59:59 |

```json
{
  "pump": {
    "run": true
  }
}
```

A run starts whenever the pump is off and not faulted: during the boot lockout or the wait after a
run, with `irrigation.automatic` off, and on wet soil. A run asked for while the pump runs is
ignored. A manual run ends at `irrigation.runLength` or on `pump.stop`, and neither the reading
nor `irrigation.automatic` ends it. A pump that will not switch off keeps its run going until a
later stop succeeds.

However a run ends, the wait counts from that moment, the same as after an automatic run. With
`irrigation.waitTime` at `0`, soil still below the band starts an automatic run straight after a
stop. `irrigation.automatic` at `false` is what keeps the pump off.

`false` asks for nothing, and a payload carrying both gets the stop. Settings in the same payload
apply first: `{"irrigation":{"runLength":30},"pump":{"run":true}}` waters for 30 seconds.

`device.time.local` reads on the clock of the configured zone, `config::TIME_ZONE`. A local time the
clock skips when it moves forward is refused. One it passes twice when it moves back takes the
earlier instant.

The time is held until the next SNTP sync replaces it, or until the device restarts. Until it is
set, `irrigation.quietWindow` holds nothing off.

## Validation

A payload applies whole or not at all. Every field it carries is checked, and one that fails
refuses the payload: no setting changes, the time stays as it is and the pump is asked for nothing.
A field the payload does not carry keeps the value in use. A field of the wrong type, such as
`"runLength":"60"`, fails like a value out of range.

These groups have a meaning only together and are sent whole: `moistureTarget` with
`moistureDeadband`, `adcMin` with `adcMax`, and the quiet window's `start` with its `end`. A payload
carrying only part of a group is refused.

The percent fields run on tenths. A finer value is rounded to the nearest tenth, and that tenth is
set: `55.55` sets `55.6` rather than being refused. Rounding moves a value by at most `0.05` and
happens before the `0` to `100` check, which judges the value the device would run on. `100.02` sets
`100`, while `100.06` is refused.

`moistureTarget - moistureDeadband` and `moistureTarget + moistureDeadband` must both land in `0`
to `100`.

The calibration fields are whole raw readings, as `sensor.raw` reports them in
[telemetry](telemetry.md): `adcMin` is the sensor's raw reading in water, `adcMax` its raw reading
dry. `adcMin` must be below `adcMax`.

A raw reading above `adcMax` reads as a disconnected sensor: it raises `ESEN03` and stops
automatic irrigation, as long as `adcMax` stays below what the sensor reads unplugged.

The quiet window's `start` and `end` are `"HH:MM"` times that differ, with `enabled` on or off.
`enabled` sent alone keeps the window's hours in use. The window ignores a manual run.

## Persistence

Accepted values apply immediately and persist to flash (NVS), surviving a reboot.
[Firmware](firmware.md#stored-settings) says how to reset them.
