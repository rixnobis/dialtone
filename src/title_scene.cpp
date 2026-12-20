#include "title_scene.hh"

#include "fonts.hh"
#include "font/font_renderer.hh"
#include "madnight.hh"
#include "render/renderer.hh"

#include <psyqo/xprintf.h>

static constexpr psyqo::Color c_white = {.r = 255, .g = 255, .b = 255};
static constexpr psyqo::Color c_grey = {.r = 150, .g = 150, .b = 150};
static constexpr psyqo::Color c_amber = {.r = 255, .g = 176, .b = 32};
static constexpr psyqo::Color c_green = {.r = 96, .g = 255, .b = 112};

void TitleScene::start(StartReason reason) {
	Renderer::Instance().SetFogColour({.r = 12, .g = 10, .b = 18});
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

	FontBin* title = fonts::Get(fonts::TITLE);
	FontBin* body = fonts::Get(fonts::BODY);
	if (!title || !body) {
		// a font that did not load: the engine's own 8x16 one still says what to do
		renderer.Clear();
		auto& gpu = renderer.GPU();
		auto* font = renderer.SystemFont();
		font->chainprintf(gpu, {{.x = 104, .y = 60}}, c_amber, "D I A L T O N E");
		font->chainprintf(gpu, {{.x = 112, .y = 192}}, c_white, "Press START");
		return;
	}
	FontRenderer big(title, TextAlignment::CENTRE);
	big.Print("DIALTONE", {{.x = 160, .y = 48}});
	FontRenderer text(body, c_white, TextAlignment::CENTRE, 0);
	text.Print("Cold calls for a corporation you\nnever applied to. Get out.", {{.x = 160, .y = 116}}, c_white);
	text.Print("Press START", {{.x = 160, .y = 192}}, (m_blink & 32) ? c_green : c_grey);
	renderer.Render(deltaTime);
}
