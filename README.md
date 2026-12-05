# UUtzinger_BMM350

Arduino I²C driver for the Bosch BMM350 magnetometer. It reports factory-compensated XYZ magnetic field and die temperature and supports polling or a latched data-ready interrupt.

## Installation

1. Clone or download this repository into your Arduino sketchbook's `libraries/UUtzinger_BMM350` directory.
2. Install [UUtzinger_logger](https://github.com/uutzinger/logger) in the same `libraries` directory.
3. In Arduino IDE, select your ESP32 board and open **File → Examples → UUtzinger_BMM350 → BasicReadingsI2C**. Open Serial Monitor at 115200 baud.

For MediBrick, the [Software repository installers](https://github.com/MediBrick/Software#readme) install both dependencies. The examples compile for Adafruit Feather ESP32-S3.

## Wiring

| Sensor connection | Host connection |
|---|---|
| Power and ground | Use the breakout's specified supply and a common ground. Use 3.3 V logic with the Feather ESP32-S3. |
| SDA and SCL | The I²C pins used by `Wire.begin()`. Set explicit pins in the sketch when the board uses custom wiring. |
| INT | For the interrupt example, connect to a GPIO input. The example uses GPIO6, the MediBrick Activity v2 assignment. |

The default I²C address is `0x14`. The alternate address `0x15` requires the corresponding hardware address selection and a matching argument to `begin()`.

## Minimal program

```cpp
#include <Wire.h>
#include <UUtzinger_BMM350.h>

UUtzinger_BMM350 sensor;
bool ready = false;

void setup()
{
    Serial.begin(115200);
    if (Wire.begin())
    {
        Wire.setClock(100000);
        ready = sensor.begin(Wire) == BMM350_OK;
    }
    if (!ready)
    {
        Serial.println("BMM350 initialization failed");
    }
}

void loop()
{
    if (!ready)
    {
        delay(1000);
        return;
    }

    UUtzinger_BMM350::Sample sample{};
    const int8_t status = sensor.readSample(sample);
    if (status == BMM350_OK)
    {
        Serial.printf("x=%.2f uT, die_temp=%.2f C\n", sample.x_uT, sample.temperature_C);
    }
    else if (status != UUtzinger_BMM350::kNoNewData)
    {
        Serial.println(status);
    }
    delay(5);
}
```

## Examples

| Sketch | What it shows |
|---|---|
| [BasicReadingsI2C](examples/BasicReadingsI2C/BasicReadingsI2C.ino) | Polls with the default settings and prints all measurement axes. |
| [DataReadyInterrupt](examples/DataReadyInterrupt/DataReadyInterrupt.ino) | Configures sampling, reads back the effective settings, and timestamps each data-ready edge. Reads the sensor from `loop()` and reports acquisition rate and errors at 115200 baud. |

## Configuration and API

Defaults are 25 Hz in normal mode with 4× averaging. The sketch owns the I²C bus and serializes access. Use `setSampling()` to configure the sensor, `getSampling()` to read back the applied settings, and `setDataReadyOutput(true)` to drive the interrupt pin. The interrupt handler records timing, and `loop()` performs the read.

See the [API reference](API.md) for signatures, units, return codes, reset behavior, and interrupt timing.

## Upstream source and license

The bundled Bosch [BMM350 SensorAPI v1.10.0](https://github.com/boschsensortec/BMM350_SensorAPI/tree/3daf377ccaf589319c0d41af192105e9275987a2) retains the original [BSD-3-Clause license](src/bosch_bmm350/LICENSE).
