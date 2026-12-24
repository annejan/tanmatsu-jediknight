// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The badge's text screen (main/message.c) on a PC, as a picture:
//     message <title> <text> <foot> > picture.ppm
#include <stdio.h>
#include <stdint.h>

#include "message.h"

int main(int argc, char** argv) {
    if (argc != 4) return fprintf(stderr, "message <title> <text> <foot> > picture.ppm\n"), 2;
    pax_buf_t fb = {0};
    pax_buf_init(&fb, NULL, 800, 480, PAX_BUF_16_565RGB);
    message_draw(&fb, argv[1], argv[2], argv[3]);
    const uint16_t* pixels = pax_buf_get_pixels(&fb);
    printf("P6\n800 480\n255\n");
    for (int i = 0; i < 800 * 480; i++) {
        putchar((pixels[i] >> 11) << 3);
        putchar((pixels[i] >> 5 & 63) << 2);
        putchar((pixels[i] & 31) << 3);
    }
    return 0;
}
