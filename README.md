# Blackwood OS

**Blackwood OS** is an operating system built on top of Linux for a 6-inch, 300 ppi touch e-ink reader (7th generation, 2015, Wi-Fi only). It takes over the whole screen and replaces the stock interface with its own.

It has two programs, and one runs at a time:

| Program | What it is | Status (25 Dec 2026) |
|---|---|---|
| **Blackwood Dashboard** | A desk display to read at a glance: clock and weather, cricket and football, tech news and how things work | **Installed and running** |
| **Blackwood House** | A haunted Victorian house where a murder mystery unfolds in real time | Version 1 works on the device; not the selected program |

![The clock page by day and by night, in horizontal mode](docs/clock.png)

*The clock page by day and by night, drawn on the laptop. On the device it also shows battery and Wi-Fi.*

For the concept and rules of the house, see [`BLACKWOOD.md`](./BLACKWOOD.md).

---

## 1. What "OS" Means Here

Blackwood OS does not include its own kernel. It is a custom system layer on the device's original Linux:

| Layer | Provided by |
|---|---|
| Dashboard and House: screens, touch, drawing, downloads | **Blackwood OS** |
| Watchdog: stops the stock UI, starts the chosen program, recovers from crashes | **Blackwood OS** |
| Startup, Wi-Fi connection and other background services | Original system |
| Linux 3.0.35 kernel, drivers and bootloader | Original system, unchanged |

- **Hardware safety:** keeping the kernel and drivers leaves the calibrated e-ink settings alone.
- **Direct access:** both programs draw straight to `/dev/fb0` and read touch and the power button from `/dev/input`.
- **The stock UI is stopped, never deleted.** This frees memory (used RAM drops from about 231 MB to 90 MB) and keeps a working fallback.
- **Nearly everything lives in `/mnt/us/blackwood/`** on the user storage. The few system changes are listed in [section 8](#8-on-device-files--modifications).
- **It does not start by itself yet.** After a restart the stock UI appears; type `;log runme` in its search bar.

### Getting back to the stock UI

- **Dashboard:** press the power button.
- **House:** tap the top-left corner, then the bottom-right corner within 3 seconds, or touch the iron key in the cellar.
- **After crashes:** `scripts/watchdog.sh` restarts a crashed program within about a second. A third crash within 60 seconds brings the stock UI back.

---

## 2. Blackwood Dashboard

Made to stand on a table, plugged in. It connects over Wi-Fi by itself and needs no laptop once installed.

### Pages

| Page | Contents |
|---|---|
| **1. Clock** | The time as large digits standing in a landscape, with the day, date, temperature, sunrise, air quality (US scale), battery, Wi-Fi and a quote. The sun follows the real sunrise and sunset. At night the scene turns black and the moon shows its real phase. |
| **2. Match centre** | Cricket with India first: a scorecard, or a run chart during a live match. Below it, the Premier League and La Liga tables and six fixtures. |
| **3. Tech** | Four BBC Technology stories with photos, and a short "how it works" with a drawing. |

- Page 1 is redrawn every minute, with a full flash every ten minutes to clear faint traces of old digits.
- Quotes (1,230) and "how it works" topics (23) change at 6 am, 1 pm and 7 pm.
- There are hidden surprises on every page. Some appear at certain times or in certain weather, others when something is tapped. The code is in `src/eggs.h` and `src/eggs_more.h`.

### Controls

| Action | Result |
|---|---|
| Swipe left or right | Next or previous page. Pages 2 and 3 return to the clock after 5 minutes. |
| Swipe up or down | Turn the display between vertical and horizontal, with the cable on either side. The choice is remembered. |
| Power button | Return to the stock UI |

### Where the data comes from

| Data | Source | Key needed | How often |
|---|---|---|---|
| Weather and air quality | Open-Meteo | No | Every 30 minutes; every 5 when the data is over 90 minutes old |
| Tech news and photos | BBC Technology feed | No | Same as weather |
| Cricket | cricketdata.org | Yes | Every 4 minutes for a live T20, 8 for other live matches, otherwise hourly |
| Football | football-data.org | Yes | Hourly; scores every 5 minutes during matches |

- **Cricket limit:** 100 requests a day. A score costs 1 and a scorecard costs 10, even if it fails, so scorecards are only requested after a result. Score updates stop at 85 requests.
- **Football limit:** 10 requests a minute, with delayed scores. The free plan covers both leagues, the Champions League, and World Cup and Euros finals, but not friendlies or qualifiers.
- If a download fails, the last good copy stays on screen.
- The device clock is corrected from the weather server's time.

### Settings and text

Edit these in `assets/dash/`, then [install again](#build-and-install):

| File | What it sets |
|---|---|
| `city.conf` | City name, latitude and longitude (now Pune). Times are always Indian Standard Time. |
| `keys.conf` | Your cricket and football keys, copied from `keys.example.conf`. **Private: git ignores it.** |
| `quotes.txt` | One quote per line: `text\|author\|work`. Up to 1,500 lines. |
| `lessons.txt` | "How it works", three lines each: question, answer, drawing name |
| `days.txt` | Special days, copied from `days.example.txt`. Git ignores it, so birthdays stay private. One per line: `dd-mm` or `dd-mm-yyyy`, then `christmas`, `diwali` or `birthday` |
| `notes.txt`, `funny.txt`, `eclipses.txt` | Text and dates used by the surprises |

---

## 3. Blackwood House

A haunted Victorian country house with no icons, app grids or menus. You move around by touching doors, clocks, candles and keys, drawn as 19th-century copperplate engravings. Version 1 has three rooms: the Entrance Hall, the Drawing Room and the Cellar.

The inkwell can send a handwritten question to a laptop for an AI answer (`scripts/ask_ai.sh`). The laptop side is not built yet, so the house uses its offline replies.

### Touch map (`1072 × 1448`)

| Action | Gesture / Location |
|---|---|
| **Open the house** | Select it first (see [Switch programs](#switch-programs)), then type `;log runme` in the stock search bar |
| **Exit to stock UI (any room)** | Tap top-left corner (`x < 150, y < 150`), then bottom-right corner (`x > 920, y > 1290`) within 3s |
| **Exit to stock UI (Cellar)** | Tap the iron skeleton key on the right pillar (`x: 820..1030, y: 410..710`) |
| **Sleep ("House at Night") / Wake** | Press physical power button (`KEY_POWER = 116`) |
| **Grandfather Clock (Hall)** | `x: 90..310, y: 290..870` — live IST time, swinging pendulum, tap for time/weather/case note |
| **Gothic Window (Hall)** | `x: 345..585, y: 340..650` — weather + lit distant houses from Wi-Fi scan count |
| **Battery Candle (Hall)** | `cx=929, base_y=1205` — wax height scales with real battery % |
| **Mirror Ghost Clue (Hall)** | `x: 440..595, y: 765..985` — 1st tap stamps clue (`GC16`), waits 380 ms, wipes white (`DU`) leaving real e-ink ghosting; 2nd tap flash-clears (`GC16`) |
| **Suspect Cameo (Hall)** | `x: 605..740, y: 880..1060` — rotates every 15 minutes; tap for whisper |
| **Hall → Drawing Room** | Right Gothic archway (`x: 700..1060, y: 340..1120`) |
| **Hall → Cellar** | Lower-left stone steps/door (`x: 40..360, y: 1000..1400`) |
| **Ledger Writing (Drawing Room)** | Left open page (`x: 125..510, y: 855..1265`) — batched 25 ms `DU` ink strokes |
| **Submit Question (Drawing Room)** | Crystal inkwell (`x: 775..1020, y: 600..885`) — saves `question.pgm`, appends `notebook.txt`, queries `ask_ai.sh` or falls back offline |
| **Switch Suspect (Drawing Room)** | Leather armchair (`x: 660..1020, y: 230..595`) |
| **Drawing Room → Hall** | Far-left arched doorway (`x: 0..240, y: 120..760`) |
| **Brighten / Dim Frontlight (Cellar)** | Lantern/chain (`x: 390..660, y: 180..590`) `+600` / barrels (`x: 390..690, y: 591..980`) `-600` (out of `4095`) |
| **Rescan Wi-Fi Houses (Cellar)** | Candle ledge (`x: 695..1030, y: 760..1150`) runs `scan_estates.sh` |
| **Cellar → Hall** | Left stone steps/door (`x: 40..365, y: 360..1240`) |

---

## 4. Build, Install & Recover

Run these from this folder on Linux. The scripts use SSH over USB if the device answers, otherwise the USB drive.

**Compatibility:** this was made for one device model and firmware (see [section 5](#5-hardware--firmware-profile)), which must already have developer access. Make your own full backup before changing anything.

### First-time setup

Git leaves out the compiler, keys and private files, so a fresh copy needs these once:

1. **Compiler:** download [Zig](https://ziglang.org/download/) 0.17.1 and unpack it so that `toolchain/zig/zig` exists.
2. **Settings:** copy the two example files, then add your free keys to `keys.conf` and your city to `city.conf`.
   ```bash
   cp assets/dash/keys.example.conf assets/dash/keys.conf
   cp assets/dash/days.example.txt assets/dash/days.txt
   ```
3. **SSH key:** make one, then copy the `.pub` file's contents into `/mnt/us/blackwood/ssh/authorized_keys` on the device.
   ```bash
   mkdir -p ssh && ssh-keygen -t ed25519 -N "" -f ssh/blackwood_id_ed25519
   ```
4. **SSH server (also needed by the house's install script):** apply `scripts/dropbear-2024.86.patch` to the [Dropbear 2024.86](https://matt.ucc.asn.au/dropbear/releases/) source, build a static `dropbearmulti` for `arm-linux-musleabi` with Zig, and save it as `build/dropbearmulti`.

### Build and install

```bash
bash scripts/deploy_dashboard.sh     # the dashboard; also selects it, and starts it over SSH
bash scripts/build_and_deploy.sh     # the house; does not select it
```

After installing through the USB drive, eject it and type `;log runme` in the stock search bar. The USB drive route has not been tested for the dashboard.

### Switch programs

The watchdog reads `/mnt/us/blackwood/app` when it starts. To change from the dashboard to the house:

1. Over SSH, select the house: `echo blackwood > /mnt/us/blackwood/app`
2. Press the power button to return to the stock UI.
3. Type `;log runme` in the search bar.

To go back, do the same with `dashboard`, leaving the house with its corner taps or the cellar key.

### Preview the dashboard on the laptop

This draws one page to an image without touching the device. It needs `gcc`.

```bash
mkdir -p build
gcc -O2 src/dashboard.c -lm -o build/dashboard-preview
build/dashboard-preview assets page.pgm $(date +%s) 1      # page 1, 2 or 3
build/dashboard-preview assets page.pgm $(date +%s) 1 1    # the same page, horizontal
```

### SSH over USB

Type `;un` in the stock search bar to turn SSH on, and `;uns` to get the USB drive back.

```bash
ssh -i ssh/blackwood_id_ed25519 root@192.168.15.244
```

### Troubleshooting

- **SSH refuses the key:** leave the dashboard with the power button, then type `;un` again. The login key is copied to `/tmp`, which was probably cleared; the cause is not confirmed.
- **The device is frozen:** hold the power button for 15–20 seconds until the screen flashes and it restarts.
- **Check the system backup** (kept on the laptop, not in git): `cd backup/system-2026-12-24 && sha256sum -c SHA256SUMS`
- **Restore the original `appreg.db`:** on the device, `cp /mnt/us/blackwood/backup/appreg.db.bak /var/local/appreg.db && sync`
- **Do not update the firmware past `5.16.2.1.1`.** Keep `/usr/bin/otaupd.bck` and `/usr/bin/otav3.bck` renamed.

Starting at power-on is not set up. The stock `/etc/upstart/framework.conf` skips its own UI when `/mnt/us/DONT_START_FRAMEWORK` exists, which a future startup job can use. The watchdog deletes that file whenever it restores the stock UI.

---

## 5. Hardware & Firmware Profile

Measured directly from the target device:

| Component | Measured Value |
|---|---|
| **Hardware Platform** | 6-inch touch e-ink reader, 2015 Wi-Fi-only board (codename `Muscat` on `Wario`) |
| **Firmware** | `5.16.2.1.1 (002-juno_16020101_muscat_wario-409747)` |
| **SoC / CPU** | Freescale i.MX 6SoloLite (`armv7l`, Cortex-A9, 1 GHz, VFPv3 + NEON) |
| **Userspace ABI** | **32-bit ARM EABI5, soft-float (`0x5000200`)**, glibc 2.20 (`/lib/ld-linux.so.3`). *Dynamic hard-float (`armhf`) programs do not run, but static ones do. Always build static: the dashboard uses `arm-linux-musleabihf`, the house and SSH use `arm-linux-musleabi`.* |
| **Kernel** | `3.0.35-lab126 #8 PREEMPT armv7l` |
| **RAM** | `502 MB` total (`~271 MB` free under stock UI; **`~411 MB` free** with the stock UI stopped, measured with the house running) |
| **Display (`/dev/fb0`)** | `mxc_epdc_fb`, **`1072 × 1448`**, `8 bpp` grayscale (`0x00` = pure black ink, `0xFF` = pure white paper), **`line_length = 1088` bytes/row** (16-byte row padding), `virtual_size = 1088 × 6144`, `smem_len = 6,782,976`, `rot = 3` (270° CCW) |
| **Touchscreen (`/dev/input/event1`)** | `cyttsp4_mt`, pixel-exact `ABS_MT_POSITION_X` (`0..1071`) and `ABS_MT_POSITION_Y` (`0..1447`), `BTN_TOUCH` (`0x14a`), Linux Multi-Touch Protocol Type A (`SYN_MT_REPORT`) |
| **Power Button (`/dev/input/event0`)** | `max77696-onkey`, `EV_KEY`, `KEY_POWER = 116` |
| **Battery Sysfs** | `/sys/class/power_supply/max77696-battery/capacity` (`0..100`), `status`, `voltage_now` |
| **Frontlight Sysfs** | `/sys/class/backlight/max77696-bl/brightness` (`0..4095`, `max_brightness = 4095`) |
| **Wi-Fi** | `ath6kl_sdio` (`wlan0`), `iwlist`, `iw`, `wpa_cli` |
| **USB Gadget** | `g_file_storage.ko` (mass storage) / `g_ether.ko` (USB Ethernet over `usb0`) |
| **Root Account** | `root:x:0:0:root:/tmp/root:/bin/sh` (`$HOME` is `/tmp/root` on volatile `tmpfs`) |

### eMMC Partition Map (`/dev/mmcblk0` — 3.86 GB)

| Partition | Size | Mount / Role | Verified Backup (`backup/system-2026-12-24/`) |
|---|---|---|---|
| `mmcblk0` (first 16 MiB) | 16 MiB | Partition table, U-Boot bootloader, Linux kernel | `mmcblk0_head16m.img.gz` (5.4 MB) |
| `mmcblk0boot0` | 2 MiB | Hardware eMMC boot0 partition | `mmcblk0boot0.img.gz` (143 KB) |
| `mmcblk0boot1` | 2 MiB | Hardware eMMC boot1 partition | `mmcblk0boot1.img.gz` (2.1 KB) |
| `mmcblk0p1` | 450 MiB | `/` (ext3 root filesystem, mounted read-only `ro` by default) | `mmcblk0p1_rootfs.img.gz` (255 MB) |
| `mmcblk0p2` | 64 MiB | `/usr/share/nh` | `mmcblk0p2.img.gz` (15 MB) |
| `mmcblk0p3` | 64 MiB | `/var/local` (ext3 persistent device config & `appreg.db`) | `mmcblk0p3_varlocal.img.gz` (11 MB) |
| `mmcblk0p4` / `loop0` | ~3.05 GiB | `/mnt/base-us` (raw kernel `vfat`) wrapped by FUSE `fsp` at `/mnt/us` | `backup/usb-2026-12-24/` (729 MB pre-modification user storage) |

> **Storage note:** `/mnt/us` is a userspace FUSE wrapper (`fsp`, ~1.5 MB/s writes) over `/mnt/base-us` (raw kernel `vfat` on `/dev/loop/0`, ~15+ MB/s). Large on-device writes should target `/mnt/base-us` when USB mass storage is not exported.

---

## 6. What Was Done on the Hardware (Chronological Log)

The backups and dumps mentioned here stay on the laptop and are not in git.

1. **Full USB storage backup:** Copied all 729 MB of pre-existing user storage to `backup/usb-2026-12-24/` and verified it matched the device.
2. **Offline root access (`LanguageBreak`):** Applied completely offline without any online account. Installed developer key into `/etc/uks.sqsh`, enabled `/PRE_GM_DEBUGGING_FEATURES_ENABLED__REMOVE_AT_GMC` and `/MNTUS_EXEC`, and applied `Update_hotfix_languagebreak-en-US.bin`. Confirmed persistent bridge at `/mnt/us/mkk/`, `/mnt/us/rp/`, `/mnt/us/libkh/bin/fbink`, and `;log runme`.
3. **Crash-dump cleanup:** Deleted five ~185 MB `cvm_*.core` crash dumps (~930 MB total) left behind by demo mode crashing every ~22 minutes, restoring **2.4+ GB free**.
4. **OTA update block:** Renamed `/usr/bin/otaupd` → `/usr/bin/otaupd.bck` and `/usr/bin/otav3` → `/usr/bin/otav3.bck` so firmware cannot auto-update past `5.16.2.1.1`.
5. **Hardware & boot inspection:** Dumped sysfs paths, `/dev/fb0` geometry/stride, `/dev/input/event1` touch ranges, `/etc/upstart/*` configs, and kernel module list.
6. **Full bare-metal partition backup:** Dumped `head16m`, `mmcblk0p1`, `mmcblk0p2`, `mmcblk0p3`, `mmcblk0boot0`, and `mmcblk0boot1` directly through `/mnt/base-us`, verified exact raw byte counts, compressed with `gzip`, verified with `gzip -t`, and recorded `SHA256SUMS` in `backup/system-2026-12-24/`.
7. **Managed/demo policy unlock:** Backed up `/var/local/appreg.db` to `/mnt/us/blackwood/backup/appreg.db.bak`, then deleted `dcc` `device.policy.*` lock rows (`device.policy.id = demo`, `togglewireless.disabled = true`, etc.) while keeping Wi-Fi off.
8. **Static ARMv7 toolchain & Dropbear SSH:** Installed Zig `0.17.1` locally inside `toolchain/zig/` (zero global installs), cross-compiled static soft-float Dropbear `2024.86` (`dropbearmulti`), and configured `udhcpd` on `usb0` (`192.168.15.244`, assigning `192.168.15.201/24` to the laptop with no default gateway). Hooked `/usr/local/bin/usbnetwork.sh` into `;un` (enable SSH) and `;uns` (restore USB drive). Confirmed passwordless Ed25519 SSH login as `uid=0(root)`.
9. **Victorian copperplate engravings & first build of the house (then called Blackwood OS v1):** Generated 3 cohesive `3:4` engravings (`entrance_hall`, `drawing_room`, `cellar`), converted them to exact `1072×1448` 8-bit grayscale `.raw` plates, built proportional antialiased serif/italic glyph tables (`src/bw_font.h`), wrote `src/blackwood.c`, compiled statically for ARMv7 soft-float (`build/blackwood`), streamed to `/mnt/us/blackwood/`, launched via `watchdog.sh`, and verified live on `/dev/fb0` (captured screenshot in `build/`).
10. **Live 3-strike watchdog recovery test:** Deliberately triggered `SIGUSR1` abort 3 times over SSH. Strikes 1 and 2 auto-respawned `blackwood` within 1 second; strike 3 tripped recovery and brought `lab126_gui` back up cleanly.
11. **Fixes made after that test** (the house program is on the device; as of 26 Dec the patched SSH server is not):
    - Added **Linux MT Protocol Type A** (`SYN_MT_REPORT`) finger-lift handling in `src/blackwood.c` for the `cyttsp4_mt` driver.
    - Added a startup frontlight floor (`3400 / 4095`) in `src/blackwood.c`, and `stop bootactions` in `scripts/watchdog.sh` so the boot splash bar cannot draw over Blackwood.
    - Patched Dropbear (`src/svr-authpubkey.c`) to read `/mnt/us/blackwood/ssh/authorized_keys` directly so `/tmp/root` permission resets should not break key-based SSH. A login was refused on 25 Dec, with the unpatched server still installed; see [Troubleshooting](#troubleshooting).
    - Confirmed the secret gesture (`Top-Left` → `Bottom-Right`) triggered the exit handler back to the stock UI on the live device.
12. **Dashboard installed (24 Dec, evening):** Built `src/dashboard.c`, taught the watchdog to run whichever program is named in `/mnt/us/blackwood/app`, and confirmed downloads, swiping and live cricket scores on the device.
13. **New clock page (24 Dec, 23:05–23:24):** Replaced the first page with the landscape clock, its four digit typefaces and the road. Switched the dashboard to a hard-float build, four times faster at drawing.
14. **Horizontal mode, surprises and more quotes (25 Dec):** Added the sideways layouts, hidden surprises on all three pages, 1,230 quotes, and battery and Wi-Fi symbols on the clock page.

---

## 7. Folder & File Guide

```text
./
├── README.md                    # This document
├── BLACKWOOD.md                 # The house: concept, room table, mystery rules
├── docs/clock.png               # Picture used above
│
├── src/
│   ├── dashboard.c              # Dashboard: pages, touch, download schedule
│   ├── draw.h                   # Dashboard drawing kit: shapes, text, photos
│   ├── eggs.h, eggs_more.h      # Hidden surprises on page 1, and on pages 2 and 3
│   ├── stb_truetype.h, stb_image.h  # Third-party font and image readers
│   ├── blackwood.c              # House: rooms, clock, candles, ghost clues, handwriting, sleep
│   ├── bw_font.h                # House letters (DejaVu Serif)
│   └── mxcfb-kindle.h           # E-ink screen update definitions
│
├── scripts/
│   ├── deploy_dashboard.sh      # Builds and installs the dashboard
│   ├── fetch_dash.sh            # Runs on the device: downloads scores, weather and news
│   ├── make_clock_fonts.py      # Makes the four digit typefaces
│   ├── make_figures.py          # Makes the "how it works" drawings
│   ├── make_eclipses.py         # Makes eclipses.txt
│   ├── build_and_deploy.sh      # Builds and installs the house
│   ├── watchdog.sh              # Runs on the device: starts and supervises the chosen program
│   ├── usbnet.sh                # Runs on the device: SSH over USB (;un / ;uns)
│   ├── scan_estates.sh          # House: nearby Wi-Fi networks become lit windows
│   ├── ask_ai.sh                # House: sends a handwritten question to the laptop
│   └── dropbear-2024.86.patch   # Our changes to the SSH server
│
├── assets/
│   ├── dash/                    # Dashboard fonts, drawings, text and settings
│   └── *.raw                    # House rooms as 1072x1448 greyscale
│
└── research/                    # Source fonts and pictures read by the make_*.py scripts
```

**Kept on the laptop only** (see `.gitignore`): keys, personal dates, device backups and dumps, compilers, built programs, downloads, design drafts and working notes.

---

## 8. On-Device Files & Modifications

### On `/mnt/us/` (User Storage — 2.4+ GB free)
- `/mnt/us/RUNME.sh` — Triggered by `;log runme` in the search bar; launches `/mnt/us/blackwood/bin/watchdog.sh` in the background.
- `/mnt/us/blackwood/app` — One word, `dashboard` or `blackwood`: the program the watchdog runs. Without this file it runs the house (`blackwood`).
- `/mnt/us/blackwood/bin/{dashboard, blackwood, dropbearmulti, watchdog.sh, fetch_dash.sh, usbnet.sh, scan_estates.sh, ask_ai.sh}`
- `/mnt/us/blackwood/assets/{entrance_hall.raw, drawing_room.raw, cellar.raw}`
- `/mnt/us/blackwood/assets/dash/` — Dashboard fonts, drawings, text files, `city.conf` and `keys.conf`. Downloads go in `feeds/`, club crests in `crests/`.
- `/mnt/us/blackwood/ssh/{authorized_keys, dropbear_ed25519_host_key}`
- `/mnt/us/blackwood/state/{weather.txt, wifi_houses.txt, question.pgm, notebook.txt}`
- `/mnt/us/blackwood/{watchdog.log, usbnet.log}` — Logs.
- `/mnt/us/blackwood/backup/appreg.db.bak` — Original `/var/local/appreg.db` backup.
- `/mnt/us/mkk/`, `/mnt/us/rp/`, `/mnt/us/libkh/bin/fbink` — Persistent bridge and framebuffer text utility.

### On `/` and `/var/local/`
- `/etc/uks.sqsh`, `/PRE_GM_DEBUGGING_FEATURES_ENABLED__REMOVE_AT_GMC`, `/MNTUS_EXEC`, `/etc/upstart/bridge.conf` — Persistent developer key and bridge hook.
- `/usr/bin/otaupd` → `/usr/bin/otaupd.bck` and `/usr/bin/otav3` → `/usr/bin/otav3.bck` — Auto-update block *(reversible via `mntroot rw` and renaming back)*.
- `/usr/local/bin/usbnetwork.sh` (and `/usr/local/bin/usbnetwork`) — Maps `;un` (`start`) and `;uns` (`stop`) to `/mnt/us/blackwood/bin/usbnet.sh`.
- `/var/local/appreg.db` — Removed `dcc` `device.policy.*` lock rows after backing up to `appreg.db.bak`.

---

## 9. Credits

- **Fonts:** Barlow Condensed, Old Standard, Archivo, Gloock, Righteous and Rokkitt, all under the SIL Open Font License (`assets/dash/FONTS-OFL.txt`). The house uses DejaVu Serif.
- **Code:** `stb_truetype.h` and `stb_image.h` by Sean Barrett; `mxcfb-kindle.h` from Freescale's Linux driver with changes by the MobileRead community; Dropbear SSH by Matt Johnston.
- **Data:** [Open-Meteo](https://open-meteo.com/), BBC News, [cricketdata.org](https://cricketdata.org/) and [football-data.org](https://www.football-data.org/). Many of the quotes were collected through [Wikiquote](https://en.wikiquote.org/).
- **Moon picture:** NASA.
