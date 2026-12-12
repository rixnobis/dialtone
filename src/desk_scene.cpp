#include "desk_scene.hh"

#include "book_sim.hh"
#include "desk_layout.hh"
#include "madnight.hh"
#include "render/lighting.hh"
#include "render/renderer.hh"
#include "sim.hh"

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

// both games dial seven digits
static_assert(NUMBER_LENGTH == BOOK_NUMBER_LENGTH);

void FormatNumber(char* out, const char* digits, uint8_t count) {
	uint8_t o = 0;
	for (uint8_t i = 0; i < NUMBER_LENGTH; i++) {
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

void DeskScene::SetRow(uint8_t row, psyqo::Color colour, const char* fmt, ...) {
	char text[GAMEPLAY_HUD_ELEMENT_MAX_STR_LEN];
	va_list ap;
	va_start(ap, fmt);
	vsnprintf(text, sizeof(text), fmt, ap);
	va_end(ap);
	m_rows[row]->SetDisplayText(text);
	m_rows[row]->SetColour(colour);
}
