#include "title_scene.hh"

#include "madnight.hh"
#include "render/renderer.hh"
#include "ui.hh"

#include <psyqo/xprintf.h>

static constexpr psyqo::Color c_white = {.r = 255, .g = 255, .b = 255};
static constexpr psyqo::Color c_amber = {.r = 255, .g = 176, .b = 32};

void TitleScene::start(StartReason reason) {
	Renderer::Instance().SetFogColour({.r = 12, .g = 10, .b = 18});
	Renderer::Instance().StartScene();
	// the title draws no objects. The engine never sets the camera itself, and a console's memory is not zeroed at boot:
	// without this `Render` follows whatever was left there, and crashes
	Renderer::Instance().SetActiveCamera(nullptr);
	g_madnightEngine.m_input.setOnEvent([this](auto event) {
		if (event.type != psyqo::AdvancedPad::Event::ButtonPressed || event.pad != psyqo::AdvancedPad::Pad::Pad1a) {
			return;
		}
		using Button = psyqo::AdvancedPad::Button;
		if (event.button == Button::Cross || event.button == Button::Start) {
			// switched from frame(), not from inside the pad callback
			m_chosen = true;
		}
	});
	printf("DIALTONE: title\n");
}

void TitleScene::teardown(TearDownReason reason) { g_madnightEngine.m_input.setOnEvent(nullptr); }

// the office at night: street light through a blind, slanting across the wall and fading at both ends
static void DrawBlind(void) {
	static constexpr psyqo::Color dark = {.r = 12, .g = 10, .b = 18}, lit = {.r = 74, .g = 52, .b = 40};
	static constexpr int16_t SLATS = 13, PITCH = 19, H = 9, SLANT = 46, X0 = 20, X1 = 190, X2 = 330;
	auto& allocator = Renderer::Instance().CurrentBumpAllocator();
	auto& gpu = g_madnightEngine.gpu();
	for (int16_t i = 0; i < SLATS; i++) {
		int16_t y = i * PITCH - 4;
		auto rise = [&](int16_t x) { return int16_t(y - (x - X0) * SLANT / (X2 - X0)); };
		for (uint8_t half = 0; half < 2; half++) {
			int16_t a = half ? X1 : X0, b = half ? X2 : X1;
			psyqo::Color ca = half ? lit : dark, cb = half ? dark : lit;
			auto& q = allocator.allocateFragment<psyqo::Prim::GouraudQuad>();
			q.primitive.pointA = {{.x = a, .y = rise(a)}};
			q.primitive.pointB = {{.x = b, .y = rise(b)}};
			q.primitive.pointC = {{.x = a, .y = int16_t(rise(a) + H)}};
			q.primitive.pointD = {{.x = b, .y = int16_t(rise(b) + H)}};
			q.primitive.setColorA(ca);
			q.primitive.setColorB(cb);
			q.primitive.setColorC(ca);
			q.primitive.setColorD(cb);
			q.primitive.setOpaque();
			gpu.chain(q);
		}
	}
}

void TitleScene::frame() {
	auto& renderer = Renderer::Instance();
	uint32_t deltaTime = renderer.Process();
	if (deltaTime == 0) {
		return;
	}
	if (m_chosen) {
		printf("DIALTONE: start\n");
		g_madnightEngine.SwitchScene(m_game);
		return;
	}
	m_blink += deltaTime;
#ifdef DIALTONE_DEMO
	m_chosen = m_blink > 300;
#endif

	renderer.Render(deltaTime);
	DrawBlind();
	ui::Text(ui::Font::TITLE, "DIALTONE", 160, 48, c_white, ui::Align::CENTRE);
	ui::Text(ui::Font::LABEL, "Cold calls for a corporation", 160, 108, c_white, ui::Align::CENTRE);
	ui::Text(ui::Font::LABEL, "you never applied to. Get out.", 160, 126, c_white, ui::Align::CENTRE);
	ui::Text(ui::Font::LABEL, UI_START " Start", 160, 192, (m_blink & 32) ? c_amber : c_white, ui::Align::CENTRE);
}
