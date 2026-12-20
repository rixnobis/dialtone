#pragma once

#include <psyqo/advancedpad.hh>
#include <psyqo/scene.hh>

// the boot screen. It also gives the game its randomness: the books are seeded from the frame the
// player presses START, so a new game is never the same twice
class TitleScene final : public psyqo::Scene {
  public:
	explicit TitleScene(psyqo::Scene* game) : m_game(game) {}

  private:
	void start(StartReason reason) override;
	void teardown(TearDownReason reason) override;
	void frame() override;

	psyqo::Scene* m_game;
	bool m_chosen = false;
	uint16_t m_blink = 0;
};
