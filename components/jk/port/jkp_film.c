// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// The films (jkCutscene). In place of upstream's Main/jkCutscene.c, which
// keeps the picture in time with doubles and the sound in 32 buffers, and
// needs libsmacker and libsmusher. The decoders are jkp_smk.c (Jedi Knight)
// and jkp_san.c (Mysteries of the Sith).
//
// The sound is the clock. Each piece of the file has a picture and the sound
// from one or two seconds later; both are decoded when the picture is due, so
// the sound has that time in hand. Every picture must be decoded, but when the
// next one is due already it is not shown.
//
// Most films are 300 lines high and leave room for the subtitles below. Those
// of Mysteries of the Sith are 350: there the texts lie over the picture, with
// a black edge, and are taken off again before the next one is decoded.
#include <string.h>

#include "jkp_port.h"

#include "Devices/sithSoundMixer.h"
#include "General/stdFont.h"
#include "General/stdStrTable.h"
#include "Gui/jkGUI.h"
#include "Gui/jkGUISound.h"
#include "Main/jkCutscene.h"
#include "Main/jkStrings.h"
#include "Win95/Video.h"
#include "Win95/Window.h"
#include "Win95/stdDisplay.h"
#include "Win95/stdMci.h"
#include "World/jkPlayer.h"
#include "globals.h"
#include "jk.h"
#include "jkp_audio.h"
#include "jkp_reel.h"

#define RING (64 * 1024) // frames: 3 s at 22050 Hz, 256 KB, only while a film plays
#define OVER 72          // lines of text over a picture, at most

typedef struct {
    int      y, height; // height 0: none
    uint8_t* under;     // the picture's own lines, while the text lies over them
} over_t;

static struct {
    jkp_reel_t* reel;
    bool        mots;        // a .san: its subtitles are among the levels' texts
    int         next;        // the picture that comes now
    uint32_t    last_ms;     // when the last one came
    int64_t     heard;       // frames of sound, up to `out_seen`
    uint32_t    out_seen;
    bool        no_clock;    // the mixer takes nothing: a codec that did not start
    int         not_shown;   // pictures in a row
    int         shown, late;
    int64_t     decode_us, worst_us;
    bool        paint;       // the text changed
    int         top;         // row of the film's first line: at the top with subtitles, or in the middle
    uint32_t    text;        // the film's last subtitle
    uint8_t*    under;       // memory for both of `over`; NULL: this film leaves room for its texts
    over_t      over[2];     // the subtitle, and "Paused"
    bool        laid;        // they are in the picture now
} s_film;

const uint8_t* jkp_film_colours(void) { return s_film.reel ? s_film.reel->palette : NULL; }

static bool skip_key(WPARAM key) { return key == VK_ESCAPE || key == VK_RETURN; }

void jkCutscene_CleanReset() {
    if (s_film.reel) s_film.reel->close(s_film.reel);
    jkp_big_free(s_film.under);
    memset(&s_film, 0, sizeof(s_film));
}

void jkCutscene_Startup(char* path) {
    jkCutscene_CleanReset();
    stdStrTable_Load(&jkCutscene_strings, path);
    jkCutscene_subtitlefont = stdFont_Load("ui\\sft\\subtitlefont.sft", 0, 0);
    jkCutscene_bInitted     = 1;
}

void jkCutscene_Shutdown() {
    if (jkCutscene_subtitlefont) stdFont_Free(jkCutscene_subtitlefont);
    jkCutscene_subtitlefont = NULL;
    stdStrTable_Free(&jkCutscene_strings);
    jkCutscene_CleanReset();
    jkCutscene_bInitted = 0;
}

static void clear(int y, int height) {
    if (y >= Video_menuBuffer.format.height) return;
    if (y + height > Video_menuBuffer.format.height) height = Video_menuBuffer.format.height - y;
    memset((uint8_t*)stdDisplay_VBufferGetPixels(&Video_menuBuffer) + y * Video_menuBuffer.format.rowSize, 0,
           height * Video_menuBuffer.format.rowSize);
}

// The font has one colour, 255, which is light grey in the films' own palettes.
static void text(int y, int height, const char16_t* line) {
    clear(y, height);
    if (line && jkCutscene_subtitlefont) stdFont_Draw4(&Video_menuBuffer, jkCutscene_subtitlefont, 0, y, JKP_MENU_WIDTH, height, 3, line, 0);
}

// The subtitle that belongs under the picture now, or NULL.
static const char16_t* subtitle(void) {
    const int number = jkCutscene_dword_55B750 & 0x7fffffff;
    bool      always = jkCutscene_dword_55B750 < 0; // also without "full subtitles"
    if (!number) return NULL;
    const char16_t* line = NULL;
    if (s_film.mots) {
        // The original's way from the film's number to the name of a text.
        const int kind = number / 10000, rest = number % 10000;
        const int group = kind == 1 ? 7 : kind == 2 ? 9 : rest == 166 || rest == 148 ? 5 : 8;
        char      key[16];
        snprintf(key, sizeof(key), "COG_%05d", group * 10000 + rest);
        line = jkStrings_GetUniString(key);
        if (line && *line == '|') line++, always = true;
    } else if (number < jkCutscene_strings.numMsgs) line = jkCutscene_strings.msgs[number].uniStr;
    return always || jkPlayer_setFullSubtitles ? line : NULL;
}

// --- Texts over the picture ---

static uint8_t* row_of(const tVBuffer* buffer, int y) { return (uint8_t*)stdDisplay_VBufferGetPixels(buffer) + y * JKP_MENU_WIDTH; }

// Draws them beside the picture, in Video_otherBuf: 255 a letter, 1 its edge. In
// the palettes of these films 255 is white and 0 black, also while they fade.
static void draw_over(void) {
    const int       below = s_film.top + s_film.reel->height;
    const char16_t* line  = subtitle();
    over_t *const   sub = &s_film.over[0], *const paused = &s_film.over[1];
    sub->height = paused->height = 0;
    if (!jkCutscene_subtitlefont) return;
    memset(row_of(&Video_otherBuf, 0), 0, JKP_MENU_WIDTH * JKP_FILM_HEIGHT);
    if (line) {
        rdRect rect = {10, 0, 620, JKP_FILM_HEIGHT};
        int    height = stdFont_sub_4357C0(jkCutscene_subtitlefont, line, &rect);
        if (height > OVER - 4) height = OVER - 4;
        // Below the picture when it fits there, else as low as it goes.
        const int room = JKP_FILM_HEIGHT - below - height;
        rect.y         = JKP_FILM_HEIGHT - height - (room > 2 ? room / 2 : 1);
        rect.height    = height;
        sub->y         = rect.y - 1;
        sub->height    = JKP_FILM_HEIGHT - sub->y;
        stdFont_Draw3(&Video_otherBuf, jkCutscene_subtitlefont, rect.y, &rect, 1, line, 0);
    }
    if (jkCutscene_55AA54) {
        paused->y      = s_film.top + 6;
        paused->height = 24;
        stdFont_Draw4(&Video_otherBuf, jkCutscene_subtitlefont, 0, paused->y + 1, JKP_MENU_WIDTH, 22, 3,
                      jkStrings_GetUniStringWithFallback("GUI_PAUSED"), 0);
    }
    for (int i = 0; i < 2; i++) {
        for (int y = 1; y < s_film.over[i].height - 1; y++) {
            uint8_t* p = row_of(&Video_otherBuf, s_film.over[i].y + y);
            for (int x = 1; x < JKP_MENU_WIDTH - 1; x++) {
                if (p[x] < 2) continue;
                p[x] = 255;
                for (int dy = -JKP_MENU_WIDTH; dy <= JKP_MENU_WIDTH; dy += JKP_MENU_WIDTH)
                    for (int dx = -1; dx <= 1; dx++) p[x + dy + dx] |= !p[x + dy + dx];
            }
        }
    }
}

static void lay_over(void) {
    for (int i = 0; i < 2; i++) {
        const over_t* o = &s_film.over[i];
        if (!o->height) continue;
        const int bytes = o->height * JKP_MENU_WIDTH;
        uint32_t* to    = (uint32_t*)row_of(&Video_menuBuffer, o->y);
        memcpy(o->under, to, bytes);
        const uint32_t* from = (const uint32_t*)row_of(&Video_otherBuf, o->y);
        for (const uint32_t* end = from + bytes / 4; from < end; from++, to++) {
            if (!*from) continue; // most of it
            const uint8_t* a = (const uint8_t*)from;
            uint8_t*       b = (uint8_t*)to;
            for (int k = 0; k < 4; k++)
                if (a[k]) b[k] = a[k] == 1 ? 0 : 255;
        }
    }
    s_film.laid = true;
}

// The decoder needs the picture as it left it.
static void take_off(void) {
    if (!s_film.laid) return;
    for (int i = 0; i < 2; i++) {
        const over_t* o = &s_film.over[i];
        if (o->height) memcpy(row_of(&Video_menuBuffer, o->y), o->under, o->height * JKP_MENU_WIDTH);
    }
    s_film.laid = false;
}

static void draw_below(void) {
    const char16_t* line  = subtitle();
    const int       below = s_film.top + s_film.reel->height;
    jkCutscene_rect1      = (rdRect){10, below + 2, 620, JKP_FILM_HEIGHT - below - 2};
    clear(below, JKP_FILM_HEIGHT - below);
    if (line && jkCutscene_subtitlefont) stdFont_Draw3(&Video_menuBuffer, jkCutscene_subtitlefont, below + 2, &jkCutscene_rect1, 1, line, 0);
    if (jkCutscene_55AA54) text(JKP_FILM_HEIGHT - 22, 22, jkStrings_GetUniStringWithFallback("GUI_PAUSED"));
}

static void show(void) {
    if (s_film.under) take_off();
    if (s_film.paint) {
        if (s_film.under) draw_over();
        else draw_below();
        jkCutscene_dword_55AA50 = jkCutscene_dword_55B750;
        s_film.paint            = false;
    }
    if (s_film.under) lay_over();
    if (Video_menuBuffer.format.width == JKP_MENU_WIDTH && Video_menuBuffer.format.height == JKP_MENU_HEIGHT)
        jkp_show_menu(stdDisplay_VBufferGetPixels(&Video_menuBuffer), JKP_FILM_HEIGHT, s_film.reel->palette);
}

static void heard(const int16_t* sound, int frames, int channels) {
    if (jkp_film_stream.ring) jkp_stream_put(&jkp_film_stream, sound, frames, channels);
}

int jkCutscene_sub_421310(char* path) {
    if (!path || jkPlayer_setDisableCutscenes) return 1; // the next turn finds no film, and goes on
    sithSoundMixer_StopSong();
    stdMci_Stop();
    jkCutscene_CleanReset();
    char name[256];
    jkp_path(name, sizeof(name), path);
    const char* dot = strrchr(name, '.');
    s_film.mots     = dot && !strcasecmp(dot, ".san");
    s_film.reel     = s_film.mots ? jkp_san_open(name) : jkp_smk_open(name);
    jkp_reel_t* const info = s_film.reel;
    if (!info) return 1;
    info->heard = heard;
    jkGui_SetModeMenu(stdDisplay_masterPalette);
    // After a level the engine finds the mode already set, with the level's size.
    if (Video_menuBuffer.format.width < info->width) stdDisplay_SetMode(0, stdDisplay_masterPalette, 1);
    if (Video_menuBuffer.format.width < info->width || info->height > JKP_FILM_HEIGHT ||
        Video_menuBuffer.format.height < JKP_FILM_HEIGHT) {
        jkp_log("film: %dx%d does not fit in %dx%d", info->width, info->height, (int)Video_menuBuffer.format.width,
                (int)Video_menuBuffer.format.height);
        jkCutscene_CleanReset();
        jkGui_SetModeGame();
        return 1;
    }
    clear(0, Video_menuBuffer.format.height);
    s_film.top = jkPlayer_setFullSubtitles ? 0 : (JKP_FILM_HEIGHT - info->height) / 2;
    if (JKP_FILM_HEIGHT - info->height < 60 && Video_otherBuf.format.size == Video_menuBuffer.format.size) {
        s_film.under         = jkp_big_alloc((OVER + 24) * JKP_MENU_WIDTH);
        s_film.over[0].under = s_film.under;
        s_film.over[1].under = s_film.under + OVER * JKP_MENU_WIDTH;
    }
    if (info->rate && jkp_stream_open(&jkp_film_stream, RING)) {
        jkp_stream_reset(&jkp_film_stream, info->rate);
        jkp_film_stream.volume = jkGuiSound_cutsceneVolume;
    }
    s_film.last_ms          = jkp_time_ms();
    jkCutscene_dword_55B750 = jkCutscene_dword_55AA50 = 0;
    jkCutscene_55AA54       = 0;
    jkCutscene_isRendering  = 1;
    Window_AddMsgHandler(jkCutscene_Handler);
    jk_ShowCursor(0);
    jkp_log("FILM %s: %dx%d, %d pictures of %u us, sound %d Hz", path, info->width, info->height, info->pictures,
            (unsigned)info->us, info->rate);
    return 1;
}

int jkCutscene_sub_421410() {
    if (!s_film.reel) return 0;
    if (jkCutscene_isRendering) Window_RemoveMsgHandler(jkCutscene_Handler);
    jkCutscene_isRendering = 0;
    const int n = s_film.next ? s_film.next : 1;
    jkp_log("FILM end: %d pictures, %d shown, %d late; decoded in %d us, at most %d us", s_film.next, s_film.shown,
            s_film.late, (int)(s_film.decode_us / n), (int)s_film.worst_us);
    jkp_audio_lock();
    jkp_film_stream.on = false;
    jkp_audio_unlock();
    // 256 KB that the level needs more.
    jkp_big_free(jkp_film_stream.ring);
    jkp_film_stream.ring = NULL;
    jkCutscene_CleanReset();
    jkGui_SetModeGame();
    jk_ShowCursor(1);
    return 1;
}

static bool due(const jkp_reel_t* info) {
    if (s_film.next == 0) return true;
    const uint32_t wall = jkp_time_ms() - s_film.last_ms;
    if (!info->rate || !jkp_film_stream.ring || s_film.no_clock) return wall * 1000 >= info->us;
    const uint32_t out = __atomic_load_n(&jkp_film_stream.out, __ATOMIC_ACQUIRE);
    s_film.heard += out - s_film.out_seen;
    s_film.out_seen = out;
    if (s_film.heard * 1000000 / info->rate >= (int64_t)s_film.next * info->us) return true;
    if (wall * 1000 < info->us) return false;
    if (jkp_stream_left(&jkp_film_stream) < 2) {
        // No sound left, and it is not late: the film has a silent part. It
        // counts as heard, or the picture would wait for the sound after it.
        s_film.heard = (int64_t)s_film.next * info->us * info->rate / 1000000;
        return true;
    }
    return s_film.no_clock = wall > 500 + info->us / 1000;
}

// One turn of the film. True: it is over.
int jkCutscene_smack_related_loops() {
    if (!jkCutscene_isRendering) return 1;
    if (jkCutscene_55AA54 || !g_app_suspended) { // paused, or the window is away
        jkp_nap();
        return 0;
    }
    jkp_reel_t* const info = s_film.reel;
    bool              any  = false;
    // At most four at once: Esc must work on a card that is too slow.
    for (int i = 0; i < 4 && due(info); i++) {
        take_off();
        const int64_t before = jkp_clock_us();
        const bool    more   = info->next(info, (uint8_t*)stdDisplay_VBufferGetPixels(&Video_menuBuffer) +
                                                        s_film.top * Video_menuBuffer.format.rowSize,
                                            Video_menuBuffer.format.rowSize);
        const int     took   = (int)(jkp_clock_us() - before);
        if (!more) { // the caller goes to the next state, which calls jkCutscene_sub_421410
            Window_RemoveMsgHandler(jkCutscene_Handler);
            jkCutscene_isRendering = 0;
            return 1;
        }
        any = true;
        s_film.decode_us += took;
        if (took > s_film.worst_us) s_film.worst_us = took;
        s_film.last_ms = jkp_time_ms();
        s_film.next++;
        if (jkp_film_stream.ring && jkp_film_stream.in) jkp_film_stream.on = true;
        if (info->text != s_film.text) jkCutscene_dword_55B750 = s_film.text = info->text;
        if (jkCutscene_dword_55B750 != jkCutscene_dword_55AA50) s_film.paint = true;
    }
    if (!any) {
        if (!info->ahead || !info->ahead(info)) jkp_nap();
        return 0;
    }
    if (due(info) && ++s_film.not_shown < 4) {
        s_film.late++;
        return 0;
    }
    s_film.not_shown = 0;
    s_film.shown++;
    show();
    return 0;
}

int jkCutscene_PauseShow(int unk) {
    if (!jkCutscene_isRendering) return 1;
    s_film.paint = true;
    show();
    return 1;
}

static void pause_film(void) {
    jkCutscene_55AA54 = !jkCutscene_55AA54;
    jkp_audio_lock();
    jkp_film_stream.on = !jkCutscene_55AA54 && s_film.next > 0;
    jkp_audio_unlock();
    s_film.last_ms = jkp_time_ms();
    jkCutscene_PauseShow(0);
}

// Space holds the film, as upstream. Esc and Enter end it, and nothing else: no
// mouse button and no fire key, which are still held when a level ends.
int jkCutscene_Handler(HWND window, UINT message, WPARAM w, LPARAM l, LRESULT* result) {
    if (message == WM_SETCURSOR) return jk_SetCursor(0), 1;
    if (!jkCutscene_isRendering) return 0;
    if (message == WM_CHAR && w == VK_SPACE) return pause_film(), 0;
    if (message == WM_CHAR && skip_key(w)) {
        jkCutscene_isRendering = 0; // the next turn ends it
        Window_RemoveMsgHandler(jkCutscene_Handler);
        return 1;
    }
    return 0;
}
