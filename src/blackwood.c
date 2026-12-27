/*
 * Blackwood OS — Haunted Country House Interface for Kindle Paperwhite 3 (Wario)
 * Target: ARMv7 soft-float Linux 3.0.35-lab126, 1072x1448 8-bit grayscale EPDC
 *
 * Look: 19th-century Victorian copperplate book engraving. No icons. No menus.
 * Rooms are navigated by touching doors, archways, objects, and people.
 */

#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <linux/fb.h>
#include <linux/input.h>
#include <math.h>
#include <poll.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#include "bw_font.h"
#include "mxcfb-kindle.h"

#define W 1072
#define H 1448
#define EXIT_TO_KINDLE 42

enum Room {
    ROOM_ENTRANCE = 0,
    ROOM_DRAWING  = 1,
    ROOM_CELLAR   = 2,
    ROOM_COUNT    = 3
};

struct Suspect {
    const char *name;
    const char *role;
    const char *hall_note;
    const char *hall_whisper;
    const char *replies[4];
};

static const struct Suspect SUSPECTS[4] = {
    {
        "Mrs. Vance",
        "The Housekeeper",
        "Mrs. Vance stands near the arch, clutching her iron key-ring.",
        "\"His Lordship rang no bell after midnight. Yet at 3:10 a.m., I smelled lamp-smoke beneath the Study door — and saw mud by the cellar stair.\"",
        {
            "\"I locked the pantry at eleven, sir. Only Dr. Ashworth asked for hot water and the brandy decanter.\"",
            "\"The arsenic tin for the cellar rats vanished on Saturday. Dr. Ashworth claimed he threw it in the bog.\"",
            "\"Listen to the mirror in the hall. Wipe the frost and the old glass remembers what was written upon it.\"",
            "\"His Lordship told me on Sunday night: 'Tomorrow the constable comes, and one gentleman leaves in irons.'\""
        }
    },
    {
        "Dr. Ashworth",
        "The Family Physician",
        "Dr. Ashworth checks his pocket-watch beside the wainscot.",
        "\"A tragic heart seizure, nothing more. Do not trouble yourself with morbid fancies — the damp air clouds the judgement.\"",
        {
            "\"I retired at midnight sharp. Yes, I poured Lord Blackwood a brandy, to steady his nerves — quite ordinary.\"",
            "\"Bitter almonds? Ah — yes, I fancied I smelled a trace on the rim, like prussic acid... or perhaps just old oak.\"",
            "\"The railway bonds in his desk? Mere medical stipends owed to me! Who told you to pry into private ledgers?\"",
            "\"You have no proof. The snow will melt by Sunday, and I have patients waiting in London.\""
        }
    },
    {
        "Clara Blackwood",
        "The Niece",
        "Clara Blackwood watches the rain-streaked gothic window.",
        "\"Uncle Alistair burned a letter in the grate before supper. Half a seal remained in the ashes — stamped with a caduceus.\"",
        {
            "\"I could not sleep. At two in the morning, footsteps crossed from the Library toward Uncle's Study.\"",
            "\"Dr. Ashworth insisted on examining the body alone before anyone else entered. He washed out the brandy glass himself!\"",
            "\"Uncle discovered three thousand pounds missing from the trust. He did not blame me — he pitied me.\"",
            "\"Look closely at what Ashworth says of the poison's scent. Arsenic is odourless; only a liar invents almonds.\""
        }
    },
    {
        "Major Finch",
        "The Old Friend",
        "Major Finch warms his hands, eyeing the grandfather clock.",
        "\"The hall clock stopped when the Study door slammed at 3:10, then started again. Someone hurried past my door breathing hard.\"",
        {
            "\"Alistair was sharp as a sabre at midnight. Heart failure? Humbug. A soldier knows poison when he sees it.\"",
            "\"Ashworth owed half the clubs in Pall Mall. Last week he suddenly boasted his debts were settled.\"",
            "\"I kept watch from the landing at 2:45 a.m. Vance was asleep; Clara was weeping in the conservatory.\"",
            "\"Save your accusation for Sunday. Name the wrong soul and the devil walks free down the drive.\""
        }
    }
};

static int fb_fd = -1;
static int touch_fd = -1;
static int key_fd = -1;
static uint8_t *fb_mem = NULL;
static size_t fb_smem_len = 0;
static uint32_t fb_stride = 1088;
static uint32_t update_marker = 1;

static uint8_t plates[ROOM_COUNT][W * H];
static uint8_t canvas[W * H];
static uint8_t ledger_ink[W * H]; /* 0 = clean, 255 = user ink stroke */

static volatile sig_atomic_t running = 1;
static volatile sig_atomic_t force_crash = 0;

static enum Room cur_room = ROOM_ENTRANCE;
static int sleeping_night = 0;
static int saved_brightness = 1600;
static int mirror_ghost_state = 0;
static int hall_card_open = 0;
static int drawing_suspect_override = -1;
static int suspect_q_count[4] = {0, 0, 0, 0};
static char last_reply[512] =
    "Write your question upon the left page with your finger, then touch the inkwell. Touch the armchair to summon another member of the household.";
static char weather_desc[64] = "Rain & moorland mist";
static int weather_code = 61; /* rain */
static int wifi_houses = 3;

/* Secret gesture state: top-left then bottom-right within 3s */
static time_t secret_tl_time = 0;

static void on_sigterm(int sig) {
    (void)sig;
    running = 0;
}

static void on_sigusr1(int sig) {
    (void)sig;
    /* Intentional crash hook to test watchdog recovery (Step 6) */
    force_crash = 1;
}

/* ---------- Hardware helpers ---------- */

static int read_int_file(const char *path, int def_val) {
    FILE *f = fopen(path, "r");
    if (!f) return def_val;
    int v = def_val;
    if (fscanf(f, "%d", &v) != 1) v = def_val;
    fclose(f);
    return v;
}

static void write_int_file(const char *path, int val) {
    FILE *f = fopen(path, "w");
    if (!f) return;
    fprintf(f, "%d\n", val);
    fclose(f);
}

static int get_battery_pct(void) {
    int c = read_int_file("/sys/class/power_supply/max77696-battery/capacity", 75);
    if (c < 0) c = 0;
    if (c > 100) c = 100;
    return c;
}

static int get_brightness(void) {
    return read_int_file("/sys/class/backlight/max77696-bl/brightness", 1600);
}

static void set_brightness(int b) {
    if (b < 0) b = 0;
    if (b > 4095) b = 4095;
    write_int_file("/sys/class/backlight/max77696-bl/brightness", b);
}

static void load_state_files(void) {
    FILE *wf = fopen("/mnt/us/blackwood/state/weather.txt", "r");
    if (wf) {
        int code = 61;
        char buf[64] = {0};
        if (fscanf(wf, "%d %63[^\n]", &code, buf) >= 1) {
            weather_code = code;
            if (buf[0]) snprintf(weather_desc, sizeof(weather_desc), "%s", buf);
        }
        fclose(wf);
    }
    int houses = read_int_file("/mnt/us/blackwood/state/wifi_houses.txt", -1);
    if (houses >= 0 && houses <= 12) wifi_houses = houses;
}

/* Push rectangle from canvas[] to /dev/fb0 and trigger EPDC refresh */
static void fb_flush_rect(int x, int y, int w, int h, uint32_t waveform, uint32_t upd_mode, int wait_complete) {
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > W) w = W - x;
    if (y + h > H) h = H - y;
    if (w <= 0 || h <= 0 || !fb_mem) return;

    /* Align x & w to 2px for EPDC safety */
    if (x & 1) { x--; w++; }
    if ((x + w) & 1) { if (x + w < W) w++; else w--; }
    if (w <= 0) return;

    for (int row = y; row < y + h; row++) {
        memcpy(fb_mem + (size_t)row * fb_stride + x, canvas + (size_t)row * W + x, (size_t)w);
    }

    struct mxcfb_update_data upd;
    memset(&upd, 0, sizeof(upd));
    upd.update_region.left   = (uint32_t)x;
    upd.update_region.top    = (uint32_t)y;
    upd.update_region.width  = (uint32_t)w;
    upd.update_region.height = (uint32_t)h;
    upd.waveform_mode        = waveform;
    upd.update_mode          = upd_mode;
    upd.temp                 = TEMP_USE_AUTO;
    upd.update_marker        = ++update_marker;
    if (waveform == WAVEFORM_MODE_DU || waveform == WAVEFORM_MODE_A2) {
        upd.flags = 0;
    }

    if (ioctl(fb_fd, MXCFB_SEND_UPDATE, &upd) < 0) {
        /* Fallback to WAVEFORM_MODE_GC16 if auto/specific waveform rejected */
        upd.waveform_mode = WAVEFORM_MODE_GC16;
        ioctl(fb_fd, MXCFB_SEND_UPDATE, &upd);
    }

    if (wait_complete) {
        struct mxcfb_update_marker_data mk = { upd.update_marker, 0 };
        ioctl(fb_fd, MXCFB_WAIT_FOR_UPDATE_COMPLETE, &mk);
    }
}

/* ---------- Drawing primitives on canvas[] ---------- */

static inline void put_px(int x, int y, uint8_t v) {
    if ((unsigned)x < W && (unsigned)y < H) {
        canvas[y * W + x] = v;
    }
}

static inline void blend_ink(int x, int y, int alpha, uint8_t ink_gray) {
    if ((unsigned)x >= W || (unsigned)y >= H || alpha <= 0) return;
    if (alpha >= 255) {
        canvas[y * W + x] = ink_gray;
        return;
    }
    int bg = canvas[y * W + x];
    canvas[y * W + x] = (uint8_t)((bg * (255 - alpha) + ink_gray * alpha) / 255);
}

static void fill_rect(int x, int y, int w, int h, uint8_t v) {
    for (int j = y; j < y + h; j++) {
        if ((unsigned)j >= H) continue;
        for (int i = x; i < x + w; i++) {
            if ((unsigned)i < W) canvas[j * W + i] = v;
        }
    }
}

static void fill_disc(int cx, int cy, int r, uint8_t v) {
    int r2 = r * r;
    for (int dy = -r; dy <= r; dy++) {
        for (int dx = -r; dx <= r; dx++) {
            if (dx * dx + dy * dy <= r2) put_px(cx + dx, cy + dy, v);
        }
    }
}

static void draw_line_thick(int x0, int y0, int x1, int y1, int radius, uint8_t v) {
    int dx = abs(x1 - x0), sx = x0 < x1 ? 1 : -1;
    int dy = -abs(y1 - y0), sy = y0 < y1 ? 1 : -1;
    int err = dx + dy;
    for (;;) {
        if (radius <= 0) put_px(x0, y0, v);
        else fill_disc(x0, y0, radius, v);
        if (x0 == x1 && y0 == y1) break;
        int e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}

static void draw_rect_border(int x, int y, int w, int h, int thick, uint8_t v) {
    fill_rect(x, y, w, thick, v);
    fill_rect(x, y + h - thick, w, thick, v);
    fill_rect(x, y, thick, h, v);
    fill_rect(x + w - thick, y, thick, h, v);
}

static void draw_glyph(int x, int y, char c, int italic, int scale, uint8_t ink_gray) {
    if (c < 32 || c > 126) c = '?';
    const unsigned char *g = (italic ? bw_font_italic : bw_font_serif)[c - 32];
    for (int gy = 0; gy < BW_GH; gy++) {
        for (int gx = 0; gx < BW_GW; gx++) {
            int a = g[gy * BW_GW + gx];
            if (a <= 12) continue;
            for (int sy = 0; sy < scale; sy++) {
                for (int sx = 0; sx < scale; sx++) {
                    blend_ink(x + gx * scale + sx, y + gy * scale + sy, a, ink_gray);
                }
            }
        }
    }
}

static int text_px_width(const char *s, int italic, int scale) {
    int w = 0;
    const unsigned char *adv = italic ? bw_adv_italic : bw_adv_serif;
    for (const char *p = s; *p && *p != '\n'; p++) {
        char c = (*p < 32 || *p > 126) ? '?' : *p;
        w += adv[c - 32] * scale;
    }
    return w;
}

static void draw_text(int x, int y, const char *s, int italic, int scale, uint8_t ink_gray) {
    int cx = x;
    const unsigned char *adv = italic ? bw_adv_italic : bw_adv_serif;
    for (const char *p = s; *p; p++) {
        if (*p == '\n') {
            cx = x;
            y += (BW_GH + 4) * scale;
            continue;
        }
        char c = (*p < 32 || *p > 126) ? '?' : *p;
        draw_glyph(cx, y, c, italic, scale, ink_gray);
        cx += adv[c - 32] * scale;
    }
}

/* Word-wrapped proportional engraved typography inside a bounding box */
static int draw_text_wrapped(int x, int y, int max_w, int line_h, const char *s, int italic, int scale, uint8_t ink_gray) {
    char buf[1024];
    snprintf(buf, sizeof(buf), "%s", s);
    int cur_y = y;
    char line[256] = {0};

    char *tok = strtok(buf, " ");
    while (tok) {
        char candidate[256];
        if (line[0]) snprintf(candidate, sizeof(candidate), "%s %s", line, tok);
        else snprintf(candidate, sizeof(candidate), "%s", tok);

        if (line[0] && text_px_width(candidate, italic, scale) > max_w) {
            draw_text(x, cur_y, line, italic, scale, ink_gray);
            cur_y += line_h;
            snprintf(line, sizeof(line), "%s", tok);
        } else {
            snprintf(line, sizeof(line), "%s", candidate);
        }
        tok = strtok(NULL, " ");
    }
    if (line[0]) {
        draw_text(x, cur_y, line, italic, scale, ink_gray);
        cur_y += line_h;
    }
    return cur_y;
}

/* Engraved parchment notice card (no UI chrome — looks like a folded deckle-edge note) */
static void draw_parchment_note(int x, int y, int w, int h, const char *title, const char *body, const char *footer) {
    /* Drop shadow in cross-hatched lines */
    for (int j = y + 8; j < y + h + 8; j += 2) {
        for (int i = x + 8; i < x + w + 8; i += 2) {
            put_px(i, j, 0x00);
        }
    }
    fill_rect(x, y, w, h, 0xF8);
    draw_rect_border(x, y, w, h, 3, 0x00);
    draw_rect_border(x + 7, y + 7, w - 14, h - 14, 1, 0x30);

    int ty = y + 20;
    if (title && title[0]) {
        draw_text(x + 22, ty, title, 0, 1, 0x00);
        ty += 30;
        draw_line_thick(x + 22, ty - 4, x + w - 22, ty - 4, 0, 0x50);
        ty += 8;
    }
    if (body && body[0]) {
        ty = draw_text_wrapped(x + 22, ty, w - 44, 28, body, 1, 1, 0x10);
    }
    if (footer && footer[0]) {
        draw_text(x + 22, y + h - 34, footer, 1, 1, 0x45);
    }
}

/* ---------- Diegetic House Elements ---------- */

static void get_ist_time(struct tm *out_tm) {
    /* Kindle hardware clock is UTC; apply IST (+05:30) */
    time_t now = time(NULL) + (5 * 3600 + 30 * 60);
    gmtime_r(&now, out_tm);
}

static int current_suspect_in_room(enum Room r) {
    struct tm t;
    get_ist_time(&t);
    int slot = (t.tm_min / 15) % 4; /* Shifts every 15 minutes in real time! */
    if (r == ROOM_ENTRANCE) return slot;
    if (r == ROOM_DRAWING) {
        if (drawing_suspect_override >= 0) return drawing_suspect_override % 4;
        return (slot + 1) % 4;
    }
    return -1;
}

/* Draw live Grandfather Clock hands & swinging brass pendulum inside entrance_hall */
static void render_grandfather_clock(void) {
    const int cx = 195, cy = 436, r = 51;
    struct tm t;
    get_ist_time(&t);

    /* Clean inner white dial */
    fill_disc(cx, cy, r, 0xFF);

    /* 12 engraved hour ticks around the perimeter */
    for (int i = 0; i < 12; i++) {
        double ang = (i * 30.0 - 90.0) * M_PI / 180.0;
        int r_in = (i % 3 == 0) ? (r - 11) : (r - 6);
        int x0 = cx + (int)round(cos(ang) * r_in);
        int y0 = cy + (int)round(sin(ang) * r_in);
        int x1 = cx + (int)round(cos(ang) * (r - 2));
        int y1 = cy + (int)round(sin(ang) * (r - 2));
        draw_line_thick(x0, y0, x1, y1, (i % 3 == 0) ? 1 : 0, 0x00);
    }

    /* Minute hand */
    double min_ang = ((t.tm_min * 6.0) - 90.0) * M_PI / 180.0;
    int mx = cx + (int)round(cos(min_ang) * (r - 12));
    int my = cy + (int)round(sin(min_ang) * (r - 12));
    draw_line_thick(cx, cy, mx, my, 1, 0x00);

    /* Hour hand */
    double hr_ang = (((t.tm_hour % 12) + t.tm_min / 60.0) * 30.0 - 90.0) * M_PI / 180.0;
    int hx = cx + (int)round(cos(hr_ang) * (r - 23));
    int hy = cy + (int)round(sin(hr_ang) * (r - 23));
    draw_line_thick(cx, cy, hx, hy, 2, 0x00);

    /* Center brass pin */
    fill_disc(cx, cy, 4, 0x00);
    fill_disc(cx, cy, 1, 0xFF);

    /* Swinging pendulum inside dark clock trunk (x:160..230, y:585..820) */
    int swing = ((t.tm_min % 2) == 0) ? -12 : 12;
    if (sleeping_night) swing = 0;
    int px_top = 195, py_top = 575;
    int px_bob = 195 + swing, py_bob = 785;
    draw_line_thick(px_top, py_top, px_bob, py_bob, 1, 0xC8);
    fill_disc(px_bob, py_bob, 18, 0xB8);
    fill_disc(px_bob - 4, py_bob - 4, 7, 0xF0);
    draw_line_thick(px_bob - 14, py_bob + 8, px_bob + 14, py_bob + 8, 0, 0x40);
}

/* Draw burning wax candle scaled to real Kindle battery % on top of brass chamberstick (x=930, y=1180) */
static void render_battery_candle(int base_x, int base_y, int max_h, int width) {
    int pct = get_battery_pct();
    int h = 14 + (pct * (max_h - 14)) / 100;
    int top_y = base_y - h;
    int left = base_x - width / 2;

    /* Wax body with Victorian cross-hatched left shadow */
    fill_rect(left, top_y, width, h, 0xF4);
    for (int y = top_y; y < base_y; y++) {
        /* Left shadow hatching */
        for (int x = left; x < left + width / 3; x++) {
            if ((y % 3) == 0 || x < left + 3) put_px(x, y, 0x25);
        }
        if ((y % 5) == 0) {
            for (int x = left + width / 3; x < left + width / 2; x++) put_px(x, y, 0x70);
        }
    }
    draw_rect_border(left, top_y, width, h, 2, 0x00);

    /* Wax drip on right side */
    draw_line_thick(left + width - 5, top_y + 3, left + width - 5, top_y + (h > 28 ? 24 : h / 2), 1, 0x00);
    fill_disc(left + width - 5, top_y + (h > 28 ? 25 : h / 2), 2, 0xFF);

    /* Black braided wick */
    draw_line_thick(base_x, top_y, base_x + 1, top_y - 11, 1, 0x00);

    if (pct > 3) {
        /* Luminous engraved teardrop flame + subtle halo rings */
        int fy = top_y - 24;
        for (int r = 28; r >= 18; r -= 5) {
            for (int a = 0; a < 36; a++) {
                double th = a * 10.0 * M_PI / 180.0;
                put_px(base_x + (int)(cos(th) * r), fy + (int)(sin(th) * r), 0xFF);
            }
        }
        /* Outer black ink contour of flame */
        for (int dy = -16; dy <= 12; dy++) {
            int half = (dy < 0) ? (16 + dy) * 8 / 16 : (12 - dy) * 8 / 12;
            for (int dx = -half - 2; dx <= half + 2; dx++) {
                if (abs(dx) >= half) put_px(base_x + dx, fy + dy, 0x00);
                else put_px(base_x + dx, fy + dy, 0xFF);
            }
        }
        fill_disc(base_x, fy + 4, 2, 0x40);
    }
}

/* Draw weather + neighbouring Wi-Fi estate houses inside the 4 dark Gothic window panes */
static void render_window_weather_and_neighbours(void) {
    /* Four gothic lancet panes roughly at x: 350..402, 412..464, 474..524, 534..580; y: 410..635 */
    const int pane_x[4] = { 354, 415, 476, 535 };
    const int pane_w[4] = {  46,  46,  45,  42 };

    /* Crescent moon in pane 2 on clear/night or rain streaks in storm */
    if (weather_code >= 50 || sleeping_night) {
        /* Fine diagonal silver rain streaks across the dark glass */
        for (int p = 0; p < 4; p++) {
            for (int k = 0; k < 9; k++) {
                int rx = pane_x[p] + ((k * 13 + p * 7) % (pane_w[p] - 10)) + 4;
                int ry = 420 + ((k * 23 + p * 17) % 175);
                draw_line_thick(rx, ry, rx - 5, ry + 18, 0, 0xD8);
            }
        }
    }
    /* Pale crescent moon centered cleanly inside 3rd lancet pane */
    fill_disc(501, 455, 13, 0xF2);
    fill_disc(494, 451, 12, 0x24);

    /* Neighbouring houses along the distant dark moorland horizon (y ≈ 620..642)
     * Driven by real nearby Wi-Fi networks! */
    int count = wifi_houses;
    if (count > 8) count = 8;
    for (int h = 0; h < count; h++) {
        int p = h % 4;
        int hx = pane_x[p] + 8 + (h / 4) * 22;
        int hy = 626 - (h % 2) * 5;
        /* Tiny dark gable silhouette + glowing white windows */
        fill_rect(hx - 2, hy - 4, 14, 12, 0x10);
        fill_rect(hx, hy, 3, 4, 0xFF);
        fill_rect(hx + 6, hy, 3, 4, 0xF0);
    }
}

/* Draw engraved oval cameo silhouette of the suspect currently present in the Entrance Hall */
static void render_suspect_cameo(int cx, int cy, int suspect_idx) {
    if (suspect_idx < 0 || suspect_idx >= 4) return;
    const int rx = 44, ry = 58;

    /* Oval copperplate frame */
    for (int dy = -ry - 4; dy <= ry + 4; dy++) {
        for (int dx = -rx - 4; dx <= rx + 4; dx++) {
            double d = (double)(dx * dx) / (rx * rx) + (double)(dy * dy) / (ry * ry);
            double d_out = (double)(dx * dx) / ((rx + 4) * (rx + 4)) + (double)(dy * dy) / ((ry + 4) * (ry + 4));
            if (d <= 1.0) {
                /* Cross-hatched parlor background */
                uint8_t bg = ((dx + dy) % 4 == 0) ? 0xD0 : 0xF4;
                put_px(cx + dx, cy + dy, bg);
            } else if (d_out <= 1.0) {
                put_px(cx + dx, cy + dy, 0x00);
            }
        }
    }

    /* Distinct Victorian silhouette head & shoulders per suspect */
    fill_disc(cx, cy - 16, 15, 0x15);                        /* head */
    for (int dy = 2; dy <= 44; dy++) {                       /* shoulders/coat */
        int hw = 12 + (dy * 22) / 44;
        for (int dx = -hw; dx <= hw; dx++) {
            double d = (double)(dx * dx) / (rx * rx) + (double)((dy + 2) * (dy + 2)) / (ry * ry);
            if (d <= 0.94) put_px(cx + dx, cy + dy, 0x18);
        }
    }
    /* Suspect details: bun (Vance), spectacles (Ashworth), veil (Clara), collar/mustache (Finch) */
    if (suspect_idx == 0) {
        fill_disc(cx - 12, cy - 26, 7, 0x15); /* housekeeper bun */
        fill_rect(cx - 6, cy + 4, 12, 5, 0xF0); /* white collar */
    } else if (suspect_idx == 1) {
        fill_rect(cx + 8, cy - 19, 7, 3, 0xF0); /* glint of spectacles */
        fill_rect(cx - 4, cy + 4, 8, 12, 0xF0); /* cravat */
    } else if (suspect_idx == 2) {
        draw_line_thick(cx - 16, cy - 28, cx - 22, cy + 16, 1, 0x30); /* mourning veil */
    } else {
        fill_rect(cx + 10, cy - 11, 7, 3, 0x15); /* military mustache */
        fill_disc(cx + 8, cy + 16, 2, 0xF0);     /* brass coat button */
    }

    /* Small centered engraved nameplate underneath */
    int tw = text_px_width(SUSPECTS[suspect_idx].name, 1, 1);
    int nw = tw + 22, nh = 28;
    fill_rect(cx - nw / 2, cy + ry + 6, nw, nh, 0xF8);
    draw_rect_border(cx - nw / 2, cy + ry + 6, nw, nh, 1, 0x00);
    draw_text(cx - tw / 2, cy + ry + 8, SUSPECTS[suspect_idx].name, 1, 1, 0x00);
}

/* ---------- Full Room Compositing ---------- */

static void render_room(int full_flash) {
    memcpy(canvas, plates[cur_room], sizeof(canvas));

    if (cur_room == ROOM_ENTRANCE) {
        render_grandfather_clock();
        render_window_weather_and_neighbours();
        render_battery_candle(929, 1205, 175, 26);

        int sidx = current_suspect_in_room(ROOM_ENTRANCE);
        render_suspect_cameo(655, 950, sidx);

        if (hall_card_open == 1 && sidx >= 0) {
            draw_parchment_note(150, 960, 760, 250,
                                SUSPECTS[sidx].name,
                                SUSPECTS[sidx].hall_whisper,
                                "(Touch anywhere to fold note — or step through the right archway to question)");
        } else if (hall_card_open == 2) {
            struct tm t;
            get_ist_time(&t);
            char clk_msg[256];
            snprintf(clk_msg, sizeof(clk_msg),
                     "The tall clock ticks at %02d:%02d. Outside: %s (%d lit neighbouring estates). "
                     "Lord Blackwood died at 03:10 Monday. Sunday at midnight, you must make one accusation.",
                     t.tm_hour, t.tm_min, weather_desc, wifi_houses);
            draw_parchment_note(150, 960, 760, 240,
                                "The Hall Grandfather Clock",
                                clk_msg,
                                "(Touch anywhere to dismiss)");
        }
    } else if (cur_room == ROOM_DRAWING) {
        int sidx = current_suspect_in_room(ROOM_DRAWING);
        /* Cameo portrait above the leather wingback armchair */
        render_suspect_cameo(835, 310, sidx);

        /* Faint engraved header on left & right pages of the open ledger */
        draw_text(155, 835, "Your Question (write with finger):", 1, 1, 0x55);
        char rhead[96];
        snprintf(rhead, sizeof(rhead), "%s replies:", SUSPECTS[sidx].name);
        draw_text(535, 815, rhead, 0, 1, 0x15);
        draw_text_wrapped(535, 855, 365, 29, last_reply, 1, 1, 0x08);
        draw_text(535, 1215, "[Dip inkwell to ask  |  Left arch: Hall]", 1, 1, 0x55);

        /* Restore any active handwritten ink on the left ledger page */
        for (int y = 800; y < 1310; y++) {
            for (int x = 110; x < 525; x++) {
                if (ledger_ink[y * W + x]) canvas[y * W + x] = 0x00;
            }
        }
    } else if (cur_room == ROOM_CELLAR) {
        int pct = get_battery_pct();
        int bl  = get_brightness();
        /* Three battery tallow candles on the lower-right stone ledge (y=990) */
        render_battery_candle(755, 990, 145, 24);
        render_battery_candle(830, 1005, 160, 26);
        render_battery_candle(905, 995, 135, 24);

        /* Subtle etched stone inscriptions — no menus, pure engraving */
        char inscription[160];
        snprintf(inscription, sizeof(inscription),
                 "Tallow remaining: %d%%   |   Lantern wick: %d / 10   |   Distant estates: %d",
                 pct, (bl * 10 + 2047) / 4095, wifi_houses);
        draw_parchment_note(90, 1280, 890, 130,
                            "The Cellar Vaults",
                            inscription,
                            "Touch upper chain/lantern to brighten, barrels to dim, iron key on pillar for Kindle.");
    }

    if (sleeping_night) {
        /* "When it sleeps, the screen shows the house at night, and sometimes something has moved." */
        memcpy(canvas, plates[ROOM_ENTRANCE], sizeof(canvas));
        render_grandfather_clock();
        render_window_weather_and_neighbours();
        /* Darken whole hall into deep nocturnal chiaroscuro */
        for (int i = 0; i < W * H; i++) {
            canvas[i] = (uint8_t)((canvas[i] * 42) / 100);
        }
        /* Something has moved in the dark: pale ghostly writing across the mirror! */
        fill_rect(466, 793, 104, 162, 0x22);
        draw_text(476, 835, "03:10", 1, 1, 0xE8);
        draw_text(472, 870, "BRANDY", 1, 1, 0xD8);
        draw_text(472, 905, "ASHWORTH", 1, 1, 0xC8);
        render_battery_candle(929, 1205, 175, 26);
    }

    fb_flush_rect(0, 0, W, H,
                  WAVEFORM_MODE_GC16,
                  full_flash ? UPDATE_MODE_FULL : UPDATE_MODE_PARTIAL,
                  1);
}

/* ---------- E-Ink Physical Ghost-Trace Hidden Clue ----------
 * Proves on real hardware that e-ink microcapsule remanence hides a readable clue!
 * 1. Stamps bold black-ink clue into the white wall mirror (463..572, 790..958) with GC16.
 * 2. Holds 380 ms so the black pigment particles seat fully at the top surface.
 * 3. Overwrites the mirror pixels in /dev/fb0 back to pure 0xFF WHITE using WAVEFORM_MODE_DU
 *    (non-flashing partial update), leaving an eerie physical ghost trace in the e-ink!
 */
static void trigger_mirror_ghost_clue(void) {
    const int mx = 463, my = 790, mw = 109, mh = 168;
    if (mirror_ghost_state == 0) {
        fill_rect(mx, my, mw, mh, 0xFF);
        draw_text(mx + 12, my + 20, "3:10 AM", 0, 1, 0x00);
        draw_text(mx + 10, my + 55, "ARSENIC", 0, 1, 0x00);
        draw_text(mx + 12, my + 90, "HAS NO", 1, 1, 0x00);
        draw_text(mx + 14, my + 122, "SCENT.", 1, 1, 0x00);
        /* Seat dark pigment deeply */
        fb_flush_rect(mx, my, mw, mh, WAVEFORM_MODE_GC16, UPDATE_MODE_PARTIAL, 1);
        usleep(380000);
        /* Overwrite framebuffer back to pure white, refresh with fast DU (no flash!) -> physical ghost trace remains! */
        fill_rect(mx, my, mw, mh, 0xFF);
        fb_flush_rect(mx, my, mw, mh, WAVEFORM_MODE_DU, UPDATE_MODE_PARTIAL, 1);
        mirror_ghost_state = 1;
    } else {
        /* Second touch performs a full flashing GC16 wipe on the mirror to banish the trace */
        fill_rect(mx, my, mw, mh, 0xFF);
        fb_flush_rect(mx, my, mw, mh, WAVEFORM_MODE_GC16, UPDATE_MODE_FULL, 1);
        mirror_ghost_state = 0;
    }
}

/* Save left ledger page handwriting as PGM and query AI bridge (or deterministic offline suspect engine) */
static void submit_handwritten_question(void) {
    const int lx = 120, ly = 820, lw = 395, lh = 450;
    int ink_pixels = 0;

    mkdir("/mnt/us/blackwood/state", 0755);
    FILE *pgm = fopen("/mnt/us/blackwood/state/question.pgm", "wb");
    if (pgm) {
        fprintf(pgm, "P5\n%d %d\n255\n", lw, lh);
        for (int y = ly; y < ly + lh; y++) {
            for (int x = lx; x < lx + lw; x++) {
                uint8_t v = ledger_ink[y * W + x] ? 0x00 : 0xFF;
                if (v == 0x00) ink_pixels++;
                fputc(v, pgm);
            }
        }
        fclose(pgm);
    } else {
        for (int y = ly; y < ly + lh; y++)
            for (int x = lx; x < lx + lw; x++)
                if (ledger_ink[y * W + x]) ink_pixels++;
    }

    int sidx = current_suspect_in_room(ROOM_DRAWING);
    if (ink_pixels < 40) {
        snprintf(last_reply, sizeof(last_reply),
                 "%s glances at the blank page: \"You have written nothing, Inspector. Inscribe your question on the left leaf first.\"",
                 SUSPECTS[sidx].name);
    } else {
        /* Try live laptop AI bridge (192.168.15.201:8765) with 4s timeout via ask_ai.sh if present */
        int got_ai = 0;
        if (access("/mnt/us/blackwood/bin/ask_ai.sh", X_OK) == 0) {
            char cmd[256];
            snprintf(cmd, sizeof(cmd), "/mnt/us/blackwood/bin/ask_ai.sh %d /mnt/us/blackwood/state/question.pgm", sidx);
            FILE *fp = popen(cmd, "r");
            if (fp) {
                char ai_buf[480] = {0};
                size_t n = fread(ai_buf, 1, sizeof(ai_buf) - 1, fp);
                int rc = pclose(fp);
                if (rc == 0 && n > 8) {
                    /* Strip newlines */
                    for (size_t i = 0; i < n; i++) if (ai_buf[i] == '\n' || ai_buf[i] == '\r') ai_buf[i] = ' ';
                    snprintf(last_reply, sizeof(last_reply), "%s", ai_buf);
                    got_ai = 1;
                }
            }
        }
        if (!got_ai) {
            int q = suspect_q_count[sidx] % 4;
            suspect_q_count[sidx]++;
            snprintf(last_reply, sizeof(last_reply), "%s", SUSPECTS[sidx].replies[q]);
        }

        /* Log to persistent case notebook */
        FILE *nb = fopen("/mnt/us/blackwood/state/notebook.txt", "a");
        if (nb) {
            struct tm t;
            get_ist_time(&t);
            fprintf(nb, "[%02d:%02d] Questioned %s (%d ink pts) -> %s\n",
                    t.tm_hour, t.tm_min, SUSPECTS[sidx].name, ink_pixels, last_reply);
            fclose(nb);
        }
    }

    /* Clear left page ink for next question and refresh open ledger smoothly */
    memset(ledger_ink, 0, sizeof(ledger_ink));
    render_room(0);
}

/* ---------- Touch Dispatch ---------- */

static void handle_tap(int x, int y) {
    time_t now = time(NULL);

    /* Secret gesture from ANY room: Top-Left corner, then Bottom-Right corner within 3s -> return to normal Kindle! */
    if (x < 150 && y < 150) {
        secret_tl_time = now;
        return;
    }
    if (x > 920 && y > 1290 && (now - secret_tl_time) <= 3) {
        running = 0;
        if (touch_fd >= 0) ioctl(touch_fd, EVIOCGRAB, 0);
        if (fb_mem) munmap(fb_mem, fb_smem_len);
        exit(EXIT_TO_KINDLE);
    }

    if (sleeping_night) {
        sleeping_night = 0;
        set_brightness(saved_brightness);
        render_room(1);
        return;
    }

    if (cur_room == ROOM_ENTRANCE) {
        if (hall_card_open) {
            hall_card_open = 0;
            render_room(0);
            return;
        }
        /* 1. Wall Mirror (440..595, 765..985) -> Physical E-Ink Ghost-Trace Hidden Clue! */
        if (x >= 440 && x <= 595 && y >= 765 && y <= 985) {
            trigger_mirror_ghost_clue();
            return;
        }
        /* 2. Moving Suspect Cameo (605..740, 880..1060) -> Hear whisper */
        if (x >= 605 && x <= 740 && y >= 880 && y <= 1060) {
            hall_card_open = 1;
            render_room(0);
            return;
        }
        /* 3. Grandfather Clock (90..310, 290..870) -> Inspect real time, weather & days left */
        if (x >= 90 && x <= 310 && y >= 290 && y <= 870) {
            load_state_files();
            hall_card_open = 2;
            render_room(0);
            return;
        }
        /* 4. Right Gothic Archway (700..1060, 340..1120) -> Walk into Drawing Room */
        if (x >= 700 && x <= 1060 && y >= 340 && y <= 1120) {
            cur_room = ROOM_DRAWING;
            render_room(1);
            return;
        }
        /* 5. Lower-Left Stone Cellar Doorway & Steps (40..360, 1000..1400) -> Descend to Cellar */
        if (x >= 40 && x <= 360 && y >= 1000 && y <= 1400) {
            cur_room = ROOM_CELLAR;
            render_room(1);
            return;
        }
    } else if (cur_room == ROOM_DRAWING) {
        /* 1. Far-Left Arched Doorway (0..240, 120..760) -> Walk back to Entrance Hall */
        if (x <= 240 && y >= 120 && y <= 760) {
            cur_room = ROOM_ENTRANCE;
            render_room(1);
            return;
        }
        /* 2. Crystal Inkwell & Quill (775..1020, 600..885) -> Submit handwritten question! */
        if (x >= 775 && y >= 600 && y <= 885) {
            submit_handwritten_question();
            return;
        }
        /* 3. Leather Wingback Armchair / Suspect Cameo (660..1020, 230..595) -> Summon next suspect */
        if (x >= 660 && y >= 230 && y <= 595) {
            int cur_s = current_suspect_in_room(ROOM_DRAWING);
            drawing_suspect_override = (cur_s + 1) % 4;
            snprintf(last_reply, sizeof(last_reply),
                     "%s enters and takes the leather chair: \"You wished to question me, Inspector?\"",
                     SUSPECTS[drawing_suspect_override].name);
            render_room(0);
            return;
        }
    } else if (cur_room == ROOM_CELLAR) {
        /* 1. Left Stone Steps & Wooden Door (40..365, 360..1240) -> Climb back to Entrance Hall */
        if (x >= 40 && x <= 365 && y >= 360 && y <= 1240) {
            cur_room = ROOM_ENTRANCE;
            render_room(1);
            return;
        }
        /* 2. Iron Skeleton Key on Right Stone Pillar (820..1030, 410..710) -> Return to normal Kindle! */
        if (x >= 820 && y >= 410 && y <= 710) {
            running = 0;
            if (touch_fd >= 0) ioctl(touch_fd, EVIOCGRAB, 0);
            if (fb_mem) munmap(fb_mem, fb_smem_len);
            exit(EXIT_TO_KINDLE);
        }
        /* 3. Hanging Oil Lantern & Upper Chain (390..660, 180..590) -> Raise Frontlight Brightness */
        if (x >= 390 && x <= 660 && y >= 180 && y <= 590) {
            int b = get_brightness() + 600;
            if (b > 4095) b = 4095;
            set_brightness(b);
            render_room(0);
            return;
        }
        /* 4. Barrels beneath Lantern (390..690, 591..980) -> Dim Frontlight Brightness */
        if (x >= 390 && x <= 690 && y > 590 && y <= 980) {
            int b = get_brightness() - 600;
            if (b < 0) b = 0;
            set_brightness(b);
            render_room(0);
            return;
        }
        /* 5. Candles on Stone Ledge (695..1030, 760..1150) -> Scan nearby Wi-Fi estates */
        if (x >= 695 && y >= 760 && y <= 1150) {
            system("/mnt/us/blackwood/bin/scan_estates.sh >/dev/null 2>&1");
            load_state_files();
            render_room(0);
            return;
        }
    }
}

/* ---------- Asset Loader & Main Event Loop ---------- */

static int load_plate(enum Room r, const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) return -1;
    size_t n = fread(plates[r], 1, W * H, f);
    fclose(f);
    return (n == W * H) ? 0 : -1;
}

static uint64_t now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000ULL + (uint64_t)(ts.tv_nsec / 1000000ULL);
}

int main(int argc, char **argv) {
    const char *asset_dir = (argc > 1) ? argv[1] : "/mnt/us/blackwood/assets";

    signal(SIGTERM, on_sigterm);
    signal(SIGINT, on_sigterm);
    signal(SIGUSR1, on_sigusr1);

    char pbuf[256];
    snprintf(pbuf, sizeof(pbuf), "%s/entrance_hall.raw", asset_dir);
    if (load_plate(ROOM_ENTRANCE, pbuf) < 0) { perror("entrance_hall.raw"); return 1; }
    snprintf(pbuf, sizeof(pbuf), "%s/drawing_room.raw", asset_dir);
    if (load_plate(ROOM_DRAWING, pbuf) < 0) { perror("drawing_room.raw"); return 1; }
    snprintf(pbuf, sizeof(pbuf), "%s/cellar.raw", asset_dir);
    if (load_plate(ROOM_CELLAR, pbuf) < 0) { perror("cellar.raw"); return 1; }

    fb_fd = open("/dev/fb0", O_RDWR);
    if (fb_fd < 0) { perror("/dev/fb0"); return 1; }
    struct fb_fix_screeninfo finfo;
    if (ioctl(fb_fd, FBIOGET_FSCREENINFO, &finfo) == 0) {
        fb_stride   = finfo.line_length;
        fb_smem_len = finfo.smem_len;
    } else {
        fb_smem_len = (size_t)fb_stride * H;
    }
    fb_mem = mmap(NULL, fb_smem_len, PROT_READ | PROT_WRITE, MAP_SHARED, fb_fd, 0);
    if (fb_mem == MAP_FAILED) { perror("mmap fb0"); return 1; }

    touch_fd = open("/dev/input/event1", O_RDONLY | O_NONBLOCK);
    if (touch_fd >= 0) {
        ioctl(touch_fd, EVIOCGRAB, 1);
    }
    key_fd = open("/dev/input/event0", O_RDONLY | O_NONBLOCK);

    load_state_files();
    /* Ensure crisp readable frontlight brightness on startup */
    if (get_brightness() < 2600) {
        set_brightness(3400);
    }
    render_room(1);

    struct tm prev_tm;
    get_ist_time(&prev_tm);
    int last_min = prev_tm.tm_min;

    int pen_down = 0;
    int got_mt_in_packet = 0;
    int saw_syn_mt = 0;
    int cur_x = 0, cur_y = 0;
    int start_x = 0, start_y = 0;
    int prev_draw_x = -1, prev_draw_y = -1;
    int writing_stroke = 0;
    int dirty_x0 = W, dirty_y0 = H, dirty_x1 = 0, dirty_y1 = 0;
    uint64_t last_stroke_flush = 0;

    while (running) {
        if (force_crash) {
            /* Deliberate crash for Step 6 Watchdog Verification! */
            fprintf(stderr, "BLACKWOOD: Deliberate SIGUSR1 crash test triggered!\n");
            if (touch_fd >= 0) ioctl(touch_fd, EVIOCGRAB, 0);
            abort();
        }

        struct pollfd pfds[2];
        int nfds = 0;
        if (touch_fd >= 0) { pfds[nfds].fd = touch_fd; pfds[nfds].events = POLLIN; nfds++; }
        if (key_fd >= 0)   { pfds[nfds].fd = key_fd;   pfds[nfds].events = POLLIN; nfds++; }

        int timeout_ms = (writing_stroke && dirty_x0 <= dirty_x1) ? 20 : 1000;
        poll(pfds, (nfds_t)nfds, timeout_ms);

        /* Read touch events — supports BOTH Linux MT Type A (cyttsp4_mt on 3.0.35!) and Type B */
        if (touch_fd >= 0) {
            struct input_event ev;
            while (read(touch_fd, &ev, sizeof(ev)) == (ssize_t)sizeof(ev)) {
                if (ev.type == EV_ABS) {
                    if (ev.code == ABS_MT_POSITION_X) {
                        cur_x = ev.value;
                        got_mt_in_packet = 1;
                    } else if (ev.code == ABS_MT_POSITION_Y) {
                        cur_y = ev.value;
                        got_mt_in_packet = 1;
                    } else if (ev.code == ABS_MT_TRACKING_ID) {
                        if (ev.value < 0 && pen_down) {
                            /* Type B lift */
                            pen_down = 0;
                            if (writing_stroke) {
                                if (dirty_x0 <= dirty_x1) {
                                    fb_flush_rect(dirty_x0 - 4, dirty_y0 - 4,
                                                  dirty_x1 - dirty_x0 + 8, dirty_y1 - dirty_y0 + 8,
                                                  WAVEFORM_MODE_DU, UPDATE_MODE_PARTIAL, 0);
                                    dirty_x0 = W; dirty_y0 = H; dirty_x1 = 0; dirty_y1 = 0;
                                }
                                writing_stroke = 0;
                            } else {
                                handle_tap(cur_x, cur_y);
                            }
                        }
                    }
                } else if (ev.type == EV_KEY && ev.code == BTN_TOUCH && ev.value == 0 && pen_down) {
                    pen_down = 0;
                    if (writing_stroke) {
                        if (dirty_x0 <= dirty_x1) {
                            fb_flush_rect(dirty_x0 - 4, dirty_y0 - 4,
                                          dirty_x1 - dirty_x0 + 8, dirty_y1 - dirty_y0 + 8,
                                          WAVEFORM_MODE_DU, UPDATE_MODE_PARTIAL, 0);
                            dirty_x0 = W; dirty_y0 = H; dirty_x1 = 0; dirty_y1 = 0;
                        }
                        writing_stroke = 0;
                    } else {
                        handle_tap(cur_x, cur_y);
                    }
                } else if (ev.type == EV_SYN && ev.code == SYN_MT_REPORT) {
                    saw_syn_mt = 1;
                } else if (ev.type == EV_SYN && ev.code == SYN_REPORT) {
                    if (got_mt_in_packet) {
                        if (!pen_down) {
                            pen_down = 1;
                            start_x = cur_x; start_y = cur_y;
                            prev_draw_x = -1; prev_draw_y = -1;
                            writing_stroke = 0;
                        }
                        /* Live finger handwriting on the Drawing Room Left Ledger Page! */
                        if (!sleeping_night && cur_room == ROOM_DRAWING &&
                            cur_x >= 125 && cur_x <= 510 && cur_y >= 855 && cur_y <= 1265) {
                            int moved = abs(cur_x - start_x) + abs(cur_y - start_y);
                            if (writing_stroke || moved > 8) {
                                writing_stroke = 1;
                                int x0 = (prev_draw_x >= 0) ? prev_draw_x : cur_x;
                                int y0 = (prev_draw_y >= 0) ? prev_draw_y : cur_y;
                                draw_line_thick(x0, y0, cur_x, cur_y, 2, 0x00);
                                int dx = abs(cur_x - x0), sx = x0 < cur_x ? 1 : -1;
                                int dy = -abs(cur_y - y0), sy = y0 < cur_y ? 1 : -1;
                                int err = dx + dy, ix = x0, iy = y0;
                                for (;;) {
                                    for (int ry = -2; ry <= 2; ry++)
                                        for (int rx = -2; rx <= 2; rx++)
                                            if ((unsigned)(ix + rx) < W && (unsigned)(iy + ry) < H)
                                                ledger_ink[(iy + ry) * W + (ix + rx)] = 255;
                                    if (ix == cur_x && iy == cur_y) break;
                                    int e2 = 2 * err;
                                    if (e2 >= dy) { err += dy; ix += sx; }
                                    if (e2 <= dx) { err += dx; iy += sy; }
                                }
                                int bx0 = (x0 < cur_x ? x0 : cur_x) - 3;
                                int by0 = (y0 < cur_y ? y0 : cur_y) - 3;
                                int bx1 = (x0 > cur_x ? x0 : cur_x) + 3;
                                int by1 = (y0 > cur_y ? y0 : cur_y) + 3;
                                if (bx0 < dirty_x0) dirty_x0 = bx0;
                                if (by0 < dirty_y0) dirty_y0 = by0;
                                if (bx1 > dirty_x1) dirty_x1 = bx1;
                                if (by1 > dirty_y1) dirty_y1 = by1;
                                prev_draw_x = cur_x;
                                prev_draw_y = cur_y;
                            }
                        }
                    } else if (saw_syn_mt && pen_down) {
                        /* MT Type A empty SYN_MT_REPORT + SYN_REPORT => finger lifted! */
                        pen_down = 0;
                        if (writing_stroke) {
                            if (dirty_x0 <= dirty_x1) {
                                fb_flush_rect(dirty_x0 - 4, dirty_y0 - 4,
                                              dirty_x1 - dirty_x0 + 8, dirty_y1 - dirty_y0 + 8,
                                              WAVEFORM_MODE_DU, UPDATE_MODE_PARTIAL, 0);
                                dirty_x0 = W; dirty_y0 = H; dirty_x1 = 0; dirty_y1 = 0;
                            }
                            writing_stroke = 0;
                        } else {
                            handle_tap(cur_x, cur_y);
                        }
                    }
                    got_mt_in_packet = 0;
                    saw_syn_mt = 0;
                }
            }
        }

        /* Flush batched finger-handwriting strokes every ~25ms with zero-flash DU waveform */
        if (writing_stroke && dirty_x0 <= dirty_x1 && (now_ms() - last_stroke_flush) >= 25) {
            fb_flush_rect(dirty_x0 - 4, dirty_y0 - 4,
                          dirty_x1 - dirty_x0 + 8, dirty_y1 - dirty_y0 + 8,
                          WAVEFORM_MODE_DU, UPDATE_MODE_PARTIAL, 0);
            dirty_x0 = W; dirty_y0 = H; dirty_x1 = 0; dirty_y1 = 0;
            last_stroke_flush = now_ms();
        }

        /* Read physical power button for Night Sleep ("The House at Night") */
        if (key_fd >= 0) {
            struct input_event kev;
            while (read(key_fd, &kev, sizeof(kev)) == (ssize_t)sizeof(kev)) {
                if (kev.type == EV_KEY && kev.code == 116 && kev.value == 1) {
                    if (!sleeping_night) {
                        saved_brightness = get_brightness();
                        sleeping_night = 1;
                        set_brightness(0);
                        render_room(1);
                    } else {
                        sleeping_night = 0;
                        set_brightness(saved_brightness);
                        render_room(1);
                    }
                }
            }
        }

        /* Real-time minute tick: update Grandfather Clock, Pendulum, Battery Candle & Suspect Schedule! */
        struct tm cur_tm;
        get_ist_time(&cur_tm);
        if (cur_tm.tm_min != last_min) {
            int prev_slot = last_min / 15;
            int new_slot  = cur_tm.tm_min / 15;
            last_min = cur_tm.tm_min;
            load_state_files();

            if (!sleeping_night && cur_room == ROOM_ENTRANCE) {
                if (prev_slot != new_slot) {
                    /* Suspect moved to a new room! Redraw room smoothly without full flash */
                    render_room(0);
                } else {
                    /* Quietly update just the clock face, pendulum, and battery candle (zero flash!) */
                    memcpy(canvas, plates[ROOM_ENTRANCE], sizeof(canvas));
                    render_grandfather_clock();
                    render_window_weather_and_neighbours();
                    render_battery_candle(929, 1205, 175, 26);
                    render_suspect_cameo(655, 950, current_suspect_in_room(ROOM_ENTRANCE));
                    fb_flush_rect(120, 360, 160, 500, WAVEFORM_MODE_GC16, UPDATE_MODE_PARTIAL, 0);
                    fb_flush_rect(870, 990, 90, 230, WAVEFORM_MODE_GC16, UPDATE_MODE_PARTIAL, 0);
                }
            }
        }
    }

    if (touch_fd >= 0) { ioctl(touch_fd, EVIOCGRAB, 0); close(touch_fd); }
    if (key_fd >= 0) close(key_fd);
    if (fb_mem) munmap(fb_mem, fb_smem_len);
    if (fb_fd >= 0) close(fb_fd);
    return 0;
}
