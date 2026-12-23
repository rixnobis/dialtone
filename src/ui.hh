#pragma once

#include "helpers/load_queue.hh"

#include <EASTL/vector.h>
#include <psyqo/primitives/common.hh>

// The 2D layer: proportional text, icons and the UI's textures, chained in call order straight onto the
// GPU, so it lands on top of the 3D and of whatever was drawn before it.
namespace ui {
// TEXT is ink for paper; LABEL is the same face with a black outline, for text over the scene; CASH is
// big gold digits and TITLE the logo's capitals, both in their own colours
enum class Font : uint8_t { TEXT, CASH, LABEL, TITLE };
enum class Align : uint8_t { LEFT, CENTRE, RIGHT };
enum class Tex : uint8_t { PAGE };

// icons, usable inside any string as one character (assets/FONTS/ICON.FNT, tools/make_icons.py)
#define UI_CROSS "\x01"
#define UI_CIRCLE "\x02"
#define UI_SQUARE "\x03"
#define UI_TRIANGLE "\x04"
#define UI_L1 "\x05"
#define UI_R1 "\x06"
#define UI_L2 "\x07"
#define UI_R2 "\x08"
#define UI_SELECT "\x0b"
#define UI_START "\x0c"
#define UI_RING "\x0e"
#define UI_SOLD "\x0f"
#define UI_NOSALE "\x10"
#define UI_DUD "\x11"
#define UI_BOSS "\x12"
#define UI_ARROW "\x13"
#define UI_SLASH "\x14"

static constexpr psyqo::Color INK = {.r = 44, .g = 36, .b = 40};
static constexpr psyqo::Color INK_FAINT = {.r = 140, .g = 118, .b = 90};
static constexpr psyqo::Color PAPER = {.r = 248, .g = 236, .b = 190};
static constexpr psyqo::Color SHADOW = {.r = 14, .g = 8, .b = 10};

void Queue(eastl::vector<LoadQueue>& files);
int16_t Width(Font font, const char* text);
// returns the x after the text
int16_t Text(Font font, const char* text, int16_t x, int16_t y, psyqo::Color colour, Align align = Align::LEFT);
void Rect(int16_t x, int16_t y, int16_t w, int16_t h, psyqo::Color colour, bool semiTrans = false);
void Sprite(Tex tex, int16_t x, int16_t y);
} // namespace ui
