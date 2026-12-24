// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
#include "message.h"

#include <stdio.h>
#include <string.h>

#include "pax_fonts.h"
#include "pax_text.h"

void message_draw(pax_buf_t* fb, const char* title, const char* message, const char* footer) {
    pax_background(fb, 0xFF000000);
    pax_draw_text(fb, 0xFFD0A040, pax_font_sky_mono, 24, 40, 28, title);
    float y = 72;
    while (*message != 0) {
        // This font is 13 pixels wide: a longer line goes on in the next one, after a space if there is one.
        enum { WIDEST = 58 };
        char   line[WIDEST + 1];
        size_t length = strcspn(message, "\n");
        if (length > WIDEST) {
            length = WIDEST;
            while (length > 0 && message[length] != ' ') length--;
            if (length == 0) length = WIDEST;
        }
        snprintf(line, sizeof(line), "%.*s", (int)length, message);
        message += length;
        if (*message == '\n' || *message == ' ') message++;
        // What is wrong with the game's files must be seen at once.
        const char* end   = strstr(line, " is ");
        const bool  file  = line[0] == ' ' && end != NULL;
        const bool  there = file && strcmp(end, " is there") == 0;
        pax_draw_text(fb, !file ? 0xFFFFFFFF : there ? 0xFF80C080 : 0xFFFF9050, pax_font_sky_mono, 16, 40, y, line);
        y += 18;
    }
    pax_draw_text(fb, 0xFFA0A0A0, pax_font_sky_mono, 16, 40, pax_buf_get_height(fb) - 40, footer);
}
