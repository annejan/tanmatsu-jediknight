// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// The films (jkCutscene). In place of upstream's Main/jkCutscene.c, which
// keeps the picture in time with doubles and the sound in 32 buffers, and
// needs libsmacker and libsmusher.
//
// The sound is the clock. Each piece of the file has a picture and the sound
// from about a second later; both are decoded when the picture is due, so the
// sound has that second in hand. Every picture must be decoded, but when the
// next one is due already it is not shown.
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
#include "jkp_smk.h"

#define RING (64 * 1024) // frames: 3 s at 22050 Hz, 256 KB, only while a film plays
#ifndef VK_CONTROL
#define VK_CONTROL 0x11
#endif

static struct {
    jkp_smk_t* smk;
    int        next;        // the picture that comes now
    uint32_t   last_ms;     // when the last one came
    int64_t    heard;       // frames of sound, up to `out_seen`
    uint32_t   out_seen;
    bool       no_clock;    // the mixer takes nothing: a codec that did not start
    int        not_shown;   // pictures in a row
    int        shown, late;
    int64_t    decode_us, worst_us;
    bool       paint;       // the text changed
    int        top;         // row of the film's first line: at the top with subtitles, or in the middle
} s_film;

const uint8_t* jkp_film_colours(void) { return s_film.smk ? jkp_smk_palette(s_film.smk) : NULL; }

static bool skip_key(WPARAM key) { return key == VK_ESCAPE || key == VK_RETURN; }

void jkCutscene_CleanReset() {
    jkp_smk_close(s_film.smk);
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

static void show(void) {
    if (s_film.paint) {
        const int   number = jkCutscene_dword_55B750 & 0x7fffffff;
        const bool  wanted = number && number < jkCutscene_strings.numMsgs && (jkCutscene_dword_55B750 < 0 || jkPlayer_setFullSubtitles);
        const int below = s_film.top + jkp_smk_info(s_film.smk)->height;
        jkCutscene_rect1 = (rdRect){10, below + 2, 620, JKP_FILM_HEIGHT - below - 2};
        clear(below, JKP_FILM_HEIGHT - below);
        if (wanted && jkCutscene_subtitlefont)
            stdFont_Draw3(&Video_menuBuffer, jkCutscene_subtitlefont, below + 2, &jkCutscene_rect1, 1, jkCutscene_strings.msgs[number].uniStr, 0);
        if (jkCutscene_55AA54) text(JKP_FILM_HEIGHT - 22, 22, jkStrings_GetUniStringWithFallback("GUI_PAUSED"));
        jkCutscene_dword_55AA50 = jkCutscene_dword_55B750;
        s_film.paint            = false;
    }
    if (Video_menuBuffer.format.width == JKP_MENU_WIDTH && Video_menuBuffer.format.height == JKP_MENU_HEIGHT)
        jkp_show_menu(stdDisplay_VBufferGetPixels(&Video_menuBuffer), JKP_FILM_HEIGHT, jkp_smk_palette(s_film.smk));
}

int jkCutscene_sub_421310(char* path) {
    if (!path || jkPlayer_setDisableCutscenes) return 1; // the next turn finds no film, and goes on
    sithSoundMixer_StopSong();
    stdMci_Stop();
    jkCutscene_CleanReset();
    char name[256];
    jkp_path(name, sizeof(name), path);
    s_film.smk = jkp_smk_open(name);
    if (!s_film.smk) return 1;
    const jkp_smk_info_t* info = jkp_smk_info(s_film.smk);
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
    if (!s_film.smk) return 0;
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

static bool due(const jkp_smk_info_t* info) {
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
    const jkp_smk_info_t* info = jkp_smk_info(s_film.smk);
    bool                  any  = false;
    // At most four at once: Esc must work on a card that is too slow.
    for (int i = 0; i < 4 && due(info); i++) {
        const int64_t before = jkp_clock_us();
        const bool    more   = jkp_smk_next(s_film.smk, (uint8_t*)stdDisplay_VBufferGetPixels(&Video_menuBuffer) +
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
        int            frames;
        const int16_t* sound = jkp_smk_sound(s_film.smk, &frames);
        if (frames && jkp_film_stream.ring) {
            jkp_stream_put(&jkp_film_stream, sound, frames, info->channels);
            jkp_film_stream.on = true;
        }
        uint32_t number;
        if (jkp_smk_text(s_film.smk, &number)) jkCutscene_dword_55B750 = number;
        if (jkCutscene_dword_55B750 != jkCutscene_dword_55AA50) s_film.paint = true;
    }
    if (!any) {
        jkp_nap();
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

// Space holds the film, as upstream. Esc and Enter end it, and so do the
// fire keys: the left mouse button and Ctrl.
int jkCutscene_Handler(HWND window, UINT message, WPARAM w, LPARAM l, LRESULT* result) {
    if (message == WM_SETCURSOR) return jk_SetCursor(0), 1;
    if (!jkCutscene_isRendering) return 0;
    if (message == WM_CHAR && w == VK_SPACE) return pause_film(), 0;
    if ((message == WM_CHAR && skip_key(w)) || message == WM_LBUTTONDOWN || (message == WM_KEYDOWN && w == VK_CONTROL)) {
        jkCutscene_isRendering = 0; // the next turn ends it
        Window_RemoveMsgHandler(jkCutscene_Handler);
        return 1;
    }
    return 0;
}
