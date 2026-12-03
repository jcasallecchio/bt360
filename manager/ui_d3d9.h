#ifndef BT360_UI_D3D9_H
#define BT360_UI_D3D9_H

#include <xtl.h>
#include <stdint.h>

/*
 * Native 1280 x 720 (Xbox 360 720p HD) coordinate space.
 * On 4:3 SDTV (640x480), scales uniformly to 0.5x letterboxed at Y=+60
 * so circles, typography, and Xbox Guide icons never stretch.
 */
#define UI_VIRTUAL_W 1280.0f
#define UI_VIRTUAL_H 720.0f

/* Optical font IDs matching manager/ui_atlas.h */
#define UI_FONT_PIVOT    0u /* Segoe UI Light 40px */
#define UI_FONT_TITLE    1u /* Segoe UI Semibold 22px */
#define UI_FONT_BODY     2u /* Segoe UI Regular 18px */
#define UI_FONT_CAPTION  3u /* Segoe UI Semibold 14px */

/* Crisp baked A8 icon IDs matching manager/ui_atlas.h */
#define UI_ICON_ROL_RING     0u
#define UI_ICON_ROL_Q1       1u
#define UI_ICON_ROL_Q2       2u
#define UI_ICON_ROL_Q3       3u
#define UI_ICON_ROL_Q4       4u
#define UI_ICON_BTN_BASE     5u
#define UI_ICON_BTN_GLOSS    6u
#define UI_ICON_BTN_RIM      7u
#define UI_ICON_GAMEPAD      8u
#define UI_ICON_HEADPHONES   9u
#define UI_ICON_SPEAKER      10u
#define UI_ICON_MUTE         11u
#define UI_ICON_BLUETOOTH    12u
#define UI_ICON_USB          13u
#define UI_ICON_RUMBLE       14u
#define UI_ICON_SLIDERS      15u
#define UI_ICON_SEARCH       16u
#define UI_ICON_BATT         17u
#define UI_ICON_BOLT         18u
#define UI_ICON_CHECK        19u
#define UI_ICON_WARN         20u
#define UI_ICON_PAD_XBOX     21u
#define UI_ICON_PAD_PS       22u
#define UI_ICON_PAD_NINTENDO 23u
#define UI_ICON_EARBUDS      24u
#define UI_ICON_SETTINGS     25u
#define UI_ICON_EXIT         26u
#define UI_ICON_QR_GITHUB    27u

/* Full-color RGBA sprites drawn by tools/bake_color_sprites.py (manager/ui_color_atlas.h) */
#define UI_SPRITE_A          0u
#define UI_SPRITE_B          1u
#define UI_SPRITE_X          2u
#define UI_SPRITE_Y          3u
#define UI_SPRITE_ORB        4u

#ifdef __cplusplus
extern "C" {
#endif

BOOL  Ui_Init(VOID);
VOID  Ui_Shutdown(VOID);
BOOL  Ui_IsWidescreen(VOID);

VOID  Ui_BeginFrame(DWORD clearColor);
VOID  Ui_EndFrame(VOID);
VOID  Ui_RequestScreenshot(const char* path); /* saved as BMP at the end of the next frame */

VOID  Ui_SetScissor(float x, float y, float w, float h);
VOID  Ui_ClearScissor(VOID);

VOID  Ui_FillRect(float x, float y, float w, float h, DWORD color);
VOID  Ui_FillGradRect(float x, float y, float w, float h, DWORD colTop, DWORD colBot);
VOID  Ui_FillGradRectH(float x, float y, float w, float h, DWORD colLeft, DWORD colRight);
VOID  Ui_DrawBorder(float x, float y, float w, float h, float thickness, DWORD color);
VOID  Ui_DrawMetroTile(float x, float y, float w, float h, DWORD fillTop, DWORD fillBot, DWORD borderCol, BOOL focused, DWORD focusCol);

VOID  Ui_DrawIcon(UINT iconId, float x, float y, float size, DWORD color);
VOID  Ui_DrawIconRect(UINT iconId, float x, float y, float w, float h, DWORD color);
VOID  Ui_DrawIconExact(UINT iconId, float x, float y, DWORD color);
VOID  Ui_DrawColorSprite(UINT spriteId, float x, float y, float size, DWORD tint);
VOID  Ui_DrawColorPad(float x, float y, float w, float h, DWORD tint); /* CC0 controller drawing (500x358 source) */

VOID  Ui_DrawRoL(float x, float y, float size, int playerIdx, BOOL active, DWORD activeCol, DWORD ringCol);
VOID  Ui_DrawXboxBtn(float x, float y, float size, const char* label, DWORD faceCol);
VOID  Ui_DrawXboxPill(float x, float y, float w, float h, const char* label, DWORD fillCol, DWORD borderCol, DWORD textCol);
VOID  Ui_DrawBattery(float x, float y, uint8_t battInfo, DWORD frameCol, DWORD textCol);

float Ui_MeasureText(UINT fontId, const char* text);
float Ui_GetFontLineHeight(UINT fontId);
VOID  Ui_DrawText(UINT fontId, float x, float y, DWORD color, const char* text);
VOID  Ui_DrawTextF(UINT fontId, float x, float y, DWORD color, const char* fmt, ...);
VOID  Ui_DrawTextCenter(UINT fontId, float cx, float y, DWORD color, const char* text);
VOID  Ui_DrawTextRight(UINT fontId, float rx, float y, DWORD color, const char* text);

#ifdef __cplusplus
}
#endif

#endif /* BT360_UI_D3D9_H */
