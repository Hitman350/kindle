/*
 * Desk dashboard. Three pages, changed by swiping sideways, and turned horizontal by swiping up or down: the time in a landscape, match centre, idea and tech.
 * Fills itself in over Wi-Fi. The power button returns to the stock UI.
 *
 *   dashboard <assets>                              run on the device
 *   dashboard <assets> out.pgm <unix time> <page> [turn [surprises]]   draw one page (1-3) to a file; turn 1 is horizontal,
 *                                                   surprises is a sum of the numbers at the top of eggs.h
 */
#define _GNU_SOURCE
#include <ctype.h>
#include <fcntl.h>
#include <linux/fb.h>
#include <linux/input.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>

#include "draw.h"
#include "mxcfb-kindle.h"

#define IST 19800
#define EXIT_TO_KINDLE 42
#define PAGES 3
#define GREY 150            /* quiet text on black */
#define DGREY 85            /* quiet text on white */

static const char *assets;
static Font med, semi, bold, roman, serif, gloock, righteous, archivo, rokkitt;
static volatile sig_atomic_t running = 1;
static void on_sigterm(int sig) { (void)sig; running = 0; }

/* ---------- Files and JSON ---------- */

static char *read_file(const char *name, size_t *len) {
    char path[512];
    snprintf(path, sizeof(path), "%s/dash/%s", assets, name);
    if (len) *len = 0;
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    rewind(f);
    char *buf = malloc((size_t)n + 1);
    size_t got = fread(buf, 1, (size_t)n, f);
    fclose(f);
    buf[got] = 0;
    if (len) *len = got;
    return buf;
}

static const char *ws(const char *p) { while (*p && isspace((unsigned char)*p)) p++; return p; }

/* Returns the position just after a value. Safe on text that has been cut short. */
static const char *skip(const char *p) {
    int depth = 0;
    p = ws(p);
    do {
        if (*p == '"') {
            for (p++; *p && *p != '"'; p++) if (*p == '\\' && p[1]) p++;
            if (*p) p++;
        } else if (*p == '{' || *p == '[') { depth++; p++; }
        else if (*p == '}' || *p == ']') { depth--; p++; }
        else if (depth) p++;
        else while (*p && !strchr(",}]", *p)) p++;
    } while (*p && depth > 0);
    return p;
}

/* Value of a key directly inside an object, or NULL */
static const char *jget(const char *o, const char *key) {
    if (!o || *(o = ws(o)) != '{') return NULL;
    size_t n = strlen(key);
    for (o = ws(o + 1); *o == '"';) {
        const char *k = o + 1, *v = ws(skip(o));
        if (*v != ':') return NULL;
        v = ws(v + 1);
        if (!strncmp(k, key, n) && k[n] == '"') return *v ? v : NULL;
        o = ws(skip(v));
        if (*o != ',') return NULL;
        o = ws(o + 1);
    }
    return NULL;
}
static const char *jfirst(const char *a) { if (!a || *(a = ws(a)) != '[') return NULL; a = ws(a + 1); return *a && *a != ']' ? a : NULL; }
static const char *jnext(const char *e) { e = ws(skip(e)); return *e == ',' ? ws(e + 1) : NULL; }
static double jnum(const char *o, const char *key, double def) {
    const char *v = jget(o, key);
    if (v && *v == '"') v++;
    return v && (isdigit((unsigned char)*v) || *v == '-') ? atof(v) : def;
}

static char *put_utf8(char *o, unsigned c) {
    if (c < 0x80) *o++ = (char)c;
    else if (c < 0x800) { *o++ = (char)(0xC0 | c >> 6); *o++ = (char)(0x80 | (c & 63)); }
    else if (c < 0x10000) { *o++ = (char)(0xE0 | c >> 12); *o++ = (char)(0x80 | (c >> 6 & 63)); *o++ = (char)(0x80 | (c & 63)); }
    return o;
}

/* Copies text, undoing JSON escapes and HTML entities */
static void clean(char *out, size_t cap, const char *s, const char *end) {
    static const struct { const char *name; char c; } ent[] = {{"&amp;", '&'}, {"&quot;", '"'}, {"&apos;", '\''}, {"&lt;", '<'}, {"&gt;", '>'}};
    char *o = out, *stop = out + cap - 4;
    while (s < end && o < stop) {
        if (*s == '\\' && s[1] == 'u' && end - s >= 6) {
            char hex[5] = {s[2], s[3], s[4], s[5], 0};
            o = put_utf8(o, (unsigned)strtoul(hex, NULL, 16));
            s += 6;
        } else if (*s == '\\' && s + 1 < end) { *o++ = s[1] == 'n' ? ' ' : s[1]; s += 2; }
        else if (*s == '&' && s[1] == '#') {
            char *e;
            unsigned c = (unsigned)(s[2] == 'x' ? strtoul(s + 3, &e, 16) : strtoul(s + 2, &e, 10));
            o = put_utf8(o, c);
            s = *e == ';' ? e + 1 : e;
        } else {
            size_t i, n = sizeof(ent) / sizeof(ent[0]);
            for (i = 0; i < n && strncmp(s, ent[i].name, strlen(ent[i].name)); i++) {}
            if (i < n) { *o++ = ent[i].c; s += strlen(ent[i].name); }
            else *o++ = *s++;
        }
    }
    *o = 0;
}
static const char *jstr(const char *o, const char *key, char *out, size_t cap) {
    const char *v = jget(o, key);
    out[0] = 0;
    if (v && *v == '"') clean(out, cap, v + 1, skip(v) - 1);
    return out;
}

/* ---------- Time ---------- */

static time_t parse_utc(const char *s) {
    struct tm t = {0};
    if (sscanf(s, "%d-%d-%dT%d:%d", &t.tm_year, &t.tm_mon, &t.tm_mday, &t.tm_hour, &t.tm_min) != 5) return 0;
    t.tm_year -= 1900;
    t.tm_mon--;
    return timegm(&t);
}
static struct tm ist(time_t t) { struct tm r; t += IST; gmtime_r(&t, &r); return r; }
static long day_of(time_t t) { return (long)((t + IST) / 86400); }
static void clock_text(char *out, size_t cap, time_t t) {
    struct tm r = ist(t);
    snprintf(out, cap, "%d:%02d %s", r.tm_hour % 12 ? r.tm_hour % 12 : 12, r.tm_min, r.tm_hour < 12 ? "am" : "pm");
}
static void day_text(char *out, size_t cap, time_t t, time_t now) {
    struct tm r = ist(t);
    long d = day_of(t) - day_of(now);
    if (d >= -1 && d <= 1) snprintf(out, cap, "%s", d < 0 ? "Yesterday" : d ? "Tomorrow" : "Today");
    else strftime(out, cap, "%a %-d %b", &r);
}

/* ---------- Cricket ---------- */

struct Cricket {
    char id[40], name[2][40], code[2][10], score[2][24], overs[2][16], status[120], series[100], type[8];
    time_t start;
    int live, done, rank;
};
static struct Cricket hero, next_up, last_done;    /* what to show, the next fixture, the last result */
static int have_hero, have_next, have_last;

/* "won by 5 wkts" reads better spelled out */
static const char *spell(const char *in, char *out, size_t cap) {
    char t[200];
    const char *w = strstr(in, "wkts");
    if (w) { snprintf(t, sizeof(t), "%.*swickets%s", (int)(w - in), in, w + 4); snprintf(out, cap, "%s", t); }
    return out;
}

static void read_cricket(time_t now) {
    char *buf = read_file("feeds/cricket", NULL), t[80], ms[12];
    have_hero = have_next = have_last = 0;
    struct Cricket live = {0};
    for (const char *e = jfirst(jget(buf, "data")); e; e = jnext(e)) {
        struct Cricket m = {0};
        for (int i = 0; i < 2; i++) {
            jstr(e, i ? "t2" : "t1", t, sizeof(t));
            char *b = strstr(t, " [");
            if (b) { *b = 0; snprintf(m.code[i], sizeof(m.code[i]), "%.*s", (int)strcspn(b + 2, "]"), b + 2); }
            else snprintf(m.code[i], sizeof(m.code[i]), "%.3s", t);
            snprintf(m.name[i], sizeof(m.name[i]), "%.39s", t);
            jstr(e, i ? "t2s" : "t1s", t, sizeof(t));          /* "169/5 (16.3)", or "246 & 150/1 (65.4)" in a Test */
            char *amp = strrchr(t, '&'), *last = amp ? amp + 2 : t, *o = strstr(last, " (");
            if (o) { *o = 0; snprintf(m.overs[i], sizeof(m.overs[i]), "%.*s", (int)strcspn(o + 2, ")"), o + 2); }
            snprintf(m.score[i], sizeof(m.score[i]), "%.23s", last);
        }
        jstr(e, "series", m.series, sizeof(m.series));
        for (int i = 0; i < 2; i++) {
            if (!strcmp(m.code[i], "IND")) m.rank = 3;
            else if (!strcmp(m.code[i], "INDW") && m.rank < 2) m.rank = 2;
        }
        if (!m.rank && strstr(m.series, "Indian Premier League")) m.rank = 1;
        if (!m.rank) continue;
        jstr(e, "id", m.id, sizeof(m.id));
        spell(jstr(e, "status", m.status, sizeof(m.status)), m.status, sizeof(m.status));
        jstr(e, "matchType", m.type, sizeof(m.type));
        jstr(e, "ms", ms, sizeof(ms));
        m.start = parse_utc(jstr(e, "dateTimeGMT", t, sizeof(t)));
        m.done = !strcmp(ms, "result");
        m.live = !strcmp(ms, "live") || (!m.done && (m.score[0][0] || m.score[1][0]));
        if (m.live) { if (m.rank > live.rank) live = m; }
        else if (m.done) { if (!have_last || m.start + m.rank * 21600 > last_done.start + last_done.rank * 21600) last_done = m, have_last = 1; }
        else if (m.start > now - 6 * 3600 && (!have_next || m.start < next_up.start)) next_up = m, have_next = 1;
    }
    free(buf);
    if (live.rank) hero = live, have_hero = 1;
    else if (have_next && (next_up.start - now < 5 * 3600 || !have_last)) hero = next_up, have_hero = 1;
    else if (have_last) hero = last_done, have_hero = 1;
}

/* Live scores are logged so the match centre can draw how each innings grew */
static void log_worm(void) {
    if (!have_hero || !hero.live) return;
    char path[512], last[2][64] = {"", ""}, row[2][64], ln[128];
    snprintf(path, sizeof(path), "%s/dash/feeds/worm", assets);
    FILE *f = fopen(path, "r");
    int same = 0;
    while (f && fgets(ln, sizeof(ln), f)) {
        if (!same) { same = 1; if (strncmp(ln, hero.id, strlen(hero.id))) break; continue; }
        int i = ln[0] - '0';
        if (i == 0 || i == 1) snprintf(last[i], sizeof(last[i]), "%.63s", ln);
    }
    int fresh = !f || !same || (fseek(f, 0, SEEK_SET), !fgets(ln, sizeof(ln), f)) || strncmp(ln, hero.id, strlen(hero.id));
    if (f) fclose(f);
    if (!(f = fopen(path, fresh ? "w" : "a"))) return;
    if (fresh) fprintf(f, "%s\n", hero.id);
    for (int i = 0; i < 2; i++) {
        if (!hero.score[i][0] || !hero.overs[i][0]) continue;
        snprintf(row[i], sizeof(row[i]), "%d %s %d %d\n", i, hero.overs[i], atoi(hero.score[i]),
                 strchr(hero.score[i], '/') ? atoi(strchr(hero.score[i], '/') + 1) : 10);
        if (fresh || strcmp(row[i], last[i])) fputs(row[i], f);
    }
    fclose(f);
}

/* ---------- Football ---------- */

struct Football { char comp[6], code[2][8], name[2][40]; int id[2], goals[2], live, done; time_t start; double pull; };
static struct Football games[200], season[2][160];   /* season: Premier League and La Liga, recent and coming weeks */
static int ngames, nseason[2];

static double club_pull(const char *c) {
    static const char *big[] = {"RMA", "FCB", "LIV", "ARS", "MCI", "MUN", "CHE", "PSG", "TOT", "ATL", "INT", "MIL", "JUV", "BVB", "NEW", "AVL"};
    for (size_t i = 0; i < sizeof(big) / sizeof(big[0]); i++) if (!strcmp(c, big[i])) return i < 7 ? 3 : 2;
    return 0;
}

static int read_games(const char *file, struct Football *g, int max) {
    char *buf = read_file(file, NULL), t[40];
    int n = 0;
    for (const char *e = jfirst(jget(buf, "matches")); e && n < max; e = jnext(e)) {
        struct Football m = {0};
        const char *ft = jget(jget(e, "score"), "fullTime");
        jstr(jget(e, "competition"), "code", m.comp, sizeof(m.comp));
        for (int i = 0; i < 2; i++) {
            const char *team = jget(e, i ? "awayTeam" : "homeTeam");
            jstr(team, "tla", m.code[i], sizeof(m.code[i]));
            jstr(team, "shortName", m.name[i], sizeof(m.name[i]));
            m.id[i] = (int)jnum(team, "id", 0);
            m.goals[i] = (int)jnum(ft, i ? "away" : "home", 0);
            m.pull += club_pull(m.code[i]);
        }
        m.pull += !strcmp(m.comp, "WC") || !strcmp(m.comp, "EC") ? 7 : !strcmp(m.comp, "CL") ? 3 : 0;
        m.start = parse_utc(jstr(e, "utcDate", t, sizeof(t)));
        jstr(e, "status", t, sizeof(t));
        m.live = !strcmp(t, "IN_PLAY") || !strcmp(t, "PAUSED");
        m.done = !strcmp(t, "FINISHED");
        if (m.code[0][0] && m.code[1][0] && (m.live || m.done || !strcmp(t, "TIMED") || !strcmp(t, "SCHEDULED"))) g[n++] = m;
    }
    free(buf);
    return n;
}

/* The week's matches, plus league fixtures further ahead for when a league is on a break */
static void load_games(void) {
    ngames = read_games("feeds/matches", games, 80);
    nseason[0] = read_games("feeds/seasonPL", season[0], 160);
    nseason[1] = read_games("feeds/seasonPD", season[1], 160);
    int week = ngames;
    for (int l = 0; l < 2; l++) for (int i = 0; i < nseason[l] && ngames < 200; i++) {
        struct Football *g = season[l] + i;
        int seen = g->done || g->live;
        for (int k = 0; k < week; k++) if (games[k].id[0] == g->id[0] && games[k].id[1] == g->id[1]) seen = 1;
        if (!seen) games[ngames++] = *g;
    }
}

static const char *comp_name(const char *c) {
    return !strcmp(c, "PL") ? "Premier League" : !strcmp(c, "PD") ? "La Liga" : !strcmp(c, "CL") ? "Champions League" : !strcmp(c, "WC") ? "World Cup" : "Euros";
}

/* ---------- Pieces shared by the pages ---------- */

/* Scoreboard number plates. Returns the x after the last one. */
static float plates(float x, float y, float w, float h, const char *s) {
    for (; *s; s++) {
        char c[2] = {*s, 0};
        if (*s == '/' || *s == ':') {
            text(&bold, h * .95f, x + w * .24f, y + h * .84f, 'c', c, WHITE);
            x += w * .5f;
            continue;
        }
        rect(x, y, w, h, WHITE);
        text(&bold, h * .95f, x + w / 2, y + h * .84f, 'c', c, BLACK);
        rect(x, y + h / 2 - 1, w, 2, 128);
        x += w + 5;
    }
    return x;
}

/* paper is the shade behind the crest. On black it gets a white disc. */
static void crest(int id, int x, int y, int size, int paper) {
    char name[40];
    size_t len;
    snprintf(name, sizeof(name), "crests/%d.png", id);
    char *d = read_file(name, &len);
    if (paper == BLACK) disc((float)x + (float)size / 2, (float)y + (float)size / 2, (float)size * .74f, WHITE);
    if (!d || !picture((uint8_t *)d, len, x, y, size, size, 0, paper ? paper : WHITE, 0))
        ring((float)x + (float)size / 2, (float)y + (float)size / 2, (float)size * .4f, 3, BLACK);
    free(d);
}

static void page_dots(int page, float mid, int ink, int paper) {
    for (int i = 0; i < PAGES; i++) {
        float x = mid + (float)(i - 1) * 26, y = (float)H - 15;
        disc(x, y, 6, ink);
        if (i != page) disc(x, y, 4, paper);
    }
}

/* Counts up at 6 am, 1 pm and 7 pm */
static long part_of_day(time_t t) {
    t += IST - 6 * 3600;
    long hour = t % 86400 / 3600;
    return t / 86400 * 3 + (hour >= 7) + (hour >= 13);
}

/* The current entry of a text file with n lines per entry. It changes three times a day. */
static char *current_lines(const char *file, int n, char **out, time_t now) {
    static char *ln[1500];
    char *buf = read_file(file, NULL);
    int c = 0;
    for (char *p = buf ? strtok(buf, "\n") : NULL; p && c < 1500; p = strtok(NULL, "\n")) ln[c++] = p;
    for (int i = 0; i < n; i++) out[i] = c >= n ? ln[part_of_day(now) % (c / n) * n + i] : "";
    return buf;         /* the lines point into it */
}

/* ---------- Clock ---------- */

struct Sky { int ok, aqi, rain; double temp; float rise, set; };
static struct Sky sky;
static time_t last_web;     /* when weather last arrived, 0 = not yet */

static void read_sky(time_t now) {
    char *w = read_file("feeds/weather", NULL), *a = read_file("feeds/air", NULL), t[40];
    memset(&sky, 0, sizeof(sky));
    sky.rise = 6.5f; sky.set = 18;
    const char *cur = jget(w, "current"), *day = jget(w, "daily");
    if (cur && day) {
        sky.ok = 1;
        sky.temp = jnum(cur, "temperature_2m", 0);
        const char *v;
        /* The forecast starts on the day it was fetched, so skip ahead if that was yesterday */
        long d0 = 0;
        if ((v = jfirst(jget(day, "time")))) { snprintf(t, sizeof(t), "%.10sT00:00", v + 1); d0 = day_of(parse_utc(t) - IST); }
        int off = day_of(now) - d0 == 1;
#define DAY(key) ((v = jfirst(jget(day, key))) && off && jnext(v) ? jnext(v) : v)
        int hh, mm;
        const char *u = DAY("sunrise");
        if (u && sscanf(u, "\"%*10sT%d:%d", &hh, &mm) == 2) sky.rise = (float)hh + (float)mm / 60;
        else if (u && strlen(u) > 16 && sscanf(u + 12, "%d:%d", &hh, &mm) == 2) sky.rise = (float)hh + (float)mm / 60;
        u = DAY("sunset");
        if (u && strlen(u) > 16 && sscanf(u + 12, "%d:%d", &hh, &mm) == 2) sky.set = (float)hh + (float)mm / 60;
#undef DAY
        /* Rain is likely this hour, or falling (codes 51 to 67, 80 to 82 and 95 up) */
        const char *p = jfirst(jget(jget(w, "hourly"), "precipitation_probability"));
        for (long h = off * 24 + (now + IST) % 86400 / 3600; p && h > 0; h--) p = jnext(p);
        int code = (int)jnum(cur, "weather_code", 0);
        sky.rain = (p && atoi(p) >= 50) || (code > 50 && code < 68) || (code > 79 && code < 83) || code > 94;
    }
    sky.aqi = (int)jnum(jget(a, "current"), "us_aqi", -1);
    free(w);
    free(a);
}

/* Degrees the moon is ahead of the sun: 0 new, 180 full */
static double moon_phase(time_t t) {
    double d = ((double)t - 946728000.0) / 86400, r = M_PI / 180;
    double Mp = (134.963 + 13.064993 * d) * r, F = (93.272 + 13.229350 * d) * r, g = (357.529 + 0.98560028 * d) * r, D = (297.850 + 12.190749 * d) * r;
    double sun = 280.459 + 0.98564736 * d + 1.915 * sin(g) + 0.020 * sin(2 * g);
    double lon = 218.316 + 13.176396 * d + 6.289 * sin(Mp) + 1.274 * sin(2 * D - Mp) + 0.658 * sin(2 * D) - 0.186 * sin(g) - 0.114 * sin(2 * F) + 0.214 * sin(2 * Mp);
    double e = fmod(lon - sun, 360);
    return e < 0 ? e + 360 : e;
}

#define MOON 124            /* size of the moon photograph, moon.raw */
static void moon(int cx, int cy, time_t t) {
    size_t len;
    char *d = read_file("moon.raw", &len);
    double e = moon_phase(t), k = cos(e * M_PI / 180);
    disc((float)cx, (float)cy, MOON / 2 + 7, BLACK);
    for (int j = 0; d && len == MOON * MOON && j < MOON; j++)
        for (int i = 0; i < MOON; i++) {
            double x = (i + .5) / (MOON / 2.0) - 1, y = (j + .5) / (MOON / 2.0) - 1, w = sqrt(fmax(0, 1 - y * y));
            if (x * x + y * y > 1) continue;
            double edge = e < 180 ? x - k * w : -k * w - x, lit = fmin(fmax(edge * 14 + .5, 0), 1);
            canvas[(cy - MOON / 2 + j) * W + cx - MOON / 2 + i] = (uint8_t)((double)(uint8_t)d[j * MOON + i] * (.16 + .84 * lit));
        }
    free(d);
}

/* ---------- Page 1: the time as mixed stones in a landscape lit by the real sun ---------- */

/* The scene is laid out for a vertical page. lay() moves those heights to the page in use. */
static int turned;          /* 0 vertical, 1 horizontal with the cable on the left, -1 with it on the right */
static int ground = 660;    /* the line the digits stand on */
static float squash = 1;    /* horizontal: less height for the hills and the road */
static float lay(float y) { return (float)ground + (y - 660) * (y > 660 ? squash : 1); }
static void set_turn(int t) {
    turned = t;
    W = t ? 1448 : 1072;
    H = t ? 1072 : 1448;
    ground = t ? 556 : 660;
    squash = t ? .82f : 1;
}
static uint8_t stones[PIXELS];       /* the digits alone, 0-255 */

struct Stone { Font *font; float angle, height; };      /* angle is clockwise */
struct Stood { Font *font; float size, x, y, angle, x0, x1, top; char c; };
static struct Stood stood[4];       /* where each digit was last drawn */
static float colon_x;
static float box_[4];       /* left, top, right, bottom of the last glyph measured */

/* Every digit has its own typeface by position, so only the digit that changes looks different each minute */
static float stone_size(const struct Stone *s, char c, float scale) {
    for (int pass = 0; pass < 2; pass++) {              /* measured far above the page, where nothing is drawn */
        char g[2] = {pass ? c : '0', 0};
        float size = pass ? box_[3] : 1000, a = pass ? s->angle : 0;
        text_at(s->font, size, 0, -9000, a, 1, g, 1, 0);
        float x0 = 1e9f, x1 = -1e9f, y0 = 1e9f, y1 = -1e9f;
        for (int i = 0; i < npts; i++) {
            x0 = fminf(x0, px_[i]); x1 = fmaxf(x1, px_[i]);
            y0 = fminf(y0, py_[i] + 9000); y1 = fmaxf(y1, py_[i] + 9000);
        }
        if (!pass) { box_[3] = 1000 * s->height * scale / (y1 - y0); continue; }
        box_[0] = x0; box_[1] = y0; box_[2] = x1; box_[3] = y1;
        return size;
    }
    return 0;
}

/* Draws the time into stones[], sized so that every minute of the hour fits at the same size. The digit at missing is left out, the one at lean leans. */
static void place_stones(const struct tm *t, int missing, int lean, float by) {
    static const struct Stone four[3] = {{&gloock, 5, 400}, {&archivo, -5, 370}, {&rokkitt, 4, 390}};
    static const struct Stone five[4] = {{&gloock, 4, 390}, {&archivo, -5, 370}, {&righteous, 5, 395}, {&rokkitt, -4, 380}};
    char d[8];
    int n = snprintf(d, sizeof(d), "%d%02d", t->tm_hour % 12 ? t->tm_hour % 12 : 12, t->tm_min);
    struct Stone s[4];
    memcpy(s, n == 4 ? five : four, (size_t)n * sizeof(*s));
    if (lean >= 0 && lean < n) s[lean].angle += by;
    const float gap = 12, colon = 70;
    float wide = colon + gap * (float)n, scale;
    for (int i = 0; i < n; i++) {
        float most = 0;
        for (char c = i < n - 2 ? d[i] : '0'; c <= (i < n - 2 ? d[i] : i == n - 2 ? '5' : '9'); c++) {
            stone_size(s + i, c, 1);
            most = fmaxf(most, box_[2] - box_[0]);
        }
        wide += most;
    }
    scale = fminf(1, (W - 72 - gap * (float)n) / (wide - gap * (float)n));
    float x = colon * scale + gap * (float)n;
    for (int i = 0; i < n; i++) { stone_size(s + i, d[i], scale); x += box_[2] - box_[0]; }
    x = ((float)W - x) / 2;
    memset(canvas, 0, sizeof(canvas));
    for (int i = 0; i < n; i++) {
        if (i == n - 2) {
            disc(x + 35 * scale, (float)ground - 255 * scale, 35 * scale, 255);
            disc(x + 35 * scale, (float)ground - 115 * scale, 35 * scale, 255);
            colon_x = x + 35 * scale;
            x += colon * scale + gap;
        }
        float size = stone_size(s + i, d[i], scale), w = box_[2] - box_[0];
        stood[i] = (struct Stood){s[i].font, size, x - box_[0], (float)ground - box_[3], s[i].angle, x, x + w, (float)ground - (box_[3] - box_[1]), d[i]};
        if (i != missing) text_at(s[i].font, size, stood[i].x, stood[i].y, s[i].angle, 1, d + i, 1, 255);
        x += w + gap;
    }
    memcpy(stones, canvas, sizeof(stones));
}

static float hill(float x) { return lay(602 - 34 * sinf(x / 170 + 1) - 16 * sinf(x / 63 + 2)); }
static float far_hill(float x) { x *= 1072.f / (float)W; return lay(758 - 34 * powf(fabsf(x - 500) / 536, 1.3f) - 12 * sinf(x / 120 + 2)); }
static float near_hill(float x) { x *= 1072.f / (float)W; return lay(806 - 74 * powf(fabsf(x - 560) / 536, 1.5f) - 9 * sinf(x / 70 + 1)); }
static void land(float (*top)(float), int gray) {
    path_begin(); path_move();
    for (int x = 0; x <= W; x += 8) path_to((float)x, top((float)x));
    path_to((float)W, lay(1040)); path_to(0, lay(1040));
    path_fill(gray);
}

/* The plain changes shade towards the viewer, with fine grain so the panel's 16 greys show no bands */
static void plain(int far, int near) {
    for (int y = (int)lay(622); y < (int)lay(1010); y++)
        for (int x = 0; x < W; x++) {
            float f = fminf(1, fmaxf(0, ((float)y - lay(650)) / (200 * squash))), n = .06711056f * (float)x + .00583715f * (float)y;
            n = 52.9829189f * (n - floorf(n));
            canvas[y * W + x] = (uint8_t)(17 * (int)(((float)far + (float)(near - far) * f * f * (3 - 2 * f)) / 17 + n - floorf(n)));
        }
}

static void person(float x, float y, float h, int waving, int ink) {
    disc(x, y - h * .9f, h * .1f, ink);
    line(x, y - h * .8f, x, y - h * .42f, h * .17f, ink);
    for (int s = -1; s <= 1; s += 2) {
        line(x, y - h * .46f, x + (float)s * h * .11f, y, h * .09f, ink);
        line(x, y - h * .74f, x + (float)s * h * .2f, y - h * (waving && s > 0 ? .98f : .46f), h * .065f, ink);
    }
}

/* The paper under the quote narrows into a road that winds up to the time */
static float road_x(float y) {      /* y as on a vertical page */
    float t = fminf(1, fmaxf(0, (y - 662) / 348));
    return (float)W / 2 + 12 + 150 * powf(t, .55f) * powf(1 - t, .62f) * sinf(6.409f * powf(1 - t, .86f));
}
static void road(int day, float foot, float size) {
    for (int y = ground + 2; y <= (int)lay(1040); y++) {
        float v_ = 660 + (float)(y - ground) / squash;
        float t = fminf(1, (v_ - 662) / 348), x = road_x(v_), bend = (road_x(v_ + 1) - road_x(v_ - 1)) / 2 / squash;
        float half = (4 + 78 * powf(fmaxf(0, t), 1.75f)) * sqrtf(1 + bend * bend) + 600 * (float)W / 1072 * expf((v_ - 1036) / 30);
        for (int i = (int)fmaxf(0, x - half - 5); i < W && (float)i < x + half + 5; i++) {
            uint8_t *p = canvas + y * W + i;
            float in = half - fabsf((float)i - x) + .5f, v = *p, paper = 255;
            if ((float)y < fminf(far_hill((float)i), near_hill((float)i)))      /* the shadow of the time falls on it */
                paper -= (day ? 125 : 160) * fminf(1, fmaxf(0, day ? (165 - v) / 60 : (44 - v) / 20));
            if (day) v -= v * fminf(1, fmaxf(0, in + 3.5f));                    /* a dark edge, to show on light ground */
            *p = (uint8_t)(v + (paper - v) * fminf(1, fmaxf(0, in)));
        }
    }
    for (int k = 0; k < 8; k++) {               /* the line down the middle, with a gap for the walkers */
        float y0 = (float)(int)(690 + (float)(k * k) * 4.1f + (float)k * 10), y1 = y0 + 7 + (float)k * 4, z = 1.3f + (float)k * .75f;
        if (y1 >= 1010 || (y1 >= foot - 56 * size && y0 <= foot + 10)) continue;
        path_begin(); path_move();
        path_to(road_x(y0) - z, lay(y0)); path_to(road_x(y0) + z, lay(y0));
        path_to(road_x(y1) + z * 1.25f, lay(y1)); path_to(road_x(y1) - z * 1.25f, lay(y1));
        path_fill(day ? BLACK : 60);
    }
}

#include "eggs.h"

/* Thin rays between the header and the hills */
static void rays(float x, float y) {
    const float top = lay(222), low = lay(624);
    for (int k = 0; k < 180; k++) {
        float a = (float)k * (float)M_PI / 90, c = cosf(a), s = sinf(a), end = 1500;
        if (s < -.001f) end = fminf(end, (top - y) / s);
        if (s > .001f) end = fminf(end, (low - y) / s);
        if (c < -.001f) end = fminf(end, -x / c);
        if (c > .001f) end = fminf(end, ((float)W - x) / c);
        if (end > 74) line(x + 74 * c, y + 74 * s, x + end * c, y + end * s, 1.5f, 186);
    }
}

static float sun_x, sun_y;          /* where the sun was last drawn */

/* Slides the sun from its true place to the nearest spot where the time hides little of it, clear of the words at the top.
 * It prefers to stay where it was a minute ago. */
static void show_sun(float *x, float *y, time_t now) {
    static time_t last;
    static int way;
    const float tx = *x, ty = *y, ox = sun_x, oy = sun_y;
    const int stay = labs((long)(now - last)) < 180 && way == turned;
    float best = 1e9f;
    for (int cy = 72; cy <= (int)lay(594); cy += 8) for (int cx = 66; cx <= W - 66; cx += 8) {
        float far = hypotf((float)cx - tx, (float)cy - ty), cost = far * .0016f;
        if (far > 330) continue;
        if (turned ? cy < 184 && (cx < 920 || cx > 1200) : (cy < 292 && cx < 500) || (cy < 206 && (cx < 610 || cx > 790))) continue;
        if (stay) cost += fminf(.3f, hypotf((float)cx - ox, (float)cy - oy) * .002f);
        int hid = 0;
        for (int k = 0; k < 90; k++) {          /* 90 points spread evenly over the disc */
            float a = (float)k * 2.39996f, d = 58 * sqrtf(((float)k + .5f) / 90);
            hid += stones[(cy + (int)(d * sinf(a))) * W + cx + (int)(d * cosf(a))] > 128;
        }
        cost += fmaxf(0, (float)hid / 90 - .08f) * 2.2f;
        if (cost < best) { best = cost; *x = (float)cx; *y = (float)cy; }
    }
    last = now;
    way = turned;
}

static void scene(time_t now) {
    struct tm t = ist(now);
    const float rad = (float)M_PI / 180, hour = (float)t.tm_hour + (float)t.tm_min / 60, mid = (sky.rise + sky.set) / 2;
    const int day = hour >= sky.rise && hour < sky.set, out = eggs(now), mx = turned ? 822 : 758, my = turned ? 72 : 112;
    float alt, az;          /* height of the light, and its direction from straight ahead (right is positive) */
    place_stones(&t, out & FLAT ? fallen : out & MISSING ? 1 : -1, out & PUSH ? fallen : out & LAZY ? 1 : -1, out & PUSH ? 14 : -16);
    memset(canvas, day ? WHITE : BLACK, sizeof(canvas));
    if (day) {
        char *city = read_file("city.conf", NULL);
        float lat = 18.5f, tilt = -23.44f * rad * cosf(2 * (float)M_PI * (float)(t.tm_yday + 10) / 365);
        if (city) sscanf(city, "LAT=%f", &lat);
        free(city);
        lat *= rad;
        float turn = (hour - mid) * 15 * rad, noon = (float)M_PI / 2 - fabsf(lat - tilt);
        alt = asinf(sinf(lat) * sinf(tilt) + cosf(lat) * cosf(tilt) * cosf(turn));
        az = asinf(fmaxf(-1, fminf(1, cosf(tilt) * sinf(turn) / cosf(alt))));
        float x = (float)W / 2 * (1 + .802f * (hour - mid) / (sky.set - mid)), y = lay(594 - 262 * alt / noon);
        show_sun(&x, &y, now);
        rays(x, y);
        uint8_t *p = canvas + (int)lay(222) * W;
        memset(canvas, WHITE, (size_t)(p - canvas));
        for (int i = 0; i < 108 * W; i++, p++) *p = (uint8_t)(255 - (255 - *p) * (i / W) / 108);      /* they fade out below the date */
        disc(x, y, 60, BLACK);
        disc(x, y, 54, WHITE);
        sun_x = x; sun_y = y;
        eclipse('s', x, y, 54, 0, now);
        if (out & SHADES) shades(x, y);
    } else {
        unsigned seed = 4;
        float v[3];
        for (int i = 0; i < 90; i++) {
            for (int k = 0; k < 3; k++) { seed = seed * 1103515245u + 12345u; v[k] = (float)(seed >> 16 & 1023) / 1023; }
            disc(v[0] * (float)W, lay(226 + v[1] * 368), 1.2f + 1.2f * v[2], 150 + (int)(v[2] * 105));
        }
        if (out & STARS) star_picture();
        else if (out & BALL) cricket_ball((float)mx, (float)my);
        else {
            moon(mx, my, now);
            eclipse('m', (float)mx, (float)my, MOON / 2, .3f, now);
        }
        if (out & CHRISTMAS && !(out & STARS)) sleigh(mx, my, now);
        if (out & FIREWORKS) fireworks(now);
        alt = 36 * rad;
        az = (fmodf(hour - sky.set + 24, 24) / (24 - sky.set + sky.rise) * 120 - 60) * rad;
    }
    if (out & STADIUM) floodlights(day);
    if (out & GHOST) ghost();
    if (out & SHOOTING) shooting_star(day ? BLACK : WHITE);
    if (out & BIRTHDAY) balloons();
    land(hill, day ? 206 : 70);
    plain(day ? 240 : 110, day ? 200 : 62);

    int top = 0, foot = ground;
    while (top < ground && !memchr(stones + top * W, 255, W)) top++;
    float len = fminf(2.6f, 1 / tanf(fmaxf(alt, .02f))), across = -sinf(az) * len * .62f, down = fmaxf(.2f, cosf(az) * len * .36f);
    for (int d = 0; d < (int)((float)(foot - top) * down) && foot + d < (int)lay(1010); d++) {
        int up = (int)((float)d / down), off = (int)((float)up * across), shade = day ? 112 : 24;
        const uint8_t *from = stones + (foot - 1 - up) * W;
        uint8_t *to = canvas + (foot + d) * W;
        for (int x = off > 0 ? off : 0; x < W && x - off < W; x++) to[x] = (uint8_t)(to[x] + (shade - to[x]) * from[x - off] / 255);
    }
    int ink = day ? BLACK : WHITE;
    for (int i = top * W; i < (ground + 2) * W; i++) canvas[i] = (uint8_t)(canvas[i] + (ink - canvas[i]) * stones[i] / 255);
    rect(0, lay(1010), (float)W, (float)H - lay(1010), WHITE);
    if (out & CAT) cat();
    if (out & FLAT) lying_digit(ink);
    if (out & PARADE) parade();
    if (out & UFO) ufo(day);
    if (out & WHALE) whale();
    if (out & DINOSAUR) dinosaur();
    if (out & HOUSE) haunted_house(out & DOOR);
    land(far_hill, day ? 150 : 40);
    tree(now);
    land(near_hill, BLACK);
    float size, feet = walk_foot(now, &size);
    road(day, feet, size);
    if (out & DIWALI) lamps();
    if (out & BOTTLE) bottle();
    walkers(out, now);
}

static const char *air_word(int v) {
    return v <= 50 ? "good" : v <= 100 ? "fair" : v <= 150 ? "poor" : v <= 200 ? "unhealthy" : v <= 300 ? "very bad" : "hazardous";
}

/* The current quote, as large as fits. quotes.txt lines: text|author|work */
static void quote(time_t now) {
    char *line, *buf;
    const int out = eggs(now);
    special_day(now, &line, &buf);
    if (out & (FUNNY | DOOR | NOTE)) {          /* something hidden was found */
        static char *ln[40];
        int n = 0;
        free(buf);
        buf = read_file(out & FUNNY ? "funny.txt" : "notes.txt", NULL);
        for (char *p = buf ? strtok(buf, "\n") : NULL; p && n < 40; p = strtok(NULL, "\n")) ln[n++] = p;
        int k = out & FUNNY ? (int)(ends[FUNNY_T] % (n ? n : 1)) : out & DOOR ? 0 : 1 + ist(now).tm_mon;
        line = k < n ? ln[k] : "";
    } else if (!line || part_of_day(now) % 3 != 2) { free(buf); buf = current_lines("quotes.txt", 1, &line, now); }      /* a special day has its own quote in the evening */
    char *who = strchr(line, '|'), *work = who ? strchr(who + 1, '|') : NULL;
    if (work) {
        *who++ = 0; *work++ = 0;
        if (out & PILE) {           /* its letters have fallen in a heap */
            unsigned r = 7;
            for (const char *c = line; *c; c++) {
                if ((unsigned char)*c <= ' ' || (unsigned char)*c > 126) continue;
                r = mix(r + (unsigned char)*c);
                float u = (float)(r % 1000) / 500 - 1, h = (1 - u * u) * (float)(r / 1000 % 1000) / 1000, n = fminf(1, (float)strlen(line) / 70);
                text_at(&serif, turned ? 62 : 84, (float)W / 2 + u * (float)W * (.1f + .2f * n), (turned ? 1020 : 1372) - h * (turned ? 110 : 170) * n, (float)(r / 1000000 % 360), 1, c, 1, BLACK);
            }
            free(buf);
            return;
        }
        float size = turned ? 72 : 84, wide = (float)W - 176, room = turned ? 118 : 270, name = turned ? 34 : 36;
        int n;
        while ((n = text_wrap(&serif, size, 0, 0, wide, 0, 9, line, -1)) * size * 1.12f > room && size > 34) size -= 2;
        while (turned && wide > 500 && text_wrap(&serif, size, 0, 0, wide - 20, 0, 9, line, -1) == n) wide -= 20;      /* even lines */
        float lh = size * 1.12f, y = turned ? 1040 - name - 12 - (float)(n - 1) * lh : 1010 + (400 - ((float)n * lh + 62)) / 2 + size * .8f;
        text(&roman, turned ? 130 : 190, turned ? 48 : 34, turned ? y + 96 - size * .7f : fmaxf(1160, y + size * .72f), 'l', "\xE2\x80\x9C", BLACK);
        text_wrap(&serif, size, 136, y, wide, lh, n, line, BLACK);
        y += (float)(n - 1) * lh + (turned ? name + 12 : 72);
        text(&semi, name, 136, y, 'l', who, BLACK);
        text(&med, name, 136 + text_width(&semi, name, who) + 18, y, 'l', work, DGREY);
    }
    free(buf);
}

#define POWER "/sys/devices/system/wario_"
#define WIFI "/sys/class/net/wlan0/carrier"      /* 1 when connected; can't be read when Wi-Fi is off */
static int read_number(const char *path) {
    int n = -1;
    FILE *f = fopen(path, "r");
    if (!f) return -1;
    if (fscanf(f, "%d", &n) != 1) n = -1;
    fclose(f);
    return n;
}
/* Wi-Fi, faded with a cross when not connected, and the charge left, with a bolt while charging.
 * On the baseline y between from and to, or right after from when to is 0. behind is the shade of the sky. */
static void status(float at, int right, float y, int ink, int behind) {
    const int level = read_number(POWER "battery/wario_battery0/battery_capacity"), on = read_number(WIFI) == 1, shade = on ? ink : 140;
    if (level < 0) return;
    char s[16];
    snprintf(s, sizeof(s), "%d%%", level);
    const float wide = 166 + text_width(&semi, 42, s), left = right ? at - wide : at, wx = left + 22, wy = y - 3, x = left + wide - 62, top = y - 29;
    disc(wx, wy, 4.5f, shade);
    for (int i = 1; i < 4; i++) sector(wx, wy, (float)i * 9 - 1, (float)i * 9 + 3.5f, -45, 45, shade);
    if (!on) for (int i = -1; i <= 1; i += 2) line(wx + 9, wy - 6 - (float)i * 8, wx + 25, wy - 6 + (float)i * 8, 5, ink);
    text(&semi, 42, x - 14, y, 'r', s, ink);
    rect(x, top, 56, 30, ink);
    rect(x + 3, top + 3, 50, 24, behind);
    rect(x + 58, top + 9, 4, 12, ink);
    rect(x + 6, top + 6, 44 * fminf(1, (float)level / 100), 18, ink);
    if (read_number(POWER "charger/wario_charger0/charging") == 1) {
        static const float bolt[] = {5, -19, -11, 3, -2, 3, -5, 19, 11, -4, 2, -4};
        for (int pass = 0; pass < 2; pass++) {      /* an edge first, so it shows on both halves */
            path_begin(); path_move();
            for (int i = 0; i < 6; i++) path_to(x + 28 + bolt[i * 2] * (pass ? 1 : 1.45f), top + 15 + bolt[i * 2 + 1] * (pass ? 1 : 1.25f));
            path_fill(pass ? ink : behind);
        }
    }
}

static void page_glance(time_t now) {
    char s[80];
    struct tm t = ist(now);
    float hour = (float)t.tm_hour + (float)t.tm_min / 60;
    int ink = hour >= sky.rise && hour < sky.set ? BLACK : WHITE, fresh = sky.ok && now - last_web < 6 * 3600;
    scene(now);
    const float right = (float)W - 40, big = turned ? 108 : 128, y = turned ? 104 : 134;
    strftime(s, sizeof(s), "%A", &t);
    float x = 40 + text(&bold, big, 40, y, 'l', s, ink) + 24;
    strftime(s, sizeof(s), "%e %B", &t);
    if (turned && x + text_width(&semi, 62, s) > 730) strftime(s, sizeof(s), "%e %b", &t);      /* leaves room for what follows */
    if (turned) x += text(&semi, 62, x, 88, 'l', s + (s[0] == ' '), ink);
    else x = 42 + text(&semi, 70, 42, 212, 'l', s + (s[0] == ' '), ink);
    status(turned ? 1196 : x + 44, turned, turned ? 81 : 202, ink, ink ? BLACK : WHITE);      /* level with the middle of the words beside it */
    if (fresh) {
        snprintf(s, sizeof(s), "%.0f\xC2\xB0", sky.temp);
        text(&bold, big, right + 4, y, 'r', s, ink);
    } else text(&semi, 44, right, turned ? 82 : 212, 'r', "No weather", ink);
    const float label = turned ? 712 : 860, num = turned ? 800 : 948;
    if (sky.ok) {
        int m = (int)lroundf(sky.rise * 60);
        snprintf(s, sizeof(s), "%d:%02d", m / 60, m % 60);
        text(&semi, 54, 42, label, 'l', "Sunrise", 215);
        text(&bold, 108, 40, num, 'l', s, WHITE);
    }
    if (fresh && sky.aqi >= 0) {
        snprintf(s, sizeof(s), "%s air", air_word(sky.aqi));
        s[0] = (char)toupper((unsigned char)s[0]);
        text(&semi, 54, right, label, 'r', s, 215);
        snprintf(s, sizeof(s), "%d", sky.aqi);
        text(&bold, 108, right, num, 'r', s, WHITE);
    }
    quote(now);
    page_dots(0, (float)W / 2, BLACK, WHITE);
}

#include "eggs_more.h"

/* ---------- Page 2: match centre ---------- */

struct Row { char name[48]; int a, b, c; double o; };
static int by_runs(const void *p, const void *q) { return ((const struct Row *)q)->a - ((const struct Row *)p)->a; }
static int by_wkts(const void *p, const void *q) {
    const struct Row *a = p, *b = q;
    return a->a != b->a ? b->a - a->a : a->b - b->b;
}

/* word: shown on the board in place of the score, or NULL */
static void innings(const char *in, const char *score, float x, const char *word) {
    struct Row r[12];
    char s[80], t[64];
    int n = 0, top = 1;
    jstr(in, "inning", t, sizeof(t));
    char *cut = strstr(t, " Inning");
    if (cut) *cut = 0;
    text(&semi, 40, x, 184, 'l', t, WHITE);
    snprintf(s, sizeof(s), "%d/%d", (int)jnum(score, "r", 0), (int)jnum(score, "w", 0));
    float px = plates(x, 202, 54, 78, word ? word : s);
    snprintf(s, sizeof(s), "%g overs", jnum(score, "o", 0));
    if (!word) text(&med, 32, px + 10, 268, 'l', s, GREY);

    for (const char *e = jfirst(jget(in, "batting")); e && n < 12; e = jnext(e), n++) {
        jstr(jget(e, "batsman"), "name", r[n].name, sizeof(r[n].name));
        r[n].a = (int)jnum(e, "r", 0);
        r[n].b = (int)jnum(e, "b", 0);
        r[n].c = jget(e, "dismissal-text") && strstr(jstr(e, "dismissal-text", t, sizeof(t)), "not out") != NULL;
    }
    qsort(r, (size_t)n, sizeof(r[0]), by_runs);
    if (n && r[0].a > 0) top = r[0].a;
    for (int i = 0; i < n && i < 5; i++) {
        float y = 336 + (float)i * 53;
        text_wrap(&med, 34, x, y, 320, 0, 1, r[i].name, WHITE);
        snprintf(s, sizeof(s), "%d%s", r[i].a, r[i].c ? "*" : "");
        text(&bold, 38, x + 405, y, 'r', s, WHITE);
        snprintf(s, sizeof(s), "%d", r[i].b);
        text(&med, 32, x + 470, y, 'r', s, GREY);
        rect(x, y + 11, 470, 2, 70);
        rect(x, y + 9, 470 * (float)r[i].a / (float)top, 6, WHITE);
    }
    n = 0;
    for (const char *e = jfirst(jget(in, "bowling")); e && n < 12; e = jnext(e), n++) {
        jstr(jget(e, "bowler"), "name", r[n].name, sizeof(r[n].name));
        r[n].a = (int)jnum(e, "w", 0);
        r[n].b = (int)jnum(e, "r", 0);
        r[n].o = jnum(e, "o", 0);
    }
    qsort(r, (size_t)n, sizeof(r[0]), by_wkts);
    for (int i = 0; i < n && i < 2; i++) {
        float y = 622 + (float)i * 44;
        text_wrap(&med, 34, x, y, 300, 0, 1, r[i].name, GREY);
        snprintf(s, sizeof(s), "%d/%d", r[i].a, r[i].b);
        text(&bold, 36, x + 405, y, 'r', s, WHITE);
        snprintf(s, sizeof(s), "%g", r[i].o);
        text(&med, 32, x + 470, y, 'r', s, GREY);
    }
}

/* Runs against overs for both sides, from scores logged during the match */
static void worm(void) {
    static struct { float o, r; int w; } p[2][200];
    int n[2] = {0, 0}, i, r, w;
    float o, maxo = !strcmp(hero.type, "t20") ? 20 : 50, maxr = 100;
    char *buf = read_file("feeds/worm", NULL), s[60];
    char *ln = buf ? strchr(buf, '\n') : NULL;
    while (ln && sscanf(ln + 1, "%d %f %d %d", &i, &o, &r, &w) == 4) {
        if ((i == 0 || i == 1) && n[i] < 200) {
            o = floorf(o) + (o - floorf(o)) * 10 / 6;
            p[i][n[i]].o = o; p[i][n[i]].r = (float)r; p[i][n[i]++].w = w;
            if (o > maxo) maxo = o;
            if ((float)r + 10 > maxr) maxr = (float)r + 10;
        }
        ln = strchr(ln + 1, '\n');
    }
    free(buf);
    const float x0 = 90, x1 = 860, y0 = 640, y1 = 320;
    for (int k = 0; k <= (int)maxr; k += 50) {
        float y = y0 - (y0 - y1) * (float)k / maxr;
        rect(x0, y, x1 - x0, k ? 1.5f : 3, k ? 80 : WHITE);
        snprintf(s, sizeof(s), "%d", k);
        text(&med, 28, x0 - 14, y + 10, 'r', s, GREY);
    }
    for (int k = 0; k <= (int)maxo; k += maxo > 25 ? 10 : 5) {
        snprintf(s, sizeof(s), "%d", k);
        text(&med, 28, x0 + (x1 - x0) * (float)k / maxo, y0 + 36, 'c', s, GREY);
    }
    for (int t = 0; t < 2; t++) {
        float lx = x0, ly = y0;
        int lw = 0;
        for (i = 0; i < n[t]; i++) {
            float x = x0 + (x1 - x0) * p[t][i].o / maxo, y = y0 - (y0 - y1) * p[t][i].r / maxr;
            line(lx, ly, x, y, t ? 4 : 8, t ? 170 : WHITE);
            if (p[t][i].w > lw) { disc(x, y, 10, WHITE); disc(x, y, 6, BLACK); }
            lx = x; ly = y; lw = p[t][i].w;
        }
        if (n[t]) {
            snprintf(s, sizeof(s), "%s %.0f/%d", hero.code[t], p[t][n[t] - 1].r, lw);
            text(&bold, 38, lx + 18, ly + 6 + (t ? 24 : -6), 'l', s, t ? 170 : WHITE);
        }
    }
    text(&med, 28, x1 + 24, y0 + 36, 'l', "overs", GREY);
    if (n[0] + n[1] < 3) text(&med, 32, (x0 + x1) / 2, 480, 'c', "The run chart builds up as the match goes on.", GREY);
}

/* Top of a league table with results from the last five games. l: 0 Premier League, 1 La Liga */
static void league(int l, int x, int crowned) {
    char s[16], t[60];
    int i = 0;
    text(&bold, 42, (float)x, 762, 'l', comp_name(l ? "PD" : "PL"), BLACK);
    text(&med, 26, (float)x + 354, 760, 'c', "Last five", DGREY);
    text(&med, 26, (float)x + 480, 760, 'r', "Points", DGREY);
    char *buf = read_file(l ? "feeds/tablePD" : "feeds/tablePL", NULL);
    for (const char *e = jfirst(jget(jfirst(jget(buf, "standings")), "table")); e && i < (turned ? 5 : 7); e = jnext(e), i++) {
        const char *team = jget(e, "team");
        int id = (int)jnum(team, "id", 0), y = 780 + i * 56, res[5], k = 0;
        if (!i && crowned) {
            rect((float)x - 10, (float)y, 500, 56, BLACK);
            crown((float)x + 24, (float)y + 44, .8f);
            crest(id, x + 66, y + 10, 36, BLACK);
            text_wrap(&bold, 38, (float)x + 122, (float)y + 41, 350, 0, 1, jstr(team, "shortName", t, sizeof(t)), WHITE);
            continue;
        }
        if (i % 2 == 0) rect((float)x - 10, (float)y, 500, 56, 238);
        snprintf(s, sizeof(s), "%d", (int)jnum(e, "position", 0));
        text(&semi, 30, (float)x + 8, (float)y + 39, 'c', s, BLACK);
        crest(id, x + 28, y + 8, 40, i % 2 ? WHITE : 238);
        text_wrap(&semi, 33, (float)x + 80, (float)y + 40, 200, 0, 1, jstr(team, "shortName", t, sizeof(t)), BLACK);
        for (int g = nseason[l] - 1; g >= 0 && k < 5; g--)
            for (int h = 0; h < 2; h++) if (season[l][g].done && season[l][g].id[h] == id && k < 5) res[k++] = season[l][g].goals[h] - season[l][g].goals[!h];
        for (int g = 0; g < k; g++) {       /* newest on the right */
            float cx = (float)x + 404 - (float)g * 25, cy = (float)y + 28;
            disc(cx, cy, 10, BLACK);
            if (res[g] <= 0) disc(cx, cy, 7.5f, WHITE);
            if (res[g] == 0) sector(cx, cy, 0, 7.5f, 180, 360, BLACK);
        }
        snprintf(s, sizeof(s), "%d", (int)jnum(e, "points", 0));
        text(&bold, 36, (float)x + 480, (float)y + 41, 'r', s, BLACK);
    }
    if (i && crowned) confetti((float)x, 846, 470, (float)(i - 1) * 56 - 20);
    free(buf);
}

static const char *cheer(const char *team) { return !strncasecmp(team, "IND", 3) ? "SHABASH" : "HOWZAT"; }

static void page_match(time_t now) {
    char s[200], t[120], d[40], c[20];
    rect(0, 0, 1072, 704, BLACK);
    char *card = read_file("feeds/card", NULL);
    const char *data = jget(card, "data");
    int live = have_hero && hero.live, e = extras(now);
    if (live) {
        snprintf(s, sizeof(s), "%s v %s", hero.name[0], hero.name[1]);
        text_wrap(&bold, 56, 40, 76, 992, 0, 1, s, WHITE);
        text_wrap(&med, 34, 40, 122, 992, 0, 1, hero.status, GREY);
        for (int i = 0; i < 2; i++) {
            float x = i ? 552 : 40;
            text(&bold, 60, x, 222, 'l', hero.code[i], WHITE);
            if (hero.score[i][0] && e & BOARD && side == i) plates(x + 122, 166, 48, 70, cheer(hero.code[i]));
            else if (hero.score[i][0]) x = plates(x + 122, 166, 48, 70, hero.score[i]), text(&med, 32, x + 8, 226, 'l', hero.overs[i], GREY);
            else text(&med, 34, x + 122, 216, 'l', "Yet to bat", GREY);
        }
        worm();
    } else if (data) {
        char name[160], id[40];
        jstr(data, "name", name, sizeof(name));                 /* "India vs Sri Lanka, 1st T20I, ... tour ..." */
        char *title = name, *rest = strstr(name, ", ");
        if (rest) { *rest = 0; rest += 2; char *e = strstr(rest, ", "); if (e) *e = 0; }
        text_wrap(&bold, 56, 40, 76, 700, 0, 1, title, WHITE);
        jstr(data, "venue", t, sizeof(t));
        char *city = strrchr(t, ',');
        day_text(d, sizeof(d), parse_utc(jstr(data, "dateTimeGMT", id, sizeof(id))), now);
        snprintf(s, sizeof(s), "%s, %s, %s", rest ? rest : "", city ? city + 2 : t, d);
        text_wrap(&med, 34, 40, 122, 600, 0, 1, s, GREY);
        text(&semi, 38, 1032, 122, 'r', spell(jstr(data, "status", t, sizeof(t)), t, sizeof(t)), WHITE);
        const char *in[8], *sc[8];
        int n = 0, m = 0;
        for (const char *e = jfirst(jget(data, "scorecard")); e && n < 8; e = jnext(e)) in[n++] = e;
        for (const char *e = jfirst(jget(data, "score")); e && m < 8; e = jnext(e)) sc[m++] = e;
        for (int i = 0; i < 2; i++) {
            int k = (n > 2 ? n - 2 : 0) + i;
            if (k < n) innings(in[k], k < m ? sc[k] : NULL, i ? 562 : 40, e & BOARD && side == i ? cheer(jstr(in[k], "inning", t, sizeof(t))) : NULL);
        }
        float free_from = 80 + text_width(&bold, 56, title);
        if (e & DOG && free_from < 660) dog();
        else if (e & DUCKS) ducks(in + (n > 2 ? n - 2 : 0), n > 2 ? 2 : n, free_from);
    } else text(&med, 38, 536, 360, 'c', "India's next scorecard will appear here.", GREY);
    free(card);

    league(0, 40, e & CROWN && champion == 0);
    league(1, 552, e & CROWN && champion == 1);

    int order[6], n = 0;                    /* six fixtures, spread over the competitions, then sorted by time */
    for (; n < 6; n++) {
        int best = -1;
        double top = -1e9;
        for (int i = 0; i < ngames; i++) {
            if (games[i].live || games[i].done || games[i].start < now) continue;
            double v = games[i].pull - difftime(games[i].start, now) / 86400 * .5;
            for (int k = 0; k < n; k++) v -= order[k] == i ? 1e6 : !strcmp(games[order[k]].comp, games[i].comp) ? 3 : 0;
            if (v > top) top = v, best = i;
        }
        if (best < 0 || top < -1e5) break;
        order[n] = best;
    }
    for (int i = 1; i < n; i++) for (int k = i; k > 0 && games[order[k]].start < games[order[k - 1]].start; k--) { int q = order[k]; order[k] = order[k - 1]; order[k - 1] = q; }
    if (turned) text(&bold, 42, 1110, 76, 'l', "Coming up", BLACK);
    else rect(40, 1190, 992, 2, BLACK);
    for (int i = 0; i < n; i++) {
        const struct Football *g = games + order[i];
        int x = turned ? 1110 : 40 + i % 3 * 346, y = turned ? 122 + i * 152 : 1206 + i / 3 * 106;
        crest(g->id[0], x, y, 46, WHITE);
        if (e & PICK && slot == i) {
            int way = octopus_says(g);
            crest(g->id[1], x + 254, y, 46, WHITE);
            octopus((float)x + 150, (float)y + 16, way);
            if (way) snprintf(s, sizeof(s), "I pick %s", g->code[way > 0]); else snprintf(s, sizeof(s), "It's a draw");
            text(&bold, 32, (float)x + 150, (float)y + 78, 'c', s, BLACK);
            continue;
        }
        text(&bold, 38, (float)x + 56, (float)y + 37, 'l', g->code[0], BLACK);
        text(&med, 28, (float)x + 150, (float)y + 35, 'c', "v", DGREY);
        text(&bold, 38, (float)x + 244, (float)y + 37, 'r', g->code[1], BLACK);
        crest(g->id[1], x + 254, y, 46, WHITE);
        day_text(d, sizeof(d), g->start, now);
        clock_text(c, sizeof(c), g->start);
        snprintf(s, sizeof(s), "%s, %s", d, c);
        text(&med, 28, (float)x + 150, (float)y + 74, 'c', s, DGREY);
    }
    const char *none = ngames ? "No fixtures in the next two weeks." : "Fixtures appear here once Wi-Fi is connected.";
    if (!n && turned) text_wrap(&med, 34, 1110, 150, 300, 42, 4, none, DGREY);
    else if (!n) text(&med, 34, 536, 1300, 'c', none, DGREY);
    page_dots(1, turned ? 1260 : 536, BLACK, WHITE);
}

/* ---------- Page 3: tech news and how things work ---------- */

/* The first eight stories that have a photo. Photos are kept in feeds/photos under their own names. */
struct Story { char title[240], photo[80]; };
static int read_news(struct Story *st) {
    char *rss = read_file("feeds/news", NULL);
    int n = 0;
    for (char *it = rss ? strstr(rss, "<item") : NULL; it && n < 8; it = strstr(it + 5, "<item")) {
        char *end = strstr(it, "</item>"), *a = strstr(it, "<title>"), *b = a ? strstr(a, "</title>") : NULL, *pic = strstr(it, "<media:thumbnail"), *u = pic ? strstr(pic, "url=\"") : NULL;
        if (!end || !b || b > end || !u || u > end) continue;
        a += 7;
        if (!strncmp(a, "<![CDATA[", 9)) { a += 9; b = strstr(a, "]]>"); if (!b || b > end) continue; }
        clean(st[n].title, sizeof(st[n].title), a, b);
        u += 5;
        int len = (int)strcspn(u, "\"?"), from = len;
        while (from > 0 && u[from - 1] != '/') from--;
        snprintf(st[n].photo, sizeof(st[n].photo), "feeds/photos/%.*s", len - from, u + from);
        n++;
    }
    free(rss);
    return n;
}

/* Every half hour three stories move on, so all eight get a turn as the big one */
static void page_tech(time_t now) {
    char s[240];
    static struct Story st[8];
    const int e = extras(now);
    if (e & CRASH) { crash(); return; }
    if (turned) { rect(0, 0, 416, 1072, BLACK); rect(416, 716, 1032, 356, BLACK); }
    else rect(0, 0, 1072, 716, BLACK);
    const int left = turned ? 436 : 40, drop = turned ? 324 : 0;        /* where the lower stories start */
    int n = read_news(st), i = 0;
    if (e & LEET) for (int k = 0; k < n; k++) leet(st[k].title);
    for (; i < 4 && i < n; i++) {
        const struct Story *c = st + (now / 1800 * 3 + i) % n;
        size_t len;
        char *ph = read_file(c->photo, &len);
        int x = i ? left + (i - 1) * 344 : 0, y = i ? 416 + drop : 0, w = i ? 304 : turned ? 416 : 660, h = i ? 171 : turned ? 540 : 392;
        if (!picture((uint8_t *)ph, len, x, y, w, h, 1, BLACK, 1)) rect((float)x, (float)y, (float)w, (float)h, 60);
        free(ph);
        if (!i && e & TYPED) typed_photo(x, y, w, h);
        if (!i && e & CINEMA) cinema((float)x, (float)(y + h), (float)w);
        if (i) text_wrap(&semi, 31, (float)x, 621 + (float)drop, 304, 36, 3, c->title, WHITE);
        else if (turned) text_wrap(&bold, 52, 40, 612, 350, 58, 7, c->title, WHITE);
        else text_wrap(&bold, 48, 692, 70, 344, 52, 6, c->title, WHITE);
    }
    if (i) text(&med, 28, turned ? 40 : 692, turned ? 1040 : 388, 'l', "BBC News", GREY);
    else text_wrap(&med, 38, 40, 360, turned ? 340 : 992, 46, 4, "Tech news appears here once Wi-Fi is connected.", GREY);

    char *how[3], *buf = current_lines("lessons.txt", 3, how, now);      /* question, answer, figure name */
    const int up = turned ? 712 : 0;
    if (e & LEET) leet(how[0]);
    text_wrap(&bold, 54, (float)left, (float)(786 - up), 992, 0, 1, how[0], BLACK);
    snprintf(s, sizeof(s), "fig_%s.raw", how[2]);
    size_t len;
    char *fig = read_file(s, &len);
    if (fig && len == 992 * 400) for (int j = 0; j < 400; j++) memcpy(canvas + (820 - up + j) * W + left, fig + j * 992, 992);
    free(fig);
    text_wrap(&med, 36, (float)left, (float)(1274 - up), 992, 45, 4, how[1], BLACK);
    free(buf);
    if (e & SPLAT) splat();
    else if (e & BUG) bug(left, 860 - up, 1390 - up, now);
    page_dots(2, turned ? 932 : 536, turned ? WHITE : BLACK, turned ? BLACK : WHITE);
}

static void load_data(time_t now) {
    read_sky(now);
    read_cricket(now);
    load_games();
}

static void draw_page(int page, time_t now) {
    memset(canvas, WHITE, sizeof(canvas));
    if (page == 1) page_match(now);
    else if (page == 2) page_tech(now);
    else page_glance(now);
}

/* ---------- Device ---------- */

static int fb_fd;
static uint8_t *fb_mem;
static uint32_t fb_stride;

static void show(int flash) {
    static uint32_t marker = 1;
    for (int y = 0; y < 1448; y++) {
        uint8_t *to = fb_mem + (size_t)y * fb_stride;
        if (!turned) memcpy(to, canvas + y * 1072, 1072);
        else for (int x = 0; x < 1072; x++) to[x] = turned > 0 ? canvas[x * W + W - 1 - y] : canvas[(H - 1 - x) * W + y];
    }
    struct mxcfb_update_data u;
    memset(&u, 0, sizeof(u));
    u.update_region.width = 1072;
    u.update_region.height = 1448;
    u.waveform_mode = WAVEFORM_MODE_GC16;
    u.update_mode = flash ? UPDATE_MODE_FULL : UPDATE_MODE_PARTIAL;
    u.temp = TEMP_USE_AUTO;
    u.update_marker = ++marker;
    if (ioctl(fb_fd, MXCFB_SEND_UPDATE, &u) < 0) perror("MXCFB_SEND_UPDATE");
}

/* Counts taps on the same thing. Returns 1 on the third within a few seconds of each other. */
static int third(int thing, time_t now) {
    static int which, taps;
    static time_t last;
    if (thing != which || labs((long)(now - last)) > 3) taps = 0;
    which = thing;
    last = now;
    taps = (taps + 1) % 3;
    return !taps;
}

/* Hidden buttons on page 1. Returns 1 if something changed. */
static int tapped(int px, int py, time_t now) {
    static int corner;
    static time_t corner_time;
    const float x = (float)px, y = (float)py, hour = (float)((now + IST) % 86400) / 3600;
    const int day = hour >= sky.rise && hour < sky.set, digits = ist(now).tm_hour % 12 > 9 || ist(now).tm_hour % 12 == 0 ? 4 : 3;
    const int left = px < 150, right = px >= W - 150, top = py < 150, bottom = py >= H - 150;

    if ((left || right) && (top || bottom)) {       /* the four corners clockwise from the top left open the haunted house */
        int c = top ? right : 2 + left;
        if (now - corner_time > 6) corner = 0;
        corner = c == corner ? corner + 1 : c == 0;
        corner_time = now;
        if (corner < 4) return 0;
        corner = 0;
        ends[DOOR_T] = now + 180;
        return 1;
    }
    if (!day && hypotf(x - (turned ? 822 : 758), y - (turned ? 72 : 112)) < 80 && now >= ends[STARS_T]) { ends[BALL_T] = now + 60; return 1; }
    if (eggs(now) & BOTTLE && hypotf(x - bottle_x(), y - lay(982)) < 60) { bottle_read = day_of(now); ends[NOTE_T] = now + 180; return 1; }

    float size, foot = walk_foot(now, &size);
    if (hypotf(x - road_x(foot), y - lay(foot) + 30 * size) < 50 + 40 * size && y > (float)ground - 10) {
        if (!third(1, now)) return 0;
        ends[HOUSE_T] = now + 120;
        return 1;
    }
    if (y > lay(1030)) {
        if (!third(2, now)) return 0;
        ends[PILE_T] = now + 4;
        ends[FUNNY_T] = now + 120;
        return 1;
    }
    if (y > (float)ground || y < 20) return 0;
    if (stones[py * W + px] < 128 && day && hypotf(x - sun_x, y - sun_y) < 80) { ends[SHADES_T] = now + 120; return 1; }
    for (int i = 0; i < digits; i++) if (x > stood[i].x0 && x < stood[i].x1 && y > stood[i].top - 8) {
        if (now < ends[PUSH_T]) return 0;
        knock_over(i, now);
        return 1;
    }
    if (day) return 0;
    shape = (shape + 1) % 3;
    ends[STARS_T] = now + 120;
    return 1;
}

/* Hidden buttons on pages 2 and 3 */
static int tapped_more(int page, int x, int y, time_t now) {
    static int photo;
    if (page == 1) {
        if (y < 300 && y > 140 && x < 1072) { side = x > 536; ends[BOARD_T] = now + 10; return 1; }
        if (y > 770 && y < 846 && x < 1052) { champion = x > 536; ends[CROWN_T] = now + 60; return 1; }
        if (turned ? x < 1090 || y < 110 : y < 1196) return 0;
        const int i = turned ? (y - 110) / 152 : (y - 1196) / 106 * 3 + x / 358;
        if (i > 5) return 0;
        slot = i;
        ends[PICK_T] = now + 120;
        return 1;
    }
    if (now < ends[CRASH_T]) { ends[CRASH_T] = 0; return 1; }
    const int left = turned ? 436 : 40, top = turned ? 740 : 416;
    if (extras(now) & BUG && now >= ends[SPLAT_T] && hypotf((float)x - bug_x, (float)y - bug_y) < 75) {
        squashed = (long)((now + IST) / 3600);
        ends[SPLAT_T] = now + 20;
        bugs--;
        return 1;
    }
    if (x < (turned ? 416 : 660) && y < (turned ? 540 : 392)) { ends[TYPED_T] = now + 60; return 1; }
    if (x >= left && y >= top && y < top + 171) {       /* the three small photos from left to right */
        int c = (x - left) / 344;
        photo = c == photo ? photo + 1 : c == 0;
        if (photo < 3) return 0;
        photo = 0;
        ends[LEET_T] = now + 60;
        return 1;
    }
    if (x < left || y < (turned ? 90 : 810) || y > (turned ? 510 : 1222) || !third(3, now)) return 0;
    ends[CRASH_T] = now + 15;
    return 1;
}

/* Draws the page again, and updates the screen only if something looks different */
static void refresh(int page, time_t now) {
    static uint8_t old[PIXELS];
    memcpy(old, canvas, sizeof(old));
    draw_page(page, now);
    if (memcmp(old, canvas, sizeof(old))) show(0);
}

/* The turn is remembered across restarts */
static void save_turn(void) {
    char path[512];
    snprintf(path, sizeof(path), "%s/dash/feeds/turn", assets);
    FILE *f = fopen(path, "w");
    if (f) { fprintf(f, "%d\n", turned); fclose(f); }
}

/* The device clock drifts, so correct it from the weather server's clock. Each reply is used once, while it is fresh.
 * Returns 1 if weather has just arrived. */
static int correct_clock(void) {
    char *h = read_file("feeds/headers", NULL), *d = h ? strcasestr(h, "\ndate: ") : NULL, path[512];
    if (!h) return 0;
    snprintf(path, sizeof(path), "%s/dash/feeds/headers", assets);
    unlink(path);
    struct tm tm = {0};
    if (d && strptime(d + 7, "%a, %d %b %Y %H:%M:%S", &tm)) {
        struct timeval tv = {timegm(&tm), 0};
        if (labs((long)(tv.tv_sec - time(NULL))) > 20) settimeofday(&tv, NULL);
    }
    free(h);
    return 1;
}

static void fetch(const char *what) {
    char cmd[700];
    snprintf(cmd, sizeof(cmd), "sh '%s/../bin/fetch_dash.sh' '%s/dash' %s </dev/null >/dev/null 2>&1 &", assets, assets, what);
    if (system(cmd) < 0) perror("fetch");
}
static void fetch_football(const char *mode, time_t now) {
    char a[12], b[12], c[12], e[12], cmd[80];
    time_t t[4] = {now - 4 * 86400, now + 5 * 86400, now - 45 * 86400, now + 14 * 86400};
    char *o[4] = {a, b, c, e};
    for (int i = 0; i < 4; i++) { struct tm r; gmtime_r(&t[i], &r); strftime(o[i], 12, "%Y-%m-%d", &r); }
    snprintf(cmd, sizeof(cmd), "%s %s %s %s %s", mode, a, b, c, e);
    fetch(cmd);
}

/* Cricket requests used today (the free plan allows 100, counted per UTC day) */
static int cricket_hits(time_t now) {
    char *s = read_file("feeds/hits", NULL), day[12];
    int d = 0, n = 0;
    struct tm r;
    gmtime_r(&now, &r);
    strftime(day, sizeof(day), "%Y%m%d", &r);
    if (s && sscanf(s, "%d %d", &d, &n) == 2 && d != atoi(day)) n = 0;
    free(s);
    return n;
}

/* Called once a minute with the minute number: decides what to download */
static void schedule(time_t now, long m) {
    static long card_try;
    if (m % (now - last_web > 5400 ? 5 : 30) == 0) fetch("web");

    int busy = 0;
    for (int i = 0; i < ngames; i++) if (!games[i].done && now > games[i].start && now < games[i].start + 9000) busy = 1;
    if (m % 60 == 12) fetch_football("football", now);
    else if (busy && m % 5 == 2) fetch_football("scores", now);

    /* A live score costs 1 request, a scorecard costs 10 even when it fails: only ask for one after a result */
    int hits = cricket_hits(now), on = have_hero && !hero.done && now > hero.start - 1500 && now < hero.start + 10 * 3600;
    int every = !on ? 60 : !strcmp(hero.type, "t20") ? 4 : 8;
    if (hits < 85 && m % every == 0) fetch("cricket");
    if (have_last && hits <= 88 && m % 10 == 5 && now - card_try > 6 * 3600) {
        char *card = read_file("feeds/card", NULL), id[40], cmd[60];
        jstr(jget(card, "data"), "id", id, sizeof(id));
        free(card);
        if (strcmp(id, last_done.id) && strspn(last_done.id, "0123456789abcdef-") == strlen(last_done.id)) {
            card_try = now;
            snprintf(cmd, sizeof(cmd), "card %s", last_done.id);
            fetch(cmd);
        }
    }
}

int main(int argc, char **argv) {
    if (argc != 2 && (argc < 5 || argc > 7)) { fprintf(stderr, "usage: dashboard <assets> [out.pgm unixtime page [turn [surprises]]]\n"); return 1; }
    assets = argv[1];
    static const struct { const char *file; Font *font; } fonts[] = {
        {"BarlowCondensed-Medium.ttf", &med}, {"BarlowCondensed-SemiBold.ttf", &semi},
        {"BarlowCondensed-Bold.ttf", &bold}, {"OldStandard-Bold.ttf", &roman}, {"OldStandard-Regular.ttf", &serif},
        {"digits_Gloock.ttf", &gloock}, {"digits_Righteous.ttf", &righteous}, {"digits_Archivo.ttf", &archivo}, {"digits_Rokkitt.ttf", &rokkitt}};
    for (size_t i = 0; i < sizeof(fonts) / sizeof(fonts[0]); i++) {
        unsigned char *f = (unsigned char *)read_file(fonts[i].file, NULL);
        if (!f || !stbtt_InitFont(fonts[i].font, f, 0)) { fprintf(stderr, "bad font %s\n", fonts[i].file); return 1; }
    }

    if (argc >= 5) {
        set_turn(argc > 5 ? atoi(argv[5]) : 0);
        if (argc > 6) test_eggs = atoi(argv[6]);
        time_t now = last_web = atol(argv[3]);
        load_data(now);
        log_worm();
        draw_page(atoi(argv[4]) - 1, now);
        FILE *o = fopen(argv[2], "wb");
        if (!o) { perror(argv[2]); return 1; }
        fprintf(o, "P5 %d %d 255\n", W, H);
        fwrite(canvas, 1, sizeof(canvas), o);
        return fclose(o) != 0;
    }

    signal(SIGTERM, on_sigterm);
    fb_fd = open("/dev/fb0", O_RDWR);
    struct fb_fix_screeninfo fi;
    if (fb_fd < 0 || ioctl(fb_fd, FBIOGET_FSCREENINFO, &fi) < 0) { perror("/dev/fb0"); return 1; }
    fb_stride = fi.line_length;
    fb_mem = mmap(NULL, fi.smem_len, PROT_READ | PROT_WRITE, MAP_SHARED, fb_fd, 0);
    if (fb_mem == MAP_FAILED) { perror("mmap"); return 1; }
    int key = open("/dev/input/event0", O_RDONLY | O_NONBLOCK), touch = open("/dev/input/event1", O_RDONLY | O_NONBLOCK);
    if (touch >= 0) ioctl(touch, EVIOCGRAB, 1);

    int page = 0, down = 0, moved = 0, tx = 0, ty = 0, sx = 0, sy = 0, rc = 0;
    time_t now = time(NULL), page_since = now;
    long minute = now / 60;
    char stamp[40] = "";
    char old_reply[512];
    snprintf(old_reply, sizeof(old_reply), "%s/dash/feeds/headers", assets);
    unlink(old_reply);          /* its time has passed */
    char *way = read_file("feeds/turn", NULL);
    if (way) set_turn(atoi(way) > 0 ? 1 : atoi(way) < 0 ? -1 : 0);
    free(way);
    load_data(now);
    draw_page(page, now);
    show(1);
    fetch("web");
    fetch_football("football", now);
    if (cricket_hits(now) < 85) fetch("cricket");

    while (running) {
        struct pollfd p[2] = {{key, POLLIN, 0}, {touch, POLLIN, 0}};
        poll(p, 2, 1000);
        struct input_event ev;
        while (key >= 0 && read(key, &ev, sizeof(ev)) == (ssize_t)sizeof(ev))
            if (ev.type == EV_KEY && ev.code == KEY_POWER && ev.value == 1) { rc = EXIT_TO_KINDLE; running = 0; }

        int turn = 0, tilt = 0, tap = 0;
        while (touch >= 0 && read(touch, &ev, sizeof(ev)) == (ssize_t)sizeof(ev)) {
            if (ev.type == EV_ABS && ev.code == ABS_MT_POSITION_X) { tx = ev.value; moved = 1; }
            else if (ev.type == EV_ABS && ev.code == ABS_MT_POSITION_Y) { ty = ev.value; moved = 1; }
            else if (ev.type == EV_SYN && ev.code == SYN_REPORT) {
                if (moved && !down) { down = 1; sx = tx; sy = ty; }
                else if (!moved && down) {          /* a report without a position means the finger lifted */
                    down = 0;
                    int dx = turned ? turned * (sy - ty) : tx - sx, dy = turned ? turned * (tx - sx) : ty - sy;     /* as seen by the reader */
                    if (abs(dx) > 130 && abs(dx) > abs(dy)) turn = dx < 0 ? 1 : -1;
                    else if (abs(dy) > 200 && abs(dy) > 2 * abs(dx)) tilt = dy < 0 ? 1 : -1;
                    else if (abs(dx) < 40 && abs(dy) < 40) {
                        int x = turned > 0 ? W - 1 - ty : turned ? ty : tx, y = turned > 0 ? tx : turned ? H - 1 - tx : ty;
                        tap |= page ? tapped_more(page, x, y, time(NULL)) : tapped(x, y, time(NULL));
                    }
                }
                moved = 0;
            }
        }

        now = time(NULL);
        if (page && now - page_since > 300) turn = -page;       /* drift back to the clock after five minutes */
        if (tilt && abs(turned + tilt) < 2) {
            set_turn(turned + tilt);
            save_turn();
            page_since = now;
            draw_page(page, now);
            show(1);
        }
        static time_t next;         /* when a surprise ends */
        if (tap) page_since = now;
        if (tap || (next && now >= next)) refresh(page, now);
        next = next_end(now);
        if (turn && page + turn >= 0 && page + turn < PAGES) {
            page += turn;
            page_since = now;
            draw_page(page, now);
            show(1);
        }

        if (correct_clock()) now = last_web = time(NULL);
        char *s = read_file("feeds/stamp", NULL);
        if (s && strcmp(s, stamp)) {
            snprintf(stamp, sizeof(stamp), "%s", s);
            load_data(now);
            if (strstr(s, "cricket")) { log_worm(); watch_wickets(now); }
            refresh(page, now);
        }
        free(s);

        long m = now / 60;
        if (m == minute) continue;
        minute = m;
        schedule(now, m);
        if (page) continue;
        if (m % 60 == 0) load_data(now);
        draw_page(0, now);
        show(m % 10 == 0);      /* a flash every ten minutes clears faint traces of old digits */
    }
    if (touch >= 0) ioctl(touch, EVIOCGRAB, 0);
    return rc;
}
