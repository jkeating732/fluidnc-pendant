#include "MakeraProtocol.h"

#include <assert.h>
#include <string.h>

static size_t received_count;
static uint8_t received_type;
static uint8_t received_payload[32];
static size_t received_length;

static void on_frame(uint8_t type, const uint8_t* payload, size_t length, void* context) {
    (void)context;
    assert(length <= sizeof(received_payload));
    received_count++;
    received_type = type;
    received_length = length;
    memcpy(received_payload, payload, length);
}

static void reset_capture(void) {
    received_count = 0;
    received_type = 0;
    received_length = 0;
    memset(received_payload, 0, sizeof(received_payload));
}

static makera_decode_result_t feed_frame(makera_decoder_t* decoder, const uint8_t* frame, size_t frame_length) {
    makera_decode_result_t result = MAKERA_DECODE_MORE;
    for (size_t i = 0; i < frame_length; ++i) {
        result = makera_decoder_feed(decoder, frame[i], on_frame, NULL);
    }
    return result;
}

int main(void) {
    static const uint8_t expected_realtime[] = {
        0x86, 0x68, 0x00, 0x04, 0xA1, 0x3F, 0x35, 0x33, 0x55, 0xAA,
    };
    uint8_t frame[64];
    const size_t frame_length = makera_encode_realtime('?', frame, sizeof(frame));
    assert(frame_length == sizeof(expected_realtime));
    assert(memcmp(frame, expected_realtime, sizeof(expected_realtime)) == 0);

    makera_decoder_t decoder;
    makera_decoder_init(&decoder);
    reset_capture();
    for (size_t i = 0; i < frame_length - 1; ++i) {
        assert(makera_decoder_feed(&decoder, frame[i], on_frame, NULL) == MAKERA_DECODE_MORE);
    }
    assert(received_count == 0);
    assert(makera_decoder_feed(&decoder, frame[frame_length - 1], on_frame, NULL) == MAKERA_DECODE_FRAME);
    assert(received_count == 1);
    assert(received_type == MAKERA_CTRL_SINGLE);
    assert(received_length == 1);
    assert(received_payload[0] == '?');

    static const uint8_t command[] = "$J X0.1";
    const size_t command_frame_length =
        makera_encode_control_command(command, sizeof(command) - 1, frame, sizeof(frame));
    assert(command_frame_length == sizeof(command) - 1 + 9);
    assert(frame[4] == MAKERA_CTRL_MULTI);
    reset_capture();
    assert(feed_frame(&decoder, frame, command_frame_length) == MAKERA_DECODE_FRAME);
    assert(received_count == 1);
    assert(received_type == MAKERA_CTRL_MULTI);
    assert(received_length == sizeof(command) - 1);
    assert(memcmp(received_payload, command, received_length) == 0);

    static const uint8_t step_jog_default_feed[] = "$J X0.1000 F10000";
    const size_t step_jog_length =
        makera_encode_step_jog('x', 1000, MAKERA_DEFAULT_JOG_FEED_MM_MIN, frame, sizeof(frame));
    assert(step_jog_length == sizeof(step_jog_default_feed) - 1 + 9);
    reset_capture();
    assert(feed_frame(&decoder, frame, step_jog_length) == MAKERA_DECODE_FRAME);
    assert(received_type == MAKERA_CTRL_MULTI);
    assert(received_length == sizeof(step_jog_default_feed) - 1);
    assert(memcmp(received_payload, step_jog_default_feed, received_length) == 0);

    char step_jog_command[64];
    static const char expected_step_jog_command[] = "$J X0.1000 F10000";
    const size_t formatted_step_jog_length = makera_format_step_jog_command(
        'x',
        1000,
        MAKERA_DEFAULT_JOG_FEED_MM_MIN,
        step_jog_command,
        sizeof(step_jog_command)
    );
    assert(formatted_step_jog_length == sizeof(expected_step_jog_command) - 1);
    assert(strcmp(step_jog_command, expected_step_jog_command) == 0);

    static const char expected_negative_step_jog_command[] = "$J A-0.0001";
    assert(makera_format_step_jog_command('a', -1, 0, step_jog_command, sizeof(step_jog_command)) ==
        sizeof(expected_negative_step_jog_command) - 1);
    assert(strcmp(step_jog_command, expected_negative_step_jog_command) == 0);

    static const char expected_minimum_distance[] = "$J Z-214748.3648 F4294967295";
    assert(makera_format_step_jog_command(
               'z',
               INT32_MIN,
               UINT32_MAX,
               step_jog_command,
               sizeof(step_jog_command)
           ) == sizeof(expected_minimum_distance) - 1);
    assert(strcmp(step_jog_command, expected_minimum_distance) == 0);
    assert(makera_format_step_jog_command('X', 1000, 1000, step_jog_command, 8) == 0);
    assert(step_jog_command[0] == '\0');

    static const char expected_continuous_jog[] = "$J -c X1";
    char continuous_jog_command[64];
    assert(
        makera_format_continuous_jog_command('x', 1, 0, continuous_jog_command, sizeof(continuous_jog_command)) ==
        sizeof(expected_continuous_jog) - 1
    );
    assert(strcmp(continuous_jog_command, expected_continuous_jog) == 0);

    static const char expected_negative_continuous_jog[] = "$J -c Y-1 F750";
    assert(makera_format_continuous_jog_command(
               'y',
               -1,
               750,
               continuous_jog_command,
               sizeof(continuous_jog_command)
           ) == sizeof(expected_negative_continuous_jog) - 1);
    assert(strcmp(continuous_jog_command, expected_negative_continuous_jog) == 0);
    assert(
        makera_format_continuous_jog_command('X', 0, 750, continuous_jog_command, sizeof(continuous_jog_command)) == 0
    );
    assert(
        makera_format_continuous_jog_command('X', 2, 750, continuous_jog_command, sizeof(continuous_jog_command)) == 0
    );
    assert(
        makera_format_continuous_jog_command('\0', 1, 750, continuous_jog_command, sizeof(continuous_jog_command)) == 0
    );
    assert(makera_format_step_jog_command('\0', 1000, 1000, step_jog_command, sizeof(step_jog_command)) == 0);

    static const uint8_t expected_continuous_jog_payload[] = "$J -c X1 F750";
    const size_t continuous_jog_length =
        makera_encode_continuous_jog('X', 1, 750, frame, sizeof(frame));
    assert(continuous_jog_length == sizeof(expected_continuous_jog_payload) - 1 + 9);
    reset_capture();
    assert(feed_frame(&decoder, frame, continuous_jog_length) == MAKERA_DECODE_FRAME);
    assert(received_type == MAKERA_CTRL_MULTI);
    assert(received_length == sizeof(expected_continuous_jog_payload) - 1);
    assert(memcmp(received_payload, expected_continuous_jog_payload, received_length) == 0);

    const size_t stop_frame_length = makera_encode_continuous_jog_stop(frame, sizeof(frame));
    reset_capture();
    assert(feed_frame(&decoder, frame, stop_frame_length) == MAKERA_DECODE_FRAME);
    assert(received_type == MAKERA_CTRL_SINGLE);
    assert(received_length == 1);
    assert(received_payload[0] == MAKERA_CONTINUOUS_JOG_STOP_BYTE);

    uint8_t keepalive_frames[20];
    const size_t keepalive_length =
        makera_encode_continuous_jog_keepalive(keepalive_frames, sizeof(keepalive_frames));
    assert(keepalive_length == sizeof(keepalive_frames));
    reset_capture();
    assert(feed_frame(&decoder, keepalive_frames, 10) == MAKERA_DECODE_FRAME);
    assert(received_count == 1);
    assert(received_type == MAKERA_CTRL_SINGLE);
    assert(received_payload[0] == '?');
    assert(feed_frame(&decoder, keepalive_frames + 10, 10) == MAKERA_DECODE_FRAME);
    assert(received_count == 2);
    assert(received_type == MAKERA_CTRL_SINGLE);
    assert(received_payload[0] == MAKERA_CONTINUOUS_JOG_KEEPALIVE_BYTE);
    assert(makera_encode_continuous_jog_keepalive(keepalive_frames, sizeof(keepalive_frames) - 1) == 0);

    static const uint8_t step_jog_omitted_feed[] = "$J X0.1000";
    const size_t step_jog_no_feed_length = makera_encode_step_jog('x', 1000, 0, frame, sizeof(frame));
    reset_capture();
    assert(feed_frame(&decoder, frame, step_jog_no_feed_length) == MAKERA_DECODE_FRAME);
    assert(received_length == sizeof(step_jog_omitted_feed) - 1);
    assert(memcmp(received_payload, step_jog_omitted_feed, received_length) == 0);

    static const uint8_t step_jog_feed[] = "$J A-0.0001 F10000";
    const size_t step_jog_feed_length = makera_encode_step_jog('a', -1, 10000, frame, sizeof(frame));
    assert(step_jog_feed_length == sizeof(step_jog_feed) - 1 + 9);
    reset_capture();
    assert(feed_frame(&decoder, frame, step_jog_feed_length) == MAKERA_DECODE_FRAME);
    assert(received_length == sizeof(step_jog_feed) - 1);
    assert(memcmp(received_payload, step_jog_feed, received_length) == 0);

    assert(makera_encode_step_jog('Q', 1000, 1000, frame, sizeof(frame)) == 0);
    assert(makera_encode_step_jog('X', 0, 1000, frame, sizeof(frame)) == 0);

    const size_t corrupt_frame_length =
        makera_encode_control_command(command, sizeof(command) - 1, frame, sizeof(frame));
    frame[corrupt_frame_length - 4] ^= 0x01;
    reset_capture();
    assert(feed_frame(&decoder, frame, corrupt_frame_length) == MAKERA_DECODE_INVALID);
    assert(received_count == 0);

    const size_t footer_frame_length = makera_encode_realtime('?', frame, sizeof(frame));
    frame[footer_frame_length - 1] ^= 0x01;
    assert(feed_frame(&decoder, frame, footer_frame_length) == MAKERA_DECODE_INVALID);

    static const uint8_t invalid_length[] = { 0x86, 0x68, 0x20, 0x09 };
    reset_capture();
    assert(feed_frame(&decoder, invalid_length, sizeof(invalid_length)) == MAKERA_DECODE_INVALID);
    const size_t recovery_frame_length = makera_encode_realtime('?', frame, sizeof(frame));
    assert(feed_frame(&decoder, frame, recovery_frame_length) == MAKERA_DECODE_FRAME);
    assert(received_count == 1);
    assert(received_type == MAKERA_CTRL_SINGLE);
    assert(received_payload[0] == '?');

    reset_capture();
    assert(makera_encode_control_command(command, sizeof(command) - 1, frame, 8) == 0);
    assert(makera_encode_control_command((const uint8_t*)"$J X0.1\nG0X0", 12, frame, sizeof(frame)) == 0);
    assert(makera_encode_frame(MAKERA_CTRL_MULTI, NULL, 1, frame, sizeof(frame)) == 0);
    assert(makera_encode_realtime('?', frame, 9) == 0);
    static uint8_t oversized_payload[MAKERA_MAX_FRAME_BODY - 2];
    assert(makera_encode_frame(MAKERA_CTRL_MULTI, oversized_payload, sizeof(oversized_payload), frame, sizeof(frame)) == 0);
    assert(makera_decoder_feed(NULL, 0, on_frame, NULL) == MAKERA_DECODE_INVALID);

    return 0;
}
