/* The hall, drawn straight into the frame buffer: a line-for-line port of
 * the mock-up's drawWall / drawStage / drawOrchestra / curtains /
 * drawAudience / drawPanel / chrome. The JavaScript is the reference; where
 * it works in doubles, so does this, in the same order, so the two round
 * the same way. Anything that depends only on x (the arch, the hills, the
 * lamp pools) comes baked from tools/gen_tables.js. */
#include "scene.h"
#include <string.h>
#include <stdio.h>

/* ------------------------------------------------------------- maths ---- */
/* No libm on the watch. These are only for things that move. */
#define PI 3.141592653589793

static double jfloor(double x) {
    if (x >= 0) { if (x >= 4503599627370496.0) return x; return (double)(int64_t)x; }
    if (x <= -4503599627370496.0) return x;
    double t = (double)(int64_t)x;
    return t == x ? t : t - 1;
}
static inline double jceil(double x) { return -jfloor(-x); }
/* Math.round: halves go up. */
static inline int jround(double x) { return (int)jfloor(x + 0.5); }
static inline double dabs(double x) { return x < 0 ? -x : x; }
static inline double dmin(double a, double b) { return a < b ? a : b; }
static inline double dmax(double a, double b) { return a > b ? a : b; }

/* JavaScript's %, exactly, for doubles: repeated subtraction of b·2^k. */
static double jmod(double a, double b) {
    if (a < 0) return -jmod(-a, b);
    if (a < b) return a;
    double bb = b;
    while (bb * 2 <= a) bb *= 2;
    while (bb >= b) { if (a >= bb) a -= bb; bb /= 2; }
    return a;
}

static double jsin(double x) {
    /* reduce to [-pi, pi], then to [-pi/2, pi/2], then a Taylor series to x^21 */
    x = jmod(x, 2 * PI);
    if (x > PI) x -= 2 * PI;
    else if (x < -PI) x += 2 * PI;
    if (x > PI / 2) x = PI - x;
    else if (x < -PI / 2) x = -PI - x;
    const double x2 = x * x;
    double term = x, sum = x;
    for (int n = 1; n <= 10; n++) {
        term *= -x2 / ((2 * n) * (2 * n + 1));
        sum += term;
    }
    return sum;
}
static inline double jcos(double x) { return jsin(x + PI / 2); }

static double jsqrt(double v) {
    if (v <= 0) return 0;
    double x = v > 1 ? v : 1;
    for (int i = 0; i < 60; i++) {
        const double nx = 0.5 * (x + v / x);
        if (nx == x) break;
        x = nx;
    }
    return x;
}

/* The integer hash, bit-for-bit the mock-up's nz(). */
static int nz(int x, int y, int s) {
    uint32_t h = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u + (uint32_t)s * 2246822519u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return (int)((h ^ (h >> 16)) % 1000);
}
static inline double noise(int x, int y, int s) { return nz(x, y, s) / 1000.0; }

/* ------------------------------------------------------------ colour ---- */
/* GColor8: 0b11rrggbb. The mock-up's [r,g,b] in 0/85/170/255. */
#define RGB(r, g, b) ((uint8_t)(0xC0 | (((r) / 85) << 4) | (((g) / 85) << 2) | ((b) / 85)))
#define C_K     RGB(0, 0, 0)
#define C_W     RGB(255, 255, 255)
#define C_R0    RGB(85, 0, 0)
#define C_R1    RGB(170, 0, 0)
#define C_R2    RGB(255, 0, 0)
#define C_WD    RGB(170, 85, 0)
#define C_WL    RGB(255, 170, 85)
#define C_GOLD  RGB(255, 170, 0)
#define C_GL    RGB(255, 255, 85)
#define C_CREAM RGB(255, 255, 170)
#define C_G1    RGB(85, 85, 85)
#define C_G2    RGB(170, 170, 170)
#define C_BRASS RGB(170, 170, 85)
#define C_BD    RGB(85, 85, 0)
#define C_GR0   RGB(0, 85, 0)
#define C_GR1   RGB(0, 170, 0)
#define C_GR2   RGB(85, 170, 0)
#define C_PINK  RGB(255, 170, 255)
#define C_ORG   RGB(255, 85, 0)
#define C_PLUM  RGB(85, 0, 85)
/* The hall's phosphor: Mission Control's hot / mid / glow, in gold. */
#define HOT  RGB(255, 255, 85)
#define MID  RGB(255, 170, 0)
#define GLOW RGB(170, 85, 0)
#define SKIN RGB(255, 170, 85)

static uint8_t dk(uint8_t c, int n) {
    int r = (c >> 4) & 3, g = (c >> 2) & 3, b = c & 3;
    r = r > n ? r - n : 0; g = g > n ? g - n : 0; b = b > n ? b - n : 0;
    return (uint8_t)(0xC0 | r << 4 | g << 2 | b);
}
static uint8_t lt(uint8_t c) {
    int r = (c >> 4) & 3, g = (c >> 2) & 3, b = c & 3;
    r = r < 3 ? r + 1 : 3; g = g < 3 ? g + 1 : 3; b = b < 3 ? b + 1 : 3;
    return (uint8_t)(0xC0 | r << 4 | g << 2 | b);
}

/* ------------------------------------------------------------ pixels ---- */
static uint8_t *s_fb;
static int s_stride;
static int OY;      /* the stage is drawn 12 rows up from the mock-up's layout grid */

static inline void put(int x, int y, uint8_t c) {
    y += OY;
    if ((unsigned)x >= SCR_W || (unsigned)y >= SCR_H) return;
    s_fb[y * s_stride + x] = c;
}
static inline void putd(double x, double y, uint8_t c) { put(jround(x), jround(y), c); }
static inline uint8_t get(int x, int y) {
    y += OY;
    if ((unsigned)x >= SCR_W || (unsigned)y >= SCR_H) return C_K;
    return s_fb[y * s_stride + x];
}
static void rect(int x0, int y0, int x1, int y1, uint8_t c) {
    for (int y = y0; y <= y1; y++) for (int x = x0; x <= x1; x++) put(x, y, c);
}
static void frame(int x0, int y0, int x1, int y1, uint8_t c) {
    rect(x0, y0, x1, y0, c); rect(x0, y1, x1, y1, c); rect(x0, y0, x0, y1, c); rect(x1, y0, x1, y1, c);
}
static void line(double fx0, double fy0, double fx1, double fy1, uint8_t c) {
    int x0 = jround(fx0), y0 = jround(fy0);
    const int x1 = jround(fx1), y1 = jround(fy1);
    const int dx = x1 > x0 ? x1 - x0 : x0 - x1, dy = -(y1 > y0 ? y1 - y0 : y0 - y1);
    const int sx = x0 < x1 ? 1 : -1, sy = y0 < y1 ? 1 : -1;
    int e = dx + dy;
    for (int n = 0; n < 200; n++) {
        put(x0, y0, c);
        if (x0 == x1 && y0 == y1) break;
        const int e2 = 2 * e;
        if (e2 >= dy) { e += dy; x0 += sx; }
        if (e2 <= dx) { e += dx; y0 += sy; }
    }
}

/* The window: an arch from x 34 to 165, sill at 69. */
#define WX0 34
#define WX1 165
#define WY1 69
static inline bool in_win(int x, int y) {
    return x >= WX0 + 1 && x <= WX1 - 1 && y <= WY1 && y >= ARCH_TOP[x] + 1;
}
static inline void wput(double x, double y, uint8_t c) {
    const int ix = jround(x), iy = jround(y);
    if (in_win(ix, iy)) put(ix, iy, c);
}
static void disc(double cx, double cy, int r, uint8_t c, bool clip) {
    const int x0 = jround(cx), y0 = jround(cy), lim = r * r + (r * 8) / 10;
    for (int y = -r; y <= r; y++) for (int x = -r; x <= r; x++) {
        if (x * x + y * y > lim) continue;
        if (clip) { if (in_win(x0 + x, y0 + y)) put(x0 + x, y0 + y, c); }
        else put(x0 + x, y0 + y, c);
    }
}

/* -------------------------------------------------------------- text ---- */
static int glyph_index(char c) {
    if (c >= 'a' && c <= 'z') c = (char)(c - 'a' + 'A');
    for (int i = 0; i < FONT_N; i++) if (FONT_CHARS[i] == c) return i;
    return -1;
}
static int tw(const char *s, int k) {
    int w = 0;
    for (const char *p = s; *p; p++) { const int g = glyph_index(*p); w += (g < 0 ? 1 : FONT35[g].w) + 1; }
    return (w > 0 ? w - 1 : 0) * k;
}
static int txt(const char *s, int x, int y, uint8_t c, int k) {
    for (const char *p = s; *p; p++) {
        const int gi = glyph_index(*p);
        if (gi < 0) { x += 2 * k; continue; }
        const Glyph *g = &FONT35[gi];
        for (int j = 0; j < 5; j++) for (int i = 0; i < g->w; i++)
            if (g->r[j] & (1 << i)) rect(x + i * k, y + j * k, x + i * k + k - 1, y + j * k + k - 1, c);
        x += (g->w + 1) * k;
    }
    return x;
}
static void txt_r(const char *s, int xr, int y, uint8_t c, int k) { txt(s, xr - tw(s, k), y, c, k); }

/* ============================================================ scene ==== */

static const Movement *mv_at(const Piece *p, double el, int *k, double *f) {
    int a = 0;
    for (int i = 0; i < p->nm; i++) {
        const int d = p->m[i].min;
        if (el < a + d || i == p->nm - 1) { *k = i; *f = dmin(1, (el - a) / d); return &p->m[i]; }
        a += d;
    }
    *k = 0; *f = 0; return &p->m[0];
}

void scene_compute(Scene *S, Date date, double m, int season_pref, bool holidays,
                   bool have_sun, int sr_min, int ss_min, Piece *piece) {
    S->date = date; S->m = m;
    S->h = (int)jfloor(m / 60); S->mm = m - S->h * 60;
    const Plan *pl = plan_for(date, season_pref, holidays);
    S->season = pl->season; S->hol = pl->hol;
    if (have_sun) { S->sr = sr_min; S->ss = ss_min; }
    else sun_fallback(date, &S->sr, &S->ss);
    S->phase = (dabs(m - S->sr) < 30 || dabs(m - S->ss) < 30) ? PH_DUSK : (m > S->sr && m < S->ss) ? PH_DAY : PH_NIGHT;
    S->lights = m > S->sr && m < S->ss;
    if (pl->hol == HOL_NEWYEAR && pl->hol_eve && m < S->ss) S->hol = HOL_CHRISTMAS;
    S->p = piece;
    if (S->mm < MUSIC_MIN) {
        S->type = T_PIECE; S->why = pl->why[S->h];
        if (piece->id != pl->piece[S->h]) piece_load(pl->piece[S->h], piece);
        S->f = S->mm / MUSIC_MIN; S->el = S->f * piece->dur;
        S->mv = mv_at(piece, S->el, &S->mvk, &S->mvf);
        S->flags = S->mv->f;
        S->count = 0;
    } else {
        S->type = S->mm < TUNE_MIN ? T_INTERVAL : T_TUNING;
        const Plan *np = pl;
        int nh = S->h + 1;
        if (nh >= 24) { np = plan_for(date_add(date, 1), season_pref, holidays); nh -= 24; }
        S->why = np->why[nh];
        if (piece->id != np->piece[nh]) piece_load(np->piece[nh], piece);
        S->f = 0; S->el = 0; S->mvk = 0; S->mvf = 0; S->mv = &piece->m[0];
        S->flags = 0;
        const double c = jceil((60 - S->mm) * 60 - 1e-6);
        S->count = c > 0 ? (int)c : 0;
    }
    S->playing = S->type == T_PIECE;
}

void scene_pose(Scene *S, bool animate, double now_ms) {
    const double bpm = S->playing ? S->mv->bpm : 90;
    S->beats = animate ? now_ms / 60000 * bpm : jfloor(S->m) * 1.37;
    S->t = animate ? now_ms / 1000 : jfloor(S->m) * 7;
}

static inline bool has(uint32_t f, char c) { return (f & MF(c)) != 0; }

/* ============================================================= wall ==== */

static const uint8_t SKY[4][3] = {
    {RGB(0, 85, 255), RGB(85, 170, 255), RGB(170, 170, 255)},     /* day */
    {RGB(85, 0, 85), RGB(255, 85, 85), RGB(255, 170, 0)},         /* dusk */
    {RGB(0, 0, 0), RGB(0, 0, 85), RGB(0, 0, 170)},                /* night */
    {RGB(85, 85, 85), RGB(85, 85, 170), RGB(170, 170, 170)},      /* storm */
};

/* Trees placed by hand: mixed kinds, sizes and gaps, on rolling hills. */
enum { TR_PINE, TR_ROUND, TR_BUSH };
static const uint8_t TREES[11][3] = {
    {40, TR_PINE, 11}, {47, TR_ROUND, 4}, {58, TR_ROUND, 6}, {71, TR_BUSH, 3}, {86, TR_PINE, 8}, {92, TR_PINE, 13},
    {110, TR_ROUND, 5}, {121, TR_BUSH, 2}, {133, TR_ROUND, 7}, {149, TR_PINE, 10}, {157, TR_ROUND, 3}};

static void draw_tree(const Scene *S, int i, int night) {
    const int tx = TREES[i][0], kind = TREES[i][1], sz = TREES[i][2], s = S->season;
    const int base = HILL[tx] + 4 < 68 ? HILL[tx] + 4 : 68;
#define D(c) dk((c), night)
    if (kind == TR_PINE) {
        line(tx, base, tx, base - 1, D(C_R0));
        for (int r = 0; r < sz; r++) {
            const int y = base - 2 - r, w = (int)((sz - r) / 2.2) - ((r % 3 == 2) ? 1 : 0);
            for (int x = -w; x <= w; x++) {
                uint8_t c = x < 0 ? C_GR0 : ((x + r) % 3 == 0 ? RGB(0, 170, 85) : C_GR0);
                if (s == SEA_WINTER && (r % 3 == 2 || r == sz - 1) && x >= -w + 1) c = C_W;
                wput(tx + x, y, D(c));
            }
        }
        return;
    }
    if (kind == TR_BUSH) {
        for (int y = -sz; y <= 0; y++) for (int x = -sz - 1; x <= sz + 1; x++) {
            if ((double)(x * x) / ((sz + 1) * (sz + 1)) + (double)(y * y) / (sz * sz) > 1) continue;
            uint8_t c;
            if (s == SEA_WINTER) c = (y == -sz || ((x + y) & 3)) ? C_W : RGB(170, 170, 255);
            else if (s == SEA_AUTUMN) c = noise(tx + x, y, 0) > 0.5 ? RGB(170, 85, 0) : RGB(85, 85, 0);
            else c = noise(tx + x, y, 0) > 0.5 ? C_GR1 : C_GR0;
            wput(tx + x, base + y, D(c));
        }
        return;
    }
    const int top = base - 3 - sz, cy = top + sz;
    line(tx, base, tx, cy, D(C_R0));
    if (s == SEA_WINTER) {
        const uint8_t c = D(C_G1);
        line(tx, cy, tx - sz + 1, cy - sz + 2, c); line(tx, cy + 1, tx + sz - 1, cy - sz + 3, c); line(tx, cy - 1, tx + 1, top, c);
        wput(tx - sz + 1, cy - sz + 1, C_W); wput(tx + sz - 1, cy - sz + 2, C_W); wput(tx + 1, top - 1, C_W);
        return;
    }
    static const uint8_t AUT[4][2] = {{RGB(255, 85, 0), RGB(170, 0, 0)}, {RGB(255, 170, 0), RGB(170, 85, 0)},
                                      {RGB(255, 255, 85), RGB(255, 170, 0)}, {RGB(170, 0, 0), RGB(85, 0, 0)}};
    uint8_t p0, p1;
    if (s == SEA_SPRING) { p0 = (i % 2) ? C_PINK : C_W; p1 = C_GR2; }
    else if (s == SEA_SUMMER) { p0 = (i % 2) ? C_GR1 : C_GR2; p1 = C_GR0; }
    else { p0 = AUT[i % 4][0]; p1 = AUT[i % 4][1]; }
    for (int y = -sz; y <= sz; y++) for (int x = -sz - 1; x <= sz + 1; x++) {
        const double e = (double)(x * x) / ((sz + 1) * (sz + 1)) + (double)(y * y) / (sz * sz) + noise(tx + x, y, i) * 0.35;
        if (e <= 1.05) wput(tx + x, cy + y, D(e < 0.5 || (x < 0 && y < 0) ? p0 : noise(tx + x, y, i + 5) > 0.5 ? p1 : p0));
    }
#undef D
}

/* cos and sin of a·π/6, as V8 computes them, so the bursts round the same way */
static const double BURST[12][2] = {
    {1, 0}, {0.8660254037844387, 0.49999999999999994}, {0.5000000000000001, 0.8660254037844386},
    {6.123233995736766e-17, 1}, {-0.4999999999999998, 0.8660254037844387}, {-0.8660254037844387, 0.49999999999999994},
    {-1, 1.2246467991473532e-16}, {-0.8660254037844388, -0.4999999999999997}, {-0.5000000000000004, -0.8660254037844385},
    {-1.8369701987210297e-16, -1}, {0.5000000000000001, -0.8660254037844386}, {0.8660254037844384, -0.5000000000000004}};

static void fireworks(const Scene *S, int n, double rate) {
    const double T = S->t;
    static const uint8_t COL[4] = {RGB(255, 0, 0), C_W, RGB(85, 170, 255), C_GL};
    for (int k = 0; k < n; k++) {
        const double ph = T * rate + k * 0.37, cyc = jmod(ph, 1);
        const int m = (int)jfloor(ph);
        const double cx = WX0 + 14 + noise(k, m, 0) * (WX1 - WX0 - 28), cy = 24 + noise(k + 3, m, 0) * 24, r = cyc * 10;
        const uint8_t c = COL[(k + m) % 4];
        if (cyc < 0.85) for (int a = 0; a < 12; a++) wput(cx + BURST[a][0] * r, cy + BURST[a][1] * r, c);
    }
}

static void draw_wall(const Scene *S) {
    rect(0, 14, 199, 74, S->lights ? C_WD : C_R0);
    for (int x = 0; x < 200; x += 10) line(x, 14, x, 74, S->lights ? RGB(170, 85, 85) : RGB(85, 0, 0));
    const bool storm = has(S->flags, 'x');
    const bool flash = storm && noise((int)jfloor(S->t * 3), 9, 0) > 0.8;
    const uint8_t *sky = SKY[storm ? 3 : S->phase];
    for (int x = WX0 + 1; x < WX1; x++) {
        for (int y = ARCH_TOP[x] + 1; y <= WY1; y++) {
            uint8_t c = sky[y < 30 ? 0 : y < 48 ? 1 : 2];
            if (flash && ((x + y) & 1)) c = C_W;
            put(x, y, c);
        }
    }
    const double T = S->t;
    if (S->phase == PH_NIGHT && !storm) {
        for (int i = 0; i < 40; i++) {
            const int x = WX0 + 2 + (int)jfloor(noise(i, 1, 0) * (WX1 - WX0 - 4)), y = 18 + (int)jfloor(noise(i, 2, 0) * 38);
            if (noise(i, 3, (int)jfloor(T * 2)) > 0.2) wput(x, y, i % 3 ? C_W : RGB(170, 170, 255));
        }
    }
    if (!storm) {
        if (S->m > S->sr - 30 && S->m < S->ss + 30) {
            const double f = dmax(0, dmin(1, (S->m - S->sr) / (S->ss - S->sr)));
            const double sx = WX0 + 8 + f * (WX1 - WX0 - 16), sy = 62 - jsin(f * PI) * 40;
            const int x0 = jround(sx), y0 = jround(sy);
            for (int y = -4; y <= 4; y++) for (int x = -4; x <= 4; x++) {
                if (x * x + y * y > 19) continue;
                if (in_win(x0 + x, y0 + y))
                    put(x0 + x, y0 + y, x * x + y * y < 5 ? C_CREAM : (S->phase == PH_DUSK ? C_GOLD : C_GL));
            }
        } else {
            const double len = jmod(S->sr - S->ss + 1440, 1440), f = jmod(S->m - S->ss + 1440, 1440) / len;
            const double mx = WX0 + 8 + f * (WX1 - WX0 - 16), my = 62 - jsin(f * PI) * 40;
            for (int y = -3; y <= 3; y++) for (int x = -3; x <= 3; x++)
                if (x * x + y * y <= 11 && (x - 2) * (x - 2) + (y + 1) * (y + 1) > 8) wput(mx + x, my + y, C_CREAM);
        }
        if (S->phase != PH_NIGHT) {
            for (int k = 0; k < 2; k++) {
                const double cx = WX0 + jmod(S->m * 0.4 + k * 70, 150) - 10;
                const int cy = 40 + k * 6;
                const uint8_t col = S->phase == PH_DUSK ? RGB(255, 170, 170) : C_W;
                disc(cx - 4, cy + 1, 2, col, true); disc(cx, cy, 3, col, true); disc(cx + 4, cy + 1, 2, col, true);
            }
        }
    } else {
        for (int i = 0; i < 28; i++) {
            const double x = WX0 + noise(i, 5, 0) * (WX1 - WX0), y = 16 + jmod(noise(i, 6, 0) * 54 + T * 60, 54);
            wput(x, y, RGB(170, 170, 255)); wput(x - 1, y + 1, RGB(170, 170, 255));
        }
    }
    const int s = S->season, night = S->phase == PH_NIGHT ? 1 : 0;
    static const uint8_t FAR[4] = {RGB(170, 170, 255), RGB(85, 170, 85), RGB(0, 85, 0), RGB(170, 85, 0)};
    static const uint8_t NEAR[4] = {C_W, C_GR2, C_GR1, RGB(170, 85, 0)};
    for (int x = WX0; x <= WX1; x++) {
        for (int y = HILL[x]; y <= WY1; y++) wput(x, y, dk(FAR[s], night + (s == SEA_AUTUMN ? 1 : 0)));
        for (int y = GROUND[x]; y <= WY1; y++)
            wput(x, y, dk(s == SEA_WINTER && ((x + y) & 1) ? RGB(170, 170, 255) : NEAR[s], night));
    }
    /* the trees, back ones first (a stable sort on the hill under each) */
    {
        int order[11];
        for (int i = 0; i < 11; i++) order[i] = i;
        for (int i = 1; i < 11; i++) {
            const int v = order[i];
            int j = i - 1;
            while (j >= 0 && HILL[TREES[order[j]][0]] > HILL[TREES[v][0]]) { order[j + 1] = order[j]; j--; }
            order[j + 1] = v;
        }
        for (int i = 0; i < 11; i++) draw_tree(S, order[i], night);
    }
    const int ww = WX1 - WX0 - 4;
    if (s == SEA_WINTER)
        for (int i = 0; i < 24; i++)
            wput(WX0 + 2 + noise(i, 7, 0) * ww + jsin(T * 0.8 + i) * 2,
                 16 + jmod(noise(i, 8, 0) * 54 + T * (5 + noise(i, 9, 0) * 5), 54), C_W);
    if (s == SEA_SPRING && !storm)
        for (int i = 0; i < 10; i++)
            wput(WX0 + jmod(noise(i, 7, 0) * ww + T * 6, ww), 22 + jmod(noise(i, 8, 0) * 42 + T * 4, 42), C_PINK);
    if (s == SEA_AUTUMN) {
        static const uint8_t LEAF[3] = {RGB(255, 85, 0), RGB(255, 170, 0), RGB(170, 0, 0)};
        for (int i = 0; i < 8; i++) {
            const double x = WX0 + 2 + noise(i, 7, 0) * ww + jsin(T + i) * 4, y = 18 + jmod(noise(i, 8, 0) * 48 + T * 7, 48);
            wput(x, y, LEAF[i % 3]); wput(x + 1, y, LEAF[i % 3]);
        }
    }
    if (s == SEA_SUMMER && S->phase == PH_NIGHT)
        for (int i = 0; i < 10; i++)
            if (noise(i, 3, (int)jfloor(T * 2)) > 0.4) wput(WX0 + 6 + noise(i, 7, 0) * (ww - 8), 52 + noise(i, 8, 0) * 14, C_GL);
    if (S->playing && has(S->flags, 'n')) fireworks(S, 4, 0.9);
    else if ((S->hol == HOL_JULY4 || S->hol == HOL_NEWYEAR) && S->phase != PH_DAY) fireworks(S, 3, 0.45);
    if (S->hol == HOL_HALLOWEEN && S->phase != PH_DAY) {
        for (int k = 0; k < 2; k++) {
            const double bx = WX0 + jmod(T * 12 + k * 60, WX1 - WX0), by = 30 + k * 12 + jsin(T * 3 + k) * 3;
            const int up = (int)jmod(jfloor(T * 6 + k), 2);
            wput(bx - 2, by + (up ? -1 : 1), C_K); wput(bx - 1, by, C_K); wput(bx, by, C_K);
            wput(bx + 1, by, C_K); wput(bx + 2, by + (up ? -1 : 1), C_K);
        }
    }
    /* the frame: a walnut band just inside the arch and a gold edge just outside it, from a mask */
#define INS(x, y) ((x) >= WX0 && (x) <= WX1 && (y) <= WY1 && (y) >= ARCH_TOP[(x)])
    for (int y = 14; y <= WY1; y++) for (int x = WX0 - 1; x <= WX1 + 1; x++) {
        if (INS(x, y) && !in_win(x, y)) put(x, y, C_WD);
        else if (!INS(x, y) && (INS(x - 1, y) || INS(x + 1, y) || INS(x, y + 1))) put(x, y, x > 99 ? C_WD : C_GOLD);
    }
#undef INS
    line(66, ARCH_TOP[66], 66, WY1, C_WD); line(100, ARCH_TOP[100], 100, WY1, C_WD); line(133, ARCH_TOP[133], 133, WY1, C_WD);
    line(WX0, 48, WX1, 48, C_WD);
    rect(WX0 - 4, 70, WX1 + 4, 70, C_WL); rect(WX0 - 4, 71, WX1 + 4, 71, C_WD);
    const bool on = has(S->flags, 'o') && S->playing;
    const uint8_t hl = on ? C_W : C_CREAM, bd = on ? C_GL : C_BRASS, sh = on ? C_BRASS : C_BD;
    for (int i = 0; i < 5; i++) {
        const int top = 74 - (22 + i * 8);
        const int xs[2] = {3 + i * 5, 194 - i * 5};
        for (int q = 0; q < 2; q++) {
            const int x = xs[q];
            line(x, top, x, 74, hl); line(x + 1, top, x + 1, 74, bd); line(x + 2, top, x + 2, 74, sh);
            put(x + 1, top - 1, bd); put(x + 1, 68, C_K); put(x + 1, 69, C_K);
            if (on) for (int y = top - 6; y < top - 1; y++) if (noise(x, y, (int)jfloor(S->t * 6)) > 0.6) put(x + 1, y, C_GL);
        }
    }
}

/* ============================================================ panel ==== */

static const char *const ROM[11] = {"I", "II", "III", "IV", "V", "VI", "VII", "VIII", "IX", "X", "XI"};

static void draw_panel(const Scene *S) {
    const int X0 = 3, Y0 = 177, X1 = 196, Y1 = 206, l1 = Y0 + 3, l2 = Y0 + 15;
    rect(X0, Y0, X1, Y1, C_K); frame(X0, Y0, X1, Y1, GLOW);
    char clock[16];
    if (S->type == T_PIECE) {
        const double sec = S->el * 60;
        snprintf(clock, sizeof clock, "%d:%02d", (int)jfloor(sec / 60), (int)jfloor(jmod(sec, 60)));
    } else snprintf(clock, sizeof clock, "-%02d:%02d", S->count / 60, S->count % 60);
    const int cw = tw(clock, 2);
    txt_r(clock, X1 - 4, l1, HOT, 2);
    const bool special = S->why == WHY_ANNIV || S->why == WHY_HOLIDAY;
    const int max = X1 - 4 - cw - (special ? 12 : 6) - (X0 + 4);
    const char *name = S->p->name[1];
    for (int i = 0; i < 3; i++) if (tw(S->p->name[i], 2) <= max) { name = S->p->name[i]; break; }
    txt(name, X0 + 4, l1, C_W, 2);
    if (special) { const int x = X1 - 4 - cw - 8; rect(x, l1 + 3, x + 3, l1 + 6, C_W); }
    char call[48];
    if (S->type == T_PIECE) {
        if ((S->p->attrs & PA_NUMBERED) && S->mvk < 11) snprintf(call, sizeof call, "%s %s", ROM[S->mvk], S->mv->label);
        else snprintf(call, sizeof call, "%s", S->mv->label);
    } else snprintf(call, sizeof call, "%s", S->type == T_INTERVAL ? "INTERVAL" : "TUNING A440");
    for (int n = strlen(call); n > 0 && tw(call, 2) > X1 - X0 - 8; n--) call[n - 1] = 0;
    txt(call, X0 + 4, l2, HOT, 2);
    if (S->type == T_PIECE) {
        for (int x = X0 + 2; x <= X1 - 2; x++)
            put(x, Y1 - 1, (double)(x - X0 - 2) / (X1 - X0 - 4) <= S->f ? MID : ((x & 1) ? GLOW : C_K));
        int a = 0;
        for (int k = 0; k < S->p->nm - 1; k++) {
            a += S->p->m[k].min;
            put(X0 + 2 + jround((double)a / S->p->dur * (X1 - X0 - 4)), Y1 - 1, HOT);
        }
    }
}

/* ============================================================ stage ==== */

static const int CANS[5] = {30, 65, 100, 135, 170};

static void heart(int x, int y, uint8_t c) {
    put(x - 1, y, c); put(x + 1, y, c); rect(x - 2, y + 1, x + 2, y + 1, c); rect(x - 1, y + 2, x + 1, y + 2, c); put(x, y + 3, c);
}
static void shamrock(int x, int y) {
    const uint8_t g = C_GR1;
    rect(x - 1, y, x + 1, y + 1, g); rect(x - 3, y + 1, x - 2, y + 2, g); rect(x + 2, y + 1, x + 3, y + 2, g);
    rect(x - 1, y + 2, x + 1, y + 3, g); put(x, y + 4, C_GR0); put(x + 1, y + 5, C_GR0);
}

/* cobweb spokes (k·π/6 · 11) and rings (k·π/24 · 4 and 8), rounded as V8 rounds them */
static const int8_t WEB_SPOKE[4][2] = {{11, 0}, {10, 5}, {6, 10}, {0, 11}};
static const int8_t WEB_RING[2][13][2] = {
    {{4, 0}, {4, 1}, {4, 1}, {4, 2}, {3, 2}, {3, 2}, {3, 3}, {2, 3}, {2, 3}, {2, 4}, {1, 4}, {1, 4}, {0, 4}},
    {{8, 0}, {8, 1}, {8, 2}, {7, 3}, {7, 4}, {6, 5}, {6, 6}, {5, 6}, {4, 7}, {3, 7}, {2, 8}, {1, 8}, {0, 8}}};

static void draw_stage(const Scene *S) {
    const bool hal = S->hol == HOL_HALLOWEEN;
    const int bpm = S->playing ? S->mv->bpm : 90;
    const bool slow = S->playing && bpm < 70, fast = S->playing && bpm >= 120;
    /* fly tower: dark border and the lighting batten */
    rect(0, 87, 199, 95, C_K); line(0, 93, 199, 93, C_G1);
    for (int i = 0; i < 5; i++) {
        const int x = CANS[i];
        rect(x - 2, 92, x + 2, 95, C_G1); put(x - 1, 92, C_G2);
        const bool lit = S->type != T_INTERVAL && (fast || (x != 30 && x != 170));
        if (lit) { put(x - 1, 96, C_GL); put(x, 96, C_W); put(x + 1, 96, C_GL); }
    }
    for (int x = 0; x < 200; x++) {
        for (int y = 87; y <= 90; y++) put(x, y, x % 6 == 0 ? C_R0 : x % 6 == 3 ? C_R2 : C_R1);
        put(x, 91, x & 1 ? C_GOLD : C_WD);
    }
    /* acoustic shell: bevelled panels, a moulding, sconces */
    for (int y = 96; y <= 112; y++) for (int x = 0; x < 200; x++) {
        const int px = (x + 8) % 18;
        uint8_t c = px == 0 ? C_WL : px == 17 ? C_R0 : C_WD;
        if (y == 103) c = C_WL;
        else if (y == 104) c = C_R0;
        else if (y > 104 && px > 2 && px < 15 && (y == 106 || y == 111)) c = RGB(170, 85, 85);
        if ((hal || slow) && px > 1 && px < 16 && y != 103 && y != 104 && (y & 1) == 0) c = C_PLUM;
        put(x, y, c);
    }
    for (int x = 10; x < 200; x += 36) {
        rect(x, 98, x + 1, 99, C_CREAM); put(x - 1, 98, C_GOLD); put(x + 2, 98, C_GOLD); put(x, 100, C_WD); put(x + 1, 100, C_WD);
    }
    /* risers: dark walnut at the back, a lighter step, then the stage floor */
    rect(0, 113, 199, 114, C_WL); rect(0, 115, 199, 117, C_R0); line(0, 115, 199, 115, C_WD);
    for (int y = 118; y <= 128; y++) for (int x = 0; x < 200; x++) {
        const int k = (y - 118) % 4;
        const bool seam = (x + (y > 121 ? 12 : 0) + (y > 125 ? 7 : 0)) % 25 == 0;
        put(x, y, seam ? C_K : k == 0 ? RGB(170, 85, 0) : C_R0);
    }
    rect(0, 129, 199, 130, C_WL); rect(0, 131, 199, 133, C_R0); line(0, 131, 199, 131, C_WD);
    for (int y = 134; y <= 176; y++) {
        const int k = (y - 134) % 6;
        for (int x = 0; x < 200; x++) put(x, y, k == 5 ? (x % 3 ? C_R0 : C_WD) : (k == 0 && ((x + y) & 1)) ? C_WL : C_WD);
    }
    /* pools of light under the lamps: one mask, lightened once */
    if (S->type != T_INTERVAL) {
        const uint8_t *mask = fast ? POOL_ALL : POOL_MIDDLE;
        for (int y = 136; y <= 169; y++) for (int x = 0; x < 200; x++)
            if (mask[(y - 136) * 25 + (x >> 3)] & (1 << (x & 7))) put(x, y, lt(get(x, y)));
    }
    for (int y = -4; y <= 4; y++) for (int x = -18; x <= 18; x++) {
        const double ex = x / 18.0, ey = y / 4.5, e = ex * ex + ey * ey;
        if (e < 1) put(101 + x, 166 + y, e > 0.7 ? (((x + y) & 1) ? C_GOLD : C_R1) : C_R1);
    }
    /* the stage lip; the house starts below it */
    rect(0, 170, 199, 170, C_GOLD); rect(0, 171, 199, 176, C_R0);
    /* swags along the valance: the season's, or the holiday's */
    const int H = S->hol;
    const bool bunting = H == HOL_JULY4 || H == HOL_MEMORIAL || H == HOL_LABOR;
    uint8_t sa = 0, sb = 0;
    switch (H) {
    case HOL_VALENTINES:   sa = RGB(255, 85, 170); sb = RGB(255, 0, 0); break;
    case HOL_STPAT:        sa = C_GR1; sb = C_W; break;
    case HOL_THANKSGIVING: sa = RGB(170, 85, 0); sb = RGB(255, 170, 0); break;
    case HOL_NEWYEAR:      sa = C_GL; sb = C_W; break;
    case HOL_CHRISTMAS:    sa = C_GR0; sb = C_R2; break;
    case HOL_HALLOWEEN:    sa = C_PLUM; sb = C_ORG; break;
    default:
        if (S->season == SEA_WINTER) { sa = C_GR0; sb = C_R2; }
        else if (S->season == SEA_SPRING) { sa = C_GR1; sb = C_PINK; }
        else if (S->season == SEA_AUTUMN) { sa = RGB(170, 85, 0); sb = C_ORG; }
    }
    static const uint8_t LIGHTS[4] = {RGB(255, 0, 0), C_GL, RGB(85, 170, 255), C_W};
    if (bunting) {
        static const uint8_t FLAG[3] = {RGB(255, 0, 0), C_W, RGB(0, 85, 255)};
        for (int x = 0; x < 200; x++) {
            const int d = jround(3 * jsin(PI * (x % 14) / 14));
            for (int y = 91; y <= 91 + d; y++) put(x, y, FLAG[(x / 14) % 3]);
        }
    } else if (sa) {
        for (int x = 0; x < 200; x++) {
            const int d = jround(2 * jsin(PI * (x % 20) / 20));
            put(x, 91 + d, sa); put(x, 92 + d, sa);
            if (x % 5 == 2)
                put(x, 92 + d, (H == HOL_CHRISTMAS || H == HOL_NEWYEAR) ? LIGHTS[(x / 5 + (int)jfloor(S->t * 2)) % 4] : sb);
        }
    }
    for (int x = 10; x < 200; x += 20) {
        if (H == HOL_VALENTINES) heart(x, 95, x % 40 == 10 ? C_R2 : RGB(255, 85, 170));
        else if (H == HOL_STPAT) shamrock(x, 95);
        else if (H == HOL_NEWYEAR) { line(x, 94, x, 95, C_G2); disc(x, 97, 1, noise(x, 1, (int)jfloor(S->t * 3)) > 0.5 ? C_W : C_G2, false); }
    }
    if ((S->date.mo == 12 && H != HOL_NEWYEAR) || H == HOL_CHRISTMAS) {
        for (int y = 0; y < 26; y++) {
            const int w = (int)(y / 2.4);
            for (int x = -w; x <= w; x++) put(20 + x, 102 + y, ((x + y) & 3) ? C_GR0 : C_GR1);
        }
        for (int i = 0; i < 10; i++) {
            const int y = 105 + (int)jfloor(noise(i, 1, 0) * 21), w = (int)((y - 102) / 2.4);
            put(20 + jround((noise(i, 2, 0) * 2 - 1) * w), y, LIGHTS[(i + (int)jfloor(S->t * 2)) % 4]);
        }
        put(20, 101, C_GL); put(19, 102, C_GL); put(21, 102, C_GL); rect(18, 128, 22, 130, C_R1);
    }
    if (hal) {
        const int pxs[2] = {14, 180};
        for (int q = 0; q < 2; q++) {
            const int px = pxs[q];
            rect(px, 163, px + 5, 167, C_ORG); put(px + 2, 162, C_GR0);
            const uint8_t f = noise(px, 1, (int)jfloor(S->t * 4)) > 0.3 ? C_GL : C_GOLD;
            put(px + 1, 164, f); put(px + 4, 164, f); line(px + 1, 166, px + 4, 166, f);
        }
        /* cobwebs in the shell's top corners */
        const int cxs[2] = {10, 189}, dxs[2] = {1, -1};
        for (int q = 0; q < 2; q++) {
            const int cx = cxs[q], dx = dxs[q];
            for (int k = 0; k < 4; k++) line(cx, 96, cx + dx * WEB_SPOKE[k][0], 96 + WEB_SPOKE[k][1], C_G2);
            for (int r = 0; r < 2; r++) for (int k = 0; k <= 12; k++)
                put(cx + dx * WEB_RING[r][k][0], 96 + WEB_RING[r][k][1], C_G2);
        }
    }
    if (H == HOL_THANKSGIVING) {
        const int pxs[2] = {13, 178};
        for (int q = 0; q < 2; q++) {
            const int px = pxs[q];
            rect(px, 164, px + 6, 167, C_ORG); line(px + 3, 164, px + 3, 167, RGB(170, 85, 0)); put(px + 3, 163, C_GR0);
            rect(px + 8, 165, px + 10, 167, C_GL); put(px + 9, 164, C_GR0);
            line(px - 1, 150, px - 1, 167, C_GOLD); line(px + 1, 152, px - 3, 148, C_GOLD); line(px - 1, 156, px + 2, 152, RGB(170, 85, 0));
        }
    }
    if (H == HOL_STPAT) { shamrock(16, 165); shamrock(183, 165); }
}

static void curtains(const Scene *S) {
    static const uint8_t FOLD[4] = {C_R0, C_R1, C_R2, C_R1};
    for (int x = 0; x <= 9; x++) for (int y = 92; y <= 176; y++) put(x, y, FOLD[x % 4]);
    for (int x = 190; x <= 199; x++) for (int y = 92; y <= 176; y++) put(x, y, FOLD[(x - 190) % 4]);
    rect(0, 134, 9, 135, C_GOLD); rect(190, 134, 199, 135, C_GOLD);
    if (S->season == SEA_SUMMER && !S->hol) {
        static const int8_t FROND[5][2] = {{-6, 3}, {6, 3}, {-5, -1}, {5, -1}, {0, -4}};
        const int pxs[2] = {8, 191};
        for (int q = 0; q < 2; q++) {
            const int px = pxs[q];
            rect(px - 3, 158, px + 3, 165, C_WD); line(px, 157, px, 144, C_WD);
            for (int k = 0; k < 5; k++) line(px, 144, px + FROND[k][0], 144 + FROND[k][1] + 3, C_GR1);
            put(px, 143, C_GR0);
        }
    }
}

/* =========================================================== people ==== */

typedef struct {
    bool play, long_hair, pizz, bells, hpsi;
    double s;
    uint8_t skin, hair, jacket;
} Look;

static void body(int x, int y, const Look *o) {
    const uint8_t J = o->jacket, sh = J == C_W ? C_K : C_W;
    put(x + 1, y + 8, C_K); put(x + 3, y + 8, C_K); rect(x, y + 3, x + 4, y + 7, J); put(x + 2, y + 3, sh);
    rect(x + 1, y, x + 3, y + 2, o->skin); line(x + 1, y, x + 3, y, o->hair);
    if (o->long_hair) { line(x, y, x, y + 3, o->hair); line(x + 4, y, x + 4, y + 3, o->hair); }
}

static void player(int k, int x, int y, const Look *o) {
    const double s = o->s;
    const bool pl = o->play;
    const uint8_t sk = o->skin;
    if (k == K_CB) {
        line(x + 2, y - 3, x + 2, y + 4, C_R0); body(x + 1, y - 1, o); rect(x, y + 5, x + 3, y + 11, C_WD); put(x + 1, y + 6, C_WL);
        line(x + 2, y + 5, x + 2, y + 11, C_R0);
        if (pl && !o->pizz) { const int d = jround(s * 2); line(x - 2 + d, y + 8, x + 4 + d, y + 8, C_G2); }
        else line(x + 5, y + 4, x + 5, y + 9, C_G2);
        return;
    }
    if (k == K_TIMP) {
        body(x, y, o);
        rect(x - 5, y + 5, x - 1, y + 8, C_WD); line(x - 5, y + 5, x - 1, y + 5, C_CREAM);
        rect(x + 5, y + 5, x + 9, y + 8, C_WD); line(x + 5, y + 5, x + 9, y + 5, C_CREAM);
        const int a = pl ? (s > 0 ? 3 : 5) : 6, b = pl ? (s > 0 ? 5 : 3) : 6;
        put(x - 1, y + a, sk); put(x - 2, y + a, C_CREAM); put(x + 5, y + b, sk); put(x + 6, y + b, C_CREAM);
        return;
    }
    if (k == K_PNO) {
        const bool hp = o->hpsi;
        const uint8_t bd = hp ? C_WD : C_K, lid = hp ? C_WL : C_G1;
        body(x - 6, y, o);
        rect(x, y + 3, x + 17, y + 5, bd); rect(x - 1, y + 3, x + 1, y + 3, C_W);
        line(x + 2, y + 3, x + 16, y - 2, lid); line(x + 16, y - 2, x + 17, y + 3, lid);
        line(x + 1, y + 6, x + 1, y + 8, bd); line(x + 16, y + 6, x + 16, y + 8, bd);
        if (hp) line(x + 2, y + 4, x + 16, y + 4, C_GOLD);
        if (pl) { put(x - 2, y + (s > 0 ? 3 : 4), sk); put(x - 1, y + (s > 0 ? 4 : 3), sk); }
        return;
    }
    if (k == K_HARP) {
        static const int8_t START[4] = {2, 2, 1, 1};   /* round((8-i)*0.6), i = 4..7 */
        line(x + 8, y - 6, x + 8, y + 8, C_GOLD); line(x + 8, y - 6, x + 3, y - 3, C_GOLD); line(x + 3, y - 3, x + 6, y + 8, C_WD);
        for (int i = 4; i <= 7; i++)
            for (int yy = y - 3 + START[i - 4]; yy < y + 8; yy++)
                if ((yy + i + (pl && s > 0 ? 1 : 0)) & 1) put(i + x, yy, C_CREAM);
        body(x - 1, y, o);
        return;
    }
    body(x, y, o);
    switch (k) {
    case K_VN: case K_VA:
        put(x + 3, y + 3, C_WD); put(x + 4, y + 3, C_WD); put(x + 4, y + 4, C_WL); put(x + 5, y + 4, C_R0);
        if (k == K_VA) put(x + 6, y + 5, C_R0);
        if (pl && !o->pizz) { const int d = jround(s * 1.5); line(x + 2 + d, y + 7 - d, x + 6 + d, y + 3 - d, C_G2); }
        else { line(x, y + 5, x, y + 8, C_G2); if (pl) put(x + 5, y + (s > 0 ? 3 : 5), sk); }
        break;
    case K_VC:
        rect(x + 1, y + 5, x + 3, y + 9, C_WD); put(x + 1, y + 6, C_WL); line(x + 2, y + 1, x + 2, y + 4, C_R0); put(x + 2, y + 10, C_G1);
        if (pl && !o->pizz) { const int d = jround(s * 2); line(x - 1 + d, y + 7, x + 4 + d, y + 7, C_G2); }
        else { line(x + 5, y + 4, x + 5, y + 8, C_G2); if (pl) put(x + 3, y + (s > 0 ? 4 : 6), sk); }
        break;
    case K_FL:
        if (pl) line(x - 3, y + 3, x + 2, y + 3, C_G2); else line(x, y + 6, x + 4, y + 6, C_G2);
        break;
    case K_OB: case K_CL:
        if (pl) { line(x + 2, y + 3, x + 2, y + 7, C_G2); put(x + 1, y + 7, C_G1); put(x + 3, y + 7, C_G1); }
        else line(x, y + 7, x + 4, y + 5, C_G2);
        break;
    case K_BSN:
        if (pl) { line(x + 4, y - 3, x + 1, y + 7, C_WD); put(x + 3, y + 2, C_G2); } else line(x + 5, y - 1, x + 5, y + 8, C_WD);
        break;
    case K_HRN: {
        const int by = pl ? y + 3 : y + 5;
        rect(x + 3, by, x + 5, by + 2, pl ? C_GL : C_GOLD); put(x + 4, by + 1, o->jacket);
        break;
    }
    case K_TPT:
        if (pl) { rect(x + 1, y + 2, x + 3, y + 3, C_GL); if (s > 0.4) put(x + 2, y + 3, C_W); }
        else line(x, y + 6, x + 4, y + 6, C_GOLD);
        break;
    case K_TBN:
        if (pl) { rect(x + 4, y + 1, x + 5, y + 2, C_GL); line(x + 2, y + 3, x + 2, y + 5 + jround((s + 1) * 1.5), C_GOLD); }
        else line(x, y + 7, x + 5, y + 3, C_GOLD);
        break;
    case K_TUBA:
        rect(x, y - 3, x + 4, y - 1, pl ? C_GL : C_GOLD); rect(x + 1, y + 3, x + 3, y + 6, C_GOLD); if (pl) put(x + 2, y - 2, C_W);
        break;
    case K_SAX: case K_SAX2: {
        const uint8_t c = pl ? C_GL : C_GOLD;
        line(x + 3, y + 2, x + 3, y + 6, c); put(x + 4, y + 7, c); rect(x + 5, y + 5, x + 6, y + 6, c); put(x + 2, y + 2, c);
        if (pl) put(x + 6, y + 4, C_W);
        break;
    }
    case K_WTB: {
        const uint8_t c = pl ? C_GL : C_GOLD;
        rect(x + 3, y + 1, x + 5, y + 6, c); put(x + 4, y, c); put(x + 2, y + 5, c); put(x + 4, y + 3, o->jacket);
        break;
    }
    case K_CEL:
        rect(x + 5, y + 2, x + 11, y + 8, C_WD); line(x + 5, y + 2, x + 11, y + 2, C_WL); line(x + 5, y + 4, x + 11, y + 4, C_W);
        if (pl) put(x + 5, y + (s > 0 ? 3 : 4), sk);
        break;
    case K_PERC2: {
        for (int yy = -3; yy <= 3; yy++) for (int xx = -2; xx <= 2; xx++)
            if (2 * xx * xx + yy * yy <= 10)
                put(x + 8 + xx, y + 5 + yy, (yy == 3 || yy == -3 || xx == 2 || xx == -2) ? C_WD : C_CREAM);
        const int h = pl && s > 0;
        line(x + 4, y + 4, x + 5 + h, y + (h ? 5 : 3), C_G2); put(x + 5 + h, y + (h ? 5 : 3), C_W);
        break;
    }
    case K_PERC3:
        for (int q = 0; q < 6; q++) line(x + 5 + q, y + 6 - (q >> 1), x + 5 + q, y + 7, q & 1 ? C_WD : C_CREAM);
        if (pl) { put(x + 5 + jround((s + 1) * 2), y + 4, C_G2); put(x + 7 + jround((1 - s) * 2), y + 3, C_G2); }
        break;
    case K_PERC:
        if (o->bells) { put(x + 5, y + 3 + (s > 0 ? 0 : 1), C_GL); put(x + 6, y + 4 + (s > 0 ? 1 : 0), C_GL); put(x + 5, y + 5, C_GOLD); }
        else { line(x + 5, y + 5, x + 7, y + 5, C_G2); line(x + 5, y + 5, x + 6, y + 3, C_G2); line(x + 7, y + 5, x + 6, y + 3, C_G2); }
        break;
    }
}

static void chair(int x, int y) {
    rect(x, y + 3, x + 4, y + 4, C_G1); rect(x, y + 6, x + 4, y + 6, C_G2);
    put(x, y + 7, C_G1); put(x, y + 8, C_G1); put(x + 4, y + 7, C_G1); put(x + 4, y + 8, C_G1);
}

static void standing(int x, int y, uint8_t skin, uint8_t hair, uint8_t gown, bool inst, double beats, bool sing) {
    rect(x + 1, y, x + 3, y + 2, skin); line(x + 1, y, x + 3, y, hair); line(x, y, x, y + 4, hair); line(x + 4, y, x + 4, y + 4, hair);
    for (int r = 3; r <= 13; r++) { const int w = r < 7 ? 2 : r < 10 ? 3 : 4; line(x + 2 - w, y + r, x + 2 + w, y + r, gown); }
    const double sb = jsin(beats * PI);
    if (sing && sb > 0) put(x + 2, y + 2, C_K);
    if (inst) {
        put(x + 3, y + 3, C_WD); put(x + 4, y + 3, C_WD); put(x + 5, y + 4, C_R0);
        const int d = jround(sb * 2);
        line(x + 2 + d, y + 7 - d, x + 7 + d, y + 2 - d, C_G2);
    }
}

#define CY 148
static void podium(void) { rect(93, CY + 17, 109, CY + 20, C_R0); line(93, CY + 17, 109, CY + 17, C_WD); }

static void conductor(const Scene *S, bool beat) {
    podium();
    rect(99, CY, 103, CY + 4, C_G2); line(99, CY, 103, CY, C_W); put(98, CY + 2, SKIN); put(104, CY + 2, SKIN);
    rect(100, CY + 5, 102, CY + 5, C_W); rect(97, CY + 6, 105, CY + 13, C_K); rect(97, CY + 14, 99, CY + 16, C_K);
    rect(103, CY + 14, 105, CY + 16, C_K); put(100, CY + 14, C_K); put(102, CY + 14, C_K);
    const int sy = CY + 7;
    if (!beat) {
        line(97, sy, 96, sy + 6, C_K); put(96, sy + 7, SKIN); line(105, sy, 106, sy + 6, C_K); put(106, sy + 7, SKIN);
        line(106, sy + 7, 108, sy + 10, C_W);
        return;
    }
    static const int8_t P3[3][2] = {{3, 7}, {8, 3}, {4, -6}}, P4[4][2] = {{3, 7}, {-3, 3}, {8, 3}, {4, -6}};
    const int n = (S->mv->f & MF_TRIPLE) ? 3 : 4;
    const int8_t (*pts)[2] = n == 3 ? P3 : P4;
    const double amp = S->mv->bpm < 70 ? 0.6 : 1, b = S->beats;
    const int i = (int)jmod(jfloor(b), n);
    const double f = b - jfloor(b), e = f < 0.5 ? 2 * f * f : 1 - 2 * ((1 - f) * (1 - f));
    const int8_t *p0 = pts[i], *p1 = pts[(i + 1) % n];
    const double hx = (p0[0] + (p1[0] - p0[0]) * e) * amp, hy = (p0[1] + (p1[1] - p0[1]) * e) * amp;
    const double rx = 105 + hx, ry = sy + hy;
    line(105, sy, rx, ry, C_K); line(105, sy + 1, rx, ry + 1, C_K); putd(rx, ry, SKIN);
    const double dx = rx - 105, dy = ry - sy - 5;
    double l = jsqrt(dx * dx + dy * dy);
    if (l == 0) l = 1;
    line(rx, ry, rx + dx / l * 6, ry + dy / l * 6, C_W);
    if (amp == 1) {
        const double lx = 97 - hx * 0.8, ly = sy + hy * 0.8;
        line(97, sy, lx, ly, C_K); line(97, sy + 1, lx, ly + 1, C_K); putd(lx, ly, SKIN);
    } else { line(97, sy, 96, sy + 6, C_K); put(96, sy + 7, SKIN); }
}

/* A singer standing at the front: gowns for soprano and alto, tails for tenor, baritone and bass. */
static const uint8_t VOICE[5][3] = {
    {RGB(255, 170, 170), RGB(170, 85, 0), RGB(170, 0, 85)},
    {RGB(170, 85, 0), RGB(0, 0, 0), RGB(0, 0, 85)},
    {RGB(255, 170, 85), RGB(85, 0, 0), 0},
    {RGB(255, 170, 170), RGB(0, 0, 0), 0},
    {RGB(170, 85, 85), RGB(170, 170, 170), 0}};

static void singer(int x, int y, int v, double beats, bool sing, int i) {
    const uint8_t *V = VOICE[v];
    if (V[2]) { standing(x, y, V[0], V[1], V[2], false, beats, sing); return; }
    rect(x + 1, y, x + 3, y + 2, V[0]); line(x + 1, y, x + 3, y, V[1]); rect(x, y + 3, x + 4, y + 9, C_K);
    put(x + 2, y + 3, C_W); put(x + 2, y + 4, C_W); rect(x, y + 10, x + 1, y + 13, C_K); rect(x + 3, y + 10, x + 4, y + 13, C_K);
    rect(x - 1, y + 5, x - 1, y + 7, C_W);
    if (sing && jsin(beats * PI + i) > 0) put(x + 2, y + 2, C_K);
}

static void draw_choir(const Scene *S) {
    static const uint8_t XS[14] = {14, 20, 26, 32, 38, 44, 50, 56, 150, 156, 162, 168, 174, 180};
    static const uint8_t SK[3] = {RGB(255, 170, 85), RGB(170, 85, 0), RGB(255, 170, 170)};
    static const uint8_t HR[4] = {RGB(0, 0, 0), RGB(85, 0, 0), RGB(170, 170, 170), RGB(170, 85, 0)};
    const int kind = S->p->choir;
    const bool sing = S->playing && has(S->flags, 'c');
    for (int n = 0; n < 14; n++) {
        const int x = XS[n], i = x / 6;
        const bool woman = kind == CH_WOMEN || (kind == CH_MIXED && n % 2 == 0);
        const uint8_t skin = SK[i % 3], hair = HR[i % 4];
        const int Y = 98;
        rect(x + 1, Y, x + 3, Y + 2, skin); line(x + 1, Y, x + 3, Y, hair);
        if (woman) { put(x, Y + 1, hair); put(x + 4, Y + 1, hair); rect(x, Y + 3, x + 4, Y + 10, C_PLUM); }
        else { rect(x, Y + 3, x + 4, Y + 10, C_K); put(x + 2, Y + 3, C_W); put(x + 2, Y + 4, C_W); }
        if (sing) { rect(x + 1, Y + 5, x + 3, Y + 6, C_W); if (jsin(S->beats * PI + i) > 0) put(x + 2, Y + 2, C_K); }
    }
}

/* ------------------------------------------------------------ seats ---- */
#define YB 104
#define YM 120
#define YR 137
#define YA 152

typedef struct { uint8_t x, y, k, sec; uint8_t skin, hair; bool long_hair, keep; double leave; } Seat;
enum { SEC_S, SEC_W, SEC_B, SEC_P, SEC_X, SEC_K, SEC_H };
#define N_SEATS 56
static Seat SEATS[N_SEATS];
static int s_nseats;

static void add_seats(const uint8_t *xs, int n, int y, int k, int sec) {
    for (int i = 0; i < n; i++) { Seat *s = &SEATS[s_nseats++]; s->x = xs[i]; s->y = (uint8_t)y; s->k = (uint8_t)k; s->sec = (uint8_t)sec; }
}
#define ADD(y, k, sec, ...) do { static const uint8_t xs_[] = {__VA_ARGS__}; add_seats(xs_, sizeof xs_, (y), (k), (sec)); } while (0)

static void build_seats(void) {
    if (s_nseats) return;
    ADD(YB, K_TPT, SEC_B, 66, 74); ADD(YB, K_TBN, SEC_B, 118, 126, 134); ADD(YB, K_TUBA, SEC_B, 142); ADD(YB, K_TIMP, SEC_P, 96);
    ADD(YB, K_PERC, SEC_X, 156); ADD(YM, K_PNO, SEC_K, 166); ADD(YB, K_SAX, SEC_W, 82); ADD(YB, K_SAX2, SEC_W, 110);
    ADD(YB, K_PERC2, SEC_X, 166); ADD(YB, K_PERC3, SEC_X, 176); ADD(YM, K_WTB, SEC_B, 24, 32); ADD(YB, K_CEL, SEC_K, 24);
    ADD(YM, K_HRN, SEC_B, 40, 48, 56, 64); ADD(YM, K_FL, SEC_W, 76, 84); ADD(YM, K_OB, SEC_W, 92, 100); ADD(YM, K_CL, SEC_W, 108, 116);
    ADD(YM, K_BSN, SEC_W, 124, 132); ADD(YM, K_HARP, SEC_H, 146);
    ADD(YR, K_VN, SEC_S, 20, 29, 38, 47, 56, 65); ADD(YR, K_VA, SEC_S, 128, 137, 146, 155, 164); ADD(YR - 3, K_CB, SEC_S, 174, 182);
    ADD(YA, K_VN, SEC_S, 14, 23, 32, 41, 50, 59); ADD(YA, K_VC, SEC_S, 130, 139, 148, 157, 166);
    static const uint8_t SK[4] = {RGB(255, 170, 85), RGB(170, 85, 0), RGB(255, 170, 170), RGB(170, 85, 85)};
    static const uint8_t HR[6] = {RGB(0, 0, 0), RGB(85, 0, 0), RGB(170, 85, 0), RGB(255, 255, 170), RGB(170, 170, 170), RGB(85, 85, 85)};
    for (int i = 0; i < s_nseats; i++) {
        Seat *s = &SEATS[i];
        s->skin = SK[(int)jfloor(noise(i, 1, 0) * 4)];
        s->hair = HR[(int)jfloor(noise(i, 2, 0) * 6)];
        s->long_hair = noise(i, 3, 0) > 0.55;
        s->leave = noise(i, 4, 0);
        s->keep = s->k == K_VN && s->y == YA && (s->x == 50 || s->x == 59);
    }
}

static bool present(const Seat *s, const Piece *p) {
    if (s->k == K_PNO) return (p->band & ((1u << K_PNO) | (1u << K_HPSI))) != 0;
    return (p->band & (1u << s->k)) != 0;
}

static bool active(const Seat *s, uint32_t f) {
    switch (s->sec) {
    case SEC_X:
        if (s->k == K_PERC) return has(f, 'l') || has(f, 'x') || has(f, 'p');
        if (s->k == K_PERC2) return has(f, 'p') || has(f, 'x');
        return has(f, 'l') || has(f, 'h') || has(f, 'x') || has(f, 'p');
    case SEC_K: return has(f, 's') || has(f, 'w') || has(f, 'b');
    case SEC_S: return has(f, 's');
    case SEC_W: return has(f, 'w');
    case SEC_B: return has(f, 'b');
    case SEC_P: return has(f, 'p');
    default:    return has(f, 'h');
    }
}

static void draw_orchestra(const Scene *S) {
    build_seats();
    const Piece *p = S->p;
    const uint32_t f = S->flags;
    const uint8_t J = S->season == SEA_SUMMER && !S->hol ? C_W : C_K;
    /* between pieces, the stage is set for the next one: chairs where its players will sit */
    if (S->type == T_INTERVAL) {
        for (int i = 0; i < s_nseats; i++) {
            const Seat *st = &SEATS[i];
            if (present(st, p) && st->k != K_HARP && st->k != K_PERC && st->k != K_TIMP && st->k != K_PNO) chair(st->x, st->y);
        }
        if (!(p->attrs & PA_LEAD)) podium();
        return;
    }
    const bool playing = S->playing;
    if (has(p->all, 'c')) draw_choir(S);
    /* the roster; chamber works have one player to a part (two violins, pairs of winds) */
    static int roster[N_SEATS];   /* static: the watch's stack is small */
    int nr = 0;
    uint32_t seen1 = 0, seen2 = 0;
    for (int i = 0; i < s_nseats; i++) {
        const Seat *st = &SEATS[i];
        if (!present(st, p)) continue;
        if (p->attrs & PA_CHAMBER) {
            const uint32_t b = 1u << st->k;
            const bool pairs = st->k == K_VN || st->k == K_HRN || st->k == K_CL || st->k == K_OB || st->k == K_BSN;
            if (pairs && (seen1 & b) && !(seen2 & b)) seen2 |= b;
            else if (seen1 & b) continue;
            else seen1 |= b;
        }
        roster[nr++] = i;
    }
    /* the Farewell: players leave one at a time, until two violins are left */
    static int leavers[N_SEATS];
    int nl = 0;
    for (int r = 0; r < nr; r++) {
        const int i = roster[r];
        if (SEATS[i].keep) continue;
        int j = nl++;
        while (j > 0 && SEATS[leavers[j - 1]].leave > SEATS[i].leave) { leavers[j] = leavers[j - 1]; j--; }
        leavers[j] = i;
    }
    const int ngone = has(f, 'f') ? (int)jfloor(dmin(1, dmax(0, (S->mvf - 0.3) / 0.65)) * nl) : 0;
    static uint8_t gone[N_SEATS];
    memset(gone, 0, sizeof gone);
    for (int g = 0; g < ngone; g++) gone[leavers[g]] = 1;
    const bool hpsi = (p->band & (1u << K_HPSI)) && !(p->band & (1u << K_PNO));
    for (int r = 0; r < nr; r++) {
        const int i = roster[r];
        const Seat *st = &SEATS[i];
        if (gone[i]) { if (st->k != K_TIMP && st->k != K_HARP && st->k != K_PNO) chair(st->x, st->y); continue; }
        const bool str = st->k == K_VN || st->k == K_VA || st->k == K_VC || st->k == K_CB;
        Look o;
        o.play = playing && active(st, f);
        o.s = jsin(S->beats * PI + (str ? 0 : i * 0.9));
        const int bob = o.play && jsin(S->beats * PI * 0.5 + i * 1.3) > 0.75 ? -1 : 0;
        o.skin = st->skin; o.hair = st->hair; o.long_hair = st->long_hair; o.jacket = J;
        o.pizz = has(f, 'z'); o.bells = has(f, 'l'); o.hpsi = hpsi;
        player(st->k, st->x, st->y + bob, &o);
    }
    /* soloists stand through any piece that has them, and sing in the movements that call for them */
    if (has(p->all, 'g')) {
        static const uint8_t SX[3] = {114, 84, 123};
        for (int i = 0; i < p->nvoice; i++) singer(SX[i], CY + 2, p->voice[i], S->beats, playing && has(f, 'g'), i);
    }
    if (p->soloist) {
        const bool sp = playing && has(f, 'v');
        const double ss = jsin(S->beats * PI * 2);
        if (p->soloist == SOL_PNO) {
            rect(64, CY + 9, 84, CY + 11, C_K); line(66, CY + 9, 82, CY + 3, C_G1); line(82, CY + 3, 84, CY + 9, C_G1);
            line(65, CY + 12, 65, CY + 15, C_K); line(83, CY + 12, 83, CY + 15, C_K); rect(84, CY + 9, 86, CY + 9, C_W);
            const Look o = {.skin = RGB(255, 170, 170), .hair = RGB(85, 0, 0), .jacket = C_K};
            body(88, CY + 6, &o); rect(88, CY + 15, 92, CY + 15, C_WD);
            if (sp) { put(87, CY + (ss > 0 ? 9 : 10), RGB(255, 170, 170)); put(86, CY + (ss > 0 ? 10 : 9), RGB(255, 170, 170)); }
        } else if (p->soloist == SOL_VN) {
            standing(84, CY + 2, RGB(255, 170, 85), C_K, RGB(0, 85, 85), true, sp ? S->beats * 2 : 0, false);
        } else {
            chair(84, CY + 5);
            const Look o = {.play = sp, .s = ss, .skin = RGB(255, 170, 170), .hair = RGB(170, 85, 0), .long_hair = true, .jacket = C_PLUM};
            player(K_VC, 84, CY + 5, &o);
        }
    }
    if (p->attrs & PA_LEAD) { podium(); standing(98, CY + 3, SKIN, RGB(85, 0, 0), RGB(170, 0, 0), true, playing ? S->beats : 0, false); }
    else conductor(S, playing);
}

/* ========================================================= audience ==== */
/* Seen from behind in three rows of red velvet seats. */
typedef struct { int16_t x; uint8_t y, id, hair, coat; bool bald; double seat, hat; } Patron;
static Patron AUD[90];
static bool s_aud_built;

static void build_audience(void) {
    if (s_aud_built) return;
    s_aud_built = true;
    static const uint8_t HR[7] = {RGB(0, 0, 0), RGB(85, 0, 0), RGB(170, 85, 0), RGB(255, 255, 170), RGB(170, 170, 170), RGB(85, 85, 85), RGB(255, 170, 85)};
    static const uint8_t CO[8] = {RGB(0, 0, 85), RGB(85, 0, 85), RGB(0, 85, 85), RGB(85, 85, 85), RGB(85, 0, 0), RGB(0, 85, 0), RGB(170, 170, 170), RGB(170, 85, 0)};
    for (int r = 0; r < 3; r++) for (int i = 0; i < 30; i++) {
        Patron *a = &AUD[r * 30 + i];
        const int id = r * 40 + i;
        a->x = (int16_t)(-2 + i * 7 + (r == 1 ? 3 : 0)); a->y = (uint8_t)(160 + r * 6); a->id = (uint8_t)id;
        a->hair = HR[(int)jfloor(noise(id, 2, 0) * 7)]; a->coat = CO[(int)jfloor(noise(id, 3, 0) * 8)];
        a->bald = noise(id, 4, 0) > 0.9; a->seat = noise(id, 7, 3); a->hat = noise(id, 9, 0);
    }
}

static void hat(int H, int x, int y, int id) {
    if (H == HOL_HALLOWEEN) {
        rect(x - 1, y - 1, x + 5, y - 1, C_K); rect(x + 1, y - 3, x + 3, y - 2, C_K); put(x + 2, y - 5, C_K); put(x + 2, y - 4, C_K);
        line(x + 1, y - 2, x + 3, y - 2, C_PLUM);
    } else if (H == HOL_CHRISTMAS) {
        rect(x, y - 1, x + 4, y - 1, C_W); rect(x + 1, y - 3, x + 3, y - 2, C_R2); put(x + 4, y - 4, C_R2); put(x + 5, y - 4, C_W);
    } else if (H == HOL_NEWYEAR) {
        static const uint8_t PC[3] = {RGB(255, 0, 255), RGB(85, 170, 255), C_GL};
        const uint8_t c = PC[id % 3];
        rect(x + 1, y - 2, x + 3, y - 1, c); put(x + 2, y - 3, c); put(x + 2, y - 4, C_W); put(x + 2, y - 1, C_W);
    } else if (H == HOL_STPAT) {
        rect(x - 1, y - 1, x + 5, y - 1, C_GR0); rect(x + 1, y - 3, x + 3, y - 2, C_GR1); line(x + 1, y - 1, x + 3, y - 1, C_GL);
    }
}

static void draw_audience(const Scene *S) {
    build_audience();
    const double occ = S->type == T_PIECE ? 0.92 : S->type == T_TUNING ? 0.85 : 0.4;
    const bool house = S->playing;
    const bool surprise = S->playing && has(S->flags, 'u') && jmod(jfloor(S->beats), 16) == 0;
    const bool clap = S->type == T_INTERVAL && S->mm < MUSIC_MIN + 0.6, along = S->playing && has(S->flags, 'k');
    const bool fast = S->playing && S->mv->bpm > 110;
    const int H = S->hol;
    const bool hats = H == HOL_HALLOWEEN || H == HOL_CHRISTMAS || H == HOL_NEWYEAR || H == HOL_STPAT;
    rect(0, 159, 199, 176, C_K);
    for (int n = 0; n < 90; n++) {
        const Patron *a = &AUD[n];
        const int x = a->x, y = a->y;
        rect(x - 1, y + 4, x + 5, y + 7, house ? C_R0 : C_R1); put(x - 1, y + 4, house ? C_R1 : C_R2); put(x + 5, y + 4, C_R0);
        line(x - 1, y + 7, x + 5, y + 7, C_K);
        if (a->seat > occ) continue;
        const int dy = surprise ? -2 : (fast && a->id % 5 == 0 && jsin(S->beats * PI + a->id) > 0.3) ? -1 : 0, yy = y + dy;
        const uint8_t skin = SKIN;
        rect(x, yy + 2, x + 4, y + 3, a->coat); put(x + 2, yy + 2, C_G2);
        rect(x + 1, yy - 1, x + 3, yy + 1, a->bald ? skin : a->hair);
        if (a->bald) put(x + 2, yy - 1, C_CREAM);
        put(x, yy, skin); put(x + 4, yy, skin);
        if (house && !a->bald) put(x + 1, yy - 1, lt(a->hair));
        if (hats && a->hat < 0.45) hat(H, x, yy, a->id);
        const bool hands = clap ? noise(a->id, 2, (int)jfloor(S->t * 6)) > 0.5
                         : along ? (jmod(jfloor(S->beats), 2) == 0 && a->seat < 0.8) : false;
        if (hands) {
            put(x - 1, yy - 1, skin); put(x + 5, yy - 1, skin);
            if (along) { put(x, yy - 2, skin); put(x + 4, yy - 2, skin); }
        }
    }
    if (H == HOL_NEWYEAR && S->playing) {
        static const uint8_t CF[5] = {RGB(255, 0, 0), C_GL, RGB(85, 170, 255), C_W, RGB(255, 85, 255)};
        for (int i = 0; i < 22; i++) putd(noise(i, 1, 0) * 200, 84 + jmod(noise(i, 2, 0) * 76 + S->t * 14, 76), CF[i % 5]);
    }
}

/* =========================================================== chrome ==== */
/* Mission Control's hybrid chrome, rim in gold. The clock itself is the
 * watch's LECO, drawn by main.c after the frame buffer is released. */

static void battery(int x, int y, int pct) {
    const int w = 16, h = 10;
    const uint8_t c = C_G2;
    rect(x, y, x + w - 1, y + 1, c); rect(x, y + h - 2, x + w - 1, y + h - 1, c); rect(x, y, x + 1, y + h - 1, c);
    rect(x + w - 2, y, x + w - 1, y + h - 1, c); rect(x + w, y + 3, x + w + 1, y + h - 4, c);
    uint8_t fill = RGB(85, 255, 85);
    if (pct <= 20) fill = RGB(255, 0, 0);
    else if (pct <= 40) fill = RGB(255, 255, 0);
    const int n = ((w - 6) * pct) / 100;
    if (n > 0) rect(x + 3, y + 3, x + 2 + n, y + h - 4, fill);
}
static void sun_glyph(int cx, int cy, bool rising) {
    disc(cx, cy, 6, C_K, false); disc(cx, cy, 5, RGB(255, 170, 0), false); disc(cx, cy, 3, RGB(255, 255, 0), false);
    const int ay = cy - 9;
    if (rising) { put(cx, ay, C_W); rect(cx - 1, ay + 1, cx + 1, ay + 1, C_W); }
    else { rect(cx - 1, ay, cx + 1, ay, C_W); put(cx, ay + 1, C_W); }
}

/* The mock-up's stand-in for LECO (5x7 cells of 5px), for the desktop check only. */
static void ld_clock(const char *s, int y) {
    const int S5 = 5;
    int w = 0;
    for (const char *p = s; *p; p++) { const int g = *p == ':' ? 10 : *p - '0'; w += (LD_W[g] + 1) * S5; }
    w -= S5;
    const int x0 = jround((SCR_W - w) / 2.0);
    for (int pass = 0; pass < 2; pass++) {
        int x = x0;
        for (const char *p = s; *p; p++) {
            const int g = *p == ':' ? 10 : *p - '0';
            for (int j = 0; j < 7; j++) for (int i = 0; i < LD_W[g]; i++) {
                if (!(LD_ROWS[g][j] & (1 << i))) continue;
                if (pass == 0) rect(x + i * S5 - 2, y + j * S5 - 2, x + i * S5 + S5 + 1, y + j * S5 + S5 + 1, C_K);
                else rect(x + i * S5, y + j * S5, x + i * S5 + S5 - 1, y + j * S5 + S5 - 1, C_W);
            }
            x += (LD_W[g] + 1) * S5;
        }
    }
}

static void chrome(const Scene *S) {
    rect(0, 0, 199, 13, C_K); rect(0, 13, 199, 13, GLOW);
    if (S->show_battery) {
        battery(3, 2, S->battery);
        char b[8];
        snprintf(b, sizeof b, "%d%%", S->battery);
        txt(b, 25, 2, C_W, 2);
    }
    txt(S->date_str, jround((SCR_W - tw(S->date_str, 2)) / 2.0), 2, C_W, 2);
    if (S->show_weather) txt_r(S->temp_str, SCR_W - 3, 2, C_W, 2);
    if (S->host_clock) ld_clock(S->clock_str, 20);
    rect(0, 207, 199, 227, C_K); rect(0, 207, 199, 207, GLOW);
    if (S->show_sun) {
        const int ty = 213;
        sun_glyph(10, ty + 5, true); txt(S->sr_str, 19, ty, RGB(255, 255, 85), 2);
        sun_glyph(SCR_W - 11, ty + 5, false); txt_r(S->ss_str, SCR_W - 20, ty, RGB(255, 170, 85), 2);
    }
}

/* ============================================================ frame ==== */

void render(uint8_t *fb, int stride, const Scene *S) {
    s_fb = fb; s_stride = stride;
    OY = 0; draw_wall(S);
    OY = -12; draw_stage(S); draw_orchestra(S); curtains(S);
    OY = 0; draw_audience(S); draw_panel(S); chrome(S);
}

/* ------------------------------------------------------- repertoire ---- */

bool piece_parse(const uint8_t *r, int len, int id, Piece *p) {
    int o = 0;
#define U8() (o < len ? r[o++] : 0)
    memset(p, 0, sizeof *p);
    p->id = id;
    p->size = U8(); p->attrs = U8(); p->soloist = U8(); p->choir = U8(); p->nvoice = U8();
    for (int i = 0; i < 3; i++) p->voice[i] = U8();
    if (p->nvoice > 3) p->nvoice = 3;
    p->band = 0; for (int i = 0; i < 4; i++) p->band |= (uint32_t)U8() << (8 * i);
    p->all = 0; for (int i = 0; i < 4; i++) p->all |= (uint32_t)U8() << (8 * i);
    p->dur = U8(); p->nm = U8();
    if (p->nm > PIECE_MAX_MV) p->nm = PIECE_MAX_MV;
    if (p->nm == 0 || p->dur == 0) return false;
    for (int k = 0; k < 3; k++) {
        int n = 0;
        while (o < len && r[o]) { if (n < PIECE_MAX_NAME - 1) p->name[k][n++] = (char)r[o]; o++; }
        o++;
    }
    for (int k = 0; k < p->nm; k++) {
        Movement *m = &p->m[k];
        m->min = U8(); m->bpm = U8();
        m->f = 0; for (int i = 0; i < 4; i++) m->f |= (uint32_t)U8() << (8 * i);
        int n = 0;
        while (o < len && r[o]) { if (n < PIECE_MAX_LABEL - 1) m->label[n++] = (char)r[o]; o++; }
        o++;
        if (m->min == 0) m->min = 1;
    }
#undef U8
    return true;
}
