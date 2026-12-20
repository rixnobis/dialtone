#include "fonts.hh"

#include "font/font_manager.hh"
#include "madnight.hh"

namespace fonts {

struct Slot {
	const char* name;
	uint16_t x, y, clutX, clutY;
};

// x a multiple of 64 and y % 256 + atlas height <= 256 (one texture page); one CLUT row per plane
// (TITLE 1, the 1bpp fonts 4). The CLUTs sit at x 0, under the second framebuffer (y 256..495):
// engine main at cfa7620 builds each glyph's CLUT with the ClutIndex overload that takes a 16-pixel
// column, so a CLUT uploaded at pixel x is read from column x, which only agrees at x 0
// (madnight#188 fixes that; x 0 stays right after it)
static constexpr Slot c_slots[] = {
	{TITLE, 768, 0, 0, 496},
	{UI, 832, 0, 0, 497},
	{BODY, 832, 32, 0, 501},
};

void Queue(eastl::vector<LoadQueue>& files) {
	for (const auto& slot : c_slots) {
		LoadQueue entry;
		entry.name = slot.name;
		entry.type = LoadFileType::FONT;
		entry.x = slot.x;
		entry.y = slot.y;
		entry.clutX = slot.clutX;
		entry.clutY = slot.clutY;
		files.push_back(entry);
	}
}

FontBin* Get(const char* name) {
	FontBin* font = nullptr;
	g_madnightEngine.m_fontManager.GetFontFromName(name, &font);
	return font;
}

} // namespace fonts
