// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// What the engine side of the port (jkp_engine.c, jkp_platform.c and the
// patched engine files) asks from the machine: the badge (jkp_tanmatsu.c) or
// a PC (tools/host/host.c). Included in front of engine headers, so only
// standard types here.
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#ifdef __cplusplus
extern "C" {
#endif

// --- The machine ---
int64_t jkp_clock_us(void);             // real time, to measure with
void    jkp_log(const char* fmt, ...) __attribute__((format(printf, 1, 2)));
void    jkp_fatal(const char* why) __attribute__((noreturn));
void    jkp_show(const uint8_t* pixels, int width, int height, const uint8_t* rgb); // 8 bits, 256 x r g b
void    jkp_shot(const char* name, const uint8_t* pixels, int width, int height, const uint8_t* rgb);
void*   jkp_fast_alloc(size_t size, const char* what); // internal RAM when there is room, else any; zeroed

// --- The engine side ---
typedef struct {
    const char* folder;   // resource/, episode/ and player/ are here
    const char* players;  // instead of player/, for a test run: it must not write in the player's own saves; or NULL
    const char* episode;  // JK1, or JKM of Mysteries of the Sith
    bool        mots;     // Mysteries of the Sith
    const char* level;    // 01narshadda.jkl
    const char* script;   // text of a test script, or NULL
    int         width, height;
    int         step_ms;  // game time for each picture; 0: the real clock
    bool        trace;    // log each file that is opened in an archive
} jkp_config_t;
int  jkp_engine_run(const jkp_config_t* config);
extern jkp_config_t jkp_config;
extern int          jkp_autosave;

uint32_t jkp_time_ms(void);
size_t   jkp_path(char* out, size_t size, const char* path);
bool     jkp_is_loose(const char* path, const char* mode);
void     jkp_error_dialog(const uint16_t* text); // with a script: the end
void     jkp_opened(const char* name);
void     jkp_video_size(uint32_t* width, uint32_t* height);

// How the game's picture fills the panel: the setup's page "Display".
enum { JKP_WIDE, JKP_STRETCHED, JKP_ORIGINAL };
#define JKP_WIDE_WIDTH 400
extern int jkp_picture;

extern int jkp_raster; // 1: port/jkp_ngon.h, 0: upstream's polygons
#ifdef ESP_PLATFORM
#include "esp_attr.h"
#define JKP_HOT IRAM_ATTR __attribute__((noinline))
#else
#define JKP_HOT __attribute__((noinline))
#endif

// --- Where the time goes ---
// Each part counts only its own time: a part that starts inside another one
// stops the other's clock.
enum {
    JKP_OTHER, JKP_GAME, JKP_DRAW, JKP_SCENE, JKP_RASTER, JKP_POV, JKP_HUD, JKP_PRESENT, JKP_PARTS
};
void jkp_perf_push(int part);
void jkp_perf_pop(void);

typedef struct {
    uint32_t faces, spans, tested, written;
} jkp_counters_t;
extern jkp_counters_t jkp_counters;
#ifdef JKP_COUNTERS
#define JKP_COUNT(what, n) (jkp_counters.what += (n))
#else
#define JKP_COUNT(what, n) ((void)0)
#endif

// --- Events: from the devices to the engine ---
typedef enum { JKP_EV_KEY, JKP_EV_CHAR, JKP_EV_MOUSE_MOVE, JKP_EV_MOUSE_BUTTON, JKP_EV_WHEEL, JKP_EV_PAD_AXIS, JKP_EV_PAD_BUTTON } jkp_event_kind_t;
typedef struct { uint8_t kind; bool down; uint16_t code; int16_t x, y; } jkp_event_t; // KEY: DIK_ code; CHAR: Unicode; MOUSE_BUTTON: 0 left, 1 right, 2 middle; PAD_*: index in code, value in x
bool jkp_event_next(jkp_event_t* out);   // the machine: the badge's devices or the PC's script; false when there is none
void jkp_pump(void);                     // engine side: moves the events into the engine, once a picture and in each menu turn

// --- Menus and screens (jkp_screens.c) ---
// Menus, films, credits and the loading screens are 640x480 with a palette of
// their own, and are shown only when they changed.
#define JKP_MENU_WIDTH  640
#define JKP_MENU_HEIGHT 480
struct jkGuiMenu;
#define JKP_FILM_HEIGHT 384 // a film is 640x300 or 640x350: this part of the menus' picture is as wide as the panel
void jkp_show_menu(const uint8_t* pixels, int height, const uint8_t* rgb); // the machine: such a picture, 640 wide, 256 x r g b
void jkp_rest(int ms);                       // the machine: a menu has nothing to do for so long
bool jkp_in_game(void);                      // false: a menu, a film, the credits or a loading screen
bool jkp_menu_event(const jkp_event_t* event); // jkp_pump asks this first; false: the event is for the game
void jkp_menu_key(int dik, bool down);       // a key for the menus, also for a gamepad's buttons
void jkp_menu_changed(void);                 // the menu's picture is new
void jkp_menu_present(void);                 // shows it, when it is new
void jkp_menu_shot(const char* name);
int  jkp_menu_turn(void);                    // Window_MessageLoop: one turn of a menu that waits
void jkp_menu_opened(struct jkGuiMenu* menu); // chooses the first focus
void jkp_menu_forget(void);                  // the game goes on: the next menu starts at its first item
void jkp_message_box(const uint16_t* text, const uint16_t* caption);
const char* jkp_item_name(int type);
// jkp_seen.c: what is in view, with fewer walks from room to room.
struct SithSector;
struct SithSurfaceAdjoin;
struct rdClipFrustum;
extern int jkp_seen_on;       // 0, 1; -1: only in Mysteries of the Sith
extern int jkp_seen_left_out; // walks, in this picture
bool jkp_seen_known(struct SithSector* sector, const struct rdClipFrustum* frame, int depth);
void jkp_seen_stopped(const struct SithSurfaceAdjoin* opening, int depth);
void jkp_seen_done(struct SithSector* sector, const struct rdClipFrustum* frame, int depth);

const uint16_t* jkp_message_break(const uint16_t* text, uint16_t line[128]); // jkp_message.c
void jkp_film_missing(const char* path);
void jkp_engine_error(const char* text) __attribute__((noreturn));
void jkp_default_player(uint16_t* name, int size);
bool jkp_offered(const uint16_t* text);      // true, once: this text field has a name that the player did not type or change
void jkp_last_player(uint16_t* name, int size);
void jkp_player_chosen(const uint16_t* name);
void jkp_default_save(uint16_t* name, int size, int saves);
bool jkp_screens_command(const char* command, const char* arg); // a test script's line
// jkp_engine.c
bool jkp_next_turn(void);                    // ends a turn of the test script and starts the next; false: the script quits
void jkp_leave(void) __attribute__((noreturn)); // out of the engine from inside a menu: jkp_engine_run returns

// --- Which game (jkp_choice.c), before the engine starts ---
enum { JKP_GAME_JK, JKP_GAME_MOTS };
enum { JKP_DATA_NONE, JKP_DATA_PART, JKP_DATA_WHOLE };
enum { JKP_FILE_THERE, JKP_FILE_MISSING, JKP_FILE_CUT };
enum { JKP_DATA_FILES = 3 };
typedef struct {
    uint8_t state;                 // JKP_DATA_
    uint8_t file[JKP_DATA_FILES];  // the archives: JKP_FILE_
    bool    films, music;          // the game can do without
} jkp_data_t;
const char* jkp_game_folder(int game); // on the card: jediknight
const char* jkp_game_name(int game);
void jkp_data_look_in(const char* folder, int game, jkp_data_t* data);
int  jkp_data_look(const char* card, jkp_data_t data[2]); // how many games are whole
void jkp_data_text(const jkp_data_t data[2], char* out, size_t size); // what the games need and what is there
int  jkp_script_game(const char* script);  // its line "set game mots"; -1: it has none
int  jkp_choose(const char* card, const jkp_data_t data[2]); // the screen; -1: back to the launcher
// The machine: a 16-bit picture (RGB565). jkp_show_picture comes back when the picture may be changed.
uint16_t* jkp_picture_new(int width, int height);
void      jkp_picture_free(uint16_t* picture);
void      jkp_show_picture(const uint16_t* picture, int width, int height);
extern const uint8_t jkp_arrow[17][12]; // the mouse pointer (jkp_screens.c): 1 is the edge, 2 the inside

// --- Input (jkp_input.c, jkp_binds.c, jkp_script.c; the badge: jkp_keys.c, jkp_usb.c) ---
// WHEEL: notches in y, up is positive. The badge sends no CHAR: jkp_input.c makes the characters from the keys.

// The outer two of the badge's three space bars have key codes of their own:
// those of the keys left and right of the space bar on a Japanese keyboard.
#define JKP_KEY_SPACE_LEFT  0x7B // DIK_NOCONVERT
#define JKP_KEY_SPACE_RIGHT 0x79 // DIK_CONVERT
// PAD_BUTTON's index, in SDL's order; PAD_AXIS's: -32767..32767, right and down are positive.
enum {
    JKP_PAD_A, JKP_PAD_B, JKP_PAD_X, JKP_PAD_Y, JKP_PAD_BACK, JKP_PAD_GUIDE, JKP_PAD_START, JKP_PAD_L3, JKP_PAD_R3,
    JKP_PAD_LB, JKP_PAD_RB, JKP_PAD_UP, JKP_PAD_DOWN, JKP_PAD_LEFT, JKP_PAD_RIGHT, JKP_PAD_LT, JKP_PAD_RT, JKP_PAD_BUTTONS
};
enum { JKP_PAD_LX, JKP_PAD_LY, JKP_PAD_RX, JKP_PAD_RY, JKP_PAD_AXES };

void  jkp_input_quit(void);              // from any task: the engine stops at its next turn
void  jkp_volume_step(int direction);         // the badge's volume keys: 1 or -1; the part with the sound has it
// jkp_engine.c
bool  jkp_script_command(const char* command, const char* arg, bool after); // jkp_script.c
bool  jkp_script_event(jkp_event_t* out);
void  jkp_script_turn(void);
void  jkp_bind_keyboard(void);           // the default controls, called from the engine
void  jkp_bind_mouse(void);
void  jkp_bind_pad(void);
void  jkp_bind_missing(void);
float jkp_key_as_axis(int key);
// --- Files, settings, saved games (jkp_files.c, jkp_json.c, jkp_parse.c) ---
struct HostServices;
typedef enum { JKP_SAVE_GOOD, JKP_SAVE_MISSING, JKP_SAVE_DAMAGED } jkp_save_state_t;

void             jkp_files_start(void);                      // once, before the engine
const char*      jkp_data_missing(void);                     // the first of the game's archives that is not there, or NULL
void             jkp_file_report(const char* what);          // what was read since the last report, in the log
bool             jkp_write_ok(void);                         // did the last written file reach the card?
jkp_save_state_t jkp_save_check(const char* path);           // reads the whole file
intptr_t         jkp_open_save_header(const char* path);     // like fileOpen, but only the header is there
void             jkp_settings_turn(void);                    // each picture and menu turn: writes changed settings
void             jkp_settings_write(void);                   // now: before the end
void             jkp_files_close(void);                      // any task, before a restart: waits for a write that is busy
void             jkp_settings_forget(const char* folder);    // a player who is deleted
bool             jkp_files_command(const char* command, const char* arg); // script: save, load, level, die (jkp_tour.c)
void             jkp_tour_line(const char* line);                         // script: "tour"
bool             jkp_tour_turn(int took_us);                              // after each picture; false: the end
void             jkp_heap(uint32_t* used, uint32_t* peak);                // the machine: bytes; peak since the last call

// For the patched engine files.
void        jkp_file_services(struct HostServices* services);
void        jkp_file_damaged(const char* path, const char* what) __attribute__((noreturn));
void        jkp_archive_unopened(const char* path);
void        jkp_archive_entry(intptr_t file, uint32_t offset, int32_t size, char* name, size_t room);
bool        jkp_archive_holds(intptr_t file, uint32_t offset, uint32_t count, uint32_t size);
void*       jkp_archive_whole(intptr_t file, uint32_t position, uint32_t size, void** base);
void*       jkp_text_handle(intptr_t file);
const char* jkp_text_here(void* handle, size_t* left);
void        jkp_text_skip(void* handle, size_t bytes);
size_t      jkp_text_line(void* handle, char* out, size_t room, int* lines);
int         jkp_split(char* line, char** args, int most);
void        jkp_lower(char* text);
// --- Sound, music and films (jkp_audio.h has the inside) ---
void jkp_sound_turn(void);  // machine: after each step of the clock; the PC mixes here, the badge in a task
void jkp_sound_end(void);   // machine: the program ends
void jkp_audio_stop(void);  // machine: silence, before a restart
void jkp_nap(void);         // machine: a few ms for the others
const uint8_t* jkp_film_colours(void); // of the film that plays, or NULL
bool jkp_sound_script(const char* command, char* arg); // engine side: commands of the test script
bool jkp_sound_is_file(const char* name);              // for stdGob: the worker reads these
struct jkp_sound;
int  jkp_sound_fetch(struct jkp_sound* sound, int fd, void* buffer, int bytes); // for sithSound

#ifdef __cplusplus
}
#endif
