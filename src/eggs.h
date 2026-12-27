/* Hidden surprises on page 1. eggs() decides which are out; scene() in dashboard.c calls the drawing functions. */
enum {
    RAIN = 1, MASKS = 2, FIREWORKS = 4, SHOOTING = 8, MISSING = 16, CHRISTMAS = 32, DIWALI = 64, BIRTHDAY = 128,
    UFO = 256, WHALE = 512, DINOSAUR = 1024, BALL = 2048, HOUSE = 4096,
    FLAT = 1 << 13, PUSH = 1 << 14, SHADES = 1 << 15, STARS = 1 << 16, DOOR = 1 << 17, PILE = 1 << 18, FUNNY = 1 << 19,
    JOG = 1 << 20, TEA = 1 << 21, CAMPFIRE = 1 << 22, CAT = 1 << 23, LAZY = 1 << 24, PARADE = 1 << 25, GHOST = 1 << 26,
    BOTTLE = 1 << 27, NOTE = 1 << 28, STADIUM = 1 << 29, FLAG = 1 << 30
};
static int test_eggs = -1;                  /* chosen by hand for a preview */

/* Surprises that were set off by a tap (or a wicket), and when each ends. A knocked digit lies flat, then gets pushed back up. */
enum { BALL_T, HOUSE_T, DOOR_T, SHADES_T, STARS_T, PILE_T, FUNNY_T, NOTE_T, FLAT_T, PUSH_T,
       BOARD_T, PICK_T, CROWN_T, TYPED_T, SPLAT_T, CRASH_T, LEET_T, TIMERS };      /* this line: pages 2 and 3, see eggs_more.h */
static const int timer_egg[TIMERS] = {BALL, HOUSE, HOUSE | DOOR, SHADES, STARS, PILE, FUNNY, NOTE, FLAT, PUSH};
static time_t ends[TIMERS];
static int fallen = 1, shape;               /* which digit was knocked over, which star picture is showing */
static long bottle_read;                    /* the day its note was read */

/* When the next of them ends, 0 if none is out */
static time_t next_end(time_t now) {
    time_t t = 0;
    for (int i = 0; i < TIMERS; i++) if (ends[i] > now && (!t || ends[i] < t)) t = ends[i];
    return t;
}
static void knock_over(int digit, time_t now) { fallen = digit; ends[FLAT_T] = now + 40; ends[PUSH_T] = now + 60; }

/* India is batting in a live match */
static int india_bats(void) {
    if (!have_hero || !hero.live) return 0;
    for (int i = 0; i < 2; i++) {
        if (strncmp(hero.code[i], "IND", 3) || !hero.score[i][0] || strcasestr(hero.status, "break")) continue;
        const char *need = strstr(hero.status, " need");
        return !hero.score[!i][0] || (need && !strncmp(hero.status, "India", 5));
    }
    return 0;
}
/* Called when scores arrive: a wicket of India's knocks a digit over */
static void watch_wickets(time_t now) {
    static char id[40];
    static int before;
    int down = 0;
    if (!have_hero || !hero.live) return;
    for (int i = 0; i < 2; i++) if (!strncmp(hero.code[i], "IND", 3)) { const char *w = strchr(hero.score[i], '/'); if (w) down = atoi(w + 1); }
    if (!strcmp(id, hero.id) && down > before) knock_over(1, now);
    snprintf(id, sizeof(id), "%s", hero.id);
    before = down;
}

/* days.txt lines: dd-mm or dd-mm-yyyy, then christmas, diwali or birthday, then perhaps a quote: text|author|work.
 * Returns the day's surprise. *line gets its quote, or NULL; free *buf after using it. */
static int special_day(time_t now, char **line, char **buf) {
    static const struct { const char *name; int egg; } kinds[] = {{"christmas", CHRISTMAS}, {"diwali", DIWALI}, {"birthday", BIRTHDAY}};
    struct tm t = ist(now);
    int found = 0;
    *line = NULL;
    *buf = read_file("days.txt", NULL);
    for (char *p = *buf ? strtok(*buf, "\n") : NULL; p; p = strtok(NULL, "\n")) {
        int d, m, y, n = 0;
        if (sscanf(p, "%d-%d%n", &d, &m, &n) != 2 || d != t.tm_mday || m != t.tm_mon + 1) continue;
        p += n;
        if (sscanf(p, "-%d%n", &y, &n) == 1) { if (y != t.tm_year + 1900) continue; p += n; }
        while (*p == ' ') p++;
        for (size_t i = 0; i < sizeof(kinds) / sizeof(kinds[0]); i++) {
            size_t len = strlen(kinds[i].name);
            if (strncmp(p, kinds[i].name, len)) continue;
            found |= kinds[i].egg;
            if (p[len] == ' ' && strchr(p, '|')) *line = p + len + 1;
        }
    }
    return found;
}

static unsigned mix(unsigned n) { n = (n ^ n >> 16) * 0x45d9f3bu; n = (n ^ n >> 16) * 0x45d9f3bu; return n ^ n >> 16; }

static int eggs(time_t now) {
    if (test_eggs >= 0) return test_eggs;
    struct tm t = ist(now);
    char *line, *buf;
    int e = special_day(now, &line, &buf), minute = t.tm_hour * 60 + t.tm_min, h12 = t.tm_hour % 12;
    free(buf);
    if (sky.ok && now - last_web < 6 * 3600) {
        if (sky.rain) e |= RAIN;
        if (sky.aqi > 150) e |= MASKS;
    }
    if (have_last && !strncmp(last_done.status, "India", 5) && strstr(last_done.status, " won") && now - last_done.start < 16 * 3600) e |= FIREWORKS;
    if (h12 == 11 && t.tm_min == 11) e |= SHOOTING;
    if (h12 == 4 && t.tm_min == 4) e |= MISSING;
    unsigned r = mix((unsigned)day_of(now));        /* about one day in 30, for 12 minutes between 8 am and 10 pm */
    int from = 480 + (int)(r / 90 % 828);
    if (r % 30 == 0 && minute >= from && minute < from + 12) e |= UFO << (r / 30 % 3);
    for (int i = 0; i < TIMERS; i++) if (now < ends[i]) e |= timer_egg[i];
    if (e & FLAT) e &= ~PUSH;
    if (e & PILE) e &= ~FUNNY;

    if (minute >= 360 && minute < 375) e |= JOG;
    if (minute >= 1020 && minute < 1035) e |= TEA;
    if (minute >= 1380 && minute < 1395) e |= CAMPFIRE;
    if (h12 == 0 && t.tm_min == 34) e |= PARADE;
    if (minute == 0) e |= GHOST;
    r = mix((unsigned)day_of(now) + 5000);          /* one evening in four, for 10 minutes between 7 and 10 */
    from = 1140 + (int)(r / 4 % 170);
    if (r % 4 == 0 && minute >= from && minute < from + 10) e |= CAT;
    r = mix((unsigned)((now + IST) / 3600) + 9000);     /* one hour in eight, for 3 minutes */
    from = (int)(r / 8 % 57);
    if (r % 8 == 0 && t.tm_min >= from && t.tm_min < from + 3 && !(e & (FLAT | PUSH))) e |= LAZY;
    if (t.tm_mday == 1 + (int)(mix((unsigned)(t.tm_year * 12 + t.tm_mon)) % 28) && bottle_read != day_of(now)) e |= BOTTLE;
    if (india_bats()) e |= STADIUM;
    if (t.tm_mon == 11 && t.tm_mday == 31) e |= FLAG;
    return e;
}

/* ---------- Cut-outs: drawn in white on black between cut() and paste(), then laid over the page ---------- */

static uint8_t under[PIXELS];
static void cut(void) { memcpy(under, canvas, sizeof(under)); memset(canvas, 0, sizeof(canvas)); }

/* Lays the cut-out down in ink with an edge around it, so it shows on any ground. With ink < 0 it is dark on light and light on dark. */
static void paste(int ink, int edge, int wide) {
    int x0 = W, x1 = -1, y0 = H, y1 = -1;
    for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) if (canvas[y * W + x]) {
        if (x < x0) x0 = x;
        if (x > x1) x1 = x;
        if (y < y0) y0 = y;
        y1 = y;
    }
    for (int y = y0 - wide; y <= y1 + wide; y++) for (int x = x0 - wide; x <= x1 + wide; x++) {
        if (x < 0 || y < 0 || x >= W || y >= H) continue;
        int most = 0, m = canvas[y * W + x];
        uint8_t *u = under + y * W + x;
        for (int j = -wide; j <= wide; j++) for (int i = -wide; i <= wide; i++)
            if (i * i + j * j <= wide * wide + 1 && x + i >= 0 && x + i < W && y + j >= 0 && y + j < H && canvas[(y + j) * W + x + i] > most)
                most = canvas[(y + j) * W + x + i];
        if (ink < 0) *u = (uint8_t)(*u + ((*u > 100 ? BLACK : WHITE) - *u) * m / 255);
        else { *u = (uint8_t)(*u + (edge - *u) * most / 255); *u = (uint8_t)(*u + (ink - *u) * m / 255); }
    }
    memcpy(canvas, under, sizeof(canvas));
}

/* A closed smooth shape through points given as x, y pairs */
static void blob(float x, float y, float k, const float *p, int n, int gray) {
    path_begin(); path_move();
    for (int i = 0; i < n; i++) {
        const float *a = p + (i + n - 1) % n * 2, *b = p + i * 2, *c = p + (i + 1) % n * 2, *d = p + (i + 2) % n * 2;
        for (int s = 0; s < 8; s++) {
            float t = (float)s / 8, v[2];
            for (int j = 0; j < 2; j++)
                v[j] = b[j] + .5f * t * (c[j] - a[j] + t * (2 * a[j] - 5 * b[j] + 4 * c[j] - d[j] + t * (3 * (b[j] - c[j]) + d[j] - a[j])));
            path_to(x + v[0] * k, y + v[1] * k);
        }
    }
    path_fill(gray);
}

/* ---------- In the sky, behind the time ---------- */

/* India won: new bursts every minute */
static void fireworks(time_t now) {
    unsigned r = mix((unsigned)(now / 60));
    const float right = turned ? 1200 : 840;
    for (int b = 0; b < 5; b++) {
        static const float at[5][3] = {{.13f, 330, 150}, {.38f, 290, 130}, {.65f, 250, 170}, {.9f, 320, 160}, {.5f, 440, 140}};
        r = mix(r + 7);
        float x = at[b][0] * (float)W + (float)(r % 60) - 30, y = lay(at[b][1]) + (float)(r / 60 % 50) - 25, size = at[b][2] * (.8f + (float)(r / 3000 % 40) / 100);
        int arms = 18 + (int)(r / 200000 % 3) * 5;
        for (int i = 0; i < arms; i++) for (int s = 0; s < 9; s++) {
            float a = 360.f * (float)i / (float)arms, u = .22f + .78f * (float)s / 8, fall = u * u * size * .16f;
            float px = polx(x, size * u, a), py = poly_(y, size * u, a) + fall;
            if (py > lay(turned ? 246 : 232) || (px > (turned ? 1180 : 690) && px < right && py > 20)) disc(px, py, 1.2f + 3 * u * u, 90 + (int)(165 * u));     /* clear of the words */
        }
    }
}

static void shooting_star(int ink) {
    float x = turned ? 1320 : 960, y = lay(turned ? 330 : 262), dx = turned ? 250 : 330, dy = 88;
    path_begin(); path_move();
    path_to(x, y - 5); path_to(x + 5, y + 3); path_to(x - dx, y - dy);
    path_fill(ink);
    path_begin(); path_move();
    for (int i = 0; i < 8; i++) path_to(polx(x, i % 2 ? 6 : 24, (float)i * 45), poly_(y, i % 2 ? 6 : 24, (float)i * 45));
    path_fill(ink);
}

static void balloons(void) {
    static const float at[6][3] = {{.1f, 300, 42}, {.27f, 290, 34}, {.46f, 284, 44}, {.6f, 300, 32}, {.79f, 254, 40}, {.93f, 316, 36}};
    for (int i = 0; i < 6; i++) {
        float x = at[i][0] * (float)W, y = lay(at[i][1]), r = at[i][2];
        cut();
        for (int s = 0; s < 14; s++) line(x + 7 * sinf((float)s * .7f), y + r * 1.2f + (float)s * 9, x + 7 * sinf((float)(s + 1) * .7f), y + r * 1.2f + (float)s * 9 + 10, 2.5f, WHITE);
        path_begin(); path_move(); path_to(x, y + r * 1.12f); path_to(x - 8, y + r * 1.4f); path_to(x + 8, y + r * 1.4f); path_fill(WHITE);
        path_begin(); path_move();
        for (int a = 0; a < 60; a++) { float c = cosf((float)a * .10472f), n = sinf((float)a * .10472f); path_to(x + r * c * (1 - .1f * n), y + r * 1.18f * n); }
        path_fill(WHITE);
        paste(i % 2 ? 60 : 150, i % 2 ? WHITE : BLACK, 3);
        sector(x, y, r * .66f, r * .8f, 290, 340, WHITE);
    }
}

static void deer(float x, float y, float k) {
    static const float body[] = {-17, -3, -8, -7, 6, -6, 13, -14, 17, -21, 23, -20, 27, -16, 20, -13, 17, -4, 12, 5, 0, 5, -14, 6};
    blob(x, y, k, body, 12, WHITE);
    static const float legs[][6] = {{-13, 3, -20, 10, -27, 11}, {-10, 4, -14, 13, -21, 17}, {11, 2, 20, 6, 25, 1}, {9, 4, 17, 11, 24, 10}, {17, -20, 13, -28, 15, -34}, {19, -20, 20, -28, 25, -32}, {14, -27, 9, -30, 8, -34}, {20, -27, 24, -27, 27, -25}};
    for (int i = 0; i < 8; i++) for (int s = 0; s < 4; s += 2)
        line(x + legs[i][s] * k, y + legs[i][s + 1] * k, x + legs[i][s + 2] * k, y + legs[i][s + 3] * k, i < 4 ? 2.6f * k : 1.6f * k, WHITE);
    line(x - 16 * k, y - 3 * k, x - 21 * k, y - 7 * k, 2.5f * k, WHITE);
}

/* The sleigh crosses the moon again and again, a little further each minute */
static void sleigh(int mx, int my, time_t now) {
    float x = (float)mx + (float)(now / 60 % 16 - 8) * 5, y = (float)my + 4, k = .82f;
    cut();
    static const float hull[] = {-112, -10, -104, -12, -98, 2, -72, 2, -64, -10, -58, -8, -60, 10, -72, 17, -100, 17, -110, 8};
    blob(x, y, k, hull, 10, WHITE);
    line(x - 112 * k, y + 25 * k, x - 58 * k, y + 25 * k, 3 * k, WHITE);
    line(x - 58 * k, y + 25 * k, x - 49 * k, y + 17 * k, 3 * k, WHITE);
    line(x - 98 * k, y + 16 * k, x - 98 * k, y + 25 * k, 3 * k, WHITE);
    line(x - 72 * k, y + 16 * k, x - 72 * k, y + 25 * k, 3 * k, WHITE);
    disc(x - 98 * k, y - 8 * k, 14 * k, WHITE);                     /* the sack */
    disc(x - 78 * k, y - 4 * k, 10 * k, WHITE);                     /* Santa */
    disc(x - 76 * k, y - 18 * k, 6 * k, WHITE);
    path_begin(); path_move(); path_to(x - 83 * k, y - 21 * k); path_to(x - 70 * k, y - 22 * k); path_to(x - 86 * k, y - 34 * k); path_fill(WHITE);
    line(x - 72 * k, y - 7 * k, x - 60 * k, y - 12 * k, 4 * k, WHITE);
    line(x - 60 * k, y - 12 * k, x + 66 * k, y - 16 * k, 1.6f * k, WHITE);
    for (int i = 0; i < 3; i++) deer(x + (float)(-22 + i * 46) * k, y - (float)(i * 3) * k, k * .92f);
    paste(-1, 0, 0);
}

static void cricket_ball(float x, float y) {
    const float r = 62;
    disc(x, y, r + 7, BLACK);
    for (int j = -62; j <= 62; j++) for (int i = -62; i <= 62; i++) {
        float d = sqrtf((float)(i * i + j * j)), lit = fmaxf(0, 1 - hypotf((float)i + 22, (float)j + 24) / 105);
        if (d < r) canvas[((int)y + j) * W + (int)x + i] = (uint8_t)((45 + 130 * lit) * fminf(1, r - d));
    }
    for (int s = -1; s <= 1; s++) for (int t = -20; t < 20; t++) {      /* the seam, leaning, with stitches on both sides */
        float a0 = (float)t * .0635f, a1 = a0 + .0635f, off = (float)s * 9, c = .5f, n = .866f, u0 = off + 14 * cosf(a0), v0 = 60 * sinf(a0), u1 = off + 14 * cosf(a1), v1 = 60 * sinf(a1);
        if (hypotf(u0, v0) > r - 3 || hypotf(u1, v1) > r - 3) continue;
        if (!s) line(x + u0 * n - v0 * c, y + u0 * c + v0 * n, x + u1 * n - v1 * c, y + u1 * c + v1 * n, 2.5f, WHITE);
        else if (t % 2) line(x + (u0 - 4) * n - v0 * c, y + (u0 - 4) * c + v0 * n, x + (u0 + 4) * n - v0 * c, y + (u0 + 4) * c + v0 * n, 2.5f, WHITE);
    }
}

/* ---------- On the hills ---------- */

static void ufo(int day) {
    float x = .8f * (float)W, y = lay(690), low = far_hill(x) + 6;
    for (int j = (int)y; j < (int)low; j++) {
        float half = 20 + 46 * ((float)j - y) / (low - y);
        for (int i = (int)(x - half); i <= (int)(x + half); i++) {
            uint8_t *p = canvas + j * W + i;
            *p = (uint8_t)(*p + ((day ? 255 : 230) - *p) * .75f * fminf(1, half - fabsf((float)i - x)));
        }
    }
    cut();
    disc(x, y - 9, 21, WHITE);
    path_begin(); path_move();
    for (int a = 0; a < 60; a++) path_to(x + 58 * cosf((float)a * .10472f), y + 13 * sinf((float)a * .10472f));
    path_fill(WHITE);
    paste(BLACK, WHITE, 3);
    for (int i = -2; i <= 2; i++) disc(x + (float)i * 21, y + 3 - (float)(i * i), 3.6f, WHITE);
    sector(x, y - 9, 12, 16, 300, 350, WHITE);
}

static void whale(void) {
    static const float back[] = {-88, 60, -84, 6, -62, -20, -20, -30, 24, -18, 60, 14, 78, 60};
    static const float tail[] = {104, 60, 106, 10, 100, -14, 78, -30, 74, -44, 96, -38, 111, -24, 124, -40, 146, -46, 143, -32, 122, -14, 118, 10, 122, 60};
    float x = .74f * (float)W, y = far_hill(x) - 22, k = turned ? .85f : 1;
    cut();
    blob(x, y, k, back, 7, WHITE);
    blob(x, y, k, tail, 13, WHITE);
    for (int s = -1; s <= 1; s += 2) for (int i = 0; i < 9; i++) {
        float t = (float)i / 8;
        disc(x - 46 * k + (float)s * 26 * t * k, y + (-32 - 44 * sinf(t * 2.2f)) * k, (4.5f - 2 * t) * k, WHITE);
    }
    paste(BLACK, WHITE, 3);
    disc(x - 64 * k, y + 2 * k, 3.5f * k, WHITE);
}

static void dinosaur(void) {
    static const float body[] = {-120, 20, -84, 2, -56, -26, -22, -38, 14, -34, 36, -48, 48, -76, 56, -94, 72, -100, 90, -92, 90, -84, 72, -80, 66, -64, 58, -34, 44, -8, 20, 4, -30, 4, -62, 6, -90, 16};
    float x = .78f * (float)W, k = turned ? .8f : 1, y = far_hill(x) - 24 * k;
    cut();
    blob(x, y, k, body, 19, WHITE);
    for (int i = 0; i < 4; i++) line(x + (float)((int[]){-50, -28, 14, 34}[i]) * k, y - 10 * k, x + (float)((int[]){-54, -26, 12, 38}[i]) * k, y + 40 * k, 15 * k, WHITE);
    paste(BLACK, WHITE, 3);
    disc(x + 74 * k, y - 91 * k, 3 * k, WHITE);
}

static void haunted_house(int open) {
    float x = .25f * (float)W, y = far_hill(x) + 10, k = turned ? .62f : .74f;
    cut();
    static const float walls[] = {-46, 0, -46, -52, -54, -50, -28, -82, -2, -52, 6, -52, 6, -96, 0, -96, 20, -136, 40, -96, 34, -96, 34, 0};
    path_begin(); path_move();
    for (int i = 0; i < 12; i++) path_to(x + walls[i * 2] * k, y + walls[i * 2 + 1] * k);
    path_fill(WHITE);
    rect(x - 16 * k, y - 84 * k, 9 * k, 24 * k, WHITE);
    line(x + 20 * k, y - 134 * k, x + 20 * k, y - 150 * k, 2.5f * k, WHITE);
    line(x + 62 * k, y + 4 * k, x + 66 * k, y - 44 * k, 5 * k, WHITE);              /* a bare tree */
    line(x + 65 * k, y - 28 * k, x + 80 * k, y - 46 * k, 3 * k, WHITE);
    line(x + 65 * k, y - 36 * k, x + 52 * k, y - 56 * k, 3 * k, WHITE);
    line(x + 66 * k, y - 42 * k, x + 72 * k, y - 62 * k, 3 * k, WHITE);
    paste(BLACK, 190, 2);
    if (open) { path_begin(); path_move(); path_to(x - 34 * k, y - 12 * k); path_to(x - 34 * k, y - 36 * k); arc_pts(x - 25 * k, y - 36 * k, 9 * k, 270, 450); path_to(x - 16 * k, y - 12 * k); path_fill(WHITE); }
    rect(x + 13 * k, y - 84 * k, 14 * k, 20 * k, WHITE);                            /* one lit window */
    rect(x + 19 * k, y - 84 * k, 2 * k, 20 * k, BLACK);
    rect(x + 13 * k, y - 75 * k, 14 * k, 2 * k, BLACK);
}

/* ---------- With the walkers ---------- */

static void lamps(void) {
    for (int i = 0; i < 6; i++) for (int s = -1; s <= 1; s += 2) {
        float v = 712 + 6 * (float)i * (float)i + 10 * (float)i, t = (v - 662) / 348, k = .35f + .75f * t, bend = (road_x(v + 1) - road_x(v - 1)) / 2 / squash;
        float x = road_x(v) + (float)s * ((4 + 78 * powf(t, 1.75f)) * sqrtf(1 + bend * bend) + 600 * expf((v - 1036) / 30) + 24 * k + 6), y = lay(v);
        const int far = (int)(46 * k);
        for (int j = -far; j <= far; j++) for (int i2 = -far; i2 <= far; i2++) {                    /* glow, only on dark ground */
            float d = 1 - hypotf((float)i2, (float)j) / (float)far;
            int px = (int)x + i2, py = (int)(y - 17 * k) + j;
            if (d <= 0 || px < 0 || px >= W) continue;
            uint8_t *q = canvas + py * W + px;
            *q = (uint8_t)fmaxf(*q, 190 * d * d);
        }
        cut();
        path_begin(); path_move(); arc_pts(x, y - 6 * k, 15 * k, 90, 270); path_fill(WHITE);
        paste(150, BLACK, 2);
        path_begin(); path_move(); path_to(x, y - 34 * k); path_to(x + 7 * k, y - 16 * k); path_to(x, y - 7 * k); path_to(x - 7 * k, y - 16 * k); path_fill(WHITE);
    }
}

/* The walkers climb the road all year: from the bottom on 1 January to the foot of the time on 31 December */
static float walk_foot(time_t now, float *size) {
    float up = (float)ist(now).tm_yday / 364;
    *size = 1 - .45f * up;
    return 936 - 228 * fminf(1, up);
}
static void santa_hat(float x, float y, float h) {
    float top = y - h * .97f, r = h * .13f;
    cut();
    path_begin(); path_move(); path_to(x - r, top); path_to(x + r, top); path_to(x + r * 1.5f, top - r * 2.4f); path_fill(WHITE);
    paste(110, WHITE, 2);
    disc(x + r * 1.5f, top - r * 2.4f, r * .5f, WHITE);
    line(x - r * 1.2f, top, x + r * 1.2f, top, r * .7f, BLACK);
    line(x - r * 1.05f, top, x + r * 1.05f, top, r * .45f, WHITE);
}

static void umbrella(float x, float y, float r, float hand) {
    line(x, y - 2, x, hand, 3.5f, WHITE);
    line(x, y - 2, x, hand, 2.2f, BLACK);
    cut();
    path_begin(); path_move();
    arc_pts(x, y, r, 270, 450);
    for (int i = 3; i >= 0; i--) for (int s = 6; s > 0; s--) {     /* scalloped edge */
        float a = (float)s / 6;
        path_to(x - r + ((float)i + a) * r / 2, y - r * .16f * sinf(a * (float)M_PI));
    }
    path_fill(WHITE);
    line(x, y - r - 6, x, y - r + 2, 3, WHITE);
    paste(BLACK, WHITE, 3);
    for (int i = -1; i <= 1; i++) line(x, y - r + 3, x + (float)i * r / 2, y - 3, 1.5f, 190);
}

/* Someone running up the road, or sitting by the fire facing right (way 1) or left (-1) */
static void runner(float x, float y, float h) {
    disc(x + h * .1f, y - h * .9f, h * .1f, WHITE);
    line(x + h * .07f, y - h * .8f, x - h * .02f, y - h * .42f, h * .17f, WHITE);
    line(x - h * .02f, y - h * .45f, x + h * .2f, y - h * .3f, h * .1f, WHITE); line(x + h * .19f, y - h * .33f, x + h * .12f, y - h * .04f, h * .09f, WHITE);
    line(x - h * .02f, y - h * .45f, x - h * .12f, y - h * .18f, h * .1f, WHITE); line(x - h * .1f, y - h * .2f, x - h * .36f, y - h * .2f, h * .09f, WHITE);
    line(x + h * .06f, y - h * .74f, x + h * .22f, y - h * .56f, h * .065f, WHITE); line(x + h * .21f, y - h * .55f, x + h * .34f, y - h * .7f, h * .065f, WHITE);
    line(x + h * .04f, y - h * .74f, x - h * .16f, y - h * .62f, h * .065f, WHITE); line(x - h * .15f, y - h * .63f, x - h * .22f, y - h * .46f, h * .065f, WHITE);
}
static void sitter(float x, float y, float h, float way) {
    disc(x, y - h * .6f, h * .1f, WHITE);
    line(x, y - h * .5f, x - way * h * .06f, y - h * .1f, h * .17f, WHITE);
    line(x - way * h * .04f, y - h * .1f, x + way * h * .2f, y - h * .24f, h * .09f, WHITE); line(x + way * h * .19f, y - h * .25f, x + way * h * .28f, y, h * .08f, WHITE);
    line(x, y - h * .42f, x + way * h * .24f, y - h * .34f, h * .065f, WHITE);
}

static void walkers(int e, time_t now) {
    float k, v = walk_foot(now, &k), y = lay(v), x = road_x(v), big = (turned ? 62 : 70) * k, small = (turned ? 38 : 43) * k;
    float ax = x - 22 * k, bx = x + 28 * k;
    if (e & PUSH) { x = (stood[fallen].x0 + stood[fallen].x1) / 2; ax = x - 20; bx = x + 34; y = (float)ground + 14; big = 74; small = 50; k = 1; }
    else if (e & CAMPFIRE) { ax = x - 42 * k; bx = x + 42 * k; }
    else if (e & MISSING) { ax = x - 56 * k; bx = x + 56 * k; small = big * .86f; }
    if (e & (PUSH | MISSING)) e &= ~(JOG | TEA | CAMPFIRE | RAIN);
    if (e & CAMPFIRE) e &= ~(RAIN | MASKS | CHRISTMAS);

    if (e & MISSING && !(e & PUSH)) {          /* they are carrying the 0 home */
        const float size = (turned ? 78 : 88) * k;
        cut();
        text_at(&archivo, size, x - size * .36f, y - big * .5f - size * .28f, 90, 1, "0", 1, WHITE);
        paste(BLACK, WHITE, 3);
    }
    cut();
    for (int i = 0; i < 2; i++) {
        float px = i ? bx : ax, h = i ? small : big, to = i ? -1 : 1;
        if (e & JOG) runner(px, y, h);
        else if (e & CAMPFIRE) sitter(px, y, h * 1.15f, to);
        else person(px, y, h, i && !(e & (TEA | MISSING)), WHITE);
        if (e & PUSH) for (int a = -1; a <= 1; a += 2) line(px, y - h * .74f, px + (float)a * h * .16f, y - h * 1.08f, h * .08f, WHITE);
        else if (e & MISSING) line(px, y - h * .72f, px + to * 24 * k, y - big * .5f, h * .08f, WHITE);
        if (e & TEA) {
            line(px, y - h * .7f, px + to * h * .26f, y - h * .62f, h * .065f, WHITE);
            rect(px + to * h * .3f - h * .07f, y - h * .74f, h * .14f, h * .14f, WHITE);
        }
    }
    paste(BLACK, WHITE, 2);
    if (e & TEA) for (int i = 0; i < 2; i++) {      /* steam */
        float h = i ? small : big, cx = (i ? bx : ax) + (i ? -1 : 1) * h * .3f;
        for (int j = 0; j < 7; j++) disc(cx + h * .04f * sinf((float)j * 1.1f), y - h * .82f - (float)j * h * .045f, fmaxf(1.4f, h * .025f), 120);
    }
    if (e & CAMPFIRE) {
        static const float flame[] = {0, -44, 7, -30, 15, -24, 16, -8, 8, 0, -8, 0, -16, -10, -12, -24, -5, -26};
        for (int j = -1; j <= 1; j += 2) line(x - 18 * k, y + (float)j * 4 * k - 2, x + 18 * k, y - (float)j * 4 * k - 2, 6 * k, BLACK);
        cut(); blob(x, y - 5 * k, k, flame, 9, WHITE); paste(120, BLACK, 2);
        blob(x, y - 5 * k, k * .5f, flame, 9, WHITE);
    }
    if (e & MASKS) for (int i = 0; i < 2; i++) {
        float h = i ? small : big, r = h * .1f;
        rect((i ? bx : ax) - r + (e & JOG ? h * .1f : 0), y - h * .895f, 2 * r, r * .55f, WHITE);
    }
    if (e & CHRISTMAS) { santa_hat(ax + (e & JOG ? big * .1f : 0), y, big); santa_hat(bx + (e & JOG ? small * .1f : 0), y, small); }
    if (e & RAIN) {
        float mid = (ax + bx) / 2;
        line(ax, y - big * .74f, mid, y - big * .64f, big * .065f, BLACK);
        umbrella(mid, y - big * (e & CHRISTMAS ? 1.4f : 1.08f), (bx - ax) * .5f + 24 * k, y - big * .58f);
    }
    if (e & FLAG && !(e & PUSH)) {
        cut();
        line(x + 58 * k, y, x + 58 * k, y - 92 * k, 5 * k, WHITE);
        path_begin(); path_move(); path_to(x + 58 * k, y - 92 * k); path_to(x + 112 * k, y - 76 * k); path_to(x + 58 * k, y - 58 * k); path_fill(WHITE);
        paste(BLACK, WHITE, 2);
    }
}

/* ---------- The time itself ---------- */

/* The knocked digit lies on the ground in front of its place */
static void lying_digit(int ink) {
    const struct Stood *d = stood + fallen;
    static uint8_t one[PIXELS];
    cut();
    text_at(d->font, d->size, d->x, d->y, d->angle, 1, &d->c, 1, WHITE);
    memcpy(one, canvas, sizeof(one));
    memcpy(canvas, under, sizeof(canvas));
    const float flat = .2f * squash;
    for (int j = 0; j < (int)(((float)ground - d->top) * flat); j++) for (int x = 0; x < W; x++) {
        int m = 0;
        for (int q = 0; q < 4; q++) m += one[(ground - 1 - (int)(((float)j + (float)q / 4) / flat)) * W + x];
        uint8_t *p = canvas + (ground + 4 + j) * W + x;
        *p = (uint8_t)(*p + (ink - *p) * (m / 4) / 255);
    }
}

/* Asleep on the flattest stretch along the top of the time */
static void cat(void) {
    int best = 9999, at = W / 2, on = ground;
    for (int x = 90; x < W - 90; x += 4) {
        int lo = 9999, hi = 0;
        for (int i = -44; i <= 44; i += 8) {
            int y = 0;
            while (y < ground && stones[y * W + x + i] < 128) y++;
            if (y < lo) lo = y;
            if (y > hi) hi = y;
        }
        if (hi - lo < best && hi < ground - 200 && (hi > (turned ? 190 : 292) || x > (turned ? 1250 : 740))) {        /* clear of the date and the battery */ best = hi - lo; at = x; on = hi; }
    }
    static const float body[] = {-56, -2, -54, -24, -34, -40, -6, -44, 22, -38, 34, -40, 34, -56, 44, -46, 56, -46, 66, -56, 66, -34, 62, -14, 50, -2, 10, 2, -30, 2};
    cut();
    blob((float)at, (float)on + 4, 1, body, 15, WHITE);
    for (int i = 0; i < 24; i++) disc((float)at - 52 - 7 * sinf((float)i / 7), (float)on - 6 + (float)i * 3.6f, 5.5f, WHITE);       /* its tail hangs down */
    paste(BLACK, WHITE, 3);
    for (int s = -1; s <= 1; s += 2) for (int i = -3; i < 3; i++)
        line((float)at + 49 + (float)s * 8 + (float)i * 1.6f, (float)on - 26 - .35f * (float)(i * i) + 3, (float)at + 49 + (float)s * 8 + (float)(i + 1) * 1.6f, (float)on - 26 - .35f * (float)((i + 1) * (i + 1)) + 3, 2, WHITE);
}

/* It rises between the hour and the minutes, and the digits hide the rest of it */
static void ghost(void) {
    const float x = colon_x, y = (float)ground - 330;
    static const float dots[3][3] = {{-15, -6, 6}, {15, -6, 6}, {0, 17, 8}};
    cut();
    path_begin(); path_move(); arc_pts(x, y, 50, 270, 450);
    for (int i = 0; i <= 24; i++) path_to(x + 50 - (float)i * 100 / 24, y + 74 + 9 * sinf((float)i * 1.05f));
    path_fill(WHITE);
    line(x - 42, y + 16, x - 74, y - 12, 15, WHITE); line(x + 42, y + 16, x + 74, y - 12, 15, WHITE);
    paste(205, BLACK, 4);
    for (int i = 0; i < 3; i++) disc(x + dots[i][0], y + dots[i][1], dots[i][2], BLACK);
}

/* 1, 2, 3 and 4 march over the far hill */
static void parade(void) {
    static Font *const type[4] = {&gloock, &archivo, &righteous, &rokkitt};
    const float size = turned ? 74 : 88;
    cut();
    for (int i = 0; i < 4; i++) {
        float x = (turned ? 930 : 690) + (float)i * size * .92f, foot = far_hill(x) + 3, w = size * .34f;
        text_at(type[i], size, x - w * .8f, foot - size * .27f, i % 2 ? 6 : -6, 1, &"1234"[i], 1, WHITE);
        line(x - w * .3f, foot - size * .32f, x - w * .8f, foot, 6, WHITE); line(x - w * .8f, foot - 2, x - w * .4f, foot - 2, 5, WHITE);
        line(x + w * .2f, foot - size * .32f, x + w * .5f, foot - size * .13f, 6, WHITE); line(x + w * .5f, foot - size * .13f, x + w * .85f, foot - size * .13f, 5, WHITE);
    }
    float x = (turned ? 930 : 690) + 4 * size * .92f - size * .15f, foot = far_hill(x);
    line(x, foot - 4, x, foot - size * 1.05f, 4, WHITE);
    path_begin(); path_move(); path_to(x, foot - size * 1.05f); path_to(x + size * .42f, foot - size * .9f); path_to(x, foot - size * .75f); path_fill(WHITE);
    paste(BLACK, WHITE, 3);
}

/* ---------- More for the sky ---------- */

/* Sunglasses and a smile */
static void shades(float x, float y) {
    for (int s = -1; s <= 1; s += 2) {
        path_begin(); path_move(); arc_pts(x + (float)s * 21, y - 13, 18, 90, 270); path_fill(BLACK);
        line(x + (float)s * 38, y - 12, x + (float)s * 52, y - 18, 4, BLACK);
        line(x + (float)s * 21 - 8, y - 9, x + (float)s * 21 - 1, y - 9, 3, WHITE);
    }
    line(x - 39, y - 13, x + 39, y - 13, 5, BLACK);
    sector(x, y + 2, 26, 31, 115, 245, BLACK);
}

/* The stars join up into a cricket bat, a rocket or a cat, where the moon was */
static void star_picture(void) {
    static const signed char bat[] = {-60,58, -22,78, 34,-22, 44,-40, 62,-74, 74,-68, 56,-32, 50,-14, -4,86, -22,78, 127,0, 72,40, 90,30, 104,44, 92,62, 74,56, 72,40};
    static const signed char rocket[] = {0,-88, 26,-46, 28,24, 54,62, 24,50, 0,56, -24,50, -54,62, -28,24, -26,-46, 0,-88, 127,0, -12,-18, 12,-18, 0,4, -12,-18, 127,0, -12,64, 0,92, 12,64};
    static const signed char kitty[] = {-46,-24, -50,-78, -22,-50, 22,-50, 50,-78, 46,-24, 26,8, 0,18, -26,8, -46,-24, 127,0, -26,8, -44,86, 44,86, 26,8, 127,0, 44,86, 82,64, 78,26};
    static const signed char *const all[3] = {bat, rocket, kitty};
    static const int count[3] = {sizeof(bat) / 2, sizeof(rocket) / 2, sizeof(kitty) / 2};
    const signed char *p = all[shape];
    float x = turned ? 822 : 757, y = turned ? 78 : 118, k = turned ? .74f : 1;
    for (int pass = 0; pass < 2; pass++) for (int i = shape ? 0 : 1; i < count[shape]; i++) {
        if (p[i * 2] == 127) continue;
        float ax = x + p[i * 2] * k, ay = y + p[i * 2 + 1] * k;
        if (pass) disc(ax, ay, 5.5f, WHITE);
        else if (i + 1 < count[shape] && p[i * 2 + 2] != 127) line(ax, ay, x + p[i * 2 + 2] * k, y + p[i * 2 + 3] * k, 2, 165);
    }
}

/* Real eclipses, from scripts/make_eclipses.py: the dark disc in front of the sun ('s') or moon ('m'). dark is how much light stays, 0 to 1. */
static void eclipse(char kind, float cx, float cy, float radius, float dark, time_t now) {
    char *buf = read_file("eclipses.txt", NULL), k;
    float x, y, r, px = 0, py = 0;
    long t, before = 0;
    for (char *p = buf ? strtok(buf, "\n") : NULL; p; p = strtok(NULL, "\n")) {
        if (sscanf(p, "%c %ld %f %f %f", &k, &t, &x, &y, &r) != 5) continue;
        if (k == kind && now >= before && now < t && t - before == 600) {
            float f = (float)(now - before) / 600, ex = cx + radius * (px + (x - px) * f), ey = cy - radius * (py + (y - py) * f);
            for (int j = (int)(cy - radius); j <= (int)(cy + radius); j++) for (int i = (int)(cx - radius); i <= (int)(cx + radius); i++) {
                float in = fminf(fminf(1, fmaxf(0, radius - hypotf((float)i - cx, (float)j - cy))), fminf(1, fmaxf(0, (radius * r - hypotf((float)i - ex, (float)j - ey)) / (dark > 0 ? 7 : 1))));
                uint8_t *q = canvas + j * W + i;
                *q = (uint8_t)((float)*q * (1 - in * (1 - dark)));
            }
        }
        before = t; px = x; py = y;
    }
    free(buf);
}

/* Floodlights rise behind the hills while India bats */
static void floodlights(int day) {
    for (int s = 0; s < 2; s++) {
        float x = (s ? .915f : .085f) * (float)W, y = lay(turned ? 330 : 252);
        cut();
        line(x, y, x, lay(640), 9, WHITE);
        for (int i = 0; i < 9; i++) line(x + (i % 2 ? 9 : -9), lay(620) - (float)i * 34, x + (i % 2 ? -9 : 9), lay(620) - (float)(i + 1) * 34, 2.5f, WHITE);
        paste(day ? 90 : 120, day ? WHITE : BLACK, 2);
        if (!day) for (int j = 0; j < 150; j++) for (int i = -150; i <= 150; i++) {
            float d = 1 - hypotf((float)i, (float)j) / 150;
            int px = (int)x + i, py = (int)y + j;
            if (d > 0 && px >= 0 && px < W) { uint8_t *q = canvas + py * W + px; *q = (uint8_t)fmaxf(*q, 120 * d * d); }
        }
        rect(x - 62, y - 22, 124, 50, day ? BLACK : 70);
        for (int i = 0; i < 10; i++) disc(x - 48 + (float)(i % 5) * 24, y - 9 + (float)(i / 5) * 24, 9, WHITE);
    }
}

/* ---------- More for the hills and the road ---------- */

#define PLANTED 20812           /* day number of 25 December 2026 */
static void branch(float x, float y, float len, float a, int depth, float leaf) {
    float x1 = x + len * sinf(a), y1 = y - len * cosf(a);
    line(x, y, x1, y1, fmaxf(1.6f, len * .16f), WHITE);
    if (len < 7 || !depth) { disc(x1, y1, leaf, WHITE); return; }
    branch(x1, y1, len * .74f, a - .48f, depth - 1, leaf);
    branch(x1, y1, len * .7f, a + .42f, depth - 1, leaf);
}
/* A seed that takes a year to become a tree */
static void tree(time_t now) {
    float age = fminf(1, fmaxf(0, (float)(day_of(now) - PLANTED) / 365)), x = .055f * (float)W, y = near_hill(x) + 4, k = turned ? .8f : 1;
    cut();
    if (age < .06f) {
        float h = 13 + 200 * age;
        line(x, y, x, y - h, 3, WHITE);
        for (int s = -1; s <= 1; s += 2) { path_begin(); path_move(); path_to(x, y - h + 2); path_to(x + (float)s * 7, y - h - 7); path_to(x + (float)s * 14, y - h - 5); path_to(x + (float)s * 8, y - h + 2); path_fill(WHITE); }
    } else branch(x, y, (10 + 22 * age) * k, -.04f, 1 + (int)(age * 4.5f), (3 + 5 * age) * k);
    paste(BLACK, WHITE, 1);
}

static float bottle_x(void) { return road_x(985) + (turned ? 100 : 84); }
static void bottle(void) {
    const float x = bottle_x(), y = lay(982), c = .94f, n = -.342f;       /* lying with its neck up to the right */
    static const float half[] = {-30, 11, 8, 11, 18, 5, 32, 5};
    #define AT(u, v) path_to(x + (u) * c - (v) * n, y + (u) * n + (v) * c)
    path_begin(); path_move();
    for (int i = 0; i < 4; i++) AT(half[i * 2], half[i * 2 + 1]);
    for (int i = 3; i >= 0; i--) AT(half[i * 2], -half[i * 2 + 1]);
    path_fill(BLACK);
    path_begin(); path_move(); AT(-26, 7); AT(6, 7); AT(15, 2.5f); AT(15, -2.5f); AT(6, -7); AT(-26, -7); path_fill(215);
    path_begin(); path_move(); AT(-20, 4); AT(4, 4); AT(4, -4); AT(-20, -4); path_fill(WHITE);
    for (int i = -1; i <= 1; i += 2) line(x - 20 * c - (float)i * 4 * n, y - 20 * n + (float)i * 4 * c, x + 4 * c - (float)i * 4 * n, y + 4 * n + (float)i * 4 * c, 1.5f, BLACK);
    #undef AT
}
