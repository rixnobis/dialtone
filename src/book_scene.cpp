#include "book_scene.hh"

#include "desk_layout.hh"
#include "madnight.hh"
#include "render/lighting.hh"
#include "render/renderer.hh"
#include "ui.hh"

#include <psyqo/gte-kernels.hh>
#include <psyqo/gte-registers.hh>
#include <psyqo/xprintf.h>
#include <stdarg.h>

using namespace psyqo::fixed_point_literals;
using namespace psyqo::trig_literals;

static constexpr uint16_t WIN_JINGLE_FRAMES = 66;
static constexpr psyqo::Color c_yellow = {.r = 255, .g = 240, .b = 90};
static constexpr psyqo::Color c_ledBack = {.r = 24, .g = 6, .b = 6};
static constexpr psyqo::Color c_led = {.r = 255, .g = 48, .b = 32};
static constexpr psyqo::Color c_ledDim = {.r = 150, .g = 30, .b = 20};

static constexpr psyqo::FixedPoint<> HANDSET_LIFT = 0.25_ws;

// the autodialer's readout: 8 characters of 6 pixels, two rows
static constexpr int16_t LED_W = 8 * KeyGlyphs::GLYPH_W + 6, LED_H = 2 * KeyGlyphs::GLYPH_H + 6;
// text keeps inside these: a television hides the edges
static constexpr int16_t LEFT = 24, RIGHT = 296, MID = 160;
using ui::Align;

// outlined text, formatted; colour tints the letters, never the outline
static int16_t Say(int16_t x, int16_t y, psyqo::Color colour, Align align, const char* fmt, ...) {
	char text[96];
	va_list ap;
	va_start(ap, fmt);
	vsnprintf(text, sizeof(text), fmt, ap);
	va_end(ap);
	return ui::Text(ui::Font::LABEL, text, x, y, colour, align);
}

// opening the office saves only if the last save is at least this old
static constexpr uint16_t OFFICE_SAVE_SECONDS = 30;
static constexpr uint16_t NOTE_LINE_TICKS = 170;
// the chair: how long your phone rings before the new hire is on it
static constexpr uint16_t HIRE_RING_TICKS = 330;

static void Remove(GameObject*& object) {
	if (object) {
		g_madnightEngine.m_gameObjectManager.DestroyGameObject(object);
		object = nullptr;
	}
}

void BookScene::start(StartReason reason) {
	if (!StartDesk(reason)) {
		return;
	}


	CreateDesk();
	m_glyphs.Init(g_madnightEngine.gpu());

	uint32_t seed = g_madnightEngine.gpu().now();
#ifdef DIALTONE_SEED
	seed = DIALTONE_SEED;
#endif
	g_madnightEngine.m_rand.seed(seed);
	m_tones.Init();
	m_musak.Init();
	m_musak.Start();
	g_voiceLines.Seed(seed ^ 0x2433);
	m_sim.Init(&g_madnightEngine.m_rand, this, seed);

	auto status = m_save.Load(m_sim, m_playSeconds);
	switch (status) {
		case SaveSlot::Status::Loaded:
			Toast(240, "Welcome back. The book is open.");
			break;
		case SaveSlot::Status::Fresh:
			Toast(240, "New game, saving to card 1");
			break;
		case SaveSlot::Status::Corrupt:
			Toast(240, "Save damaged: starting over");
			break;
		case SaveSlot::Status::Unformatted:
			Toast(240, "Card 1 unformatted: not saving");
			break;
		default:
			Toast(240, "No memory card: not saving");
			break;
	}
#ifdef DIALTONE_START_CASH
	if (status != SaveSlot::Status::Loaded) {
		m_sim.DebugCash(DIALTONE_START_CASH);
	}
#endif
#ifdef DIALTONE_FIRSTDONE
	if (status != SaveSlot::Status::Loaded) {
		m_sim.DebugFirstDone();
	}
#endif
#ifdef DIALTONE_SMALLBIZ
	// test builds: DIALTONE_SMALLBIZ=BL, B small business books yours, L numbers left in the last
	if (status != SaveSlot::Status::Loaded) {
#ifndef DIALTONE_CATEGORY
#define DIALTONE_CATEGORY 1
#endif
		m_sim.DebugSmallBusiness(DIALTONE_SMALLBIZ / 10, DIALTONE_SMALLBIZ % 10, DIALTONE_CATEGORY);
	}
#endif
#ifdef DIALTONE_PREDIAL
	// test builds: every residential book yours, every number but the last DIALTONE_PREDIAL called
	if (status != SaveSlot::Status::Loaded) {
		m_sim.DebugPredial(DIALTONE_PREDIAL);
	}
#endif
	m_shownCash = m_sim.Cash();
	m_panelBook = m_sim.FirstOwned();
	if (m_sim.Category() == 0 && (m_sim.NoteState() == 1 || m_sim.NoteState() == 2)) {
		// the note is still waiting to be called: the book opens on it
		m_panelBook = RESIDENTIAL_BOOKS - 1;
		m_panelSel = BookSim::c_books[m_panelBook].entries;
	}
	m_lastFrame = g_madnightEngine.gpu().getFrameCount();
	m_lastSaveAt = m_playSeconds;
	printf("DIALTONE: books ready\n");
}

void BookScene::teardown(TearDownReason reason) {
	g_madnightEngine.m_input.setOnEvent(nullptr);
	m_musak.Stop();
	g_voiceLines.Stop();
}

void BookScene::CreateDesk(void) {
	m_furniture[0] = Place("desk", "MODELS/DESK.MB", {0, 0, 0});
	m_furniture[1] = Place("phone", "MODELS/PHONE.MB", {0, 0, 0});
	m_furniture[2] = Place("lineboard", "MODELS/LINEBOARD.MB", {0, 0, 0});
	m_furniture[3] = Place("mug", "MODELS/MUG.MB", {0, 0, 0});
	m_handset = Place("handset", "MODELS/HANDSET.MB", desk::HANDSET);
	for (uint8_t i = 0; i < KEY_COUNT; i++) {
		eastl::fixed_string<char, 8> name;
		name.sprintf("key%u", i);
		m_keys[i] = Place(name.c_str(), c_keyMeshes[0], desk::KEYS[i]);
	}
}

// out of the way is behind the camera, where the renderer skips an object without looking at its faces
static constexpr psyqo::Vec3 c_away = {0.0_ws, 0.0_ws, -6.0_ws};

static void Show(GameObject* object, const psyqo::Vec3& home, bool shown) {
	if (object) {
		object->SetPosition(shown ? home : c_away);
	}
}

void BookScene::ShowStill(bool shown) {
	for (auto* object : m_furniture) {
		Show(object, {0, 0, 0}, shown);
	}
	Show(m_autobox, {0, 0, 0}, shown);
	for (uint8_t i = 0; i < BOOK_COUNT; i++) {
		psyqo::Vec3 stack = desk::BOOK_STACK, done = desk::BOOK_DONE;
		stack.y -= desk::BOOK_HEIGHT * int32_t(i);
		done.y -= desk::BOOK_HEIGHT * int32_t(i);
		Show(m_stack[i], stack, shown);
		Show(m_done[i], done, shown);
	}
}

void BookScene::ShowMoving(bool shown) {
	for (uint8_t i = 0; i < KEY_COUNT; i++) {
		Show(m_keys[i], desk::KEYS[i], shown);
	}
	for (uint8_t i = 0; i < BOOK_MAX_LINES; i++) {
		Show(m_lamps[i], desk::LINE_LAMPS[i], shown);
	}
	Show(m_lampAuto, desk::AUTOBOX_LAMP, shown);
	psyqo::Vec3 handset = desk::HANDSET;
	if (m_handsetUp) {
		handset.y -= HANDSET_LIFT;
		handset.z -= HANDSET_LIFT;
	}
	Show(m_handset, handset, shown);
}

void BookScene::UpdateDesk(void) {
	for (uint8_t i = 0; i < KEY_COUNT; i++) {
		uint8_t row = i / 3, col = i % 3;
		uint8_t wanted = (row == m_cursorY && col == m_cursorX) ? 1 : 0;
		if (m_keyFlash && c_keys[row][col] == m_lastKey) {
			wanted = 2;
		}
		SetMeshIfChanged(m_keys[i], m_keyMesh[i], wanted, c_keyMeshes);
	}

	bool up = m_sim.HandLine() >= 0;
	if (m_handset && up != m_handsetUp) {
		psyqo::Vec3 pos = desk::HANDSET;
		if (up) {
			pos.y -= HANDSET_LIFT;
			pos.z -= HANDSET_LIFT;
		}
		m_handset->SetPosition(pos);
		m_handset->SetRotation(up ? 0.08_pi : 0.0_pi, 0.0_pi, 0.0_pi);
		m_handsetUp = up;
	}

	// a lamp per line you own, lit while it is on a call; the corp line flashes them all
	bool flash = m_sim.SupervisorRinging() && (m_flashTimer & 8);
	// above the ground floor the board also lights for calls that are not yours, more on each floor
	uint32_t slot = g_madnightEngine.gpu().getFrameCount() / 150;
	for (uint8_t i = 0; i < BOOK_MAX_LINES; i++) {
		bool owned = i < m_sim.Lines();
		bool foreign = !owned && (slot * 2654435761u + i * 40503u) % 97 < 12u * m_sim.Category();
		bool shown = owned || m_sim.Category() > 0; // upstairs the whole board is wired
		if (shown && !m_lamps[i]) {
			eastl::fixed_string<char, 8> name;
			name.sprintf("lamp%u", i);
			m_lamps[i] = Place(name.c_str(), c_lampMeshes[0], desk::LINE_LAMPS[i]);
			m_lampMesh[i] = 0;
		} else if (!shown) {
			Remove(m_lamps[i]); // a promotion takes the lines away
		}
		bool lit = foreign || (owned && (m_sim.GetLine(i).state != BookLineState::Idle || flash));
		SetMeshIfChanged(m_lamps[i], m_lampMesh[i], lit ? 1 : 0, c_lampMeshes);
	}

	// your books still to finish on the stack, finished ones on the pile behind it
	uint8_t left = 0, done = 0;
	for (uint8_t b = 0; b < BOOK_COUNT; b++) {
		if (m_sim.Owned(b)) {
			(m_sim.BookDone(b) ? done : left)++;
		}
	}
	for (uint8_t i = 0; i < BOOK_COUNT; i++) {
		bool stack = i < left, pile = i < done;
		if (stack && !m_stack[i]) {
			psyqo::Vec3 pos = desk::BOOK_STACK;
			pos.y -= desk::BOOK_HEIGHT * int32_t(i);
			m_stack[i] = Place("book", "MODELS/BOOK.MB", pos);
		} else if (!stack) {
			Remove(m_stack[i]);
		}
		if (pile && !m_done[i]) {
			psyqo::Vec3 pos = desk::BOOK_DONE;
			pos.y -= desk::BOOK_HEIGHT * int32_t(i);
			m_done[i] = Place("bookdone", "MODELS/BOOKDONE.MB", pos);
		} else if (!pile) {
			Remove(m_done[i]);
		}
	}

	// the autodialer: its own box with a readout, and a lamp on top while it has a call going
	if (m_sim.HasAutodialer() && !m_autobox) {
		m_autobox = Place("autobox", "MODELS/AUTOBOX.MB", {0, 0, 0});
		m_lampAuto = Place("lamp_auto", c_lampMeshes[0], desk::AUTOBOX_LAMP);
		m_lampAutoMesh = 0;
	} else if (!m_sim.HasAutodialer()) {
		Remove(m_autobox);
		Remove(m_lampAuto);
	}
	m_stillSet = 0x8000 | (m_autobox ? 0x100 : 0) | done << 4 | left;
	SetMeshIfChanged(m_lampAuto, m_lampAutoMesh, m_sim.AutodialerWorking() && (m_flashTimer & 4) ? 1 : 0,
					 c_lampMeshes);
}

uint8_t BookScene::PanelCount(void) const {
	uint8_t n = BookSim::c_books[m_panelBook].entries;
	return m_panelBook == RESIDENTIAL_BOOKS - 1 && m_sim.Category() == 0 && m_sim.NoteState() >= 1 ? n + 1 : n;
}

// the items of the open category: lines, the autodialer and its parts, the books for sale
uint8_t BookScene::ShopCount(void) {
	uint8_t n = 0;
	if (m_shopCat == 0) {
		m_shopItems[n++] = 0;
	} else if (m_shopCat == 1) {
		for (uint8_t i = 1; i < BookSim::SHOP_ENTRIES; i++) {
			m_shopItems[n++] = i;
		}
	} else {
		uint8_t books[BOOK_COUNT];
		uint8_t count = m_sim.ForSaleList(books);
		for (uint8_t i = 0; i < count; i++) {
			m_shopItems[n++] = BookSim::SHOP_ENTRIES + books[i];
		}
	}
	if (n == 0) {
		m_shopSel = 0;
	} else if (m_shopSel >= n) {
		m_shopSel = n - 1;
	}
	return n;
}

// every number of yours called and another book for sale: supplies opens on the books
bool BookScene::NeedsBook(void) const {
	uint8_t books[BOOK_COUNT];
	return m_sim.BookDone(m_sim.FirstOwned()) && m_sim.ForSaleList(books);
}

// something in the category you could buy right now (the tab gets an asterisk)
bool BookScene::ShopCategoryAffordable(uint8_t cat) const {
	uint8_t books[BOOK_COUNT];
	if (cat == 2) {
		uint8_t count = m_sim.ForSaleList(books);
		for (uint8_t i = 0; i < count; i++) {
			if (m_sim.Cash() >= BookSim::c_books[books[i]].price) {
				return true;
			}
		}
		return false;
	}
	uint8_t first = cat == 0 ? 0 : 1, last = cat == 0 ? 1 : BookSim::SHOP_ENTRIES;
	for (uint8_t i = first; i < last; i++) {
		uint32_t price = m_sim.ShopPrice(i);
		if (price && !(i >= 2 && !m_sim.HasAutodialer()) && !m_sim.ShopLocked(i) && !m_sim.ShopNeedsLine(i) &&
			m_sim.Cash() >= price) {
			return true;
		}
	}
	return false;
}

void BookScene::Toast(uint16_t ticks, const char* fmt, ...) {
	va_list ap;
	va_start(ap, fmt);
	vsnprintf(m_toast, sizeof(m_toast), fmt, ap);
	va_end(ap);
	m_toastTimer = ticks;
}

void BookScene::Banner(uint16_t ticks, psyqo::Color colour, const char* top, const char* bottom) {
	snprintf(m_banner[0], sizeof(m_banner[0]), "%s", top);
	snprintf(m_banner[1], sizeof(m_banner[1]), "%s", bottom);
	m_bannerColour = colour;
	m_bannerTimer = ticks;
}

void BookScene::SaveNow(void) {
	m_save.Save(m_sim, m_playSeconds);
	m_savePending = false;
	m_lastSaveAt = m_playSeconds;
	printf("DIALTONE: save started played=%ds\n", m_playSeconds);
}



void BookScene::HandleShopButton(psyqo::AdvancedPad::Button button) {
	using Button = psyqo::AdvancedPad::Button;
	uint8_t count = ShopCount();
	switch (button) {
		case Button::L1:
		case Button::R1:
			m_shopCat = (m_shopCat + (button == Button::L1 ? SHOP_CATS - 1 : 1)) % SHOP_CATS;
			m_shopSel = 0;
			break;
		case Button::Up:
			if (count) {
				m_shopSel = (m_shopSel + count - 1) % count;
			}
			break;
		case Button::Down:
			if (count) {
				m_shopSel = (m_shopSel + 1) % count;
			}
			break;
		case Button::Cross:
		case Button::Square: {
			if (!count) {
				break;
			}
			uint8_t item = m_shopItems[m_shopSel];
			if (item >= BookSim::SHOP_ENTRIES) {
				uint8_t book = item - BookSim::SHOP_ENTRIES;
				if (m_sim.BuyBook(book)) {
					Toast(180, "%s is yours: " UI_TRIANGLE, BookSim::c_books[book].name);
					// a new book goes straight to the panel when the one there is finished
					if (m_sim.BookDone(m_panelBook)) {
						m_panelBook = book;
						m_panelSel = 0;
					}
				}
				break;
			}
			uint8_t lines = m_sim.Lines();
			bool hadAuto = m_sim.HasAutodialer();
			if (!m_sim.Buy(item)) {
				break;
			}
			if (item == 0) {
				Toast(180, "Line %d installed", lines + 1);
			} else if (item == 1 && !hadAuto) {
				Toast(180, "The autodialer: " UI_TRIANGLE " then " UI_SQUARE " lists a number");
			} else if (item == 1) {
				Toast(180, "The autodialer runs %d at once", m_sim.AutoLines());
			} else if (item == 2) {
				Toast(180, "Motor %d: faster dialing", m_sim.Motor());
			} else {
				Toast(180, "Tray holds %d numbers now", m_sim.QueueCapacity());
			}
			break;
		}
		case Button::Select:
		case Button::Circle:
			m_shop = false;
			break;
		default:
			break;
	}
}

void BookScene::HandleMenuButton(psyqo::AdvancedPad::Button button) {
	using Button = psyqo::AdvancedPad::Button;
	if (button == Button::Start || button == Button::Circle) {
		m_menu = false;
	} else if (button == Button::Triangle) {
		m_musak.SetEnabled(!m_musak.Enabled());
		printf("DIALTONE: musak %s\n", m_musak.Enabled() ? "on" : "off");
	} else if (button == Button::Cross && m_sim.PromotionReady()) {
		m_menu = false;
		m_promo = 1;
	} else if (button == Button::Cross || button == Button::Square) {
		m_menu = false;
		m_intro = true;
	}
}

void BookScene::AfterPromotion(void) {
	// a new desk: the lines, the autodialer and the books are gone, whatever was ringing stops
	StopTones();
	m_panelBook = m_sim.FirstOwned();
	m_panelSel = 0;
	m_panel = m_shop = false;
	m_shopSel = 0;
	m_shopCat = 0;
	m_shownCash = m_sim.Cash();
	m_bannerTimer = 0;
}

void BookScene::HandlePromoButton(psyqo::AdvancedPad::Button button) {
	using Button = psyqo::AdvancedPad::Button;
	if (m_promo == 1) {
		if (button == Button::Cross) {
			m_sim.Promote();
			AfterPromotion();
			g_voiceLines.Speak(VoiceLines::Speaker::Supervisor, VoiceLines::SUP_PROMOTE);
			m_promo = 2;
			m_promoSel = 0;
			RequestSave(); // paused here: a safe moment for the card
		} else if (button == Button::Circle || button == Button::Start) {
			m_promo = 0;
			m_menu = true;
		}
		return;
	}
	switch (button) {
		case Button::Up:
			m_promoSel = (m_promoSel + PERK_COUNT) % (PERK_COUNT + 1);
			break;
		case Button::Down:
			m_promoSel = (m_promoSel + 1) % (PERK_COUNT + 1);
			break;
		case Button::Cross:
		case Button::Square:
			if (m_promoSel < PERK_COUNT) {
				m_sim.BuyPerk(m_promoSel);
			} else if (button == Button::Cross) {
				m_promo = 0;
				RequestSave();
				Toast(300, "%s is yours. Start dialing.", BookSim::c_books[m_panelBook].name);
				printf("DIALTONE: started in %s\n", BookSim::c_categories[m_sim.Category()]);
			}
			break;
		case Button::Start:
			m_promoSel = PERK_COUNT;
			break;
		default:
			break;
	}
}

void BookScene::MovePanel(int8_t step) {
	// past either end of a book, the panel turns to your next (or previous) book
	uint8_t n = PanelCount();
	int16_t sel = int16_t(m_panelSel) + step;
	if (sel >= 0 && sel < n) {
		m_panelSel = sel;
		return;
	}
	uint8_t next = m_sim.NextOwned(m_panelBook, step);
	if (next == m_panelBook) {
		m_panelSel = sel < 0 ? n - 1 : 0;
		return;
	}
	m_panelBook = next;
	m_panelSel = sel < 0 ? PanelCount() - 1 : 0;
}

void BookScene::JumpToUncalled(void) {
	uint8_t book = m_panelBook, entry = m_panelSel;
	if (entry >= BookSim::c_books[book].entries) {
		entry = 0;
	}
	// with the book shut, the number under the cursor counts too: R2 then opens the book right there
	// if nobody has called it yet; with the book open it moves on
	bool here = !m_panel && m_sim.EntryStatus(book, entry) == Entry::Unknown && !m_sim.IsQueued(book, entry);
	if (here) {
		m_panel = true;
		return;
	}
	if (!m_sim.NextUncalled(book, entry)) {
		Toast(180, m_sim.ForSaleList(m_shopItems) ? "Every number called:  " UI_SELECT " a new book"
				   : m_sim.PromotionReady()		 ? "Every number called:  " UI_START " the office"
												 : "Every number called");
		return;
	}
	m_panelBook = book;
	m_panelSel = entry;
	m_panel = true;
}

void BookScene::HandleButton(psyqo::AdvancedPad::Button button) {
	using Button = psyqo::AdvancedPad::Button;
	if (m_intro) {
		if (button == Button::Cross || button == Button::Start) {
			m_intro = false;
			printf("DIALTONE: intro dismissed\n");
		}
		return;
	}
	if (m_noteScene && m_sim.EndState() == 2) {
		bool chair = m_sim.InsiderState() == BookSim::INSIDER_CLOSED && !m_sim.EndBySecret();
		if (m_noteStep >= 6 && !m_endCard && (chair ? button == Button::Cross : button == Button::L2)) {
			// every line down: what is left is the dial tone
			m_endCard = true;
			m_hireTimer = chair ? HIRE_RING_TICKS : 0;
			// the chair: your phone rings. The street: nothing. Otherwise: the dial tone
			m_tones.Line(0, chair ? Tones::Cue::Ring : m_sim.EndBySecret() ? Tones::Cue::None : Tones::Cue::DialTone);
			g_voiceLines.Stop();
			printf("DIALTONE: the end (%s) calls=%d promotions=%d standing=%d\n",
				   chair ? "chair" : m_sim.EndBySecret() ? "street" : "dial tone", m_sim.Calls(), m_sim.Promotions(),
				   m_sim.Standing());
		} else if (m_endCard && button == Button::Cross) {
			m_endCard = false;
			m_noteScene = false;
			m_hireTimer = 0;
			StopTones();
			g_voiceLines.Stop();
			m_sim.NewGame();
			AfterPromotion();
			m_musak.Start();
			RequestSave();
			Toast(300, "Welcome. Sit down. Not that chair.");
		}
		return;
	}
	if (m_noteScene) {
		if (m_noteStep >= 6 && (button == Button::Cross || button == Button::Start)) {
			m_noteScene = false;
			StopTones();
			m_musak.Start();
			m_sim.NoteSceneOver();
			RequestSave();
			Toast(300, UI_START " The office: a promotion");
			printf("DIALTONE: to be continued dismissed\n");
		}
		return;
	}
	if (m_promo) {
		HandlePromoButton(button);
		return;
	}
	if (m_menu) {
		HandleMenuButton(button);
		return;
	}
	if (m_shop) {
		HandleShopButton(button);
		return;
	}
	switch (button) {
		case Button::Up:
			m_cursorY = (m_cursorY + 3) % 4;
			break;
		case Button::Down:
			m_cursorY = (m_cursorY + 1) % 4;
			break;
		case Button::Left:
			m_cursorX = (m_cursorX + 2) % 3;
			break;
		case Button::Right:
			m_cursorX = (m_cursorX + 1) % 3;
			break;
		case Button::Cross:
			m_sim.PressDigit(c_keys[m_cursorY][m_cursorX]);
			break;
		case Button::Circle:
			m_sim.DeleteDigit();
			break;
		case Button::L2:
			m_sim.HangUp();
			break;
		case Button::R2:
			// the corp first; otherwise the book opens at the next number nobody has called
			m_answering = true;
			if (m_sim.AnswerSupervisor()) {
				m_answering = false;
				m_tones.Line(1, Tones::Cue::None);
				g_voiceLines.Speak(VoiceLines::Speaker::Supervisor, VoiceLines::SUP_RING,
								   VoiceLines::Kind(VoiceLines::SUP_WELCOME + m_sim.SupervisorResult()));
				RequestSave();
			} else {
				JumpToUncalled();
			}
			break;
		case Button::Triangle:
			m_panel = !m_panel;
			break;
		case Button::L1:
		case Button::R1:
			if (m_panel) {
				MovePanel(button == Button::L1 ? -1 : 1);
			}
			break;
		case Button::Square:
			if (m_panel) {
				if (m_panelSel >= BookSim::c_books[m_panelBook].entries) {
					Toast(180, "It can't read handwriting.");
				} else if (!m_sim.HasAutodialer()) {
					Toast(180, "No autodialer yet: " UI_SELECT " supplies");
				} else if (m_sim.BookDone(m_panelBook)) {
					Toast(180, "That book is finished.");
				} else {
					bool was = m_sim.IsQueued(m_panelBook, m_panelSel);
					if (!m_sim.ToggleQueued(m_panelBook, m_panelSel)) {
						Toast(180, "List full (%d): hold " UI_SQUARE " to clear", m_sim.QueueCapacity());
					} else {
						char number[8], text[10];
						m_sim.EntryNumber(m_panelBook, m_panelSel, number);
						FormatNumber(text, number, BOOK_NUMBER_LENGTH);
						Toast(150, "%s %s (%d/%d)", text, was ? "off the list" : "listed", m_sim.QueueLength(),
							  m_sim.QueueCapacity());
					}
				}
			}
			break;
		case Button::Select:
			m_shop = true;
			if (NeedsBook()) {
				m_shopCat = 2;
				m_shopSel = 0;
			}
			m_panel = false;
			break;
		case Button::Start:
			m_menu = true;
			if (m_playSeconds - m_lastSaveAt >= OFFICE_SAVE_SECONDS) {
				RequestSave(); // the game is paused in the office: a safe moment for the card
			}
			m_shop = false;
			m_panel = false;
			break;
		default:
			break;
	}
}

// the tones follow your own line and one of the autodialer's calls, the one on its readout; the other
// calls it has going are only lamps
bool BookScene::Audible(uint8_t line) const {
	return !m_sim.GetLine(line).byMachine || int8_t(line) == m_sim.AutoShownLine();
}

void BookScene::OnDigit(uint8_t line, char digit) {
	if (!Audible(line)) {
		return;
	}
	uint8_t slot = m_sim.GetLine(line).byMachine ? 1 : 0;
	if (m_toneStop[slot]) {
		m_tones.Line(slot, Tones::Cue::None);
		m_toneStop[slot] = 0;
	}
	m_tones.Digit(digit);
	// the keypad lights for your own presses only; the autodialer has its readout
	if (slot == 0) {
		m_lastKey = digit;
		m_keyFlash = 6;
	}
}

void BookScene::OnRing(uint8_t line) {
	const auto& ringing = m_sim.GetLine(line);
	if (ringing.byMachine && (ringing.pending == CallOutcome::Sold || ringing.pending == CallOutcome::NoSale ||
							  ringing.pending == CallOutcome::HungUp)) {
		// the autodialer's callers are silent, but stay on the line as long as a voiced one would
		VoiceLines::Kind closing = ringing.pending == CallOutcome::Sold	   ? VoiceLines::SALE
								   : ringing.pending == CallOutcome::NoSale ? VoiceLines::NOSALE
																			: VoiceLines::HANGUP;
		g_voiceLines.RingSilent(line, uint16_t(ringing.book) << 8 | ringing.entry,
								CallerTier(ringing.book), closing,
								m_sim.EntryStatus(ringing.book, ringing.entry) != Entry::Unknown);
	}
	if (!Audible(line)) {
		return;
	}
	uint8_t slot = m_sim.GetLine(line).byMachine ? 1 : 0;
	if (slot == 1 && m_sim.SupervisorRinging()) {
		return;
	}
	m_toneStop[slot] = 0;
	m_tones.Line(slot, Tones::Cue::RingbackUS);
	// a call that will pick up: its lines are read off the CD while it rings
	const auto& call = m_sim.GetLine(line);
	if (!call.byMachine && (call.pending == CallOutcome::Sold || call.pending == CallOutcome::NoSale ||
							call.pending == CallOutcome::HungUp)) {
		VoiceLines::Kind closing = call.pending == CallOutcome::Sold	 ? VoiceLines::SALE
								   : call.pending == CallOutcome::NoSale ? VoiceLines::NOSALE
																		 : VoiceLines::HANGUP;
		bool again = m_sim.EntryStatus(call.book, call.entry) != Entry::Unknown;
		g_voiceLines.Ring(slot, line, uint16_t(call.book) << 8 | call.entry,
						  CallerTier(call.book), closing, again);
	}
}

bool BookScene::HoldPickUp(uint8_t line) {
	return !m_sim.GetLine(line).byMachine && g_voiceLines.HoldPickUp(line);
}

bool BookScene::HoldTalk(uint8_t line) {
	return m_sim.GetLine(line).byMachine ? g_voiceLines.HoldSilent(line) : g_voiceLines.HoldTalk(line);
}

void BookScene::OnDead(uint8_t line) {
	if (!Audible(line)) {
		return;
	}
	uint8_t slot = m_sim.GetLine(line).byMachine ? 1 : 0;
	if (slot == 1 && m_sim.SupervisorRinging()) {
		return;
	}
	m_toneStop[slot] = 0;
	m_tones.Line(slot, Tones::Cue::Busy);
}

void BookScene::OnHangUp(uint8_t line) {
	if (m_sim.GetLine(line).byMachine && m_sim.GetLine(line).state == BookLineState::Talking) {
		g_voiceLines.SilentPickUp(line);
	}
	if (!Audible(line)) {
		return;
	}
	const auto& call = m_sim.GetLine(line);
	if (call.byMachine) {
		// the autodialer's callers are silent
	} else if (call.state == BookLineState::Talking) {
		g_voiceLines.PickUp(line);
	} else if (call.outcome == CallOutcome::NoSale) {
		g_voiceLines.CallEnded(line);
	}
	uint8_t slot = m_sim.GetLine(line).byMachine ? 1 : 0;
	if (slot == 1 && m_sim.SupervisorRinging()) {
		return;
	}
	// a dead number keeps its fast busy for a moment after the call is over, then stops
	if (m_sim.GetLine(line).outcome != CallOutcome::NotInService) {
		m_tones.Line(slot, Tones::Cue::None);
		m_toneStop[slot] = 0;
	} else {
		m_toneStop[slot] = DUD_TONE_TICKS;
	}
}

void BookScene::OnSold(uint8_t line) {
	OnHangUp(line);
	const auto& l = m_sim.GetLine(line);
	if (!l.byMachine) {
		// a voiced caller already said yes while the call was held, so the win jingle follows it; the wait
		// only covers a closing line the hold could not start
		g_voiceLines.CallEnded(line, l.byMachine ? 0 : WIN_JINGLE_FRAMES);
	}
	char top[40], bottom[40];
	snprintf(bottom, sizeof(bottom), "They bought it: +$%d", l.paid);
	if (l.byMachine) {
		Toast(180, "Autodialer sold one: +$%d", l.paid);
	} else {
		snprintf(top, sizeof(top), UI_SOLD " Sale, %s", BookSim::c_books[l.book].name);
		Banner(150, c_amber, top, bottom);
		m_tones.Win();
	}
	printf("DIALTONE: sold line=%d machine=%d paid=%d cash=%d calls=%d connects=%d\n", line, l.byMachine, l.paid,
		   m_sim.Cash(), m_sim.Calls(), m_sim.Connects());
}

void BookScene::OnSupervisorRing(bool ringing) {
	m_toneStop[1] = 0;
	if (ringing) {
		// read his opening line while it rings, if your line is free
		g_voiceLines.Prepare(VoiceLines::Speaker::Supervisor, VoiceLines::SUP_RING);
	} else {
		RequestSave(); // answered or missed, the corp call is over
		if (!m_answering && m_sim.HandLine() < 0) {
			g_voiceLines.Speak(VoiceLines::Speaker::Supervisor, VoiceLines::SUP_MISSEDCALL);
		}
	}
	m_tones.Line(1, ringing ? Tones::Cue::Ring : Tones::Cue::None);
}

void BookScene::OnBookDone(uint8_t book) {
	char top[40], bottom[40];
	snprintf(top, sizeof(top), "%s: every number called", BookSim::c_books[book].name);
	// the panel moves on to a book of yours still to finish, if there is one
	uint8_t next = m_sim.FirstOwned();
	uint8_t forSale = m_sim.ForSaleList(m_shopItems);
	if (!m_sim.BookDone(next)) {
		snprintf(bottom, sizeof(bottom), "Next: %s", BookSim::c_books[next].name);
		if (book == m_panelBook) {
			m_panelBook = next;
			m_panelSel = 0;
		}
	} else if (forSale) {
		snprintf(bottom, sizeof(bottom), "Buy the next book: " UI_SELECT);
	} else if (m_sim.Category() == 0) {
		snprintf(bottom, sizeof(bottom), "That was the last residential book");
	} else {
		snprintf(bottom, sizeof(bottom), "Promotion: " UI_START " the office");
	}
	Banner(240, c_green, top, bottom);
	if (m_sim.Category() >= 1) {
		// upstairs the insider rings once the banner is down and your line is free
		m_insiderDue = m_sim.BooksDoneIn(m_sim.Category());
	}
	m_tones.Win();
	RequestSave();
}

void BookScene::OnBookGiven(uint8_t book) {
	char top[40];
	snprintf(top, sizeof(top), "The corp sends you %s", BookSim::c_books[book].name);
	Banner(240, c_amber, top, "On the house. Start dialing.");
	m_tones.Win();
	if (m_sim.BookDone(m_panelBook)) {
		m_panelBook = book;
		m_panelSel = 0;
	}
	RequestSave();
}

void BookScene::OnNote(void) {
	char number[8], text[10], top[40];
	if (m_sim.EndState() == 1) {
		m_sim.EndNumber(number);
		FormatNumber(text, number, BOOK_NUMBER_LENGTH);
		snprintf(top, sizeof(top), "No book has this one: %s", text);
		Banner(600, c_yellow, top, "It rings at the end of the corridor.");
		RequestSave();
		return;
	}
	m_sim.NoteNumber(number);
	FormatNumber(text, number, BOOK_NUMBER_LENGTH);
	snprintf(top, sizeof(top), "A sticky note in the book: %s", text);
	Banner(600, c_yellow, top, "\"Saw your numbers. I want out too.\"");
	// the book opens on the note once you look in it
	m_panelBook = RESIDENTIAL_BOOKS - 1;
	m_panelSel = BookSim::c_books[m_panelBook].entries;
	m_panel = false;
	RequestSave();
}

// the cast for a book's numbers: large business and the executives share the corporate callers; a
// voice pack without any answers them with the other floors' voices
VoiceLines::Tier BookScene::CallerTier(uint8_t book) const {
	uint8_t category = BookSim::c_books[book].category;
	return VoiceLines::Tier(category < VoiceLines::CORPORATE ? category : VoiceLines::CORPORATE);
}

// acts 2 and 3: after each book upstairs the insider rings, one floor up, and the story moves on
void BookScene::InsiderCall(uint8_t booksDone) {
	// each beat is one recorded line (NOTE_BEAT, in this order), and it says what the toast says
	static constexpr const char* beats[7] = {
		// act 2
		"\"The numbers that click? Old desks.\"",
		"\"He asked about you. Keep it up.\"",
		"\"They moved my desk. Soon now.\"",
		"\"I'm out. Get promoted. Follow.\"",
		// act 3: what the errands were, never said outright
		"\"I called them twice. Now nobody can.\"",
		"\"Read the new book. Then the old.\"",
		"\"Corridor's end. One more number.\"",
	};
	uint8_t beat = m_sim.Category() >= 2 ? 4 + (booksDone - 1) % 3 : (booksDone - 1) % 4;
	// somebody always walks past, except on a floor's last call
	bool last = beat == 3 || beat == 6;
	g_voiceLines.SpeakLine(VoiceLines::Speaker::Insider, VoiceLines::NOTE_BEAT, beat,
						   last ? VoiceLines::KINDS : VoiceLines::NOTE_CUT);
	Toast(420, "%s", beats[beat]);
	printf("DIALTONE: insider call %d\n", booksDone);
}

void BookScene::StopTones(void) {
	m_tones.Line(0, Tones::Cue::None);
	m_tones.Line(1, Tones::Cue::None);
	m_toneStop[0] = m_toneStop[1] = 0;
}

// the voice for the row a phone scene just revealed. What is said is what the row says
void BookScene::SpeakSceneRow(uint8_t row) {
	using Speaker = VoiceLines::Speaker;
	if (m_sim.EndState() != 2) {
		if (row >= 1 && row <= 3) {
			g_voiceLines.SpeakLine(Speaker::Insider, VoiceLines::NOTE_CALL, row - 1);
		}
	} else if (m_sim.EndBySecret()) {
		if (row >= 1 && row <= 4) {
			g_voiceLines.SpeakLine(Speaker::Insider, VoiceLines::END_STREET, row - 1);
		}
	} else if (m_sim.InsiderState() == BookSim::INSIDER_CLOSED) {
		if (row >= 1 && row <= 4) {
			g_voiceLines.SpeakLine(Speaker::Supervisor, VoiceLines::END_CHAIR, row - 1);
		}
	} else if (row == 0) {
		g_voiceLines.SpeakLine(Speaker::Insider, VoiceLines::END_OUT, 0);
	} else if (row >= 2 && row <= 4) {
		g_voiceLines.SpeakLine(Speaker::Supervisor, VoiceLines::END_TONE, row - 2);
	}
}

void BookScene::OnNoteAnswered(void) {
	StopTones();
	// the note's call has the room to itself: no musak, no callers
	m_musak.Stop();
	g_voiceLines.Stop();
	m_noteScene = true;
	m_noteStep = 1;
	m_noteTimer = NOTE_LINE_TICKS;
	SpeakSceneRow(0);
	m_shop = m_menu = m_panel = false;
}




void BookScene::UpdateShop(void) {
	uint8_t count = ShopCount();
	static const char* const c_catNames[SHOP_CATS] = {"Lines", "Autodialer", "Books"};
	// centred by hand, a tab at a time. One with something you can pay for carries the money sign
	Say(MID - 126, 42, c_white, Align::LEFT, UI_L1);
	for (uint8_t c = 0; c < SHOP_CATS; c++) {
		Say(MID - 72 + c * 72, 42, c == m_shopCat ? c_amber : c_grey, Align::CENTRE, "%s%s", c_catNames[c],
			ShopCategoryAffordable(c) ? " $" : "");
	}
	Say(MID + 126, 42, c_white, Align::RIGHT, UI_R1);

	int16_t y = 72;
	for (uint8_t s = 0; s < count; s++, y += 20) {
		uint8_t i = m_shopItems[s];
		bool here = m_shopSel == s;
		char name[28];
		const char* why = nullptr; // it cannot be bought, and this is what it takes
		uint32_t price;
		if (i >= BookSim::SHOP_ENTRIES) {
			const auto& book = BookSim::c_books[i - BookSim::SHOP_ENTRIES];
			price = book.price;
			snprintf(name, sizeof(name), "%s", book.name);
		} else {
			price = m_sim.ShopPrice(i);
			uint8_t next = price ? 1 : 0;
			switch (i) {
				case 0:
					snprintf(name, sizeof(name), price ? "Line %d" : "Lines", m_sim.Lines() + 1);
					break;
				case 1:
					if (m_sim.HasAutodialer()) {
						snprintf(name, sizeof(name), "Autodialer, level %d", m_sim.AutoLevel() + next);
					} else {
						snprintf(name, sizeof(name), "Autodialer");
					}
					break;
				case 2:
					snprintf(name, sizeof(name), m_sim.HasAutodialer() ? "Faster motor %d" : "Faster motor", m_sim.Motor() + next);
					break;
				default:
					snprintf(name, sizeof(name), m_sim.HasAutodialer() ? "Bigger tray %d" : "Bigger tray", m_sim.Tray() + next);
					break;
			}
			why = i >= 2 && !m_sim.HasAutodialer() ? "needs the autodialer"
				  : !price						   ? "all bought"
				  : m_sim.ShopNeedsLine(i)		   ? "needs a second line"
				  : m_sim.ShopLocked(i)			   ? "after a promotion"
												   : nullptr;
		}
		bool can = !why && m_sim.Cash() >= price;
		psyqo::Color colour = here ? c_amber : can ? c_white : c_grey;
		Say(48, y, colour, Align::LEFT, "%s", name);
		if (why) {
			Say(272, y, c_grey, Align::RIGHT, "%s", why);
		} else {
			Say(272, y, can ? colour : c_grey, Align::RIGHT, "$%d", price);
		}
		if (here) {
			Say(28, y, c_white, Align::LEFT, UI_CROSS);
		}
	}

	// what the selected thing does
	char what[64] = "";
	uint8_t i = count ? m_shopItems[m_shopSel] : 0;
	if (!count) {
		snprintf(what, sizeof(what), "No books for sale. Finish one to see more.");
	} else if (i >= BookSim::SHOP_ENTRIES) {
		const auto& book = BookSim::c_books[i - BookSim::SHOP_ENTRIES];
		snprintf(what, sizeof(what), "%d numbers, up to %d%% of them dead", book.entries, book.dudPercent);
	} else if (i == 0) {
		snprintf(what, sizeof(what), "You have %d. One always stays yours.", m_sim.Lines());
	} else if (i == 1) {
		if (m_sim.ShopNeedsLine(1)) {
			snprintf(what, sizeof(what), "It dials on a line of its own.");
		} else if (!m_sim.HasAutodialer()) {
			snprintf(what, sizeof(what), "Dials a list you give it. Badly.");
		} else if (m_sim.AutoLines() < m_sim.AutoLevel()) {
			snprintf(what, sizeof(what), "Runs %d of %d at once: it needs more lines.", m_sim.AutoLines(), m_sim.AutoLevel());
		} else {
			snprintf(what, sizeof(what), "Runs %d at once, a line each.", m_sim.AutoLines());
		}
	} else if (i == 2) {
		snprintf(what, sizeof(what), "A digit every %d ticks, a rest of %d s.", m_sim.AutodialDigitTicks(),
				 m_sim.AutodialPauseTicks() / 60);
	} else {
		snprintf(what, sizeof(what), "Its list holds %d numbers.", m_sim.QueueCapacity());
	}
	Say(MID, 168, c_white, Align::CENTRE, "%s", what);
	if (m_toastTimer) {
		Say(MID, 188, c_amber, Align::CENTRE, "%s", m_toast);
	}
	Say(RIGHT, 211, c_white, Align::RIGHT, UI_CROSS " Buy   " UI_CIRCLE " Back");
}

void BookScene::UpdateMenu(void) {
	uint8_t category = m_sim.Category();
	Say(LEFT, 14, c_amber, Align::LEFT, "%s", BookSim::c_categories[category]);
	Say(RIGHT, 14, c_white, Align::RIGHT, "%d of %d books done", m_sim.BooksDoneIn(category), m_sim.BooksIn(category));
	// the floor's books: yours, for sale, or locked until enough of the others are done
	int16_t y = 36;
	for (uint8_t b = 0; b < BOOK_COUNT; b++) {
		const auto& book = BookSim::c_books[b];
		if (book.category != category) {
			continue;
		}
		bool owned = m_sim.Owned(b), sale = !owned && m_sim.ForSale(b);
		psyqo::Color colour = owned || sale ? c_white : c_grey;
		Say(LEFT + 16, y, colour, Align::LEFT, "%s", book.name);
		if (owned && m_sim.BookDone(b)) {
			Say(RIGHT, y, c_green, Align::RIGHT, "done");
		} else if (owned) {
			Say(RIGHT, y, c_white, Align::RIGHT, "%d/%d", m_sim.BookDialed(b), book.entries);
		} else if (sale) {
			Say(RIGHT, y, c_amber, Align::RIGHT, "for sale, $%d", book.price);
		} else {
			Say(RIGHT, y, c_grey, Align::RIGHT, "after %d done", book.unlockAfter);
		}
		y += 17;
	}

	Say(LEFT, 118, c_white, Align::LEFT, "%d calls", m_sim.Calls());
	Say(MID, 118, c_white, Align::CENTRE, "%d sales", m_sim.Connects());
	Say(RIGHT, 118, c_white, Align::RIGHT, "%d dead", m_sim.DudCalls());
	Say(LEFT, 135, c_white, Align::LEFT, "$%d earned", m_sim.Earned());
	Say(RIGHT, 135, c_white, Align::RIGHT, "%d h %02d min", m_playSeconds / 3600, m_playSeconds / 60 % 60);
	if (m_sim.Promotions() || m_sim.Standing()) {
		Say(LEFT, 152, c_white, Align::LEFT, "Promoted %d time%s", m_sim.Promotions(), m_sim.Promotions() == 1 ? "" : "s");
		Say(RIGHT, 152, c_white, Align::RIGHT, "standing %d", m_sim.Standing());
	}
	if (m_save.WritingFile()) {
		Say(MID, 172, c_amber, Align::CENTRE, "Saving to card 1. Hands off.");
	} else {
		Say(MID, 172, c_grey, Align::CENTRE, m_save.CardOk() ? "Card 1 saves when you pause" : "No memory card: not saving");
	}
	Say(LEFT, 192, c_white, Align::LEFT, UI_TRIANGLE " Musak %s", m_musak.Enabled() ? "on" : "off");
	Say(RIGHT, 192, c_white, Align::RIGHT, UI_SQUARE " How to play");
	if (m_sim.PromotionReady()) {
		Say(LEFT, 211, (m_flashTimer & 32) ? c_amber : c_white, Align::LEFT, UI_CROSS " Promotion");
	}
	Say(RIGHT, 211, c_white, Align::RIGHT, UI_CIRCLE " Back");
}

void BookScene::UpdatePromo(void) {
	if (m_promo == 1) {
		bool again = m_sim.Category() + 1 >= CATEGORY_COUNT;
		Say(MID, 24, c_amber, Align::CENTRE, "Promotion");
		if (again) {
			Say(MID, 46, c_white, Align::CENTRE, "%s again, a new desk.", BookSim::c_categories[m_sim.Category()]);
		} else {
			Say(MID, 46, c_white, Align::CENTRE, "Upstairs: %s.", BookSim::c_categories[m_sim.Category() + 1]);
		}
		Say(MID, 78, c_white, Align::CENTRE, "%d calls and %d sales this run", m_sim.Calls(), m_sim.Connects());
		Say(MID, 95, c_green, Align::CENTRE, "+%d standing", m_sim.PromotionStanding());
		Say(MID, 127, c_white, Align::CENTRE, "You keep your standing and your perks.");
		Say(MID, 144, c_white, Align::CENTRE, "Cash, books, lines and gear stay here.");
		Say(LEFT, 211, (m_flashTimer & 32) ? c_amber : c_white, Align::LEFT, UI_CROSS " Accept");
		Say(RIGHT, 211, c_white, Align::RIGHT, UI_CIRCLE " Not yet");
		return;
	}
	Say(LEFT, 24, c_amber, Align::LEFT, "Perks");
	Say(RIGHT, 24, c_white, Align::RIGHT, "standing %d", m_sim.Standing());
	int16_t y = 52;
	for (uint8_t p = 0; p <= PERK_COUNT; p++, y += 20) {
		bool here = m_promoSel == p;
		if (here) {
			Say(28, y, c_white, Align::LEFT, UI_CROSS);
		}
		if (p == PERK_COUNT) {
			Say(48, y, here ? c_amber : c_white, Align::LEFT, "Start on %s", BookSim::c_books[m_panelBook].name);
			break;
		}
		uint32_t price = m_sim.PerkPrice(p);
		psyqo::Color colour = here ? c_amber : price && m_sim.Standing() >= price ? c_white : c_grey;
		Say(48, y, colour, Align::LEFT, "%s %d", BookSim::c_perkNames[p], m_sim.PerkLevel(p));
		if (price) {
			Say(272, y, colour, Align::RIGHT, "%d standing", price);
		} else {
			Say(272, y, c_grey, Align::RIGHT, "all of it");
		}
	}
	switch (m_promoSel) {
		case BookSim::PERK_PITCH:
			Say(MID, 152, c_white, Align::CENTRE, "A sale takes 12%% less time. Now %d.%d s.",
				m_sim.PitchTicks() / 60, m_sim.PitchTicks() % 60 / 6);
			break;
		case BookSim::PERK_PICKUP:
			Say(MID, 152, c_white, Align::CENTRE, "Four more in a hundred pick up. Now +%d.",
				4 * m_sim.PerkLevel(BookSim::PERK_PICKUP));
			break;
		case BookSim::PERK_AUTOMATION:
			Say(MID, 152, c_white, Align::CENTRE, "Autodialer and parts 10%% off. Now %d%%.",
				10 * m_sim.PerkLevel(BookSim::PERK_AUTOMATION));
			break;
		default:
			Say(MID, 152, c_white, Align::CENTRE, "Standing you do not spend, you keep.");
			break;
	}
	if (m_save.WritingFile()) {
		Say(MID, 186, c_amber, Align::CENTRE, "Saving to card 1. Hands off.");
	}
	Say(RIGHT, 211, c_white, Align::RIGHT, m_promoSel == PERK_COUNT ? UI_CROSS " Start" : UI_CROSS " Buy");
}

void BookScene::DrawIntro(void) {
	static constexpr const char* story[] = {"They hired you to make calls.", "You don't remember applying.",
											"Call every number in the phone book:", "a little per call, more for a sale."};
	for (uint8_t i = 0; i < 4; i++) {
		Say(MID, 22 + i * 17, c_white, Align::CENTRE, "%s", story[i]);
	}
	static constexpr const char* keys[][2] = {
		{UI_CROSS " Dial", UI_CIRCLE " Undo a digit"},		   {UI_TRIANGLE " The book", UI_SQUARE " List a number"},
		{UI_L2 " Hang up", UI_R2 " Answer, or next"}, {UI_START " The office", UI_SELECT " Supplies"}};
	for (uint8_t i = 0; i < 4; i++) {
		Say(40, 108 + i * 20, c_white, Align::LEFT, "%s", keys[i][0]);
		Say(150, 108 + i * 20, c_white, Align::LEFT, "%s", keys[i][1]);
	}
	Say(MID, 205, (m_flashTimer & 32) ? c_amber : c_white, Align::CENTRE, UI_CROSS " Start");
}


void BookScene::UpdateEndScene(void) {
	bool secret = m_sim.EndBySecret();
	bool chair = !secret && m_sim.InsiderState() == BookSim::INSIDER_CLOSED;
	if (m_endCard) {
		static constexpr const char* dialtone[7] = {
			"",
			"You put the phone down. All of them.",
			"",
			"Down the corridor something rings,",
			"and rings. Nobody picks up.",
			"",
			"DIALTONE",
		};
		static constexpr const char* seat[7] = {
			"",
			"You sit. The chair is still warm.",
			"",
			"The phone on the desk rings.",
			"\"Hi. I'm new. I don't remember",
			"applying.\"",
			"DIALTONE",
		};
		static constexpr const char* street[7] = {
			"",
			"The door has no sign. It opens.",
			"",
			"Behind you every phone in the",
			"building rings. Nobody answers.",
			"Not you.",
			"DIALTONE",
		};
		const char* const* card = chair ? seat : secret ? street : dialtone;
		for (uint8_t i = 0; i < 6; i++) {
			// the voice on the chair's phone: not before the phone is picked up
			Say(MID, 34 + i * 19, c_white, Align::CENTRE, "%s", m_hireTimer && (i == 4 || i == 5) ? "" : card[i]);
		}
		ui::Text(ui::Font::TITLE, card[6], MID, 158, c_white, Align::CENTRE);
		Say(MID, 192, c_grey, Align::CENTRE, "%d calls, %d promotions", m_sim.Calls(), m_sim.Promotions());
		Say(MID, 211, (m_flashTimer & 32) ? c_amber : c_white, Align::CENTRE, UI_CROSS " Again, standing kept");
		return;
	}
	static constexpr const char* good[6] = {
		"A click first, her voice: \"I'm out.\"",
		"Then it rings down the corridor.",
		"\"Pick up. It's me. Obviously.\"",
		"\"Nobody upstairs. Never was.\"",
		"\"You want to stop? Then stop.\"",
		"",
	};
	static constexpr const char* bad[6] = {
		"It rings down the corridor. Once.",
		"\"Pick up. It's me. You did well.\"",
		"\"Every one of them. Even hers.\"",
		"\"Nobody upstairs. Never was.\"",
		"\"The chair's yours. I'm off home.\"",
		"",
	};
	static constexpr const char* outside[6] = {
		"It rings somewhere outside.",
		"\"You kept the note. I knew it.\"",
		"\"Ground floor. The door, no sign.\"",
		"\"Nobody uses it. Nobody checks.\"",
		"\"Don't make his call. Just walk.\"",
		"",
	};
	const char* const* lines = chair ? bad : secret ? outside : good;
	for (uint8_t i = 0; i < m_noteStep && i < 6; i++) {
		Say(MID, 48 + i * 21, i == 0 ? c_grey : c_white, Align::CENTRE, "%s", lines[i]);
	}
	if (m_noteStep >= 6) {
		Say(MID, 196, (m_flashTimer & 32) ? c_amber : c_white, Align::CENTRE,
			chair ? UI_CROSS " Sit down" : secret ? UI_L2 " Hang up, and walk" : UI_L2 " Hang up every line");
	}
}

void BookScene::UpdateNoteScene(void) {
	if (m_sim.EndState() == 2) {
		UpdateEndScene();
		return;
	}
	char calls[40];
	snprintf(calls, sizeof(calls), "\"So you're the one. %d calls.\"", m_sim.Calls());
	const char* lines[6] = {
		"A voice, low, close to the phone:", calls, "\"One floor up. They own me too.\"",
		"\"Get yourself promoted. Small business.", "I'll leave a note.\"", "*click*",
	};
	for (uint8_t i = 0; i < m_noteStep && i < 6; i++) {
		Say(MID, 36 + i * 21, i == 0 || i == 5 ? c_grey : c_white, Align::CENTRE, "%s", lines[i]);
	}
	if (m_noteStep >= 6) {
		Say(MID, 172, c_amber, Align::CENTRE, "To be continued");
		Say(MID, 190, c_white, Align::CENTRE, "%d calls, %d sales, $%d earned", m_sim.Calls(), m_sim.Connects(),
			m_sim.Earned());
		Say(RIGHT, 211, (m_flashTimer & 32) ? c_amber : c_white, Align::RIGHT, UI_CROSS " Go on");
	}
}


void BookScene::DrawReadout(void) {
	// the autodialer's own display, like an alarm clock's: the number its shown call is on, then how
	// many calls it has going out of how many it may run, and how long its list is
	if (!m_sim.HasAutodialer()) {
		return;
	}
	auto& gpu = g_madnightEngine.gpu();
	psyqo::GTE::writeSafe<psyqo::GTE::PseudoRegister::Rotation>(m_camera.rotationMatrix());
	psyqo::GTE::writeSafe<psyqo::GTE::PseudoRegister::Translation>(psyqo::Vec3{0, 0, 0});
	psyqo::GTE::writeSafe<psyqo::GTE::PseudoRegister::V0>(desk::AUTOBOX_LED - m_camera.pos());
	psyqo::GTE::Kernels::rtps();
	psyqo::Vertex centre;
	psyqo::GTE::read<psyqo::GTE::Register::SXY2>(&centre.packed);
	int16_t x = centre.x - LED_W / 2, y = centre.y - LED_H / 2;
	ui::Rect(x, y, LED_W, LED_H, c_ledBack);

	char top[12], bottom[12];
	int8_t shown = m_sim.AutoShownLine();
	const BookLine* line = shown >= 0 ? &m_sim.GetLine(shown) : nullptr;
	if (line && line->byMachine && line->state != BookLineState::Idle) {
		uint8_t o = 0;
		for (uint8_t i = 0; i < line->digitCount; i++) {
			if (i == 3) {
				top[o++] = '-';
			}
			top[o++] = line->digits[i];
		}
		top[o] = 0;
	} else {
		snprintf(top, sizeof(top), "%s", m_sim.QueueLength() ? " READY" : "NO LIST");
	}
	snprintf(bottom, sizeof(bottom), "L%d/%d Q%d", m_sim.AutoActive(), m_sim.AutoLines(), m_sim.QueueLength());
	m_glyphs.DrawText(gpu, top, {{.x = int16_t(x + 3), .y = int16_t(y + 3)}}, c_led);
	m_glyphs.DrawText(gpu, bottom, {{.x = int16_t(x + 3), .y = int16_t(y + 3 + KeyGlyphs::GLYPH_H + 1)}},
					  m_sim.AutodialerWorking() ? c_led : c_ledDim);
}

void BookScene::TickClock(void) {
	auto& gpu = g_madnightEngine.gpu();
	uint32_t now = gpu.getFrameCount();
	m_frameAcc += now - m_lastFrame;
	m_lastFrame = now;
	uint32_t rate = gpu.getRefreshRate();
	while (m_frameAcc >= rate) {
		m_frameAcc -= rate;
		m_playSeconds++;
	}
	// the card has the pad to itself while it writes (about 3 s), so a save waits for a natural pause:
	// a book finished, the office opened, a corp call answered or missed, the note, a promotion. In play
	// it also waits for your line to be free and the shop and book panel to be shut; the office and
	// the promotion screens pause the game anyway
	bool calm = m_menu || m_promo || (m_sim.HandLine() < 0 && !m_sim.SupervisorRinging() && !m_shop && !m_panel);
	if (m_savePending && !m_save.Writing() && !m_intro && !m_noteScene && calm) {
		SaveNow();
	}
}

// one line of speech or news at the foot of the screen
static void Caption(const char* text, psyqo::Color colour) { Say(MID, 209, colour, Align::CENTRE, "%s", text); }

void BookScene::DrawPage(void) {
	static constexpr int16_t X = 166, Y = 8, ROW_H = 17;
	const auto& book = BookSim::c_books[m_panelBook];
	uint8_t count = PanelCount();
	if (m_panelSel >= count) {
		m_panelSel = 0;
	}
	ui::Rect(X + 4, Y + 4, 142, 194, ui::SHADOW, true);
	ui::Sprite(ui::Tex::PAGE, X, Y);
	char text[32];
	snprintf(text, sizeof(text), "%d/%d", m_sim.BookDialed(m_panelBook), book.entries);
	ui::Text(ui::Font::TEXT, book.name, X + 14, Y + 8, ui::PAPER);
	ui::Text(ui::Font::TEXT, text, X + 130, Y + 8, ui::PAPER, ui::Align::RIGHT);

	uint8_t first = m_panelSel / PANEL_ENTRIES * PANEL_ENTRIES;
	for (uint8_t r = 0; r < PANEL_ENTRIES && first + r < count; r++) {
		uint8_t i = first + r;
		int16_t y = Y + 30 + r * ROW_H;
		char digits[8], number[10];
		bool note = i >= book.entries;
		if (note) {
			m_sim.NoteNumber(digits);
		} else {
			m_sim.EntryNumber(m_panelBook, i, digits);
		}
		FormatNumber(number, digits, BOOK_NUMBER_LENGTH);
		Entry status = note ? Entry::Unknown : m_sim.EntryStatus(m_panelBook, i);
		if (i == m_panelSel) {
			// a highlighter's stroke
			ui::Rect(X + 11, y + 1, 118, 14, {.r = 255, .g = 214, .b = 60});
		}
		bool called = status != Entry::Unknown;
		int16_t end = ui::Text(ui::Font::TEXT, number, X + 26, y, called ? ui::INK_FAINT : ui::INK);
		if (called) {
			ui::Rect(X + 24, y + 7, end - X - 22, 2, ui::INK_FAINT);
		}
		static constexpr const char* marks[] = {"", UI_DUD, UI_NOSALE, UI_NOSALE, UI_SOLD, UI_NOSALE, UI_DUD};
		ui::Text(ui::Font::TEXT, marks[uint8_t(status)], X + 128, y + 1, ui::INK, ui::Align::RIGHT);
		if (note) {
			ui::Text(ui::Font::TEXT, "\"I want out too.\"", X + 26, y + ROW_H, ui::INK_FAINT);
		}
		if (!note && m_sim.IsQueued(m_panelBook, i)) {
			// in the autodialer's tray: a tick in the margin
			ui::Rect(X + 14, y + 5, 6, 6, {.r = 190, .g = 34, .b = 30});
		}
	}
	uint8_t pages = (count + PANEL_ENTRIES - 1) / PANEL_ENTRIES;
	snprintf(text, sizeof(text), UI_L1 " %d/%d " UI_R1, first / PANEL_ENTRIES + 1, pages);
	ui::Text(ui::Font::TEXT, text, X + 12, Y + 176, ui::INK);
	ui::Text(ui::Font::TEXT, m_sim.HasAutodialer() ? UI_SQUARE " list" : UI_R2 " next", X + 126, Y + 176, ui::INK, ui::Align::RIGHT);
}

void BookScene::DrawHud(uint32_t deltaTime) {
	char text[64];
	// the number goes where a phone shows it: a small display in the cradle, uncovered by the lifted handset
	int8_t hand = m_sim.HandLine();
	if (hand >= 0) {
		m_saidTimer = 180;
		const auto& line = m_sim.GetLine(hand);
		static constexpr int16_t X = 34, Y = 87, W = 82, H = 15;
		ui::Rect(X - 1, Y - 1, W + 2, H + 2, {.r = 84, .g = 14, .b = 12});
		ui::Rect(X, Y, W, H, {.r = 30, .g = 26, .b = 10});
		FormatNumber(text, line.digits, line.digitCount);
		m_glyphs.DrawText(g_madnightEngine.gpu(), text, {{.x = X + 6, .y = Y + 4}}, {.r = 255, .g = 190, .b = 60});
		const char* icon = "";
		if (line.state == BookLineState::Ringing) {
			icon = line.pending == CallOutcome::NotInService ? UI_DUD : (m_flashTimer & 16) ? UI_RING : "";
		}
		ui::Text(ui::Font::TEXT, icon, X + W - 2, Y + 1, c_white, ui::Align::RIGHT);
	}
	// what the call came to, over the phone for a moment
	const auto& last = m_sim.GetLine(hand >= 0 ? hand : m_sim.LastHandLine());
	const char* said = nullptr;
	if (hand >= 0 && last.state == BookLineState::Talking) {
		said = last.pending == CallOutcome::HungUp ? "\"Not interested.\"" : "\"Go on...\"";
	} else if (hand < 0 && !last.byMachine && m_saidTimer && !m_bannerTimer) {
		said = last.outcome == CallOutcome::Sold	   ? UI_SOLD " Sold!"
			   : last.outcome == CallOutcome::NoAnswer ? "No answer"
			   : last.outcome == CallOutcome::HungUp   ? "Hung up"
			   : last.outcome == CallOutcome::NoSale   ? "\"No thanks.\""
													   : nullptr;
	}
	if (said) {
		ui::Text(ui::Font::LABEL, said, 76, 54, c_white, ui::Align::CENTRE);
	}

	snprintf(text, sizeof(text), "$%d", m_shownCash);
	ui::Text(ui::Font::CASH, text, 16, 10, c_white);
	if (m_sim.Quota()) {
		snprintf(text, sizeof(text), "Quota %d/%d", eastl::min<uint32_t>(m_sim.QuotaDone(), m_sim.Quota()), m_sim.Quota());
		ui::Text(ui::Font::LABEL, text, 16, 36, c_white);
	}

	if (m_panel) {
		DrawPage();
	} else if (m_bannerTimer) {
		Say(MID, 40, m_bannerColour, Align::CENTRE, "%s", m_banner[0]);
		Say(MID, 57, c_white, Align::CENTRE, "%s", m_banner[1]);
	}

	// the foot of the screen: the corp ringing, then news, then the supervisor for a while, then the keys
	const char* corp = m_sim.CorpLine();
	if (m_sim.CorpNotice() != m_captionOf) {
		m_captionOf = m_sim.CorpNotice();
		m_captionTimer = 420;
	}
	if (m_sim.SupervisorRinging()) {
		Caption((m_flashTimer & 16) ? UI_RING " Corporate is calling   " UI_R2 " answer" : UI_BOSS " Corporate is calling   " UI_R2 " answer", c_white);
	} else if (m_save.WritingFile()) {
		Caption("Saving to card 1. Hands off.", c_amber);
	} else if (m_toastTimer) {
		Caption(m_toast, c_amber);
	} else if (m_captionTimer) {
		// its seven seconds are seconds on screen: nothing counts while a page or the news covers it
		m_captionTimer = m_captionTimer > deltaTime ? m_captionTimer - deltaTime : 0;
		snprintf(text, sizeof(text), UI_BOSS " %s", corp);
		Caption(text, c_white);
	} else if (!m_panel) {
		// with nothing left to dial, the key that gets you moving again instead
		if (NeedsBook()) {
			ui::Text(ui::Font::LABEL, UI_SELECT " Buy a new book", 304, 211, c_amber, ui::Align::RIGHT);
		} else if (m_sim.PromotionReady() && m_sim.BookDone(m_sim.FirstOwned())) {
			ui::Text(ui::Font::LABEL, UI_START " The office", 304, 211, c_amber, ui::Align::RIGHT);
		} else {
			ui::Text(ui::Font::LABEL, UI_TRIANGLE " Book   " UI_SELECT " Supplies", 304, 211, c_white, ui::Align::RIGHT);
		}
	}
}

#ifdef DIALTONE_DEMO
// test builds: the game plays itself, for a console with nobody at the pad, and writes no saves
// (DIALTONE_DEMO=2 draws the desk without the UI, to time it).
// Each screen's frame cost goes to the log: vsyncs per frame times 100
void BookScene::Demo(uint32_t deltaTime) {
	using Button = psyqo::AdvancedPad::Button;
	struct Press {
		uint16_t at;
		Button button;
	};
	static constexpr Press presses[] = {
		{360, Button::Cross},	  // the intro away
		{700, Button::Start},	  {1060, Button::Circle}, // the office
		{1100, Button::Select},	  {1200, Button::Cross},  {1260, Button::R1},	 {1320, Button::Cross}, {1600, Button::Circle},
		{1660, Button::Triangle}, {1720, Button::Square}, {1760, Button::R2},	 {1800, Button::Square}, {2060, Button::Triangle},
		// 555-7465, from the 1
		{2100, Button::Right},	  {2112, Button::Down},	  {2124, Button::Cross}, {2148, Button::Cross}, {2172, Button::Cross},
		{2196, Button::Left},	  {2208, Button::Down},	  {2220, Button::Cross}, {2232, Button::Up},	{2244, Button::Cross},
		{2256, Button::Right},	  {2268, Button::Right},  {2280, Button::Cross}, {2292, Button::Left},	{2304, Button::Cross},
		{3000, Button::Triangle}};
	static uint32_t now = 0, frames = 0, ticks = 0;
	static uint8_t next = 0;
	m_savePending = false;
	now += deltaTime;
	frames++;
	ticks += deltaTime;
	if (next < sizeof(presses) / sizeof(presses[0]) && now >= presses[next].at) {
		printf("DIALTONE: demo at=%d vsyncs/frame x100=%d\n", now, ticks * 100 / frames);
		frames = ticks = 0;
		HandleButton(presses[next++].button);
	}
}
#endif

void BookScene::frame() {
	auto& renderer = Renderer::Instance();
	uint32_t deltaTime = renderer.Process();
	if (deltaTime == 0) {
		return;
	}

#ifdef DIALTONE_DEMO
	Demo(deltaTime);
#endif
	m_flashTimer += deltaTime;
	m_saidTimer = m_saidTimer > deltaTime ? m_saidTimer - deltaTime : 0;
	TickClock();
	g_voiceLines.Tick(deltaTime);
	m_musak.Duck(g_voiceLines.Live() || m_tones.Ringing());
	m_musak.Tick(deltaTime);
	bool paused = m_intro || m_menu || m_promo;
	if (!paused) {
		if (!m_noteScene) {
			m_sim.Tick(deltaTime);
		}
		m_tones.Tick(deltaTime);
		m_keyFlash = m_keyFlash > deltaTime ? m_keyFlash - deltaTime : 0;
		for (uint8_t slot = 0; slot < 2; slot++) {
			if (m_toneStop[slot]) {
				m_toneStop[slot] = m_toneStop[slot] > deltaTime ? m_toneStop[slot] - deltaTime : 0;
				if (!m_toneStop[slot]) {
					m_tones.Line(slot, Tones::Cue::None);
				}
			}
		}
		m_toastTimer = m_toastTimer > deltaTime ? m_toastTimer - deltaTime : 0;
		if (m_insiderDue && !m_bannerTimer && m_sim.HandLine() < 0 && !m_save.WritingFile()) {
			InsiderCall(m_insiderDue);
			m_insiderDue = 0;
		}
		// holding Square with the book open empties the autodialer's list
		if (m_panel && !m_shop &&
			g_madnightEngine.m_input.isButtonPressed(psyqo::AdvancedPad::Pad::Pad1a, psyqo::AdvancedPad::Button::Square)) {
			if (m_squareHold < CLEAR_HOLD_TICKS && m_squareHold + deltaTime >= CLEAR_HOLD_TICKS &&
				m_sim.QueueLength()) {
				m_sim.ClearQueue();
				Toast(150, "Autodialer list cleared (0/%d)", m_sim.QueueCapacity());
				printf("DIALTONE: list cleared\n");
			}
			m_squareHold = m_squareHold + deltaTime < CLEAR_HOLD_TICKS ? m_squareHold + deltaTime : CLEAR_HOLD_TICKS;
		} else {
			m_squareHold = 0;
		}
		m_bannerTimer = m_bannerTimer > deltaTime ? m_bannerTimer - deltaTime : 0;
		if (m_noteScene && m_noteStep < 6) {
			// a row waits for the voice before it, except the second half of a sentence cut in two
			bool sameSentence = m_sim.EndState() != 2 && m_noteStep == 4;
			if (m_noteTimer > deltaTime) {
				m_noteTimer -= deltaTime;
			} else if (sameSentence || !g_voiceLines.Speaking()) {
				SpeakSceneRow(m_noteStep);
				m_noteStep++;
				m_noteTimer = NOTE_LINE_TICKS;
				if (m_noteStep == 6) {
					m_tones.Line(0, Tones::Cue::Busy);
					printf("DIALTONE: to be continued calls=%d earned=%d connects=%d\n", m_sim.Calls(), m_sim.Earned(),
						   m_sim.Connects());
				}
			}
		}
		if (m_hireTimer) {
			m_hireTimer = m_hireTimer > deltaTime ? m_hireTimer - deltaTime : 0;
			if (!m_hireTimer) {
				m_tones.Line(0, Tones::Cue::None);
				g_voiceLines.SpeakLine(VoiceLines::Speaker::NewHire, VoiceLines::END_HIRE, 0);
			}
		}
		if (m_noteScene && m_noteStep == 6 && !m_endCard) {
			// the dead line's fast busy lasts 90 ticks, then the scene is silent
			m_noteTimer = m_noteTimer > deltaTime ? m_noteTimer - deltaTime : 0;
			if (m_noteTimer < NOTE_LINE_TICKS - 90) {
				m_tones.Line(0, Tones::Cue::None);
			}
		}

		uint32_t cash = m_sim.Cash();
		if (m_shownCash > cash) {
			m_shownCash = cash;
		} else if (m_shownCash < cash) {
			uint32_t step = (cash - m_shownCash + 15) / 16;
			m_shownCash = eastl::min(cash, m_shownCash + step * deltaTime);
		}
	}

	// a page of text turns the office lights down behind it, instead of putting a panel under it
	bool page = m_intro || m_menu || m_promo || m_shop || m_noteScene;
	uint8_t want = m_noteScene ? 26 : page ? 44 : 128, step = 6 * deltaTime;
	m_light = m_light < want ? eastl::min<int>(want, m_light + step) : eastl::max<int>(want, m_light - step);

	UpdateDesk();
	// something still has come or gone: this frame draws the still things alone, in full light, and keeps
	// the picture
	bool capture = m_stillSet != m_backdropOf;
	uint8_t light = capture ? 128 : m_light;
	Lighting::instance().SetAmbientColour({.r = light, .g = light, .b = light});
	if (capture) {
		ShowStill(true);
		ShowMoving(false);
	} else {
		m_backdrop.Insert(m_light);
	}
	renderer.Render(deltaTime);
	if (capture) {
		m_backdrop.Capture(m_light);
		ShowStill(false);
		ShowMoving(true);
		m_backdropOf = m_stillSet;
	}
#if DIALTONE_DEMO == 2
	return; // the desk alone, to time it
#endif
	if (!page) {
		DrawKeyDigits();
		DrawReadout();
	}
	if (m_intro) {
		DrawIntro();
	} else if (m_menu) {
		UpdateMenu();
	} else if (m_promo) {
		UpdatePromo();
	} else if (m_noteScene) {
		UpdateNoteScene();
	} else if (m_shop) {
		char cash[16];
		snprintf(cash, sizeof(cash), "$%d", m_shownCash);
		ui::Text(ui::Font::CASH, cash, 16, 10, c_white);
		UpdateShop();
	} else {
		DrawHud(deltaTime);
	}
}
