// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "pax_gfx.h"

/// A whole screen: a title, a text of some lines, and a line at the foot.
/// Without anything of the badge, so that tools/host/message.c can draw it too.
void message_draw(pax_buf_t* fb, const char* title, const char* message, const char* footer);
