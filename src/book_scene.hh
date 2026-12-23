#pragma once

#include "backdrop.hh"
#include "book_sim.hh"
#include "desk_scene.hh"
#include "key_glyphs.hh"
#include "save.hh"
#include "musak.hh"
#include "tones.hh"
#include "voice_lines.hh"

#include "render/camera.hh"
#include "ui/hud/gameplay_hud.hh"

#include <psyqo/advancedpad.hh>
#include <psyqo/fragments.hh>
#include <psyqo/primitives/rectangles.hh>
#include <psyqo/scene.hh>

class GameObject;

// Phone books mode: the same desk and phone, a line board, the phone books you own and the
// autodialer's box, the book you are working as a panel on the right (TRIANGLE)
class BookScene final : public DeskScene, public BookListener {
	void start(StartReason reason) override;
	void teardown(TearDownReason reason) override;
	void frame() override;

	// BookListener
	void OnDigit(uint8_t line, char digit) override;
	void OnRing(uint8_t line) override;
	void OnDead(uint8_t line) override;
	void OnHangUp(uint8_t line) override;
	void OnSold(uint8_t line) override;
	void OnIncoming(Incoming who, IncomingEvent event) override;
	void OnBookDone(uint8_t book) override;
	void OnBookGiven(uint8_t book) override;
	void OnNote(void) override;
	void OnNoteAnswered(void) override;
	void SpeakSceneRow(uint8_t row);
	bool HoldPickUp(uint8_t line) override;
	bool HoldTalk(uint8_t line) override;
	bool HoldInsider(void) override { return g_voiceLines.Speaking(); }
	bool RoomBusy(void) override { return g_voiceLines.Live() || g_voiceLines.Speaking() || m_save.Writing(); }

	static constexpr uint8_t PANEL_ENTRIES = 8;
	static constexpr uint8_t SHOP_MAX = BookSim::SHOP_ENTRIES + BOOK_COUNT;

	void CreateDesk(void);
	void UpdateDesk(void);
	void HandleButton(psyqo::AdvancedPad::Button button) override;
	void HandleShopButton(psyqo::AdvancedPad::Button button);
	void HandleMenuButton(psyqo::AdvancedPad::Button button);
	void HandlePromoButton(psyqo::AdvancedPad::Button button);
	void MovePanel(int8_t step);
	void JumpToUncalled(void);
	void UpdateShop(uint32_t deltaTime);
	void UpdateMenu(uint32_t deltaTime);
	void UpdatePromo(void);
	void UpdateNoteScene(void);
	void StopTones(void);
	void DrawReadout(void);
	void DrawTarget(int16_t x, int16_t y, uint32_t deltaTime);
	void DrawHud(uint32_t deltaTime);
	void DrawPage(void);
	void DrawIntro(void);
	void Demo(uint32_t deltaTime);
	void TickClock(void);
	void SaveNow(void);
	void RequestSave(void) { m_savePending = true; }
	void Toast(uint16_t ticks, const char* fmt, ...);
	bool AnswerPhone(void); // false with nobody ringing
	uint8_t InsiderBeat(uint8_t call) const;
	void SupervisorSays(bool now);
	void InsiderSays(uint8_t beat, bool now);
	void DeskSays(uint8_t book, bool now);
	bool HasNote(uint8_t book) const; // a note on the book's last page
	bool NoteWaiting(void) const;
	const char* NextStep(bool page) const; // with nothing left to dial, the key that moves the game on; else null
	void DrawNote(uint8_t book, int16_t x, int16_t y);
	void UpdateEndScene(void);
	VoiceLines::Tier CallerTier(uint8_t book) const;
	void Banner(uint16_t ticks, psyqo::Color colour, const char* top, const char* bottom);
	uint8_t PanelCount(void) const; // entries in the panel's book, plus the note once it is there
	uint8_t ShopCount(void);		// fills m_shopItems: the fixed items, then the books for sale
	bool ShopCategoryAffordable(uint8_t cat) const;
	bool NeedsBook(void) const;
	static constexpr uint8_t SHOP_CATS = 3;
	bool LineTone(uint8_t line, Tones::Cue cue);
	bool Audible(uint8_t line) const; // the hand line, and the one autodialer call its readout shows
	void AfterPromotion(void);

	BookSim m_sim;
	Backdrop m_backdrop;
	uint16_t m_backdropOf = 0; // which set of still objects the backdrop shows, 0 for none yet
	uint16_t m_stillSet = 0;
	void ShowStill(bool shown);
	void ShowMoving(bool shown);
	GameObject* m_furniture[4] = {nullptr};

	Tones m_tones;
	Musak m_musak;

	GameObject* m_keys[KEY_COUNT] = {nullptr};
	uint8_t m_keyMesh[KEY_COUNT] = {0};
	GameObject* m_handset = nullptr;
	bool m_handsetUp = false;
	GameObject* m_lamps[BOOK_MAX_LINES] = {nullptr};
	uint8_t m_lampMesh[BOOK_MAX_LINES] = {0};
	GameObject* m_stack[BOOK_COUNT] = {nullptr};
	GameObject* m_done[BOOK_COUNT] = {nullptr};
	GameObject* m_autobox = nullptr;
	GameObject* m_lampAuto = nullptr;
	uint8_t m_lampAutoMesh = 0;

	uint8_t m_cursorX = 0, m_cursorY = 0;
	char m_lastKey = 0;
	uint8_t m_keyFlash = 0;
	uint16_t m_toneStop[2] = {0, 0}; // a dud's fast busy stops when this runs out
	static constexpr uint16_t DUD_TONE_TICKS = 90;
	static constexpr uint16_t CLEAR_HOLD_TICKS = 60;
	uint16_t m_flashTimer = 0;

	bool m_intro = true;
	bool m_panel = false;
	uint16_t m_squareHold = 0; // ticks Square has been held with the book open; a second clears the list
	uint8_t m_panelSel = 0;
	uint8_t m_panelBook = 0;
	bool m_shop = false;
	uint8_t m_shopSel = 0; // within the open category
	uint8_t m_shopCat = 0; // 0 lines, 1 autodialer, 2 books
	uint8_t m_shopItems[SHOP_MAX] = {0}; // < SHOP_ENTRIES: a fixed item, else SHOP_ENTRIES + book
	bool m_menu = false;
	uint8_t m_promo = 0; // 1 a promotion's page, 2 the perks (the transfer has happened), 3 a transfer's page
	uint8_t m_promoSel = 0;

	uint16_t m_toastTimer = 0;
	uint16_t m_captionOf = 0; // which of the supervisor's notices is being captioned, and for how long
	uint16_t m_captionTimer = 0;
	uint16_t m_saidTimer = 0; // how long what the last call came to stays over the phone
	uint8_t m_light = 128; // the office lights, down behind a page of text
	char m_toast[48] = {0};
	uint16_t m_bannerTimer = 0;
	uint8_t m_goalStage = 0xff; // what the target bar last showed: 0 filling, 1 full, 2 promotion ready
	uint16_t m_goalFlash = 0;
	psyqo::Color m_bannerColour;
	char m_banner[2][48] = {{0}};
	Amount m_shownCash;
	bool m_wasPaused = false;
	uint8_t m_ringLine = 0;	 // what the supervisor opens with, picked when he starts to ring
	uint8_t m_letRing = 0;	 // his calls you let ring, in a row
	bool m_wasShort = false; // he has complained about a missed quota before
	uint8_t m_noteBook = 0;	 // the last book finished, with its note
	uint16_t m_saidFor = 0; // ticks into a call with a given pair of lines, for a game without voices

	// the note's call: lines of it appear one by one, then the "to be continued" card
	bool m_noteScene = false;
	uint8_t m_noteStep = 0;
	bool m_endCard = false; // act 4: every line hung up, the dial tone
	uint16_t m_noteTimer = 0;
	uint16_t m_hireTimer = 0; // the chair: ticks until the new hire is on your phone

	BookSaveGame m_save;
	uint32_t m_playSeconds = 0;
	uint32_t m_lastFrame = 0;
	uint32_t m_frameAcc = 0;
	bool m_savePending = false; // saves wait for a natural pause, never an idle timer
	uint32_t m_lastSaveAt = 0;	// play seconds when the last write started
};
