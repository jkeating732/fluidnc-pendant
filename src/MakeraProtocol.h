// Use of this source code is governed by a GPLv3 license that can be found in the LICENSE file.

#pragma once

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define MAKERA_FRAME_HEADER 0x8668
#define MAKERA_FRAME_END 0x55AA
#define MAKERA_MAX_FRAME_BODY 8200
#define MAKERA_JOG_DISTANCE_SCALE 10000
#define MAKERA_DEFAULT_JOG_FEED_MM_MIN 10000
#define MAKERA_CONTINUOUS_JOG_STOP_BYTE 0x19
#define MAKERA_CONTINUOUS_JOG_KEEPALIVE_BYTE 0x1A

#define MAKERA_CTRL_SINGLE 0xA1
#define MAKERA_CTRL_MULTI 0xA2
#define MAKERA_STATUS_RES 0x81
#define MAKERA_DIAG_RES 0x82
#define MAKERA_LOAD_INFO 0x83
#define MAKERA_LOAD_FINISH 0x84
#define MAKERA_LOAD_ERROR 0x85
#define MAKERA_NORMAL_INFO 0x90

typedef struct {
    uint16_t body_length;
    uint16_t body_received;
    uint8_t state;
    uint8_t body[MAKERA_MAX_FRAME_BODY];
} makera_decoder_t;

typedef enum {
    MAKERA_DECODE_MORE,
    MAKERA_DECODE_FRAME,
    MAKERA_DECODE_INVALID,
} makera_decode_result_t;

typedef void (*makera_frame_callback_t)(
    uint8_t type,
    const uint8_t* payload,
    size_t payload_length,
    void* context
);

// Initialize one decoder per input stream before feeding bytes. The decoder
// contains an 8 KiB frame buffer; allocate it statically on constrained targets.
void makera_decoder_init(makera_decoder_t* decoder);
// Returns MORE until a complete frame arrives, FRAME after a valid frame,
// and INVALID when a frame has an invalid length, footer, or CRC. The callback
// payload points into the decoder and is only valid for the duration of the call.
makera_decode_result_t makera_decoder_feed(
    makera_decoder_t* decoder,
    uint8_t byte,
    makera_frame_callback_t callback,
    void* context
);

// Returns the encoded frame size, or 0 if the output buffer is too small or
// the payload is invalid. The output format is header|length|type|payload|CRC|footer.
size_t makera_encode_frame(
    uint8_t type,
    const uint8_t* payload,
    size_t payload_length,
    uint8_t* output,
    size_t output_capacity
);

// Encode one command per frame. The command must be nonempty and contain no
// CR/LF; the wire payload itself is not newline-terminated.
size_t makera_encode_control_command(
    const uint8_t* command,
    size_t command_length,
    uint8_t* output,
    size_t output_capacity
);

size_t makera_encode_realtime(uint8_t command, uint8_t* output, size_t output_capacity);

// Format one Community Controller-style step jog as a NUL-terminated command.
// The return value excludes the NUL, or is 0 for invalid input or insufficient
// capacity. distance_1e4 is a signed millimeter delta scaled by
// MAKERA_JOG_DISTANCE_SCALE. A zero feed omits F; use
// MAKERA_DEFAULT_JOG_FEED_MM_MIN to match the controller's default. No
// machine-specific distance or feed limits are imposed. The result has no
// line terminator; the host selects framing/termination for its protocol mode.
size_t makera_format_step_jog_command(
    char axis,
    int32_t distance_1e4,
    uint32_t feed_mm_min,
    char* output,
    size_t output_capacity
);

// Format and Makera-frame one Community Controller-style step jog. This is a
// convenience wrapper around makera_format_step_jog_command().
size_t makera_encode_step_jog(
    char axis,
    int32_t distance_1e4,
    uint32_t feed_mm_min,
    uint8_t* output,
    size_t output_capacity
);

// Format a Community Controller-style continuous jog as a NUL-terminated
// command, e.g. "$J -c X1 F500". Direction must be -1 or 1. A zero feed
// omits F. No machine-specific capability, distance, or feed limits are
// imposed, and the result has no line terminator.
size_t makera_format_continuous_jog_command(
    char axis,
    int8_t direction,
    uint32_t feed_mm_min,
    char* output,
    size_t output_capacity
);

// Format and Makera-frame one continuous-jog command.
size_t makera_encode_continuous_jog(
    char axis,
    int8_t direction,
    uint32_t feed_mm_min,
    uint8_t* output,
    size_t output_capacity
);

// Encode the Community Controller's continuous-jog stop (Ctrl-Y, 0x19) as a
// Makera realtime frame.
size_t makera_encode_continuous_jog_stop(uint8_t* output, size_t output_capacity);

// Encode the Makera continuous-jog keepalive/status sequence ('?' then 0x1A)
// as two adjacent realtime frames. Send the returned bytes together.
size_t makera_encode_continuous_jog_keepalive(uint8_t* output, size_t output_capacity);

#ifdef __cplusplus
}
#endif
