// Amount against 128 bit integers and long doubles: every operation on values from one dollar to 10^30.
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "amount.hh"

using Wide = unsigned __int128;
static int g_failures = 0, g_checks = 0;

static Wide Value(const Amount& a) {
	Wide v = a.Digits();
	for (int i = 0; i < a.Exponent(); i++) {
		v *= 10;
	}
	return v;
}

// what a six digit value may lose: one in the last digit it keeps
static bool Near(Wide got, Wide want, int units = 1) {
	Wide unit = 1;
	while (want / unit >= Amount::DIGITS) {
		unit *= 10;
	}
	Wide d = got > want ? got - want : want - got;
	return want < Amount::DIGITS ? d == 0 : d <= unit * units;
}

static void Check(bool ok, const char* what, const Amount& a, const Amount& b) {
	g_checks++;
	if (!ok && g_failures++ < 20) {
		printf("FAIL %s: %ue%u, %ue%u\n", what, a.Digits(), a.Exponent(), b.Digits(), b.Exponent());
	}
}

static void Prints(const Amount& a, const char* want) {
	char text[12];
	a.Print(text, sizeof(text));
	g_checks++;
	if (strcmp(text, want)) {
		g_failures++;
		printf("FAIL print: got %s, want %s\n", text, want);
	}
}

int main(void) {
	uint64_t rng = 88172645463325252ull;
	auto next = [&] {
		rng ^= rng << 13;
		rng ^= rng >> 7;
		rng ^= rng << 17;
		return rng;
	};
	auto pick = [&] {
		uint32_t limit = 1;
		for (int i = next() % 10; i > 0; i--) {
			limit *= 10;
		}
		return Amount::Of(next() % limit, next() % 3 ? next() % 25 : 0);
	};
	for (int i = 0; i < 2000000; i++) {
		Amount a = pick(), b = pick();
		if (i % 4 == 0) {
			b = a + Amount(next() % 3); // neighbours
		}
		Wide x = Value(a), y = Value(b);
		Check(a.Digits() < Amount::DIGITS && (!a.Exponent() || a.Digits() >= Amount::DIGITS / 10), "not normal", a, a);
		Check((a < b) == (x < y) && (a == b) == (x == y) && (a <= b) == (x <= y), "compare", a, b);
		Check(Near(Value(a + b), x + y, 2) && (a + b) >= a && (a + b) == (b + a), "add", a, b);
		Check(x <= y ? (a - b).IsZero() : Near(Value(a - b), x - y, 11), "subtract", a, b);
		Check((a - b) <= a, "subtract grew", a, b);
		uint32_t f = next() % 4295;
		Check(Near(Value(a.Percent(f)), x * f / 100), "percent", a, Amount(f));
		long double root = sqrtl((long double)x), got = (long double)Value(a.Root());
		Check(got <= root * 1.0000001L && got >= root - (root < 10000 ? 1.0001L : root * 0.0011L), "root", a, a);
		if (y) {
			int part = a.PercentOf(b), want = x >= y ? 100 : int(x * 100 / y);
			Check(part <= want && part >= want - 1, "percent of", a, b);
		}
	}
	Prints(0, "0");
	Prints(999999, "999999");
	Prints(1000000, "1.00M");
	Prints(12345678, "12.3M");
	Prints(999999999, "999M");
	Prints(4294967295u, "4.29B");
	Prints(Amount::Of(140, 10), "1.40T");
	Prints(Amount::Of(999999, 9), "999T");
	Prints(Amount::Of(1, 15), "1.00e15");
	Prints(Amount::Of(123456, 295), "1.23e300");
	printf("%d checks, %d failures\n", g_checks, g_failures);
	return g_failures != 0;
}
