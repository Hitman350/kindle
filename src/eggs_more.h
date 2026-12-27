/* Hidden surprises on pages 2 and 3, five on each. page_match(), page_tech() and their helpers call these. */
enum { BOARD = 1, PICK = 2, CROWN = 4, TYPED = 8, SPLAT = 16, CRASH = 32, LEET = 64, DUCKS = 128, DOG = 256, BUG = 512, CINEMA = 1024 };
static int side = 1, slot, champion;        /* which score, fixture and league was tapped */
static float bug_x = 700, bug_y = 500;
static long squashed;                       /* the hour in which the bug was squashed */
static int bugs = 99;

static int extras(time_t now) {
    if (test_eggs >= 0) return test_eggs;
    const long hour = (long)((now + IST) / 3600);
    const struct tm t = ist(now);
    int e = 0;
    for (int i = BOARD_T; i < TIMERS; i++) if (now < ends[i]) e |= 1 << (i - BOARD_T);
    if (t.tm_hour == 13 && t.tm_min == 37) e |= LEET;
    if (hour % 2 == 0) e |= DUCKS;
    if (mix((unsigned)hour + 100) % 5 == 0) e |= DOG;
    if (mix((unsigned)hour + 200) % 3 == 0 && squashed != hour) e |= BUG;
    if (mix((unsigned)hour + 300) % 4 == 0) e |= CINEMA;
    return e;
}

/* ---------- Page 2 ---------- */

/* Walking left, feet at y */
static void duck(float x, float y, float k) {
    static const float body[] = {-32, -26, -8, -28, 16, -30, 40, -46, 34, -18, 14, -8, -12, -8, -32, -14};
    cut();
    blob(x, y, k, body, 8, WHITE);
    line(x - 24 * k, y - 18 * k, x - 28 * k, y - 48 * k, 13 * k, WHITE);
    disc(x - 29 * k, y - 52 * k, 13 * k, WHITE);
    path_begin(); path_move(); path_to(x - 38 * k, y - 59 * k); path_to(x - 60 * k, y - 48 * k); path_to(x - 38 * k, y - 45 * k); path_fill(WHITE);
    for (int i = 0; i < 2; i++) {
        float f = (float)(i ? 10 : -8);
        line(x + 2 * k, y - 10 * k, x + f * k, y - 2 * k, 4 * k, WHITE); line(x + f * k, y - 2 * k, x + (f - 10) * k, y - 2 * k, 4 * k, WHITE);
    }
    paste(WHITE, BLACK, 0);
    disc(x - 32 * k, y - 55 * k, 2.8f * k, BLACK);
    for (int i = 0; i < 2; i++) line(x + (float)(-4 + i * 4) * k, y - (float)(21 - i * 4) * k, x + (float)(22 - i * 4) * k, y - (float)(24 - i * 5) * k, 2 * k, 140);
}

/* One duck for each batter who was out for 0 */
static void ducks(const char *const *in, int n, float left) {
    char who[60], t[120];
    int d = 0;
    for (int i = 0; i < n; i++) for (const char *e = jfirst(jget(in[i], "batting")); e; e = jnext(e)) {
        if (jnum(e, "r", 1) != 0 || !jget(e, "dismissal-text") || !*jstr(e, "dismissal-text", t, sizeof(t)) || strstr(t, "not out")) continue;
        if (!d++) jstr(jget(e, "batsman"), "name", who, sizeof(who));
    }
    if (!d) return;
    if (d == 1) snprintf(t, sizeof(t), "%s, out for a duck", who);
    else snprintf(t, sizeof(t), "%d out for a duck", d);
    const float end = 1032 - 72 * fminf(5, (float)d) - 12;
    if (text_width(&med, 30, t) > end - left) *t = 0;
    text(&med, 30, end, 72, 'r', t, GREY);
    for (int i = 0; i < d && i < 5; i++) duck(1002 - (float)i * 72, 72, .72f);
}

static void dog(void) {
    static const float body[] = {-50, -44, -20, -44, 16, -40, 44, -46, 54, -32, 38, -22, 14, -26, -18, -20, -44, -22};
    static const float legs[][6] = {{-40, -28, -62, -22, -78, -8}, {-34, -26, -50, -14, -66, -2}, {44, -34, 60, -20, 80, -16}, {40, -32, 50, -14, 70, -4}};
    const float x = 962, y = 76, k = .92f;
    cut();
    blob(x, y, k, body, 9, WHITE);
    line(x - 46 * k, y - 36 * k, x - 62 * k, y - 52 * k, 15 * k, WHITE);
    disc(x - 66 * k, y - 52 * k, 11 * k, WHITE);
    line(x - 68 * k, y - 49 * k, x - 87 * k, y - 45 * k, 10 * k, WHITE);
    path_begin(); path_move(); path_to(x - 66 * k, y - 60 * k); path_to(x - 46 * k, y - 62 * k); path_to(x - 56 * k, y - 48 * k); path_fill(WHITE);
    for (int i = 0; i < 4; i++) for (int s = 0; s < 4; s += 2) line(x + legs[i][s] * k, y + legs[i][s + 1] * k, x + legs[i][s + 2] * k, y + legs[i][s + 3] * k, 7 * k, WHITE);
    line(x + 48 * k, y - 40 * k, x + 72 * k, y - 58 * k, 6 * k, WHITE);
    paste(WHITE, BLACK, 0);
    disc(x - 68 * k, y - 55 * k, 2.4f * k, BLACK);
    disc(x - 96 * k, y - 44 * k, 9 * k, 150);
    line(x - 99 * k, y - 51 * k, x - 93 * k, y - 37 * k, 2, WHITE);
    text(&med, 30, 846, 72, 'r', "Dog stops play", GREY);
}

static void crown(float x, float y, float k) {
    static const float p[] = {-22, 0, -26, -24, -13, -12, 0, -30, 13, -12, 26, -24, 22, 0};
    path_begin(); path_move();
    for (int i = 0; i < 7; i++) path_to(x + p[i * 2] * k, y + p[i * 2 + 1] * k);
    path_fill(WHITE);
    for (int i = -1; i <= 1; i++) disc(x + (float)i * 26 * k, y - (i ? 26 : 32) * k, 4 * k, WHITE);
}
static void confetti(float x, float y, float w, float h) {
    unsigned r = 77;
    for (int i = 0; i < 70; i++) {
        r = mix(r + (unsigned)i);
        float px = x + (float)(r % 1000) / 1000 * w, py = y + (float)(r / 1000 % 1000) / 1000 * h, a = (float)(r / 1000000 % 314) / 100;
        line(px, py, px + 15 * cosf(a), py + 15 * sinf(a), 7, (int[]){0, 110, 190}[i % 3]);
    }
}

/* Sits between the two crests of a fixture and reaches for the winner: way -1 left, 1 right, 0 a draw */
static void octopus(float x, float y, int way) {
    static const float head[] = {0, -42, 26, -34, 35, -10, 25, 14, 0, 20, -25, 14, -35, -10, -26, -34};
    cut();
    blob(x, y, 1, head, 8, WHITE);
    for (int i = -4; i <= 4; i++) {
        if (!i) continue;
        const int reach = abs(i) == 4 && (!way || (i > 0) == (way > 0));
        for (int s = 0; s <= 30; s++) {
            float t = (float)s / 30, u = (float)i;
            if (reach) disc(x + copysignf(20 + 76 * t, u), y + 6 - 10 * sinf(t * 5), 7 - 3 * t, WHITE);
            else disc(x + u * (6 + 15 * t), y + 10 + 24 * sinf(t * 2) - (float)abs(i) * 3 * t, 6.5f - 3.5f * t, WHITE);
        }
    }
    paste(BLACK, WHITE, 3);
    for (int s = -1; s <= 1; s += 2) { disc(x + (float)s * 13, y - 8, 9, WHITE); disc(x + (float)(s * 13 + way * 4), y - 7, 4, BLACK); }
    sector(x, y + 2, 9, 12, 115, 245, WHITE);
}
static int octopus_says(const struct Football *g) {
    unsigned r = mix((unsigned)g->start + (unsigned)(g->id[0] * 31 + g->id[1])) % 9;
    return r < 1 ? 0 : r < 5 ? -1 : 1;
}

/* ---------- Page 3 ---------- */

/* Redraws a photo with letters, brighter spots getting denser ones */
static void typed_photo(int x, int y, int w, int h) {
    static const char ink[] = " .:-=+*xo%#&@";
    const int cw = 11, ch = 14, levels = (int)sizeof(ink) - 2;
    static uint8_t tone[200][200];
    for (int j = 0; j < h / ch; j++) for (int i = 0; i < w / cw; i++) {
        int sum = 0;
        for (int v = 0; v < ch; v++) for (int u = 0; u < cw; u++) sum += canvas[(y + j * ch + v) * W + x + i * cw + u];
        tone[j][i] = (uint8_t)(sum / (cw * ch));
    }
    rect((float)x, (float)y, (float)w, (float)h, BLACK);
    for (int j = 0; j < h / ch; j++) for (int i = 0; i < w / cw; i++) {
        char c[2] = {ink[(tone[j][i] * levels + 127) / 255], 0};
        if (*c != ' ') text(&bold, 19, (float)(x + i * cw) + (float)cw / 2, (float)(y + j * ch) + 12, 'c', c, 120 + tone[j][i] * 135 / 255);
    }
}

static void leet(char *s) {
    for (; *s; s++) { const char *a = strchr("aeiostAEIOST", *s); if (a) *s = "431057"[(a - "aeiostAEIOST") % 6]; }
}

/* The two walkers watch the main picture from the front row. x to x + w is the picture, y its lower edge. */
static void cinema(float x, float y, float w) {
    const float mid = x + w * .5f;
    cut();
    for (float sx = mid - 52 - 104 * 3; sx < x + w; sx += 104) {       /* seats */
        if (sx + 90 < x) continue;
        float a = fmaxf(sx - 45, x), b = fminf(sx + 45, x + w);
        rect(a, y - 34, b - a, 34, WHITE);
        if (sx - 45 >= x && sx + 45 <= x + w) { rect(sx - 33, y - 46, 66, 14, WHITE); disc(sx - 33, y - 34, 12, WHITE); disc(sx + 33, y - 34, 12, WHITE); }
    }
    disc(mid - 52, y - 76, 23, WHITE); rect(mid - 60, y - 60, 16, 20, WHITE);
    disc(mid + 52, y - 62, 18, WHITE); rect(mid + 46, y - 50, 12, 10, WHITE);
    path_begin(); path_move(); path_to(mid - 15, y - 78); path_to(mid + 15, y - 78); path_to(mid + 11, y - 40); path_to(mid - 11, y - 40); path_fill(WHITE);
    for (int i = 0; i < 5; i++) disc(mid - 12 + (float)i * 6, y - 81 - (float)(i % 2) * 6, 6, WHITE);
    line(mid + 34, y - 44, mid + 12, y - 70, 8, WHITE);
    paste(BLACK, WHITE, 3);
    for (int i = 0; i < 3; i++) line(mid - 8 + (float)i * 8, y - 74, mid - 6 + (float)i * 6, y - 46, 3, WHITE);
}

/* Somewhere new on the white part each minute */
static void bug(int left, int top, int bottom, time_t now) {
    unsigned r = mix((unsigned)(now / 60));
    const float x = bug_x = (float)left + 80 + (float)(r % 830), y = bug_y = (float)top + (float)(r / 1000 % (unsigned)(bottom - top)), a = (float)(r / 1000000 % 628) / 100, c = cosf(a), n = sinf(a);
    #define AT(u, v) x + (u) * c - (v) * n, y + (u) * n + (v) * c
    cut();
    for (int s = -1; s <= 1; s += 2) {
        const float f = (float)s;
        for (int i = -1; i <= 1; i++) {
            line(AT((float)i * 13, f * 12), AT((float)i * 21, f * 28), 4, WHITE);
            line(AT((float)i * 21, f * 28), AT((float)i * 27 - 4, f * 38), 3.5f, WHITE);
        }
        line(AT(32, f * 4), AT(46, f * 14), 3, WHITE);
    }
    path_begin(); path_move();
    for (int i = 0; i < 40; i++) path_to(AT(27 * cosf((float)i * .157f) - 4, 20 * sinf((float)i * .157f)));
    path_fill(WHITE);
    disc(AT(27, 0), 12, WHITE);
    paste(BLACK, WHITE, 4);
    line(AT(16, 0), AT(-30, 0), 2, WHITE);
    for (int s = -1; s <= 1; s += 2) { disc(AT(6, (float)s * 9), 4, WHITE); disc(AT(-12, (float)s * 8), 4, WHITE); }
    #undef AT
}
static void splat(void) {
    char s[40];
    static const float drop[] = {0, -40, 10, -18, 34, -26, 22, -4, 42, 10, 18, 14, 14, 38, -2, 20, -26, 32, -18, 8, -44, 2, -20, -10, -26, -32, -8, -18};
    cut(); blob(bug_x, bug_y, 1, drop, 14, WHITE); disc(bug_x + 50, bug_y - 26, 6, WHITE); disc(bug_x - 46, bug_y + 26, 5, WHITE); disc(bug_x + 32, bug_y + 40, 4, WHITE); paste(BLACK, WHITE, 4);
    snprintf(s, sizeof(s), "Bug fixed. %d to go.", bugs);
    const float w = text_width(&bold, 38, s) + 36, x = fminf(bug_x + 66, (float)W - 30 - w);
    const float y = bug_x + 66 > (float)W - 30 - w ? bug_y - 104 : bug_y - 28;
    rect(x - 3, y - 3, w + 6, 62, WHITE); rect(x, y, w, 56, BLACK);
    text(&bold, 38, x + w / 2, y + 41, 'c', s, WHITE);
}

static void crash(void) {
    const float x = turned ? 180 : 90, y = turned ? 330 : 420;
    memset(canvas, BLACK, sizeof(canvas));
    text(&med, 300, x - 14, y, 'l', ":(", WHITE);
    text_wrap(&med, 62, x, y + 130, 880, 74, 3, "This page ran into a problem and needs a cup of tea.", WHITE);
    text_wrap(&med, 40, x, y + 320, 880, 52, 3, "We're just finding some biscuits, and then we'll bring it back for you.", GREY);
    text(&bold, 62, x, y + 500, 'l', "42% complete", WHITE);
    text(&med, 34, x, y + 590, 'l', "Stop code: TAPPED_TOO_MANY_TIMES", GREY);
}
