# GrblParser

This is a library to make it easier to write programs to interface
with Grbl and FluidNC.  It parses Grbl messages and provides callbacks
whereby your program can extract information conntained therein.

It also has an "e4math" feature that lets you handle decimal numbers
with up to 4 postdecimal digits without resorting to floating point
arithmetic.

## Carvera Air research

See [CARVERA_AIR_INTEGRATION.md](CARVERA_AIR_INTEGRATION.md) for the
Carvera/Smoothie protocol findings, compatibility assessment, and recommended
validation steps.

Track the staged work in [CARVERA_INTEGRATION_PLAN.md](CARVERA_INTEGRATION_PLAN.md).

## Building and device testing

This repository provides protocol/parser library code, not standalone device
firmware. See [BUILDING_AND_DEVICE_TESTING.md](BUILDING_AND_DEVICE_TESTING.md)
for offline build commands, PlatformIO integration, and what the host firmware
must provide before a live Carvera test.
