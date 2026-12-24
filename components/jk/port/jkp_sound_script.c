// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// Test commands for sound, music and films, in a script (see jkp_engine.c):
//     at 10 song 12 13        play these tracks
//     at 10 film 25a.smk      play a film; the level starts again after it
//     at 40 subtitle 19       in a film: this line of ui/cutStrings.uni
//     at 10 char 27           a typed character for the window: 27 Esc, 32 space
//     at 10 wav name.wav 0.5 1 11025  a sound with this pan, volume and speed
//     at 10 wavstop                   the end of its memory, playing or not
//     at 10 sounds                    what the engine plays now, and from which side
#include <stdlib.h>
#include <string.h>

#include "jkp_port.h"

#include "Devices/sithSound.h"
#include "Devices/sithSoundMixer.h"
#include "Engine/rdCamera.h"
#include "Engine/sithCamera.h"
#include "General/util.h"
#include "Main/jkEpisode.h"
#include "Main/jkMain.h"
#include "Win95/Window.h"
#include "Win95/stdMci.h"
#include "Win95/stdSound.h"
#include "globals.h"
#include "jk.h"

bool jkp_sound_script(const char* command, char* arg) {
    static stdSound_buffer_t* sound;
    if (!strcmp(command, "song")) {
        int from = 0, to = 0;
        if (sscanf(arg, "%d %d", &from, &to) < 2) to = from;
        stdMci_Play(from, to);
    } else if (!strcmp(command, "film")) {
        char name[80];
        snprintf(name, sizeof(name), "video\\%s", arg);
        if (!util_FileExists(name)) return jkp_log("script: no film %s", name), true;
        // As a film before a level: this one, once more.
        jkMain_pEpisodeEnt = jkMain_pEpisodeEnt2 = jkEpisode_GetCurrentEpisodeEntry(&jkEpisode_mLoad);
        jkPlayer_bLoadingSomething               = 0;
        jkMain_SwitchToDebugEpisodeVideo(name);
    } else if (!strcmp(command, "subtitle")) {
        jkCutscene_dword_55B750 = atoi(arg) | 0x80000000;
    } else if (!strcmp(command, "char")) {
        Window_msg_main_handler(g_hWnd, WM_CHAR, atoi(arg), 0);
    } else if (!strcmp(command, "wav")) {
        char  name[64] = "";
        float pan = 0, volume = 1;
        int   rate = 0;
        sscanf(arg, "%63s %f %f %d", name, &pan, &volume, &rate);
        if (sound) stdSound_BufferRelease(sound);
        sound = sithSound_InitFromPath(name);
        if (!sound) return jkp_log("script: no sound %s", name), true;
        stdSound_BufferSetPan(sound, pan);
        stdSound_BufferSetVolume(sound, volume);
        if (rate) stdSound_BufferSetFrequency(sound, rate);
        stdSound_BufferPlay(sound, 0);
    } else if (!strcmp(command, "wavstop")) {
        if (sound) stdSound_BufferRelease(sound);
        sound = NULL;
    } else if (!strcmp(command, "sounds")) {
        for (int i = 0; i < SITH_MIXER_NUMPLAYINGSOUNDS; i++) {
            const sithPlayingSound* p = &sithSoundMixer_aPlayingSounds[i];
            if (!p->sound || !p->pSoundBuf || !(p->flags & SITHSOUNDFLAG_PLAYING)) continue;
            // Where it would be in the picture: x to the right, y away from the eye.
            rdVector3 from, seen;
            rdVector_Sub3(&from, &p->pos, &sithCamera_g_pCurCamera->lookPos);
            rdMatrix_TransformVector34(&seen, &from, &rdCamera_g_pCurCamera->orient);
            jkp_log("PLAYS %-22s flags %06x distance %.2f volume %.2f pan %.2f; in the picture x %.2f y %.2f", p->sound->sound_fname,
                    (unsigned)p->flags, p->distance, p->vol_2,
                    p->flags & SITHSOUNDFLAG_AMBIENT_NOPAN ? 0 : rdVector_Dot3(&sithCamera_g_pCurCamera->orient.rvec, &p->posRelative), seen.x, seen.y);
        }
    } else return false;
    return true;
}
