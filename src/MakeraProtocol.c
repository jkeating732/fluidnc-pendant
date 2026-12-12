// Use of this source code is governed by a GPLv3 license that can be found in the LICENSE file.

#include "MakeraProtocol.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>

#define MAKERA_MIN_FRAME_BODY 3
#define MAKERA_MAX_PAYLOAD (MAKERA_MAX_FRAME_BODY - MAKERA_MIN_FRAME_BODY)
#define MAKERA_FRAME_OVERHEAD 9

enum decoder_state {
    WAIT_HEADER_FIRST,
    WAIT_HEADER_SECOND,
    READ_LENGTH_FIRST,
    READ_LENGTH_SECOND,
    READ_BODY,
    READ_END_FIRST,
    READ_END_SECOND,
};

static void reset_decoder(makera_decoder_t* decoder) {
    decoder->body_length = 0;
    decoder->body_received = 0;
    decoder->state = WAIT_HEADER_FIRST;
}

static void seek_header(makera_decoder_t* decoder, uint8_t byte) {
    decoder->state = byte == (uint8_t)(MAKERA_FRAME_HEADER >> 8) ? WAIT_HEADER_SECOND : WAIT_HEADER_FIRST;
}

static uint16_t crc16_update(uint16_t crc, uint8_t byte) {
    crc ^= (uint16_t)byte << 8;
    for (int bit = 0; bit < 8; ++bit) {
        crc = (crc & 0x8000) ? (uint16_t)((crc << 1) ^ 0x1021) : (uint16_t)(crc << 1);
    }
    return crc;
}

static uint16_t frame_crc(uint16_t body_length, const uint8_t* body, size_t body_data_length) {
    uint16_t crc = 0;
    crc = crc16_update(crc, (uint8_t)(body_length >> 8));
    crc = crc16_update(crc, (uint8_t)body_length);
    for (size_t i = 0; i < body_data_length; ++i) {
        crc = crc16_update(crc, body[i]);
    }
    return crc;
}

static int valid_jog_axis(char axis) {
    return axis != '\0' && strchr("XYZABC", axis) != NULL;
}

void makera_decoder_init(makera_decoder_t* decoder) {
    if (decoder != NULL) {
        reset_decoder(decoder);
    }
}

makera_decode_result_t makera_decoder_feed(
    makera_decoder_t* decoder,
    uint8_t byte,
    makera_frame_callback_t callback,
    void* context
) {
    if (decoder == NULL) {
        return MAKERA_DECODE_INVALID;
    }

    switch (decoder->state) {
        case WAIT_HEADER_FIRST:
            if (byte == (uint8_t)(MAKERA_FRAME_HEADER >> 8)) {
                decoder->state = WAIT_HEADER_SECOND;
            }
            break;
        case WAIT_HEADER_SECOND:
            if (byte == (uint8_t)MAKERA_FRAME_HEADER) {
                decoder->state = READ_LENGTH_FIRST;
            } else {
                seek_header(decoder, byte);
            }
            break;
        case READ_LENGTH_FIRST:
            decoder->body_length = (uint16_t)byte << 8;
            decoder->state = READ_LENGTH_SECOND;
            break;
        case READ_LENGTH_SECOND:
            decoder->body_length |= byte;
            if (decoder->body_length < MAKERA_MIN_FRAME_BODY ||
                decoder->body_length > MAKERA_MAX_FRAME_BODY) {
                seek_header(decoder, byte);
                return MAKERA_DECODE_INVALID;
            }
            decoder->body_received = 0;
            decoder->state = READ_BODY;
            break;
        case READ_BODY:
            decoder->body[decoder->body_received++] = byte;
            if (decoder->body_received == decoder->body_length) {
                decoder->state = READ_END_FIRST;
            }
            break;
        case READ_END_FIRST:
            if (byte == (uint8_t)(MAKERA_FRAME_END >> 8)) {
                decoder->state = READ_END_SECOND;
            } else {
                seek_header(decoder, byte);
                return MAKERA_DECODE_INVALID;
            }
            break;
        case READ_END_SECOND:
            if (byte == (uint8_t)MAKERA_FRAME_END) {
                const size_t body_data_length = decoder->body_length - 2;
                const uint16_t expected_crc = frame_crc(decoder->body_length, decoder->body, body_data_length);
                const uint16_t received_crc =
                    ((uint16_t)decoder->body[body_data_length] << 8) | decoder->body[body_data_length + 1];
                if (expected_crc != received_crc) {
                    reset_decoder(decoder);
                    return MAKERA_DECODE_INVALID;
                }
                if (callback != NULL) {
                    callback(
                        decoder->body[0],
                        decoder->body + 1,
                        decoder->body_length - MAKERA_MIN_FRAME_BODY,
                        context
                    );
                }
                reset_decoder(decoder);
                return MAKERA_DECODE_FRAME;
            } else {
                seek_header(decoder, byte);
                return MAKERA_DECODE_INVALID;
            }
            break;
        default:
            reset_decoder(decoder);
            return MAKERA_DECODE_INVALID;
    }
    return MAKERA_DECODE_MORE;
}

size_t makera_encode_frame(
    uint8_t type,
    const uint8_t* payload,
    size_t payload_length,
    uint8_t* output,
    size_t output_capacity
) {
    if (output == NULL || (payload_length != 0 && payload == NULL) || payload_length > MAKERA_MAX_PAYLOAD) {
        return 0;
    }

    const size_t frame_size = payload_length + MAKERA_FRAME_OVERHEAD;
    if (output_capacity < frame_size) {
        return 0;
    }

    const uint16_t body_length = (uint16_t)(payload_length + MAKERA_MIN_FRAME_BODY);
    const uint8_t length_high = (uint8_t)(body_length >> 8);
    const uint8_t length_low = (uint8_t)body_length;
    output[0] = (uint8_t)(MAKERA_FRAME_HEADER >> 8);
    output[1] = (uint8_t)MAKERA_FRAME_HEADER;
    output[2] = length_high;
    output[3] = length_low;
    output[4] = type;
    if (payload_length != 0) {
        memcpy(output + 5, payload, payload_length);
    }

    uint16_t crc = 0;
    crc = crc16_update(crc, length_high);
    crc = crc16_update(crc, length_low);
    crc = crc16_update(crc, type);
    for (size_t i = 0; i < payload_length; ++i) {
        crc = crc16_update(crc, payload[i]);
    }
    output[5 + payload_length] = (uint8_t)(crc >> 8);
    output[6 + payload_length] = (uint8_t)crc;
    output[7 + payload_length] = (uint8_t)(MAKERA_FRAME_END >> 8);
    output[8 + payload_length] = (uint8_t)MAKERA_FRAME_END;
    return frame_size;
}

size_t makera_encode_control_command(
    const uint8_t* command,
    size_t command_length,
    uint8_t* output,
    size_t output_capacity
) {
    if (command == NULL || command_length == 0 || command_length > MAKERA_MAX_PAYLOAD) {
        return 0;
    }
    for (size_t i = 0; i < command_length; ++i) {
        if (command[i] == '\r' || command[i] == '\n') {
            return 0;
        }
    }
    return makera_encode_frame(MAKERA_CTRL_MULTI, command, command_length, output, output_capacity);
}

size_t makera_encode_realtime(uint8_t command, uint8_t* output, size_t output_capacity) {
    return makera_encode_frame(MAKERA_CTRL_SINGLE, &command, 1, output, output_capacity);
}

size_t makera_format_step_jog_command(
    char axis,
    int32_t distance_1e4,
    uint32_t feed_mm_min,
    char* output,
    size_t output_capacity
) {
    axis = (char)toupper((unsigned char)axis);
    if (output == NULL || !valid_jog_axis(axis) || distance_1e4 == 0) {
        return 0;
    }

    const uint32_t magnitude = (uint32_t)(distance_1e4 < 0 ? -(int64_t)distance_1e4 : distance_1e4);
    const char* sign = distance_1e4 < 0 ? "-" : "";
    const int command_length = feed_mm_min == 0
        ? snprintf(
              output,
              output_capacity,
              "$J %c%s%lu.%04lu",
              axis,
              sign,
              (unsigned long)(magnitude / MAKERA_JOG_DISTANCE_SCALE),
              (unsigned long)(magnitude % MAKERA_JOG_DISTANCE_SCALE)
          )
        : snprintf(
              output,
              output_capacity,
              "$J %c%s%lu.%04lu F%lu",
              axis,
              sign,
              (unsigned long)(magnitude / MAKERA_JOG_DISTANCE_SCALE),
              (unsigned long)(magnitude % MAKERA_JOG_DISTANCE_SCALE),
              (unsigned long)feed_mm_min
          );
    if (command_length < 0 || (size_t)command_length >= output_capacity) {
        if (output_capacity != 0) {
            output[0] = '\0';
        }
        return 0;
    }

    return (size_t)command_length;
}

size_t makera_encode_step_jog(
    char axis,
    int32_t distance_1e4,
    uint32_t feed_mm_min,
    uint8_t* output,
    size_t output_capacity
) {
    char command[64];
    const size_t command_length =
        makera_format_step_jog_command(axis, distance_1e4, feed_mm_min, command, sizeof(command));
    if (command_length == 0) {
        return 0;
    }

    return makera_encode_control_command((const uint8_t*)command, command_length, output, output_capacity);
}

size_t makera_format_continuous_jog_command(
    char axis,
    int8_t direction,
    uint32_t feed_mm_min,
    char* output,
    size_t output_capacity
) {
    axis = (char)toupper((unsigned char)axis);
    if (output == NULL || !valid_jog_axis(axis) || (direction != -1 && direction != 1)) {
        return 0;
    }

    const int command_length = feed_mm_min == 0
        ? snprintf(output, output_capacity, "$J -c %c%d", axis, direction)
        : snprintf(output, output_capacity, "$J -c %c%d F%lu", axis, direction, (unsigned long)feed_mm_min);
    if (command_length < 0 || (size_t)command_length >= output_capacity) {
        if (output_capacity != 0) {
            output[0] = '\0';
        }
        return 0;
    }

    return (size_t)command_length;
}

size_t makera_encode_continuous_jog(
    char axis,
    int8_t direction,
    uint32_t feed_mm_min,
    uint8_t* output,
    size_t output_capacity
) {
    char command[64];
    const size_t command_length =
        makera_format_continuous_jog_command(axis, direction, feed_mm_min, command, sizeof(command));
    if (command_length == 0) {
        return 0;
    }

    return makera_encode_control_command((const uint8_t*)command, command_length, output, output_capacity);
}

size_t makera_encode_continuous_jog_stop(uint8_t* output, size_t output_capacity) {
    return makera_encode_realtime(MAKERA_CONTINUOUS_JOG_STOP_BYTE, output, output_capacity);
}

size_t makera_encode_continuous_jog_keepalive(uint8_t* output, size_t output_capacity) {
    const size_t realtime_frame_size = MAKERA_FRAME_OVERHEAD + 1;
    if (output == NULL || output_capacity < realtime_frame_size * 2) {
        return 0;
    }

    const size_t status_frame_length = makera_encode_realtime('?', output, output_capacity);
    if (status_frame_length == 0) {
        return 0;
    }

    const size_t keepalive_frame_length = makera_encode_realtime(
        MAKERA_CONTINUOUS_JOG_KEEPALIVE_BYTE,
        output + status_frame_length,
        output_capacity - status_frame_length
    );
    if (keepalive_frame_length == 0) {
        return 0;
    }

    return status_frame_length + keepalive_frame_length;
}
