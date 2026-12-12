# Carvera Air Integration Plan

This file is the working checklist for the Carvera Air integration. Work is organized into small milestones; each completed milestone should be validated, committed, and pushed before moving on.

## Milestones

- [x] **Repository research:** inspect the parser, Makera firmware, and Community Controller architecture.
- [ ] **Wi-Fi interface verification:** confirm the target Carvera Air uses the documented Community Controller Wi-Fi path; verify network discovery/connection and capture read-only status responses. Source-level defaults are recorded below, but target hardware behavior is not yet verified.
- [x] **Stable-release protocol mapping:** map the Community Controller `v2.3.0` connection, protocol negotiation, command/realtime encoding, and status-field conventions from source. Hardware/firmware-version behavior remains unverified.
- [x] **Makera frame codec:** implement a transport-independent encoder/streaming decoder for the stable-release frame format, with CRC and invalid-input tests. TCP/Wi-Fi remains the host application's responsibility.
- [x] **Step-jog protocol integration:** format one axis increment using the stable-release `$J` convention as transport-independent text, with an optional Makera-frame wrapper; expose the Community Controller's 10,000 mm/min default and allow `F` omission. No machine-specific caps are applied by the library.
- [x] **Continuous-jog protocol helpers:** format `$J -c` commands, encode the Makera stop byte, and construct the Makera keepalive/status sequence; cover helper behavior with offline tests.
- [ ] **Host-side jog gating and live validation:** the host must gate jogging on detected capabilities, apply machine-specific movement/feed limits, and send only after an explicit user action. This library has no host send path, and no live motion has been tested.
- [ ] **Live protocol verification:** compare target-machine firmware identity and read-only status responses with the stable-release source mapping.
- [x] **Parser callback groundwork:** expose each raw `key:value` status field through an optional callback and make absent legacy `FS` values deterministic; add a focused C regression test.
- [ ] **Read-only parser integration:** map verified Carvera status/state fields into application callbacks using captured target reports. Preserve current Grbl/FluidNC behavior.
- [ ] **Host-side continuous-jog lifecycle:** gate by detected firmware capability, stop on input release, suppress keepalives while stopping, and wait for `^Y` acknowledgement. Requires the host application and machine access.
- [x] **Protocol documentation and offline regression check:** document the command/stop/keepalive helpers and offline plus live-test requirements; run focused protocol/parser tests.

## Baseline and verified source behavior

- Baseline: latest stable Community Controller release as of 2026-12-12 is `v2.3.0`, tag commit `8dc7f14d7a6933be9f640da93b5961d0d473c549`.
- The release includes a Carvera Air config (`config_ca1.json`) with default machine name `CARVERA_AIR_01001`.
- Wi-Fi TCP command/status transport defaults to port `2222`.
- The machine detector listens on UDP port `3333` for advertisements containing the machine name, address, port, and busy flag.
- On connection, the controller probes with raw `echo echo\n`: an echo response selects newline-delimited Smoothie mode; no response selects Makera framed mode. This is a non-motion command, but not a status-only query.
- Smoothie commands use newline-delimited text and raw realtime bytes. Makera commands use `CTRL_MULTI` (`0xA2`) frames and realtime bytes use `CTRL_SINGLE` (`0xA1`) frames; incoming status text is also carried in frames.
- Status reports have `<state|field:value|...>` text inside the selected transport. `MPos`/`WPos` axis counts vary; `F`, `S`, and other optional Carvera fields have payload shapes that differ from standard Grbl.
- The controller's continuous jog implementation uses `$J -c`, sends `Ctrl-Y` (`0x19`) to stop, and uses `?` + `Ctrl-Z` (`0x1A`) as Makera keepalive versus `?1` in Smoothie mode.
- This library provides a separate `MakeraProtocol` frame codec; it does not implement network sockets or protocol autodetection.
- The step-jog API formats the same command as transport-independent text or a Makera frame. The text command has no line terminator; the host selects framing/termination for its protocol mode. Machine-specific capability checks, distance/feed validation, and explicit user-triggered sending belong to the host application.

These are source-level findings, not proof that the target machine is reachable on a particular network or that every firmware version behaves identically.

## Constraints and safety

- Begin with connection and read-only status capture. Do not send motion commands during protocol discovery.
- Do not assume the documented controller ports are available on every Carvera Air firmware/network configuration.
- Keep Community Controller behavior and this library's existing Grbl/FluidNC behavior distinct; do not silently change existing defaults.
- Hardware validation is required before claiming that status fields, axes, jog semantics, or realtime bytes are correct for the target machine.
- Add physical WHB04/gamepad input only if it becomes part of the requested scope; it is not required for Wi-Fi protocol integration.

## Current status

The source-level mapping is complete against `v2.3.0`. Hardware/network confirmation, target firmware identity, and raw status captures are outstanding. Do not begin live motion validation until those are available.

The parser now exposes raw status fields without changing existing typed callbacks. This is tested against source-shaped sample reports only; target-machine parsing semantics still need live capture validation.
The Makera codec and step/continuous-jog protocol helpers are covered by offline tests; no machine or Wi-Fi endpoint has been contacted.
