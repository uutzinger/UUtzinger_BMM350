# UUtzinger_BMM350

The Arduino driver for MediBrick Activity v2 is being developed around Bosch's BMM350 SensorAPI.

The five C and header files in [src/bosch_bmm350](src/bosch_bmm350) are an unmodified import of Bosch SensorAPI **v1.10.0** at commit `3daf377ccaf589319c0d41af192105e9275987a2`. Their original [BSD-3-Clause license](src/bosch_bmm350/LICENSE) is included alongside the source. [Upstream revision](https://github.com/boschsensortec/BMM350_SensorAPI/tree/3daf377ccaf589319c0d41af192105e9275987a2)

## Arduino use

Initialize the shared I²C bus in the sketch and pass it to `begin(Wire, address)`. The default address is `0x14`. The default settings are 25 Hz and 4× averaging. `setSampling()` changes those settings and `getSampling()` reads the effective values back.

`readSample()` returns `BMM350_OK` with factory-compensated XYZ in µT and die temperature in °C, `kNoNewData` when the data-ready bit is clear, or an error code. It acknowledges the latched data-ready bit and only replaces the output after a complete read. Enable the active-high INT output with `setDataReadyOutput(true)` and call `readSample()` outside the host interrupt handler.

See [BasicReadingsI2C](examples/BasicReadingsI2C/BasicReadingsI2C.ino) for polling.
