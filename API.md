# UUtzinger_BMM350 API reference

Include `<UUtzinger_BMM350.h>`. The sketch configures and owns `Wire` or another `TwoWire` instance. Keep the bus alive for the lifetime of the driver. Serialize driver calls with other accesses to that bus.

## Functions

| Function | Arguments and behavior |
|---|---|
| `UUtzinger_BMM350()` | Constructs an instance. Call `begin()` before sampling. |
| `int8_t begin(TwoWire& wire, uint8_t address = BMM350_I2C_ADSEL_SET_LOW)` | Pass an initialized bus and the sensor's 7-bit address. Use `BMM350_I2C_ADSEL_SET_LOW (0x14)` or `BMM350_I2C_ADSEL_SET_HIGH (0x15)`. Checks the chip ID and applies the sampling settings. |
| `uint8_t chipId() const` | Cached ID from initialization. Expected ID is `0x33`. Check `begin()` before using it. |
| `int8_t reset()` | Reruns Bosch initialization, including magnetic reset. Restores the last successful sampling and interrupt settings. Requires a bus established by `begin()`. |
| `int8_t setSampling(bmm350_data_rates rate, bmm350_performance_parameters averaging)` | Selects the output rate and averaging. The driver briefly enters suspend, then returns to normal mode. Bosch can reduce averaging for high rates. |
| `int8_t getSampling(bmm350_data_rates& rate, bmm350_performance_parameters& averaging)` | Reads the effective rate and averaging back from the sensor and writes both outputs on success. |
| `int8_t setDataReadyOutput(bool enabled)` | Enables or disables the latched data-ready signal on INT. Polling remains available with the output disabled. |
| `int8_t readSample(Sample& sample)` | Reads a fresh field and die temperature sample. Pass a reference to the output. The output changes only on success. |

Each instance keeps its own bus, address, and configuration and is non-copyable. A fresh instance starts in polling mode. Subsequent calls to `begin()` and `reset()` reapply the last successfully selected settings. If `setSampling()` fails, the driver first tries to restore the previous settings. Only if that also fails does it report `kNotInitialized`, and then `reset()` is required before resuming reads. Check the reset result before treating the sensor as ready.

## Sampling settings

### Output data rate (`rate`)

Pass a `bmm350_data_rates` constant. The maximum averaging column shows the limit imposed by the bundled Bosch code.

| Nominal rate | Constant | Maximum averaging |
| --- | --- | --- |
| 400 Hz | `BMM350_DATA_RATE_400HZ` | 1 sample |
| 200 Hz | `BMM350_DATA_RATE_200HZ` | 2 samples |
| 100 Hz | `BMM350_DATA_RATE_100HZ` | 4 samples |
| 50 Hz | `BMM350_DATA_RATE_50HZ` | 8 samples |
| 25 Hz (default) | `BMM350_DATA_RATE_25HZ` | 8 samples |
| 12.5 Hz | `BMM350_DATA_RATE_12_5HZ` | 8 samples |
| 6.25 Hz | `BMM350_DATA_RATE_6_25HZ` | 8 samples |
| 3.125 Hz | `BMM350_DATA_RATE_3_125HZ` | 8 samples |
| 1.5625 Hz | `BMM350_DATA_RATE_1_5625HZ` | 8 samples |

### Averaging (`averaging`)

Pass a `bmm350_performance_parameters` constant. The power and noise names are aliases for the same settings.

| Samples | Constant | Equivalent alias |
|---|---|---|
| 1 | `BMM350_NO_AVERAGING` | `BMM350_LOWPOWER` |
| 2 | `BMM350_AVERAGING_2` | `BMM350_REGULARPOWER` |
| 4 (default) | `BMM350_AVERAGING_4` | `BMM350_LOWNOISE` |
| 8 | `BMM350_AVERAGING_8` | `BMM350_ULTRALOWNOISE` |

The driver enters suspend to change these settings and returns to normal mode. Bosch clamps averaging to the maximum for the requested rate. For example, requesting 8 samples at 200 Hz succeeds with 2 samples when communication succeeds. Always use `getSampling()` for the effective settings.

```cpp
const int8_t configured = sensor.setSampling(BMM350_DATA_RATE_200HZ, BMM350_AVERAGING_8);
if (configured == BMM350_OK)
{
    bmm350_data_rates effectiveRate{};
    bmm350_performance_parameters effectiveAveraging{};
    const int8_t readback = sensor.getSampling(effectiveRate, effectiveAveraging);
    if (readback == BMM350_OK)
    {
        // effectiveRate == BMM350_DATA_RATE_200HZ
        // effectiveAveraging == BMM350_AVERAGING_2
        Serial.println(static_cast<int>(effectiveAveraging), HEX);
    }
}
```

The enums are defined in the bundled [Bosch header](src/bosch_bmm350/bmm350_defs.h).

## Sample fields

Values are in native sensor axes. Apply mounting and calibration transforms in the application as needed.

| Field | Meaning |
|---|---|
| `x_uT`, `y_uT`, `z_uT` | Factory-compensated XYZ magnetic field in microtesla. Apply installed-board hard- and soft-iron calibration separately when needed. |
| `temperature_C` | Sensor die temperature in degrees Celsius. |

## Return codes

| Code | Meaning |
|---|---|
| `BMM350_OK` (`0`) | Operation succeeded. For `readSample()`, a fresh sample was written. |
| `kNoNewData` (`1`) | Sensor data is not ready. Retry in the foreground. |
| `kNotInitialized` (`-100`) | Initialization is required or the driver needs recovery after a failed configuration. |
| `BMM350_E_COM_FAIL` (`-2`) | I²C transfer failed or was incomplete. Check the bus, address, and wiring. |
| `BMM350_E_DEV_NOT_FOUND` (`-3`) | Unexpected sensor identity. Confirm the sensor and address. |
| `BMM350_E_INVALID_INPUT` (`-7`) | Unsupported address or setting code. |
| `BMM350_E_INVALID_CONFIG` (`-4`) | Bosch rejected the power or sensor configuration. |
| `BMM350_E_PMU_CMD_VALUE` (`-16`) | Bosch reported an unexpected power-management command state. |
| `BMM350_E_OTP_BOOT` (`-9`), `BMM350_E_OTP_PAGE_RD` (`-10`), `BMM350_E_OTP_PAGE_PRG` (`-11`), `BMM350_E_OTP_SIGN` (`-12`), `BMM350_E_OTP_INV_CMD` (`-13`), `BMM350_E_OTP_UNDEFINED` (`-14`) | Bosch reported a fault while accessing factory data. Check power and retry initialization. |

Bosch defines additional codes in the header linked above. Check the result of each operation and report the signed numeric code when diagnosing a failure. Treat `kNoNewData` as normal while waiting for the next sample. A `readSample()` error after the status read loses that sample, because reading the status clears the data-ready flag; the next sample arrives at the normal rate.

## Interrupt use

1. Wire BMM350 INT to an input GPIO and attach a `RISING` interrupt. The sensor drives an active-high, push-pull latched signal.
2. Call `setDataReadyOutput(true)`. The ISR records the edge count and host timestamp.
3. Call `readSample()` from `loop()`. The status read acknowledges the pending flag before the XYZ and temperature transfer. If a bus error leaves the pin high, retry from `loop()` with a short interval so the sketch does not depend on a new rising edge. The example also checks for INT already high after startup.

A data transfer can fail after the status was acknowledged. In that case wait for the next sample. The latched signal indicates pending data; readings can be overwritten if the host services them too slowly.

The [interrupt example](examples/DataReadyInterrupt/DataReadyInterrupt.ino) shows GPIO setup, sample-rate readback, host timestamps, and error counts. Its timestamps and counters are maintained by the sketch. Keep I²C and serial operations in `loop()` or a task.
