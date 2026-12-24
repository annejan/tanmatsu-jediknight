// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// One program, two games: which of them are on the card, are their files
// whole, and the screen where the player chooses. It runs before the engine
// starts, so it reads the archives itself. The pictures and letters are the
// games' own, from the player's files: the background of each main menu.
#include "jkp_port.h"

#include <dirent.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "globals.h"

static const struct {
    const char* folder; // on the card
    const char* name;
    const char* files[JKP_DATA_FILES];
    int         art; // the file with the menus
    uint8_t     glow[3];
} s_games[2] = {
    {"jediknight", "Jedi Knight: Dark Forces II", {"resource/Res1hi.gob", "resource/Res2.gob", "episode/JK1.gob"}, 0, {40, 255, 60}},
    {"jediknight-mots", "Mysteries of the Sith", {"resource/JKMRES.GOO", "resource/JKMsndLO.goo", "episode/JKM.goo"}, 1, {90, 90, 255}},
};

const char* jkp_game_folder(int game) { return s_games[game].folder; }
const char* jkp_game_name(int game) { return s_games[game].name; }

// --- What is on the card ---

static uint32_t u32(const uint8_t* p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }

// An archive begins with the list of its files: where each starts and how
// long it is, and its name. They are in the order of the list, so the last
// one says how long the archive must be.
enum { HEADER = 16, ENTRY = 136 };

static bool archive_open(FILE* f, uint32_t* count) {
    uint8_t header[HEADER];
    if (fread(header, 1, HEADER, f) != HEADER || memcmp(header, "GOB ", 4) || u32(header + 4) != 20 || u32(header + 8) != 12) return false;
    *count = u32(header + 12);
    return *count > 0 && *count < 100000;
}

static uint8_t look_once(const char* path) {
    struct stat info;
    if (stat(path, &info) != 0 || info.st_size == 0) return JKP_FILE_MISSING;
    FILE*    f = fopen(path, "rb");
    uint32_t count;
    uint8_t  last[8];
    bool     whole = f && archive_open(f, &count) && fseek(f, HEADER + (count - 1) * ENTRY, SEEK_SET) == 0 && fread(last, 1, 8, f) == 8 &&
                 (uint64_t)u32(last) + u32(last + 4) <= (uint64_t)info.st_size;
    if (f) fclose(f);
    return whole ? JKP_FILE_THERE : JKP_FILE_CUT;
}

// Once more when something is wrong: a card can miss one command, and a whole game must not be called damaged for that.
static uint8_t look_at(const char* path) {
    const uint8_t found = look_once(path);
    return found == JKP_FILE_THERE ? found : look_once(path);
}

static bool has_files(const char* folder, const char* sub) {
    char path[320];
    snprintf(path, sizeof(path), "%s/%s", folder, sub);
    DIR* dir   = opendir(path);
    bool found = false;
    for (struct dirent* e; dir && !found && (e = readdir(dir)) != NULL;) found = e->d_name[0] != '.';
    if (dir) closedir(dir);
    return found;
}

void jkp_data_look_in(const char* folder, int game, jkp_data_t* data) {
    int there = 0, missing = 0;
    for (int i = 0; i < JKP_DATA_FILES; i++) {
        char path[320];
        snprintf(path, sizeof(path), "%s/%s", folder, s_games[game].files[i]);
        data->file[i] = look_at(path);
        there += data->file[i] == JKP_FILE_THERE;
        missing += data->file[i] == JKP_FILE_MISSING;
    }
    data->state = there == JKP_DATA_FILES ? JKP_DATA_WHOLE : missing == JKP_DATA_FILES ? JKP_DATA_NONE : JKP_DATA_PART;
    data->films = data->music = false;
    if (data->state == JKP_DATA_NONE) return;
    data->films = has_files(folder, "resource/video");
    data->music = has_files(folder, "MUSIC");
}

int jkp_data_look(const char* card, jkp_data_t data[2]) {
    int whole = 0;
    for (int g = 0; g < 2; g++) {
        char folder[256];
        snprintf(folder, sizeof(folder), "%s/%s", card, s_games[g].folder);
        jkp_data_look_in(folder, g, &data[g]);
        whole += data[g].state == JKP_DATA_WHOLE;
    }
    return whole;
}

static const char* word_for(uint8_t file) { return file == JKP_FILE_THERE ? "is there" : file == JKP_FILE_CUT ? "is cut off" : "is missing"; }

static size_t add(char* out, size_t size, size_t at, const char* format, const char* a, const char* b, const char* c) {
    int n = at < size ? snprintf(out + at, size - at, format, a, b, c) : 0;
    return at + (n > 0 ? n : 0);
}

void jkp_data_text(const jkp_data_t data[2], char* out, size_t size) {
    size_t at = add(out, size, 0, "Copy the files of one of these games, or of both, from an\ninstalled game to the SD card. On the card now:\n", "", "", "");
    for (int g = 0; g < 2; g++) {
        at = add(out, size, at, "\n%s\n", s_games[g].name, "", "");
        for (int i = 0; i < JKP_DATA_FILES; i++) {
            char path[64];
            snprintf(path, sizeof(path), "/%s/%s", s_games[g].folder, s_games[g].files[i]);
            at = add(out, size, at, "  %-39s %s\n", path, word_for(data[g].file[i]), "");
        }
    }
    add(out, size, at, "\nFilms (resource/video) and music (MUSIC) go into the same\nfolders. The games can be played without them.", "", "", "");
}

int jkp_script_game(const char* script) {
    for (const char* p = script; p && *p;) {
        char game[8];
        if (sscanf(p, "set game %7s", game) == 1) return !strcmp(game, "mots") ? JKP_GAME_MOTS : JKP_GAME_JK;
        p = strchr(p, '\n');
        if (p) p++;
    }
    return -1;
}

// --- The game that was played last ---

static FILE* last_file(const char* card, const char* mode) {
    char path[300];
    snprintf(path, sizeof(path), "%s/%s/last-game.txt", card, s_games[0].folder);
    return fopen(path, mode);
}

static int read_last(const char* card) {
    char  text[8] = "";
    FILE* f       = last_file(card, "rb");
    if (!f) return JKP_GAME_JK;
    fread(text, 1, sizeof(text) - 1, f);
    fclose(f);
    return strncmp(text, "mots", 4) ? JKP_GAME_JK : JKP_GAME_MOTS;
}

static void write_last(const char* card, int game) {
    FILE* f = last_file(card, "wb");
    if (!f) return;
    fputs(game == JKP_GAME_MOTS ? "mots\n" : "jk\n", f);
    fclose(f);
}

// --- The games' own pictures and letters ---

enum { WIDTH = 800, HEIGHT = 480, ART_WIDTH = 640, ART_HEIGHT = 480, BM_HEADER = 128 };

typedef struct {
    uint8_t*       file;
    const uint8_t *glyphs, *pixels; // for each letter from `first`: where it starts in the strip, and its width
    int            first, last, width, height, space;
} font_t;

typedef struct {
    uint8_t*       file;
    const uint8_t *pixels, *rgb;
    font_t         big, name, small;
} art_t;

// A picture is a header, its size, a byte for each pixel, and the colours.
static const uint8_t* bitmap(const uint8_t* p, uint32_t size, int* width, int* height) {
    if (size < BM_HEADER + 8 || memcmp(p, "BM  ", 4) || u32(p + 4) != 70) return NULL;
    uint32_t w = u32(p + BM_HEADER), h = u32(p + BM_HEADER + 4);
    if (w == 0 || h == 0 || w > 8192 || h > 1024 || size - BM_HEADER - 8 < w * h) return NULL;
    *width  = w;
    *height = h;
    return p + BM_HEADER + 8;
}

// A font is some ranges of letters and one picture with all of them side by side. The first range has the plain ones.
static void font_make(font_t* font, uint8_t* file, uint32_t size) {
    font->file = file;
    if (!file || size < 44 || memcmp(file, "SFNT", 4) || u32(file + 4) != 10) return;
    uint32_t at = 40;
    for (uint32_t ranges = u32(file + 20), i = 0; i < ranges; i++) {
        if (at + 4 > size) return;
        int first = file[at] | file[at + 1] << 8, last = file[at + 2] | file[at + 3] << 8;
        if (last < first || at + 4 + 8 * (last - first + 1) > size) return;
        if (i == 0) font->first = first, font->last = last, font->glyphs = file + at + 4;
        at += 4 + 8 * (last - first + 1);
    }
    font->space  = u32(file + 12) & 31;
    font->pixels = bitmap(file + at, size - at, &font->width, &font->height);
}

static void art_read(const char* card, int game, art_t* art) {
    static const char* const names[4] = {"ui\\bm\\bkmain.bm", "ui\\sft\\large1.sft", "ui\\sft\\med1.sft", "ui\\sft\\small1.sft"};
    enum { AT_ONCE = 240 };
    char     path[320];
    uint32_t count, where[4] = {0}, size[4] = {0};
    snprintf(path, sizeof(path), "%s/%s/%s", card, s_games[game].folder, s_games[game].files[s_games[game].art]);
    FILE*    f     = fopen(path, "rb");
    uint8_t* table = malloc(AT_ONCE * ENTRY);
    if (f && table && archive_open(f, &count)) {
        for (int found = 0; count && found < 4;) {
            uint32_t n = count < AT_ONCE ? count : AT_ONCE;
            if (fread(table, ENTRY, n, f) != n) break;
            count -= n;
            for (uint32_t i = 0; i < n; i++) {
                const uint8_t* e = table + i * ENTRY;
                for (int k = 0; k < 4; k++)
                    if (!strncasecmp((const char*)e + 8, names[k], 128)) where[k] = u32(e), size[k] = u32(e + 4), found++;
            }
        }
        for (int k = 0; k < 4; k++) {
            uint8_t* file = size[k] && size[k] <= 400000 ? malloc(size[k]) : NULL;
            if (file && (fseek(f, where[k], SEEK_SET) || fread(file, 1, size[k], f) != size[k])) free(file), file = NULL;
            int w, h;
            if (k == 0) {
                art->file   = file;
                art->pixels = file ? bitmap(file, size[k], &w, &h) : NULL;
                if (art->pixels && (w != ART_WIDTH || h != ART_HEIGHT || size[k] < BM_HEADER + 8 + ART_WIDTH * ART_HEIGHT + 768)) art->pixels = NULL;
                if (art->pixels) art->rgb = art->pixels + ART_WIDTH * ART_HEIGHT;
            } else font_make(k == 1 ? &art->big : k == 2 ? &art->name : &art->small, file, size[k]);
        }
    }
    free(table);
    if (f) fclose(f);
}

static void art_free(art_t* art) {
    free(art->file);
    free(art->big.file);
    free(art->name.file);
    free(art->small.file);
    memset(art, 0, sizeof(*art));
}

static bool art_whole(const art_t* art) { return art->rgb && art->big.pixels && art->name.pixels && art->small.pixels; }

// Once more after an error of the card, as for the archives.
static void art_load(const char* card, int game, art_t* art) {
    art_read(card, game, art);
    if (art_whole(art)) return;
    art_free(art);
    art_read(card, game, art);
}

// --- Drawing, in 16 bits: the games have different colours ---

static uint16_t* s_picture;

// 5 or 6 bits for each colour show steps in a dark picture: spread them.
static uint16_t colour(int x, int y, int r, int g, int b) {
    static const uint8_t spread[4][4] = {{0, 4, 1, 5}, {6, 2, 7, 3}, {1, 5, 0, 4}, {7, 3, 6, 2}};
    int                  s = spread[y & 3][x & 3];
    r += s, g += s >> 1, b += s;
    if (r > 255) r = 255;
    if (g > 255) g = 255;
    if (b > 255) b = 255;
    return (r >> 3) << 11 | (g >> 2) << 5 | b >> 3;
}

static int text_width(const font_t* font, const char* text) {
    int width = 0;
    for (; *text; text++) {
        int c = (uint8_t)*text;
        width += c == ' ' || c < font->first || c > font->last || !font->pixels ? font->space : (int)u32(font->glyphs + 8 * (c - font->first) + 4) & 127;
    }
    return width;
}

// `light` of 256 is the font's own colour.
static void draw_text(const font_t* font, const uint8_t* rgb, int x, int y, const char* text, int light) {
    if (!font->pixels || !rgb) return;
    for (; *text; text++) {
        int c = (uint8_t)*text;
        if (c == ' ' || c < font->first || c > font->last) {
            x += font->space;
            continue;
        }
        const uint8_t* glyph = font->glyphs + 8 * (c - font->first);
        int            from = (int)u32(glyph), width = (int)u32(glyph + 4) & 127;
        if (from < 0 || from > font->width - width) continue;
        for (int row = 0; row < font->height; row++) {
            const uint8_t* p = font->pixels + row * font->width + from;
            for (int i = 0; i < width; i++) {
                int px = x + i, py = y + row;
                if (!p[i] || px < 0 || py < 0 || px >= WIDTH - 1 || py >= HEIGHT - 1) continue;
                const uint8_t* c3 = rgb + 3 * p[i];
                s_picture[py * WIDTH + px] = colour(px, py, c3[0] * light >> 8, c3[1] * light >> 8, c3[2] * light >> 8);
            }
        }
        x += width;
    }
}

static void centred(const font_t* font, const uint8_t* rgb, int middle, int y, const char* text, int light) {
    draw_text(font, rgb, middle - text_width(font, text) / 2, y, text, light);
}

// The menu's background, much darker and larger: its lower part, below the title.
static void draw_back(const art_t* art) {
    for (int y = 0; y < HEIGHT; y++) {
        uint16_t*      out = s_picture + y * WIDTH;
        const uint8_t* in  = art->pixels ? art->pixels + (180 + y * 300 / HEIGHT) * ART_WIDTH : NULL;
        for (int x = 0; x < WIDTH; x++) {
            const uint8_t* c = in ? art->rgb + 3 * in[x * 4 / 5] : NULL;
            out[x]           = c ? colour(x, y, c[0] >> 2, c[1] >> 2, c[2] >> 2) : 0;
        }
    }
}

enum { CARD_WIDTH = 368, CARD_HEIGHT = 276, CARD_Y = 70, GLOW = 14 };
static int card_x(int game) { return game ? WIDTH - 20 - CARD_WIDTH : 20; }

// The main menu's picture, smaller. Four places of it for each pixel, or the thin letters break.
static void draw_card(const art_t* art, int left, int light) {
    for (int y = 0; y < CARD_HEIGHT; y++) {
        uint16_t* out  = s_picture + (CARD_Y + y) * WIDTH + left;
        int       y256 = y * (ART_HEIGHT * 256 / CARD_HEIGHT);
        for (int x = 0; x < CARD_WIDTH; x++) {
            int r = 24, g = 24, b = 28; // no picture: an empty frame
            if (art->pixels) {
                int            x256 = x * (ART_WIDTH * 256 / CARD_WIDTH);
                const uint8_t *a = art->pixels + (y256 >> 8) * ART_WIDTH + (x256 >> 8), *c = art->pixels + ((y256 + 222) >> 8) * ART_WIDTH + (x256 >> 8);
                const int      next = ((x256 + 222) >> 8) - (x256 >> 8);
                const uint8_t *p = art->rgb + 3 * a[0], *q = art->rgb + 3 * a[next], *s = art->rgb + 3 * c[0], *t = art->rgb + 3 * c[next];
                r = p[0] + q[0] + s[0] + t[0], g = p[1] + q[1] + s[1] + t[1], b = p[2] + q[2] + s[2] + t[2];
                r = r * light >> 10, g = g * light >> 10, b = b * light >> 10;
            }
            out[x] = colour(left + x, CARD_Y + y, r, g, b);
        }
    }
}

// The edge of the game with the focus is a lightsaber's blade: white, with its colour around it.
static void draw_glow(int left, const uint8_t rgb[3]) {
    for (int y = -GLOW; y < CARD_HEIGHT + GLOW; y++) {
        for (int x = -GLOW; x < CARD_WIDTH + GLOW; x++) {
            int dx = x < 0 ? -x : x >= CARD_WIDTH ? x - CARD_WIDTH + 1 : 0, dy = y < 0 ? -y : y >= CARD_HEIGHT ? y - CARD_HEIGHT + 1 : 0;
            if (!dx && !dy) {
                x = CARD_WIDTH - 1; // over the picture
                continue;
            }
            int away = dx > dy ? dx + dy * 3 / 8 : dy + dx * 3 / 8; // about the distance
            if (away > GLOW) continue;
            int       white = away <= 3 ? 256 : away == 4 ? 128 : 0;
            int       own   = away <= 4 ? 256 : (GLOW + 1 - away) * (GLOW + 1 - away) * 256 / ((GLOW - 3) * (GLOW - 3));
            uint16_t* p     = s_picture + (CARD_Y + y) * WIDTH + left + x;
            int       r = (*p >> 11) << 3, g = (*p >> 5 & 63) << 2, b = (*p & 31) << 3;
            r += (rgb[0] - r) * own >> 8, g += (rgb[1] - g) * own >> 8, b += (rgb[2] - b) * own >> 8;
            r += (255 - r) * white >> 8, g += (255 - g) * white >> 8, b += (255 - b) * white >> 8;
            *p = colour(left + x, CARD_Y + y, r, g, b);
        }
    }
}

static void draw(const art_t art[2], const jkp_data_t data[2], int focus, bool loading) {
    const art_t* own  = art_whole(&art[focus]) || !art_whole(&art[!focus]) ? &art[focus] : &art[!focus]; // some text must be there
    int          text = CARD_Y + CARD_HEIGHT + GLOW + 2;
    draw_back(own);
    if (!loading) centred(&own->big, own->rgb, WIDTH / 2, 7, "Choose a Game", 256);
    for (int g = 0; g < 2; g++) {
        const art_t*   mine   = art_whole(&art[g]) ? &art[g] : own;
        const bool     whole  = data[g].state == JKP_DATA_WHOLE;
        const int      light  = g == focus ? 256 : !whole ? 40 : loading ? 50 : 110;
        const int      middle = card_x(g) + CARD_WIDTH / 2;
        int            y      = text;
        draw_card(&art[g], card_x(g), light);
        if (g == focus) draw_glow(card_x(g), s_games[g].glow);
        centred(&mine->name, mine->rgb, middle, y, s_games[g].name, g == focus ? 256 : 150);
        y += 25;
        if (loading) continue;
        if (!whole) {
            centred(&mine->small, mine->rgb, middle, y, "This game cannot start. On the SD card:", 256);
            for (int i = 0; i < JKP_DATA_FILES; i++) {
                char line[96];
                if (data[g].file[i] == JKP_FILE_THERE) continue;
                snprintf(line, sizeof(line), "/%s/%s %s", s_games[g].folder, s_games[g].files[i], word_for(data[g].file[i]));
                centred(&mine->small, mine->rgb, middle, y += 15, line, 256);
            }
        } else if (!data[g].films || !data[g].music) {
            centred(&mine->small, mine->rgb, middle, y, !data[g].films && !data[g].music ? "Its films and music are not on the SD card." :
                    data[g].films ? "Its music is not on the SD card." : "Its films are not on the SD card.", 220);
        }
    }
    centred(&own->name, own->rgb, WIDTH / 2, HEIGHT - 27, loading ? "Loading..." :
            data[!focus].state == JKP_DATA_WHOLE ? "Left, Right: choose      Enter: play      Esc: back to the launcher" : "Enter: play      Esc: back to the launcher", 256);
}

// With the mouse pointer over it when x is not negative.
static void show(int x, int y) {
    uint16_t under[17][12];
    for (int pass = 0; pass < 2; pass++) {
        for (int row = 0; x >= 0 && row < 17 && y + row < HEIGHT; row++) {
            for (int i = 0; i < 12 && x + i < WIDTH; i++) {
                uint16_t* p = s_picture + (y + row) * WIDTH + x + i;
                if (pass == 0) under[row][i] = *p;
                if (pass == 1) *p = under[row][i];
                else if (jkp_arrow[row][i]) *p = jkp_arrow[row][i] == 1 ? 0 : 0xFFFF;
            }
        }
        if (pass == 0) jkp_show_picture(s_picture, WIDTH, HEIGHT);
    }
}

// --- The choice ---

int jkp_choose(const char* card, const jkp_data_t data[2]) {
    enum { ESC = 0x01, TAB = 0x0F, ENTER = 0x1C, SPACE = 0x39, PADENTER = 0x9C, LEFT = 0xCB, RIGHT = 0xCD, UP = 0xC8, DOWN = 0xD0 }; // DIK_
    const int64_t begin = jkp_clock_us();
    const int     last  = read_last(card);
    int           focus = data[last].state == JKP_DATA_WHOLE ? last : !last, chosen = -1;
    bool          other = data[0].state == JKP_DATA_WHOLE && data[1].state == JKP_DATA_WHOLE; // there is something to choose
    int           x = WIDTH / 2, y = HEIGHT / 2; // the mouse
    bool          pointer = false, dirty = true, leave = false, stick = false;
    art_t         art[2] = {0};
    s_picture            = jkp_picture_new(WIDTH, HEIGHT);
    if (!s_picture) return focus; // no memory for a question
    for (int g = 0; g < 2; g++)
        if (data[g].file[s_games[g].art] == JKP_FILE_THERE) art_load(card, g, &art[g]);
    jkp_event_t e;
    while (jkp_event_next(&e)) {} // what came before there was something to see

    for (bool first = true; chosen < 0 && !leave && !g_should_exit; first = false) {
        if (dirty) {
            draw(art, data, focus, false);
            show(pointer ? x : -1, y);
            if (first) jkp_log("CHOICE %s after %d ms", jkp_game_name(focus), (int)((jkp_clock_us() - begin) / 1000));
            dirty = false;
        }
        int  want  = focus;
        bool moved = false;
        while (chosen < 0 && !leave && jkp_event_next(&e)) {
            if (e.kind == JKP_EV_KEY && e.down) {
                if (e.code == LEFT || e.code == UP) want = 0;
                else if (e.code == RIGHT || e.code == DOWN) want = 1;
                else if (e.code == TAB) want = !want;
                else if (e.code == ESC) leave = true;
                else if (e.code == ENTER || e.code == PADENTER || e.code == SPACE || e.code == JKP_KEY_SPACE_LEFT || e.code == JKP_KEY_SPACE_RIGHT) chosen = want;
            } else if (e.kind == JKP_EV_PAD_BUTTON && e.down) {
                if (e.code == JKP_PAD_LEFT) want = 0;
                else if (e.code == JKP_PAD_RIGHT) want = 1;
                else if (e.code == JKP_PAD_B) leave = true;
                else if (e.code == JKP_PAD_A || e.code == JKP_PAD_START) chosen = want;
            } else if (e.kind == JKP_EV_PAD_AXIS && e.code == JKP_PAD_LX) {
                if (!stick && abs(e.x) > 20000) want = e.x > 0;
                stick = abs(e.x) > 10000;
            } else if (e.kind == JKP_EV_MOUSE_MOVE) {
                x += e.x, y += e.y;
                x = x < 0 ? 0 : x >= WIDTH ? WIDTH - 1 : x;
                y = y < 0 ? 0 : y >= HEIGHT ? HEIGHT - 1 : y;
                want    = x >= WIDTH / 2;
                pointer = moved = true;
            } else if (e.kind == JKP_EV_MOUSE_BUTTON && e.down && e.code == 0) {
                int g = x >= WIDTH / 2; // a click counts on a picture, not beside it
                if (x >= card_x(g) && x < card_x(g) + CARD_WIDTH && y >= CARD_Y && y < CARD_Y + CARD_HEIGHT && data[g].state == JKP_DATA_WHOLE) chosen = want = g;
            }
            if (!other) want = focus;
            if (chosen >= 0) chosen = want;
        }
        dirty = want != focus;
        focus = want;
        if (moved && !dirty) show(x, y);
        if (chosen < 0 && !leave && !dirty) jkp_rest(10);
    }
    if (chosen >= 0) {
        draw(art, data, chosen, true);
        show(-1, 0);
        if (chosen != last) write_last(card, chosen);
    }
    for (int g = 0; g < 2; g++) art_free(&art[g]);
    jkp_picture_free(s_picture);
    s_picture = NULL;
    return chosen;
}
