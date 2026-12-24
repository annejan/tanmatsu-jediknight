// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// Test commands for sound, music and films, in a script (see jkp_engine.c):
//     at 10 song 12 13        play these tracks
//     at 10 film 25a.smk      play a film; the level comes back after it
//     at 10 char 27           a typed character for the window: 27 Esc, 32 space
//     at 10 wav name.wav 0.5  a sound of the game with this pan
#include <stdlib.h>
#include <string.h>

#include "jkp_port.h"

#include "Devices/sithSound.h"
#include "Main/jkMain.h"
#include "Main/jkSmack.h"
#include "Win95/Window.h"
#include "Win95/stdMci.h"
#include "Win95/stdSound.h"
#include "globals.h"
#include "jk.h"

bool jkp_sound_script(const char* command, char* arg) {
    if (!strcmp(command, "song")) {
        int from = 0, to = 0;
        if (sscanf(arg, "%d %d", &from, &to) < 2) to = from;
        stdMci_Play(from, to);
    } else if (!strcmp(command, "film")) {
        snprintf(jkMain_aLevelJklFname, 128, "resource/video/%s", arg);
        jkSmack_stopTick     = 1;
        jkSmack_nextGuiState = JK_GAMEMODE_VIDEO2;
    } else if (!strcmp(command, "char")) {
        Window_msg_main_handler(g_hWnd, WM_CHAR, atoi(arg), 0);
    } else if (!strcmp(command, "wav")) {
        static stdSound_buffer_t* sound;
        char                      name[64] = "";
        float                     pan      = 0;
        sscanf(arg, "%63s %f", name, &pan);
        if (sound) stdSound_BufferRelease(sound);
        sound = sithSound_InitFromPath(name);
        if (!sound) return jkp_log("script: no sound %s", name), true;
        stdSound_BufferSetPan(sound, pan);
        stdSound_BufferPlay(sound, 0);
    } else return false;
    return true;
}
