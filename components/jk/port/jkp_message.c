// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// What is said in the levels of Mysteries of the Sith comes as messages at the
// top of the picture, up to 157 characters long. The engine has room for 127,
// cuts them at the edge of the picture, and shows five lines at a time. Here a
// message that is too wide goes on in the next line.
#include "General/stdFont.h"
#include "Main/jkHud.h"
#include "Win95/stdDisplay.h"
#include "globals.h"
#include "jk.h"
#include "jkp_port.h"

// NULL when `text` fits. Else its first line is in `line`, and the rest follows.
const char16_t* jkp_message_break(const char16_t* text, char16_t line[128]) {
    const int width = Video_menuBuffer.format.width - 8;
    if (!jkHud_pMsgFontSft || width < 100) return NULL;
    int end = 0; // of the last word that fits
    for (int i = 0; i < 128; i++) {
        if (text[i] && text[i] != ' ') continue;
        memcpy(line, text, i * sizeof(line[0]));
        line[i] = 0;
        if (i == 127 && text[i]) break;
        if ((int)stdFont_Draw1Width(jkHud_pMsgFontSft, 0, 0, 0x7FFF, line, 0, 1.0f) > width) break;
        if (!text[i]) return NULL;
        end = i;
    }
    if (!end) return NULL; // one long word
    line[end] = 0;
    while (text[end] == ' ') end++;
    return text[end] ? text + end : NULL;
}
