#include "book_sim.hh"

#include "rand.hh"

#include <EASTL/algorithm.h>
#include <psyqo/xprintf.h>
#include <stdarg.h>

// four residential books, each longer and better paid than the last, then small business. About a
// third of the people who listen buy; the rest waste your time and pay only the fee
const eastl::array<Book, BOOK_COUNT> BookSim::c_books = {{
	{.name = "Elm Street", .category = 0, .entries = 10, .dudPercent = 30, .pickupPercent = 60, .salePercent = 34,
	 .fee = 1, .bonus = 12, .price = 0, .unlockAfter = 0},
	{.name = "Oak Avenue", .category = 0, .entries = 14, .dudPercent = 25, .pickupPercent = 54, .salePercent = 34,
	 .fee = 1, .bonus = 18, .price = 12, .unlockAfter = 1},
	{.name = "Maple Heights", .category = 0, .entries = 19, .dudPercent = 20, .pickupPercent = 48, .salePercent = 33,
	 .fee = 2, .bonus = 28, .price = 27, .unlockAfter = 1},
	{.name = "Pine Ridge", .category = 0, .entries = 24, .dudPercent = 15, .pickupPercent = 42, .salePercent = 33,
	 .fee = 2, .bonus = 40, .price = 54, .unlockAfter = 2},
	{.name = "Main St Shops", .category = 1, .entries = 19, .dudPercent = 20, .pickupPercent = 50, .salePercent = 36,
	 .fee = 4, .bonus = 60, .price = 0, .unlockAfter = 0},
	// upstairs prices: each book costs about half of what the category's earlier books pay on
	// average (expected per call = (1 - dud) * (fee + pickup * sale * bonus)), the ratio small
	// business already had. A model, not a measured playthrough: tools/book_economy.py prints it
	{.name = "Garage Row", .category = 1, .entries = 19, .dudPercent = 22, .pickupPercent = 46, .salePercent = 36,
	 .fee = 5, .bonus = 80, .price = 108, .unlockAfter = 1},
	{.name = "Medical Plaza", .category = 1, .entries = 22, .dudPercent = 18, .pickupPercent = 42, .salePercent = 35,
	 .fee = 6, .bonus = 110, .price = 240, .unlockAfter = 1},
	{.name = "Harbor Front", .category = 1, .entries = 24, .dudPercent = 15, .pickupPercent = 38, .salePercent = 35,
	 .fee = 8, .bonus = 150, .price = 450, .unlockAfter = 2},
	{.name = "Midtown Towers", .category = 2, .entries = 18, .dudPercent = 10, .pickupPercent = 30, .salePercent = 34,
	 .fee = 15, .bonus = 320, .price = 0, .unlockAfter = 0},
	{.name = "Union Exchange", .category = 2, .entries = 20, .dudPercent = 10, .pickupPercent = 28, .salePercent = 34,
	 .fee = 18, .bonus = 450, .price = 390, .unlockAfter = 1},
	{.name = "Northgate Holdings", .category = 2, .entries = 23, .dudPercent = 8, .pickupPercent = 26, .salePercent = 33,
	 .fee = 22, .bonus = 640, .price = 960, .unlockAfter = 2},
	{.name = "Corner Offices", .category = 3, .entries = 17, .dudPercent = 5, .pickupPercent = 22, .salePercent = 32,
	 .fee = 30, .bonus = 900, .price = 0, .unlockAfter = 0},
	{.name = "The Board", .category = 3, .entries = 19, .dudPercent = 5, .pickupPercent = 20, .salePercent = 32,
	 .fee = 40, .bonus = 1300, .price = 750, .unlockAfter = 1},
	{.name = "Private Lines", .category = 3, .entries = 22, .dudPercent = 4, .pickupPercent = 18, .salePercent = 31,
	 .fee = 50, .bonus = 1800, .price = 1860, .unlockAfter = 2},
}};

const char* const BookSim::c_categories[CATEGORY_COUNT] = {"RESIDENTIAL", "SMALL BUSINESS", "LARGE BUSINESS", "EXECUTIVES"};
const char* const BookSim::c_perkNames[PERK_COUNT] = {"Fast talker", "Warm voice", "Bulk buyer", "Better rate",
													 "Closer", "Head start", "Second line", "Own autodialer"};

// all in vsync ticks
static constexpr uint16_t CONNECT_TICKS = 24;
static constexpr uint16_t DEAD_TICKS = 20;
// two rings of a US ringback (2 s on, 4 s off), giving up as the second one ends
static constexpr uint16_t NO_ANSWER_TICKS = 480;
static constexpr uint16_t PITCH_TICKS = 240;	 // a sale: the whole pitch, shorter with Fast talker
static constexpr uint16_t NO_SALE_TICKS = 150; // they listen a while, then "no thanks"
static constexpr uint16_t HANG_UP_TALK_TICKS = 40;
// a pick-up comes after the first ring (2 s of a US ringback) and before the second
static constexpr uint16_t PICKUP_MIN_TICKS = 130;
static constexpr uint16_t NOTE_RING_TICKS = 150;
// a receptionist answering first, upstairs: how often, and how long the transfer rings
static constexpr uint8_t GATE_PERCENT = 40;
static constexpr uint16_t GATE_TICKS = 150;
static constexpr uint16_t FIRST_SUPERVISOR_TICKS = 60 * 60;
static constexpr uint16_t AUTO_STAGGER_TICKS = 30; // between two of the autodialer's calls starting
// measured on book 1 (9 hand calls, seed 12345, Redux): the call itself averages 188 ticks (3.1 s) after
// the 7th digit, and walking the keypad cursor is 12.5 presses per number. At 2 to 3 presses a second by
// hand that is 8 to 10 s a call, 18 to 23 calls in the shortest corp gap (180 s, longer when the corp
// clock pauses for a pitch). 8 is under half of the slow end; the cap is about 60% of the fast end
static constexpr uint16_t QUOTA_PER_LINE_BASE = 8, QUOTA_PER_LINE_STEP = 2, QUOTA_PER_LINE_MAX = 14;
// your phone rings this long after your own call at the earliest. Someone who dials without a pause never
// leaves that much, so a call that has waited DUE_PATIENCE_TICKS rings the moment you hang up
static constexpr uint16_t GRACE_TICKS = 90, DUE_PATIENCE_TICKS = 15 * 60;
// the insider: after the banner of a finished book, again when you let it ring, and the shortest call
static constexpr uint16_t INSIDER_TICKS = 5 * 60, INSIDER_AGAIN_TICKS = 60 * 60, INSIDER_TALK_TICKS = 5 * 60;
static constexpr uint16_t PROMOTION_TICKS = 6 * 60, PROMOTION_AGAIN_TICKS = 120 * 60;
static constexpr uint16_t DESK_TALK_TICKS = 6 * 60;
static constexpr uint32_t LINE_BASE_PRICE = 30;
static constexpr uint32_t AUTODIALER_PRICE = 25; // doubles per level, like a line
static constexpr uint32_t AUTO_HIGH_TIER_FACTOR = 3;
static constexpr uint32_t MOTOR_PRICES[BookSim::MAX_MOTOR] = {60, 150};
static constexpr uint32_t TRAY_PRICES[BookSim::MAX_TRAY] = {80, 200};
static constexpr uint8_t MISSED_CALL_FINE = 3;
// perks: per level
static constexpr uint8_t PERK_PITCH_PERCENT = 12, PERK_PICKUP_POINTS = 4, PERK_DISCOUNT_PERCENT = 10;
struct PerkRule {
	uint8_t max;
	uint8_t price;	  // in standing, for the first level
	uint8_t growth; // each level costs this many times the one before
};
static constexpr PerkRule c_perkRules[PERK_COUNT] = {{5, 8, 3},	 {5, 8, 3},	  {5, 8, 3},  {60, 10, 5},
													 {60, 14, 5}, {60, 6, 30}, {1, 12, 1}, {1, 25, 1}};
static constexpr uint8_t HEAD_START = 12; // in the floor's money; ten times more a level
// a number called before pays this much of what it did
static constexpr uint8_t AGAIN_PERCENT = 25;

// a floor's money: the table's numbers times digit * 10^power, what a desk has to earn there before a promotion,
// and what a dollar is worth in standing squared (factor * 10^power). Found with `make run` in tools/host_sim
struct FloorRule {
	uint8_t digit, power;
	uint32_t target;
	uint8_t targetPower;
	uint16_t share;
	int8_t sharePower;
};
static constexpr FloorRule c_floors[CATEGORY_COUNT] = {
	{1, 0, 700, 0, 1200, -2},
	{3, 2, 90, 5, 600, -4},
	{1, 5, 800, 8, 650, -6},
	{3, 7, 500, 12, 1700, -8},
};

static constexpr const char* c_corpIdle[] = {
	"Smile and dial.",
	"Read the pitch exactly as written.",
	"Nobody likes a quiet line.",
	"The book does not dial itself.",
	"Management sees every call.",
	"Your chair is company property.",
};

uint32_t BookSim::Hash(uint32_t a, uint32_t b) const {
	uint32_t x = m_seed ^ (a * 0x9e3779b1u) ^ (b * 0x85ebca6bu);
	x ^= x >> 16;
	x *= 0x85ebca6bu;
	x ^= x >> 13;
	x *= 0xc2b2ae35u;
	x ^= x >> 16;
	return x;
}

void BookSim::Generate(void) {
	// unique four digit endings across every book and the note, so a number means one entry
	auto used = [this](uint16_t suffix, uint8_t upToBook, uint8_t upToEntry) {
		for (uint8_t b = 0; b <= upToBook && b < BOOK_COUNT; b++) {
			uint8_t n = b == upToBook ? upToEntry : c_books[b].entries;
			for (uint8_t i = 0; i < n; i++) {
				if (m_numbers[b][i] == suffix) {
					return true;
				}
			}
		}
		return false;
	};
	auto generate = [&](uint8_t b) {
		for (uint8_t i = 0; i < c_books[b].entries; i++) {
			uint16_t suffix;
			uint32_t k = 0;
			do {
				suffix = Hash(b * 64 + i, k++) % 10000;
			} while (suffix < 100 || used(suffix, b, i) || (b >= RESIDENTIAL_BOOKS && suffix == m_noteNumber));
			m_numbers[b][i] = suffix;
			m_duds[b][i] = Hash(b * 64 + i, 0xd0d) % 100 < c_books[b].dudPercent;
		}
		// the note's number: one of the ones that click
		uint8_t n = c_books[b].entries, first = Hash(b, 0xde5c) % n;
		m_desks[b] = first;
		for (uint8_t i = 0; i < n; i++) {
			if (m_duds[b][(first + i) % n]) {
				m_desks[b] = (first + i) % n;
				break;
			}
		}
		if (c_books[b].category == 1) {
			m_duds[b][m_desks[b]] = 1; // a book can be drawn without any
		}
	};
	// the residential books and the note first, in the order phase 1 drew them, so its saves keep
	// their numbers
	for (uint8_t b = 0; b < RESIDENTIAL_BOOKS; b++) {
		generate(b);
	}
	uint32_t k = 0;
	do {
		m_noteNumber = Hash(0x707e, k++) % 10000;
	} while (m_noteNumber < 100 || used(m_noteNumber, RESIDENTIAL_BOOKS, 0));
	for (uint8_t b = RESIDENTIAL_BOOKS; b < BOOK_COUNT; b++) {
		generate(b);
	}
	k = 0;
	do {
		m_endNumber = Hash(0xe9d, k++) % 10000;
	} while (m_endNumber < 100 || m_endNumber == m_noteNumber || used(m_endNumber, BOOK_COUNT - 1, c_books[BOOK_COUNT - 1].entries));
}

void BookSim::EndNumber(char* out) const { snprintf(out, BOOK_NUMBER_LENGTH + 1, "555%04d", m_endNumber); }

void BookSim::NewGame(void) {
	m_category = 0;
	m_noteState = 0;
	m_endState = 0;
	m_insiderState = INSIDER_NONE;
	m_firstNote = 0;
	m_endSecret = false;
	m_earlierCalls = m_earlierSales = 0;
	m_share = m_claimed = Amount();
	m_transfers = 0;
	m_seed = m_seed * 1664525u + 1013904223u;
	Generate();
	ResetRun();
	SetCorp("Welcome. Sit down. Not that chair.");
	printf("DIALTONE: new game standing=%s promotions=%d\n", AmountText(m_standing).text, m_promotions);
}

void BookSim::ResetRun(void) {
	m_finished = 0;
	for (uint8_t b = 0; b < BOOK_COUNT; b++) {
		for (uint8_t i = 0; i < BOOK_MAX_ENTRIES; i++) {
			m_status[b][i] = 0;
		}
	}
	NewDesk();
	m_errandEntry = ENTRY_NONE;
	m_insiderCalls = 0;
}

void BookSim::NewDesk(void) {
	m_debt = Amount(); // the floor keeps the desk, the cash and the books, and what was owed for them
	m_cash = HeadStart(m_perks[PERK_HEAD_START]);
	m_earned = Amount();
	m_calls = m_connects = m_dudCalls = 0;
	// the category's first book is handed to you
	m_owned = 0;
	for (uint8_t b = 0; b < BOOK_COUNT; b++) {
		if (c_books[b].category == m_category && c_books[b].price == 0) {
			m_owned |= 1u << b;
		}
	}
	m_lineCount = 1 + m_perks[PERK_LINE];
	for (uint8_t i = 0; i < BOOK_MAX_LINES; i++) {
		m_lines[i] = BookLine();
		m_lines[i].state = i < m_lineCount ? BookLineState::Idle : BookLineState::Locked;
	}
	m_handLine = -1;
	m_lastHandLine = 0;
	m_autoLevel = m_perks[PERK_DIALER];
	m_motor = m_tray = 0;
	m_queueLength = m_queueCursor = 0;
	m_autoStagger = 0;
	m_autoShown = -1;
	m_ringing = Incoming::None;
	m_freeTicks = m_dueTicks = 0;
	m_insiderTalking = m_insiderDue = m_promotionDue = false;
	m_insiderTimer = 0;
	m_supTimer = FIRST_SUPERVISOR_TICKS;
	m_supervisorCalls = 0;
	m_quota = 0;
	m_quotaFrom = 0;
}

void BookSim::Init(Rand* rand, BookListener* listener, uint32_t seed) {
	m_rand = rand;
	m_listener = listener;
	m_seed = seed;
	Generate();
	ResetRun();
	SetCorp("Pick up the book. Start dialing.");
	printf("DIALTONE: books seed=%08x note=555%04d\n", m_seed, m_noteNumber);
#ifdef DIALTONE_SEED
	// a fixed seed is for scripted runs, which need the numbers to dial
	for (uint8_t b = 0; b < BOOK_COUNT; b++) {
		printf("DIALTONE: book %d", b + 1);
		for (uint8_t i = 0; i < c_books[b].entries; i++) {
			printf(" 555%04d%s", m_numbers[b][i], m_duds[b][i] ? "x" : "");
		}
		if (c_books[b].category == 1) {
			printf(" note 555%04d", m_numbers[b][m_desks[b]]);
		}
		printf("\n");
	}
#endif
}

void BookSim::SetCorp(const char* fmt, ...) {
	va_list ap;
	va_start(ap, fmt);
	vsnprintf(m_corpLine, sizeof(m_corpLine), fmt, ap);
	va_end(ap);
	m_corpNotice++;
	m_corpIdle = 0;
}

void BookSim::EntryNumber(uint8_t book, uint8_t entry, char* out) const {
	snprintf(out, BOOK_NUMBER_LENGTH + 1, "555%04d", m_numbers[book][entry]);
}

void BookSim::NoteNumber(char* out) const { snprintf(out, BOOK_NUMBER_LENGTH + 1, "555%04d", m_noteNumber); }

uint8_t BookSim::BookDialed(uint8_t book) const {
	uint8_t n = 0;
	for (uint8_t i = 0; i < c_books[book].entries; i++) {
		n += m_status[book][i] != uint8_t(Entry::Unknown);
	}
	return n;
}

uint8_t BookSim::BooksIn(uint8_t category) const {
	uint8_t n = 0;
	for (const auto& book : c_books) {
		n += book.category == category;
	}
	return n;
}

uint8_t BookSim::BooksDoneIn(uint8_t category) const {
	uint8_t n = 0;
	for (uint8_t b = 0; b < BOOK_COUNT; b++) {
		n += c_books[b].category == category && Owned(b) && BookDone(b);
	}
	return n;
}

uint8_t BookSim::FirstOwned(void) const {
	for (uint8_t b = 0; b < BOOK_COUNT; b++) {
		if (Owned(b) && !BookDone(b)) {
			return b;
		}
	}
	for (uint8_t b = 0; b < BOOK_COUNT; b++) {
		if (Owned(b)) {
			return b;
		}
	}
	return 0;
}

uint8_t BookSim::NextOwned(uint8_t book, int8_t direction) const {
	for (uint8_t step = 1; step < BOOK_COUNT; step++) {
		uint8_t b = (book + BOOK_COUNT + direction * step) % BOOK_COUNT;
		if (Owned(b)) {
			return b;
		}
	}
	return book;
}

bool BookSim::NextUncalled(uint8_t& book, uint8_t& entry) const {
	// numbers already on the autodialer's list are its job: skip them unless nothing else is left
	for (uint8_t pass = 0; pass < 2; pass++) {
		uint8_t b = book;
		for (uint8_t books = 0; books <= BOOK_COUNT; books++) {
			if (Owned(b)) {
				uint8_t n = c_books[b].entries;
				// the first book from the entry after the cursor, the others from the top
				uint8_t from = books == 0 ? entry + 1 : 0;
				uint8_t count = books == 0 ? n : n;
				for (uint8_t k = 0; k < count; k++) {
					uint8_t i = (from + k) % n;
					if (m_status[b][i] == uint8_t(Entry::Unknown) && (pass == 1 || !IsQueued(b, i))) {
						book = b;
						entry = i;
						return true;
					}
				}
			}
			b = (b + 1) % BOOK_COUNT;
		}
	}
	return false;
}

bool BookSim::ForSale(uint8_t book) const {
	const auto& b = c_books[book];
	return !Owned(book) && b.category == m_category && BooksDoneIn(m_category) >= b.unlockAfter;
}

uint8_t BookSim::ForSaleList(uint8_t* out) const {
	uint8_t n = 0;
	for (uint8_t b = 0; b < BOOK_COUNT; b++) {
		if (ForSale(b)) {
			out[n++] = b;
		}
	}
	return n;
}

bool BookSim::BuyBook(uint8_t book) {
	if (!ForSale(book) || m_cash < BookPrice(book)) {
		return false;
	}
	m_cash -= BookPrice(book);
	m_owned |= 1u << book;
	printf("DIALTONE: bought book %d %s price=%s cash=%s\n", book + 1, c_books[book].name,
		   AmountText(BookPrice(book)).text, AmountText(m_cash).text);
	return true;
}

uint8_t BookSim::PickupPercent(uint8_t book) const {
	return eastl::min<uint8_t>(95, c_books[book].pickupPercent + PERK_PICKUP_POINTS * m_perks[PERK_PICKUP]);
}

uint8_t BookSim::SalePercent(uint8_t book) const { return PickupPercent(book) * c_books[book].salePercent / 100; }

uint16_t BookSim::PitchTicksAt(uint8_t level) const {
	return PITCH_TICKS * (100 - PERK_PITCH_PERCENT * level) / 100;
}

uint8_t BookSim::LinesBusy(void) const {
	uint8_t n = 0;
	for (uint8_t i = 0; i < m_lineCount; i++) {
		n += m_lines[i].state != BookLineState::Idle;
	}
	return n;
}

int8_t BookSim::FreeLine(void) const {
	for (uint8_t i = 0; i < m_lineCount; i++) {
		if (m_lines[i].state == BookLineState::Idle) {
			return i;
		}
	}
	return -1;
}

Amount BookSim::Money(uint32_t amount, uint8_t floor) {
	return Amount::Of(amount * c_floors[floor].digit, c_floors[floor].power);
}

Amount BookSim::Target(void) const { return Amount::Of(c_floors[m_category].target, c_floors[m_category].targetPower); }

Amount BookSim::HeadStart(uint8_t level) const { return level ? Money(HEAD_START).Scale(1, level - 1) : Amount(); }

void BookSim::Pay(const Amount& amount) {
	Amount back = eastl::min(amount.Half(), m_debt);
	m_cash += amount - back;
	m_earned += amount;
	m_share += amount.Scale(c_floors[m_category].share, c_floors[m_category].sharePower);
	if (!back.IsZero()) {
		m_debt -= back;
		if (m_debt.IsZero()) {
			SetCorp("Paid in full. Let's not do that again.");
			printf("DIALTONE: debt paid calls=%d\n", m_calls);
		}
	}
}

bool BookSim::PressDigit(char digit) {
	if (m_ringing != Incoming::None || m_insiderTalking) {
		return false; // the phone is ringing, or somebody is on it
	}
	if (m_handLine < 0) {
		int8_t free = FreeLine();
		if (free < 0) {
			auto& line = m_lines[m_lastHandLine];
			if (line.state == BookLineState::Idle) {
				line.outcome = CallOutcome::AllBusy;
			}
			return false;
		}
		m_handLine = m_lastHandLine = free;
		auto& line = m_lines[free];
		line.state = BookLineState::Dialing;
		line.byMachine = false;
		line.digitCount = 0;
		line.outcome = CallOutcome::None;
		line.paid = Amount();
		printf("DIALTONE: hand start line=%d t=%d\n", free, m_simTick);
	}
	auto& line = m_lines[m_handLine];
	if (line.state != BookLineState::Dialing || line.digitCount >= BOOK_NUMBER_LENGTH) {
		return true;
	}
	line.digits[line.digitCount++] = digit;
	line.digits[line.digitCount] = 0;
	m_listener->OnDigit(m_handLine, digit);
	if (line.digitCount == BOOK_NUMBER_LENGTH) {
		line.timer = CONNECT_TICKS;
		printf("DIALTONE: hand dialed line=%d t=%d\n", m_handLine, m_simTick);
	}
	return true;
}

void BookSim::DeleteDigit(void) {
	if (m_handLine < 0) {
		return;
	}
	auto& line = m_lines[m_handLine];
	if (line.state != BookLineState::Dialing || line.digitCount == BOOK_NUMBER_LENGTH) {
		return;
	}
	if (--line.digitCount == 0) {
		line.state = BookLineState::Idle;
		m_handLine = -1;
	}
	line.digits[line.digitCount] = 0;
}

void BookSim::HangUp(void) {
	if (m_insiderTalking) {
		EndInsiderCall();
		return;
	}
	if (m_handLine < 0) {
		return;
	}
	auto& line = m_lines[m_handLine];
	bool calling = line.state == BookLineState::Ringing || line.state == BookLineState::Talking ||
				   line.digitCount == BOOK_NUMBER_LENGTH;
	line.state = BookLineState::Idle;
	line.outcome = calling ? CallOutcome::Abandoned : CallOutcome::None;
	line.paid = Amount();
	m_listener->OnHangUp(m_handLine);
	m_handLine = -1;
}

void BookSim::StartCall(uint8_t index) {
	auto& line = m_lines[index];
	line.book = 0;
	line.entry = ENTRY_NONE;
	bool ours = line.digits[0] == '5' && line.digits[1] == '5' && line.digits[2] == '5';
	uint16_t suffix = 0;
	for (uint8_t i = 3; i < BOOK_NUMBER_LENGTH; i++) {
		suffix = suffix * 10 + (line.digits[i] - '0');
		ours &= line.digits[i] >= '0' && line.digits[i] <= '9';
	}
	// any book you own counts, finished ones too
	for (uint8_t b = 0; ours && b < BOOK_COUNT && line.entry == ENTRY_NONE; b++) {
		if (!Owned(b)) {
			continue;
		}
		for (uint8_t i = 0; i < c_books[b].entries; i++) {
			if (m_numbers[b][i] == suffix) {
				line.book = b;
				line.entry = i;
				break;
			}
		}
	}
	if (ours && m_noteState >= 1 && m_noteState < 3 && suffix == m_noteNumber && !line.byMachine) {
		line.entry = ENTRY_NOTE;
	}
	if (ours && m_endState == 1 && suffix == m_endNumber && !line.byMachine) {
		line.entry = ENTRY_NOTE; // the same kind of call: it rings, then the scene takes over
		m_endSecret = false;
	}
	if (ours && m_firstNote && suffix == m_firstNote && !line.byMachine) {
		if (m_insiderState == INSIDER_ERRAND) {
			line.entry = ENTRY_INSIDER;
		} else if (m_endState == 1 && m_insiderState == INSIDER_SPARED) {
			line.entry = ENTRY_NOTE; // it rings outside the building
			m_endSecret = true;
		}
	}
	if (line.entry < BOOK_MAX_ENTRIES && !line.byMachine && BookNote(line.book) && line.entry == m_desks[line.book]) {
		line.entry = ENTRY_DESK;
	}
	m_calls++;

	line.state = BookLineState::Ringing;
	if (line.entry == ENTRY_DESK) {
		line.pending = CallOutcome::Desk;
		line.timer = NOTE_RING_TICKS;
		m_listener->OnRing(index);
		return;
	}
	if (line.entry == ENTRY_NOTE) {
		line.pending = CallOutcome::Note;
		line.timer = NOTE_RING_TICKS;
		m_listener->OnRing(index);
		return;
	}
	if (line.entry == ENTRY_INSIDER) {
		// it rings and rings; nobody there picks up for the corp
		line.pending = CallOutcome::NoAnswer;
		line.timer = NO_ANSWER_TICKS;
		m_listener->OnRing(index);
		return;
	}
	if (line.entry == ENTRY_NONE || m_duds[line.book][line.entry] ||
		m_status[line.book][line.entry] == uint8_t(Entry::Closed)) {
		line.pending = CallOutcome::NotInService;
		line.timer = DEAD_TICKS;
		m_dudCalls++;
		m_listener->OnDead(index);
		return;
	}

	line.gate = 0;
	// of the ones who listen, about a third buy; somebody who already did may again
	if (m_rand->rand(100) < PickupPercent(line.book)) {
		line.pending = m_rand->rand(100) < c_books[line.book].salePercent ? CallOutcome::Sold : CallOutcome::NoSale;
		line.timer = PICKUP_MIN_TICKS + m_rand->rand(91);
	} else if (m_rand->rand(2)) {
		line.pending = CallOutcome::HungUp;
		line.timer = PICKUP_MIN_TICKS + m_rand->rand(91);
	} else {
		line.pending = CallOutcome::NoAnswer;
		line.timer = NO_ANSWER_TICKS;
	}
	if (line.pending != CallOutcome::NoAnswer && c_books[line.book].category >= 2 &&
		m_rand->rand(100) < GATE_PERCENT) {
		line.gate = 1;
	}
	m_listener->OnRing(index);
}

void BookSim::EndCall(uint8_t index, CallOutcome outcome) {
	auto& line = m_lines[index];
	line.state = BookLineState::Idle;
	line.outcome = outcome;
	line.paid = Amount();
	if (line.entry == ENTRY_INSIDER && m_insiderState == INSIDER_ERRAND && ++m_errandCalls >= 2) {
		m_insiderState = INSIDER_CLOSED;
		m_errandEntry = ENTRY_NONE;
		SetCorp("Thank you. That one's taken care of.");
		printf("DIALTONE: insider errand closed\n");
	}
	if (line.entry < BOOK_MAX_ENTRIES) {
		const auto& book = c_books[line.book];
		uint8_t& status = m_status[line.book][line.entry];
		bool wasDone = BookDone(line.book);
		bool again = status != uint8_t(Entry::Unknown);
		// the perks double what a call pays, and a sale once more
		Amount fee = Money(book.fee).Doubled(m_perks[PERK_RATE]);
		Amount bonus = Money(book.bonus).Doubled(m_perks[PERK_RATE] + m_perks[PERK_CLOSER]);
		switch (outcome) {
			case CallOutcome::NotInService:
				if (status != uint8_t(Entry::Closed)) {
					status = uint8_t(Entry::Dud);
				}
				break;
			case CallOutcome::NoAnswer:
			case CallOutcome::HungUp:
			case CallOutcome::NoSale:
				line.paid = fee;
				if (status != uint8_t(Entry::Sold)) {
					status = uint8_t(outcome == CallOutcome::NoAnswer ? Entry::NoAnswer
									 : outcome == CallOutcome::HungUp ? Entry::HungUp
																	  : Entry::NoSale);
				}
				break;
			case CallOutcome::Sold:
				line.paid = fee + bonus;
				status = uint8_t(Entry::Sold);
				m_connects++;
				break;
			default:
				break;
		}
		if (again) {
			line.paid = line.paid.Percent(AGAIN_PERCENT);
		}
		if (outcome != CallOutcome::NotInService && line.book == m_errandBook && line.entry == m_errandEntry &&
			++m_errandCalls >= 2) {
			// done as asked: the corp pays for it, and the number is taken care of
			status = uint8_t(Entry::Closed);
			line.paid += bonus;
			m_errandEntry = ENTRY_NONE;
			SetCorp("Thank you. That one's taken care of.");
			printf("DIALTONE: errand done book=%d entry=%d\n", line.book + 1, line.entry);
		}
		Pay(line.paid);
		if (AnyUncalled()) {
			Unlist(line.book, line.entry); // called: the list has better things to do, until nothing is left
		}
		if (!wasDone && BookDone(line.book)) {
			m_finished |= 1u << line.book;
			printf("DIALTONE: book %d done calls=%d connects=%d earned=%s\n", line.book + 1, m_calls, m_connects,
				   AmountText(m_earned).text);
			m_listener->OnBookDone(line.book);
		}
	}
	printf("DIALTONE: call end line=%d machine=%d book=%d entry=%d outcome=%d paid=%s calls=%d t=%d\n", index,
		   line.byMachine, line.book + 1, line.entry, uint8_t(outcome), AmountText(line.paid).text, m_calls, m_simTick);
	if (outcome == CallOutcome::Sold) {
		m_listener->OnSold(index);
	} else {
		m_listener->OnHangUp(index);
	}
	if (index == m_handLine) {
		m_handLine = -1;
	}
	if (line.byMachine) {
		// the line it used rests before it dials on it again
		line.timer = AutodialPauseTicks();
	}
	CheckNote();
}

void BookSim::CheckNote(void) {
	CheckFloor();
	if (m_category == CATEGORY_COUNT - 1) {
		// the top floor: every executive book done gives the last number
		if (m_endState == 0 && FloorCalled() && m_earned >= Target() && m_debt.IsZero()) {
			m_endState = 1;
			SetCorp("One more call. 555-%04d.", m_endNumber);
			printf("DIALTONE: end number 555%04d calls=%d\n", m_endNumber, m_calls);
			m_listener->OnNote();
		}
		return;
	}
	for (uint8_t b = 0; b < RESIDENTIAL_BOOKS; b++) {
		if (!Owned(b) || !BookDone(b)) {
			return;
		}
	}
	if (m_noteState == 0) {
		m_noteState = 1;
		if (!m_firstNote) {
			m_firstNote = m_noteNumber;
		}
		printf("DIALTONE: note slipped in, 555%04d calls=%d earned=%s connects=%d\n", m_noteNumber, m_calls,
			   AmountText(m_earned).text, m_connects);
		m_listener->OnNote();
	}
}

void BookSim::TickLine(uint8_t index) {
	auto& line = m_lines[index];
	switch (line.state) {
		case BookLineState::Idle:
			// an autodialer line resting after its call
			if (line.byMachine && line.timer) {
				line.timer--;
			}
			break;
		case BookLineState::Dialing:
			if (line.byMachine && line.digitCount < BOOK_NUMBER_LENGTH) {
				if (++line.timer >= AutodialDigitTicks()) {
					line.timer = 0;
					char digit = line.digits[line.digitCount++];
					m_listener->OnDigit(index, digit);
					if (line.digitCount == BOOK_NUMBER_LENGTH) {
						line.timer = CONNECT_TICKS;
					}
				}
			} else if (line.digitCount == BOOK_NUMBER_LENGTH && --line.timer == 0) {
				StartCall(index);
			}
			break;
		case BookLineState::Ringing:
			// upstairs a receptionist may pick up first and put you through: the phone rings on
			if (line.timer == 1 && line.gate == 1) {
				line.gate = 2;
				line.timer = GATE_TICKS;
				printf("DIALTONE: gatekeeper line=%d\n", index);
				break;
			}
			// the scene can keep a pick-up ringing while the caller's voice line loads
			if (line.timer == 1 &&
				(line.pending == CallOutcome::Sold || line.pending == CallOutcome::NoSale ||
				 line.pending == CallOutcome::HungUp) &&
				m_listener->HoldPickUp(index)) {
				break;
			}
			if (--line.timer) {
				break;
			}
			if (line.pending == CallOutcome::Sold || line.pending == CallOutcome::NoSale) {
				line.state = BookLineState::Talking;
				line.timer = line.pending == CallOutcome::Sold ? PitchTicks() : NO_SALE_TICKS;
				printf("DIALTONE: listening line=%d machine=%d %s ticks=%d\n", index, line.byMachine,
					   line.pending == CallOutcome::Sold ? "sale" : "no-sale", line.timer);
				m_listener->OnHangUp(index); // ringback stops, they are listening
			} else if (line.pending == CallOutcome::HungUp || line.pending == CallOutcome::Desk) {
				line.state = BookLineState::Talking;
				line.timer = line.pending == CallOutcome::Desk ? DESK_TALK_TICKS : HANG_UP_TALK_TICKS;
				m_listener->OnHangUp(index);
			} else if (line.pending == CallOutcome::Note) {
				if (m_endState == 1) {
					m_endState = 2;
				} else {
					m_noteState = 2;
				}
				line.state = BookLineState::Idle;
				line.outcome = CallOutcome::Note;
				if (index == m_handLine) {
					m_handLine = -1;
				}
				m_listener->OnHangUp(index);
				printf("DIALTONE: note answered calls=%d earned=%s connects=%d\n", m_calls, AmountText(m_earned).text,
					   m_connects);
				m_listener->OnNoteAnswered();
			} else {
				EndCall(index, line.pending);
			}
			break;
		case BookLineState::Talking:
			// the call stays on the line while the caller's voice is unfinished
			if (line.timer == 1 && m_listener->HoldTalk(index)) {
				break;
			}
			if (--line.timer == 0) {
				EndCall(index, line.pending);
			}
			break;
		default:
			break;
	}
}

uint8_t BookSim::AutoLinesAt(uint8_t level) const {
	if (!level) {
		return 0;
	}
	// one line stays the handset's; with a single line the two take turns on it
	uint8_t cap = m_lineCount > 1 ? m_lineCount - 1 : 1;
	return eastl::min(level, cap);
}

uint8_t BookSim::AutoActive(void) const {
	uint8_t n = 0;
	for (uint8_t i = 0; i < m_lineCount; i++) {
		n += m_lines[i].byMachine && m_lines[i].state != BookLineState::Idle;
	}
	return n;
}

uint8_t BookSim::AutodialDigitTicks(uint8_t motor) const {
	static constexpr uint8_t ticks[MAX_MOTOR + 1] = {40, 22, 10};
	return ticks[motor];
}

uint16_t BookSim::AutodialPauseTicks(uint8_t motor) const {
	static constexpr uint16_t ticks[MAX_MOTOR + 1] = {180, 100, 50};
	return ticks[motor];
}

void BookSim::TickAutodialer(void) {
	// up to AutoLines() calls at once, straight down its list and round again, duds and all
	if (m_autoStagger) {
		m_autoStagger--;
	}
	if (!m_autoLevel || m_queueLength == 0 || m_autoStagger) {
		return;
	}
	// resting lines count against it, so one level is still one call and a rest, as in phase 1
	uint8_t busy = 0;
	for (uint8_t i = 0; i < m_lineCount; i++) {
		busy += m_lines[i].byMachine && (m_lines[i].state != BookLineState::Idle || m_lines[i].timer);
	}
	if (busy >= AutoLines()) {
		return;
	}
	int8_t free = -1;
	for (uint8_t i = 0; i < m_lineCount; i++) {
		const auto& l = m_lines[i];
		if (l.state == BookLineState::Idle && i != m_handLine && !(l.byMachine && l.timer)) {
			free = i;
			break;
		}
	}
	if (free < 0) {
		return;
	}
	// the next number on the list that no other line of its is already calling
	int8_t pick = -1;
	for (uint8_t k = 0; k < m_queueLength && pick < 0; k++) {
		if (m_queueCursor >= m_queueLength) {
			m_queueCursor = 0;
		}
		const auto& item = m_queue[m_queueCursor];
		m_queueCursor++; // wrapped when it is next used, so numbers listed meanwhile still get their turn
		bool taken = false;
		for (uint8_t i = 0; i < m_lineCount; i++) {
			const auto& l = m_lines[i];
			taken |= l.byMachine && l.state != BookLineState::Idle && l.book == item.book && l.entry == item.entry;
		}
		if (!taken) {
			pick = int8_t((m_queueCursor + m_queueLength - 1) % m_queueLength);
		}
	}
	if (pick < 0) {
		return;
	}
	const auto& item = m_queue[pick];
	auto& line = m_lines[free];
	line.state = BookLineState::Dialing;
	line.byMachine = true;
	line.digitCount = 0;
	line.timer = 0;
	line.outcome = CallOutcome::None;
	line.paid = Amount();
	line.book = item.book;
	line.entry = item.entry;
	EntryNumber(item.book, item.entry, line.digits);
	m_autoStagger = AUTO_STAGGER_TICKS;
	// its readout follows one call, and moves on when that one is over
	if (m_autoShown < 0 || m_lines[m_autoShown].state == BookLineState::Idle || !m_lines[m_autoShown].byMachine) {
		m_autoShown = free;
	}
	printf("DIALTONE: autodial line=%d 555-%04d active=%d/%d\n", free, m_numbers[item.book][item.entry], AutoActive(),
		   AutoLines());
}

uint8_t BookSim::PruneQueue(void) {
	uint8_t kept = 0, cursor = 0;
	for (uint8_t i = 0; i < m_queueLength; i++) {
		const auto& item = m_queue[i];
		if (Owned(item.book)) {
			if (i < m_queueCursor) {
				cursor++;
			}
			m_queue[kept++] = item;
		}
	}
	uint8_t dropped = m_queueLength - kept;
	m_queueLength = kept;
	m_queueCursor = cursor;
	if (dropped) {
		printf("DIALTONE: list dropped %d numbers from books that are not yours, %d left\n", dropped, kept);
	}
	return dropped;
}

bool BookSim::AnyUncalled(void) const {
	for (uint8_t b = 0; b < BOOK_COUNT; b++) {
		if (Owned(b) && !BookDone(b)) {
			return true;
		}
	}
	return false;
}

void BookSim::Unlist(uint8_t book, uint8_t entry) {
	if (IsQueued(book, entry)) {
		ToggleQueued(book, entry);
	}
}

bool BookSim::IsQueued(uint8_t book, uint8_t entry) const {
	for (uint8_t i = 0; i < m_queueLength; i++) {
		if (m_queue[i].book == book && m_queue[i].entry == entry) {
			return true;
		}
	}
	return false;
}

bool BookSim::ToggleQueued(uint8_t book, uint8_t entry) {
	for (uint8_t i = 0; i < m_queueLength; i++) {
		if (m_queue[i].book == book && m_queue[i].entry == entry) {
			for (uint8_t j = i; j + 1 < m_queueLength; j++) {
				m_queue[j] = m_queue[j + 1];
			}
			m_queueLength--;
			if (m_queueCursor > i) {
				m_queueCursor--;
			}
			return true;
		}
	}
	if (m_queueLength >= QueueCapacity()) {
		return false;
	}
	m_queue[m_queueLength++] = {book, entry};
	return true;
}

void BookSim::CheckFloor(void) {
	// she rings after every book you finish on the two floors above the ground one, unless the corp had you
	// close her number
	bool insider = (m_category == 1 || m_category == 2) && m_insiderState != INSIDER_CLOSED &&
				   m_insiderCalls < BooksDoneIn(m_category);
	if (insider && !m_insiderDue && !m_insiderTimer) {
		m_insiderTimer = INSIDER_TICKS;
	}
	m_insiderDue = insider;
	bool promotion = PromotionReady();
	if (promotion && !m_promotionDue && m_supTimer > PROMOTION_TICKS) {
		m_supTimer = PROMOTION_TICKS; // the corp's next call is about that, and soon
	}
	m_promotionDue = promotion;
}

void BookSim::NoteSceneOver(void) {
	m_noteState = 3;
	CheckFloor();
}

void BookSim::StartRinging(Incoming who) {
	m_ringing = who;
	m_ringTimer = RING_TICKS;
	m_dueTicks = 0;
	printf("DIALTONE: incoming %d calls=%d t=%d\n", uint8_t(who), m_calls, m_simTick);
	m_listener->OnIncoming(who, IncomingEvent::Ringing);
}

void BookSim::TickIncoming(void) {
	if (m_noteState == 2 || m_endState == 2) {
		return; // the note's call has the room to itself
	}
	if (m_insiderTalking) {
		if (m_insiderTimer) {
			m_insiderTimer--;
		} else if (!m_listener->HoldInsider()) {
			EndInsiderCall();
		}
		return;
	}
	if (m_ringing != Incoming::None) {
		if (--m_ringTimer == 0) {
			Missed();
		}
		return;
	}
	// someone listening on your own line holds the corp's clock
	bool own = m_handLine >= 0;
	if (m_supTimer && !(own && m_lines[m_handLine].state == BookLineState::Talking)) {
		m_supTimer--;
	}
	if (m_insiderDue && m_insiderTimer) {
		m_insiderTimer--;
	}
	bool insider = m_insiderDue && !m_insiderTimer;
	// his call upstairs lets her have the last word first
	bool corp = !m_supTimer && !(m_promotionDue && insider);
	if (insider || corp) {
		m_dueTicks = eastl::min<uint16_t>(m_dueTicks + 1, DUE_PATIENCE_TICKS);
	}
	m_freeTicks = own ? 0 : eastl::min<uint16_t>(m_freeTicks + 1, GRACE_TICKS);
	if (own || !(insider || corp) || (m_freeTicks < GRACE_TICKS && m_dueTicks < DUE_PATIENCE_TICKS) ||
		m_listener->RoomBusy()) {
		return;
	}
	StartRinging(insider ? Incoming::Insider : m_promotionDue ? Incoming::Promotion : Incoming::Corp);
}

void BookSim::Missed(void) {
	Incoming who = m_ringing;
	m_ringing = Incoming::None;
	if (who == Incoming::Insider) {
		m_insiderTimer = INSIDER_AGAIN_TICKS; // she tries again until you pick up
	} else if (who == Incoming::Promotion) {
		m_supTimer = PROMOTION_AGAIN_TICKS;
	} else {
		m_supTimer = 60 * 60;
		Amount fine = eastl::min(Money(MISSED_CALL_FINE), m_cash);
		m_cash -= fine;
		SetCorp("You missed my call. -$%s.", AmountText(fine).text);
	}
	printf("DIALTONE: incoming %d missed cash=%s\n", uint8_t(who), AmountText(m_cash).text);
	m_listener->OnIncoming(who, IncomingEvent::Missed);
}

void BookSim::EndInsiderCall(void) {
	m_insiderTalking = false;
	m_insiderTimer = INSIDER_TICKS;
	m_freeTicks = 0;
	CheckFloor();
	printf("DIALTONE: insider call %d over\n", m_insiderCalls);
	m_listener->OnIncoming(Incoming::Insider, IncomingEvent::Over);
}

Incoming BookSim::Answer(void) {
	Incoming who = m_ringing;
	m_ringing = Incoming::None;
	m_freeTicks = 0;
	switch (who) {
		case Incoming::None:
			return who;
		case Incoming::Insider:
			m_insiderTalking = true;
			m_insiderCalls++;
			m_insiderTimer = INSIDER_TALK_TICKS;
			break;
		case Incoming::Promotion:
			// no more quota down here
			m_quota = 0;
			m_supTimer = PROMOTION_AGAIN_TICKS;
			break;
		default:
			AnswerCorp();
			break;
	}
	printf("DIALTONE: incoming %d answered\n", uint8_t(who));
	m_listener->OnIncoming(who, IncomingEvent::Answered);
	return who;
}

void BookSim::AnswerCorp(void) {
	// the quota is per line you own, so it stays reachable by hand on one line; m_supervisorCalls is
	// your standing with the corp: up one per quota met, down one per quota missed
	bool met = m_quota != 0 && QuotaDone() >= m_quota;
	m_supResult = m_quota == 0 ? 0 : met ? 1 : 2;
	if (m_quota != 0) {
		if (met) {
			m_supervisorCalls++;
		} else if (m_supervisorCalls) {
			m_supervisorCalls--;
		}
	}
	uint16_t perLine = eastl::min<uint16_t>(QUOTA_PER_LINE_BASE + QUOTA_PER_LINE_STEP * m_supervisorCalls,
											QUOTA_PER_LINE_MAX);
	uint16_t next = perLine * m_lineCount;
	if (m_quota == 0) {
		SetCorp(m_transfers || m_promotions ? "New desk. %d calls by my next." : "Welcome aboard. %d calls by my next.", next);
	} else if (met) {
		Amount bonus = Money(m_quota / 2);
		Pay(bonus);
		SetCorp("Quota met, +$%s. Now %d calls.", AmountText(bonus).text, next);
	} else {
		Amount fine = eastl::min(Money(m_quota - QuotaDone()), m_cash);
		m_cash -= fine;
		SetCorp("%d of %d calls? -$%s. Now %d.", QuotaDone(), m_quota, AmountText(fine).text, next);
	}
	if (m_category >= 2) {
		SetErrand();
	}
	printf("DIALTONE: supervisor answered quota %d/%d next=%d cash=%s\n", QuotaDone(), m_quota, next,
		   AmountText(m_cash).text);
	m_quota = next;
	m_quotaFrom = m_calls;
	m_supTimer = (180 + m_rand->rand(61)) * 60;
	CheckNote(); // the bonus may have been what was missing
}

void BookSim::SetErrand(void) {
	// a live number in a book of yours, not yet sold or closed
	uint8_t books[BOOK_COUNT], n = 0;
	for (uint8_t b = 0; b < BOOK_COUNT; b++) {
		if (Owned(b) && !BookDone(b)) {
			books[n++] = b;
		}
	}
	m_errandEntry = ENTRY_NONE;
	m_errandCalls = 0;
	if (m_insiderState == INSIDER_ERRAND) {
		m_insiderState = INSIDER_SPARED; // it lapsed
		printf("DIALTONE: insider errand lapsed\n");
	}
	if (m_category == 2 && m_insiderState == INSIDER_NONE && m_firstNote) {
		// the first errand upstairs is the sticky note's number, and nothing says so
		m_insiderState = INSIDER_ERRAND;
		SetCorp("555-%04d expects us. Twice, today.", m_firstNote);
		printf("DIALTONE: errand insider 555%04d\n", m_firstNote);
		return;
	}
	for (uint8_t tries = 0; n && tries < 40 && m_errandEntry == ENTRY_NONE; tries++) {
		uint8_t b = books[m_rand->rand(n)];
		uint8_t i = m_rand->rand(c_books[b].entries);
		uint8_t status = m_status[b][i];
		if (!m_duds[b][i] && status != uint8_t(Entry::Sold) && status != uint8_t(Entry::Closed)) {
			m_errandBook = b;
			m_errandEntry = i;
		}
	}
	if (m_errandEntry != ENTRY_NONE) {
		SetCorp("555-%04d expects us. Twice, today.", m_numbers[m_errandBook][m_errandEntry]);
		printf("DIALTONE: errand book=%d entry=%d 555%04d\n", m_errandBook + 1, m_errandEntry,
			   m_numbers[m_errandBook][m_errandEntry]);
	}
}

uint32_t BookSim::AutomationPrice(uint32_t base) const {
	return base * (100 - PERK_DISCOUNT_PERCENT * m_perks[PERK_AUTOMATION]) / 100;
}

bool BookSim::ShopLocked(uint8_t item) const {
	bool level = m_autoLevel >= AUTO_RESIDENTIAL_MAX && m_autoLevel < AUTO_MAX && m_category == 0;
	return level && (item == 1 || (item == 0 && m_lineCount > m_autoLevel));
}

bool BookSim::ShopNeedsLine(uint8_t item) const { return item == 1 && m_lineCount < m_autoLevel + 2; }

bool BookSim::ShopNeedsLevel(uint8_t item) const { return item == 0 && m_lineCount >= m_autoLevel + 2; }

Amount BookSim::ShopPrice(uint8_t item) const {
	// the table's books pay about four times as much on every floor up, so the desk costs four times as much; and
	// a floor has fewer calls to pay for it than it first had, so 60% of that
	return Money(ShopBasePrice(item)).Percent(60u << (2 * m_category));
}

uint32_t BookSim::ShopBasePrice(uint8_t item) const {
	switch (item) {
		case 0:
			return m_lineCount < BOOK_MAX_LINES ? LINE_BASE_PRICE << (m_lineCount - 1) : 0;
		case 1: {
			if (m_autoLevel >= AUTO_MAX) {
				return 0;
			}
			uint32_t base = AUTODIALER_PRICE << m_autoLevel;
			if (m_autoLevel >= AUTO_RESIDENTIAL_MAX) {
				base *= AUTO_HIGH_TIER_FACTOR;
			}
			return AutomationPrice(base);
		}
		case 2:
			return m_autoLevel && m_motor < MAX_MOTOR ? AutomationPrice(MOTOR_PRICES[m_motor]) : 0;
		default:
			return m_autoLevel && m_tray < MAX_TRAY ? AutomationPrice(TRAY_PRICES[m_tray]) : 0;
	}
}

bool BookSim::Buy(uint8_t item) {
	Amount price = ShopPrice(item);
	if (price.IsZero() || m_cash < price || ShopLocked(item) || ShopNeedsLine(item) || ShopNeedsLevel(item)) {
		return false;
	}
	m_cash -= price;
	switch (item) {
		case 0:
			m_lines[m_lineCount++].state = BookLineState::Idle;
			break;
		case 1:
			m_autoLevel++;
			break;
		case 2:
			m_motor++;
			break;
		default:
			m_tray++;
			break;
	}
	printf("DIALTONE: bought item %d price=%s cash=%s lines=%d auto=%d (runs %d) motor=%d tray=%d\n", item,
		   AmountText(price).text, AmountText(m_cash).text, m_lineCount, m_autoLevel, AutoLines(), m_motor, m_tray);
	return true;
}

uint8_t BookSim::NumbersLeft(void) const {
	uint8_t left = 0;
	for (uint8_t b = 0; b < BOOK_COUNT; b++) {
		if (c_books[b].category == m_category) {
			left += c_books[b].entries - BookDialed(b);
		}
	}
	// the ground floor's last one is on the note
	return left ? left : FloorCalled() ? 0 : 1;
}

bool BookSim::FloorCalled(void) const {
	return m_category == 0 ? m_noteState == 3 && BooksDoneIn(0) == BooksIn(0) : BooksDoneIn(m_category) == BooksIn(m_category);
}

bool BookSim::PromotionReady(void) const {
	// the top floor ends on a call, not a promotion
	return m_category < CATEGORY_COUNT - 1 && FloorCalled() && m_earned >= Target() && m_debt.IsZero();
}

// the square root of everything earned in this game, less what was paid for it already: many small transfers
// pay the same as one
Amount BookSim::TransferStanding(void) const { return m_share.Root() - m_claimed; }

bool BookSim::CanTransfer(void) const {
	return m_noteState != 2 && m_endState != 2 && BooksDoneIn(m_category) && !TransferStanding().IsZero();
}

void BookSim::Transfer(void) {
	Amount pay = TransferStanding();
	m_standing += pay;
	m_claimed += pay;
	m_transfers += m_transfers < 255;
	if (GameKnown()) {
		m_earlierCalls += m_calls;
		m_earlierSales += m_connects;
	}
	printf("DIALTONE: transfer #%d on %s standing +%s = %s (calls=%d earned=%s)\n", m_transfers,
		   c_categories[m_category], AmountText(pay).text, AmountText(m_standing).text, m_calls, AmountText(m_earned).text);
	// the same numbers, and you remember which are dead
	for (uint8_t b = 0; b < BOOK_COUNT; b++) {
		for (uint8_t i = 0; i < BOOK_MAX_ENTRIES; i++) {
			if (m_status[b][i] != uint8_t(Entry::Dud) && m_status[b][i] != uint8_t(Entry::Closed)) {
				m_status[b][i] = 0;
			}
		}
	}
	NewDesk();
	SetCorp("New desk. Same view.");
}

void BookSim::Promote(void) {
	if (GameKnown()) {
		m_earlierCalls += m_calls;
		m_earlierSales += m_connects;
	}
	m_promotions++;
	m_category = eastl::min<uint8_t>(m_category + 1, CATEGORY_COUNT - 1);
	printf("DIALTONE: promoted #%d to %s (calls=%d sales=%d)\n", m_promotions, c_categories[m_category], m_calls,
		   m_connects);
	// new books, a new desk
	m_seed = m_seed * 1664525u + 1013904223u;
	Generate();
	ResetRun();
	CheckFloor();
	SetCorp("Promoted. Do not let it show.");
#ifdef DIALTONE_SEED
	for (uint8_t b = 0; b < BOOK_COUNT; b++) {
		if (c_books[b].category == m_category) {
			printf("DIALTONE: book %d", b + 1);
			for (uint8_t i = 0; i < c_books[b].entries; i++) {
				printf(" 555%04d%s", m_numbers[b][i], m_duds[b][i] ? "x" : "");
			}
			printf("\n");
		}
	}
#endif
}

uint8_t BookSim::PerkMax(uint8_t perk) { return c_perkRules[perk].max; }

Amount BookSim::PerkPrice(uint8_t perk) const {
	const auto& rule = c_perkRules[perk];
	if (m_perks[perk] >= rule.max) {
		return Amount();
	}
	Amount price = rule.price;
	for (uint8_t i = 0; i < m_perks[perk]; i++) {
		price = price.Scale(rule.growth, 0);
	}
	return price;
}

bool BookSim::BuyPerk(uint8_t perk) {
	Amount price = PerkPrice(perk);
	if (price.IsZero() || m_standing < price || PerkLocked(perk)) {
		return false;
	}
	m_standing -= price;
	m_perks[perk]++;
	// it is for the desk you are about to sit down at
	NewDesk();
	printf("DIALTONE: perk %s lv%d price=%s standing=%s\n", c_perkNames[perk], m_perks[perk], AmountText(price).text,
		   AmountText(m_standing).text);
	return true;
}

// every owned number called, nothing in flight and too little cash for the cheapest book on sale: nobody
// could ever pay for the next book, so the corp advances the cheapest one. Its price is owed, on top of whatever
// still is: spending first saves nothing, and nobody is stuck with a finished book and a debt either
void BookSim::CheckRescue(void) {
	if (m_ringing != Incoming::None || LinesBusy() || AutoActive()) {
		return;
	}
	for (uint8_t b = 0; b < BOOK_COUNT; b++) {
		if (Owned(b) && !BookDone(b)) {
			return;
		}
	}
	uint8_t books[BOOK_COUNT];
	uint8_t count = ForSaleList(books);
	if (!count) {
		return;
	}
	uint8_t cheapest = books[0];
	for (uint8_t i = 1; i < count; i++) {
		if (c_books[books[i]].price < c_books[cheapest].price) {
			cheapest = books[i];
		}
	}
	if (m_cash >= BookPrice(cheapest)) {
		return;
	}
	m_owned |= 1u << cheapest;
	m_debt += BookPrice(cheapest);
	SetCorp("Take this one. You owe us $%s.", AmountText(m_debt).text);
	printf("DIALTONE: corp advanced book %d %s cash=%s price=%s debt=%s\n", cheapest + 1, c_books[cheapest].name,
		   AmountText(m_cash).text, AmountText(BookPrice(cheapest)).text, AmountText(m_debt).text);
	m_listener->OnBookGiven(cheapest);
}

void BookSim::Tick(uint32_t ticks) {
	while (ticks--) {
		m_simTick++;
		for (uint8_t i = 0; i < m_lineCount; i++) {
			TickLine(i);
		}
		TickAutodialer();
		TickIncoming();
		if (m_simTick % 60 == 0) {
			CheckRescue();
		}
		// a quiet corp line gets a new line of flavour now and then, not while something else is to be done
		if (++m_corpIdle >= 25 * 60 && m_ringing == Incoming::None && !m_promotionDue && m_noteState != 1 &&
			m_endState != 1) {
			SetCorp("%s", c_corpIdle[m_rand->rand(sizeof(c_corpIdle) / sizeof(c_corpIdle[0]))]);
		}
	}
}

void BookSim::Save(BookSave& out) const {
	out = BookSave{};
	out.seed = m_seed;
	out.cash = m_cash;
	out.earned = m_earned;
	out.calls = m_calls;
	out.connects = m_connects;
	out.dudCalls = m_dudCalls;
	out.share = m_share;
	out.claimed = m_claimed;
	out.finished = m_finished;
	out.transfers = m_transfers;
	for (uint8_t b = 0; b < BOOK_COUNT; b++) {
		for (uint8_t i = 0; i < BOOK_MAX_ENTRIES; i += 2) {
			out.status[b][i / 2] = (m_status[b][i] & 0xf) | (m_status[b][i + 1] << 4);
		}
	}
	out.lines = m_lineCount;
	out.autoLevel = m_autoLevel;
	out.motor = m_motor;
	out.tray = m_tray;
	out.queueLength = m_queueLength;
	out.queueCursor = m_queueCursor;
	for (uint8_t i = 0; i < QUEUE_MAX; i++) {
		out.queue[i] = m_queue[i];
	}
	// a call cut off by the save is not over
	out.noteState = (m_noteState == 2 ? 1 : m_noteState) | uint8_t(m_insiderCalls << 4);
	out.endState = (m_endState == 2 ? 1 : m_endState) | uint8_t(m_insiderState << 4);
	out.firstNote = m_firstNote;
	out.debt = m_debt;
	out.earlierCalls = m_earlierCalls;
	out.earlierSales = m_earlierSales;
	out.owned = m_owned;
	out.supervisorCalls = m_supervisorCalls;
	out.quota = m_quota;
	out.quotaFrom = m_quotaFrom;
	out.standing = m_standing;
	for (uint8_t p = 0; p < PERK_COUNT; p++) {
		out.perks[p] = m_perks[p];
	}
	out.category = m_category;
	out.promotions = m_promotions;
}

void BookSim::Migrate(const BookSaveV1& in, BookSaveV2& out) {
	out = BookSaveV2{};
	out.seed = in.seed;
	out.cash = in.cash;
	out.earned = in.earned;
	out.calls = in.calls;
	out.connects = in.connects;
	out.dudCalls = in.dudCalls;
	// phase 1 handed you the books in order: every finished one and the first unfinished one are yours
	bool open = true;
	for (uint8_t b = 0; b < RESIDENTIAL_BOOKS; b++) {
		uint8_t dialed = 0;
		for (uint8_t i = 0; i < BOOK_MAX_ENTRIES; i++) {
			out.status[b][i] = in.status[b][i];
			dialed += i < c_books[b].entries && in.status[b][i] != 0;
		}
		if (open) {
			out.owned |= 1 << b;
		}
		open &= dialed == c_books[b].entries;
	}
	out.lines = in.lines;
	out.autoLevel = in.autodialer ? 1 : 0;
	out.motor = in.motor;
	out.tray = in.tray;
	out.queueLength = in.queueLength;
	out.queueCursor = in.queueCursor;
	for (uint8_t i = 0; i < QUEUE_MAX; i++) {
		out.queue[i] = in.queue[i];
	}
	out.noteState = in.noteState;
	out.supervisorCalls = in.supervisorCalls;
	out.quota = in.quota;
	out.quotaFrom = in.quotaFrom;
	printf("DIALTONE: migrated a phase 1 save: owned=%02x auto=%d cash=%d calls=%d note=%d\n", out.owned,
		   out.autoLevel, out.cash, out.calls, out.noteState);
}

// what version 2 already had and nothing since has changed
template <typename In, typename Out>
static void CarryOver(const In& in, Out& out) {
	out.seed = in.seed;
	out.calls = in.calls;
	out.connects = in.connects;
	out.dudCalls = in.dudCalls;
	out.standing = in.standing;
	out.lines = in.lines;
	out.autoLevel = in.autoLevel;
	out.motor = in.motor;
	out.tray = in.tray;
	out.queueLength = in.queueLength;
	out.queueCursor = in.queueCursor;
	for (uint8_t i = 0; i < QUEUE_MAX; i++) {
		out.queue[i] = in.queue[i];
	}
	out.noteState = in.noteState;
	out.owned = in.owned;
	out.supervisorCalls = in.supervisorCalls;
	out.quota = in.quota;
	out.quotaFrom = in.quotaFrom;
	for (uint8_t p = 0; p < OLD_PERK_COUNT; p++) {
		out.perks[p] = in.perks[p];
	}
	out.category = in.category;
	out.promotions = in.promotions;
}

void BookSim::Migrate(const BookSaveV2& in, BookSaveV4& out) {
	out = BookSaveV4{};
	out.cash = in.cash;
	out.earned = in.earned;
	for (uint8_t b = 0; b < 5; b++) {
		for (uint8_t i = 0; i < BOOK_MAX_ENTRIES; i += 2) {
			out.status[b][i / 2] = (in.status[b][i] & 0xf) | (in.status[b][i + 1] << 4);
		}
	}
	CarryOver(in, out);
	MigrateV3(out);
	printf("DIALTONE: migrated a version 2 save: owned=%02x cash=%d calls=%d category=%d\n", out.owned, out.cash,
		   out.calls, out.category);
}

void BookSim::Migrate(const BookSaveV4& in, BookSave& out) {
	out = BookSave{};
	uint8_t floor = eastl::min<uint8_t>(in.category, CATEGORY_COUNT - 1);
	const auto& rule = c_floors[floor];
	auto money = [&](uint32_t amount) { return Amount(amount).Scale(rule.digit, rule.power); };
	out.cash = money(in.cash);
	out.earned = money(in.earned);
	out.debt = money(in.debt);
	// the books are shorter now. Every one of the floor's called to its new end: the promotion that was on offer
	// stays on offer
	bool all = true;
	for (uint8_t b = 0; b < BOOK_COUNT; b++) {
		uint8_t called = 0;
		for (uint8_t i = 0; i < BOOK_MAX_ENTRIES; i++) {
			uint8_t entry = (in.status[b][i / 2] >> (i & 1 ? 4 : 0)) & 0xf;
			called += i < c_books[b].entries && entry;
		}
		for (uint8_t i = 0; i < BOOK_MAX_ENTRIES / 2; i++) {
			out.status[b][i] = in.status[b][i];
		}
		if (c_books[b].category == floor) {
			bool done = (in.owned & (1u << b)) && called == c_books[b].entries;
			out.finished |= uint16_t(done << b);
			all &= done;
		}
	}
	if (all) {
		out.earned = eastl::max(out.earned, Amount::Of(rule.target, rule.targetPower));
		out.debt = Amount();
	}
	// a game from before transfers never got to take one. It has the share it would have by now: this floor's, and
	// the target of every floor below. The first transfer pays for all of it
	out.share = out.earned.Scale(rule.share, rule.sharePower);
	for (uint8_t f = 0; f < floor; f++) {
		out.share += Amount::Of(c_floors[f].target, c_floors[f].targetPower).Scale(c_floors[f].share, c_floors[f].sharePower);
	}
	CarryOver(in, out);
	out.endState = in.endState;
	out.firstNote = in.firstNote;
	out.earlierCalls = in.earlierCalls;
	out.earlierSales = in.earlierSales;
	printf("DIALTONE: migrated a version 4 save: cash=%s earned=%s all=%d\n", AmountText(out.cash).text,
		   AmountText(out.earned).text, all);
}

void BookSim::MigrateV3(BookSaveV4& save) {
	save.debt = 0;
	save.noteState |= BookSaveV4::CALLS_UNKNOWN << 4;
	save.earlierCalls = save.earlierSales = save.promotions ? BookSaveV4::UNKNOWN : 0;
}

void BookSim::Load(const BookSave& in) {
	m_seed = in.seed;
	Generate();
	m_cash = in.cash;
	m_debt = in.debt;
	m_share = in.share;
	m_claimed = in.claimed;
	m_finished = in.finished;
	m_transfers = in.transfers;
	m_earlierCalls = in.earlierCalls;
	m_earlierSales = in.earlierSales;
	m_earned = in.earned;
	m_calls = in.calls;
	m_connects = in.connects;
	m_dudCalls = in.dudCalls;
	for (uint8_t b = 0; b < BOOK_COUNT; b++) {
		for (uint8_t i = 0; i < BOOK_MAX_ENTRIES; i++) {
			uint8_t entry = (in.status[b][i / 2] >> (i & 1 ? 4 : 0)) & 0xf;
			m_status[b][i] = i < c_books[b].entries && entry <= uint8_t(Entry::Closed) ? entry : 0;
		}
	}
	m_category = eastl::min<uint8_t>(in.category, CATEGORY_COUNT - 1);
	m_owned = in.owned & ((1u << BOOK_COUNT) - 1);
	for (uint8_t b = 0; b < BOOK_COUNT && !m_owned; b++) {
		if (c_books[b].category == m_category && c_books[b].price == 0) {
			m_owned = 1u << b; // the category's first book
		}
	}
	m_lineCount = eastl::clamp<uint8_t>(in.lines, 1, BOOK_MAX_LINES);
	for (uint8_t i = 0; i < BOOK_MAX_LINES; i++) {
		m_lines[i] = BookLine();
		m_lines[i].state = i < m_lineCount ? BookLineState::Idle : BookLineState::Locked;
	}
	m_handLine = -1;
	m_lastHandLine = 0;
	m_autoLevel = eastl::min<uint8_t>(in.autoLevel, AUTO_MAX);
	m_motor = eastl::min<uint8_t>(in.motor, MAX_MOTOR);
	m_tray = eastl::min<uint8_t>(in.tray, MAX_TRAY);
	m_autoStagger = 0;
	m_autoShown = -1;
	m_queueLength = 0;
	for (uint8_t i = 0; i < eastl::min<uint8_t>(in.queueLength, QueueCapacity()); i++) {
		if (in.queue[i].book < BOOK_COUNT && in.queue[i].entry < c_books[in.queue[i].book].entries) {
			m_queue[m_queueLength++] = in.queue[i];
		}
	}
	m_queueCursor = m_queueLength ? in.queueCursor % m_queueLength : 0;
	PruneQueue();
	m_noteState = eastl::min<uint8_t>(in.noteState & 0xf, 3);
	m_endState = m_category == CATEGORY_COUNT - 1 ? eastl::min<uint8_t>(in.endState & 0xf, 1) : 0;
	m_insiderState = eastl::min<uint8_t>(in.endState >> 4, INSIDER_CLOSED);
	if (m_insiderState == INSIDER_ERRAND) {
		m_insiderState = INSIDER_SPARED; // the errand did not survive the save
	}
	m_firstNote = in.firstNote < 10000 ? in.firstNote : 0;
	if (m_category == 0 && m_firstNote) {
		m_noteNumber = m_firstNote; // the same note, whatever the books' lengths make of the seed now
	}
	m_supervisorCalls = in.supervisorCalls;
	m_quota = in.quota;
	m_quotaFrom = eastl::min(in.quotaFrom, m_calls);
	m_ringing = Incoming::None;
	m_freeTicks = m_dueTicks = 0;
	m_insiderTalking = false;
	// a save from before she rang has none of her calls counted: she makes the latest one, not all of them
	uint8_t done = BooksDoneIn(m_category);
	uint8_t calls = in.noteState >> 4;
	m_insiderCalls = calls != BookSave::CALLS_UNKNOWN ? eastl::min(calls, BooksIn(m_category)) : done ? done - 1 : 0;
	m_insiderTimer = INSIDER_TICKS;
	m_supTimer = FIRST_SUPERVISOR_TICKS;
	m_promotionDue = false;
	m_standing = in.standing;
	for (uint8_t p = 0; p < PERK_COUNT; p++) {
		m_perks[p] = eastl::min(in.perks[p], PerkMax(p));
	}
	m_promotions = in.promotions;
	CheckNote();
	printf("DIALTONE: books loaded seed=%08x cash=%s calls=%d owned=%02x done=%d note=%d category=%d standing=%s\n",
		   m_seed, AmountText(m_cash).text, m_calls, m_owned, BooksDoneIn(m_category), m_noteState, m_category,
		   AmountText(m_standing).text);
}

void BookSim::DebugFirstDone(void) {
	for (uint8_t i = 0; i < c_books[0].entries; i++) {
		m_status[0][i] = uint8_t(m_duds[0][i] ? Entry::Dud : Entry::NoAnswer);
		m_calls++;
	}
	m_finished |= 1;
	printf("DIALTONE: first book called to the end\n");
}

void BookSim::DebugPredial(uint8_t leave) {
	for (uint8_t b = 0; b < RESIDENTIAL_BOOKS; b++) {
		m_owned |= 1 << b;
		uint8_t n = c_books[b].entries;
		if (b == RESIDENTIAL_BOOKS - 1) {
			n = n > leave ? n - leave : 0;
		}
		for (uint8_t i = 0; i < n; i++) {
			if (m_status[b][i] == uint8_t(Entry::Unknown)) {
				m_status[b][i] = uint8_t(m_duds[b][i] ? Entry::Dud : Entry::NoAnswer);
				m_calls++;
			}
		}
	}
	printf("DIALTONE: predialed, %d left in the last book\n", leave);
	CheckNote();
}

void BookSim::DebugSmallBusiness(uint8_t books, uint8_t leave, uint8_t category) {
	m_category = category;
	ResetRun();
	uint8_t first = 0;
	while (first < BOOK_COUNT && c_books[first].category != category) {
		first++;
	}
	for (uint8_t b = first; b < first + books && b < BOOK_COUNT; b++) {
		m_owned |= 1u << b;
		uint8_t n = c_books[b].entries;
		if (b == first + books - 1) {
			n = n > leave ? n - leave : 0;
		}
		for (uint8_t i = 0; i < n; i++) {
			m_status[b][i] = uint8_t(m_duds[b][i] ? Entry::Dud : Entry::NoAnswer);
			m_calls++;
		}
		m_finished |= uint16_t(BookDone(b) << b);
	}
#ifdef DIALTONE_INSIDER
	// test builds: the sticky note's number known, the insider's errand at DIALTONE_INSIDER
	m_firstNote = m_noteNumber;
	m_insiderState = DIALTONE_INSIDER;
#endif
	printf("DIALTONE: small business, %d books, %d left in the last\n", books, leave);
}
