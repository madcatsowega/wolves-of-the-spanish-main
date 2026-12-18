#include "hud.h"
#include <stdio.h>
#include <string.h>

/* ---------------- Crisp 5x7 Nautical Bitmap Font ---------------- */
static const uint8_t *glyph_rows(char c) {
    static const uint8_t blank[7] = { 0,0,0,0,0,0,0 };
    static const uint8_t digits[10][7] = {
        {0x0E,0x11,0x13,0x15,0x19,0x11,0x0E},
        {0x04,0x0C,0x04,0x04,0x04,0x04,0x0E},
        {0x0E,0x11,0x01,0x02,0x04,0x08,0x1F},
        {0x1F,0x02,0x04,0x02,0x01,0x11,0x0E},
        {0x02,0x06,0x0A,0x12,0x1F,0x02,0x02},
        {0x1F,0x10,0x1E,0x01,0x01,0x11,0x0E},
        {0x06,0x08,0x10,0x1E,0x11,0x11,0x0E},
        {0x1F,0x01,0x02,0x04,0x08,0x08,0x08},
        {0x0E,0x11,0x11,0x0E,0x11,0x11,0x0E},
        {0x0E,0x11,0x11,0x0F,0x01,0x02,0x0C}
    };
    static const uint8_t alpha[26][7] = {
        {0x0E,0x11,0x11,0x1F,0x11,0x11,0x11},
        {0x1E,0x11,0x11,0x1E,0x11,0x11,0x1E},
        {0x0E,0x11,0x10,0x10,0x10,0x11,0x0E},
        {0x1C,0x12,0x11,0x11,0x11,0x12,0x1C},
        {0x1F,0x10,0x10,0x1E,0x10,0x10,0x1F},
        {0x1F,0x10,0x10,0x1E,0x10,0x10,0x10},
        {0x0E,0x11,0x10,0x17,0x11,0x11,0x0F},
        {0x11,0x11,0x11,0x1F,0x11,0x11,0x11},
        {0x0E,0x04,0x04,0x04,0x04,0x04,0x0E},
        {0x07,0x02,0x02,0x02,0x02,0x12,0x0C},
        {0x11,0x12,0x14,0x18,0x14,0x12,0x11},
        {0x10,0x10,0x10,0x10,0x10,0x10,0x1F},
        {0x11,0x1B,0x15,0x15,0x11,0x11,0x11},
        {0x11,0x19,0x15,0x13,0x11,0x11,0x11},
        {0x0E,0x11,0x11,0x11,0x11,0x11,0x0E},
        {0x1E,0x11,0x11,0x1E,0x10,0x10,0x10},
        {0x0E,0x11,0x11,0x11,0x15,0x12,0x0D},
        {0x1E,0x11,0x11,0x1E,0x14,0x12,0x11},
        {0x0F,0x10,0x10,0x0E,0x01,0x01,0x1E},
        {0x1F,0x04,0x04,0x04,0x04,0x04,0x04},
        {0x11,0x11,0x11,0x11,0x11,0x11,0x0E},
        {0x11,0x11,0x11,0x11,0x11,0x0A,0x04},
        {0x11,0x11,0x11,0x15,0x15,0x1B,0x11},
        {0x11,0x11,0x0A,0x04,0x0A,0x11,0x11},
        {0x11,0x11,0x0A,0x04,0x04,0x04,0x04},
        {0x1F,0x01,0x02,0x04,0x08,0x10,0x1F}
    };
    static const uint8_t sym_colon[7] = {0x00,0x04,0x04,0x00,0x04,0x04,0x00};
    static const uint8_t sym_dot[7]   = {0x00,0x00,0x00,0x00,0x00,0x04,0x04};
    static const uint8_t sym_slash[7] = {0x01,0x01,0x02,0x04,0x08,0x10,0x10};
    static const uint8_t sym_pct[7]   = {0x18,0x19,0x02,0x04,0x08,0x13,0x03};
    static const uint8_t sym_dash[7]  = {0x00,0x00,0x00,0x1F,0x00,0x00,0x00};
    static const uint8_t sym_plus[7]  = {0x00,0x04,0x04,0x1F,0x04,0x04,0x00};
    static const uint8_t sym_pipe[7]  = {0x04,0x04,0x04,0x04,0x04,0x04,0x04};
    static const uint8_t sym_excl[7]  = {0x04,0x04,0x04,0x04,0x04,0x00,0x04};
    static const uint8_t sym_gt[7]    = {0x10,0x08,0x04,0x02,0x04,0x08,0x10};
    static const uint8_t sym_lt[7]    = {0x02,0x04,0x08,0x10,0x08,0x04,0x02};
    static const uint8_t sym_lp[7]    = {0x02,0x04,0x08,0x08,0x08,0x04,0x02};
    static const uint8_t sym_rp[7]    = {0x08,0x04,0x02,0x02,0x02,0x04,0x08};
    static const uint8_t sym_comma[7] = {0x00,0x00,0x00,0x00,0x04,0x04,0x08};
    static const uint8_t sym_apos[7]  = {0x04,0x04,0x08,0x00,0x00,0x00,0x00};
    static const uint8_t sym_q[7]     = {0x0E,0x11,0x01,0x02,0x04,0x00,0x04};
    static const uint8_t sym_eq[7]    = {0x00,0x00,0x1F,0x00,0x1F,0x00,0x00};
    static const uint8_t sym_amp[7]   = {0x0C,0x12,0x14,0x08,0x15,0x12,0x0D};
    static const uint8_t sym_hash[7]  = {0x0A,0x1F,0x0A,0x0A,0x1F,0x0A,0x00};

    if (c >= 'a' && c <= 'z') c = (char)(c - 'a' + 'A');
    if (c >= '0' && c <= '9') return digits[c - '0'];
    if (c >= 'A' && c <= 'Z') return alpha[c - 'A'];
    if (c == ':') return sym_colon;
    if (c == '.') return sym_dot;
    if (c == '/') return sym_slash;
    if (c == '%') return sym_pct;
    if (c == '-') return sym_dash;
    if (c == '+') return sym_plus;
    if (c == '|') return sym_pipe;
    if (c == '!') return sym_excl;
    if (c == '>') return sym_gt;
    if (c == '<') return sym_lt;
    if (c == '(') return sym_lp;
    if (c == ')') return sym_rp;
    if (c == ',') return sym_comma;
    if (c == '\'') return sym_apos;
    if (c == '?') return sym_q;
    if (c == '=') return sym_eq;
    if (c == '&') return sym_amp;
    if (c == '#') return sym_hash;
    return blank;
}

static inline void put_px(rgb565_t *fb, int w, int h, int stride, int x, int y, rgb565_t col) {
    if ((unsigned)x < (unsigned)w && (unsigned)y < (unsigned)h) {
        fb[y * stride + x] = col;
    }
}

void hud_draw_text(rgb565_t *fb, int w, int h, int stride,
                   int x, int y, const char *s, rgb565_t col, rgb565_t shadow) {
    for (; *s; s++, x += 6) {
        const uint8_t *rows = glyph_rows(*s);
        for (int ry = 0; ry < 7; ry++) {
            uint8_t bits = rows[ry];
            if (!bits) continue;
            int py = y + ry;
            if (py < 0 || py >= h) continue;
            rgb565_t *row = fb + py * stride;
            rgb565_t *srow = (py + 1 < h) ? (fb + (py + 1) * stride) : NULL;
            for (int rx = 0; rx < 5; rx++) {
                if (!(bits & (0x10 >> rx))) continue;
                int px = x + rx;
                if (px >= 0 && px < w) {
                    if (srow && px + 1 < w) srow[px + 1] = shadow;
                    row[px] = col;
                }
            }
        }
    }
}
#define draw_text_styled hud_draw_text

void hud_draw_text_2x(rgb565_t *fb, int w, int h, int stride,
                      int x, int y, const char *s, rgb565_t col, rgb565_t shadow) {
    for (; *s; s++, x += 12) {
        const uint8_t *rows = glyph_rows(*s);
        for (int ry = 0; ry < 7; ry++) {
            uint8_t bits = rows[ry];
            if (!bits) continue;
            for (int rx = 0; rx < 5; rx++) {
                if (!(bits & (0x10 >> rx))) continue;
                int px = x + rx * 2;
                int py = y + ry * 2;
                put_px(fb, w, h, stride, px + 2, py + 2, shadow);
                put_px(fb, w, h, stride, px + 2, py + 1, shadow);
                put_px(fb, w, h, stride, px + 1, py + 2, shadow);
                put_px(fb, w, h, stride, px,     py,     col);
                put_px(fb, w, h, stride, px + 1, py,     col);
                put_px(fb, w, h, stride, px,     py + 1, col);
                put_px(fb, w, h, stride, px + 1, py + 1, col);
            }
        }
    }
}

/* ---------------- Handcrafted Carved-Oak & Hammered-Brass Nautical Frame ---------------- */
void hud_draw_oak_plaque(rgb565_t *fb, int w, int h, int stride, int x0, int y0, int pw, int ph) {
    rgb565_t brass_hi  = rgb565_pack(242, 204, 108);
    rgb565_t brass_mid = rgb565_pack(184, 140,  58);
    rgb565_t brass_dk  = rgb565_pack( 96,  68,  28);
    rgb565_t outline   = rgb565_pack( 24,  15,   9);

    for (int dy = 0; dy < ph; dy++) {
        int py = y0 + dy;
        if ((unsigned)py >= (unsigned)h) continue;
        rgb565_t *row = fb + py * stride;
        /* Chamfered corners (2px cut) for authentic carved maritime plaque look */
        int cut = (dy == 0 || dy == ph - 1) ? 2 : ((dy == 1 || dy == ph - 2) ? 1 : 0);
        int rx0 = x0 + cut;
        int rx1 = x0 + pw - 1 - cut;

        /* Warm vertical oak woodgrain plank shading */
        int plank_var = ((dy & 3) == 0) ? -7 : (((dy & 3) == 2) ? 5 : 0);
        int base_r = 56 + plank_var;
        int base_g = 36 + (plank_var >> 1);
        int base_b = 22 + (plank_var >> 2);

        for (int px = rx0; px <= rx1; px++) {
            if ((unsigned)px >= (unsigned)w) continue;
            bool is_outer = (dy == 0 || dy == ph - 1 || px == rx0 || px == rx1);
            bool is_bevel = (dy == 1 || dy == ph - 2 || px == rx0 + 1 || px == rx1 - 1);
            if (is_outer) {
                row[px] = outline;
            } else if (is_bevel) {
                row[px] = (dy == 1 || px == rx0 + 1) ? brass_hi : brass_dk;
            } else {
                int grain = ((px * 7 + dy * 13) & 7) - 3;
                row[px] = rgb565_pack(base_r + grain, base_g + (grain >> 1), base_b);
            }
        }
    }

    /* 4 Hammered Brass Corner Studs / Rivets */
    int rv_x[2] = { x0 + 3, x0 + pw - 4 };
    int rv_y[2] = { y0 + 3, y0 + ph - 4 };
    for (int iy = 0; iy < 2; iy++) {
        for (int ix = 0; ix < 2; ix++) {
            put_px(fb, w, h, stride, rv_x[ix],     rv_y[iy],     brass_hi);
            put_px(fb, w, h, stride, rv_x[ix] + 1, rv_y[iy],     brass_mid);
            put_px(fb, w, h, stride, rv_x[ix],     rv_y[iy] + 1, brass_mid);
            put_px(fb, w, h, stride, rv_x[ix] + 1, rv_y[iy] + 1, brass_dk);
        }
    }
}
#define draw_oak_plaque hud_draw_oak_plaque

/* ---------------- Aged Parchment Banner with Rolled Ends & Crimson Wax Seals ---------------- */
void hud_draw_parchment_scroll(rgb565_t *fb, int w, int h, int stride, int x0, int y0, int sw, int sh) {
    rgb565_t ink      = rgb565_pack( 46,  28,  16);
    rgb565_t edge_dk  = rgb565_pack(162, 128,  78);
    rgb565_t wax_hi   = rgb565_pack(214,  48,  38);
    rgb565_t wax_dk   = rgb565_pack(134,  22,  18);

    for (int dy = 0; dy < sh; dy++) {
        int py = y0 + dy;
        if ((unsigned)py >= (unsigned)h) continue;
        rgb565_t *row = fb + py * stride;
        int notch = (dy == sh / 2) ? 2 : ((dy == sh / 2 - 1 || dy == sh / 2 + 1) ? 1 : 0);
        for (int dx = notch; dx < sw - notch; dx++) {
            int px = x0 + dx;
            if ((unsigned)px >= (unsigned)w) continue;
            if (dy == 0 || dy == sh - 1 || dx == notch || dx == sw - notch - 1) {
                row[px] = ink;
            } else if (dy == 1 || dy == sh - 2) {
                row[px] = edge_dk;
            } else {
                int tex = ((dx * 11 + dy * 17) & 7) - 3;
                row[px] = rgb565_pack(236 + tex, 214 + tex, 166 + tex);
            }
        }
    }
    /* Crimson wax seal medallions on left & right ends */
    int cy = y0 + sh / 2;
    int sx[2] = { x0 + 5, x0 + sw - 6 };
    for (int i = 0; i < 2; i++) {
        for (int dy = -2; dy <= 2; dy++) {
            for (int dx = -2; dx <= 2; dx++) {
                if (dx * dx + dy * dy <= 5) {
                    put_px(fb, w, h, stride, sx[i] + dx, cy + dy, (dx + dy < 0) ? wax_hi : wax_dk);
                }
            }
        }
    }
}
#define draw_parchment_scroll hud_draw_parchment_scroll

/* ---------------- Handcrafted Miniature Pixel-Art Nautical Icons ---------------- */
void hud_draw_icon_shield(rgb565_t *fb, int w, int h, int stride, int x, int y) {
    static const char *bmp[7] = {
        ".YYYYY.",
        "YOOOOOY",
        "YOBBBBY",
        "YOBBBBY",
        ".YOBOY.",
        "..YOY..",
        "...Y..."
    };
    rgb565_t cY = rgb565_pack(228, 186, 82);
    rgb565_t cO = rgb565_pack(166, 108, 56);
    rgb565_t cB = rgb565_pack(112,  70, 36);
    for (int r = 0; r < 7; r++)
        for (int c = 0; c < 7; c++) {
            char ch = bmp[r][c];
            if (ch == 'Y') put_px(fb, w, h, stride, x + c, y + r, cY);
            else if (ch == 'O') put_px(fb, w, h, stride, x + c, y + r, cO);
            else if (ch == 'B') put_px(fb, w, h, stride, x + c, y + r, cB);
        }
}

#define draw_icon_shield hud_draw_icon_shield

void hud_draw_icon_sail(rgb565_t *fb, int w, int h, int stride, int x, int y) {
    static const char *bmp[7] = {
        "...M...",
        "..MWW..",
        ".MWWWW.",
        ".MWWWW.",
        ".MWWSS.",
        "...M...",
        ".OOOOO."
    };
    rgb565_t cM = rgb565_pack(166, 118, 66);
    rgb565_t cW = rgb565_pack(248, 242, 224);
    rgb565_t cS = rgb565_pack(198, 186, 158);
    rgb565_t cO = rgb565_pack(124,  76,  42);
    for (int r = 0; r < 7; r++)
        for (int c = 0; c < 7; c++) {
            char ch = bmp[r][c];
            if (ch == 'M') put_px(fb, w, h, stride, x + c, y + r, cM);
            else if (ch == 'W') put_px(fb, w, h, stride, x + c, y + r, cW);
            else if (ch == 'S') put_px(fb, w, h, stride, x + c, y + r, cS);
            else if (ch == 'O') put_px(fb, w, h, stride, x + c, y + r, cO);
        }
}

#define draw_icon_sail hud_draw_icon_sail

void hud_draw_icon_skull(rgb565_t *fb, int w, int h, int stride, int x, int y) {
    static const char *bmp[7] = {
        "..WWW..",
        ".WWWWW.",
        ".WKWWK.",
        ".WWWWW.",
        "..WKW..",
        ".W...W.",
        ".......",
    };
    rgb565_t cW = rgb565_pack(240, 234, 218);
    rgb565_t cK = rgb565_pack( 24,  18,  14);
    for (int r = 0; r < 7; r++)
        for (int c = 0; c < 7; c++) {
            char ch = bmp[r][c];
            if (ch == 'W') put_px(fb, w, h, stride, x + c, y + r, cW);
            else if (ch == 'K') put_px(fb, w, h, stride, x + c, y + r, cK);
        }
}

#define draw_icon_skull hud_draw_icon_skull

void hud_draw_icon_coin(rgb565_t *fb, int w, int h, int stride, int x, int y) {
    static const char *bmp[7] = {
        "..GGG..",
        ".GHHGG.",
        "GHHGGGG",
        "GHGDGGG",
        "GDDDDGG",
        ".GDDDG.",
        "..DDD.."
    };
    rgb565_t cH = rgb565_pack(255, 242, 152);
    rgb565_t cG = rgb565_pack(244, 194,  54);
    rgb565_t cD = rgb565_pack(168, 118,  24);
    for (int r = 0; r < 7; r++)
        for (int c = 0; c < 7; c++) {
            char ch = bmp[r][c];
            if (ch == 'H') put_px(fb, w, h, stride, x + c, y + r, cH);
            else if (ch == 'G') put_px(fb, w, h, stride, x + c, y + r, cG);
            else if (ch == 'D') put_px(fb, w, h, stride, x + c, y + r, cD);
        }
}

#define draw_icon_coin hud_draw_icon_coin

static void draw_icon_cannon(rgb565_t *fb, int w, int h, int stride, int x, int y, bool face_right, bool lit) {
    static const char *bmp[6] = {
        "..KKKKKK..",
        ".KGGGGGGK.",
        "KGGGGGGGGK",
        "..KKKKKK..",
        "..OO..OO..",
        ".O..OO..O."
    };
    rgb565_t cK = rgb565_pack( 26,  28,  34);
    rgb565_t cG = lit ? rgb565_pack(236, 194, 84) : rgb565_pack(92, 102, 114);
    rgb565_t cO = rgb565_pack(144,  92,  48);
    for (int r = 0; r < 6; r++) {
        for (int c = 0; c < 10; c++) {
            char ch = bmp[r][face_right ? c : (9 - c)];
            if (ch == 'K') put_px(fb, w, h, stride, x + c, y + r, cK);
            else if (ch == 'G') put_px(fb, w, h, stride, x + c, y + r, cG);
            else if (ch == 'O') put_px(fb, w, h, stride, x + c, y + r, cO);
        }
    }
    if (lit) {
        /* Glowing fuse spark! */
        int sx = face_right ? (x + 10) : (x - 1);
        put_px(fb, w, h, stride, sx, y + 1, rgb565_pack(255, 232, 92));
        put_px(fb, w, h, stride, sx, y + 2, rgb565_pack(255, 128, 32));
    }
}

static void draw_icon_ammo(rgb565_t *fb, int w, int h, int stride, int cx, int cy, int ammo_type) {
    /* Circular brass ammo medallion socket */
    rgb565_t rim = rgb565_pack(214, 172, 74);
    rgb565_t bg  = rgb565_pack( 26,  20, 16);
    for (int dy = -7; dy <= 7; dy++) {
        for (int dx = -7; dx <= 7; dx++) {
            int d2 = dx * dx + dy * dy;
            if (d2 <= 54) put_px(fb, w, h, stride, cx + dx, cy + dy, (d2 >= 38) ? rim : bg);
        }
    }
    rgb565_t iron_hi = rgb565_pack(175, 192, 212);
    rgb565_t iron    = rgb565_pack( 84,  96, 112);
    rgb565_t iron_dk = rgb565_pack( 40,  46,  56);
    rgb565_t chain_c = rgb565_pack(216, 228, 244);

    if (ammo_type == 0) {
        /* ROUND SHOT: Heavy shaded cast-iron cannonball */
        for (int dy = -4; dy <= 4; dy++) {
            for (int dx = -4; dx <= 4; dx++) {
                int d2 = dx * dx + dy * dy;
                if (d2 <= 18) {
                    rgb565_t col = (dx <= -1 && dy <= -1) ? iron_hi : ((dx + dy > 2) ? iron_dk : iron);
                    put_px(fb, w, h, stride, cx + dx, cy + dy, col);
                }
            }
        }
    } else if (ammo_type == 1) {
        /* CHAIN SHOT: Twin iron balls linked by gleaming steel chain! */
        for (int i = -3; i <= 3; i++) {
            put_px(fb, w, h, stride, cx + i, cy - (i >> 1), chain_c);
        }
        int bx[2] = { cx - 3, cx + 3 };
        int by[2] = { cy + 2, cy - 2 };
        for (int b = 0; b < 2; b++) {
            for (int dy = -2; dy <= 2; dy++)
                for (int dx = -2; dx <= 2; dx++)
                    if (dx * dx + dy * dy <= 5)
                        put_px(fb, w, h, stride, bx[b] + dx, by[b] + dy, (dx < 0 && dy < 0) ? iron_hi : iron);
        }
    } else {
        /* GRAPE SHOT: Cluster of 6 glistening bronze/iron pellets! */
        static const int px[6] = { -3, 0, 3, -2, 2, 0 };
        static const int py[6] = { -2, -3, -2, 1, 1, 3 };
        rgb565_t grape_hi = rgb565_pack(255, 206, 98);
        rgb565_t grape_dk = rgb565_pack(186, 112, 34);
        for (int i = 0; i < 6; i++) {
            put_px(fb, w, h, stride, cx + px[i],     cy + py[i],     grape_hi);
            put_px(fb, w, h, stride, cx + px[i] + 1, cy + py[i],     grape_dk);
            put_px(fb, w, h, stride, cx + px[i],     cy + py[i] + 1, grape_dk);
        }
    }
}

void hud_draw_faction_flag(rgb565_t *fb, int w, int h, int stride, int x, int y, int faction_id, bool surrendered) {
    rgb565_t border = rgb565_pack(34, 24, 16);
    rgb565_t white  = rgb565_pack(244, 240, 228);
    rgb565_t red    = rgb565_pack(206,  42,  36);
    rgb565_t blue   = rgb565_pack( 34,  68, 158);
    rgb565_t gold   = rgb565_pack(242, 194,  54);
    rgb565_t orange = rgb565_pack(236, 128,  34);
    rgb565_t blk    = rgb565_pack( 24,  24,  30);

    for (int dy = -1; dy <= 8; dy++) {
        for (int dx = -1; dx <= 12; dx++) {
            if (dx < 0 || dx > 11 || dy < 0 || dy > 7) {
                put_px(fb, w, h, stride, x + dx, y + dy, border);
                continue;
            }
            rgb565_t col = white;
            if (surrendered) {
                col = white;
            } else if (faction_id == 0) {
                /* England: Royal Navy Red Ensign w/ blue canton & St George cross */
                col = red;
                if (dx < 6 && dy < 4) col = (dx == 2 || dx == 3 || dy == 1 || dy == 2) ? white : blue;
                if (dx < 6 && dy < 4 && (dx == 3 || dy == 2)) col = red;
            } else if (faction_id == 1) {
                /* Spain: Imperial Gold & Burgundy Saltire Cross */
                col = gold;
                if (dy == 0 || dy == 7 || dx == dy + 2 || dx == 9 - dy) col = red;
            } else if (faction_id == 2) {
                /* France: Royal Bourbon Azure w/ Golden Fleurs-de-Lis */
                col = blue;
                if ((dx == 3 || dx == 8) && (dy == 2 || dy == 5)) col = gold;
                if (dx == 5 && dy == 3) col = gold;
                if (dx == 6 && dy == 4) col = gold;
            } else if (faction_id == 3) {
                /* Holland: Dutch Republic Prinsenvlag (Orange / White / Blue) */
                col = (dy < 3) ? orange : ((dy < 5) ? white : blue);
            } else {
                /* Pirates: Jolly Roger Black w/ White Skull */
                col = blk;
                if (dx >= 4 && dx <= 7 && dy >= 2 && dy <= 5) col = white;
                if ((dx == 5 || dx == 6) && dy == 3) col = blk;
            }
            put_px(fb, w, h, stride, x + dx, y + dy, col);
        }
    }
}
#define draw_faction_flag hud_draw_faction_flag

/* ---------------- Beveled Brass & Jewel Gauge Bar ---------------- */
void hud_draw_nautical_bar(rgb565_t *fb, int w, int h, int stride,
                           int x, int y, int bw, int bh, float frac,
                           rgb565_t hi_col, rgb565_t lo_col) {
    rgb565_t frame = rgb565_pack(168, 132, 62);
    rgb565_t trough = rgb565_pack(28, 19, 14);
    int fill_w = (int)(clampf(frac, 0.0f, 1.0f) * (float)(bw - 2) + 0.5f);

    for (int dy = 0; dy < bh; dy++) {
        int py = y + dy;
        if ((unsigned)py >= (unsigned)h) continue;
        rgb565_t *row = fb + py * stride;
        for (int dx = 0; dx < bw; dx++) {
            int px = x + dx;
            if ((unsigned)px >= (unsigned)w) continue;
            if (dy == 0 || dy == bh - 1 || dx == 0 || dx == bw - 1) {
                row[px] = frame;
            } else if (dx - 1 < fill_w) {
                row[px] = (dy <= bh / 2) ? hi_col : lo_col;
            } else {
                row[px] = trough;
            }
        }
    }
}

#define draw_nautical_bar hud_draw_nautical_bar

/* ---------------- Ornate Circular Brass & Parchment Nautical Compass Rose ---------------- */
void hud_draw_compass_rose(rgb565_t *fb, int w, int h, int stride, int cx, int cy, float yaw, float wind_yaw) {
    rgb565_t rim_out  = rgb565_pack( 34,  22,  12);
    rgb565_t brass_hi = rgb565_pack(244, 206, 108);
    rgb565_t brass_dk = rgb565_pack(138,  98,  38);
    rgb565_t dial_lt  = rgb565_pack(236, 218, 174);
    rgb565_t dial_dk  = rgb565_pack(206, 182, 134);
    rgb565_t rose_ink = rgb565_pack(134, 104,  66);
    rgb565_t north_c  = rgb565_pack(212,  42,  36);
    rgb565_t south_c  = rgb565_pack( 54,  58,  68);
    rgb565_t wind_c   = rgb565_pack( 24, 168, 224);
    rgb565_t wind_hi  = rgb565_pack(148, 242, 255);

    /* 1. Filled circular antique parchment dial + beveled brass ring (r = 21) */
    for (int dy = -21; dy <= 21; dy++) {
        int py = cy + dy;
        if ((unsigned)py >= (unsigned)h) continue;
        rgb565_t *row = fb + py * stride;
        for (int dx = -21; dx <= 21; dx++) {
            int d2 = dx * dx + dy * dy;
            if (d2 > 441) continue;
            int px = cx + dx;
            if ((unsigned)px >= (unsigned)w) continue;
            if (d2 > 380)      row[px] = rim_out;
            else if (d2 > 296) row[px] = (dx + dy < 0) ? brass_hi : brass_dk;
            else if (d2 > 268) row[px] = rim_out;
            else {
                /* Subtle radial parchment dial with 8-point nautical compass star! */
                bool is_star = (dx == 0 || dy == 0 || dx == dy || dx == -dy) && (d2 < 210);
                row[px] = is_star ? rose_ink : ((d2 < 140) ? dial_lt : dial_dk);
            }
        }
    }

    /* 2. Rotating North/South Magnetic Needle */
    float s = sinf(-yaw), c = cosf(-yaw);
    for (int i = -12; i <= 13; i++) {
        int px = cx + (int)(s * (float)i);
        int py = cy - (int)(c * (float)i);
        rgb565_t nc = (i > 0) ? north_c : south_c;
        put_px(fb, w, h, stride, px, py, nc);
        if (i >= -2 && i <= 6) {
            put_px(fb, w, h, stride, px + 1, py, nc);
        }
    }

    /* 3. Sweeping Cerulean Wind Vane Arrow showing true wind relative to ship bow! */
    float rel_w = wind_yaw - yaw;
    float ws = sinf(rel_w), wc = cosf(rel_w);
    for (int i = -10; i <= 15; i++) {
        int px = cx + (int)(ws * (float)i);
        int py = cy - (int)(wc * (float)i);
        rgb565_t col = (i >= 9) ? wind_hi : wind_c;
        put_px(fb, w, h, stride, px, py, col);
        put_px(fb, w, h, stride, px + 1, py, wind_c);
        if (i >= 11) {
            put_px(fb, w, h, stride, px, py + 1, wind_hi);
        }
    }

    /* 4. Brass center pin + bow lubber mark at 12 o'clock */
    for (int dy = -1; dy <= 1; dy++)
        for (int dx = -1; dx <= 1; dx++)
            put_px(fb, w, h, stride, cx + dx, cy + dy, brass_hi);
    put_px(fb, w, h, stride, cx, cy - 19, north_c);
    put_px(fb, w, h, stride, cx, cy - 18, brass_hi);
}
#define draw_compass_rose hud_draw_compass_rose

void hud_draw_native(rgb565_t *fb, int w, int h, int stride, void *user, bool gpu_drew_bg) {
    (void)gpu_drew_bg;
    const HudState *hs = (const HudState *)user;
    if (!hs) return;

    rgb565_t gold    = rgb565_pack(250, 210,  96);
    rgb565_t cream   = rgb565_pack(246, 236, 210);
    rgb565_t sepia   = rgb565_pack( 48,  26,  14);
    rgb565_t shadow  = rgb565_pack( 18,  11,   6);
    rgb565_t cyan    = rgb565_pack(118, 236, 248);
    rgb565_t green_h = rgb565_pack( 96, 238, 126);
    rgb565_t green_l = rgb565_pack( 46, 168,  72);
    rgb565_t red_h   = rgb565_pack(242,  82,  66);
    rgb565_t red_l   = rgb565_pack(164,  34,  28);
    rgb565_t amber_h = rgb565_pack(246, 178,  64);
    rgb565_t amber_l = rgb565_pack(184, 114,  28);
    rgb565_t sail_h  = rgb565_pack(248, 242, 224);
    rgb565_t sail_l  = rgb565_pack(184, 174, 148);

    /* ==================== 1. TOP-LEFT: ENEMY WARSHIP OR HARBOR WATERS PLAQUE ==================== */
    draw_oak_plaque(fb, w, h, stride, 5, 4, 168, 28);
    if (hs->alive_enemies > 0) {
        draw_faction_flag(fb, w, h, stride, 11, 9, hs->enemy_ai_type, hs->enemy_surrendered);

        /* Enemy Name (or Boarding Callout) */
        if (hs->can_board) {
            draw_text_styled(fb, w, h, stride, 26, 9, "PRESS A TO BOARD!", green_h, shadow);
        } else if (hs->enemy_surrendered) {
            draw_text_styled(fb, w, h, stride, 26, 9, "STRUCK COLORS!", gold, shadow);
        } else {
            draw_text_styled(fb, w, h, stride, 26, 9, hs->enemy_name ? hs->enemy_name : "FRIGATE", cream, shadow);
        }

        /* Visual Enemy Hull / Sail / Crew micro-bars + Icons! */
        draw_icon_shield(fb, w, h, stride, 10, 21);
        draw_nautical_bar(fb, w, h, stride, 19, 22, 42, 6, (float)hs->target_hp_pct * 0.01f,
                          hs->target_hp_pct > 45 ? red_h : amber_h, red_l);

        draw_icon_sail(fb, w, h, stride, 65, 21);
        draw_nautical_bar(fb, w, h, stride, 74, 22, 34, 6, (float)hs->target_sail_pct * 0.01f, sail_h, sail_l);

        draw_icon_skull(fb, w, h, stride, 112, 21);
        char ec_buf[16];
        snprintf(ec_buf, sizeof(ec_buf), "%d", hs->target_crew);
        draw_text_styled(fb, w, h, stride, 121, 21, ec_buf, amber_h, shadow);

        if (hs->alive_enemies > 1) {
            char f_buf[16];
            snprintf(f_buf, sizeof(f_buf), "X%d", hs->alive_enemies);
            draw_text_styled(fb, w, h, stride, 152, 9, f_buf, gold, shadow);
        }
    } else {
        /* Peaceful Harbor / Open Sea Waters Plaque */
        draw_faction_flag(fb, w, h, stride, 11, 9, hs->port_faction, false);
        draw_text_styled(fb, w, h, stride, 26, 9, hs->port_name ? hs->port_name : "CARIBBEAN SEA", gold, shadow);
        if (hs->can_moor) {
            draw_text_styled(fb, w, h, stride, 11, 21, "A:MOOR PORT  SEL:MAP", green_h, shadow);
        } else {
            draw_text_styled(fb, w, h, stride, 11, 21, "SEL:OVERWORLD  Y:GLASS", cyan, shadow);
        }
    }

    /* Compact Gold Doubloon + 24h Ship's Bell Clock Medallion */
    draw_oak_plaque(fb, w, h, stride, 176, 4, 86, 26);
    draw_icon_coin(fb, w, h, stride, 181, 8);
    char g_buf[16];
    snprintf(g_buf, sizeof(g_buf), "%dG", hs->gold);
    draw_text_styled(fb, w, h, stride, 191, 8, g_buf, gold, shadow);
    {
        int hh = (int)hs->time_of_day % 24;
        int mm = (int)((hs->time_of_day - (float)(int)hs->time_of_day) * 60.0f) % 60;
        if (hh < 0) hh = 0;
        if (mm < 0) mm = 0;
        char t_buf[20];
        const char *st_tag = (hs->storm_intensity > 0.72f) ? "STORM" :
                             (hs->storm_intensity > 0.38f) ? "GALE"  :
                             ((hh >= 6 && hh < 19) ? "DAY" : "NGT");
        snprintf(t_buf, sizeof(t_buf), "%02d:%02d %s", hh, mm, st_tag);
        draw_text_styled(fb, w, h, stride, 181, 19, t_buf,
                         (hs->storm_intensity > 0.65f) ? red_h : cream, shadow);
    }

    /* Optional Developer Perf Strip (hidden by default; toggle with START!) */
    if (hs->show_perf) {
        draw_oak_plaque(fb, w, h, stride, 5, 34, 176, 13);
        char p_buf[48];
        snprintf(p_buf, sizeof(p_buf), "%.1F FPS %dT %s %dX%d",
                 hs->fps, hs->tris, hs->aux_on ? "2C" : "1C", hs->render_w, hs->render_h);
        draw_text_styled(fb, w, h, stride, 10, 37, p_buf, cyan, shadow);
    }

    /* ==================== 2. TOP-RIGHT: ORNATE BRASS COMPASS ROSE ==================== */
    draw_compass_rose(fb, w, h, stride, w - 26, 26, hs->ship_yaw, hs->wind_yaw);

    /* ==================== 3. BOTTOM-LEFT: CAPTAIN'S HELM & SHIP VITALS ==================== */
    draw_oak_plaque(fb, w, h, stride, 5, h - 31, 132, 27);

    /* Row 1: Player Hull Bar + Crew */
    draw_icon_shield(fb, w, h, stride, 10, h - 26);
    draw_nautical_bar(fb, w, h, stride, 19, h - 25, 62, 6, (float)hs->player_hp_pct * 0.01f,
                      hs->player_hp_pct > 35 ? green_h : red_h,
                      hs->player_hp_pct > 35 ? green_l : red_l);
    draw_icon_skull(fb, w, h, stride, 86, h - 26);
    char pc_buf[12];
    snprintf(pc_buf, sizeof(pc_buf), "%d", hs->player_crew);
    draw_text_styled(fb, w, h, stride, 95, h - 25, pc_buf, cream, shadow);

    /* Row 2: Sail Canvas Bar + Wind-Colored Speed (Knots) */
    draw_icon_sail(fb, w, h, stride, 10, h - 15);
    draw_nautical_bar(fb, w, h, stride, 19, h - 14, 52, 6, hs->sail_furl, sail_h, sail_l);
    char spd_buf[16];
    snprintf(spd_buf, sizeof(spd_buf), "%.1FKT", hs->ship_speed);
    rgb565_t spd_col = (hs->wind_eff > 0.95f) ? green_h : ((hs->wind_eff < 0.45f) ? red_h : gold);
    draw_text_styled(fb, w, h, stride, 76, h - 15, spd_buf, spd_col, shadow);

    /* ==================== 4. BOTTOM-RIGHT: GUNNER'S BROADSIDE RACK ==================== */
    draw_oak_plaque(fb, w, h, stride, w - 135, h - 31, 130, 27);

    /* Center Brass Ammo Medallion (Iron Ball / Twin Chained Balls / Grape Cluster) */
    int ammo_cx = w - 70;
    int ammo_cy = h - 18;
    draw_icon_ammo(fb, w, h, stride, ammo_cx, ammo_cy, hs->ammo_type);

    /* Port Cannon (L) + Powder-Fuse Reload Bar */
    bool port_ready = (hs->reload_port_frac >= 0.99f);
    draw_icon_cannon(fb, w, h, stride, w - 127, h - 26, false, port_ready && hs->in_arc_port);
    draw_text_styled(fb, w, h, stride, w - 113, h - 26, "L", hs->in_arc_port ? gold : cream, shadow);
    draw_nautical_bar(fb, w, h, stride, w - 128, h - 16, 44, 7, hs->reload_port_frac,
                      port_ready ? (hs->in_arc_port ? gold : green_h) : amber_h,
                      port_ready ? (hs->in_arc_port ? amber_l : green_l) : amber_l);

    /* Starboard Cannon (R) + Powder-Fuse Reload Bar */
    bool stbd_ready = (hs->reload_stbd_frac >= 0.99f);
    draw_text_styled(fb, w, h, stride, w - 53, h - 26, "R", hs->in_arc_stbd ? gold : cream, shadow);
    draw_icon_cannon(fb, w, h, stride, w - 41, h - 26, true, stbd_ready && hs->in_arc_stbd);
    draw_nautical_bar(fb, w, h, stride, w - 56, h - 16, 44, 7, hs->reload_stbd_frac,
                      stbd_ready ? (hs->in_arc_stbd ? gold : green_h) : amber_h,
                      stbd_ready ? (hs->in_arc_stbd ? amber_l : green_l) : amber_l);

    /* ==================== 5. BRASS GUNNER'S SIGHT IN PORT / STBD AIM CAM ==================== */
    if (hs->aim_cam_side != 0 && !hs->menu_open) {
        bool locked = (hs->aim_cam_side < 0) ? hs->in_arc_port : hs->in_arc_stbd;
        bool ready  = (hs->aim_cam_side < 0) ? port_ready : stbd_ready;
        rgb565_t sight = locked ? (ready ? gold : amber_h) : rgb565_pack(212, 186, 118);
        int cx = w / 2, cy = h / 2 + 6;
        /* Minimalist brass broadside elevation brackets (never clutters the ocean!) */
        for (int i = -18; i <= 18; i++) {
            if (i >= -6 && i <= 6) continue;
            put_px(fb, w, h, stride, cx + i, cy, sight);
        }
        for (int dy = -6; dy <= 6; dy++) {
            put_px(fb, w, h, stride, cx - 18, cy + dy, sight);
            put_px(fb, w, h, stride, cx + 18, cy + dy, sight);
        }
        put_px(fb, w, h, stride, cx, cy, locked ? green_h : sight);
        char aim_tag[32];
        snprintf(aim_tag, sizeof(aim_tag), "%s %dM", (hs->aim_cam_side < 0) ? "PORT(L)" : "STBD(R)", hs->aim_range_m);
        int atw = (int)strlen(aim_tag) * 6;
        draw_text_styled(fb, w, h, stride, cx - atw / 2, cy + 12, aim_tag, locked ? gold : cream, shadow);
    }

    /* ==================== 6. 3D BRASS SPYGLASS VIGNETTE OVERLAY (Y TOGGLE) ==================== */
    if (hs->spyglass_on && !(hs->pause && hs->pause->open)) {
        int cx = w / 2, cy = h / 2;
        int r_in2  = 86 * 86;
        int r_mid2 = 92 * 92;
        int r_out2 = 96 * 96;
        rgb565_t dark_v = rgb565_pack( 10,   8,   6);
        rgb565_t b_hi   = rgb565_pack(242, 204, 108);
        rgb565_t b_dk   = rgb565_pack(122,  86,  34);

        for (int py = 0; py < h; py++) {
            int dy = py - cy;
            int dy2 = dy * dy;
            rgb565_t *row = fb + py * stride;
            for (int px = 0; px < w; px++) {
                int dx = px - cx;
                int d2 = dx * dx + dy2;
                if (d2 > r_out2) row[px] = dark_v;
                else if (d2 > r_mid2) row[px] = (dx + dy < 0) ? b_hi : b_dk;
                else if (d2 > r_in2) row[px] = dark_v;
            }
        }
        /* Subtle maritime rangefinder crosshairs inside the telescope lens */
        for (int i = -16; i <= 16; i++) {
            if (i >= -4 && i <= 4) continue;
            put_px(fb, w, h, stride, cx + i, cy, b_hi);
            put_px(fb, w, h, stride, cx, cy + i, b_hi);
        }
        /* Top Identification Parchment Banner */
        const char *stitle = (hs->spyglass_title && hs->spyglass_title[0]) ? hs->spyglass_title : "OPEN HORIZON";
        int sw = 216;
        draw_parchment_scroll(fb, w, h, stride, cx - sw / 2, 10, sw, 26);
        int tw = (int)strlen(stitle) * 6;
        draw_text_styled(fb, w, h, stride, cx - tw / 2, 15, stitle, sepia, rgb565_pack(248, 232, 194));
        if (hs->spyglass_sub && hs->spyglass_sub[0]) {
            int tw2 = (int)strlen(hs->spyglass_sub) * 6;
            draw_text_styled(fb, w, h, stride, cx - tw2 / 2, 25, hs->spyglass_sub, rgb565_pack(154, 34, 24), rgb565_pack(248, 232, 194));
        }
        draw_oak_plaque(fb, w, h, stride, cx - 96, h - 22, 192, 17);
        draw_text_styled(fb, w, h, stride, cx - 84, h - 17, "SPYGLASS 2.5X  Y:STOW GLASS", gold, shadow);
        return;
    }

    /* ==================== 7. PROPER START PAUSE / CAPTAIN'S MENU ==================== */
    if (hs->pause && hs->pause->open) {
        hud_draw_pause(fb, w, h, stride, hs->pause);
        return;
    }

    /* ==================== 8. AGED PARCHMENT WAX-SEALED EVENT SCROLL ==================== */
    const char *toast = hs->player_sinking ? "SHIP SUNK! PRESS SELECT" : hs->toast_msg;
    if (toast && toast[0]) {
        int tw = (int)strlen(toast) * 6 + 24;
        if (tw > w - 16) tw = w - 16;
        int tx = (w - tw) / 2;
        int ty = hs->show_perf ? 50 : 38;
        draw_parchment_scroll(fb, w, h, stride, tx, ty, tw, 15);
        draw_text_styled(fb, w, h, stride, tx + 12, ty + 4, toast, sepia, rgb565_pack(248, 232, 194));
    }
}

/* ==================== LIVE 3D TITLE SCREEN OVERLAY ==================== */
void hud_draw_title(rgb565_t *fb, int w, int h, int stride, void *user, bool gpu_drew_bg) {
    (void)gpu_drew_bg;
    const TitleState *ts = (const TitleState *)user;
    if (!ts) return;

    rgb565_t gold   = rgb565_pack(252, 214,  92);
    rgb565_t cream  = rgb565_pack(248, 240, 216);
    rgb565_t sepia  = rgb565_pack( 46,  26,  14);
    rgb565_t ink_sh = rgb565_pack(244, 226, 186);
    rgb565_t shadow = rgb565_pack( 16,  10,   6);
    rgb565_t green  = rgb565_pack( 96, 238, 126);
    rgb565_t cyan   = rgb565_pack(124, 236, 248);
    rgb565_t row_hi = rgb565_pack(104,  58,  28);

    /* 1. Ornate Carved-Oak & Brass Title Crest at Top: "WOLVES OF THE SPANISH MAIN" */
    int cw = 236, ch = 56;
    int cx = (w - cw) / 2;
    draw_oak_plaque(fb, w, h, stride, cx, 7, cw, ch);
    draw_text_styled(fb, w, h, stride, cx + (cw - 13 * 6) / 2, 12, "WOLVES OF THE", cream, shadow);
    hud_draw_text_2x(fb, w, h, stride, cx + (cw - 12 * 12) / 2, 22, "SPANISH MAIN", gold, shadow);
    draw_parchment_scroll(fb, w, h, stride, cx + 10, 44, cw - 20, 15);
    draw_text_styled(fb, w, h, stride, cx + 22, 48, "TECH DEMO 0.2.5 - CARIBBEAN 1670", sepia, ink_sh);

    /* 2. Menu Plaque at Bottom (leaving center open so live 3D sunset ship shines!) */
    if (!ts->options_open) {
        int mw = 216, mh = ts->has_save ? 86 : 74;
        int mx = (w - mw) / 2;
        int my = h - mh - 10;
        draw_oak_plaque(fb, w, h, stride, mx, my, mw, mh);

        static const char *k_items[4] = {
            "CONTINUE VOYAGE",
            "NEW 1670 CARIBBEAN",
            "NEW UNCHARTED SEAS",
            "OPTIONS & AUDIO"
        };
        for (int i = 0; i < 4; i++) {
            int ry = my + 9 + i * 15;
            bool sel = (i == ts->cursor);
            bool dis = (i == 0 && !ts->has_save);
            if (sel) {
                for (int dy = -2; dy < 10; dy++)
                    for (int dx = 8; dx < mw - 8; dx++)
                        put_px(fb, w, h, stride, mx + dx, ry + dy, row_hi);
                draw_text_styled(fb, w, h, stride, mx + 12, ry, ">", gold, shadow);
            }
            rgb565_t col = dis ? rgb565_pack(118, 96, 74) : (sel ? gold : cream);
            draw_text_styled(fb, w, h, stride, mx + 22, ry, k_items[i], col, shadow);
        }
        if (ts->has_save && ts->save_summary[0]) {
            int sw = (int)strlen(ts->save_summary) * 6;
            draw_text_styled(fb, w, h, stride, mx + (mw - sw) / 2, my + mh - 14, ts->save_summary, cyan, shadow);
        }
    } else {
        int mw = 240, mh = 110;
        int mx = (w - mw) / 2;
        int my = h - mh - 10;
        draw_oak_plaque(fb, w, h, stride, mx, my, mw, mh);
        draw_parchment_scroll(fb, w, h, stride, mx + 14, my + 6, mw - 28, 15);
        draw_text_styled(fb, w, h, stride, mx + 64, my + 10, "SHIP OPTIONS", sepia, ink_sh);

        static const char *k_opt[5] = { "3D RES:", "AUDIO:", "MUSIC:", "WEATHER:", "BLOOM:" };
        for (int i = 0; i < 5; i++) {
            int ry = my + 27 + i * 14;
            bool sel = (i == ts->opt_cursor);
            if (sel) {
                for (int dy = -2; dy < 10; dy++)
                    for (int dx = 8; dx < mw - 8; dx++)
                        put_px(fb, w, h, stride, mx + dx, ry + dy, row_hi);
                draw_text_styled(fb, w, h, stride, mx + 11, ry, ">", gold, shadow);
            }
            draw_text_styled(fb, w, h, stride, mx + 20, ry, k_opt[i], sel ? gold : cream, shadow);
            draw_text_styled(fb, w, h, stride, mx + 82, ry, ts->opt_vals[i] ? ts->opt_vals[i] : "", sel ? green : cyan, shadow);
        }
        draw_text_styled(fb, w, h, stride, mx + 24, my + mh - 12, "L/R:CHANGE   B:BACK TO TITLE", cream, shadow);
    }
}

/* ==================== PROPER START PAUSE / CAPTAIN'S MENU ==================== */
void hud_draw_pause(rgb565_t *fb, int w, int h, int stride, const PauseState *ps) {
    if (!ps || !ps->open) return;

    rgb565_t gold   = rgb565_pack(252, 214,  92);
    rgb565_t cream  = rgb565_pack(248, 240, 216);
    rgb565_t sepia  = rgb565_pack( 46,  26,  14);
    rgb565_t ink_sh = rgb565_pack(244, 226, 186);
    rgb565_t shadow = rgb565_pack( 16,  10,   6);
    rgb565_t green  = rgb565_pack( 96, 238, 126);
    rgb565_t cyan   = rgb565_pack(124, 236, 248);
    rgb565_t row_hi = rgb565_pack(104,  58,  28);

    int mw = 244, mh = 188;
    int mx = (w - mw) / 2;
    int my = (h - mh) / 2;
    draw_oak_plaque(fb, w, h, stride, mx, my, mw, mh);
    draw_parchment_scroll(fb, w, h, stride, mx + 14, my + 7, mw - 28, 16);
    draw_text_styled(fb, w, h, stride, mx + 64, my + 12, "CAPTAIN'S PAUSE", sepia, ink_sh);

    static const char *k_rows[PAUSE_ITEM_COUNT] = {
        "RESUME VOYAGE",
        "SAVE CAREER TO SD",
        "3D RESOLUTION:",
        "MUSIC SOURCE:",
        "MUSIC TRACK:",
        "WEATHER CYCLE:",
        "GC200 BLOOM:",
        "PERF TELEMETRY:",
        "RETURN TO TITLE",
        "QUIT TO MENU"
    };
    for (int i = 0; i < PAUSE_ITEM_COUNT; i++) {
        int ry = my + 29 + i * 14;
        bool sel = (i == ps->cursor);
        if (sel) {
            for (int dy = -2; dy < 10; dy++)
                for (int dx = 8; dx < mw - 8; dx++)
                    put_px(fb, w, h, stride, mx + dx, ry + dy, row_hi);
            draw_text_styled(fb, w, h, stride, mx + 11, ry, ">", gold, shadow);
        }
        draw_text_styled(fb, w, h, stride, mx + 20, ry, k_rows[i], sel ? gold : cream, shadow);
        if (ps->vals[i] && ps->vals[i][0]) {
            draw_text_styled(fb, w, h, stride, mx + 126, ry, ps->vals[i], sel ? green : cyan, shadow);
        }
    }
    draw_text_styled(fb, w, h, stride, mx + 18, my + mh - 13, "L/R:SET  A:SELECT  START:RESUME", cream, shadow);

    if (ps->toast_msg && ps->toast_msg[0]) {
        int tw = (int)strlen(ps->toast_msg) * 6 + 24;
        if (tw > w - 16) tw = w - 16;
        draw_parchment_scroll(fb, w, h, stride, (w - tw) / 2, my - 18, tw, 15);
        draw_text_styled(fb, w, h, stride, (w - tw) / 2 + 12, my - 14, ps->toast_msg, sepia, ink_sh);
    }
}
