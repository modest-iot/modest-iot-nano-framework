# Shared Wokwi custom chips

Place a custom chip here when it is used by more than one example. Keep a model
used by only one example in that example's `chips/` directory; move it here when
a second example adopts it, and update all consumers together.

## Layout

Keep each shared chip in a directory named for its Wokwi chip name:

```text
examples/common/chips/
└── <chip-name>/
    ├── <chip-name>.chip.c
    ├── <chip-name>.chip.json
    └── <chip-name>.chip.wasm
```

Use lowercase kebab-case names. Keep the documented C source, pin/control
metadata, and compiled WASM together. Commit the WASM when a Wokwi project
references it so the simulator works from a fresh checkout; treat the source
and metadata as the authoritative inputs and rebuild the binary when either
changes. The downloaded `wokwi-api.h` is a build dependency, not a project
asset, and must not be committed.

## Registering a shared chip in an example

Each example keeps its own `wokwi.toml` and `diagram.json`. Add a chip entry to
the example's `wokwi.toml`, using a path relative to that example's Wokwi
project directory:

```toml
[[chip]]
name = "<chip-name>"
binary = "../common/chips/<chip-name>/<chip-name>.chip.wasm"
```

The shared `bme280` chip uses Bosch reference calibration and measurement data.
Its `pressureRaw` control changes only the raw pressure register value; it is a
deterministic input for driver/state-machine tests, not a physical pressure model.
The shared `pir-motion-sensor` chip drives its `OUT` pin HIGH or LOW from a
scenario-controlled motion value. It does not model infrared detection, range,
hold time, or PIR disconnection faults.

The shared `soil-moisture-sensor` chip exposes an `outputVoltage` control from
0 to 3.3 V and drives that value on its analog output. It tests firmware ADC
processing only; it does not model soil, probe characteristics, or calibration.

Wokwi calls `chip_init()` for every part instance. Keep mutable pin, control,
timer, and callback state in storage owned by that instance, and pass its pointer
through the relevant API `user_data` field; one mutable global state will cause
instances of the same chip to overwrite each other.

Use the corresponding `chip-<chip-name>` part type in `diagram.json`. The
`name` in `wokwi.toml`, the chip metadata, the asset directory/file names, and
the diagram part type must stay consistent. Keep each example's wiring,
scenario, and simulator limitations documented in that example's README; a
shared model does not imply identical wiring or full hardware emulation.

## Building a shared chip

From the repository root, compile the source to the tracked runtime binary:

```sh
wokwi-cli chip compile examples/common/chips/<chip-name>/<chip-name>.chip.c \
  -o examples/common/chips/<chip-name>/<chip-name>.chip.wasm
```

The CLI may download `wokwi-api.h` beside the source. It is ignored for shared
chips by the repository's `.gitignore` and should remain untracked. Validate
each consuming example's diagram and automation scenario after changing a
shared chip, since a change can affect every registered consumer.