# YF-S201 flow sensor custom chip

This example-local chip provides a scenario-controlled square-wave signal to
exercise `WaterFlowSensor`'s rising-edge counting path. Keep it in this example's
`chips/` directory unless another example adopts this YF-S201 signal behavior;
if it becomes shared, follow `examples/common/chips/README.md`.

Rebuild the runtime binary from the repository root:

```sh
wokwi-cli chip compile examples/WaterFlowMonitor/chips/yf-s201-flow-sensor.chip.c \
  -o examples/WaterFlowMonitor/chips/yf-s201-flow-sensor.chip.wasm
```

The chip's `frequencyHz` control is a square-wave frequency. The framework
counts rising edges only, so the control value represents pulses per second.