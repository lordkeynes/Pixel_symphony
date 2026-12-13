/* Pixel Symphony: the parts of the face that do not touch the Pebble SDK.
 *
 * schedule.c decides which piece plays which hour; render.c draws the hall
 * into an 8-bit frame buffer. Both also build on a desktop (tests/host.c), so
 * the watch's pixels can be checked against the mock-up's. */
#pragma once
#include <stdint.h>
#include <stdbool.h>
#include "tables.h"

#define SCR_W 200
#define SCR_H 228

/* The hour: music :00-:49, the interval :50-:57, tuning :58-:59. */
#define MUSIC_MIN 50
#define TUNE_MIN 58
#define FAREWELL_HOUR 23

typedef struct {
    char label[PIECE_MAX_LABEL];
    uint8_t min, bpm;
    uint32_t f;                 /* MF('s') strings ... and MF_TRIPLE */
} Movement;

enum { SIZE_BAR = 0, SIZE_CLA, SIZE_ROM, SIZE_LATE };
enum { PA_LEAD = 1, PA_CHAMBER = 2, PA_CONCERT = 4, PA_NUMBERED = 8 };
enum { SOL_NONE = 0, SOL_PNO, SOL_VN, SOL_VC };
enum { CH_MIXED = 0, CH_MEN, CH_WOMEN };
enum { V_SOP = 0, V_ALT, V_TEN, V_BAR, V_BASS };

typedef struct {
    int id;
    uint8_t size, attrs, soloist, choir, nvoice, voice[3];
    uint32_t band;              /* 1 << K_x for each section on stage */
    uint32_t all;               /* every movement's flags, or'd */
    uint8_t dur, nm;
    char name[3][PIECE_MAX_NAME];   /* the panel's candidates, longest first */
    Movement m[PIECE_MAX_MV];
} Piece;

/* Supplied by the platform: the watch reads the resource, the desktop check a file. */
bool piece_load(int id, Piece *out);
bool piece_parse(const uint8_t *rec, int len, int id, Piece *out);

typedef struct { int y, mo, d; } Date;     /* mo 1..12 */

enum { WHY_SEASON = 0, WHY_OTHER, WHY_HOLIDAY, WHY_ANNIV, WHY_CLOSER };

typedef struct {
    int32_t day;                /* days since 1970-01-01 */
    int8_t season_pref;         /* the settings it was planned under */
    bool holidays;
    int16_t piece[24];
    uint8_t why[24];
    uint16_t year[24];          /* premiere year, for WHY_ANNIV */
    uint8_t season, hol;
    bool hol_day, hol_eve;
} Plan;

int32_t days_from_civil(int y, int m, int d);
int weekday(int32_t days);              /* 0 = Sunday */
Date date_add(Date d, int n);
int auto_season(int mo);
void holiday_at(Date d, int *id, bool *day, bool *eve, bool *concert);
/* season_pref: -1 follows the calendar. */
const Plan *plan_for(Date d, int season_pref, bool holidays);
void sun_fallback(Date d, double *sr, double *ss);

enum { PH_DAY = 0, PH_DUSK, PH_NIGHT };
enum { T_PIECE = 0, T_INTERVAL, T_TUNING };

typedef struct {
    /* the clock */
    Date date;
    double m;                   /* minute of the day, with seconds */
    int h;
    double mm;
    /* the day */
    int season, hol, phase;
    bool lights;
    double sr, ss;
    /* the hour */
    int type, why;
    bool playing;
    Piece *p;
    double f, el;
    int mvk;
    const Movement *mv;
    double mvf;
    uint32_t flags;
    int count;
    double beats, t;
    /* the chrome, already formatted by the platform */
    bool show_battery, show_weather, show_sun, host_clock;
    int battery;
    char date_str[16], temp_str[12], sr_str[8], ss_str[8], clock_str[8];
} Scene;

/* Fills everything from `date` and `m`, using `piece` as the storage for the piece. */
void scene_compute(Scene *S, Date date, double m, int season_pref, bool holidays,
                   bool have_sun, int sr_min, int ss_min, Piece *piece);
/* Poses: still (once a minute) or animated, from a clock in milliseconds. */
void scene_pose(Scene *S, bool animate, double now_ms);

void render(uint8_t *fb, int stride, const Scene *S);
