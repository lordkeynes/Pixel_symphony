/* Which piece plays which hour: a line-for-line port of the mock-up's plan().
 *
 * Anniversaries take their hour first, then the holiday concerts, then
 * Haydn's "Farewell" at 23:00. Every other hour is dealt from two decks that
 * run on across days: the season's list (two hours in three) and the rest of
 * the repertoire (the third). Each deck keeps one shuffled order for the year
 * and is dealt round and round, so a piece waits a whole lap before it comes
 * back. The integer maths is the mock-up's exactly (uint32, FNV-1a plus an
 * avalanche), so the watch and the mock-up agree hour for hour. */
#include "scene.h"
#include <string.h>

int32_t days_from_civil(int y, int m, int d) {
    y -= m <= 2;
    const int32_t era = (y >= 0 ? y : y - 399) / 400;
    const int32_t yoe = y - era * 400;
    const int32_t doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    const int32_t doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + doe - 719468;
}

static Date civil_from_days(int32_t z) {
    z += 719468;
    const int32_t era = (z >= 0 ? z : z - 146096) / 146097;
    const int32_t doe = z - era * 146097;
    const int32_t yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    const int32_t doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    const int32_t mp = (5 * doy + 2) / 153;
    Date r;
    r.d = doy - (153 * mp + 2) / 5 + 1;
    r.mo = mp < 10 ? mp + 3 : mp - 9;
    r.y = yoe + era * 400 + (r.mo <= 2);
    return r;
}

int weekday(int32_t days) { return (int)(((days % 7) + 11) % 7); }

Date date_add(Date d, int n) { return civil_from_days(days_from_civil(d.y, d.mo, d.d) + n); }

int auto_season(int mo) {
    int m = mo - 1;
    return (m == 11 || m <= 1) ? SEA_WINTER : m <= 4 ? SEA_SPRING : m <= 7 ? SEA_SUMMER : SEA_AUTUMN;
}

/* The family's holiday windows (Pixel Town's update_holiday), plus St. Patrick's. */
void holiday_at(Date dt, int *id, bool *day, bool *eve, bool *concert) {
    const int y = dt.y, m = dt.mo, n = dt.d;
    const int32_t t = days_from_civil(y, m, n);
    *id = HOL_NONE; *day = false; *eve = false; *concert = true;
#define HOLIDAY(i, dd) do { *id = (i); *day = (dd); return; } while (0)
    if (m == 1 && n == 1) HOLIDAY(HOL_NEWYEAR, true);
    if (m == 2 && n >= 11 && n <= 17) HOLIDAY(HOL_VALENTINES, n == 14);
    if (m == 3 && n >= 14 && n <= 17) HOLIDAY(HOL_STPAT, n == 17);
    if (m == 5) {
        int32_t mon = days_from_civil(y, 5, 31);
        while (weekday(mon) != 1) mon--;
        if (t >= mon - 2 && t <= mon) HOLIDAY(HOL_MEMORIAL, t == mon);
    }
    if (m == 7 && n <= 7) HOLIDAY(HOL_JULY4, n == 4);
    {
        int32_t lab = days_from_civil(y, 9, 1);
        while (weekday(lab) != 1) lab++;
        if (t >= lab - 2 && t <= lab) HOLIDAY(HOL_LABOR, t == lab);
    }
    if (m == 10) { *concert = n >= 24; HOLIDAY(HOL_HALLOWEEN, n == 31); }
    if (m == 11) {
        int32_t thu = days_from_civil(y, 11, 1);
        while (weekday(thu) != 4) thu++;
        const int td = civil_from_days(thu).d + 21;
        if (n >= td - 3 && n <= td + 3) HOLIDAY(HOL_THANKSGIVING, n == td);
    }
    if (m == 12) {
        if (n == 31) { *eve = true; HOLIDAY(HOL_NEWYEAR, true); }
        HOLIDAY(HOL_CHRISTMAS, n == 24 || n == 25);
    }
#undef HOLIDAY
}

/* FNV-1a plus an avalanche, as in Mission Control's hour.py: here always (salt, year, i). */
static uint32_t h32_3(uint32_t a, uint32_t b, uint32_t c) {
    uint32_t h = 2166136261u;
    h = (h ^ a) * 16777619u;
    h = (h ^ b) * 16777619u;
    h = (h ^ c) * 16777619u;
    h ^= h >> 15;
    h *= 0x2545f491u;
    h ^= h >> 13;
    return h;
}

static void shuffle(const uint16_t *in, int n, uint16_t *out, uint32_t salt, int year) {
    memcpy(out, in, n * sizeof(uint16_t));
    for (int i = n - 1; i > 0; i--) {
        const int j = (int)(h32_3(salt, (uint32_t)year, (uint32_t)i) % (uint32_t)(i + 1));
        const uint16_t t = out[i]; out[i] = out[j]; out[j] = t;
    }
}

typedef struct {
    const uint16_t *o;
    int len, start, per, k;
} Deck;

static uint8_t s_used[(N_PIECES + 7) / 8];
static inline bool used(int id) { return s_used[id >> 3] & (1 << (id & 7)); }
static inline void use(int id) { s_used[id >> 3] |= (uint8_t)(1 << (id & 7)); }

static int deal(Deck *d) {
    int id = d->o[(d->start + d->k) % d->len];
    if (used(id)) {
        for (int j = d->per; j < d->len; j++) {
            const int c = d->o[(d->start + d->k + j) % d->len];
            if (!used(c)) { id = c; break; }
        }
    }
    d->k++;
    use(id);
    return id;
}

static uint16_t s_sea_order[64], s_oth_order[300];
static Plan s_plans[2];
static int s_next_plan;

static void make_plan(Plan *pl, Date d, int season_pref, bool holidays) {
    const int y = d.y, mo = d.mo, da = d.d;
    const int s = season_pref >= 0 ? season_pref : auto_season(mo);
    pl->day = days_from_civil(y, mo, da);
    pl->season_pref = (int8_t)season_pref;
    pl->holidays = holidays;
    pl->season = (uint8_t)s;
    for (int h = 0; h < 24; h++) { pl->piece[h] = -1; pl->why[h] = 0; pl->year[h] = 0; }

    for (int i = 0; i < N_PREM; i++) {
        const Premiere *p = &PREM[i];
        if (p->month == mo && p->day == da && pl->piece[p->hour] < 0) {
            pl->piece[p->hour] = p->piece; pl->why[p->hour] = WHY_ANNIV; pl->year[p->hour] = p->year;
        }
    }
    int hol = HOL_NONE; bool hday = false, eve = false, concert = true;
    if (holidays) holiday_at(d, &hol, &hday, &eve, &concert);
    pl->hol = (uint8_t)hol; pl->hol_day = hday; pl->hol_eve = eve;
#define FILL(hr, pc) do { if (pl->piece[hr] < 0) { pl->piece[hr] = (pc); pl->why[hr] = WHY_HOLIDAY; } } while (0)
    if (hol) {
        const int c = HOL_PIECES[hol - 1][0], lead = HOL_PIECES[hol - 1][1];
        if (hol == HOL_NEWYEAR && !eve) FILL(0, PID_B9);
        if (eve) { FILL(21, c); FILL(23, c); }
        if (concert) FILL(19, c);
        if (hday && !eve) { FILL(12, c); FILL(16, c); }
        if (hday && !eve && lead >= 0) FILL(20, lead);
    }
#undef FILL
    if (pl->piece[FAREWELL_HOUR] < 0) { pl->piece[FAREWELL_HOUR] = PID_H45; pl->why[FAREWELL_HOUR] = WHY_CLOSER; }

    memset(s_used, 0, sizeof(s_used));
    for (int h = 0; h < 24; h++) if (pl->piece[h] >= 0) use(pl->piece[h]);
    shuffle(SEA_LIST[s], SEA_LEN[s], s_sea_order, SEA_SALT[s], y);
    shuffle(OTH_LIST[s], OTH_LEN[s], s_oth_order, 4242, y);
    Deck sea = { s_sea_order, SEA_LEN[s], (int)(pl->day * 16 % SEA_LEN[s]), 16, 0 };
    Deck oth = { s_oth_order, OTH_LEN[s], (int)(pl->day * 8 % OTH_LEN[s]), 8, 0 };
    for (int h = 0; h < 24; h++) {
        if (pl->piece[h] >= 0) continue;
        if (h % 3 != 2) { pl->piece[h] = deal(&sea); pl->why[h] = WHY_SEASON; }
        else            { pl->piece[h] = deal(&oth); pl->why[h] = WHY_OTHER; }
    }
}

const Plan *plan_for(Date d, int season_pref, bool holidays) {
    const int32_t day = days_from_civil(d.y, d.mo, d.d);
    for (int i = 0; i < 2; i++) {
        const Plan *p = &s_plans[i];
        if (p->day == day && p->season_pref == season_pref && p->holidays == holidays && p->piece[0] >= 0)
            return p;
    }
    Plan *p = &s_plans[s_next_plan];
    s_next_plan ^= 1;
    make_plan(p, d, season_pref, holidays);
    return p;
}

/* The mock-up's sun(): 40°N, US daylight saving. The phone's real times replace it once they arrive. */
static int nth_sun(int y, int m, int n) {
    const int f = weekday(days_from_civil(y, m, 1));
    return 1 + (7 - f) % 7 + 7 * (n - 1);
}

static bool dst(Date d) {
    const int m = d.mo - 1, n = d.d;
    if (m > 2 && m < 10) return true;
    if (m == 2) return n >= nth_sun(d.y, 3, 2);
    if (m == 10) return n < nth_sun(d.y, 11, 1);
    return false;
}

void sun_fallback(Date d, double *sr, double *ss) {
    const int doy = days_from_civil(d.y, d.mo, d.d) - days_from_civil(d.y, 1, 1);
    const double half = HALFDAY[doy < 366 ? doy : 365], noon = 740 + (dst(d) ? 60 : 0);
    *sr = noon - half;
    *ss = noon + half;
}
