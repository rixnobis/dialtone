#pragma once

#include "helpers/load_queue.hh"

#include <EASTL/vector.h>

struct FontBin;

// The game's FONTBIN fonts (assets/FONTS, baked by tools/make_fonts.sh), each with its own place
// in VRAM. Free VRAM starts right of the 320-wide framebuffers; the engine's system font sits at
// 960,256 and the keypad glyphs at 960,320.
namespace fonts {
// big outlined title lettering, 4bpp with its own palette
inline constexpr const char* TITLE = "FONTS/TITLE.FNT";
// fixed-width UI text, 1bpp, tinted per print
inline constexpr const char* UI = "FONTS/UI.FNT";
// proportional body text, 1bpp, tinted per print
inline constexpr const char* BODY = "FONTS/BODY.FNT";

void Queue(eastl::vector<LoadQueue>& files);
// after the load: null for a font that did not load
FontBin* Get(const char* name);
} // namespace fonts
