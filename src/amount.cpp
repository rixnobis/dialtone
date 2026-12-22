#include "amount.hh"

#include <psyqo/xprintf.h>

void Amount::Print(char* out, size_t size) const {
	if (!m_exponent) {
		snprintf(out, size, "%d", int(m_digits));
		return;
	}
	// three digits, cut and never rounded up: a price reads as payable only when it is
	uint32_t power = m_exponent + 5; // of the first digit
	uint32_t lead = m_digits / 1000;
	uint32_t before = power < 15 ? power % 3 : 0; // digits before the point, less one
	uint32_t scale = before == 0 ? 100 : before == 1 ? 10 : 1;
	char number[8];
	if (before == 2) {
		snprintf(number, sizeof(number), "%d", int(lead));
	} else {
		snprintf(number, sizeof(number), before ? "%d.%d" : "%d.%02d", int(lead / scale), int(lead % scale));
	}
	if (power < 15) {
		snprintf(out, size, "%s%c", number, "MBT"[power / 3 - 2]);
	} else {
		snprintf(out, size, "%se%d", number, int(power));
	}
}
