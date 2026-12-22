// Balance harness: plays BookSim with a scripted bot, one floor at a time, and measures how long it takes.
// One sim tick is one video frame (60 Hz). Everything is public BookSim API.
#include <algorithm>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <string>
#include <vector>

#include "book_sim.hh"
#include "rand.hh"

static constexpr uint32_t TPS = 60;
static constexpr uint32_t MAX_TICKS = 4 * 3600 * TPS; // 4 hours of sim time
static constexpr uint32_t DIGIT_TICKS = 20;			   // 3 key presses a second
static constexpr uint32_t ANSWER_TICKS = 60;		   // the corp's ring is picked up this long after it starts

static FILE* g_out = nullptr; // the real stdout; the sim's own printf log goes to /dev/null

struct Event {
	uint32_t seed, floor, tick, cash;
	std::string what;
};

struct Listener final : BookListener {
	BookSim* sim = nullptr;
	std::vector<Event>* events = nullptr;
	uint32_t* now = nullptr;
	uint32_t seed = 0, floor = 0;
	uint32_t sales = 0, advances = 0;
	void Log(const std::string& what) { events->push_back({seed, floor, *now, sim->Cash(), what}); }
	void OnDigit(uint8_t, char) override {}
	void OnRing(uint8_t) override {}
	void OnDead(uint8_t) override {}
	void OnHangUp(uint8_t) override {}
	void OnSold(uint8_t) override { sales++; }
	void OnIncoming(Incoming, IncomingEvent) override {}
	void OnBookDone(uint8_t book) override { Log(std::string("book done: ") + BookSim::c_books[book].name); }
	void OnBookGiven(uint8_t book) override {
		advances++;
		Log(std::string("book given: ") + BookSim::c_books[book].name);
	}
	void OnNote(void) override {}
	void OnNoteAnswered(void) override {}
};

// Full: the stated order, upgrades first and books last. BooksWhenDry: the same, but the next book is bought as
// soon as cash allows once every number in the owned books has been called or is on the autodialer's list
// Splurge: every upgrade of any kind the moment it can be paid for, never a book, so the corp has to advance them
// Saver: honest play, upgrades only out of what is left once the next book is paid for
// OneAtOnce: the same, but the only gear is the first autodialer and the line it needs
enum class Mode { Full, BooksWhenDry, Splurge, Saver, OneAtOnce, Control };

struct Result {
	bool done = false;
	uint32_t ticks = 0;
	std::vector<Event> events;
	uint32_t sales = 0, cash = 0, earned = 0, calls = 0, spent = 0, advances = 0, debt = 0;
};

static bool Claimed(const BookSim& s, uint8_t b, uint8_t e, int hb, int he) {
	if (b == hb && e == he) {
		return true;
	}
	for (uint8_t i = 0; i < s.Lines(); i++) {
		const auto& l = s.GetLine(i);
		if (l.byMachine && l.state != BookLineState::Idle && l.book == b && l.entry == e) {
			return true;
		}
	}
	return false;
}

// the first number nobody has called, queued or in flight; `allowQueued` also takes ones on the autodialer's list
static bool PickUncalled(const BookSim& s, int hb, int he, uint8_t& ob, uint8_t& oe) {
	for (uint8_t b = 0; b < BOOK_COUNT; b++) {
		if (!s.Owned(b)) {
			continue;
		}
		for (uint8_t e = 0; e < BookSim::c_books[b].entries; e++) {
			if (s.EntryStatus(b, e) == Entry::Unknown && !s.IsQueued(b, e) && !Claimed(s, b, e, hb, he)) {
				ob = b;
				oe = e;
				return true;
			}
		}
	}
	return false;
}

// callSpacing: 0 dials as fast as the keypad allows; otherwise a number is started every callSpacing ticks
static Result Play(uint32_t seed, uint32_t floor, Mode mode, uint32_t callSpacing = 0) {
	static BookSim sim; // big, keep off the stack
	Rand rand;
	rand.seed(seed * 2654435761u + 1);
	Result res;
	uint32_t now = 0;
	Listener lis;
	lis.sim = &sim;
	lis.events = &res.events;
	lis.now = &now;
	lis.seed = seed;
	lis.floor = floor;
	sim = BookSim();
	sim.Init(&rand, &lis, seed);
	if (floor > 0) {
		// a fresh run on that floor: its first book yours, nothing called yet
		uint8_t first = 0;
		while (BookSim::c_books[first].category != floor) {
			first++;
		}
		sim.DebugSmallBusiness(1, BookSim::c_books[first].entries, floor);
	}
	const uint8_t cat = sim.Category();
	uint32_t spent = 0;

	int handDigits = 0, hb = -1, he = -1;
	char num[BOOK_NUMBER_LENGTH + 1] = {0};
	uint32_t nextPress = DIGIT_TICKS, ringSince = 0, nextCallAt = 0;
	bool ringing = false;

	for (now = 0; now < MAX_TICKS;) {
		BookSim& s = sim;
		// the corp's phone
		if (s.Ringing() != Incoming::None) {
			if (!ringing) {
				ringing = true;
				ringSince = now;
			}
			if (now - ringSince >= ANSWER_TICKS) {
				s.Answer();
				ringing = false;
			}
		} else {
			ringing = false;
		}

		// shopping, in order, whenever cash allows
		for (bool again = true; again;) {
			again = false;
			uint8_t lines = s.Lines(), level = s.AutoLevel();
			bool dry = false;
			if (mode == Mode::BooksWhenDry) {
				uint8_t pb, pe;
				dry = !PickUncalled(s, -1, -1, pb, pe);
			}
			if (mode == Mode::Splurge) {
				for (uint8_t item = 0; item < BookSim::SHOP_ENTRIES && !again; item++) {
					again = s.Buy(item);
				}
				continue;
			}
			if (mode == Mode::Saver || mode == Mode::OneAtOnce) {
				uint32_t reserve = 0;
				for (uint8_t b = 0; b < BOOK_COUNT; b++) {
					if (BookSim::c_books[b].category == s.Category() && !s.Owned(b)) {
						reserve = BookSim::c_books[b].price;
						break;
					}
				}
				for (uint8_t item = 0; item < BookSim::SHOP_ENTRIES && !again; item++) {
					if (mode == Mode::OneAtOnce && (item > 1 || (item == 0 && s.Lines() > 1) || (item == 1 && s.AutoLevel()))) {
						continue;
					}
					again = s.ShopPrice(item) && s.Cash() >= s.ShopPrice(item) + reserve && s.Buy(item);
				}
				if (again) {
					continue;
				}
			}
			if (mode != Mode::Control && mode != Mode::Saver && mode != Mode::OneAtOnce && !dry) {
				// target sequence: line 2, autodialer, then a line and a level in turn, up to the level the
				// ground floor allows; then books
				int target = -1; // 0 line, 1 autodialer
				if (lines < 2) {
					target = 0;
				} else if (level == 0) {
					target = 1;
				} else if (level < BookSim::AUTO_RESIDENTIAL_MAX) {
					target = level >= lines - 1 ? 0 : 1;
				}
				if (target >= 0) {
					uint32_t price = s.ShopPrice(target);
					if (price && s.Cash() >= price && !s.ShopLocked(target) && !s.ShopNeedsLine(target)) {
						s.Buy(target);
						lis.Log(target == 0 ? "bought line " + std::to_string(s.Lines())
											: "bought autodialer level " + std::to_string(s.AutoLevel()));
						again = true;
					}
					continue; // wait for it; nothing below until the upgrades are done
				}
			}
			uint8_t list[BOOK_COUNT];
			uint8_t n = s.ForSaleList(list);
			if (n && s.Cash() >= BookSim::c_books[list[0]].price) {
				uint32_t price = BookSim::c_books[list[0]].price;
				if (s.BuyBook(list[0])) {
					spent += price;
					lis.Log(std::string("bought book: ") + BookSim::c_books[list[0]].name);
					again = true;
				}
			}
		}

		// the autodialer's list: only numbers nobody has called, kept full
		if (s.HasAutodialer() && now % 5 == 0) {
			for (uint8_t b = 0; b < BOOK_COUNT; b++) {
				if (!s.Owned(b)) {
					continue;
				}
				for (uint8_t e = 0; e < BookSim::c_books[b].entries; e++) {
					if (s.IsQueued(b, e) && s.EntryStatus(b, e) != Entry::Unknown) {
						s.ToggleQueued(b, e); // called already
					}
				}
			}
			uint8_t qb, qe;
			while (s.QueueLength() < s.QueueCapacity() && PickUncalled(s, hb, he, qb, qe)) {
				if (!s.ToggleQueued(qb, qe)) {
					break;
				}
			}
		}

		// the handset: one digit every DIGIT_TICKS
		if (handDigits == BOOK_NUMBER_LENGTH && s.HandLine() < 0) {
			handDigits = 0;
			hb = he = -1;
			nextPress = now + DIGIT_TICKS;
		}
		if (now >= nextPress) {
			if (handDigits == 0) {
				uint8_t pb, pe;
				if (now >= nextCallAt && PickUncalled(s, -1, -1, pb, pe)) {
					s.EntryNumber(pb, pe, num);
					if (s.PressDigit(num[0])) {
						handDigits = 1;
						nextCallAt = now + callSpacing;
						hb = pb;
						he = pe;
					}
				}
				nextPress = now + DIGIT_TICKS;
			} else if (handDigits < BOOK_NUMBER_LENGTH) {
				s.PressDigit(num[handDigits++]);
				nextPress = now + DIGIT_TICKS;
			}
		}

		s.Tick(1);
		now++;
		if (s.BooksDoneIn(cat) == s.BooksIn(cat)) {
			lis.Log("floor done");
			res.done = true;
			break;
		}
	}
	if (!res.done) {
		lis.Log("timeout");
	}
	res.ticks = now;
	res.sales = sim.Connects();
	res.cash = sim.Cash();
	res.earned = sim.Earned();
	res.calls = sim.Calls();
	res.spent = spent;
	res.advances = lis.advances;
	res.debt = sim.Debt();
	return res;
}

static double Median(std::vector<double> v) {
	std::sort(v.begin(), v.end());
	size_t n = v.size();
	return n ? (n % 2 ? v[n / 2] : (v[n / 2 - 1] + v[n / 2]) / 2) : 0;
}

int main(int argc, char** argv) {
	g_out = fdopen(dup(fileno(stdout)), "w");
	freopen("/dev/null", "w", stdout); // the sim logs every call with printf
	uint32_t seeds = 20;
	if (argc > 1) {
		seeds = atoi(argv[1]);
	}
	FILE* csv = fopen("out/events.csv", "w");
	FILE* sum = fopen("out/summary.txt", "w");
	if (!csv || !sum) {
		fprintf(stderr, "run from tools/host_sim with an out/ directory\n");
		return 1;
	}
	auto say = [&](const char* fmt, auto... a) {
		fprintf(g_out, fmt, a...);
		fprintf(sum, fmt, a...);
	};
	fprintf(csv, "policy,seed,floor,sim_seconds,cash,event\n");
	for (Mode mode : {Mode::Full, Mode::BooksWhenDry, Mode::Splurge, Mode::Saver})
	for (uint32_t floor = 0; floor < CATEGORY_COUNT; floor++) {
		const char* policy = mode == Mode::Full ? "upgrades-first" : mode == Mode::Splurge ? "never-buys-books" : mode == Mode::Saver ? "saves-for-books" : "books-when-dry";
		std::vector<double> mins, debts, standing;
		uint32_t advances = 0;
		uint32_t timeouts = 0;
		std::vector<std::vector<double>> bought(BOOK_COUNT);
		std::vector<std::vector<double>> given(BOOK_COUNT);
		for (uint32_t seed = 1; seed <= seeds; seed++) {
			Result r = Play(seed, floor, mode);
			for (const auto& e : r.events) {
				fprintf(csv, "%s,%u,%u,%.1f,%u,%s\n", policy, e.seed, e.floor, e.tick / double(TPS), e.cash, e.what.c_str());
				for (uint8_t b = 0; b < BOOK_COUNT; b++) {
					if (e.what == std::string("bought book: ") + BookSim::c_books[b].name) {
						bought[b].push_back(e.tick / double(TPS) / 60);
					}
					if (e.what == std::string("book given: ") + BookSim::c_books[b].name) {
						given[b].push_back(e.tick / double(TPS) / 60);
					}
				}
			}
			if (r.done) {
				mins.push_back(r.ticks / double(TPS) / 60);
				debts.push_back(r.debt);
				standing.push_back(r.calls / 10 + r.sales / 2);
				advances += r.advances;
			} else {
				timeouts++;
			}
		}
		say("[%s] floor %u %s: finished %zu/%u seeds", policy, floor, BookSim::c_categories[floor], mins.size(), seeds);
		if (!mins.empty()) {
			say(", minutes median %.1f min %.1f max %.1f", Median(mins), *std::min_element(mins.begin(), mins.end()),
				*std::max_element(mins.begin(), mins.end()));
		}
		say(" (%u timed out at 240 min)\n", timeouts);
		if (!mins.empty()) {
			say("  %.1f books advanced a seed, debt left median $%.0f max $%.0f, standing for the promotion median %.0f\n",
				advances / double(mins.size()), Median(debts), *std::max_element(debts.begin(), debts.end()), Median(standing));
		}
		for (uint8_t b = 0; b < BOOK_COUNT; b++) {
			if (BookSim::c_books[b].category != floor) {
				continue;
			}
			if (!bought[b].empty()) {
				say("  %-20s bought in %zu/%u seeds, minutes median %.1f min %.1f max %.1f\n", BookSim::c_books[b].name,
					bought[b].size(), seeds, Median(bought[b]), *std::min_element(bought[b].begin(), bought[b].end()),
					*std::max_element(bought[b].begin(), bought[b].end()));
			}
			if (!given[b].empty()) {
				say("  %-20s handed over by the corp in %zu seeds, minutes median %.1f\n", BookSim::c_books[b].name,
					given[b].size(), Median(given[b]));
			}
		}
	}

	// is the autodialer worth its price: with it upgraded out of spare cash, and with only the first one. A bot
	// dials three keys a second without a pause; a person is slower, so also at a number every 15 and 25 s
	for (uint32_t spacing : {0u, 900u, 1500u}) {
		for (uint32_t floor = 0; floor < CATEGORY_COUNT; floor++) {
			for (Mode mode : {Mode::OneAtOnce, Mode::Saver}) {
				std::vector<double> mins, cash, debts;
				for (uint32_t seed = 1; seed <= seeds; seed++) {
					Result r = Play(seed, floor, mode, spacing);
					mins.push_back(r.ticks / double(TPS) / 60);
					cash.push_back(r.cash);
					debts.push_back(r.debt);
				}
				say("autodialer %s, floor %u, a number every %u s: minutes %.1f, cash left $%.0f, debt left $%.0f\n",
					mode == Mode::Saver ? "upgraded" : "one call", floor, spacing / 60, Median(mins), Median(cash), Median(debts));
			}
		}
	}

	// positive control: residential, hand only, one line, no shop items (books are bought, as the game requires)
	FILE* ctl = fopen("out/control.csv", "w");
	fprintf(ctl, "spacing,seed,minutes,sales,calls,earned,cash,spent_on_books\n");
	for (uint32_t spacing : {0u, 900u}) {
		std::vector<double> cm, cs, cc, ce, ck, cb;
		for (uint32_t seed = 1; seed <= seeds; seed++) {
			Result r = Play(seed, 0, Mode::Control, spacing);
			fprintf(ctl, "%u,%u,%.1f,%u,%u,%u,%u,%u\n", spacing, seed, r.ticks / double(TPS) / 60, r.sales, r.calls,
					r.earned, r.cash, r.spent);
			cm.push_back(r.ticks / double(TPS) / 60);
			cs.push_back(r.sales);
			cc.push_back(r.calls);
			ce.push_back(r.earned);
			ck.push_back(r.cash);
			cb.push_back(r.spent);
			if (!r.done) {
				say("control seed %u did not finish\n", seed);
			}
		}
		say("control, residential, hand only, 1 line, no shop items, %s, median over %u seeds: minutes %.1f, sales %.1f "
			"(min %.0f max %.0f), calls %.0f, earned $%.0f (min %.0f max %.0f), spent on books $%.0f, cash left $%.0f\n",
			spacing ? "a number every 900 ticks" : "dialled as fast as 3 keys a second", seeds, Median(cm), Median(cs),
			*std::min_element(cs.begin(), cs.end()), *std::max_element(cs.begin(), cs.end()), Median(cc), Median(ce),
			*std::min_element(ce.begin(), ce.end()), *std::max_element(ce.begin(), ce.end()), Median(cb), Median(ck));
	}
	return 0;
}
