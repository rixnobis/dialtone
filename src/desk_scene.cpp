#include "desk_scene.hh"

#include "book_sim.hh"
#include "desk_layout.hh"
#include "font/font_manager.hh"
#include "fonts.hh"
#include "madnight.hh"
#include "render/lighting.hh"
#include "render/renderer.hh"

#include <EASTL/algorithm.h>
#include <psyqo/gte-kernels.hh>
#include <psyqo/gte-registers.hh>
#include <psyqo/xprintf.h>
#include <stdarg.h>

using namespace psyqo::fixed_point_literals;

// seated at the desk, looking down at the phone
static constexpr psyqo::Vec3 c_eye = {-0.3_ws, -2.0_ws, -1.3_ws};
static constexpr psyqo::Vec3 c_lookAt = {0.0_ws, -0.2_ws, 0.9_ws};
// the engine projects at H = 120 (about 106 degrees across); a desk wants a narrower lens.
// Its visibility check still assumes 120, which only errs towards drawing more
static constexpr uint16_t DESK_PROJECTION = 180;
static constexpr psyqo::FixedPoint<> KEY_TOP = 0.05_ws; // cap height in tools/build_desk.py

void FormatNumber(char* out, const char* digits, uint8_t count) {
	uint8_t o = 0;
	for (uint8_t i = 0; i < BOOK_NUMBER_LENGTH; i++) {
		if (i == 3) {
			out[o++] = '-';
		}
		out[o++] = i < count ? digits[i] : '_';
	}
	out[o] = 0;
}

GameObject* Place(const char* name, const char* mesh, const psyqo::Vec3& pos) {
	auto* object =
		g_madnightEngine.m_gameObjectManager.CreateGameObject(name, pos, {0, 0, 0}, GameObjectTag::ENVIRONMENT);
	if (object) {
		object->SetMesh(mesh);
	}
	return object;
}

void SetMeshIfChanged(GameObject* object, uint8_t& current, uint8_t wanted, const char* const* meshes) {
	if (object && current != wanted) {
		object->SetMesh(meshes[wanted]);
		current = wanted;
	}
}

bool DeskScene::StartDesk(StartReason reason) {
	auto& lighting = Lighting::instance();
	lighting.SetAmbientColour({.r = 128, .g = 128, .b = 128});
	Renderer::Instance().SetFogColour(c_bg);
	Renderer::Instance().StartScene();
	psyqo::GTE::write<psyqo::GTE::Register::H, psyqo::GTE::Unsafe>(DESK_PROJECTION);
	Renderer::Instance().SetActiveCamera(&m_camera);

	g_madnightEngine.m_input.setOnEvent([this](auto event) {
		if (event.type == psyqo::AdvancedPad::Event::ButtonPressed && event.pad == psyqo::AdvancedPad::Pad::Pad1a) {
			HandleButton(event.button);
		}
	});

	if (reason != StartReason::Create) {
		return false;
	}

	m_camera.SetPosition(c_eye);
	m_camera.LookAt(&c_lookAt);
	return true;
}

void DeskScene::DrawKeyDigits(void) {
	// the camera never moves, but the projection is cheap enough to redo every frame and then it
	// follows any change to the camera or the layout for free
	auto& gpu = g_madnightEngine.gpu();
	psyqo::GTE::writeSafe<psyqo::GTE::PseudoRegister::Rotation>(m_camera.rotationMatrix());
	psyqo::GTE::writeSafe<psyqo::GTE::PseudoRegister::Translation>(psyqo::Vec3{0, 0, 0});
	for (uint8_t i = 0; i < KEY_COUNT; i++) {
		psyqo::Vec3 top = desk::KEYS[i];
		top.y -= KEY_TOP; // the layout gives the bottom of the cap
		psyqo::GTE::writeSafe<psyqo::GTE::PseudoRegister::V0>(top - m_camera.pos());
		psyqo::GTE::Kernels::rtps();
		psyqo::Vertex screen;
		psyqo::GTE::read<psyqo::GTE::Register::SXY2>(&screen.packed);
		m_glyphs.Draw(gpu, c_keys[i / KEYPAD_COLS][i % KEYPAD_COLS], screen, c_ink);
	}
}

void DeskScene::PlaceRow(uint8_t row, int16_t x, int16_t y) {
	m_rows[row].x = x;
	m_rows[row].y = y;
	m_rows[row].text[0] = 0;
}

void DeskScene::SetRow(uint8_t row, psyqo::Color colour, const char* fmt, ...) {
	va_list ap;
	va_start(ap, fmt);
	vsnprintf(m_rows[row].text, ROW_TEXT, fmt, ap);
	va_end(ap);
	m_rows[row].colour = colour;
}

void DeskScene::DrawRows(void) {
	auto& renderer = Renderer::Instance();
	auto& gpu = g_madnightEngine.gpu();
	FontBin* font = fonts::Get(fonts::UI);
	if (!font) {
		// the font did not load: the engine's 8x16 one
		for (const auto& row : m_rows) {
			if (row.text[0]) {
				renderer.SystemFont()->chainprint(gpu, row.text, {{.x = row.x, .y = row.y}}, row.colour);
			}
		}
		return;
	}
	// straight onto the GPU chain, not through the ordering table: the bands over the desk are
	// chained after the 3D, and the text has to go after them
	auto& allocator = renderer.CurrentBumpAllocator();
	auto& tpage = allocator.allocateFragment<psyqo::Prim::TPage>();
	tpage.primitive.attr = font->tpage;
	gpu.chain(tpage);
	const uint16_t* first = font->codepoints;
	const uint16_t* last = first + font->header.glyphCount;
	for (const auto& row : m_rows) {
		int16_t x = row.x;
		for (const char* c = row.text; *c; c++) {
			const uint16_t* it = eastl::binary_search_i(first, last, (uint16_t)(uint8_t)*c);
			if (it == last) {
				continue;
			}
			const auto& glyph = font->glyphs[it - first];
			if (glyph.w) {
				auto& sprite = allocator.allocateFragment<psyqo::Prim::Sprite>();
				sprite.primitive.position = {{.x = int16_t(x + glyph.xOffset), .y = int16_t(row.y + glyph.yOffset)}};
				sprite.primitive.size = {{.w = glyph.w, .h = glyph.h}};
				sprite.primitive.setColor(row.colour);
				sprite.primitive.texInfo = {uint8_t(glyph.u + font->uOffset), uint8_t(glyph.v + font->vOffset),
											font->clut[uint8_t(glyph.plane)]};
				gpu.chain(sprite);
			}
			x += glyph.advance;
		}
	}
}
