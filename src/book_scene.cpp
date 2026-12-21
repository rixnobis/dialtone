#include "book_scene.hh"

#include "desk_layout.hh"
#include "madnight.hh"
#include "render/lighting.hh"
#include "render/renderer.hh"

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

// four rows always: cash and the book, the corp, quota and lines, the number on your handset.
// Toasts and banners come and go; the book, the shop and the office are panels on demand.
// Everything stays within lines 12-224
enum Row : uint8_t {
	ROW_TOP,
	ROW_CORP,
	ROW_STATUS,
	ROW_HAND,
	ROW_TOAST,
	ROW_BANNER1,
	ROW_BANNER2,
	ROW_PANEL, // PANEL_ROWS on the right half: title, entries, a key reminder
	ROW_OVER = ROW_PANEL + 9, // OVER_ROWS full width: the intro, the shop, the office, the note
};
static constexpr uint8_t PANEL_ROWS = 8;
static constexpr uint8_t OVER_ROWS = 13;
static constexpr uint8_t ROW_COUNT = ROW_OVER + OVER_ROWS;
static_assert(ROW_COUNT <= MAX_TEXT_ROWS);
static constexpr int16_t c_rowY[ROW_PANEL] = {12, 28, 44, 208, 192, 98, 114};
// below the top band, above the toast row
static constexpr int16_t PANEL_X = 168, PANEL_Y = 64;
// characters across the panel, 8 pixels each
static constexpr uint8_t PANEL_COLS = (320 - PANEL_X) / 8;

// a book name cut to `width` characters: at the last space that fits, else hard
static void FitName(char* out, const char* name, uint8_t width) {
	uint8_t len = __builtin_strlen(name);
	if (len <= width) {
		__builtin_memcpy(out, name, len + 1);
		return;
	}
	uint8_t cut = width;
	while (cut > 0 && name[cut] != ' ') {
		cut--;
	}
	if (cut == 0) {
		cut = width;
	}
	__builtin_memcpy(out, name, cut);
	out[cut] = 0;
}
static constexpr int16_t TOP_BAND_H = 64, BANNER_Y = 92, BANNER_H = 42;
static constexpr int16_t SHOP_FIRST_Y = 60;
// title, tabs, up to four items, two description rows
static constexpr int16_t SHOP_PANEL_ROWS = 8;
// the autodialer's readout: 8 characters of 6 pixels, two rows
static constexpr int16_t LED_W = 8 * KeyGlyphs::GLYPH_W + 6, LED_H = 2 * KeyGlyphs::GLYPH_H + 6;
// opening the office saves only if the last save is at least this old
static constexpr uint16_t OFFICE_SAVE_SECONDS = 30;
static constexpr uint16_t NOTE_LINE_TICKS = 170;
// the chair: how long your phone rings before the new hire is on it
static constexpr uint16_t HIRE_RING_TICKS = 330;

static constexpr const char* c_intro[OVER_ROWS] = {
	"           DIALTONE",
	"",
	"They hired you to make calls. You",
	"don't remember applying. Call every",
	"number in the phone book: the corp",
	"pays a little per call, more for a",
	"sale. SELECT buys lines, books, gear.",
	"",
	"D-pad + X  dial     O  undo a digit",
	"TRIANGLE  the book  SQUARE  list it",
	"L2 hang up  R2 answer/next number",
	"START  the office, and this card",
	"         press X to start",
};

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

	for (uint8_t i = 0; i < ROW_COUNT; i++) {
		int16_t x = 8, y;
		if (i < ROW_PANEL) {
			y = c_rowY[i];
		} else if (i < ROW_OVER) {
			x = PANEL_X, y = PANEL_Y + 16 * (i - ROW_PANEL);
		} else {
			y = 12 + 16 * (i - ROW_OVER);
		}
		PlaceRow(i, x, y);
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
	Place("desk", "MODELS/DESK.MB", {0, 0, 0});
	Place("phone", "MODELS/PHONE.MB", {0, 0, 0});
	Place("lineboard", "MODELS/LINEBOARD.MB", {0, 0, 0});
	Place("mug", "MODELS/MUG.MB", {0, 0, 0});
	m_handset = Place("handset", "MODELS/HANDSET.MB", desk::HANDSET);
	for (uint8_t i = 0; i < KEY_COUNT; i++) {
		eastl::fixed_string<char, 8> name;
		name.sprintf("key%u", i);
		m_keys[i] = Place(name.c_str(), c_keyMeshes[0], desk::KEYS[i]);
	}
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

void BookScene::ClearOverlay(void) {
	for (uint8_t i = 0; i < OVER_ROWS; i++) {
		ClearRow(ROW_OVER + i);
	}
}

void BookScene::ClearPanel(void) {
	for (uint8_t i = 0; i < PANEL_ROWS; i++) {
		ClearRow(ROW_PANEL + i);
	}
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
					Toast(180, "%s is yours: TRIANGLE", BookSim::c_books[book].name);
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
				Toast(180, "Autodialer! TRIANGLE, SQUARE: list");
			} else if (item == 1) {
				Toast(180, "Autodialer runs %d at once now", m_sim.AutoLines());
			} else if (item == 2) {
				Toast(180, "Autodialer motor %d: faster", m_sim.Motor());
			} else {
				Toast(180, "Tray holds %d numbers now", m_sim.QueueCapacity());
			}
			break;
		}
		case Button::Select:
		case Button::Circle:
			m_shop = false;
			ClearOverlay();
			break;
		default:
			break;
	}
}

void BookScene::HandleMenuButton(psyqo::AdvancedPad::Button button) {
	using Button = psyqo::AdvancedPad::Button;
	if (button == Button::Start || button == Button::Circle) {
		m_menu = false;
		ClearOverlay();
	} else if (button == Button::Triangle) {
		m_musak.SetEnabled(!m_musak.Enabled());
		printf("DIALTONE: musak %s\n", m_musak.Enabled() ? "on" : "off");
	} else if (button == Button::Cross && m_sim.PromotionReady()) {
		m_menu = false;
		m_promo = 1;
		ClearOverlay();
	} else if (button == Button::Cross || button == Button::Square) {
		m_menu = false;
		m_intro = true;
		ClearOverlay();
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
	ClearPanel();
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
			ClearOverlay();
		} else if (button == Button::Circle || button == Button::Start) {
			m_promo = 0;
			m_menu = true;
			ClearOverlay();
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
				ClearOverlay();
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
	ClearPanel();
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
		Toast(180, m_sim.ForSaleList(m_shopItems) ? "Every number called: SELECT, a book"
												  : "Every number called");
		return;
	}
	if (book != m_panelBook) {
		ClearPanel();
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
			ClearOverlay();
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
			ClearOverlay();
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
			ClearOverlay();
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
			ClearOverlay();
			RequestSave();
			Toast(300, "The office (START): a promotion.");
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
			ClearPanel();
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
					Toast(180, "No autodialer yet: SELECT, shop");
				} else if (m_sim.BookDone(m_panelBook)) {
					Toast(180, "That book is finished.");
				} else {
					bool was = m_sim.IsQueued(m_panelBook, m_panelSel);
					if (!m_sim.ToggleQueued(m_panelBook, m_panelSel)) {
						Toast(180, "List full (%d): hold SQUARE to clear", m_sim.QueueCapacity());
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
			m_panel = false;
			ClearPanel();
			break;
		case Button::Start:
			m_menu = true;
			if (m_playSeconds - m_lastSaveAt >= OFFICE_SAVE_SECONDS) {
				RequestSave(); // the game is paused in the office: a safe moment for the card
			}
			m_shop = false;
			m_panel = false;
			ClearPanel();
			ClearOverlay();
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
	snprintf(bottom, sizeof(bottom), "        they bought it: +$%d", l.paid);
	if (l.byMachine) {
		Toast(180, "Autodialer sold one: +$%d", l.paid);
	} else {
		snprintf(top, sizeof(top), "       *** SALE!  %s ***", BookSim::c_books[l.book].name);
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
	snprintf(top, sizeof(top), "   %s: every number called", BookSim::c_books[book].name);
	// the panel moves on to a book of yours still to finish, if there is one
	uint8_t next = m_sim.FirstOwned();
	uint8_t forSale = m_sim.ForSaleList(m_shopItems);
	if (!m_sim.BookDone(next)) {
		snprintf(bottom, sizeof(bottom), "   Next: %s", BookSim::c_books[next].name);
		if (book == m_panelBook) {
			m_panelBook = next;
			m_panelSel = 0;
			ClearPanel();
		}
	} else if (forSale) {
		snprintf(bottom, sizeof(bottom), "   Buy the next book: SELECT");
	} else if (m_sim.Category() == 0) {
		snprintf(bottom, sizeof(bottom), "   That was the last residential book");
	} else {
		snprintf(bottom, sizeof(bottom), "   Promotion: START, the office");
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
	snprintf(top, sizeof(top), "   The corp sends you %s", BookSim::c_books[book].name);
	Banner(240, c_amber, top, "   On the house. Start dialing.");
	m_tones.Win();
	if (m_sim.BookDone(m_panelBook)) {
		m_panelBook = book;
		m_panelSel = 0;
		ClearPanel();
	}
	RequestSave();
}

void BookScene::OnNote(void) {
	char number[8], text[10], top[40];
	if (m_sim.EndState() == 1) {
		m_sim.EndNumber(number);
		FormatNumber(text, number, BOOK_NUMBER_LENGTH);
		snprintf(top, sizeof(top), "  No book has this one: %s", text);
		Banner(600, c_yellow, top, "  It rings at the end of the corridor.");
		RequestSave();
		return;
	}
	m_sim.NoteNumber(number);
	FormatNumber(text, number, BOOK_NUMBER_LENGTH);
	snprintf(top, sizeof(top), " A sticky note in the book: %s", text);
	Banner(600, c_yellow, top, " \"Saw your numbers. I want out too.\"");
	// the book opens on the note once you look in it
	m_panelBook = RESIDENTIAL_BOOKS - 1;
	m_panelSel = BookSim::c_books[m_panelBook].entries;
	m_panel = false;
	ClearPanel();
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
	ClearPanel();
	ClearOverlay();
}

void BookScene::DrawBand(int16_t x, int16_t y, int16_t w, int16_t h, psyqo::Color colour, bool semiTrans) {
	auto& gpu = g_madnightEngine.gpu();
	auto& fragment = m_bands[gpu.getParity()][m_bandCount++];
	fragment.primitive.position = {{.x = x, .y = y}};
	fragment.primitive.size = {{.x = w, .y = h}};
	fragment.primitive.setColor(colour);
	if (semiTrans) {
		fragment.primitive.setSemiTrans();
	} else {
		fragment.primitive.setOpaque();
	}
	gpu.chain(fragment);
}

void BookScene::UpdateHandRow(void) {
	int8_t index = m_sim.HandLine() >= 0 ? m_sim.HandLine() : m_sim.LastHandLine();
	const auto& line = m_sim.GetLine(index);
	bool blink = m_flashTimer & 16;
	char number[12];
	bool blank = line.state == BookLineState::Idle && (line.outcome == CallOutcome::None);
	FormatNumber(number, line.digits, blank ? 0 : (line.byMachine ? BOOK_NUMBER_LENGTH : line.digitCount));
	bool machine = m_sim.HandLine() < 0 && line.byMachine;
	if (machine) {
		// the hand row is yours: what the machine does or did on that line is not
		FormatNumber(number, line.digits, 0);
		blank = true;
	}

	switch (machine ? BookLineState::Idle : line.state) {
		case BookLineState::Dialing:
			SetRow(ROW_HAND, c_white, "%s  %s", number, line.digitCount == BOOK_NUMBER_LENGTH ? "connecting" : "");
			return;
		case BookLineState::Ringing:
			if (line.pending == CallOutcome::NotInService) {
				SetRow(ROW_HAND, c_red, "%s  not in service", number);
			} else if (line.gate == 2) {
				SetRow(ROW_HAND, c_grey, "%s  \"Putting you through.\"", number);
			} else {
				SetRow(ROW_HAND, blink ? c_amber : c_white, "%s  ringing...", number);
			}
			return;
		case BookLineState::Talking:
			// a sale and a waste of time sound the same until the end
			if (line.pending == CallOutcome::Sold || line.pending == CallOutcome::NoSale) {
				SetRow(ROW_HAND, c_green, "%s  they're listening...", number);
			} else {
				SetRow(ROW_HAND, c_red, "%s  \"Not interested.\" *click*", number);
			}
			return;
		default:
			break;
	}
	if (blank) {
		if (m_sim.Calls() == 0) {
			SetRow(ROW_HAND, c_grey, "%s  TRIANGLE: open the book", number);
		} else {
			SetRow(ROW_HAND, c_grey, "%s", number);
		}
		return;
	}
	switch (line.outcome) {
		case CallOutcome::NotInService:
			SetRow(ROW_HAND, c_red, "%s  not in service", number);
			break;
		case CallOutcome::NoAnswer:
			SetRow(ROW_HAND, c_grey, "%s  no answer  +$%d", number, line.paid);
			break;
		case CallOutcome::HungUp:
			SetRow(ROW_HAND, c_grey, "%s  hung up  +$%d", number, line.paid);
			break;
		case CallOutcome::NoSale:
			SetRow(ROW_HAND, c_grey, "%s  \"No thanks.\"  +$%d", number, line.paid);
			break;
		case CallOutcome::Sold:
			SetRow(ROW_HAND, c_amber, "%s  SALE  +$%d", number, line.paid);
			break;
		case CallOutcome::Abandoned:
			SetRow(ROW_HAND, c_grey, "%s  you hung up", number);
			break;
		case CallOutcome::AllBusy:
			SetRow(ROW_HAND, c_red, "every line is busy");
			break;
		case CallOutcome::Note:
			SetRow(ROW_HAND, c_yellow, "%s  the line is dead now", number);
			break;
		default:
			SetRow(ROW_HAND, c_grey, "%s", number);
			break;
	}
}

void BookScene::UpdatePanel(void) {
	const auto& book = BookSim::c_books[m_panelBook];
	uint8_t count = PanelCount();
	if (m_panelSel >= count) {
		m_panelSel = 0;
	}
	// the count right-aligned, the name cut so one space always sits between them
	char tally[8], name[24];
	snprintf(tally, sizeof(tally), "%d/%d", m_sim.BookDialed(m_panelBook), book.entries);
	uint8_t nameWidth = PANEL_COLS - 1 - __builtin_strlen(tally);
	FitName(name, book.name, nameWidth);
	SetRow(ROW_PANEL, c_amber, "%-*s %s", nameWidth, name, tally);
	uint8_t first = m_panelSel / PANEL_ENTRIES * PANEL_ENTRIES;
	for (uint8_t r = 0; r < PANEL_ENTRIES; r++) {
		uint8_t i = first + r;
		uint8_t row = ROW_PANEL + 1 + r;
		if (i >= count) {
			SetRow(row, c_grey, "");
			continue;
		}
		char cursor = i == m_panelSel ? '>' : ' ';
		char digits[8], number[10];
		if (i >= book.entries) {
			m_sim.NoteNumber(digits);
			FormatNumber(number, digits, BOOK_NUMBER_LENGTH);
			SetRow(row, c_yellow, "%c%s  note", cursor, number);
			continue;
		}
		m_sim.EntryNumber(m_panelBook, i, digits);
		FormatNumber(number, digits, BOOK_NUMBER_LENGTH);
		char queued = m_sim.IsQueued(m_panelBook, i) ? '*' : ' ';
		static constexpr const char* words[] = {"", "dud", "n/a", "hung", "SALE", "no sale", "closed"};
		static constexpr psyqo::Color colours[] = {c_white, c_red, c_grey, c_grey, c_green, c_grey, c_grey};
		Entry status = m_sim.EntryStatus(m_panelBook, i);
		SetRow(row, i == m_panelSel ? c_amber : colours[uint8_t(status)], "%c%s%c %s", cursor, number, queued,
			   words[uint8_t(status)]);
	}
	uint8_t pages = (count + PANEL_ENTRIES - 1) / PANEL_ENTRIES;
	uint8_t help = ROW_PANEL + PANEL_ROWS - 1;
	if (m_panelSel >= book.entries) {
		SetRow(help, c_yellow, "\"I want out too.\"");
		return;
	}
	// the panel is 19 columns: the key reminders take turns
	uint8_t turn = (m_flashTimer / 120) % (m_sim.HasAutodialer() ? 3 : 2);
	if (turn == 0) {
		SetRow(help, c_grey, "L1/R1 pg %d/%d R2 new", first / PANEL_ENTRIES + 1, pages);
	} else if (turn == 1) {
		SetRow(help, c_grey, "R2: next uncalled");
	} else {
		SetRow(help, c_grey, "SQ list, hold:clear");
	}
}

void BookScene::UpdateShop(void) {
	uint8_t count = ShopCount();
	uint8_t r = ROW_OVER + (SHOP_FIRST_Y - 12) / 16;
	static const char* const c_catNames[SHOP_CATS] = {"LINES", "AUTODIALER", "BOOKS"};
	SetRow(r++, c_amber, "SUPPLIES: %-10s $%d", c_catNames[m_shopCat], m_sim.Cash());
	{
		char tabs[48];
		int len = snprintf(tabs, sizeof(tabs), "L1");
		for (uint8_t c = 0; c < SHOP_CATS; c++) {
			len += snprintf(tabs + len, sizeof(tabs) - len, c == m_shopCat ? " [%s%s]" : " %s%s", 
							c == 0 ? "Lines" : c == 1 ? "Dialer" : "Books", ShopCategoryAffordable(c) ? "*" : "");
		}
		snprintf(tabs + len, sizeof(tabs) - len, " R1");
		SetRow(r++, c_white, "%s", tabs);
	}
	for (uint8_t s = 0; s < count; s++) {
		char cursor = m_shopSel == s ? '>' : ' ';
		uint8_t i = m_shopItems[s];
		if (i >= BookSim::SHOP_ENTRIES) {
			const auto& book = BookSim::c_books[i - BookSim::SHOP_ENTRIES];
			bool afford = m_sim.Cash() >= book.price;
			SetRow(r++, afford ? (m_shopSel == s ? c_amber : c_yellow) : c_grey, "%cBook: %-11s $%d", cursor,
				   book.name, book.price);
			continue;
		}
		uint32_t price = m_sim.ShopPrice(i);
		char name[24];
		switch (i) {
			case 0:
				snprintf(name, sizeof(name), price ? "Line %d" : "Lines", m_sim.Lines() + 1);
				break;
			case 1:
				if (!m_sim.HasAutodialer()) {
					snprintf(name, sizeof(name), "Autodialer");
				} else {
					snprintf(name, sizeof(name), "Autodialer lv %d", m_sim.AutoLevel() + (price ? 1 : 0));
				}
				break;
			case 2:
				snprintf(name, sizeof(name), "Faster motor %d", m_sim.Motor() + (price ? 1 : 0));
				break;
			default:
				snprintf(name, sizeof(name), "Bigger tray %d", m_sim.Tray() + (price ? 1 : 0));
				break;
		}
		if (i >= 2 && !m_sim.HasAutodialer()) {
			SetRow(r++, c_grey, "%c%-17s needs autodialer", cursor, name);
		} else if (price == 0) {
			SetRow(r++, c_grey, "%c%-17s all bought", cursor, name);
		} else if (m_sim.ShopNeedsLine(i)) {
			SetRow(r++, c_grey, "%c%-17s needs a 2nd line", cursor, name);
		} else if (m_sim.ShopLocked(i)) {
			SetRow(r++, c_grey, "%c%-17s after promotion", cursor, name);
		} else {
			bool afford = m_sim.Cash() >= price;
			SetRow(r++, afford ? (m_shopSel == s ? c_amber : c_white) : c_grey, "%c%-17s $%d", cursor, name, price);
		}
	}
	// what the selected thing does
	if (!count) {
		SetRow(r++, c_grey, " No books for sale yet.");
		SetRow(r++, c_grey, " Finish a book to see more.");
		for (; r < ROW_OVER + OVER_ROWS; r++) {
			SetRow(r, c_white, "");
		}
		return;
	}
	uint8_t i = m_shopItems[m_shopSel];
	if (i >= BookSim::SHOP_ENTRIES) {
		uint8_t b = i - BookSim::SHOP_ENTRIES;
		const auto& book = BookSim::c_books[b];
		SetRow(r++, c_green, " %d numbers", book.entries);
		SetRow(r++, c_green, " up to %d%% duds", book.dudPercent);
		for (; r < ROW_OVER + OVER_ROWS; r++) {
			SetRow(r, c_white, "");
		}
		return;
	}
	switch (i) {
		case 0:
			SetRow(r++, c_green, "%d line%s now. One stays yours", m_sim.Lines(), m_sim.Lines() > 1 ? "s" : "");
			break;
		case 1:
			if (m_sim.ShopNeedsLine(1)) {
				SetRow(r++, c_green, "Dials on a line of its own: buy");
				SetRow(r++, c_green, "a 2nd line first.");
			} else if (!m_sim.HasAutodialer()) {
				SetRow(r++, c_green, "Dials a list you give it. Badly.");
			} else if (m_sim.AutoLines() < m_sim.AutoLevel()) {
				SetRow(r++, c_green, "Lv %d runs %d at once: needs lines", m_sim.AutoLevel(), m_sim.AutoLines());
			} else {
				SetRow(r++, c_green, "Runs %d call%s at once, a line each", m_sim.AutoLines(),
					   m_sim.AutoLines() > 1 ? "s" : "");
			}
			break;
		case 2:
			SetRow(r++, c_green, "Digit every %d ticks, rests %ds", m_sim.AutodialDigitTicks(),
				   m_sim.AutodialPauseTicks() / 60);
			break;
		default:
			SetRow(r++, c_green, "Its list holds %d numbers", m_sim.QueueCapacity());
			break;
	}
	for (; r < ROW_OVER + OVER_ROWS; r++) {
		SetRow(r, c_white, "");
	}
}

void BookScene::UpdateMenu(void) {
	uint8_t r = ROW_OVER;
	uint8_t category = m_sim.Category();
	SetRow(r++, c_amber, "          THE OFFICE");
	SetRow(r++, c_white, "Calls %-5d sales %-4d duds %d", m_sim.Calls(), m_sim.Connects(), m_sim.DudCalls());
	SetRow(r++, c_white, "Earned $%-7d played %dh%02dm", m_sim.Earned(), m_playSeconds / 3600, m_playSeconds / 60 % 60);
	SetRow(r++, c_green, "%-19s %d/%d books", BookSim::c_categories[category], m_sim.BooksDoneIn(category),
		   m_sim.BooksIn(category));
	// the category's books: yours, for sale, or locked until enough of the others are done
	uint8_t shown = 0;
	for (uint8_t b = 0; b < BOOK_COUNT && shown < 4; b++) {
		const auto& book = BookSim::c_books[b];
		if (book.category != category) {
			continue;
		}
		shown++;
		if (m_sim.Owned(b)) {
			SetRow(r++, c_white, "  %-15s %s%2d/%d", book.name, m_sim.BookDone(b) ? "done " : "     ",
				   m_sim.BookDialed(b), book.entries);
		} else if (m_sim.ForSale(b)) {
			SetRow(r++, c_yellow, "  %-15s for sale $%d", book.name, book.price);
		} else {
			SetRow(r++, c_grey, "  %-15s after %d done", book.name, book.unlockAfter);
		}
	}
	if (shown < 4) {
		SetRow(r++, c_grey, "  more books here: later");
		shown++;
	}
	for (; shown < 4; shown++) {
		SetRow(r++, c_white, "");
	}
	if (category + 1 < CATEGORY_COUNT) {
		SetRow(r++, c_grey, "%-19s by promotion", BookSim::c_categories[category + 1]);
	} else {
		SetRow(r++, c_grey, "%-19s done", BookSim::c_categories[category - 1]);
	}
	SetRow(r++, c_grey, "THE TOP FLOOR       later");
	if (m_sim.Promotions() || m_sim.Standing()) {
		SetRow(r++, c_white, "Standing %-4d  promoted %d time%s", m_sim.Standing(), m_sim.Promotions(),
			   m_sim.Promotions() == 1 ? "" : "s");
	} else {
		SetRow(r++, c_white, "");
	}
	if (m_save.WritingFile()) {
		SetRow(r++, c_amber, "SAVING to card 1 - hands off");
	} else if (m_save.CardOk()) {
		SetRow(r++, c_grey, "Card 1: saves at pauses  TRI musak %s", m_musak.Enabled() ? "on" : "off");
	} else {
		SetRow(r++, c_grey, "No card: not saving  TRI musak %s", m_musak.Enabled() ? "on" : "off");
	}
	if (m_sim.PromotionReady()) {
		SetRow(r++, (m_flashTimer & 32) ? c_amber : c_yellow, "X PROMOTION   SQ how to play");
	} else {
		SetRow(r++, c_grey, "X how to play       START back");
	}
}

void BookScene::UpdatePromo(void) {
	uint8_t r = ROW_OVER;
	if (m_promo == 1) {
		bool again = m_sim.Category() + 1 >= CATEGORY_COUNT;
		SetRow(r++, c_amber, "           PROMOTION");
		SetRow(r++, c_white, "");
		if (again) {
			SetRow(r++, c_white, "%s again, a new desk.", BookSim::c_categories[m_sim.Category()]);
		} else {
			SetRow(r++, c_white, "Upstairs: %s.", BookSim::c_categories[m_sim.Category() + 1]);
		}
		SetRow(r++, c_white, "");
		SetRow(r++, c_white, "This run: %d calls, %d sales", m_sim.Calls(), m_sim.Connects());
		SetRow(r++, c_green, "Standing: +%d", m_sim.PromotionStanding());
		SetRow(r++, c_white, "");
		SetRow(r++, c_white, "You keep: standing and perks.");
		SetRow(r++, c_white, "You lose: cash, books, lines and");
		SetRow(r++, c_white, "the autodialer. Perks come next.");
		SetRow(r++, c_white, "");
		SetRow(r++, c_white, "");
		SetRow(r++, (m_flashTimer & 32) ? c_amber : c_yellow, "X accept              O not yet");
		return;
	}
	SetRow(r++, c_amber, "  PERKS          standing %d", m_sim.Standing());
	SetRow(r++, c_white, "");
	for (uint8_t p = 0; p < PERK_COUNT; p++) {
		char cursor = m_promoSel == p ? '>' : ' ';
		uint32_t price = m_sim.PerkPrice(p);
		if (price == 0) {
			SetRow(r++, c_grey, "%c%-12s lv %d   maxed", cursor, BookSim::c_perkNames[p], m_sim.PerkLevel(p));
		} else {
			bool afford = m_sim.Standing() >= price;
			SetRow(r++, afford ? (m_promoSel == p ? c_amber : c_white) : c_grey, "%c%-12s lv %d   %d standing",
				   cursor, BookSim::c_perkNames[p], m_sim.PerkLevel(p), price);
		}
	}
	SetRow(r++, c_white, "");
	switch (m_promoSel) {
		case BookSim::PERK_PITCH:
			SetRow(r++, c_green, "A sale's pitch: 12%% shorter a level");
			SetRow(r++, c_white, "Now %d.%d s", m_sim.PitchTicks() / 60, m_sim.PitchTicks() % 60 / 6);
			break;
		case BookSim::PERK_PICKUP:
			SetRow(r++, c_green, "Pick-up odds: +4 points a level");
			SetRow(r++, c_white, "Now +%d", 4 * m_sim.PerkLevel(BookSim::PERK_PICKUP));
			break;
		case BookSim::PERK_AUTOMATION:
			SetRow(r++, c_green, "Autodialer, motor, tray: 10%% off");
			SetRow(r++, c_white, "a level. Now %d%% off", 10 * m_sim.PerkLevel(BookSim::PERK_AUTOMATION));
			break;
		default:
			SetRow(r++, c_green, "Unspent standing keeps.");
			SetRow(r++, c_white, "");
			break;
	}
	SetRow(r++, c_white, "");
	SetRow(r++, m_promoSel == PERK_COUNT ? c_amber : c_white, "%cStart: %s", m_promoSel == PERK_COUNT ? '>' : ' ',
		   BookSim::c_books[m_panelBook].name);
	SetRow(r++, c_white, "");
	if (m_save.WritingFile()) {
		SetRow(r++, c_amber, "SAVING to card 1 - hands off");
	} else {
		SetRow(r++, c_grey, "Up/Down, X buy or start");
	}
	for (; r < ROW_OVER + OVER_ROWS; r++) {
		SetRow(r, c_white, "");
	}
}

void BookScene::UpdateOverlayText(const char* const* rows, uint8_t count, bool blinkLast) {
	for (uint8_t i = 0; i < count; i++) {
		bool last = i == count - 1;
		SetRow(ROW_OVER + i, i == 0 || last ? c_amber : c_white, "%s",
			   last && blinkLast && (m_flashTimer & 32) ? "" : rows[i]);
	}
}

void BookScene::UpdateEndScene(void) {
	uint8_t r = ROW_OVER + 1;
	bool secret = m_sim.EndBySecret();
	bool chair = !secret && m_sim.InsiderState() == BookSim::INSIDER_CLOSED;
	if (m_endCard) {
		static constexpr const char* dialtone[7] = {
			"",
			"  You put the phone down. All of them.",
			"",
			"  Down the corridor something rings,",
			"  and rings. Nobody picks up.",
			"",
			"                DIALTONE",
		};
		static constexpr const char* seat[7] = {
			"",
			"  You sit. The chair is still warm.",
			"",
			"  The phone on the desk rings.",
			"  \"Hi. I'm new. I don't remember",
			"   applying.\"",
			"                DIALTONE",
		};
		static constexpr const char* street[7] = {
			"",
			"  The door has no sign. It opens.",
			"",
			"  Behind you every phone in the",
			"  building rings. Nobody answers.",
			"  Not you.",
			"                DIALTONE",
		};
		const char* const* card = chair ? seat : secret ? street : dialtone;
		for (uint8_t i = 0; i < 7; i++) {
			// the voice on the chair's phone: not before the phone is picked up
			SetRow(r++, c_white, "%s", m_hireTimer && (i == 4 || i == 5) ? "" : card[i]);
		}
		SetRow(r++, c_grey, "  Calls %d  promotions %d", m_sim.Calls(), m_sim.Promotions());
		SetRow(r++, (m_flashTimer & 32) ? c_amber : c_grey, "  X: again, standing kept");
		return;
	}
	static constexpr const char* good[6] = {
		"  A click first, her voice: \"I'm out.\"",
		"  Then it rings down the corridor.",
		"  \"Pick up. It's me. Obviously.\"",
		"  \"Nobody upstairs. Never was.\"",
		"  \"You want to stop? Then stop.\"",
		"",
	};
	static constexpr const char* bad[6] = {
		"  It rings down the corridor. Once.",
		"  \"Pick up. It's me. You did well.\"",
		"  \"Every one of them. Even hers.\"",
		"  \"Nobody upstairs. Never was.\"",
		"  \"The chair's yours. I'm off home.\"",
		"",
	};
	static constexpr const char* outside[6] = {
		"  It rings somewhere outside.",
		"  \"You kept the note. I knew it.\"",
		"  \"Ground floor. The door, no sign.\"",
		"  \"Nobody uses it. Nobody checks.\"",
		"  \"Don't make his call. Just walk.\"",
		"",
	};
	const char* const* lines = chair ? bad : secret ? outside : good;
	for (uint8_t i = 0; i < 6; i++) {
		SetRow(r++, i == 0 ? c_grey : c_yellow, "%s", i < m_noteStep ? lines[i] : "");
	}
	if (m_noteStep >= 6) {
		SetRow(r++, c_white, "");
		SetRow(r++, (m_flashTimer & 32) ? c_amber : c_grey,
			   chair ? "  X: sit down." : secret ? "  L2: hang up, and walk." : "  L2: hang up every line.");
	}
	for (; r < ROW_OVER + OVER_ROWS; r++) {
		SetRow(r, c_white, "");
	}
}

void BookScene::UpdateNoteScene(void) {
	if (m_sim.EndState() == 2) {
		UpdateEndScene();
		return;
	}
	char calls[40];
	snprintf(calls, sizeof(calls), "  \"So you're the one. %d calls.\"", m_sim.Calls());
	const char* lines[6] = {
		"  A voice, low, close to the phone:",
		calls,
		"  \"One floor up. They own me too.\"",
		"  \"Get yourself promoted. Small",
		"   business. I'll leave a note.\"",
		"  *click*",
	};
	uint8_t r = ROW_OVER + 1;
	for (uint8_t i = 0; i < 6; i++) {
		SetRow(r++, i == 0 ? c_grey : c_yellow, "%s", i < m_noteStep ? lines[i] : "");
	}
	if (m_noteStep >= 6) {
		SetRow(r++, c_white, "");
		SetRow(r++, c_amber, "        TO BE CONTINUED");
		SetRow(r++, c_white, "  Calls %d   sales %d   earned $%d", m_sim.Calls(), m_sim.Connects(), m_sim.Earned());
		SetRow(r++, c_white, "");
		SetRow(r++, (m_flashTimer & 32) ? c_amber : c_grey, "           press X");
	} else {
		for (; r < ROW_OVER + OVER_ROWS; r++) {
			SetRow(r, c_white, "");
		}
	}
}

void BookScene::UpdateText(void) {
	const auto& book = BookSim::c_books[m_panelBook];
	SetRow(ROW_TOP, c_amber, "$%-9d %13s %2d/%d", m_shownCash, book.name, m_sim.BookDialed(m_panelBook),
		   book.entries);
	if (m_sim.SupervisorRinging()) {
		SetRow(ROW_CORP, (m_flashTimer & 16) ? c_red : c_white, "CORP LINE RINGING   R2 to answer");
	} else {
		SetRow(ROW_CORP, c_green, "\"%s\"", m_sim.CorpLine());
	}

	char quota[16] = "", autod[16] = "";
	if (m_sim.Quota()) {
		snprintf(quota, sizeof(quota), "Quota %d/%d", eastl::min<uint32_t>(m_sim.QuotaDone(), m_sim.Quota()),
				 m_sim.Quota());
	}
	if (m_sim.HasAutodialer()) {
		snprintf(autod, sizeof(autod), "Auto %d/%d", m_sim.QueueLength(), m_sim.QueueCapacity());
	}
	bool met = m_sim.Quota() && m_sim.QuotaDone() >= m_sim.Quota();
	SetRow(ROW_STATUS, met ? c_green : c_white, "%-12s Lines %d/%d  %s", quota, m_sim.LinesBusy(), m_sim.Lines(),
		   autod);

	UpdateHandRow();
	if (m_save.WritingFile()) {
		SetRow(ROW_TOAST, c_red, "   SAVING to memory card - hands off");
	} else {
		SetRow(ROW_TOAST, c_amber, "%s", m_toastTimer ? m_toast : "");
	}

	bool banner = m_bannerTimer && !m_panel && !m_shop;
	SetRow(ROW_BANNER1, m_bannerColour, "%s", banner ? m_banner[0] : "");
	SetRow(ROW_BANNER2, c_white, "%s", banner ? m_banner[1] : "");

	if (m_panel) {
		UpdatePanel();
	}
	if (m_shop) {
		UpdateShop();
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
	DrawBand(x, y, LED_W, LED_H, c_ledBack, false);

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

void BookScene::frame() {
	auto& renderer = Renderer::Instance();
	uint32_t deltaTime = renderer.Process();
	if (deltaTime == 0) {
		return;
	}

	m_flashTimer += deltaTime;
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

	UpdateDesk();
	renderer.Render(deltaTime);

	m_bandCount = 0;
	if (m_intro || m_menu || m_noteScene || m_promo) {
		DrawBand(0, 0, 320, 240, c_band);
		DrawBand(0, 0, 320, 240, c_band);
		if (m_intro) {
			UpdateOverlayText(c_intro, OVER_ROWS, true);
		} else if (m_menu) {
			UpdateMenu();
		} else if (m_promo) {
			UpdatePromo();
		} else {
			UpdateNoteScene();
		}
		for (uint8_t i = 0; i < ROW_OVER; i++) {
			ClearRow(i);
		}
		DrawRows();
		return;
	}

	if (!m_shop) {
		DrawKeyDigits();
		DrawReadout();
	}
	DrawBand(0, 0, 320, TOP_BAND_H, c_band);
	int16_t bottom = m_toastTimer || m_save.WritingFile() ? c_rowY[ROW_TOAST] : c_rowY[ROW_HAND];
	DrawBand(0, bottom - 4, 320, 240 - (bottom - 4), c_band);
	if (m_shop) {
		int16_t h = 16 * SHOP_PANEL_ROWS + 4;
		DrawBand(0, SHOP_FIRST_Y - 2, 320, h, c_band);
		DrawBand(0, SHOP_FIRST_Y - 2, 320, h, c_band);
	} else if (m_panel) {
		DrawBand(PANEL_X - 6, PANEL_Y, 320 - PANEL_X + 6, 16 * PANEL_ROWS, c_band);
		DrawBand(PANEL_X - 6, PANEL_Y, 320 - PANEL_X + 6, 16 * PANEL_ROWS, c_band);
	} else if (m_bannerTimer) {
		DrawBand(0, BANNER_Y, 320, BANNER_H, c_band);
	}

	UpdateText();
	DrawRows();
}
