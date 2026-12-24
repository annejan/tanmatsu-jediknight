// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// The setup's page "Display": how the game's picture fills the panel. The
// original's page was for video cards and is not in the engine's source.
//     wide        400x200: sees more at both sides, and takes more time to draw
//     stretched   320x200 over the whole panel: the PPA makes it wider for free
//     original    320x200 in the shape of a 4:3 screen, black at both sides
#include "Gui/jkGUI.h"
#include "Gui/jkGUIDisplay.h"
#include "Gui/jkGUIRend.h"
#include "Gui/jkGUISetup.h"
#include "Platform/wuRegistry.h"
#include "Win95/Window.h"
#include "globals.h"
#include "jk.h"
#include "jkp_port.h"

int jkp_picture = JKP_WIDE;

enum { FIRST = 7, HINT = 0, OK = 10 };

static int choose(jkGuiElement* element, jkGuiMenu* menu, int32_t x, int32_t y, BOOL redraw);

static jkGuiElement s_elements[] = {
    {ELEMENT_TEXT, 0, 0, 0, 3, {0, 410, 640, 20}, 1},
    {ELEMENT_TEXT, 0, 6, "GUI_SETUP", 3, {20, 20, 600, 40}, 1},
    {ELEMENT_TEXTBUTTON, 100, 2, "GUI_GENERAL", 3, {20, 80, 120, 40}, 1, 0, "GUI_GENERAL_HINT"},
    {ELEMENT_TEXTBUTTON, 101, 2, "GUI_GAMEPLAY", 3, {140, 80, 120, 40}, 1, 0, "GUI_GAMEPLAY_HINT"},
    {ELEMENT_TEXTBUTTON, 102, 2, "GUI_DISPLAY", 3, {260, 80, 120, 40}, 1, 0, "GUI_DISPLAY_HINT"},
    {ELEMENT_TEXTBUTTON, 103, 2, "GUI_SOUND", 3, {380, 80, 120, 40}, 1, 0, "GUI_SOUND_HINT"},
    {ELEMENT_TEXTBUTTON, 104, 2, "GUI_CONTROLS", 3, {500, 80, 120, 40}, 1, 0, "GUI_CONTROLS_HINT"},
    {ELEMENT_CHECKBOX, 0, 0, 0, 0, {120, 170, 400, 40}, 1, 0, 0, 0, choose},
    {ELEMENT_CHECKBOX, 0, 0, 0, 0, {120, 220, 400, 40}, 1, 0, 0, 0, choose},
    {ELEMENT_CHECKBOX, 0, 0, 0, 0, {120, 270, 400, 40}, 1, 0, 0, 0, choose},
    {ELEMENT_TEXTBUTTON, 1, 2, "GUI_OK", 3, {440, 430, 200, 40}, 1},
    {ELEMENT_END},
};
static jkGuiMenu s_menu = {s_elements, HINT, 0xFFFF, 0xFFFF, 0xF, 0, 0, jkGui_stdBitmaps, jkGui_stdFonts, 0, 0, "thermloop01.wav", "thrmlpu2.wav"};

// The buffers follow when play starts or goes on: jkMain_SetVideoMode().
static void apply(int picture) {
    jkp_picture       = picture;
    jkp_config.width  = picture == JKP_WIDE ? JKP_WIDE_WIDTH : 320;
    jkp_config.height = 200;
    Window_xSize      = jkp_config.width;
    Window_ySize      = jkp_config.height;
}

// One of the three is on, always. It counts at once: no way to it needs "Ok".
static int choose(jkGuiElement* element, jkGuiMenu* menu, int32_t x, int32_t y, BOOL redraw) {
    for (int i = 0; i < 3; i++) {
        const bool on = element == &s_elements[FIRST + i];
        if (on && (i != jkp_picture || !s_elements[FIRST + i].boxChecked)) {
            wuRegistry_SaveInt("picture", i);
            jkp_log("PICTURE %d", i);
        }
        if (on) apply(i);
        s_elements[FIRST + i].boxChecked = on;
        jkGuiRend_UpdateAndDrawClickable(&s_elements[FIRST + i], menu, 1);
    }
    return 0;
}

void jkGuiDisplay_Startup() {
    static const char16_t* const names[3] = {u"Wide: see more to the left and right", u"Stretched: fill the screen, faster", u"Original: 4:3, black at the sides"};
    jkGui_InitMenu(&s_menu, jkGui_stdBitmaps[JKGUI_BM_BK_SETUP]);
    for (int i = 0; i < 3; i++) s_elements[FIRST + i].wstr = names[i];
    int picture = wuRegistry_GetInt("picture", JKP_WIDE);
    if (!jkp_config.script) apply(picture >= 0 && picture < 3 ? picture : JKP_WIDE); // a script says its size itself
}

void jkGuiDisplay_Shutdown() {}
void jkGuiDisplay_sub_4149C0() {}

int jkGuiDisplay_Show() {
    jkGui_sub_412E20(&s_menu, 100, 104, 102);
    for (int i = 0; i < 3; i++) s_elements[FIRST + i].boxChecked = i == jkp_picture;
    jkGuiSetup_sub_412EF0(&s_menu, 0);
    jkGuiRend_MenuSetReturnKeyShortcutElement(&s_menu, &s_elements[OK]);
    jkGuiRend_MenuSetEscapeKeyShortcutElement(&s_menu, &s_elements[OK]);
    return jkGuiRend_DisplayAndReturnClicked(&s_menu);
}
