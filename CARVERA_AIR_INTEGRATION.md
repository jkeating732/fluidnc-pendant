# Carvera Air Integration Assessment

## Summary

A Makera Carvera Air may not be directly compatible with this library by changing only the serial port settings or adding a few command names. The Carvera firmware is based on Smoothieware, so its transport and command/report conventions overlap with this Grbl/FluidNC parser, but the machine also adds Carvera-specific states, fields, motion commands, and community-firmware features.

The result is that a working integration will likely require an adapter/protocol mode rather than treating every line of input as a standard FluidNC report.

## What appears compatible

The official Makera firmware and the community controller use a GRBL-like status report format:

```text
<State|MPos:x,y,z,...|WPos:x,y,z,...|F:...|S:...>
```

This library already has foundations for:

- `<...>` status report parsing
- `MPos` and `WPos` position fields
- machine state reporting
- feed and spindle data
- six-axis callback structures
- real-time command constants
- weak callback hooks for application-specific behavior

The likely shared protocol surfaces include:

- `?` for status reports
- `$J` for incremental jogging
- `Ctrl-X` / `0x18` for reset
- axis names `X`, `Y`, `Z`, `A`, `B`, and `C`
- position, feed, spindle, limit, and offset information

## Findings from the community controller and firmware

### 1. Carvera is Smoothie-based

The official [Carvera firmware repository](https://github.com/MakeraInc/CarveraFirmware) describes a Smoothieware branch for Makera CNC machines. The public firmware implementation:

- returns `<State|MPos:...|WPos:...>` status reports
- implements `$J` jogging
- supports multiple registered motors
- exposes Carvera-specific status fields
- has a GRBL-like line/query interface for the controller

### 2. Wi-Fi transport is a concrete starting point

The Community Controller source provides a Wi-Fi transport for TCP command/status traffic and UDP machine discovery:

- The default TCP port is `2222`; an address can also specify a port.
- UDP port `3333` is used by the machine detector, which listens for machine advertisements containing the name, IP, port, and busy state.
- The Carvera Air configuration includes the default machine name `CARVERA_AIR_01001`.
- The controller connects its Wi-Fi stream to a separate communication-protocol session. It supports both legacy newline-delimited Smoothie traffic and Makera framed traffic, and can detect a protocol transition.

This confirms the Community Controller's Wi-Fi implementation is relevant to Carvera Air and gives us source-level defaults to follow. It does **not** by itself verify the network configuration or exact response behavior of a particular Carvera Air. Confirm these on the target machine before relying on them.

### 3. Protocol mapping from the latest stable controller release

As of 2026-12-12, the latest stable Community Controller release is `v2.3.0` (tag commit `8dc7f14d7a6933be9f640da93b5961d0d473c549`). Findings below are based on that release rather than its newer development branch.

The Wi-Fi TCP stream is separate from the machine protocol:

- On connect, the controller sends the raw ASCII probe `echo echo\n` up to three times. An `echo` response selects legacy Smoothie text mode; no response selects Makera framed mode. This probe does not request motion, but it is a command, so the connection sequence is not strictly status-query-only.
- In Smoothie mode, G-code is newline-delimited and realtime bytes are sent raw.
- In Makera mode, G-code commands are sent in `CTRL_MULTI` frames (`0xA2`) and realtime bytes in `CTRL_SINGLE` frames (`0xA1`). Frames use header `0x8668` and end marker `0x55AA`.
- Incoming Makera status responses are decoded from frames before the controller receives the text status report. This library now includes a transport-independent Makera frame encoder/decoder; the host application still owns Wi-Fi/TCP and must pass decoded text payloads to the line parser.
- `$J` and `$J -c` are sent as normal commands. In continuous mode, the controller sends `Ctrl-Y` (`0x19`) to stop. While jogging, status keepalive is `?` + `Ctrl-Z` (`0x1A`) in Makera mode, versus `?1` in Smoothie mode; each character is encoded by the selected protocol.

The stable controller's status parser confirms the following common fields:

- `MPos` and `WPos` are comma-separated coordinates; the number of axes must be read from the report rather than assumed.
- `F` carries current feed, target feed, and feed override; older firmware may append a spindle-temperature value.
- `S` carries current spindle RPM, target RPM, and override, followed by firmware-dependent values such as vacuum state, temperatures, and output mode.
- `T` carries active tool and offset, with optional target-tool fields.
- Other optional fields include `R`, `G`, `C`, `L`, `P`, `A`, `O`, `CC`, and `H`.

The report field names overlap with Grbl but their payloads do not always have the same shape. Preserve raw values or use a Carvera-specific callback rather than interpreting these fields as standard Grbl fields without validation.

The parser now provides an optional `show_status_field(key, value)` callback for every `key:value` status field, in addition to its existing typed callbacks. The field strings are only valid during the callback. Its legacy `FS` feed/spindle values now default to zero when `FS` is absent; the raw Carvera `F` and `S` values remain available to the application without being incorrectly coerced into Grbl's `FS` shape.

`MakeraProtocol.h` provides bounded frame encode/decode helpers for the Community Controller's Makera wire format. It does not open sockets, negotiate firmware mode, or issue commands automatically.

It provides `makera_format_step_jog_command()` to generate the Community Controller's `$J <axis><delta> [F<feed>]` command as transport-independent text, and `makera_encode_step_jog()` as a convenience that wraps the command in a Makera frame. The text formatter does not append a line terminator; a host using newline-delimited Smoothie mode must add it, while Makera mode should use the frame wrapper. `MAKERA_DEFAULT_JOG_FEED_MM_MIN` matches the controller's default jog feed of 10,000 mm/min; passing zero omits `F`, as when the controller is configured to use its firmware/default feed. The library imposes no machine-specific travel or feed caps; the host application must validate those values and only send after an explicit user jog action.

## Continuous-jog protocol helpers and test guide

Continuous jogging is a Community Controller feature, not a standard Grbl/FluidNC capability. The library now provides protocol helpers, but it does not detect firmware capabilities, maintain jog state, open a connection, or send commands.

`makera_format_continuous_jog_command(axis, direction, feed, text, capacity)` formats a command such as `$J -c X1 F500`; direction must be `1` or `-1`, and a feed of zero omits `F`. The text has no line terminator. `makera_encode_continuous_jog()` formats and wraps that command in a Makera frame. In Smoothie text mode, append a newline and send the command through the established text transport instead.

For example, `makera_encode_continuous_jog('X', 1, 500, frame, sizeof(frame))` returns a Makera `CTRL_MULTI` frame containing `$J -c X1 F500`. The helper only creates bytes; it does not start a jog until the host sends that frame.

Continuous jog is stopped with Ctrl-Y (`0x19`). Use `makera_encode_continuous_jog_stop()` in Makera mode; in Smoothie mode, send the raw byte `0x19`. While a continuous jog is active, the reference controller's keepalive/status sequence is `?` followed by Ctrl-Z (`0x1A`) in Makera mode, or the two raw bytes `?1` in Smoothie mode. `makera_encode_continuous_jog_keepalive()` returns the two Makera realtime frames concatenated; send the returned bytes together so another command cannot be interleaved between them.

The host must gate continuous jogging on positively identified firmware support and a connected, ready machine. Start only from an explicit held control, send the stop byte immediately when that control is released, stop sending keepalives while stopping, and wait for the firmware's `^Y` stop acknowledgement before allowing another continuous jog. These helpers impose no motion or feed limits and do not implement this state machine.

### Offline test

From the repository root, build and run the protocol regression test:

```sh
cc -std=c99 -Wall -Wextra -Werror -I src \
  tests/test_makera_protocol.c src/MakeraProtocol.c \
  -o /tmp/test_makera_protocol
/tmp/test_makera_protocol
```

This checks command text, Makera framing, stop-byte encoding, and the two-frame keepalive sequence. It is an offline encoding test and does not connect to a machine or cause motion.

### Before a live test

1. Confirm the machine is running a Community Controller-compatible firmware version and that the host has positively detected continuous-jog support. Do not infer support from the ability to connect.
2. Verify status reporting and the selected transport mode before enabling any jog control. Protocol discovery itself must not send a jog.
3. Configure a conservative feed and follow the machine manufacturer's operating and safety procedures. Keep the work area clear and the machine's stop control accessible.
4. Bind jog start to an explicit press/hold and Ctrl-Y to release. Confirm the host stops keepalives after release, observes `^Y`, and does not restart jogging automatically.
5. Test one axis and direction at a time. If the stop acknowledgement or expected state transition is missing, end the test rather than retrying motion.

No live continuous-jog command has been sent from this library. A host application with a real transport and machine access is required for hardware validation.

### 4. The community controller already implements the required concepts

The [Carvera Community Controller](https://github.com/Carvera-Community/Carvera_Controller) contains the most useful open-source reference for integration behavior. Its pendant and controller code demonstrates support for:

- Wi-Fi and USB streams
- WHB04 pendant HID input
- gamepad input
- step and continuous jogging
- firmware feature detection
- community-firmware version gating
- Carvera machine states and fields
- status polling

The community controller has special continuous-jog handling:

- step jog: `$J X/Y/Z/A...`
- continuous jog: `$J -c X/Y/Z/A...`
- stop continuous jog: real-time `Ctrl-Y` (`0x19`)
- status polling during continuous jog: `?` plus the `0x1A` keepalive sequence

These behaviors are not present in the base Grbl/FluidNC protocol assumptions.

### 5. Status reports contain more than basic Grbl fields

The firmware status report is stateful and may include fields in addition to `MPos` and `WPos`, including:

| Field | Purpose |
|---|---|
| `MPos` | Machine coordinates |
| `WPos` | Work coordinates |
| `F` | Current/requested feed and feed conversion data |
| `S` | Current/requested spindle and vacuum data |
| `T` | Active tool and tool offset |
| `W` | Wireless-probe voltage |
| `L` | Laser mode, state, testing, power, and scale |
| `CC` | Cutter-compensation state in community firmware |

The parser would need to ignore unknown fields safely and retain callbacks for fields that an application wants to display.

### 6. State names differ from a standard GRBL subset

The firmware may report `Idle`, `Run`, `Hold`, `Home`, `Alarm`, `Sleep`, `Pause`, `Wait`, and `Tool`. Some of these require application-specific UI behavior or feature gating.

### 7. Community firmware detection matters

The community controller gates capabilities by firmware detection and version. Examples include:

- continuous jogging requires community firmware 2.0.0 or later
- some 3D probe features use community firmware
- laser controls and some advanced configuration are community-firmware-only
- newer firmware versions add fields and behavior

An integration should not assume that a community-only command is accepted by an official or older firmware.

## Additional protocol differences to verify

The following items were not established by source inspection alone:

- the externally supported Carvera Air serial ports
- the supported USB and Wi-Fi baud/configuration details
- whether the Carvera Air and original Carvera expose the same interface
- exact status-report variations across firmware releases
- whether `MPos`/`WPos` include or omit all five axes consistently
- accepted `$J` syntax for the target firmware
- whether continuous jog and keepalive bytes are identical across community releases
- whether real-time bytes can be sent over all supported transports
- the exact machine-limit and homing behavior
- whether internal controller interfaces are user-accessible or safe to connect to

Do not assume that a particular port or baud rate is valid without documentation or hardware-level confirmation.

## Required library changes

The most complete implementation would add:

1. **A Carvera/Smoothie report mode**
   - Preserve existing Grbl/FluidNC behavior as the default.
   - Add parsing for Carvera-only state names and fields.
   - Make unknown fields non-fatal.

2. **Five-axis-aware callbacks**
   - The parser already supports up to six axes.
   - Verify axis ordering and callback behavior for X/Y/Z/A/B/C across the target firmware.

3. **Carvera command helpers**
   - Step jog generation
   - Continuous jog start/stop helpers
   - Status polling
   - keepalive handling where required

4. **Protocol capability detection**
   - Detect or configure an application as FluidNC, standard Smoothie/Grbl, or Carvera community firmware.
   - Gate community-only commands on detected firmware capability.

5. **Transport hooks**
   - Keep `fnc_getchar()` and `fnc_putchar()` as the abstraction.
   - Implement USB serial or Wi-Fi only in the application, unless the library is made transport-specific.

6. **Community-format unit tests**
   - Parser tests for every known status field
   - State parsing tests
   - malformed/unknown-field tests
   - command-generation tests

## Recommended next steps

1. **Confirm the public interface**
   - Obtain Makera or community documentation naming the supported external port, firmware version, and baud/configuration.
   - Do not probe internal/debug interfaces unless their use is explicitly documented.

2. **Run a read-only status capture**
   - Send only `?` or the documented status query.
   - Record raw responses for idle, hold, run, homing, alarm, and job-complete states.
   - Check official and community firmware versions separately.

3. **Use the existing parser with a small adapter**
   - Start with status and position parsing.
   - Add callbacks only after response variations are identified.
   - Keep motion commands disabled until status parsing and transport behavior are validated.

4. **Build a firmware capability table**
   - Define exact supported fields and commands per firmware version.
   - Record response differences found in captured traces.

5. **Add safe incremental jogging**
   - Validate `$J` in a controlled environment with a small step size.
   - Require idle/hold checks and an immediate stop path.
   - Add continuous jog only after `$J -c`, `0x19`, and keepalive behavior are traced.

6. **Add hardware controls last**
   - Add WHB04 HID support after transport and motion behavior are stable.
   - Test Windows and Linux HID device layouts separately.
   - Treat gamepad support as an optional independent input adapter.

## Initial acceptance criteria

This integration should be considered minimally useful only when it can:

- open and retain only the documented external connection
- read raw status reports without corrupting data
- parse state and X/Y/Z/A/B/C positions reliably
- display feed/spindle/tool/laser data when available
- reject unsupported or unknown firmware commands safely
- send an incremental jog and stop it in the target firmware
- perform no motion unless the user explicitly triggers it
