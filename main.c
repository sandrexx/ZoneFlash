/* ZoneFlash - pick a memory zone, see its channels, MENU puts the radio on that channel.
 * Copyright (C) 2026 IZ8UYT Sandro. Licence: GNU General Public License version 3.
 * It only reads the channels (no writing, no transmission): the "radio" permission is needed only to change the channel.
 * Screen 1: the 10 zones as 2 x 5 tiles (name, channels in use). Screen 2: the channels of the zone (name, frequency), scrolling.
 * Keys: UP / DOWN / LEFT / RIGHT move, 1..9 and 0 open a zone, MENU opens / goes to the channel, EXIT or PF2 one step back / leave,
 *       # (zones screen) binds PF1 of the main screen to ZoneFlash - only when the user presses it. */
#include "cec_sdk.h"
#include <string.h>

#define ZONES     10
#define PER_ZONE  99
#define HEAD_Y    56          /* summary line below the title */
#define ROW_Y0    74          /* first row of the list */
#define KEYS_Y    298
#define TILE_COLS 2           /* zones and channels: 2 x 5 tiles */
#define TILE_ROWS 5
#define CH_TILE_W 110         /* channels: a little narrower, the scroll bar is on the right */
#define TILE_W    112
#define TILE_H    39
#define TILE_GAP  3

#define COL_BG    RGB565(8, 16, 26)
#define COL_LINE  RGB565(30, 48, 66)
#define COL_SEL   RGB565(28, 92, 150)
#define COL_ACC   RGB565(64, 200, 240)
#define COL_TXT   C_WHITE
#define COL_DIM   RGB565(120, 140, 160)
#define COL_FREQ  RGB565(255, 170, 40)
#define COL_KEYBG RGB565(14, 40, 60)
#define COL_TILE  RGB565(15, 34, 51)
#define COL_EMPTY RGB565(10, 21, 32)

enum { F_S11, F_S14, F_S20, F_M11, F_M16, F_N };
static const int STD_ID[F_N] = { CEC_FONT_S11, CEC_FONT_S14, CEC_FONT_S20, CEC_FONT_M11, CEC_FONT_M16 };
static const int OEM_ID[F_N] = { FONT12, FONT16, FONT24, FONT12, FONT16 };
static cec_font_t s_font[F_N];
static bool s_has_font[F_N];

typedef struct { uint8_t c; char name[13]; uint32_t f10; } chrow_t;

static int  s_screen;                 /* 0 zones, 1 channels */
static int  s_zone, s_zsel;           /* open zone, highlighted zone */
static uint16_t s_used[ZONES];
static int  s_total;
static char s_zname[ZONES][13];
static chrow_t s_ch[PER_ZONE];
static int  s_nch, s_csel, s_ctop;
static int  s_slot = -1, s_cur_zone = -1, s_cur_ch = -1;   /* the selected slot and where it is now */

static int  s_pf1 = -1;               /* PF1 in the radio's Keys settings: 1 opens ZoneFlash, 0 something else, -1 not found */
static uint8_t s_pf1_path[2];
static int  s_pf1_n;                  /* its number of options */
static uint32_t s_note_ms;            /* a note is shown in the key bar since then (0 = none) */

/* ---- text: the Dock's standard fonts, or the OEM ones when the radio does not have them yet ---- */
static int txt(int f, int y, int x, const char *s, uint16_t fg, uint16_t bg)
{
    if (s_has_font[f]) return font->text(&s_font[f], y, x, s, fg, bg);
    return gfx->text(y, x, s, OEM_ID[f], bg, fg);
}
static int txt_w(int f, const char *s)
{
    if (s_has_font[f]) return font->width(&s_font[f], s);
    int n = 0; while (s[n]) n++;
    return n * (OEM_ID[f] == FONT12 ? 6 : OEM_ID[f] == FONT16 ? 8 : 13);
}
static int txt_h(int f) { return s_has_font[f] ? s_font[f].height : (OEM_ID[f] == FONT12 ? 12 : OEM_ID[f] == FONT16 ? 16 : 24); }
static void open_fonts(void)
{
    bool ok = font && font->h.ver >= 2;
    for (int i = 0; i < F_N; i++) s_has_font[i] = ok && font->open_std(&s_font[i], STD_ID[i]);
    dk_log("fonts %s", s_has_font[F_S14] ? "std" : "oem");
}

static void fmt_mhz(char *out, int n, uint32_t f10)
{
    dk_sprintf(out, n, "%lu.%05lu", (unsigned long)(f10 / 100000u), (unsigned long)(f10 % 100000u));
}
static void zone_title(int z, char *out, int n)
{
    if (s_zname[z][0]) dk_sprintf(out, n, "%s", s_zname[z]);
    else dk_sprintf(out, n, "Zone %d", z + 1);
}

/* ---- data ---- */
static void read_current(void)
{
    cec_radio_info_t ri; radio->radio_info(&ri);
    s_slot = ri.cur;
    cec_vfo_cfg_t v;
    s_cur_zone = s_cur_ch = -1;
    if (radio->vfo_get(s_slot, &v) == 0 && v.ch_mode == 1) {
        s_cur_zone = v.zone; s_cur_ch = v.ch;
        if (s_cur_ch >= PER_ZONE) { s_cur_zone = s_cur_ch / PER_ZONE; s_cur_ch %= PER_ZONE; }   /* zones off: ch is the absolute index */
    }
    dk_log("slot=%d zone=%d ch=%d", s_slot, s_cur_zone, s_cur_ch);
}
static void read_zones(void)
{
    for (int z = 0; z < ZONES; z++) { s_used[z] = 0; radio->zone_label(z, s_zname[z]); s_zname[z][12] = 0; }
    s_total = radio->ch_used(s_used);
    dk_log("zones read, %d channels", s_total);
}
static void read_channels(int z)
{
    s_nch = 0;
    cec_ch_t c;
    for (int i = 0; i < PER_ZONE; i++) {
        if (radio->ch_read(z * PER_ZONE + i, &c) != 0) continue;
        chrow_t *r = &s_ch[s_nch++];
        r->c = (uint8_t)i; r->f10 = c.rx_f10;
        dk_sprintf(r->name, sizeof r->name, "%s", c.name);
    }
    dk_log("zone %d: %d channels", z, s_nch);
}

/* ---- PF1: Setup > Keys > PF1, through the radio's settings tree ---- */
static bool same(const char *a, const char *b)                      /* equal, spaces around a ignored */
{
    while (*a == ' ') a++;
    while (*b && *a == *b) { a++; b++; }
    while (*a == ' ') a++;
    return !*a && !*b;
}
static bool find_child(uint8_t *path, int depth, const char *name, cec_cfg_t *c)
{
    if (sys->cfg_info(path, depth, c) != 0) return false;
    int n = c->n;
    for (int i = 0; i < n; i++) {
        path[depth] = (uint8_t)i;
        if (sys->cfg_info(path, depth + 1, c) == 0 && same(c->name, name)) return true;
    }
    return false;
}
static bool is_us(const char *s) { return same(s, "ZoneFlash (app)") || same(s, "ZoneFlash"); }   /* our name in the list of key functions */
static void read_pf1(void)
{
    cec_cfg_t c;
    s_pf1 = -1;
    if (!sys || !find_child(s_pf1_path, 0, "Keys", &c) || !find_child(s_pf1_path, 1, "PF1", &c) || c.type != CEC_CFG_OPT) { dk_log("pf1 not found"); return; }
    s_pf1_n = c.n;
    s_pf1 = is_us(c.label);
    dk_log("pf1 = %s", c.label);
}
static bool bind_pf1(void)
{
    char o[24];
    for (int i = 0; i < s_pf1_n; i++) {
        if (sys->cfg_label(s_pf1_path, 2, i, o) < 0 || !is_us(o)) continue;
        int rc = sys->cfg_set(s_pf1_path, 2, i);
        read_pf1();
        dk_log("pf1 set option %d rc=%d", i, rc);
        return rc == 0 && s_pf1 == 1;
    }
    dk_log("pf1: no ZoneFlash option");
    return false;
}

/* ---- drawing ---- */
static void draw_title(const char *t, const char *badge)
{
    gfx->fill(20, 0, 240, 34, COL_BG);
    gfx->fill(26, 6, 3, 22, COL_ACC);                               /* the light blue bar */
    txt(F_S20, 27 + (22 - txt_h(F_S20)) / 2, 14, t, COL_TXT, COL_BG);
    int w = txt_w(F_S11, badge) + 12, x = 234 - w;
    gfx->fill(29, x, w, 16, COL_ACC);                               /* the label on the right */
    txt(F_S11, 29 + (16 - txt_h(F_S11)) / 2, x + 6, badge, COL_BG, COL_ACC);
}
/* s in at most w pixels: medium font, small if it does not fit, then cut. yc = middle of the line */
static void txt_fit(int yc, int x, int w, const char *s, uint16_t fg, uint16_t bg)
{
    char t[24];
    dk_sprintf(t, sizeof t, "%s", s);
    int f = txt_w(F_S14, t) <= w ? F_S14 : F_S11;
    for (int n = (int)strlen(t); n > 1 && txt_w(f, t) > w; ) t[--n] = 0;
    txt(f, yc - txt_h(f) / 2, x, t, fg, bg);
}
static void draw_head(const char *l, const char *r)
{
    gfx->fill(HEAD_Y - 2, 0, 240, ROW_Y0 - HEAD_Y, COL_BG);
    txt(F_S11, HEAD_Y, 8, l, COL_ACC, COL_BG);
    txt(F_S11, HEAD_Y, 232 - txt_w(F_S11, r), r, COL_DIM, COL_BG);
    gfx->hline(ROW_Y0 - 3, 0, 240, COL_LINE);
}
static int key_chip(int x, const char *k, const char *what)
{
    int w = txt_w(F_S11, k) + 8, y = KEYS_Y;
    gfx->fill(y, x, w, 15, COL_KEYBG);
    gfx->rect(y, x, w, 15, COL_ACC);
    txt(F_S11, y + (15 - txt_h(F_S11)) / 2, x + 4, k, COL_ACC, COL_KEYBG);
    x += w + 4;
    x = txt(F_S11, y + (15 - txt_h(F_S11)) / 2, x, what, COL_TXT, COL_BG);
    return x + 9;
}
static void draw_keys(void)
{
    gfx->fill(KEYS_Y - 6, 0, 240, 320 - (KEYS_Y - 6), COL_BG);
    gfx->hline(KEYS_Y - 5, 0, 240, COL_LINE);
    int x = 6;
    if (s_screen == 0) { x = key_chip(x, "1-0", "ZONE"); x = key_chip(x, "MENU", "OPEN"); x = key_chip(x, "EXIT", "LEAVE"); if (s_pf1 == 0) key_chip(x, "#", "SET PF1"); }
    else { x = key_chip(x, "MENU", "GO"); x = key_chip(x, "ARROWS", "PICK"); key_chip(x, "EXIT", "ZONES"); }
}

/* a tile: key number, name, channels. Double light blue border = selected, bar on the left = zone in use */
static void draw_zone_tile(int z)
{
    int x = 6 + (z % TILE_COLS) * (TILE_W + 4), y = ROW_Y0 + (z / TILE_COLS) * (TILE_H + TILE_GAP);
    bool sel = (z == s_zsel), used = s_used[z] != 0;
    uint16_t bg = sel ? COL_SEL : used ? COL_TILE : COL_EMPTY;
    char nm[16], b[12];
    gfx->fill(y, x, TILE_W, TILE_H, bg);
    gfx->rect(y, x, TILE_W, TILE_H, sel ? COL_ACC : COL_LINE);
    if (sel) gfx->rect(y + 1, x + 1, TILE_W - 2, TILE_H - 2, COL_ACC);
    if (z == s_cur_zone) gfx->fill(y + 6, x + 4, 3, TILE_H - 12, COL_ACC);
    dk_sprintf(b, sizeof b, "%d", (z + 1) % 10);
    txt(F_M16, y + (TILE_H - txt_h(F_M16)) / 2, x + 11, b, sel ? COL_TXT : used ? COL_ACC : COL_DIM, bg);
    zone_title(z, nm, sizeof nm);
    txt_fit(y + 12, x + 28, TILE_W - 32, nm, used ? COL_TXT : COL_DIM, bg);
    dk_sprintf(b, sizeof b, used ? "%d ch" : "empty", s_used[z]);
    txt(F_M11, y + 27 - txt_h(F_M11) / 2, x + 28, b, used ? COL_FREQ : COL_DIM, bg);
}
/* s_ctop = first visible row (one row = TILE_COLS channels) */
static void draw_ch_tile(int i)
{
    int r = i / TILE_COLS - s_ctop;
    if (r < 0 || r >= TILE_ROWS) return;
    int x = 5 + (i % TILE_COLS) * (CH_TILE_W + 3), y = ROW_Y0 + r * (TILE_H + TILE_GAP);
    if (i >= s_nch) { gfx->fill(y, x, CH_TILE_W, TILE_H, COL_BG); return; }
    const chrow_t *c = &s_ch[i];
    bool sel = (i == s_csel), here = (s_zone == s_cur_zone && c->c == s_cur_ch);
    uint16_t bg = sel ? COL_SEL : COL_TILE;
    char b[16];
    gfx->fill(y, x, CH_TILE_W, TILE_H, bg);
    gfx->rect(y, x, CH_TILE_W, TILE_H, sel ? COL_ACC : COL_LINE);
    if (sel) gfx->rect(y + 1, x + 1, CH_TILE_W - 2, TILE_H - 2, COL_ACC);
    if (here) gfx->fill(y + 6, x + 4, 3, TILE_H - 12, COL_ACC);
    dk_sprintf(b, sizeof b, "%02d", c->c + 1);
    txt(F_M11, y + 12 - txt_h(F_M11) / 2, x + 10, b, sel ? COL_TXT : COL_DIM, bg);
    txt_fit(y + 12, x + 28, CH_TILE_W - 32, c->name[0] ? c->name : "-", here ? COL_ACC : COL_TXT, bg);
    fmt_mhz(b, sizeof b, c->f10);
    txt(F_M16, y + 27 - txt_h(F_M16) / 2, x + 10, b, COL_FREQ, bg);
}
static void draw_position(void)
{
    char b[24];
    dk_sprintf(b, sizeof b, "%d of %d", s_csel + 1, s_nch);
    gfx->fill(HEAD_Y - 2, 150, 90, ROW_Y0 - HEAD_Y - 1, COL_BG);
    txt(F_S11, HEAD_Y, 232 - txt_w(F_S11, b), b, COL_DIM, COL_BG);
}
static void draw_scrollbar(void)
{
    int rows = (s_nch + TILE_COLS - 1) / TILE_COLS, h = TILE_ROWS * (TILE_H + TILE_GAP) - TILE_GAP;
    if (rows <= TILE_ROWS) return;
    int bh = h * TILE_ROWS / rows; if (bh < 10) bh = 10;
    int by = (h - bh) * s_ctop / (rows - TILE_ROWS);
    gfx->fill(ROW_Y0, 233, 3, by, COL_LINE);
    gfx->fill(ROW_Y0 + by, 233, 3, bh, COL_ACC);
    gfx->fill(ROW_Y0 + by + bh, 233, 3, h - by - bh, COL_LINE);
}
static void draw_rows(void)
{
    if (s_screen == 0) { for (int z = 0; z < ZONES; z++) draw_zone_tile(z); return; }
    for (int k = 0; k < TILE_ROWS * TILE_COLS; k++) draw_ch_tile(s_ctop * TILE_COLS + k);
    draw_scrollbar();
}
static void draw(void)
{
    char t[24], l[32], r[24];
    gfx->fill(20, 0, 240, 300, COL_BG);
    if (s_screen == 0) {
        draw_title("ZoneFlash", "ZONES");
        int nz = 0; for (int z = 0; z < ZONES; z++) if (s_used[z]) nz++;
        dk_sprintf(l, sizeof l, "%d ZONES  %d CHANNELS", nz, s_total);
        dk_sprintf(r, sizeof r, "slot %c", 'A' + (s_slot < 0 ? 0 : s_slot));
        draw_head(l, r);
        draw_rows();
    } else {
        zone_title(s_zone, t, sizeof t);
        draw_title(t, "CHANNELS");
        dk_sprintf(l, sizeof l, "ZONE %d  %d CHANNELS", s_zone + 1, s_nch);
        draw_head(l, "");
        if (!s_nch) txt(F_S14, 150, 70, "No channels", COL_DIM, COL_BG);
        else { draw_position(); draw_rows(); }
    }
    draw_keys();
}
static void msg(const char *s, uint16_t col)
{
    gfx->fill(KEYS_Y - 6, 0, 240, 320 - (KEYS_Y - 6), COL_BG);
    txt(F_S14, KEYS_Y - 2, 8, s, col, COL_BG);
}

/* ---- commands ---- */
static void select_zone(int z)
{
    int old = s_zsel;
    s_zsel = z;
    draw_zone_tile(old); draw_zone_tile(z);
}
static void show_channel_row(void)                                  /* keep the row of the selected channel on the screen */
{
    int r = s_csel / TILE_COLS;
    if (r < s_ctop) s_ctop = r;
    if (r >= s_ctop + TILE_ROWS) s_ctop = r - TILE_ROWS + 1;
}
static void select_channel(int i)
{
    int old = s_csel, oldtop = s_ctop;
    s_csel = i;
    show_channel_row();
    draw_position();
    if (s_ctop != oldtop) { draw_rows(); return; }
    draw_ch_tile(old); draw_ch_tile(i);
}
static void channel_up_down(int d)                                  /* same column; wraps around at the end */
{
    int col = s_csel % TILE_COLS, last = (s_nch - 1) / TILE_COLS, r = s_csel / TILE_COLS + d;
    if (r > last) r = 0;
    if (r < 0) r = last;
    int i = r * TILE_COLS + col;
    select_channel(i < s_nch ? i : s_nch - 1);
}
static void open_zone(int z)
{
    s_zone = z; s_screen = 1; s_note_ms = 0;
    read_channels(z);
    s_csel = 0;
    if (z == s_cur_zone)
        for (int i = 0; i < s_nch; i++) if (s_ch[i].c == s_cur_ch) { s_csel = i; break; }
    s_ctop = 0;
    show_channel_row();
    draw();
}

/* the radio's slot onto channel c of zone z, one field at a time (as the menu would):
   1 memory mode, 2 the zone, 3 the channel of that zone. With zones off the Dock keeps zone 0 and a channel number is the
   absolute index z * 99 + c (types.h, cec_vfo_cfg_t.zone). Returns the last vfo_set code. */
static int set_channel(int z, int c)
{
    cec_vfo_cfg_t v;
    if (radio->vfo_get(s_slot, &v) != 0) return -1;
    int rc1 = 0, rc2, rc3;
    if (v.ch_mode != 1) { v.ch_mode = 1; rc1 = radio->vfo_set(s_slot, &v, CEC_VF_VFOMODE); radio->vfo_get(s_slot, &v); }
    v.zone = (uint8_t)z;
    rc2 = radio->vfo_set(s_slot, &v, CEC_VF_ZONE);
    radio->vfo_get(s_slot, &v);
    bool zones_on = (rc2 == 0 && v.zone == z);
    v.ch = (uint16_t)(zones_on ? c : z * PER_ZONE + c);
    rc3 = radio->vfo_set(s_slot, &v, CEC_VF_CH);
    dk_log("set mode rc=%d zone rc=%d (zones %s) ch rc=%d", rc1, rc2, zones_on ? "on" : "off", rc3);
    return rc3;
}
static void go_channel(void)
{
    if (s_nch <= 0) return;
    const chrow_t *c = &s_ch[s_csel];
    int rc = set_channel(s_zone, c->c);
    cec_vfo_cfg_t chk; radio->vfo_get(s_slot, &chk);
    bool ok = rc == 0 && chk.ch_mode == 1 && chk.rx_f10 == c->f10;
    dk_log("go zone=%d ch=%d rc=%d -> zone=%d ch=%d mode=%d f=%lu %s", s_zone, c->c, rc, chk.zone, chk.ch, chk.ch_mode,
           (unsigned long)chk.rx_f10, ok ? "OK" : "MISMATCH");
    if (ok) {                               /* to the main screen with the frequency, not to the APPS list */
        int so = dk->screen_open(CEC_SCR_MAIN, 0);
        dk_log("main screen rc=%d", so);
        if (so != 0) dk->quit();
        return;
    }
    msg(rc == -4 ? "Permission missing" : rc == -3 ? "Radio busy (TX)" : "Channel not set", C_RED);
}

static void on_key(uint8_t type, uint8_t key)
{
    if (type != EV_PRESS && type != EV_REPEAT) return;
    if (key == K_UP || key == K_DOWN) {
        int d = key == K_UP ? -1 : 1;
        if (s_screen) { if (s_nch > 0) channel_up_down(d); }
        else select_zone((s_zsel + d * TILE_COLS + ZONES) % ZONES);
        return;
    }
    if (key == K_LEFT || key == K_RIGHT) {
        int d = key == K_LEFT ? -1 : 1;
        if (s_screen) { if (s_nch > 0) select_channel((s_csel + d + s_nch) % s_nch); }
        else select_zone((s_zsel + d + ZONES) % ZONES);
        return;
    }
    if (type != EV_PRESS) return;
    if (key == K_EXIT || key == K_SIDE_B) {                         /* PF2 = EXIT: one step back */
        if (s_screen == 1) { s_screen = 0; draw(); } else dk->quit();
        return;
    }
    if (s_screen == 0) {
        int d = keys->digit(key);
        if (d >= 0) {
            int z = d == 0 ? 9 : d - 1;
            if (s_used[z]) { s_zsel = z; open_zone(z); }
            else select_zone(z);
            return;
        }
        if (key == K_MENU && s_used[s_zsel]) open_zone(s_zsel);
        if (key == K_HASH && s_pf1 == 0) {
            bool ok = bind_pf1();
            msg(ok ? "PF1 now opens ZoneFlash" : "PF1 could not be set", ok ? C_GREEN : C_RED);
            s_note_ms = dk->millis() | 1u;
        }
    } else if (key == K_MENU) go_channel();
}
static void on_event(uint32_t ev, uint32_t arg)
{
    (void)arg;
    if (ev == CEC_AE_RESUME) draw();
}

static void on_tick(void)                                           /* the note goes after 3 s, the key bar comes back */
{
    if (s_note_ms && dk->millis() - s_note_ms > 3000u) { s_note_ms = 0; draw_keys(); }
}
static const cec_app_cb_t CB = { .tick = on_tick, .key = on_key, .event = on_event };

const void *dock_main(int entry)
{
    dk_modules();
    dk_log("ZoneFlash started, entry %d", entry);
    open_fonts();
    read_zones();
    read_current();
    read_pf1();
    s_screen = 0;
    s_zsel = s_cur_zone >= 0 ? s_cur_zone : 0;
    /* on a memory channel: straight to the channels of its zone, so PF2 (bound to ZoneFlash) steps back channel > zones > out */
    if (s_cur_zone >= 0 && s_cur_zone < ZONES && s_used[s_cur_zone]) { open_zone(s_cur_zone); return &CB; }
    draw();
    return &CB;
}
