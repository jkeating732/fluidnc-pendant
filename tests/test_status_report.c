#include "GrblParserC.h"

#include <assert.h>
#include <string.h>

static char state[32];
static char keys[8][16];
static char values[8][64];
static size_t field_count;
static uint32_t feed;
static uint32_t spindle;
static size_t dro_axis_count;
static bool dro_is_mpos;

int fnc_getchar(void) {
    return -1;
}

void fnc_putchar(uint8_t ch) {
    (void)ch;
}

int milliseconds(void) {
    return 0;
}

void show_state(const char* value) {
    strncpy(state, value, sizeof(state) - 1);
    state[sizeof(state) - 1] = '\0';
}

void show_status_field(const char* key, const char* value) {
    assert(field_count < sizeof(keys) / sizeof(keys[0]));
    strncpy(keys[field_count], key, sizeof(keys[field_count]) - 1);
    keys[field_count][sizeof(keys[field_count]) - 1] = '\0';
    strncpy(values[field_count], value, sizeof(values[field_count]) - 1);
    values[field_count][sizeof(values[field_count]) - 1] = '\0';
    field_count++;
}

void show_feed_spindle(uint32_t feedrate, uint32_t spindle_speed) {
    feed = feedrate;
    spindle = spindle_speed;
}

void show_dro(const pos_t* axes, const pos_t* wcos, bool isMpos, bool* limits, size_t n_axis) {
    (void)axes;
    (void)wcos;
    (void)limits;
    dro_axis_count = n_axis;
    dro_is_mpos = isMpos;
}

static void reset_capture(void) {
    memset(state, 0, sizeof(state));
    memset(keys, 0, sizeof(keys));
    memset(values, 0, sizeof(values));
    field_count = 0;
    feed = UINT32_MAX;
    spindle = UINT32_MAX;
    dro_axis_count = 0;
    dro_is_mpos = false;
}

static void parse(const char* report) {
    while (*report) {
        collect((uint8_t)*report++);
    }
    collect('\n');
}

int main(void) {
    reset_capture();
    parse("<Idle|MPos:1,2,3,4|WPos:5,6,7,8|F:100.5,120,100|S:9000,9000,100,0|CC:41,2.0,4.0,0.0>");
    assert(strcmp(state, "Idle") == 0);
    assert(field_count == 5);
    assert(strcmp(keys[2], "F") == 0);
    assert(strcmp(values[2], "100.5,120,100") == 0);
    assert(strcmp(keys[3], "S") == 0);
    assert(strcmp(values[3], "9000,9000,100,0") == 0);
    assert(strcmp(keys[4], "CC") == 0);
    assert(strcmp(values[4], "41,2.0,4.0,0.0") == 0);
    assert(dro_axis_count == 4);
    assert(!dro_is_mpos);
    assert(feed == 0);
    assert(spindle == 0);

    reset_capture();
    parse("<Idle|MPos:1,2,3|FS:123,456>");
    assert(field_count == 2);
    assert(feed == 123);
    assert(spindle == 456);

    return 0;
}
