# GrblParser

This is a library to make it easier to write programs to interface
with Grbl and FluidNC. It parses Grbl messages and provides callbacks
whereby your program can extract information contained therein.

It also has an "e4math" feature that lets you handle decimal numbers
with up to 4 postdecimal digits without resorting to floating point
arithmetic.

## Carvera Air protocol exploration

[`examples/carvera_status_probe.py`](examples/carvera_status_probe.py) is a standalone, **read-only** serial diagnostic for checking whether a Carvera-compatible interface returns GRBL-like status reports. It sends only the `?` status query; it does not send G-code or motion/control commands. It prints each raw response and any parsed state, position, feed, and spindle fields.

Install its optional dependency and run it using the serial device and baud rate documented for your interface:

```sh
python -m pip install pyserial
python examples/carvera_status_probe.py /dev/ttyACM0 --baud YOUR_DOCUMENTED_BAUD_RATE
```

On Windows, the port may look like `COM3`. Replace the device and baud-rate placeholders with verified values; this project does not establish which Carvera Air port or baud rate is appropriate. Do not connect to an internal or active controller interface unless Makera documents it as available for external use. Stop the probe with Ctrl-C. This is an initial diagnostic, not validation of full Carvera protocol or machine-control compatibility.
