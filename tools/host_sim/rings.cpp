// Who rings your phone, and when: plays BookSim with a few kinds of player and fails if a call ever starts or
// goes on over the player's own, if two ring at once, or if a call that is owed never comes.
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <vector>

#include "book_sim.hh"
#include "rand.hh"

static FILE* g_out = nullptr; // the real stdout; the sim's own printf log goes to /dev/null
static int g_failures = 0;

static void Check(bool ok, const char* what, int floor, int seed) {
	if (!ok) {
		g_failures++;
		fprintf(g_out, "FAIL %s (floor %d, seed %d)\n", what, floor, seed);
	}
}

struct Phone final : BookListener {
	BookSim* sim = nullptr;
	int rings[4] = {}, answered[4] = {}, missed[4] = {}, over = 0, overlaps = 0;
	int voice = 0; // ticks somebody is still being heard
	uint32_t now = 0, lastCorp = 0, longestCorpGap = 0;
	std::vector<Incoming> order;
	void OnDigit(uint8_t, char) override {}
	void OnRing(uint8_t) override {}
	void OnDead(uint8_t) override {}
	void OnHangUp(uint8_t) override {}
	void OnSold(uint8_t) override {}
	void OnBookDone(uint8_t) override {}
	void OnBookGiven(uint8_t) override {}
	void OnNote(void) override {}
	void OnNoteAnswered(void) override {}
	bool RoomBusy(void) override { return voice > 0; }
	void OnIncoming(Incoming who, IncomingEvent event) override {
		int w = int(who);
		switch (event) {
			case IncomingEvent::Ringing:
				rings[w]++;
				order.push_back(who);
				overlaps += sim->HandLine() >= 0 || voice > 0 || sim->InsiderTalking();
				if (who == Incoming::Corp) {
					longestCorpGap = now - lastCorp > longestCorpGap ? now - lastCorp : longestCorpGap;
					lastCorp = now;
				}
				break;
			case IncomingEvent::Answered:
				answered[w]++;
				voice = who == Incoming::Insider ? 0 : 300;
				break;
			case IncomingEvent::Missed:
				missed[w]++;
				break;
			case IncomingEvent::Over:
				over++;
				break;
		}
	}
};

struct Player {
	const char* name;
	int gap;	 // ticks between hanging up and the next first digit
	int answer; // picks up after this many ticks of ringing; 0 never
};

static uint32_t FirstOf(uint8_t category) {
	uint32_t b = 0;
	while (BookSim::c_books[b].category != category) {
		b++;
	}
	return b;
}

// dials every number of the floor by hand, books bought with cheated cash, then keeps redialing for a while
static void Play(const Player& player, int floor, int seed, Phone& phone) {
	static BookSim sim;
	sim = BookSim();
	Rand rand;
	rand.seed(seed * 2654435761u + 1);
	phone = Phone();
	sim.DebugPerk(BookSim::PERK_RATE, 12); // the target is not what this is about
	phone.sim = &sim;
	sim.Init(&rand, &phone, seed);
	if (floor) {
		sim.DebugSmallBusiness(1, BookSim::c_books[FirstOf(floor)].entries, floor);
	}
	sim.DebugCash(Amount::Of(1, 30));
	int digits = 0, wait = 60, rung = 0, tail = 60 * 60 * 6, reached = 0;
	char number[8];
	for (phone.now = 0; phone.now < 60 * 60 * 120 && tail; phone.now++) {
		if (sim.Ringing() != Incoming::None) {
			phone.overlaps += sim.HandLine() >= 0;
			if (player.answer && ++rung >= player.answer) {
				sim.Answer();
			}
		} else {
			rung = 0;
		}
		uint8_t list[BOOK_COUNT];
		if (sim.ForSaleList(list)) {
			sim.BuyBook(list[0]);
		}
		if (sim.HandLine() < 0) {
			if (digits == 7) {
				wait = player.gap;
			}
			digits = 0;
			if (wait) {
				wait--;
			} else {
				uint8_t b = sim.FirstOwned(), e = 0;
				if (!sim.NextUncalled(b, e)) {
					e = phone.now % BookSim::c_books[b].entries; // the floor is done: old numbers again
				}
				sim.EntryNumber(b, e, number);
				if (floor == 0 && sim.NoteState() == 1) {
					sim.NoteNumber(number);
				}
				bool busy = sim.Ringing() != Incoming::None || sim.InsiderTalking();
				bool took = sim.PressDigit(number[0]);
				Check(took != busy, "a digit went through while the phone was in use, or was refused while it was free", floor, seed);
				digits = took;
			}
		} else if (digits < 7 && phone.now % 12 == 0) {
			sim.PressDigit(number[digits++]);
		}
		if (sim.NoteState() == 2) {
			sim.NoteSceneOver();
		}
		sim.Tick(1);
		phone.voice -= phone.voice > 0;
		if (sim.PromotionReady()) {
			reached = 1;
			tail--;
		}
	}
	Check(reached, "the floor was never finished", floor, seed);
	Check(phone.overlaps == 0, "the phone rang over the player's own call or over a voice", floor, seed);
	int calls = floor == 1 ? 4 : floor == 2 ? 3 : 0, insider = int(Incoming::Insider);
	if (player.answer) {
		Check(phone.answered[insider] == calls && phone.over == calls, "the insider did not get all her calls in", floor, seed);
		Check(phone.missed[insider] == 0, "an insider call was missed by a player who answers", floor, seed);
	} else {
		Check(calls == 0 || phone.missed[insider] >= calls, "the insider gave up on a player who lets it ring", floor, seed);
	}
	Check(phone.rings[int(Incoming::Corp)] >= 1, "the corp never rang", floor, seed);
	Check(phone.rings[int(Incoming::Promotion)] >= 1, "the promotion call never came", floor, seed);
	Check(phone.order.back() != Incoming::Corp, "a quota call after the floor was finished", floor, seed);
	if (floor == 1) {
		// each book's note points at a number that clicked, and somebody answers it now
		for (uint8_t b = 0; b < BOOK_COUNT; b++) {
			if (BookSim::c_books[b].category != 1) {
				continue;
			}
			Check(sim.BookNote(b), "a finished small business book has no note", floor, seed);
			sim.DeskNumber(b, number);
			sim.HangUp(); // a number half dialed when the floor's time ran out
			for (int t = 0; t < 60 * 60 && (sim.HandLine() >= 0 || sim.Ringing() != Incoming::None || sim.InsiderTalking()); t++) {
				if (sim.Ringing() != Incoming::None) {
					sim.Answer();
				}
				sim.Tick(1);
			}
			for (int d = 0; d < 7; d++) {
				sim.PressDigit(number[d]);
			}
			for (int t = 0; t < 60 * 30 && sim.HandLine() >= 0; t++) {
				sim.Tick(1);
			}
			Check(sim.GetLine(sim.LastHandLine()).outcome == CallOutcome::Desk, "nobody answered a note's number", floor, seed);
		}
	}
}

// what v3-pre8 would have written: the same game in the version 3 layout, its money in 32 bits
static BookSaveV4 AsVersion3(const BookSim& sim) {
	BookSave now;
	sim.Save(now);
	BookSaveV4 old = {};
	old.seed = now.seed;
	old.cash = 171;
	old.calls = now.calls;
	for (int b = 0; b < BOOK_SLOTS; b++) {
		for (int i = 0; i < BOOK_MAX_ENTRIES / 2; i++) {
			old.status[b][i] = now.owned & (1u << b) ? 0x22 : 0; // the books were longer then
		}
	}
	old.lines = 1;
	old.noteState = 3;
	old.owned = now.owned;
	old.category = now.category;
	return old;
}

// forceh's save, 2026-12-22: small business finished in v3-pre8, which counted none of her calls
static void OldSave(int seed) {
	static BookSim sim;
	sim = BookSim();
	Rand rand;
	rand.seed(seed);
	Phone phone;
	phone.sim = &sim;
	sim.Init(&rand, &phone, seed);
	sim.DebugSmallBusiness(4, 0, 1);
	BookSaveV4 old = AsVersion3(sim);
	old.promotions = 1;
	BookSim::MigrateV3(old);
	BookSave save;
	BookSim::Migrate(old, save);
	phone = Phone();
	phone.sim = &sim;
	sim.Load(save);
	for (int t = 0; t < 60 * 60; t++) {
		if (sim.Ringing() != Incoming::None) {
			sim.Answer();
		}
		sim.Tick(1);
		phone.voice -= phone.voice > 0;
	}
	Check(sim.PromotionReady(), "old save: no promotion", 1, seed);
	Check(sim.TransferStanding() > Amount(100) && sim.Standing().IsZero(), "old save: nothing for its floors at the first transfer", 1, seed);
	Check(phone.order.size() == 2 && phone.order[0] == Incoming::Insider && phone.order[1] == Incoming::Promotion,
		  "old save: expected her last call, then the promotion", 1, seed);
	Check(sim.InsiderCalls() == 4, "old save: her call count", 1, seed);
	for (uint8_t b = 4; b < 8; b++) {
		Check(sim.BookNote(b), "old save: a note is missing", 1, seed);
	}
	sim.Save(save);
	sim.Load(save);
	Check(sim.InsiderCalls() == 4 && sim.NoteState() == 3, "her calls do not survive a save", 1, seed);
}

// a save with two calls still owed must not lose the first of them
static void OwedSave(int seed) {
	static BookSim sim;
	sim = BookSim();
	Rand rand;
	rand.seed(seed);
	Phone phone;
	phone.sim = &sim;
	sim.Init(&rand, &phone, seed);
	sim.DebugSmallBusiness(2, 0, 1);
	BookSave save;
	sim.Save(save);
	sim.Load(save);
	Check(sim.InsiderCalls() == 0, "a save counted an insider call nobody took", 1, seed);
}

// a transfer in the middle of the second floor's story, saved and loaded: what was said stays said
static void Transferred(int seed) {
	static BookSim sim;
	sim = BookSim();
	Rand rand;
	rand.seed(seed);
	Phone phone;
	phone.sim = &sim;
	sim.Init(&rand, &phone, seed);
	sim.DebugSmallBusiness(2, 1, 1);
	Check(!sim.CanTransfer(), "a transfer with nothing earned", 1, seed);
	char number[8];
	uint8_t b = 5, e = BookSim::c_books[5].entries - 1;
	auto dial = [&] {
		for (int d = 0; d < 7; d++) {
			sim.PressDigit(number[d]);
		}
		for (int t = 0; t < 60 * 90; t++) {
			if (sim.Ringing() != Incoming::None) {
				sim.Answer();
			}
			sim.Tick(1);
			phone.voice -= phone.voice > 0;
		}
	};
	sim.EntryNumber(b, e, number);
	dial();
	dial(); // again, in case that one was dead: something has to be earned
	sim.EntryNumber(4, 0, number);
	for (int i = 0; i < 6; i++) {
		sim.EntryNumber(4, i, number);
		dial();
	}
	int calls = sim.InsiderCalls();
	Check(calls == 2 && sim.CanTransfer(), "not ready to transfer after two books", 1, seed);
	char desk[8], again[8];
	sim.DeskNumber(5, desk);
	Amount pay = sim.TransferStanding();
	sim.Transfer();
	Check(sim.Standing() == pay && sim.Transfers() == 1 && sim.TransferStanding().IsZero() && !sim.CanTransfer(),
		  "a transfer paid wrong", 1, seed);
	Check(sim.Cash().IsZero() && sim.Owned(4) && !sim.Owned(5) && sim.Lines() == 1, "the old desk came along", 1, seed);
	int called = sim.BookDialed(4), dead = 0;
	for (int i = 0; i < BookSim::c_books[4].entries; i++) {
		dead += sim.EntryStatus(4, i) == Entry::Dud;
	}
	Check(called == dead && dead > 0, "only the dead numbers are remembered", 1, seed);
	BookSave save;
	sim.Save(save);
	sim.Load(save);
	Check(sim.InsiderCalls() == calls && sim.BookNote(4) && sim.Standing() == pay && sim.TransferStanding().IsZero(),
		  "a transfer did not survive the save", 1, seed);
	sim.DeskNumber(5, again);
	Check(!strcmp(desk, again), "a note's number changed", 1, seed);
	int before = phone.rings[int(Incoming::Insider)];
	for (int t = 0; t < 60 * 60 * 3; t++) {
		if (sim.Ringing() != Incoming::None) {
			sim.Answer();
		}
		sim.Tick(1);
		phone.voice -= phone.voice > 0;
	}
	Check(phone.rings[int(Incoming::Insider)] == before, "the insider called twice about one book", 1, seed);
}

// forceh's other save, the game finished in v3-pre8: the last number still to call, then a new game
// everything supplies sells does something the moment it is bought. Lines and levels come in turn, so a new
// line may be the room a level was waiting for
static void Supplies(int floor, int seed) {
	static BookSim sim;
	sim = BookSim();
	Rand rand;
	rand.seed(seed);
	Phone phone;
	phone.sim = &sim;
	sim.Init(&rand, &phone, seed);
	if (floor) {
		sim.DebugSmallBusiness(1, 1, floor);
	}
	int levels = floor ? BookSim::AUTO_MAX : BookSim::AUTO_RESIDENTIAL_MAX;
	if (seed % 2) {
		// levels a save from before bought without a line for them
		BookSave save;
		sim.Save(save);
		save.autoLevel = 4;
		save.lines = 2;
		sim.Load(save);
		Check(sim.AutoLevel() == 4 && sim.AutoLines() == 1, "an old save lost its autodialer levels", floor, seed);
	}
	sim.DebugCash(Amount::Of(1, 20));
	for (int i = 0; i < 400; i++) {
		uint8_t item = (rand.rand() >> 16) % BookSim::SHOP_ENTRIES; // its low bits only count 0, 1, 2, 3
		int calls = sim.AutoLines(), digit = sim.AutodialDigitTicks(), list = sim.QueueCapacity();
		bool waiting = sim.ShopNeedsLine(1);
		Amount cash = sim.Cash();
		if (!sim.Buy(item)) {
			Check(sim.Cash() == cash, "supplies kept money for nothing", floor, seed);
			continue;
		}
		bool does = item == 0	? sim.AutoLines() > calls || (waiting && !sim.ShopNeedsLine(1) && !sim.ShopLocked(1))
					: item == 1 ? sim.AutoLines() > calls
					: item == 2 ? sim.AutodialDigitTicks() < digit
								: sim.QueueCapacity() > list;
		Check(does, item == 0	? "a line was sold that nothing uses"
					: item == 1 ? "an autodialer level was sold with no line for it"
								: "a motor or a tray did nothing",
			  floor, seed);
	}
	Check(sim.AutoLines() == levels && sim.Lines() == levels + 1 && sim.Motor() == BookSim::MAX_MOTOR &&
			  sim.Tray() == BookSim::MAX_TRAY,
		  "supplies stopped selling something", floor, seed);
}

static void FinishedSave(int seed) {
	static BookSim sim;
	sim = BookSim();
	Rand rand;
	rand.seed(seed);
	Phone phone;
	phone.sim = &sim;
	sim.Init(&rand, &phone, seed);
	sim.DebugSmallBusiness(3, 0, 3);
	BookSaveV4 old = AsVersion3(sim);
	old.endState = 1 | BookSim::INSIDER_SPARED << 4;
	old.promotions = 3;
	old.standing = 40;
	BookSim::MigrateV3(old);
	BookSave save;
	BookSim::Migrate(old, save);
	phone = Phone();
	phone.sim = &sim;
	sim.Load(save);
	Check(sim.EndState() == 1 && !sim.GameKnown() && !sim.PromotionReady(), "finished save: not at the last number", 3, seed);
	char number[8];
	sim.EndNumber(number);
	for (int d = 0; d < 7; d++) {
		sim.PressDigit(number[d]);
	}
	for (int t = 0; t < 600; t++) {
		sim.Tick(1);
	}
	Check(sim.EndState() == 2, "finished save: the last number does not answer", 3, seed);
	sim.NewGame();
	Check(sim.EndState() == 0 && sim.Category() == 0 && sim.Standing() == Amount(40) && sim.GameKnown() && sim.GameCalls() == 0 &&
			  sim.Debt().IsZero() && sim.NoteState() == 0 && sim.Ringing() == Incoming::None,
		  "finished save: the new game is not clean", 0, seed);
	// and a total that adds the floors up
	sim.DebugPredial(0);
	sim.NoteSceneOver();
	uint32_t calls = sim.Calls();
	sim.Promote();
	Check(sim.Transfers() == 0 && sim.Standing() == Amount(40), "a promotion paid standing", 1, seed);
	Check(calls && sim.Calls() == 0 && sim.GameCalls() == calls, "the game's total lost a floor", 1, seed);
}

int main(void) {
	g_out = fdopen(dup(fileno(stdout)), "w");
	freopen("/dev/null", "w", stdout);
	static constexpr Player players[] = {{"steady", 120, 60}, {"never pauses", 1, 60}, {"lets it ring", 60, 0}};
	for (const auto& player : players) {
		for (int floor = 0; floor < 3; floor++) {
			int rings = 0;
			uint32_t longest = 0;
			for (int seed = 1; seed <= 20; seed++) {
				Phone phone;
				Play(player, floor, seed, phone);
				rings += phone.rings[int(Incoming::Corp)];
				longest = phone.longestCorpGap > longest ? phone.longestCorpGap : longest;
			}
			fprintf(g_out, "%s, floor %d: 20 seeds, %d corp calls, longest wait for one %u s\n", player.name, floor, rings, longest / 60);
		}
	}
	for (int seed = 1; seed <= 20; seed++) {
		OldSave(seed);
		FinishedSave(seed);
		OwedSave(seed);
		Transferred(seed);
		for (int floor = 0; floor < 4; floor++) {
			Supplies(floor, seed);
		}
	}
	fprintf(g_out, "%d failures\n", g_failures);
	return g_failures != 0;
}
