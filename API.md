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

After a bus failure during sampling reconfiguration, call `reset()` to restore the last successful settings before resuming reads.

## Sampling settings

| Argument | Default | Values |
|---|---|---|
| `rate` | `BMM350_DATA_RATE_25HZ` | Select a `BMM350_DATA_RATE_*` constant from 400 Hz to 1.5625 Hz. |
| `averaging` | `BMM350_AVERAGING_4` | Select `BMM350_NO_AVERAGING`, `BMM350_AVERAGING_2`, `BMM350_AVERAGING_4`, or `BMM350_AVERAGING_8`. Read back the effective setting after a rate change. |

`bmm350_data_rates` and `bmm350_performance_parameters` are defined in the bundled [Bosch headers](src/bosch_bmm350/bmm350_defs.h).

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
| `BMM350_E_COM_FAIL` | I²C transfer failed or was incomplete. Check the bus, address and wiring. |
| `BMM350_E_DEV_NOT_FOUND` | Unexpected sensor identity. Confirm the sensor and address. |
| `BMM350_E_INVALID_INPUT` | Unsupported address or setting code. |

Other results use the bundled Bosch status codes. Report all results other than success and `kNoNewData` when diagnosing a failed read.

## Interrupt use

1. Wire BMM350 INT to an input GPIO and attach a `RISING` interrupt. The sensor drives an active-high, push-pull latched signal.
2. Call `setDataReadyOutput(true)`. The ISR records the edge count and host timestamp.
3. Call `readSample()` from `loop()`. The status read acknowledges the pending flag before the XYZ and temperature transfer. If a bus error leaves the pin high, retry from `loop()` with a short interval so the sketch does not depend on a new rising edge. The example also checks for INT already high after startup.

A data transfer can fail after the status was acknowledged. In that case wait for the next sample. The latched signal indicates pending data; readings can be overwritten if the host services them too slowly.

The [interrupt example](examples/DataReadyInterrupt/DataReadyInterrupt.ino) shows GPIO setup, sample-rate readback, host timestamps, and error counts. Its timestamps and counters are maintained by the sketch. Keep I²C and serial operations in `loop()` or a task.
