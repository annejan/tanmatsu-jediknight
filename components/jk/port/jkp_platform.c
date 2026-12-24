// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// The engine's platform layer: display, window, input, and the hardware 3D
// layer (std3D), of which only the hooks remain. The engine draws in 8 bits
// with its own software renderer. After src/Platform/Dreamcast.
#include "jkp_port.h"

#include "Engine/rdroid.h"
#include "Main/jkGame.h"
#include "Platform/std3D.h"
#include "Platform/stdControl.h"
#include "Raster/rdZRaster.h"
#include "Win95/Video.h"
#include "Win95/Window.h"
#include "Win95/stdDisplay.h"
#include "jk.h"
#include "jkp_internal.h"
#include "stdPlatform.h"

// --- Display: 8-bit pictures in memory ---

void* stdDisplay_VBufferGetPixels(const tVBuffer* buffer) { return buffer ? buffer->surface_lock_alloc : NULL; }

// The picture that the game draws in stays where it was put first: internal RAM.
static uint8_t* s_picture;
static size_t   s_picture_size;

static void* pixels_alloc(tVBuffer* buffer, size_t size) {
    if (buffer == &Video_menuBuffer) {
        if (!s_picture) {
            uint32_t w = 0, h = 0;
            jkp_video_size(&w, &h);
            s_picture_size = w * h;
            s_picture      = jkp_fast_alloc(s_picture_size, "picture");
        }
        if (s_picture && size == s_picture_size) return s_picture;
    }
    return STD_ALLOC(size);
}

static void pixels_free(void* pixels) {
    if (pixels && pixels != s_picture) STD_FREE(pixels);
}

int stdDisplay_VBufferResize(tVBuffer* buffer, uint32_t width, uint32_t height) {
    if (!buffer || !width || !height) return 0;
    uint32_t bpp = buffer->format.format.bpp ? buffer->format.format.bpp : 8;
    uint32_t row = width * (bpp == 16 ? 2 : 1), size = row * height;
    if (!buffer->surface_lock_alloc || buffer->format.size != size) {
        pixels_free(buffer->surface_lock_alloc);
        buffer->surface_lock_alloc = pixels_alloc(buffer, size);
        if (!buffer->surface_lock_alloc) return 0;
        memset(buffer->surface_lock_alloc, 0, size);
    }
    buffer->format.format.bpp = bpp;
    buffer->format.width      = width;
    buffer->format.height     = height;
    buffer->format.rowWidth   = width;
    buffer->format.rowSize    = row;
    buffer->format.size       = size;
    return 1;
}

int stdDisplay_SetMode(unsigned int mode, const void* palette, int paged) {
    uint32_t w = 640, h = 480; // the menus
    if (jkGame_isDDraw) jkp_video_size(&w, &h);
    stdDisplay_pCurVideoMode                    = &Video_renderSurface[mode];
    stdDisplay_pCurVideoMode->format.format.bpp = 8;
    stdDisplay_pCurVideoMode->format.width      = w;
    stdDisplay_pCurVideoMode->format.height     = h;
    stdDisplay_pCurVideoMode->format.rowWidth   = w;
    stdDisplay_pCurVideoMode->format.rowSize    = w;
    if (!Video_bModeSet) {
        Video_otherBuf.format        = stdDisplay_pCurVideoMode->format;
        Video_menuBuffer.format      = stdDisplay_pCurVideoMode->format;
        Video_otherBuf.format.size   = 0;
        Video_menuBuffer.format.size = 0;
    }
    stdDisplay_VBufferResize(&Video_menuBuffer, w, h);
    stdDisplay_VBufferResize(&Video_otherBuf, w, h);
    if (palette) memcpy(stdDisplay_gammaPalette, palette, 0x300);
    Video_bModeSet = 1;
    return 1;
}

tVBuffer* stdDisplay_VBufferNew(tRasterInfo* format, int surface, int gpu, const void* palette) {
    tVBuffer* out = STD_ALLOC(sizeof(tVBuffer));
    if (!out) return NULL;
    memset(out, 0, sizeof(*out));
    out->format          = *format;
    out->format.rowSize  = format->width * (format->format.bpp == 16 ? 2 : 1);
    out->format.rowWidth = format->width;
    out->format.size     = out->format.rowSize * format->height;
    out->surface_lock_alloc = STD_ALLOC(out->format.size);
    if (!out->surface_lock_alloc) {
        STD_FREE(out);
        return NULL;
    }
    return out;
}

int  stdDisplay_VBufferLock(tVBuffer* buffer) { return buffer && buffer->surface_lock_alloc; }
void stdDisplay_VBufferUnlock(tVBuffer* buffer) {}
void stdDisplay_VBufferFree(tVBuffer* buffer) {
    if (!buffer) return;
    pixels_free(buffer->surface_lock_alloc);
    STD_FREE(buffer);
}

static void show(const char* shot) {
    if (!jkGame_isDDraw) { // a menu
        if (shot) jkp_menu_shot(shot);
        return;
    }
    if (!Video_menuBuffer.surface_lock_alloc) return;
    const uint8_t* rgb = (const uint8_t*)stdDisplay_masterPalette;
    int            w = Video_menuBuffer.format.width, h = Video_menuBuffer.format.height;
    if (shot) jkp_shot(shot, (const uint8_t*)Video_menuBuffer.surface_lock_alloc, w, h, rgb);
    else jkp_show((const uint8_t*)Video_menuBuffer.surface_lock_alloc, w, h, rgb);
}
void jkp_screenshot(const char* name) { show(name); }

int stdDisplay_DDrawGdiSurfaceFlip() {
    jkp_menu_changed();
    return 1;
}

// --- std3D: no 3D hardware ---

int std3D_bReinitHudElements;

int  std3D_Startup() { return 1; }
void std3D_Shutdown() {}
int  std3D_IsReady() { return 1; }
int  std3D_StartScene() { return ++std3D_frameCount; }
int  std3D_EndScene() { return 1; }
void std3D_ResetRenderList() {}
int  std3D_RenderListVerticesFinish() { return 0; }
void std3D_DrawRenderList() {}
int  std3D_SetCurrentPalette(rdColor24* colors, int light) { return 1; }
void std3D_GetValidDimension(unsigned int in_w, unsigned int in_h, unsigned int* out_w, unsigned int* out_h) {
    *out_w = in_w;
    *out_h = in_h;
}
int  std3D_DrawOverlay() { return 0; }
void std3D_UnloadAllTextures() {}
void std3D_AddRenderListTris(rdTri* tris, unsigned int count) {}
void std3D_AddRenderListLines(rdLine* lines, uint32_t count) {}
int  std3D_AddRenderListVertices(D3DVERTEX* vertices, int count) { return 1; }
void std3D_UpdateFrameCount(rdDDrawSurface* texture) {}
int  std3D_PurgeTextureCache(size_t size) { return 0; }
void std3D_PurgeEntireTextureCache() {}
int  std3D_ClearZBuffer() {
    rdZRaster_ClearZBuffer();
    return 1;
}
int  std3D_AddToTextureCache(tVBuffer* buffer, rdDDrawSurface* texture, int alpha, int no_alpha) { return 1; }
void std3D_DrawMenu() { show(NULL); }
void std3D_DrawSceneFbo() {}
void std3D_FreeResources() {}
void std3D_InitializeViewport(rdRect* view) { std3D_rectViewIdk = *view; }
int  std3D_GetValidDimensions(int a, int b, int c, int d) { return 1; }
int  std3D_FindClosestDevice(uint32_t index, int a) { return 0; }
int  std3D_SetRenderList(intptr_t a) { return 1; }
intptr_t std3D_GetRenderList() { return 0; }
int  std3D_CreateExecuteBuffer() { return 1; }
void std3D_PurgeUIEntry(int i, int idx) {}
void std3D_PurgeTextureEntry(int i) {}
void std3D_PurgeBitmapRefs(stdBitmap* bitmap) {}
void std3D_PurgeSurfaceRefs(rdDDrawSurface* texture) {}
void std3D_UpdateSettings() {}
void std3D_Screenshot(const char* path) {}
void std3D_ScreenshotWindow(const char* path) {}
void std3D_ResetUIRenderList() {}
int  std3D_AddBitmapToTextureCache(stdBitmap* texture, int mip, int alpha, int no_alpha) { return 1; }
void std3D_DrawUIBitmap(stdBitmap* b, int mip, flex_t x, flex_t y, rdRect* src, flex_t scale, int alpha) {}
void std3D_DrawUIClearedRect(uint8_t color, rdRect* dst) {}
int  std3D_HasAlpha() { return 1; }
int  std3D_HasModulateAlpha() { return 1; }
int  std3D_HasAlphaFlatStippled() { return 1; }
uint32_t std3D_SyncVBuffer(tVBuffer* buffer) { return 0; }
void std3D_ReleaseVBuffer(tVBuffer* buffer) {}
int  std3D_HasOffscreenCanvas(void) { return 0; }
void std3D_SetOffscreenCanvas(rdCanvas* canvas) {}
int  std3D_RecordVBufferComposite(tVBuffer* dst, tVBuffer* src, int x, int y, const rdRect* rect) { return 0; }
void std3D_InvalidateVBufferComposite(tVBuffer* dst, const rdRect* rect) {}
const std3DCaps* std3D_GetCaps(void) {
    static const std3DCaps caps = {0, 0, 0, 0, 1024};
    return &caps;
}

// --- Window ---

int Window_lastXRel, Window_lastYRel, Window_lastSampleMs;
int Window_bMouseLeft, Window_bMouseRight, Window_mouseWheelX, Window_mouseWheelY;

int  Window_DefaultHandler(HWND wnd, UINT msg, WPARAM w, LPARAM l, void* unused) { return 0; }
int  Window_ShowCursorUnwindowed(int show_it) { return stdControl_ShowMouseCursor(show_it); }
int  Window_MessageLoop() { return jkp_menu_turn(); }
void Window_SdlUpdate() {}
void Window_SdlVblank() {}

// --- Input: from the test script, or the badge's keyboard ---

uint8_t jkp_keys[256];

int  stdControl_Startup() {
    memset(stdControl_aKeyInfo, 0, sizeof(stdControl_aKeyInfo));
    stdControl_bStartup = 1;
    return 1;
}
void stdControl_Shutdown() { stdControl_bStartup = 0; }
int  stdControl_Open() {
    stdControl_bOpen = 1;
    return 1;
}
int  stdControl_Close() {
    stdControl_bOpen = 0;
    return 1;
}
void stdControl_Flush() {}
void stdControl_SetActivation(int active) { stdControl_bControlsActive = active; }
int stdControl_ShowMouseCursor(int show_it) {
    static int state;
    return state += show_it ? 1 : -1;
}
void stdControl_ToggleMouse() {}
void stdControl_ShowSystemKeyboard() {}
void stdControl_HideSystemKeyboard() {}
BOOL stdControl_IsSystemKeyboardShowing() { return 0; }
void stdControl_ReadMouse() {}

void stdControl_ReadControls() {
    if (!stdControl_bControlsActive) return;
    stdControl_bControlsIdle = 1;
    stdControl_curReadTime   = stdPlatform_GetTimeMsec();
    stdControl_readDeltaTime = stdControl_curReadTime - stdControl_lastReadTime;
    stdControl_updateKHz     = stdControl_readDeltaTime ? 1.0f / (float)stdControl_readDeltaTime : 1.0f;
    stdControl_updateHz      = stdControl_updateKHz * 1000.0f;
    for (int i = 0; i < 256; i++) stdControl_UpdateKeyState(i, jkp_keys[i], stdControl_curReadTime);
    stdControl_lastReadTime = stdControl_curReadTime;
}

// --- The rest ---

void jkGuiDisplay_Startup() {}
void jkGuiDisplay_Shutdown() {}
int  jkGuiDisplay_Show() { return 0; }
void jkGuiDisplay_sub_4149C0() {}

void stdPlatform_PrintHeapStats() {}
int  jkGuiMultiTally_Show(int a) { return 0; }

// No settings files yet: every question gets the engine's default.
typedef void (*json_callback_t)(const char*, const char*, void*);
int    stdJSON_SaveInt(const char* f, const char* k, int v) { return 1; }
int    stdJSON_SaveFloat(const char* f, const char* k, flex_t v) { return 1; }
int    stdJSON_GetInt(const char* f, const char* k, int v) { return v; }
flex_t stdJSON_GetFloat(const char* f, const char* k, flex_t v) { return v; }
int    stdJSON_SaveBool(const char* f, const char* k, int v) { return 1; }
int    stdJSON_GetBool(const char* f, const char* k, int v) { return v; }
int    stdJSON_SaveBytes(const char* f, const char* k, uint8_t* data, uint32_t size) { return 1; }
int    stdJSON_GetBytes(const char* f, const char* k, uint8_t* data, uint32_t size) { return 1; }
int    stdJSON_SetString(const char* f, const char* k, const char* v) { return 1; }
int    stdJSON_GetString(const char* f, const char* k, char* out, int size, const char* v) {
    if (out && size > 0) snprintf(out, size, "%s", v ? v : "");
    return 1;
}
int stdJSON_SetWString(const char* f, const char* k, const char16_t* v) { return 1; }
int stdJSON_GetWString(const char* f, const char* k, char16_t* out, int size, const char16_t* v) {
    if (!out || size <= 0) return 1;
    int i = 0;
    for (; v && v[i] && i < size - 1; i++) out[i] = v[i];
    out[i] = 0;
    return 1;
}
int stdJSON_IterateKeys(const char* f, json_callback_t callback, void* ctx) { return 1; }
int stdJSON_EraseKey(const char* f, const char* k) { return 1; }
int stdJSON_EraseAll(const char* f) { return 1; }

void stdUpdater_StartupCvars() {}
int  stdUpdater_CheckForUpdates() { return 0; }
void stdUpdater_GetUpdateText(char16_t* out, size_t size) {}
void stdUpdater_DoUpdate() {}
void stdHttp_Startup() {}
void stdHttp_Shutdown() {}
void InstallHelper_SetCwd() {}
int  InstallHelper_GetLocalDataDir(char* out, size_t size, int go) { return 0; }
