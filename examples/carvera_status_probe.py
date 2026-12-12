#!/usr/bin/env python3
"""Read-only serial status poller for testing Carvera GRBL-like reports."""

import argparse
import json
import sys
import time


def positive_float(value):
    number = float(value)
    if number <= 0:
        raise argparse.ArgumentTypeError("must be greater than zero")
    return number


def parse_status_report(report):
    """Return fields from a GRBL-like <state|key:value> report, or None."""
    report = report.strip()
    if not (report.startswith("<") and report.endswith(">")):
        return None

    fields = report[1:-1].split("|")
    parsed = {"state": fields[0]}
    for field in fields[1:]:
        key, separator, value = field.partition(":")
        if separator:
            parsed[key] = value
    return parsed


def main():
    parser = argparse.ArgumentParser(
        description=(
            "Poll a Carvera-compatible serial interface with status queries only; "
            "this tool sends no G-code or motion commands."
        )
    )
    parser.add_argument("port", help="serial port/device, e.g. /dev/ttyACM0 or COM3")
    parser.add_argument("--baud", type=int, required=True, help="baud rate documented for the interface")
    parser.add_argument("--interval", type=positive_float, default=1.0, help="seconds between queries (default: 1)")
    parser.add_argument("--timeout", type=positive_float, default=1.0, help="serial read timeout in seconds (default: 1)")
    args = parser.parse_args()

    try:
        import serial
    except ImportError:
        print("pyserial is required; install it with: python -m pip install pyserial", file=sys.stderr)
        return 2

    try:
        with serial.Serial(args.port, args.baud, timeout=args.timeout) as connection:
            print("Read-only probe active. Press Ctrl-C to stop.", file=sys.stderr)
            while True:
                started = time.monotonic()
                connection.write(b"?")
                response = connection.read_until(b">")
                if response:
                    raw = response.decode("utf-8", errors="replace").strip()
                    print(f"RAW {raw}", flush=True)
                    parsed = parse_status_report(raw)
                    if parsed is not None:
                        selected = {
                            key: parsed[key]
                            for key in ("state", "MPos", "WPos", "F", "S")
                            if key in parsed
                        }
                        print(f"FIELDS {json.dumps(selected, sort_keys=True)}", flush=True)
                delay = args.interval - (time.monotonic() - started)
                if delay > 0:
                    time.sleep(delay)
    except KeyboardInterrupt:
        print("\nProbe stopped.", file=sys.stderr)
    except serial.SerialException as error:
        print(f"Serial error: {error}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
