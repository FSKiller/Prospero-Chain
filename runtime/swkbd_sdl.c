// Text entry for the PS5 overlay and the SDL fallback (swkbd.h).
#include <string.h>
#include <wchar.h>

#include "cfg.h"
#include "host.h"
#include "swkbd.h"

#ifdef __PROSPERO__
#include "platform/platform.h"

// libSceImeDialog's native title ABI, following the PS5 SDL backend. The
// dialog owns the screen and controller while the guest ShowKeyboard waits.
typedef struct {
    int32_t user_id, type;
    uint64_t supported_languages;
    int32_t enter_label, input_method;
    void *filter;
    uint32_t option, max_text_length;
    wchar_t *text;
    float x, y;
    int32_t horizontal, vertical;
    const wchar_t *placeholder, *title;
    uint8_t reserved[16];
} Ps5ImeParam;
typedef struct { int32_t outcome; uint8_t reserved[12]; } Ps5ImeResult;
_Static_assert(sizeof(Ps5ImeParam) == 96 && sizeof(Ps5ImeResult) == 16,
               "PS5 IME dialog ABI");
_Static_assert(sizeof(wchar_t) == 2, "PS5 IME text ABI");
int32_t sceUserServiceGetForegroundUser(int32_t *user_id);
int32_t sceSysmoduleLoadModule(uint16_t module_id);
int32_t sceCommonDialogInitialize(void);
int32_t sceImeDialogInit(const Ps5ImeParam *param, void *extra);
int32_t sceImeDialogGetStatus(void);
int32_t sceImeDialogGetResult(Ps5ImeResult *result);
int32_t sceImeDialogTerm(void);

static size_t utf16_to_wide(const uint16_t *src, wchar_t *dst, size_t cap) {
    size_t n = 0;
    while (src[n] && n + 1 < cap) dst[n] = (wchar_t)src[n], n++;
    dst[n] = 0;
    return n;
}

static size_t wide_to_utf16(const wchar_t *src, uint16_t *dst, size_t cap) {
    size_t n = 0;
    while (src[n] && n < cap) dst[n] = (uint16_t)src[n], n++;
    return n;
}

// Keep every native IME call on one host thread. A system dialog can suspend
// frame presentation, so neither opening nor polling may depend on a frame.
static PlatMutex native_lock = PLAT_MUTEX_INIT;
static PlatCond native_done = PLAT_COND_INIT;
static SwkbdRequest native_request;
static Ps5ImeParam native_param;
static wchar_t native_title[0x101], native_value[KB_LIMIT + 1];
static int native_state; // idle, running, finished
static int native_accepted;
static int native_services_ready;

static void ps5_ime_worker(void *unused) {
    (void)unused;
    int accepted = 0;
    int32_t rc;
    if (!native_services_ready) {
        rc = sceSysmoduleLoadModule(0x0096);
        rt_log("swkbd: keyboard sysmodule load returned %#x", (unsigned)rc);
        if (rc < 0) goto done;
        rc = sceCommonDialogInitialize();
        rt_log("swkbd: common dialog initialize returned %#x", (unsigned)rc);
        if (rc < 0 && (uint32_t)rc != 0x80b80002u && (uint32_t)rc != 0x80b80004u) goto done;
        native_services_ready = 1;
    }
    int32_t user = -1;
    rc = sceUserServiceGetForegroundUser(&user);
    rt_log("swkbd: native worker user lookup (%#x, user %d)", (unsigned)rc, user);
    if (rc || user < 0) goto done;
    utf16_to_wide(native_request.prompt, native_title, sizeof native_title / sizeof *native_title);
    if (!native_title[0]) utf16_to_wide((const uint16_t[]){'E','n','t','e','r',' ','a',' ','n','a','m','e',0},
                                        native_title, sizeof native_title / sizeof *native_title);
    utf16_to_wide(native_request.initial, native_value, sizeof native_value / sizeof *native_value);
    native_param = (Ps5ImeParam){0};
    native_param.user_id = user;
    native_param.type = native_request.numeric ? 4 : 0;
    native_param.max_text_length = (uint32_t)native_request.max_len;
    native_param.text = native_value;
    native_param.title = native_title;
    rt_log("swkbd: native worker IME init (user %d, max %u)", user, native_param.max_text_length);
    rc = sceImeDialogInit(&native_param, NULL);
    rt_log("swkbd: native IME init returned %#x", (unsigned)rc);
    if (rc) goto done;
    uint64_t deadline = plat_now_ns() + 300000000000ull;
    int32_t status = -1, previous = -1;
    do {
        plat_sleep_ms(10);
        status = sceImeDialogGetStatus();
        if (status != previous) rt_log("swkbd: native IME status %d", status), previous = status;
    } while ((status == 0 || status == 1) && plat_now_ns() < deadline);
    Ps5ImeResult result = {0};
    rc = status == 2 ? sceImeDialogGetResult(&result) : -1;
    rt_log("swkbd: native IME finished (status %d, result %#x, outcome %d)",
           status, (unsigned)rc, result.outcome);
    accepted = status == 2 && !rc && result.outcome == 0;
    if (accepted) rt_log("swkbd: native IME accepted %zu units", wcslen(native_value));
    rc = sceImeDialogTerm();
    rt_log("swkbd: native IME term returned %#x", (unsigned)rc);
done:
    plat_mutex_lock(&native_lock);
    native_accepted = accepted;
    native_state = 2;
    plat_cond_broadcast(&native_done);
    plat_mutex_unlock(&native_lock);
}

static int ps5_ime_run(const SwkbdRequest *req, uint16_t *out, size_t cap, size_t *n) {
    plat_mutex_lock(&native_lock);
    while (native_state) plat_cond_wait(&native_done, &native_lock);
    native_request = *req;
    native_accepted = 0;
    native_state = 1;
    plat_mutex_unlock(&native_lock);
    if (!plat_thread_spawn(ps5_ime_worker, NULL, "PS5 IME", 0)) {
        rt_log("swkbd: cannot start native IME worker");
        plat_mutex_lock(&native_lock);
        native_state = 0;
        plat_cond_broadcast(&native_done);
        plat_mutex_unlock(&native_lock);
        *n = 0;
        return 0;
    }
    plat_mutex_lock(&native_lock);
    while (native_state == 1) plat_cond_wait(&native_done, &native_lock);
    int accepted = native_accepted;
    *n = accepted ? wide_to_utf16(native_value, out, cap) : 0;
    native_state = 0;
    plat_cond_broadcast(&native_done);
    plat_mutex_unlock(&native_lock);
    return accepted;
}

static PlatMutex text_lock = PLAT_MUTEX_INIT;
static PlatCond text_done = PLAT_COND_INIT;
static SwkbdRequest text_req;
static uint16_t text_units[KB_LIMIT + 1];
static size_t text_len;
static int text_active, text_accept;

int swkbd_overlay_snapshot(SwkbdOverlay *out) {
    plat_mutex_lock(&text_lock);
    int active = text_active;
    if (active && out) {
        size_t p = 0;
        while (p < 0x100 && text_req.prompt[p]) p++;
        swkbd_utf16_to_utf8(text_req.prompt, p, out->prompt, sizeof out->prompt);
        swkbd_utf16_to_utf8(text_units, text_len, out->text, sizeof out->text);
        out->min_len = text_req.min_len;
        out->max_len = text_req.max_len;
        out->password = text_req.password;
        out->numeric = text_req.numeric;
    }
    plat_mutex_unlock(&text_lock);
    return active;
}

void swkbd_overlay_insert(uint16_t c) {
    plat_mutex_lock(&text_lock);
    if (text_active && text_len < KB_LIMIT && (int)text_len < text_req.max_len &&
        swkbd_allowed(c, text_req.disabled, text_req.numeric)) {
        text_units[text_len++] = c;
        text_units[text_len] = 0;
    }
    plat_mutex_unlock(&text_lock);
}

void swkbd_overlay_backspace(void) {
    plat_mutex_lock(&text_lock);
    if (text_active && text_len) {
        text_len--;
        if (text_len && text_units[text_len] >= 0xdc00 && text_units[text_len] <= 0xdfff &&
            text_units[text_len - 1] >= 0xd800 && text_units[text_len - 1] <= 0xdbff) text_len--;
        text_units[text_len] = 0;
    }
    plat_mutex_unlock(&text_lock);
}

void swkbd_overlay_finish(int accept) {
    plat_mutex_lock(&text_lock);
    if (text_active && (!accept || (int)text_len >= text_req.min_len)) {
        text_accept = accept;
        text_active = 0;
        plat_cond_signal(&text_done);
    }
    plat_mutex_unlock(&text_lock);
}

int text_entry_run(const SwkbdRequest *req, uint16_t *out, size_t cap, size_t *n) {
    return ps5_ime_run(req, out, cap, n);
}

#else

int text_entry_run(const SwkbdRequest *req, uint16_t *out, size_t cap, size_t *n) {
    const char *test = cfg_get("AC_SWKBD_TEST");
    if (test && !strcmp(test, "cancel")) { *n = 0; return 0; }
    size_t k = 0;
    while (k < cap && req->initial[k]) k++;
    memcpy(out, req->initial, k * 2);
    *n = k;
    rt_log("swkbd: no text entry window on this host yet: the %s name is taken", req->game_initial ? "game's" : "default");
    return k > 0;
}
#endif
