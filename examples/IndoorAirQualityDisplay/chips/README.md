# BME680 simulator custom chip

This local Wokwi chip models the BME680 chip ID, variant, calibration register
blocks, forced-measurement control, and 17-byte low-range measurement field. The
raw ADC controls let the automation scenario exercise the normal
`EnvironmentalGasSensor` I²C read and compensation path. It is an interface test
model, not a BME680 precision simulation or a substitute for the physical
sensor.

Build the runtime binary from the repository root:

```sh
wokwi-cli chip compile examples/IndoorAirQualityDisplay/chips/bme680-simulator.chip.c \
  -o examples/IndoorAirQualityDisplay/chips/bme680-simulator.chip.wasm
```

The chip source and metadata are the source of truth. The downloaded
`wokwi-api.h` is ignored and should not be committed.