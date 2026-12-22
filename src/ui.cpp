#include "ui.hh"

#include "font/font_manager.hh"
#include "madnight.hh"
#include "render/renderer.hh"

#include <EASTL/algorithm.h>
#include <psyqo/primitives/control.hh>
#include <psyqo/primitives/rectangles.hh>
#include <psyqo/primitives/sprites.hh>

namespace ui {

struct Place {
	const char* name;
	uint16_t x, y, clutY;
};
// textures from x 320 (right of the framebuffers), fonts beside the game's others; palettes in the
// 16 free lines between the two framebuffers (y 240..255), at x 0
static constexpr Place c_tex[] = {{"UI/PAGE.TIM", 320, 0, 240}};
static constexpr Place c_fonts[] = {{"FONTS/TEXT.FNT", 832, 0, 241},
									{"FONTS/CASH.FNT", 832, 16, 243},
									{"FONTS/LABEL.FNT", 832, 40, 244},
									{"FONTS/TITLE.FNT", 768, 0, 250},
									{"FONTS/ICON.FNT", 832, 84, 245}};
static constexpr int16_t PAGE_W = 144;
// a texel times 128 is itself
static constexpr psyqo::Color c_asDrawn = {.r = 128, .g = 128, .b = 128};
static constexpr uint8_t ICON_FONT = 4;

void Queue(eastl::vector<LoadQueue>& files) {
	auto add = [&](const Place& p, LoadFileType type) {
		LoadQueue entry;
		entry.name = p.name;
		entry.type = type;
		entry.x = p.x;
		entry.y = p.y;
		entry.clutX = 0;
		entry.clutY = p.clutY;
		files.push_back(entry);
	};
	for (const auto& t : c_tex) {
		add(t, LoadFileType::TEXTURE);
	}
	for (const auto& f : c_fonts) {
		add(f, LoadFileType::FONT);
	}
}

static FontBin* s_fonts[5] = {nullptr};
static void UploadInk(void);
static FontBin* Get(uint8_t index) {
	if (!s_fonts[index]) {
		UploadInk();
		g_madnightEngine.m_fontManager.GetFontFromName(c_fonts[index].name, &s_fonts[index]);
	}
	return s_fonts[index];
}

template <typename P>
static P& Chain(void) {
	return Renderer::Instance().CurrentBumpAllocator().allocateFragment<P>().primitive;
}

static const auto* Find(FontBin* font, uint16_t code) {
	const uint16_t* first = font->codepoints;
	const uint16_t* last = first + font->header.glyphCount;
	const uint16_t* it = eastl::binary_search_i(first, last, code);
	return it == last ? nullptr : &font->glyphs[it - first];
}

// A 2bpp glyph's soft edge is a darker shade of its colour, right on a dark ground and a smear on paper.
// Ink gets palettes of its own, whose edges fade into the page: two lines (one per plane) per ink
static constexpr uint16_t INK_CLUT_Y = 246;
static void UploadInk(void) {
	static uint16_t clut[2 * 2][16];
	static constexpr psyqo::Color inks[2] = {INK, INK_FAINT};
	static constexpr psyqo::Color paper = {.r = 238, .g = 222, .b = 166};
	for (uint8_t ink = 0; ink < 2; ink++) {
		for (uint8_t plane = 0; plane < 2; plane++) {
			for (uint8_t i = 0; i < 16; i++) {
				uint8_t level = (i >> (plane * 2)) & 3;
				auto mix = [&](uint8_t from, uint8_t to) { return uint16_t(from + (int(to) - from) * level / 3) >> 3; };
				clut[ink * 2 + plane][i] = level ? mix(paper.r, inks[ink].r) | mix(paper.g, inks[ink].g) << 5 |
													   mix(paper.b, inks[ink].b) << 10
												 : 0;
			}
		}
	}
	psyqo::Rect region = {.pos = {{.x = 0, .y = INK_CLUT_Y}}, .size = {{.w = 16, .h = 4}}};
	g_madnightEngine.gpu().uploadToVRAM(clut[0], region);
}

static constexpr bool IsIcon(char c) { return uint8_t(c) < 0x20; }
static constexpr uint16_t IconCode(char c) {
	// \x09, \x0a and \x0d are left out of the names so a string never holds a tab or a newline
	uint8_t i = c;
	return 0x20 + (i <= 8 ? i : i <= 0x0c ? i - 2 : i - 3);
}

// the baker widens an outlined glyph by its outline; neighbours share that pixel instead
static constexpr int16_t Advance(Font font, bool icon, int16_t advance) {
	return font == Font::LABEL && !icon && advance ? advance - 1 : advance;
}

int16_t Width(Font font, const char* text) {
	int16_t w = 0;
	for (const char* c = text; *c; c++) {
		FontBin* f = Get(IsIcon(*c) ? ICON_FONT : uint8_t(font));
		const auto* g = f ? Find(f, IsIcon(*c) ? IconCode(*c) : uint8_t(*c)) : nullptr;
		w += g ? Advance(font, IsIcon(*c), g->advance) : 0;
	}
	return w;
}

static int16_t Draw(Font font, const char* text, int16_t x, int16_t y, psyqo::Color colour) {
	auto& allocator = Renderer::Instance().CurrentBumpAllocator();
	auto& gpu = g_madnightEngine.gpu();
	FontBin* page = nullptr;
	for (const char* c = text; *c; c++) {
		bool icon = IsIcon(*c);
		FontBin* f = Get(icon ? ICON_FONT : uint8_t(font));
		const auto* g = f ? Find(f, icon ? IconCode(*c) : uint8_t(*c)) : nullptr;
		if (!g) {
			continue;
		}
		if (g->w) {
			if (f != page) {
				auto& tpage = allocator.allocateFragment<psyqo::Prim::TPage>();
				tpage.primitive.attr = f->tpage;
				gpu.chain(tpage);
				page = f;
			}
			auto& s = allocator.allocateFragment<psyqo::Prim::Sprite>();
			s.primitive.position = {{.x = int16_t(x + g->xOffset), .y = int16_t(y + g->yOffset)}};
			s.primitive.size = {{.w = g->w, .h = g->h}};
			// a 4bpp font brings its own colours: 128 leaves them as they are
			bool faint = colour.packed == INK_FAINT.packed, ink = !icon && (faint || colour.packed == INK.packed);
			bool own = icon || ink || font == Font::CASH || font == Font::TITLE;
			// LABEL's letters are white texels, so half the colour is the colour
			psyqo::Color half = {.r = uint8_t(colour.r / 2 + 1), .g = uint8_t(colour.g / 2 + 1), .b = uint8_t(colour.b / 2 + 1)};
			s.primitive.setColor(own ? c_asDrawn : font == Font::LABEL ? half : colour);
			s.primitive.texInfo = {uint8_t(g->u + f->uOffset), uint8_t(g->v + f->vOffset), f->clut[uint8_t(g->plane)]};
			if (ink) {
				s.primitive.texInfo.clut =
					psyqo::PrimPieces::ClutIndex(0, INK_CLUT_Y + (faint ? 2 : 0) + uint8_t(g->plane));
			}
			gpu.chain(s);
		}
		x += Advance(font, icon, g->advance);
	}
	return x;
}

static int16_t Aligned(Font font, const char* text, int16_t x, Align align) {
	return align == Align::LEFT ? x : x - (align == Align::RIGHT ? Width(font, text) : Width(font, text) / 2);
}

int16_t Text(Font font, const char* text, int16_t x, int16_t y, psyqo::Color colour, Align align) {
	return Draw(font, text, Aligned(font, text, x, align), y, colour);
}

void Rect(int16_t x, int16_t y, int16_t w, int16_t h, psyqo::Color colour, bool semiTrans) {
	auto& r = Renderer::Instance().CurrentBumpAllocator().allocateFragment<psyqo::Prim::Rectangle>();
	r.primitive.position = {{.x = x, .y = y}};
	r.primitive.size = {{.x = w, .y = h}};
	r.primitive.setColor(colour);
	if (semiTrans) {
		r.primitive.setSemiTrans();
	} else {
		r.primitive.setOpaque();
	}
	g_madnightEngine.gpu().chain(r);
}

void Sprite(Tex tex, int16_t x, int16_t y) {
	TimFile* tim = nullptr;
	g_madnightEngine.m_textureManager.GetTextureFromName(c_tex[uint8_t(tex)].name, &tim);
	if (!tim) {
		return;
	}
	auto& allocator = Renderer::Instance().CurrentBumpAllocator();
	auto& tpage = allocator.allocateFragment<psyqo::Prim::TPage>();
	tpage.primitive.attr = g_madnightEngine.m_textureManager.GetTPageAttr(tim);
	g_madnightEngine.gpu().chain(tpage);
	auto& s = allocator.allocateFragment<psyqo::Prim::Sprite>();
	s.primitive.position = {{.x = x, .y = y}};
	s.primitive.size = {{.w = PAGE_W, .h = int16_t(tim->height)}};
	s.primitive.setColor(c_asDrawn);
	s.primitive.texInfo = {0, uint8_t(tim->y & 255), psyqo::PrimPieces::ClutIndex(tim->clutX, tim->clutY)};
	g_madnightEngine.gpu().chain(s);
}
} // namespace ui
