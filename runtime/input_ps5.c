// Native DualSense input for the PS5 build. The scePad ABI and button values
// follow the local SavageWind PS5 reference; this file uses the game's own
// input_map so its prompt layout and pad bindings have the same meaning.
// SPDX-License-Identifier: GPL-3.0-or-later
#ifdef __PROSPERO__
#include <math.h>
#include <pthread.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "cfg.h"
#include "input.h"
#include "input_map.h"
#include "platform/platform.h"

int menu_is_open(void);
void menu_toggle(void);
void menu_perf_cycle(void);
void rt_log(const char *fmt, ...) __attribute__((format(printf, 1, 2)));

int32_t sceUserServiceInitialize(const void *params);
int32_t sceUserServiceGetInitialUser(int32_t *user_id);
int32_t scePadInit(void);
int32_t scePadOpen(int32_t user_id, int32_t port_type, int32_t index, const void *params);
int32_t scePadClose(int32_t handle);
int32_t scePadReadState(int32_t handle, void *record);
typedef struct { uint8_t large_motor, small_motor; } PadVibration;
int32_t scePadSetVibration(int32_t handle, const PadVibration *vibration);

typedef struct {
    uint32_t buttons;
    uint8_t lx, ly, rx, ry, l2, r2, reserved0[2];
    float orientation[4], accel[3], gyro[3];
    uint8_t touch[24];
    int32_t connected;
    uint64_t timestamp_us;
    uint8_t extension[16], connected_count, reserved1[2], unique_length, unique[12];
} PadRecord;
_Static_assert(sizeof(PadRecord) == 120 && offsetof(PadRecord, connected) == 0x4c,
               "scePadRead record ABI");

enum {
    P_CREATE = 1u << 0, P_L3 = 1u << 1, P_R3 = 1u << 2, P_OPTIONS = 1u << 3,
    P_UP = 1u << 4, P_RIGHT = 1u << 5, P_DOWN = 1u << 6, P_LEFT = 1u << 7,
    P_L2 = 1u << 8, P_R2 = 1u << 9, P_L1 = 1u << 10, P_R1 = 1u << 11,
    P_TRIANGLE = 1u << 12, P_CIRCLE = 1u << 13, P_CROSS = 1u << 14,
    P_SQUARE = 1u << 15, P_TOUCHPAD = 1u << 20, P_INTERCEPTED = 1u << 31
};

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static int initialized, handle = -1, connected, blocked_text, blocked_menu;
static int layout = -1, menu_held, alt_menu_held, overlay_held, capture_down[PAD_COUNT];
static uint32_t last_menu_raw;
static uint32_t last_face_raw;
static uint32_t last_cfg_version;
static uint64_t rumble_until;
static PadRecord current;
static int last_trigger_mask = -1;

static int disabled(void) {
    const char *v = cfg_get("AC_INPUT");
    return v && !strcmp(v, "none");
}

static void open_pad(void) {
    if (!initialized) {
        sceUserServiceInitialize(NULL);
        scePadInit();
        initialized = 1;
    }
    if (handle >= 0 || disabled()) return;
    int32_t user = -1;
    if (sceUserServiceGetInitialUser(&user) != 0 || user < 0) return;
    handle = scePadOpen(user, 0, 0, NULL);
}

// Caller holds lock. Read the current state rather than the queued records:
// no new record in a queue must not leave a released confirm button held.
static void update(void) {
    open_pad();
    if (handle < 0) { connected = 0; return; }
    union { PadRecord record; uint8_t bytes[256]; } state = {0};
    int rc = scePadReadState(handle, state.bytes);
    if (rc != 0) {
        scePadClose(handle);
        handle = -1;
        connected = 0;
        memset(&current, 0, sizeof current);
        return;
    }
    current = state.record;
    connected = current.connected && !(current.buttons & P_INTERCEPTED);
    if (rumble_until && plat_now_ns() >= rumble_until) {
        PadVibration off = {0, 0};
        scePadSetVibration(handle, &off);
        rumble_until = 0;
    }
}

static void physical(uint8_t down[PAD_COUNT]) {
    memset(down, 0, PAD_COUNT);
    if (!connected) return;
    const uint32_t b = current.buttons;
    down[PAD_SOUTH] = !!(b & P_CROSS); down[PAD_EAST] = !!(b & P_CIRCLE);
    down[PAD_WEST] = !!(b & P_SQUARE); down[PAD_NORTH] = !!(b & P_TRIANGLE);
    down[PAD_LSTICK] = !!(b & P_L3); down[PAD_RSTICK] = !!(b & P_R3);
    down[PAD_L] = !!(b & P_L1); down[PAD_R] = !!(b & P_R1);
    down[PAD_START] = !!(b & P_OPTIONS); down[PAD_BACK] = !!(b & P_TOUCHPAD);
    down[PAD_DPAD_LEFT] = !!(b & P_LEFT); down[PAD_DPAD_UP] = !!(b & P_UP);
    down[PAD_DPAD_RIGHT] = !!(b & P_RIGHT); down[PAD_DPAD_DOWN] = !!(b & P_DOWN);
    down[PAD_ZL] = current.l2 > 127 || !!(b & P_L2);
    down[PAD_ZR] = current.r2 > 127 || !!(b & P_R2);
}

static int axis(uint8_t v, int invert_y) {
    int x = (int)v * 257 - 32768;
    return invert_y ? -x : x;
}

static void sample(uint64_t *buttons, int32_t a[4], uint8_t down[PAD_COUNT]) {
    update();
    physical(down);
    *buttons = 0;
    memset(a, 0, 4 * sizeof *a);
    if (!connected) return;
    uint32_t version = cfg_version();
    if (layout < 0 || version != last_cfg_version) {
        input_map_reset();
        input_map_configure();
        int forced = input_forced_layout();
        layout = forced >= 0 ? forced : input_pad_layout_pick(cfg_get("AC_PAD_LAYOUT"), 0, PAD_KIND_PLAYSTATION);
        last_cfg_version = version;
    }
    *buttons = input_map_pad_buttons(down, layout);
    input_pad_stick(axis(current.lx, 0), axis(current.ly, 1), input_pad_deadzone(0), a);
    input_pad_stick(axis(current.rx, 0), axis(current.ry, 1), input_pad_deadzone(1), a + 2);
    if (a[0] < -16384) *buttons |= 1ull << B_SL_LEFT;
    if (a[1] > 16384) *buttons |= 1ull << B_SL_UP;
    if (a[0] > 16384) *buttons |= 1ull << B_SL_RIGHT;
    if (a[1] < -16384) *buttons |= 1ull << B_SL_DOWN;
    if (a[2] < -16384) *buttons |= 1ull << B_SR_LEFT;
    if (a[3] > 16384) *buttons |= 1ull << B_SR_UP;
    if (a[2] > 16384) *buttons |= 1ull << B_SR_RIGHT;
    if (a[3] < -16384) *buttons |= 1ull << B_SR_DOWN;
}

static void poll(int ui, uint64_t *b, int32_t *lx, int32_t *ly, int32_t *rx, int32_t *ry) {
    int32_t a[4]; uint8_t down[PAD_COUNT];
    int toggle = 0, overlay = 0;
    pthread_mutex_lock(&lock);
    sample(b, a, down);
    if (!ui) {
        uint32_t face_raw = connected ? current.buttons &
            (P_CROSS | P_CIRCLE | P_SQUARE | P_TRIANGLE) : 0;
        if (face_raw != last_face_raw) {
            rt_log("input: face raw=%#x mapped=%#llx connected=%d pad_sample_us=%llu",
                   face_raw, (unsigned long long)*b, connected,
                   (unsigned long long)current.timestamp_us);
            last_face_raw = face_raw;
        }
        uint32_t menu_raw = current.buttons & (P_CREATE | P_TOUCHPAD | P_OPTIONS | P_L1 | P_R1);
        if (menu_raw != last_menu_raw) {
            rt_log("input: menu raw=%#x connected=%d mapped=%#llx", menu_raw, connected,
                   (unsigned long long)*b);
            last_menu_raw = menu_raw;
        }
        int triggers = !!down[PAD_ZL] | (!!down[PAD_ZR] << 1);
        if (triggers != last_trigger_mask) {
            rt_log("input: L2=%d R2=%d mapped=%#llx connected=%d", !!down[PAD_ZL],
                   !!down[PAD_ZR], (unsigned long long)*b, connected);
            last_trigger_mask = triggers;
        }
        overlay = menu_held ? 0 : input_overlay_gate(&overlay_held, b);
        // Touchpad + Options can be intercepted by the console. L1 + R1 +
        // Options is a second physical chord, independent of guest remaps.
        int alt_down = down[PAD_L] && down[PAD_R] && down[PAD_START];
        if (alt_down && !alt_menu_held) {
            toggle = 1;
            alt_menu_held = 1;
            rt_log("input: alternate menu chord");
        } else if (!down[PAD_L] && !down[PAD_R] && !down[PAD_START]) {
            alt_menu_held = 0;
        }
        if (alt_menu_held) *b &= ~((1ull << B_L) | (1ull << B_R) | (1ull << B_PLUS));
        toggle |= input_menu_gate(&menu_held, menu_is_open(), b, a);
        if (toggle) rt_log("input: menu toggle requested");
        int all_released = *b == 0 && !a[0] && !a[1] && !a[2] && !a[3];
        if (blocked_text == 2 && all_released) blocked_text = 0;
        if (blocked_menu == 2 && all_released) blocked_menu = 0;
        if (blocked_text || blocked_menu) *b = 0, memset(a, 0, sizeof a);
    }
    pthread_mutex_unlock(&lock);
    if (toggle) menu_toggle();
    if (overlay) menu_perf_cycle();
    *lx = a[0]; *ly = a[1]; *rx = a[2]; *ry = a[3];
}

void input_poll(uint64_t *b, int32_t *lx, int32_t *ly, int32_t *rx, int32_t *ry) {
    poll(0, b, lx, ly, rx, ry);
}
void input_poll_ui(uint64_t *b, int32_t *lx, int32_t *ly, int32_t *rx, int32_t *ry) {
    poll(1, b, lx, ly, rx, ry);
}
void input_block(int on) { pthread_mutex_lock(&lock); blocked_text = on ? 1 : 2; pthread_mutex_unlock(&lock); }
void input_menu(int on) { pthread_mutex_lock(&lock); blocked_menu = on ? 1 : 2; pthread_mutex_unlock(&lock); }
void input_players(int n) { (void)n; } // A second signed-in user's pad still needs integration.
unsigned input_players_connected(void) { return 1; }
int input_poll_player(int player, uint64_t *b, int32_t *lx, int32_t *ly, int32_t *rx, int32_t *ry) {
    if (player != 0) { *b = 0; *lx = *ly = *rx = *ry = 0; return 0; }
    input_poll(b, lx, ly, rx, ry);
    return 1;
}
int input_pad_read(uint64_t *b, int32_t *lx, int32_t *ly) {
    int32_t a[4]; uint8_t down[PAD_COUNT];
    pthread_mutex_lock(&lock);
    sample(b, a, down);
    // Host menu navigation follows the physical PS5 buttons regardless of
    // the guest's Switch layout or custom bindings. Cross confirms, Circle
    // backs out; the guest can still use Cross=B and Circle=A.
    *b = (uint64_t)down[PAD_SOUTH] << B_A | (uint64_t)down[PAD_EAST] << B_B |
         (uint64_t)down[PAD_NORTH] << B_X | (uint64_t)down[PAD_WEST] << B_Y |
         (uint64_t)down[PAD_L] << B_L | (uint64_t)down[PAD_R] << B_R |
         (uint64_t)down[PAD_ZL] << B_ZL | (uint64_t)down[PAD_ZR] << B_ZR |
         (uint64_t)down[PAD_DPAD_LEFT] << B_LEFT | (uint64_t)down[PAD_DPAD_UP] << B_UP |
         (uint64_t)down[PAD_DPAD_RIGHT] << B_RIGHT | (uint64_t)down[PAD_DPAD_DOWN] << B_DOWN;
    int yes = connected;
    pthread_mutex_unlock(&lock);
    *lx = a[0]; *ly = a[1];
    return yes;
}
int input_pad_kind(void) {
    pthread_mutex_lock(&lock); int kind = connected ? PAD_KIND_PLAYSTATION : PAD_KIND_NONE;
    pthread_mutex_unlock(&lock); return kind;
}
int input_detect_pad_kind(void) {
    pthread_mutex_lock(&lock); update(); int kind = connected ? PAD_KIND_PLAYSTATION : PAD_KIND_NONE;
    pthread_mutex_unlock(&lock); return kind;
}
// The currently installed PlayStation prompt mod depicts Cross as guest A.
// Keep the game's original Switch glyphs with the original Switch positions
// until a matching PlayStation glyph set is available.
int input_prompts_auto(void) { return PROMPTS_NINTENDO; }
int input_prompts_auto_live(void) { return PROMPTS_NINTENDO; }
int input_pad_layout(void) {
    pthread_mutex_lock(&lock); int value = connected ? layout : -1;
    pthread_mutex_unlock(&lock); return value;
}
int input_forced_layout(void) {
    // Leave the guest layout selectable; the automatic PS5 choice above uses
    // the original Switch button positions.
    return -1;
}
int input_pad_label(int pad) {
    static const int labels[] = {PAD_LABEL_CROSS, PAD_LABEL_CIRCLE, PAD_LABEL_SQUARE, PAD_LABEL_TRIANGLE};
    return pad >= PAD_SOUTH && pad <= PAD_NORTH ? labels[pad - PAD_SOUTH] : PAD_LABEL_NONE;
}
int input_pad_stick_percent(double pct[2]) {
    pthread_mutex_lock(&lock); update(); int yes = connected;
    pct[0] = yes ? input_stick_percent(axis(current.lx, 0), axis(current.ly, 1)) : 0;
    pct[1] = yes ? input_stick_percent(axis(current.rx, 0), axis(current.ry, 1)) : 0;
    pthread_mutex_unlock(&lock); return yes;
}
void input_map_snapshot(InputMap *out) {
    pthread_mutex_lock(&lock); *out = input_map; pthread_mutex_unlock(&lock);
}
int input_capture(int reset, int *id) {
    pthread_mutex_lock(&lock); update(); uint8_t down[PAD_COUNT]; physical(down);
    int result = INPUT_CAPTURE_NONE;
    for (int i = 1; i < PAD_COUNT; i++) {
        if (!reset && down[i] && !capture_down[i] && result == INPUT_CAPTURE_NONE) {
            *id = i; result = INPUT_CAPTURE_PAD;
        }
        capture_down[i] = down[i];
    }
    pthread_mutex_unlock(&lock); return result;
}
uint32_t input_key_char(int key) { (void)key; return 0; }
int input_flight_key(void) { return 0; }
void input_cursor_suspend(int on) { (void)on; }
int input_cursor_released(void) { return 1; }
uint16_t rumble_motor(float a, float curve, float strength) {
    if (!(a > 0) || !(strength > 0)) return 0;
    float v = powf(a > 1 ? 1 : a, curve) * strength * 65535.0f + 0.5f;
    return v >= 65535.0f ? 65535 : (uint16_t)v;
}
int input_rumble_triggers_enabled(void) { return 0; }
int input_rumble(uint16_t low, uint16_t high, uint32_t ms) {
    pthread_mutex_lock(&lock); update(); int result = 0;
    if (handle >= 0 && connected) {
        PadVibration v = {(uint8_t)(low >> 8), (uint8_t)(high >> 8)};
        result = scePadSetVibration(handle, &v) == 0;
        rumble_until = result && ms ? plat_now_ns() + (uint64_t)ms * 1000000u : 0;
    }
    pthread_mutex_unlock(&lock); return result;
}
int input_rumble_player(int player, uint16_t low, uint16_t high, uint32_t ms) {
    return player == 0 ? input_rumble(low, high, ms) : 0;
}
void input_motion_axes(const float a[3], const float g[3], double acc[3], double gyro[3]) {
    // scePad's accelerometer is already in G; axes here follow the Switch frame.
    acc[0] = -a[0]; acc[1] = a[2]; acc[2] = -a[1];
    gyro[0] = g[0]; gyro[1] = -g[2]; gyro[2] = g[1];
}
int input_motion_enabled(void) { return 0; } // Sensor sampling thread is pending.
void input_motion_start(void) {}
#endif
