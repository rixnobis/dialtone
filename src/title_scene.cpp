#include "title_scene.hh"

#include "madnight.hh"
#include "render/renderer.hh"

#include <psyqo/xprintf.h>

static constexpr psyqo::Color c_white = {.r = 255, .g = 255, .b = 255};
static constexpr psyqo::Color c_grey = {.r = 150, .g = 150, .b = 150};
static constexpr psyqo::Color c_amber = {.r = 255, .g = 176, .b = 32};
static constexpr psyqo::Color c_green = {.r = 96, .g = 255, .b = 112};

void TitleScene::start(StartReason reason) {
	Renderer::Instance().StartScene();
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

	renderer.Clear();
	auto& gpu = renderer.GPU();
	auto* font = renderer.SystemFont();
	font->chainprintf(gpu, {{.x = 104, .y = 60}}, c_amber, "D I A L T O N E");
	font->chainprintf(gpu, {{.x = 40, .y = 120}}, c_white, "Cold calls for a corporation you");
	font->chainprintf(gpu, {{.x = 40, .y = 136}}, c_white, "never applied to. Get out.");
	font->chainprintf(gpu, {{.x = 112, .y = 192}}, (m_blink & 32) ? c_green : c_grey, "Press START");
}
