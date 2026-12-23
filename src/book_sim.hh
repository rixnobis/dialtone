#pragma once

#include <stdint.h>

#include "amount.hh"

#include <EASTL/array.h>

class Rand;

// Phone books mode: cold calls for a corporation nobody names. Every number is 555 and four digits;
// a book is a seeded list of them, each a dud or not for good. Books are bought, and the categories
// open one after the other by promotion.

static constexpr uint8_t RESIDENTIAL_BOOKS = 4;
static constexpr uint8_t BOOK_COUNT = 14; // residential, small business, large business, executives
// room in the save for every book the finished game will have, so adding one needs no new format
static constexpr uint8_t BOOK_SLOTS = 16;
static_assert(BOOK_COUNT <= BOOK_SLOTS);
static constexpr uint8_t CATEGORY_COUNT = 4;
static constexpr uint8_t BOOK_MAX_ENTRIES = 40;
static constexpr uint8_t BOOK_MAX_LINES = 10;
static constexpr uint8_t BOOK_NUMBER_LENGTH = 7;
static constexpr uint8_t QUEUE_MAX = 12;
static constexpr uint8_t PERK_COUNT = 8;
static constexpr uint8_t OLD_PERK_COUNT = 3; // the ones saves up to version 4 have
static constexpr uint8_t ENTRY_NONE = 0xff; // a dialed number that is in no owned book
static constexpr uint8_t ENTRY_NOTE = 0xfe; // the number on the sticky note
static constexpr uint8_t ENTRY_INSIDER = 0xfd; // the sticky note's number again, as a corp errand
static constexpr uint8_t ENTRY_DESK = 0xfc;	  // the number on a small business book's note: an old desk

struct Book {
	const char* name;
	uint8_t category; // 0 residential, 1 small business
	uint8_t entries;
	uint8_t dudPercent;	   // numbers out of service, fixed per number
	uint8_t pickupPercent; // chance a live number picks up and listens
	uint8_t salePercent;   // of those who listen, how many buy
	// all three in the floor's own money (BookSim::Money)
	uint8_t fee;		   // paid for every call that rings
	uint16_t bonus;	   // on top, for a sale
	uint16_t price;		   // 0: the category's first book, handed to you
	uint8_t unlockAfter;   // books of its category finished before it is for sale
};

// what the book shows next to a number, the last thing that happened when it was called; Sold sticks
// Closed: the corp's errand on that number is done; it never rings again
enum class Entry : uint8_t { Unknown, Dud, NoAnswer, HungUp, Sold, NoSale, Closed };

enum class BookLineState : uint8_t { Locked, Idle, Dialing, Ringing, Talking };

enum class CallOutcome : uint8_t { None, NotInService, NoAnswer, HungUp, Sold, Abandoned, AllBusy, Note, NoSale, Desk };

// who is ringing your phone. Only ever one of them, and never while you are on a call of your own
enum class Incoming : uint8_t { None, Corp, Promotion, Insider };
enum class IncomingEvent : uint8_t { Ringing, Answered, Missed, Over };

struct BookLine {
	BookLineState state = BookLineState::Locked;
	char digits[BOOK_NUMBER_LENGTH + 1] = {0};
	uint8_t digitCount = 0;
	bool byMachine = false;
	// large business up: 1 a receptionist answers first, 2 they are putting you through
	uint8_t gate = 0;
	uint8_t book = 0, entry = ENTRY_NONE;
	uint16_t timer = 0;
	uint16_t rest = 0;						 // an autodialer line waits this long after its call
	CallOutcome pending = CallOutcome::None; // what the call is going to be, rolled when it starts ringing
	CallOutcome outcome = CallOutcome::None; // what the last call was
	Amount paid;
};

struct QueueItem {
	uint8_t book, entry;
};

// save version 1 (phase 1), kept to read old saves
struct BookSaveV1 {
	uint32_t seed;
	uint32_t cash, earned, calls, connects, dudCalls;
	uint8_t status[RESIDENTIAL_BOOKS][BOOK_MAX_ENTRIES];
	uint8_t lines;
	uint8_t autodialer, motor, tray;
	uint8_t queueLength, queueCursor;
	QueueItem queue[QUEUE_MAX];
	uint8_t noteState;
	uint8_t pad;
	uint16_t supervisorCalls;
	uint16_t quota;
	uint32_t quotaFrom;
};

// save version 2 (five books, one byte per entry), kept to read old saves
struct BookSaveV2 {
	uint32_t seed;
	uint32_t cash, earned, calls, connects, dudCalls;
	uint8_t status[5][BOOK_MAX_ENTRIES];
	uint8_t lines;
	uint8_t autoLevel, motor, tray;
	uint8_t queueLength, queueCursor;
	QueueItem queue[QUEUE_MAX];
	uint8_t noteState;
	uint8_t owned;
	uint16_t supervisorCalls;
	uint16_t quota;
	uint32_t quotaFrom;
	uint32_t standing;
	uint8_t perks[OLD_PERK_COUNT];
	uint8_t category;
	uint16_t promotions;
	uint16_t pad;
};

// save version 4 (3 is the same up to the debt), kept to read old saves: an Entry per number, two to a byte
// (low nibble the even entry), for BOOK_SLOTS books
struct BookSaveV4 {
	uint32_t seed;
	uint32_t cash, earned, calls, connects, dudCalls;
	uint8_t status[BOOK_SLOTS][BOOK_MAX_ENTRIES / 2];
	uint8_t lines;
	uint8_t autoLevel, motor, tray; // autoLevel: calls the autodialer runs at once, 0 = none
	uint8_t queueLength, queueCursor;
	QueueItem queue[QUEUE_MAX];
	uint8_t noteState; // low nibble the residential note; high nibble the insider's calls you took on this floor
	uint8_t endState; // low nibble act 4: 0, 1 the last number given; high nibble the insider's errand
	uint16_t owned; // a bit per book
	uint16_t supervisorCalls;
	uint16_t quota;
	uint32_t quotaFrom;
	// kept across promotions
	uint32_t standing;
	uint8_t perks[OLD_PERK_COUNT];
	uint8_t category;
	uint16_t promotions;
	uint16_t firstNote; // the ground floor sticky note's number, for the secret ending
	// from version 4 on
	uint32_t debt;
	uint32_t earlierCalls, earlierSales; // on the floors below, this game; UNKNOWN in a game from an older save
	static constexpr uint32_t UNKNOWN = 0xffffffff;
	static constexpr uint8_t CALLS_UNKNOWN = 0xf;
};

// save version 5, written raw into the memory card save: amounts instead of 32 bit money, transfers
struct BookSave {
	uint32_t seed;
	uint32_t calls, connects, dudCalls;
	Amount cash, earned, debt, standing, share, claimed;
	uint8_t status[BOOK_SLOTS][BOOK_MAX_ENTRIES / 2];
	uint8_t lines;
	uint8_t autoLevel, motor, tray;
	uint8_t queueLength, queueCursor;
	QueueItem queue[QUEUE_MAX];
	uint8_t noteState;
	uint8_t endState;
	uint16_t owned;
	uint16_t finished; // books finished at any desk of this floor
	uint16_t supervisorCalls;
	uint16_t quota;
	uint16_t firstNote;
	uint32_t quotaFrom;
	uint8_t perks[PERK_COUNT];
	uint8_t category;
	uint8_t transfers; // this game, up to 255
	uint16_t promotions;
	uint32_t earlierCalls, earlierSales;
	static constexpr uint32_t UNKNOWN = BookSaveV4::UNKNOWN;
	static constexpr uint8_t CALLS_UNKNOWN = BookSaveV4::CALLS_UNKNOWN;
};

class BookListener {
  public:
	virtual void OnDigit(uint8_t line, char digit) = 0;
	virtual void OnRing(uint8_t line) = 0;
	virtual void OnDead(uint8_t line) = 0; // not in service
	virtual void OnHangUp(uint8_t line) = 0;
	virtual void OnSold(uint8_t line) = 0;
	// Over: the insider's call has ended (the corp's are over when answered)
	virtual void OnIncoming(Incoming who, IncomingEvent event) = 0;
	virtual void OnBookDone(uint8_t book) = 0;
	virtual void OnBookGiven(uint8_t book) = 0; // the corp advances you a book you cannot pay for
	virtual void OnNote(void) = 0;		  // the sticky note turns up
	virtual void OnNoteAnswered(void) = 0; // the note's number picks up
	// asked every tick a pick-up is due; true keeps it ringing
	virtual bool HoldPickUp(uint8_t line) { return false; }
	// asked every tick a call on the line is about to end; true keeps it Talking (the caller's voice is unfinished)
	virtual bool HoldTalk(uint8_t line) { return false; }
	// asked every tick the insider's call is about to end; true keeps it up
	virtual bool HoldInsider(void) { return false; }
	// somebody is still being heard: your phone waits for quiet before it rings
	virtual bool RoomBusy(void) { return false; }
};

class BookSim final {
  public:
	static const eastl::array<Book, BOOK_COUNT> c_books;
	static const char* const c_categories[CATEGORY_COUNT];
	static const char* const c_perkNames[PERK_COUNT];
	// the shop's fixed items: 0 a line, 1 the autodialer then a line more for it, 2 its motor, 3 its tray
	static constexpr uint8_t SHOP_ENTRIES = 4;
	static constexpr uint8_t MAX_MOTOR = 2, MAX_TRAY = 2;
	static constexpr uint8_t AUTO_MAX = BOOK_MAX_LINES - 1;
	static constexpr uint8_t AUTO_RESIDENTIAL_MAX = 4; // levels above need a promotion and cost more
	static constexpr uint16_t RING_TICKS = 8 * 60;	   // how long the corp phone rings before it gives up
	enum Perk : uint8_t { PERK_PITCH, PERK_PICKUP, PERK_AUTOMATION, PERK_RATE, PERK_CLOSER, PERK_HEAD_START, PERK_LINE, PERK_DIALER };

	void Init(Rand* rand, BookListener* listener, uint32_t seed);
	void Tick(uint32_t ticks);

	// hand dialing on the keypad
	bool PressDigit(char digit); // false when every line is taken
	void DeleteDigit(void);
	void HangUp(void);

	// the autodialer's list
	bool ToggleQueued(uint8_t book, uint8_t entry); // false when the tray is full
	bool IsQueued(uint8_t book, uint8_t entry) const;
	void ClearQueue(void) { m_queueLength = m_queueCursor = 0; }
	// numbers from books that are finished or not yours leave the list (returns how many went)
	uint8_t PruneQueue(void);

	// the corp phone
	// picks up whoever is ringing; who it was
	Incoming Answer(void);
	// what the last answered corp call was: 0 the first one, 1 quota met, 2 quota missed
	uint8_t SupervisorResult(void) const { return m_supResult; }
	Incoming Ringing(void) const { return m_ringing; }
	// the insider is on your phone: no dialing until she is done or you hang up
	bool InsiderTalking(void) const { return m_insiderTalking; }
	uint8_t InsiderCalls(void) const { return m_insiderCalls; } // the ones you took on this floor
	const char* CorpLine(void) const { return m_corpLine; }
	// moves on with every notice, so the same words said again still count as news
	uint16_t CorpNotice(void) const { return m_corpNotice; }

	// the shop's fixed items
	Amount ShopPrice(uint8_t item) const; // 0: nothing more to buy there
	uint32_t ShopBasePrice(uint8_t item) const; // the ground floor's price
	// nothing is for sale that would sit idle: an autodialer level needs a line to call on, and there is one hand,
	// so a line past the second needs a level that will use it
	bool ShopLocked(uint8_t item) const; // the next level needs a promotion, and so does a line only it could use
	bool ShopNeedsLine(uint8_t item) const;
	bool ShopNeedsLevel(uint8_t item) const;
	bool Buy(uint8_t item);

	// books
	bool Owned(uint8_t book) const { return m_owned & (1u << book); }
	bool ForSale(uint8_t book) const;
	uint8_t ForSaleList(uint8_t* out) const; // books for sale now, in book order
	bool BuyBook(uint8_t book);
	Amount BookPrice(uint8_t book) const { return Money(c_books[book].price); }
	uint8_t Category(void) const { return m_category; }
	uint8_t BooksIn(uint8_t category) const;
	uint8_t BooksDoneIn(uint8_t category) const;
	uint8_t NextOwned(uint8_t book, int8_t direction) const; // the next owned book after `book`, wrapping
	// the next number nobody has called yet: from (book, entry) on, then the other owned books;
	// false when every owned number has been called
	bool NextUncalled(uint8_t& book, uint8_t& entry) const;
	uint8_t SalePercent(uint8_t book) const; // of every live call, with the perk
	uint8_t PickupPercent(uint8_t book) const;

	// promotion: the next floor, and nothing else
	// one is offered when every book is called, the desk has earned the floor's target and nothing is owed
	bool PromotionReady(void) const;
	uint8_t NumbersLeft(void) const; // still to call on this floor before a promotion, bought or not
	bool FloorCalled(void) const; // the books' half of it, and the note's on the ground floor
	Amount Target(void) const;
	void Promote(void);
	// a transfer: the same floor and a new desk, paid in standing, once the desk has finished a book
	bool CanTransfer(void) const;
	Amount TransferStanding(void) const; // what one now would pay
	void Transfer(void);
	uint8_t Transfers(void) const { return m_transfers; }
	Amount Standing(void) const { return m_standing; }
	uint8_t PerkLevel(uint8_t perk) const { return m_perks[perk]; }
	Amount PerkPrice(uint8_t perk) const; // 0: no more of it
	bool PerkLocked(uint8_t perk) const { return perk == PERK_DIALER && !m_perks[PERK_LINE]; }
	static uint8_t PerkMax(uint8_t perk);
	Amount HeadStart(uint8_t level) const; // the cash a new desk on this floor has with it
	bool BuyPerk(uint8_t perk);
	uint16_t Promotions(void) const { return m_promotions; }
	uint16_t PitchTicks(void) const { return PitchTicksAt(m_perks[PERK_PITCH]); }
	uint16_t PitchTicksAt(uint8_t level) const;

	void Save(BookSave& out) const;
	void Load(const BookSave& in);
	static void Migrate(const BookSaveV1& in, BookSaveV2& out);
	static void Migrate(const BookSaveV2& in, BookSaveV4& out);
	static void Migrate(const BookSaveV4& in, BookSave& out);
	static void MigrateV3(BookSaveV4& save); // fills in what version 3 did not have

	// state for the ui
	Amount Cash(void) const { return m_cash; }
	Amount Debt(void) const { return m_debt; } // half of what you earn goes there until it is paid
	Amount Earned(void) const { return m_earned; }
	uint32_t Calls(void) const { return m_calls; }
	uint32_t Connects(void) const { return m_connects; }
	// this game, every floor of it
	bool GameKnown(void) const { return m_earlierCalls != BookSave::UNKNOWN; }
	uint32_t GameCalls(void) const { return m_earlierCalls + m_calls; }
	uint32_t GameSales(void) const { return m_earlierSales + m_connects; }
	uint32_t DudCalls(void) const { return m_dudCalls; }
	uint8_t Lines(void) const { return m_lineCount; }
	uint8_t LinesBusy(void) const;
	const BookLine& GetLine(uint8_t index) const { return m_lines[index]; }
	int8_t HandLine(void) const { return m_handLine; }
	int8_t LastHandLine(void) const { return m_lastHandLine; }
	uint8_t FirstOwned(void) const; // the first owned unfinished book, else the first owned one
	uint8_t BookDialed(uint8_t book) const;
	bool BookDone(uint8_t book) const { return BookDialed(book) == c_books[book].entries; }
	Entry EntryStatus(uint8_t book, uint8_t entry) const { return Entry(m_status[book][entry]); }
	void EntryNumber(uint8_t book, uint8_t entry, char* out) const; // 7 digits
	void NoteNumber(char* out) const;
	bool HasAutodialer(void) const { return m_autoLevel > 0; }
	uint8_t AutoLevel(void) const { return m_autoLevel; }
	uint8_t AutoLines(void) const { return AutoLinesAt(m_autoLevel); } // calls it runs at once: its level, at most every line but one
	uint8_t AutoLinesAt(uint8_t level) const; // the same with that level, to show what buying it does
	uint8_t AutoActive(void) const; // calls it has going now
	int8_t AutoShownLine(void) const { return m_autoShown; } // the line on its readout, -1 none
	uint8_t Motor(void) const { return m_motor; }
	uint8_t Tray(void) const { return m_tray; }
	uint8_t QueueCapacity(void) const { return QueueCapacityAt(m_tray); }
	static uint8_t QueueCapacityAt(uint8_t tray) { return 4 + 4 * tray; }
	uint8_t QueueLength(void) const { return m_queueLength; }
	uint8_t QueueCursor(void) const { return m_queueCursor; }
	uint8_t AutodialDigitTicks(void) const { return AutodialDigitTicks(m_motor); }
	uint16_t AutodialPauseTicks(void) const { return AutodialPauseTicks(m_motor); }
	uint8_t AutodialDigitTicks(uint8_t motor) const;
	uint16_t AutodialPauseTicks(uint8_t motor) const;
	bool AutodialerWorking(void) const { return AutoActive() > 0; }
	uint16_t Quota(void) const { return m_quota; }
	uint32_t QuotaDone(void) const { return m_calls - m_quotaFrom; }
	uint16_t SupervisorCalls(void) const { return m_supervisorCalls; }
	// 0 none, 1 the note is in the book, 2 its number answered, 3 the scene is over
	uint8_t NoteState(void) const { return m_noteState; }
	void NoteSceneOver(void);
	// small business: a finished book has a note on its last page, with an old desk's number
	bool BookNote(uint8_t book) const { return c_books[book].category == 1 && Owned(book) && (m_finished & (1u << book)); }
	void DeskNumber(uint8_t book, char* out) const { EntryNumber(book, m_desks[book], out); }
	// act 4: the unlisted number, once every executive book is done
	uint8_t EndState(void) const { return m_endState; }
	// the third floor's first errand is the insider's number: 0 not given yet, 1 given, 2 let lapse,
	// 3 called twice (closed)
	enum : uint8_t { INSIDER_NONE, INSIDER_ERRAND, INSIDER_SPARED, INSIDER_CLOSED };
	uint8_t InsiderState(void) const { return m_insiderState; }
	// the top floor: the last call went to the sticky note's number instead (the secret ending)
	bool EndBySecret(void) const { return m_endSecret; }
	void EndNumber(char* out) const;
	// after the ending: back to the ground floor with a new building, standing and perks kept
	void NewGame(void);

	// test builds only (DIALTONE_START_CASH, DIALTONE_PREDIAL, DIALTONE_START_STANDING)
	void DebugCash(const Amount& amount) { m_cash += amount; }
	void DebugStanding(const Amount& amount) { m_standing += amount; }
	void DebugPerk(uint8_t perk, uint8_t level) { m_perks[perk] = level; }
	// owns every residential book and marks every number called but the last `leave` of the last one
	void DebugPredial(uint8_t leave);
	// test builds: promoted to `category` (small business by default), its first `books` books yours, the
	// last with `leave` left
	void DebugSmallBusiness(uint8_t books, uint8_t leave, uint8_t category = 1);
	// test builds (DIALTONE_FIRSTDONE): the first book called to the end, nothing else yours, no cash
	void DebugFirstDone(void);

  private:
	void Generate(void);
	void ResetRun(void);
	uint32_t Hash(uint32_t a, uint32_t b) const;
	int8_t FreeLine(void) const;
	void StartCall(uint8_t index);
	void EndCall(uint8_t index, CallOutcome outcome);
	void TickLine(uint8_t index);
	void TickAutodialer(void);
	void TickIncoming(void);
	void AnswerCorp(void);
	void StartRinging(Incoming who);
	void Missed(void);
	void EndInsiderCall(void);
	// what is due on this floor, worked out when something changes and not every tick
	void CheckFloor(void);
	void Pay(const Amount& amount);
	static Amount Money(uint32_t amount, uint8_t floor);
	Amount Money(uint32_t amount) const { return Money(amount, m_category); }
	bool AnyUncalled(void) const;
	void Unlist(uint8_t book, uint8_t entry);
	void NewDesk(void);
	uint32_t AutomationPrice(uint32_t base) const;
	void SetCorp(const char* fmt, ...);
	uint16_t m_corpNotice = 0;
	void CheckNote(void);
	void CheckRescue(void);

	Rand* m_rand = nullptr;
	BookListener* m_listener = nullptr;
	uint32_t m_seed = 0;

	uint16_t m_numbers[BOOK_COUNT][BOOK_MAX_ENTRIES] = {{0}};
	uint8_t m_duds[BOOK_COUNT][BOOK_MAX_ENTRIES] = {{0}};
	uint8_t m_desks[BOOK_COUNT] = {0}; // small business: the entry each book's note points at, a dud
	uint16_t m_noteNumber = 0;
	uint16_t m_endNumber = 0;
	uint8_t m_status[BOOK_COUNT][BOOK_MAX_ENTRIES] = {{0}};
	uint16_t m_owned = 1;

	Amount m_debt;
	Amount m_share;	  // everything earned in this game, each floor's money as a share of its target: standing squared
	Amount m_claimed; // the standing already paid for it
	uint8_t m_transfers = 0;
	uint16_t m_finished = 0; // books finished at any desk of this floor
	uint32_t m_earlierCalls = 0, m_earlierSales = 0;
	Amount m_cash, m_earned; // m_earned: at this desk
	uint32_t m_calls = 0, m_connects = 0, m_dudCalls = 0;
	eastl::array<BookLine, BOOK_MAX_LINES> m_lines;
	uint8_t m_lineCount = 1;
	int8_t m_handLine = -1;
	int8_t m_lastHandLine = 0;

	uint8_t m_autoLevel = 0;
	uint8_t m_motor = 0, m_tray = 0;
	QueueItem m_queue[QUEUE_MAX] = {};
	uint8_t m_queueLength = 0, m_queueCursor = 0;
	uint16_t m_autoStagger = 0; // between two machine calls starting
	int8_t m_autoShown = -1;

	Incoming m_ringing = Incoming::None;
	uint16_t m_ringTimer = 0; // until whoever is ringing gives up
	uint16_t m_freeTicks = 0; // since your own last call ended
	uint16_t m_dueTicks = 0;  // how long a call has been waiting for you to be free
	bool m_insiderDue = false, m_promotionDue = false;
	bool m_insiderTalking = false;
	uint8_t m_insiderCalls = 0;
	uint16_t m_insiderTimer = 0; // until she rings, then how long her call lasts at least
	uint8_t m_supResult = 0;
	uint16_t m_supTimer = 0; // until the corp's next call; 0 is due
	uint16_t m_supervisorCalls = 0;
	uint32_t m_simTick = 0; // ticks since the scene started, for the log
	uint16_t m_quota = 0;
	uint32_t m_quotaFrom = 0;
	// large business up: the number the corp line wants called twice before its next call
	uint8_t m_errandBook = 0, m_errandEntry = ENTRY_NONE, m_errandCalls = 0;
	uint8_t m_insiderState = INSIDER_NONE;
	uint16_t m_firstNote = 0;
	bool m_endSecret = false;
	void SetErrand(void);
	char m_corpLine[48] = {0};
	uint16_t m_corpIdle = 0;

	uint8_t m_noteState = 0;
	uint8_t m_endState = 0;

	Amount m_standing;
	uint8_t m_perks[PERK_COUNT] = {0};
	uint8_t m_category = 0;
	uint16_t m_promotions = 0;
};
