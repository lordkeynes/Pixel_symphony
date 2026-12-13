/* Desktop build of the face, for checking it against the mock-up.
 *   cc -O2 -Isrc/c tests/host.c src/c/render.c src/c/schedule.c -o build/host
 *   build/host Y M D MINUTE out.ppm [plan]
 * MINUTE is the minute of the day and may carry a fraction (seconds/60).
 * With "plan" it prints the day's 24 pieces instead of drawing. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "scene.h"

static uint8_t *s_blob;
static long s_blob_len;

bool piece_load(int id, Piece *out) {
    if (id < 0 || id >= N_PIECES) return false;
    const uint8_t *h = s_blob + 2 + 4 * id;
    const uint32_t a = h[0] | h[1] << 8 | h[2] << 16 | (uint32_t)h[3] << 24;
    const uint32_t b = h[4] | h[5] << 8 | h[6] << 16 | (uint32_t)h[7] << 24;
    return piece_parse(s_blob + a, (int)(b - a), id, out);
}

static void fmt(double m, char *out) {
    int mi = ((int)m % 1440 + 1440) % 1440;
    sprintf(out, "%d:%02d", mi / 60, mi % 60);
}

int main(int argc, char **argv) {
    if (argc < 6) { fprintf(stderr, "usage: host Y M D MINUTE out.ppm [plan]\n"); return 2; }
    const char *bin = getenv("REPERTOIRE") ? getenv("REPERTOIRE") : "resources/data/repertoire.bin";
    FILE *f = fopen(bin, "rb");
    if (!f) { perror(bin); return 1; }
    fseek(f, 0, SEEK_END); s_blob_len = ftell(f); fseek(f, 0, SEEK_SET);
    s_blob = malloc(s_blob_len);
    if (fread(s_blob, 1, s_blob_len, f) != (size_t)s_blob_len) return 1;
    fclose(f);

    Date d = {atoi(argv[1]), atoi(argv[2]), atoi(argv[3])};
    const double m = atof(argv[4]);
    if (argc > 6 && !strcmp(argv[6], "plan")) {
        const Plan *pl = plan_for(d, -1, true);
        for (int h = 0; h < 24; h++) printf("%d %d %d\n", h, pl->piece[h], pl->why[h]);
        return 0;
    }
    static Piece piece;
    piece.id = -1;
    Scene S;
    memset(&S, 0, sizeof S);
    scene_compute(&S, d, m, -1, true, false, 0, 0, &piece);
    scene_pose(&S, false, 0);
    static const char *DAY[7] = {"SUN", "MON", "TUE", "WED", "THU", "FRI", "SAT"};
    static const char *MON[12] = {"JAN", "FEB", "MAR", "APR", "MAY", "JUN", "JUL", "AUG", "SEP", "OCT", "NOV", "DEC"};
    static const char *TEMP[4] = {"34^F", "58^F", "81^F", "55^F"};
    snprintf(S.date_str, sizeof S.date_str, "%s %d %s", DAY[weekday(days_from_civil(d.y, d.mo, d.d))], d.d, MON[d.mo - 1]);
    strcpy(S.temp_str, TEMP[S.season]);
    fmt(S.sr, S.sr_str); fmt(S.ss, S.ss_str); fmt(m, S.clock_str);
    S.battery = 80; S.show_battery = S.show_weather = S.show_sun = S.host_clock = true;

    static uint8_t fb[SCR_W * SCR_H];
    memset(fb, 0xC0, sizeof fb);
    render(fb, SCR_W, &S);
    FILE *o = fopen(argv[5], "wb");
    fprintf(o, "P6\n%d %d\n255\n", SCR_W, SCR_H);
    for (int i = 0; i < SCR_W * SCR_H; i++) {
        const uint8_t c = fb[i];
        const uint8_t rgb[3] = {(uint8_t)(((c >> 4) & 3) * 85), (uint8_t)(((c >> 2) & 3) * 85), (uint8_t)((c & 3) * 85)};
        fwrite(rgb, 1, 3, o);
    }
    fclose(o);
    printf("%d %s %s\n", piece.id, piece.name[0], S.type == T_PIECE ? S.mv->label : "-");
    return 0;
}
