/**
 * Pixel Symphony — a concert hall, with a symphony every hour.
 *
 * Looking from the back of the stalls: the arched window and the organ
 * behind the clock, the orchestra on its risers, the conductor, and three
 * rows of audience. An hour is one piece, compressed: the music runs
 * :00–:49, then the interval (:50–:57) and tuning (:58–:59) count down to
 * whatever plays at the top of the next hour.
 *
 * The programme follows the seasons — a season's deck two hours in three,
 * the rest of the repertoire in the third — with holiday concerts, Haydn's
 * "Farewell" at 23:00, and on a premiere's anniversary that piece at the
 * hour it was first played. The players on stage are the ones the score
 * calls for: strings alone, winds alone, a choir, a soloist.
 *
 * Ported from mockups/index.html, which is the source of truth. The
 * repertoire, decks, holidays, premieres and font are GENERATED into
 * src/c/tables.h and resources/data/repertoire.bin by tools/gen_tables.js.
 * scene.h / schedule.c / render.c touch no Pebble API and also build on a
 * desktop: tests/compare.js checks the watch's pixels against the mock-up's
 * and tests/compare_plan.js its schedule, hour by hour.
 *
 * Battery: one redraw a minute, except during the interval and tuning,
 * where it ticks every second so the countdown counts (a Clay toggle), and
 * for a few seconds after a flick of the wrist, when the orchestra plays
 * (also a toggle).
 */

#include <pebble.h>
#include <string.h>
#include "scene.h"

#if !defined(PBL_PLATFORM_EMERY)
#error "Pixel Symphony is emery-only: the hall is laid out on 200x228."
#endif

#define CLOCK_FONT    FONT_KEY_LECO_42_NUMBERS
#define CLOCK_RECT_Y  8
#define CLOCK_RECT_H  48

#define ANIM_MS       8000      /* how long the orchestra plays after a flick */
#define ANIM_FRAME_MS 100

static Window *s_main_window;
static Layer *s_canvas_layer;

static int s_battery_level = 100;
static int s_temperature = 0;
static char s_conditions[16] = "--";
static bool s_have_weather = false;
static char s_sunrise_str[6] = "";
static char s_sunset_str[6] = "";
static int s_sunrise_min = -1;
static int s_sunset_min = -1;

#define PKEY_TEMP_UNIT     1
#define PKEY_TIME_FORMAT   2
#define PKEY_SHOW_BATTERY  3
#define PKEY_SHOW_SUNTIMES 4
#define PKEY_SHOW_WEATHER  5
#define PKEY_COUNT_SECONDS 7
#define PKEY_SEASON        8
#define PKEY_HOLIDAYS      9
#define PKEY_TEMPERATURE   10
#define PKEY_CONDITIONS    11
#define PKEY_ANIMATE       12
#define PKEY_HAVE_WEATHER  13
#define PKEY_SUNRISE       14
#define PKEY_SUNSET        15

static int s_temp_unit = 1;
static int s_time_format = 0;
static bool s_show_battery = true;
static bool s_show_suntimes = true;
static bool s_show_weather = true;
static bool s_count_seconds = true;
static int s_season = 0;            /* 0 follows the calendar, 1..4 winter..autumn */
static bool s_holidays = true;
static bool s_animate = true;

static bool s_second_ticks = false;
static AppTimer *s_anim_timer = NULL;
static int64_t s_anim_until = 0;

static Piece s_piece;
static Scene s_scene;

static void tick_handler(struct tm *tick_time, TimeUnits units_changed);

/* ======================================================== SETTINGS ==== */

static void load_settings(void) {
    if (persist_exists(PKEY_TEMP_UNIT))     s_temp_unit = persist_read_int(PKEY_TEMP_UNIT);
    if (persist_exists(PKEY_TIME_FORMAT))   s_time_format = persist_read_int(PKEY_TIME_FORMAT);
    if (persist_exists(PKEY_SHOW_BATTERY))  s_show_battery = persist_read_bool(PKEY_SHOW_BATTERY);
    if (persist_exists(PKEY_SHOW_SUNTIMES)) s_show_suntimes = persist_read_bool(PKEY_SHOW_SUNTIMES);
    if (persist_exists(PKEY_SHOW_WEATHER))  s_show_weather = persist_read_bool(PKEY_SHOW_WEATHER);
    if (persist_exists(PKEY_COUNT_SECONDS)) s_count_seconds = persist_read_bool(PKEY_COUNT_SECONDS);
    if (persist_exists(PKEY_SEASON))        s_season = persist_read_int(PKEY_SEASON);
    if (persist_exists(PKEY_HOLIDAYS))      s_holidays = persist_read_bool(PKEY_HOLIDAYS);
    if (persist_exists(PKEY_ANIMATE))       s_animate = persist_read_bool(PKEY_ANIMATE);
    if (s_season < 0 || s_season > 4) s_season = 0;
}

static void save_settings(void) {
    persist_write_int(PKEY_TEMP_UNIT, s_temp_unit);
    persist_write_int(PKEY_TIME_FORMAT, s_time_format);
    persist_write_bool(PKEY_SHOW_BATTERY, s_show_battery);
    persist_write_bool(PKEY_SHOW_SUNTIMES, s_show_suntimes);
    persist_write_bool(PKEY_SHOW_WEATHER, s_show_weather);
    persist_write_bool(PKEY_COUNT_SECONDS, s_count_seconds);
    persist_write_int(PKEY_SEASON, s_season);
    persist_write_bool(PKEY_HOLIDAYS, s_holidays);
    persist_write_bool(PKEY_ANIMATE, s_animate);
}

static int parse_hhmm_to_minutes(const char *s) {
    int h = 0, m = 0;
    const char *colon = strchr(s, ':');
    if (!colon || colon == s) return -1;
    for (const char *p = s; p < colon; p++) {
        if (*p < '0' || *p > '9') return -1;
        h = h * 10 + (*p - '0');
    }
    bool got_min = false;
    for (const char *p = colon + 1; *p; p++) {
        if (*p < '0' || *p > '9') break;
        m = m * 10 + (*p - '0');
        got_min = true;
    }
    if (!got_min || h > 23 || m > 59) return -1;
    return h * 60 + m;
}

static bool use_24h_clock(void) {
    if (s_time_format == 2) return true;
    if (s_time_format == 1) return false;
    return clock_is_24h_style();
}

static void format_clock_time(int minutes, char *out, size_t n) {
    int h = (minutes / 60) % 24, m = minutes % 60;
    if (use_24h_clock()) {
        snprintf(out, n, "%02d:%02d", h, m);
    } else {
        int h12 = h % 12;
        if (h12 == 0) h12 = 12;
        snprintf(out, n, "%d:%02d", h12, m);
    }
}

static void save_weather(void) {
    persist_write_int(PKEY_TEMPERATURE, s_temperature);
    persist_write_string(PKEY_CONDITIONS, s_conditions);
    persist_write_bool(PKEY_HAVE_WEATHER, s_have_weather);
    persist_write_string(PKEY_SUNRISE, s_sunrise_str);
    persist_write_string(PKEY_SUNSET, s_sunset_str);
}

static void load_weather(void) {
    if (persist_exists(PKEY_TEMPERATURE))  s_temperature = persist_read_int(PKEY_TEMPERATURE);
    if (persist_exists(PKEY_HAVE_WEATHER)) s_have_weather = persist_read_bool(PKEY_HAVE_WEATHER);
    if (persist_exists(PKEY_CONDITIONS))
        persist_read_string(PKEY_CONDITIONS, s_conditions, sizeof(s_conditions));
    if (persist_exists(PKEY_SUNRISE)) {
        persist_read_string(PKEY_SUNRISE, s_sunrise_str, sizeof(s_sunrise_str));
        s_sunrise_min = parse_hhmm_to_minutes(s_sunrise_str);
    }
    if (persist_exists(PKEY_SUNSET)) {
        persist_read_string(PKEY_SUNSET, s_sunset_str, sizeof(s_sunset_str));
        s_sunset_min = parse_hhmm_to_minutes(s_sunset_str);
    }
}

/* ====================================================== REPERTOIRE ==== */

/* One record at a time from the resource: 329 pieces are 41 KB, a piece is at most a few hundred bytes. */
bool piece_load(int id, Piece *out) {
    static uint8_t rec[PIECE_MAX_RECORD];
    if (id < 0 || id >= N_PIECES) return false;
    ResHandle h = resource_get_handle(RESOURCE_ID_REPERTOIRE);
    uint8_t ix[8];
    if (resource_load_byte_range(h, 2 + 4 * id, ix, 8) != 8) return false;
    const uint32_t a = ix[0] | ix[1] << 8 | ix[2] << 16 | (uint32_t)ix[3] << 24;
    const uint32_t b = ix[4] | ix[5] << 8 | ix[6] << 16 | (uint32_t)ix[7] << 24;
    if (b <= a || b - a > sizeof rec) return false;
    const int n = (int)resource_load_byte_range(h, a, rec, b - a);
    return piece_parse(rec, n, id, out);
}

/* ========================================================== CHROME ==== */

static void draw_label_outlined(GContext *ctx, const char *text, GFont font,
                                GRect rect, GTextAlignment align, GColor color, int r) {
    graphics_context_set_text_color(ctx, GColorBlack);
    for (int dy = -r; dy <= r; dy++) {
        for (int dx = -r; dx <= r; dx++) {
            if ((dx == 0 && dy == 0) || (dx * dx + dy * dy) > r * r) continue;
            GRect o = rect;
            o.origin.x += dx;
            o.origin.y += dy;
            graphics_draw_text(ctx, text, font, o, GTextOverflowModeTrailingEllipsis, align, NULL);
        }
    }
    graphics_context_set_text_color(ctx, color);
    graphics_draw_text(ctx, text, font, rect, GTextOverflowModeTrailingEllipsis, align, NULL);
}

static void fill_chrome(Scene *S, const struct tm *t) {
    static const char *const DAY[7] = {"SUN", "MON", "TUE", "WED", "THU", "FRI", "SAT"};
    static const char *const MON[12] = {"JAN", "FEB", "MAR", "APR", "MAY", "JUN",
                                        "JUL", "AUG", "SEP", "OCT", "NOV", "DEC"};
    snprintf(S->date_str, sizeof S->date_str, "%s %d %s", DAY[t->tm_wday % 7], t->tm_mday, MON[t->tm_mon % 12]);
    S->show_battery = s_show_battery;
    S->battery = s_battery_level;
    S->show_weather = s_show_weather;
    /* '^' is the degree ring in the 3x5 font */
    if (s_have_weather) snprintf(S->temp_str, sizeof S->temp_str, "%d^%c", s_temperature, s_temp_unit ? 'F' : 'C');
    else snprintf(S->temp_str, sizeof S->temp_str, "--^%c", s_temp_unit ? 'F' : 'C');
    S->show_sun = s_show_suntimes;
    const int sr = (int)S->sr, ss = (int)S->ss;
    format_clock_time(((sr % 1440) + 1440) % 1440, S->sr_str, sizeof S->sr_str);
    format_clock_time(((ss % 1440) + 1440) % 1440, S->ss_str, sizeof S->ss_str);
    S->host_clock = false;
}

/* =========================================================== CANVAS ==== */

static int64_t now_ms(void) {
    time_t s;
    uint16_t ms;
    time_ms(&s, &ms);
    return (int64_t)s * 1000 + ms;
}

static void canvas_update_proc(Layer *layer, GContext *ctx) {
    time_t now = time(NULL);
    struct tm *t = localtime(&now);
    if (!t) return;
    const Date d = {t->tm_year + 1900, t->tm_mon + 1, t->tm_mday};
    const double m = t->tm_hour * 60 + t->tm_min + t->tm_sec / 60.0;
    const bool have_sun = s_sunrise_min >= 0 && s_sunset_min > s_sunrise_min;
    Scene *S = &s_scene;
    scene_compute(S, d, m, s_season - 1, s_holidays, have_sun, s_sunrise_min, s_sunset_min, &s_piece);
    const int64_t ms = now_ms();
    const bool animating = s_animate && ms < s_anim_until;
    /* Animated, the clock is milliseconds into the local day, so the beat runs on smoothly. */
    scene_pose(S, animating, (double)((t->tm_hour * 3600 + t->tm_min * 60 + t->tm_sec) * 1000LL + ms % 1000));
    fill_chrome(S, t);

    GBitmap *fb = graphics_capture_frame_buffer(ctx);
    if (fb) {
        render(gbitmap_get_data(fb), gbitmap_get_bytes_per_row(fb), S);
        graphics_release_frame_buffer(ctx, fb);
    }

    /* The clock keeps the family's LECO with its outline, over the window. */
    static char time_buf[8];
    format_clock_time(t->tm_hour * 60 + t->tm_min, time_buf, sizeof(time_buf));
    draw_label_outlined(ctx, time_buf, fonts_get_system_font(CLOCK_FONT),
                        GRect(0, CLOCK_RECT_Y, SCR_W, CLOCK_RECT_H), GTextAlignmentCenter, GColorWhite, 2);
}

/* ============================================================ TICKS ==== */

/* Second ticks only from :50 — the interval and tuning — so the countdown counts. */
static void apply_tick_rate(int minute) {
    bool want = s_count_seconds && (minute >= MUSIC_MIN);
    if (want == s_second_ticks) return;
    s_second_ticks = want;
    tick_timer_service_unsubscribe();
    tick_timer_service_subscribe(want ? SECOND_UNIT : MINUTE_UNIT, tick_handler);
}

static void tick_handler(struct tm *tick_time, TimeUnits units_changed) {
    if (tick_time->tm_min % 30 == 0 && tick_time->tm_sec == 0) {
        DictionaryIterator *iter;
        if (app_message_outbox_begin(&iter) == APP_MSG_OK) {
            dict_write_uint8(iter, MESSAGE_KEY_REQUEST_WEATHER, 1);
            app_message_outbox_send();
        }
    }
    apply_tick_rate(tick_time->tm_min);
    if (s_canvas_layer && !s_anim_timer) layer_mark_dirty(s_canvas_layer);
}

static void anim_frame(void *data) {
    s_anim_timer = NULL;
    if (s_canvas_layer) layer_mark_dirty(s_canvas_layer);
    if (s_animate && now_ms() < s_anim_until)
        s_anim_timer = app_timer_register(ANIM_FRAME_MS, anim_frame, NULL);
}

/* A flick of the wrist: the orchestra plays for a few seconds. */
static void tap_handler(AccelAxisType axis, int32_t direction) {
    if (!s_animate) return;
    s_anim_until = now_ms() + ANIM_MS;
    if (!s_anim_timer) s_anim_timer = app_timer_register(ANIM_FRAME_MS, anim_frame, NULL);
}

/* ======================================================= APPMESSAGE ==== */

static bool read_setting_int(DictionaryIterator *it, uint32_t key, int *out, int lo, int hi) {
    Tuple *t = dict_find(it, key);
    if (!t) return false;
    int v;
    if (t->type == TUPLE_CSTRING) {
        const char *s = t->value->cstring;
        v = (s && *s) ? (*s - '0') : lo;
    } else {
        v = (int)t->value->int32;
    }
    if (v < lo || v > hi) v = lo;
    *out = v;
    return true;
}

static bool read_setting_bool(DictionaryIterator *it, uint32_t key, bool *out) {
    int v = 0;
    if (!read_setting_int(it, key, &v, 0, 1)) return false;
    *out = (v != 0);
    return true;
}

static void inbox_received_callback(DictionaryIterator *iterator, void *context) {
    Tuple *temp_tuple = dict_find(iterator, MESSAGE_KEY_TEMPERATURE);
    Tuple *cond_tuple = dict_find(iterator, MESSAGE_KEY_CONDITIONS);
    Tuple *sunrise_tuple = dict_find(iterator, MESSAGE_KEY_SUNRISE);
    Tuple *sunset_tuple = dict_find(iterator, MESSAGE_KEY_SUNSET);

    if (temp_tuple) s_temperature = (int)temp_tuple->value->int32;
    if (cond_tuple) {
        strncpy(s_conditions, cond_tuple->value->cstring, sizeof(s_conditions) - 1);
        s_conditions[sizeof(s_conditions) - 1] = '\0';
    }
    if (temp_tuple || cond_tuple) s_have_weather = true;
    if (sunrise_tuple) {
        strncpy(s_sunrise_str, sunrise_tuple->value->cstring, sizeof(s_sunrise_str) - 1);
        s_sunrise_str[sizeof(s_sunrise_str) - 1] = '\0';
        s_sunrise_min = parse_hhmm_to_minutes(s_sunrise_str);
    }
    if (sunset_tuple) {
        strncpy(s_sunset_str, sunset_tuple->value->cstring, sizeof(s_sunset_str) - 1);
        s_sunset_str[sizeof(s_sunset_str) - 1] = '\0';
        s_sunset_min = parse_hhmm_to_minutes(s_sunset_str);
    }

    bool changed = false;
    changed |= read_setting_int(iterator, MESSAGE_KEY_TempUnit, &s_temp_unit, 0, 1);
    changed |= read_setting_int(iterator, MESSAGE_KEY_TimeFormat, &s_time_format, 0, 2);
    changed |= read_setting_bool(iterator, MESSAGE_KEY_ShowBattery, &s_show_battery);
    changed |= read_setting_bool(iterator, MESSAGE_KEY_ShowSunTimes, &s_show_suntimes);
    changed |= read_setting_bool(iterator, MESSAGE_KEY_ShowWeather, &s_show_weather);
    changed |= read_setting_bool(iterator, MESSAGE_KEY_CountSeconds, &s_count_seconds);
    changed |= read_setting_int(iterator, MESSAGE_KEY_Season, &s_season, 0, 4);
    changed |= read_setting_bool(iterator, MESSAGE_KEY_Holidays, &s_holidays);
    changed |= read_setting_bool(iterator, MESSAGE_KEY_AnimateOnTap, &s_animate);
    if (changed) {
        save_settings();
        time_t now = time(NULL);
        struct tm *t = localtime(&now);
        if (t) apply_tick_rate(t->tm_min);
    }
    if (temp_tuple || cond_tuple || sunrise_tuple || sunset_tuple) save_weather();
    if (s_canvas_layer) layer_mark_dirty(s_canvas_layer);
}

static void inbox_dropped_callback(AppMessageResult reason, void *context) {
    APP_LOG(APP_LOG_LEVEL_ERROR, "Message dropped: %d", reason);
}

static void outbox_failed_callback(DictionaryIterator *iterator, AppMessageResult reason, void *context) {
    APP_LOG(APP_LOG_LEVEL_ERROR, "Outbox send failed: %d", reason);
}

static void outbox_sent_callback(DictionaryIterator *iterator, void *context) {}

/* ======================================================= LIFECYCLE ==== */

static void battery_callback(BatteryChargeState state) {
    s_battery_level = state.charge_percent;
    if (s_canvas_layer) layer_mark_dirty(s_canvas_layer);
}

static void main_window_load(Window *window) {
    Layer *window_layer = window_get_root_layer(window);
    s_canvas_layer = layer_create(layer_get_bounds(window_layer));
    layer_set_update_proc(s_canvas_layer, canvas_update_proc);
    layer_add_child(window_layer, s_canvas_layer);
}

static void main_window_unload(Window *window) {
    layer_destroy(s_canvas_layer);
    s_canvas_layer = NULL;
}

static void init(void) {
    load_settings();
    load_weather();
    s_piece.id = -1;

    s_main_window = window_create();
    window_set_background_color(s_main_window, GColorBlack);
    window_set_window_handlers(s_main_window, (WindowHandlers) {
        .load = main_window_load,
        .unload = main_window_unload,
    });
    window_stack_push(s_main_window, true);

    tick_timer_service_subscribe(MINUTE_UNIT, tick_handler);
    s_second_ticks = false;
    {
        time_t now = time(NULL);
        struct tm *t = localtime(&now);
        if (t) apply_tick_rate(t->tm_min);
    }
    battery_state_service_subscribe(battery_callback);
    battery_callback(battery_state_service_peek());
    accel_tap_service_subscribe(tap_handler);

    app_message_register_inbox_received(inbox_received_callback);
    app_message_register_inbox_dropped(inbox_dropped_callback);
    app_message_register_outbox_failed(outbox_failed_callback);
    app_message_register_outbox_sent(outbox_sent_callback);
    app_message_open(256, 256);
}

static void deinit(void) {
    if (s_anim_timer) app_timer_cancel(s_anim_timer);
    accel_tap_service_unsubscribe();
    tick_timer_service_unsubscribe();
    battery_state_service_unsubscribe();
    window_destroy(s_main_window);
}

int main(void) {
    init();
    app_event_loop();
    deinit();
    return 0;
}
