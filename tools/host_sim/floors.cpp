// How long the game takes, and whether a transfer is worth it: a bot plays whole games on BookSim, each arm with
// its own idea of when to transfer. One sim tick is one video frame (60 Hz).
//   floors [seeds] [seconds between two numbers dialed by hand]
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include <algorithm>
#include <string>
#include <vector>

#include "book_sim.hh"
#include "rand.hh"

static constexpr uint32_t TPS = 60, DIGIT_TICKS = 20, ANSWER_TICKS = 90;
static constexpr uint32_t FLOOR_LIMIT = 8 * 3600 * TPS; // a floor that takes longer is given up on

struct Quiet final : BookListener {
	uint32_t noteAt = 0;
	void OnDigit(uint8_t, char) override {}
	void OnRing(uint8_t) override {}
	void OnDead(uint8_t) override {}
	void OnHangUp(uint8_t) override {}
	void OnSold(uint8_t) override {}
	void OnIncoming(Incoming, IncomingEvent) override {}
	void OnBookDone(uint8_t) override {}
	void OnBookGiven(uint8_t) override {}
	void OnNote(void) override {}
	void OnNoteAnswered(void) override {}
	// a voiced call lasts as long as its voices: greeting, pause, answer
	uint32_t held[BOOK_MAX_LINES] = {};
	bool HoldTalk(uint8_t line) override {
		if (++held[line] < 7 * TPS) {
			return true;
		}
		held[line] = 0;
		return false;
	}
};

// when to transfer, one letter a time, starting over on each floor:
// e the desk's first book is finished, h half of its books, w every number called, l the promotion is on offer
struct Arm {
	const char* name;
	const char* plan;
};
static constexpr Arm c_arms[] = {{"never", ""},			{"after the first book", "e"},	 {"half the books", "h"},
								 {"all called, once", "w"}, {"before the promotion", "l"}, {"first book, all called", "ew"},
								 {"all called, twice", "ww"}, {"first book, eight times", "eeeeeeee"}};

struct Game {
	double minutes[CATEGORY_COUNT] = {};
	int floors = 0; // how many it got to the end of
	Amount standing[CATEGORY_COUNT], cash[CATEGORY_COUNT];
	int doublings[CATEGORY_COUNT] = {}, transfers[CATEGORY_COUNT] = {}, advances = 0;
	bool done = false;
};

static void BuyPerks(BookSim& sim) {
	// the cheapest of the ones that pay, over and over
	static constexpr uint8_t wanted[] = {BookSim::PERK_RATE, BookSim::PERK_CLOSER, BookSim::PERK_HEAD_START,
										 BookSim::PERK_LINE, BookSim::PERK_DIALER, BookSim::PERK_PICKUP};
	for (;;) {
		int best = -1;
		for (uint8_t p : wanted) {
			Amount price = sim.PerkPrice(p);
			if (!price.IsZero() && !sim.PerkLocked(p) && (best < 0 || price < sim.PerkPrice(best))) {
				best = p;
			}
		}
		if (best < 0 || !sim.BuyPerk(best)) {
			return;
		}
	}
}

static int g_handBook = -1, g_handEntry = -1; // what the handset is dialing: its line only knows once it is dialed

static bool Taken(const BookSim& sim, uint8_t b, uint8_t e) {
	if (b == g_handBook && e == g_handEntry) {
		return true;
	}
	for (uint8_t i = 0; i < sim.Lines(); i++) {
		const auto& l = sim.GetLine(i);
		if (l.state != BookLineState::Idle && l.book == b && l.entry == e) {
			return true;
		}
	}
	return false;
}

// a number for the handset (list false) or the autodialer's list: uncalled first, else a live one of the best book
static bool Pick(const BookSim& sim, bool list, uint32_t turn, uint8_t& ob, uint8_t& oe) {
	int best = -1;
	for (uint8_t b = 0; b < BOOK_COUNT; b++) {
		if (!sim.Owned(b)) {
			continue;
		}
		best = b;
		for (uint8_t e = 0; e < BookSim::c_books[b].entries; e++) {
			if (sim.EntryStatus(b, e) == Entry::Unknown && !sim.IsQueued(b, e) && !Taken(sim, b, e)) {
				ob = b;
				oe = e;
				return true;
			}
		}
	}
	uint8_t n = BookSim::c_books[best].entries;
	for (uint8_t k = 0; k < n; k++) {
		uint8_t e = (turn + k) % n;
		Entry s = sim.EntryStatus(best, e);
		if (s != Entry::Dud && s != Entry::Closed && s != Entry::Unknown && !sim.IsQueued(best, e) && !Taken(sim, best, e)) {
			ob = best;
			oe = e;
			return true;
		}
	}
	return false;
}

static void Shop(BookSim& sim) {
	for (bool again = true; again;) {
		again = false;
		uint8_t list[BOOK_COUNT];
		uint8_t n = sim.ForSaleList(list);
		bool dry = true;
		Amount next;
		for (uint8_t b = 0; b < BOOK_COUNT; b++) {
			dry &= !sim.Owned(b) || sim.BookDone(b);
			if (BookSim::c_books[b].category == sim.Category() && !sim.Owned(b) && next.IsZero()) {
				next = sim.BookPrice(b);
			}
		}
		if (n && dry && sim.BuyBook(list[0])) {
			again = true;
			continue;
		}
		// gear from what is left once the next book is paid for: a line and a call in turn, then the motor and tray
		uint8_t order[4] = {0, 1, 2, 3};
		if (sim.AutoLevel() < sim.Lines() - 1) {
			std::swap(order[0], order[1]);
		}
		for (uint8_t item : order) {
			Amount price = sim.ShopPrice(item);
			bool useless = item == 1 && sim.AutoLinesAt(sim.AutoLevel() + 1) == sim.AutoLines();
			if (!price.IsZero() && !useless && sim.Cash() >= price + next && sim.Buy(item)) {
				again = true;
				break;
			}
		}
	}
}

static Game Play(uint32_t seed, const Arm* arms[CATEGORY_COUNT], uint32_t spacing) {
	static BookSim sim; // big, keep off the stack
	static Quiet quiet;
	quiet = Quiet();
	Rand rand;
	rand.seed(seed * 2654435761u + 1);
	sim = BookSim();
	sim.Init(&rand, &quiet, seed);
	Game game;
	uint32_t now = 0, floorAt = 0, nextCall = 0, rung = 0, turn = 0, digits = 0;
	uint8_t step = 0;
	char number[8] = {0};
	while (true) {
		uint8_t floor = sim.Category();
		if (sim.Ringing() != Incoming::None && ++rung >= ANSWER_TICKS) {
			sim.Answer();
			rung = 0;
		}
		if (now % 30 == 0) {
			Shop(sim);
			if (sim.HasAutodialer()) {
				uint8_t b, e;
				while (sim.QueueLength() < sim.QueueCapacity() && Pick(sim, true, turn++, b, e) && sim.ToggleQueued(b, e)) {
				}
			}
		}
		// the handset
		if (sim.HandLine() < 0) {
			digits = 0;
			g_handBook = g_handEntry = -1;
			if (now >= nextCall && sim.Ringing() == Incoming::None && !sim.InsiderTalking()) {
				uint8_t b, e;
				bool have = Pick(sim, false, turn++, b, e);
				if (have) {
					g_handBook = b;
					g_handEntry = e;
				}
				if (sim.NoteState() == 1 && floor == 0) {
					sim.NoteNumber(number);
				} else if (have) {
					sim.EntryNumber(b, e, number);
				}
				if ((have || sim.NoteState() == 1) && sim.PressDigit(number[0])) {
					digits = 1;
					nextCall = now + spacing;
				}
			}
		} else if (digits < 7 && now % DIGIT_TICKS == 0) {
			sim.PressDigit(number[digits++]);
		}
		sim.Tick(1);
		now++;
		if (sim.NoteState() == 2) {
			sim.NoteSceneOver();
		}

		bool promotion = sim.PromotionReady() || sim.EndState() == 1;
		uint8_t done = sim.BooksDoneIn(floor), in = sim.BooksIn(floor);
		char want = step < strlen(arms[floor]->plan) ? arms[floor]->plan[step] : 0;
		if (sim.CanTransfer() && ((want == 'e' && done >= 1) || (want == 'h' && done >= (in + 1) / 2) ||
								  (want == 'w' && sim.FloorCalled()) || (want == 'l' && promotion))) {
			sim.Transfer();
			BuyPerks(sim);
			step++;
			game.transfers[floor]++;
			digits = 0;
			g_handBook = g_handEntry = -1;
			nextCall = now + 10 * TPS; // reading the page
			continue;
		}
		if (promotion || now - floorAt > FLOOR_LIMIT) {
			game.minutes[floor] = (now - floorAt) / double(TPS) / 60;
			game.standing[floor] = sim.Standing();
			game.cash[floor] = sim.Cash();
			game.doublings[floor] = sim.PerkLevel(BookSim::PERK_RATE) + sim.PerkLevel(BookSim::PERK_CLOSER);
			game.floors += promotion;
			if (!promotion || floor == CATEGORY_COUNT - 1) {
				game.done = promotion;
				return game;
			}
			sim.Promote();
			floorAt = now;
			step = 0;
			digits = 0;
			g_handBook = g_handEntry = -1;
			nextCall = now + 10 * TPS;
		}
	}
}

static double Median(std::vector<double> v) {
	std::sort(v.begin(), v.end());
	return v.empty() ? 0 : v[v.size() / 2];
}

int main(int argc, char** argv) {
	FILE* out = fdopen(dup(fileno(stdout)), "w");
	freopen("/dev/null", "w", stdout); // the sim logs every call
	uint32_t seeds = argc > 1 ? atoi(argv[1]) : 20, spacing = (argc > 2 ? atoi(argv[2]) : 15) * TPS;
	const Arm* once = &c_arms[3];
	fprintf(out, "median minutes over %u seeds, a number by hand every %u s; in brackets how many times pay doubled\n\n", seeds,
			spacing / TPS);
	fprintf(out, "one floor played each way, the others with a transfer when every number is called\n%-26s", "");
	for (uint32_t f = 0; f < CATEGORY_COUNT; f++) {
		fprintf(out, "%-18s", BookSim::c_categories[f]);
	}
	fprintf(out, "every floor that way\n");
	for (const auto& arm : c_arms) {
		fprintf(out, "%-26s", arm.name);
		for (uint32_t f = 0; f < CATEGORY_COUNT; f++) {
			std::vector<double> minutes, doublings;
			for (uint32_t seed = 1; seed <= seeds; seed++) {
				const Arm* plan[CATEGORY_COUNT] = {once, once, once, once};
				plan[f] = &arm;
				Game g = Play(seed, plan, spacing);
				if (g.floors > int(f)) {
					minutes.push_back(g.minutes[f]);
					doublings.push_back(g.doublings[f]);
				}
			}
			char cell[32];
			if (minutes.size() * 2 > seeds) {
				snprintf(cell, sizeof(cell), "%.1f (%.0f)", Median(minutes), Median(doublings));
			} else {
				snprintf(cell, sizeof(cell), "-");
			}
			fprintf(out, "%-18s", cell);
			fflush(out);
		}
		std::vector<double> all;
		uint32_t failed = 0;
		for (uint32_t seed = 1; seed <= seeds; seed++) {
			const Arm* plan[CATEGORY_COUNT] = {&arm, &arm, &arm, &arm};
			Game g = Play(seed, plan, spacing);
			double sum = 0;
			for (double m : g.minutes) {
				sum += m;
			}
			if (g.done) {
				all.push_back(sum);
			}
			failed += !g.done;
		}
		if (failed * 2 >= seeds) {
			fprintf(out, "- (%u gave up)\n", failed);
		} else {
			fprintf(out, "%.0f\n", Median(all));
		}
		fflush(out);
	}
	return 0;
}
