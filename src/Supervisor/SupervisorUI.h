/*
 * ============================================================
 *        APPLE II Emulator for ESP32-TTGO-VGA
 *   (C) 2026 Reinaldo Torres / CoCo Byte Club
 *   https://github.com/reyco2000/ESP32-TTGO-VGA_AppleII_Emulator
 *   Based on codesafe/ESP32-VGA_AppleII_Emulator , co-developed with Claude Code
 *   MIT License
 * ============================================================
 *  File   : SupervisorUI.h
 *  Module : Look and feel of the supervisor menu (interface): the
 *           theme colours, the screen layout, and the frame, row,
 *           list, popup, icon and key-input primitives every
 *           screen is built from. Knows nothing about the Apple.
 * ============================================================
*/

#ifndef SUPERVISOR_UI_H
#define SUPERVISOR_UI_H

#include "fabgl.h"
#include "SupervisorLogic.h"

// Theme. The framebuffer holds 4-bit indices into one 16-entry palette that
// the menu shares with the paused Apple picture around its box. While the
// menu is open that palette is menuPalette (SupervisorUI.cpp): the Apple's
// lores colours with nine entries changed, among them the six a hires
// picture uses, which become the Apple logo's stripe colours. The DAC has two
// bits a channel, so what is displayed is the nearest of 64 colours.
//
// Only these colours may be drawn. FabGL's colour lookup is crude (see
// LoadPalette) and menuPalette is arranged so that exactly these resolve to
// an entry of their own colour; the debug trace reports any that do not.
#define T_INK     fabgl::RGB888(0, 0, 0)         // black: text on white, icon detail
#define T_BG      fabgl::RGB888(28, 116, 205)    // blue: box, lists
#define T_TEXT    fabgl::RGB888(255, 255, 255)   // white: text, tiles, popups
#define T_ACCENT  fabgl::RGB888(0, 0, 170)       // navy: selection, borders
#define T_DIM     fabgl::RGB888(159, 210, 213)   // pale aqua: hints, disabled rows, icon detail
#define T_GREY    fabgl::RGB888(137, 130, 122)   // the one grey
#define T_GREEN   fabgl::RGB888(107, 182, 74)    // Pantone 368
#define T_YELLOW  fabgl::RGB888(253, 185, 36)    // Pantone 123
#define T_ORANGE  fabgl::RGB888(242, 101, 34)    // Pantone 165
#define T_RED     fabgl::RGB888(227, 27, 35)     // Pantone 186
#define T_VIOLET  fabgl::RGB888(158, 40, 181)    // Pantone 253
#define T_BLUE    fabgl::RGB888(0, 160, 223)     // Pantone 299

// Layout, in framebuffer pixels: 640x200, each line drawn twice on a 640x480
// signal, so a pixel is twice as tall as it is wide. Text is the 8x8 font,
// 8 pixels a character (the 80-column look); titles and tile labels draw it
// at double width, 16 pixels a character.
#define SUP_SCREEN_W 640
#define SUP_SCREEN_H 200
#define BOX_X      0                       // the whole screen
#define BOX_Y      0
#define BOX_W      SUP_SCREEN_W
#define BOX_H      SUP_SCREEN_H
#define STRIPE_H   6
#define TITLE_Y    (BOX_Y + 12)
#define HEAD_Y     (BOX_Y + 30)            // first line under the title
#define HINT_Y     (BOX_Y + BOX_H - 20)    // key hints, above the bottom stripes
#define SUP_FONT   (&fabgl::FONT_8x8)      // every piece of text
#define CHAR_W     8                       // SUP_FONT, normal width
#define MENU_ROW_H 16                      // menus: tall enough for an icon
#define LIST_ROW_H 13                      // long file lists: a 12-line icon, a line apart
#define LIST_X     (BOX_X + 8)
#define LIST_W     (BOX_W - 28)
#define POPUP_W    464

namespace SupUI
{

struct Row
{
	char label[40];
	char value[32];
	bool dim;                // a choice that cannot be taken: grey label
};
typedef void (*RowFn)(int idx, Row& row);
typedef int  (*IconFn)(int idx);
typedef void (*HeaderFn)(fabgl::Canvas& cv);

enum Icon
{
	ICON_NONE, ICON_DISK, ICON_HDD, ICON_SETUP, ICON_RESET, ICON_ABOUT,
	ICON_RESUME, ICON_MACHINE, ICON_KEYBOARD, ICON_SERIAL, ICON_CAPTURE,
	ICON_SPEED, ICON_SPIDER, ICON_JOYSTICK, ICON_WIFI, ICON_FOLDER, ICON_FLOPPY, ICON_HDIMAGE
};

extern bool debugOn;         // gates Trace and the serial keys
extern bool serialKeys;      // false while the Super Serial Card owns the port
extern bool closeAll;        // F1 pressed: leave every menu level
// Called while the menu waits for a key, every 10 ms: the HTTP API's
// requests are served from there while the menu is open.
extern void (*idleHook)();
// The palette the menu draws in (the screenshot of an open menu uses it)
extern const uint8_t menuPalette[16][3];

void   Begin(fabgl::Keyboard* keyboard);     // on opening the menu: palette, keys
void   TracePixels();                        // palette indices on screen, for checking
void   FlushSerialKeys();                    // when the serial keys are switched on
SupKey WaitKey();                            // blocks until a key the menu knows
// The same, and also: a printable key or Backspace (8) into *ascii with
// K_NONE (when ascii is given); K_NONE after timeoutMs (0: never).
SupKey WaitKeyEx(int* ascii, uint32_t timeoutMs);
// Set by a list whose rows change by themselves (WiFi status): RunList asks
// it four times a second and repaints when it returns true.
extern bool (*listChanged)();
void   Trace(const char* fmt, ...) __attribute__((format(printf, 1, 2)));

bool Same(fabgl::RGB888 a, fabgl::RGB888 b);
void FillBox(fabgl::Canvas& cv, fabgl::RGB888 c, int x1, int y1, int x2, int y2);
// pen and brush are the caller's; the glyphs fill their background. wide:
// double width, for titles.
void Text(fabgl::Canvas& cv, const fabgl::FontInfo* font, int x, int y, const char* s, bool wide = false);
int  TextW(const fabgl::FontInfo* font, const char* s, bool wide = false);
void TextCentered(fabgl::Canvas& cv, const fabgl::FontInfo* font, int x, int w, int y, const char* s,
                  bool wide = false);

void DrawFrame(fabgl::Canvas& cv, const char* title, const char* hint);
void DrawRowAt(fabgl::Canvas& cv, int x, int y, int w, int textOff, bool compact,
               const Row& r, bool hl, fabgl::RGB888 bg);
void DrawScrollbar(fabgl::Canvas& cv, int y, int h, int top, int visible, int count);

// Icons are drawn from boxes, ellipses and lines on a grid whose cells are
// two pixels wide: 16x12 cells small, 32x26 big. bg is what they sit on and
// fg the text colour there; grey draws the "nothing here" version.
void DrawSmallIcon(fabgl::Canvas& cv, int icon, int x, int y,
                   fabgl::RGB888 fg, fabgl::RGB888 bg, bool grey = false);
void DrawBigIcon(fabgl::Canvas& cv, int icon, int x, int y,
                 fabgl::RGB888 fg, fabgl::RGB888 bg, bool grey = false);

// The CoCo3 emulator's file list icons, ICON_FOLDER, ICON_FLOPPY and
// ICON_HDIMAGE: 16x12 cells, two pixels wide (32x12), or 1.5 pixels wide
// (24x12) when narrow, as in the file list.
void DrawListIcon(fabgl::Canvas& cv, int icon, int x, int y, bool narrow);

// Small window over the current screen: up to two message lines, then the
// options. Returns the chosen option, or -1 on Esc/F1. The caller redraws.
int  Popup(const char* title, const char* msg1, const char* msg2, int count, RowFn rowFn, int selected);
bool Confirm(const char* title, const char* msg1, const char* msg2);   // No first
void Notice(const char* title, const char* msg1, const char* msg2);    // one OK row
// A line of text typed into buf (max characters, NUL after them), shown as
// stars when secret. True on Enter, false on Esc or F1. The caller redraws.
bool TextInput(const char* title, const char* prompt, char* buf, size_t max, bool secret);

// One menu level with an icon on every row. Returns the chosen index, or -1
// on Esc; F1 also returns -1 and sets closeAll. header, if given, draws above
// a list that starts at listY; without it a short list is centred vertically.
int  RunList(const char* title, int count, RowFn rowFn, IconFn iconFn, int selected,
             HeaderFn header = nullptr, int listY = HEAD_Y + 2);

}

#endif
