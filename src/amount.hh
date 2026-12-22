#pragma once

#include <stddef.h>
#include <stdint.h>

// Money and standing, from one dollar to far past anything with a name: digits * 10^exponent, six digits at
// most. Whole and exact below a million; above it a value keeps its six leading digits and drops the rest.
// Integers only, and nothing wider than 32 bits: the PlayStation has no floating point and its divider is 32 bit.
class Amount {
  public:
	static constexpr uint32_t DIGITS = 1000000; // the first value that needs an exponent

	constexpr Amount() = default;
	constexpr Amount(uint32_t value) : Amount(value, 0) {}
	// value * 10^exponent
	static constexpr Amount Of(uint32_t value, uint16_t exponent) { return Amount(value, exponent); }

	constexpr bool IsZero(void) const { return m_digits == 0; }
	constexpr uint32_t Digits(void) const { return m_digits; }
	constexpr uint16_t Exponent(void) const { return m_exponent; }

	constexpr bool operator==(const Amount& o) const { return m_digits == o.m_digits && m_exponent == o.m_exponent; }
	constexpr bool operator<(const Amount& o) const {
		// with an exponent the digits are full, so the exponent decides first
		return m_exponent != o.m_exponent ? m_exponent < o.m_exponent : m_digits < o.m_digits;
	}
	constexpr bool operator>(const Amount& o) const { return o < *this; }
	constexpr bool operator<=(const Amount& o) const { return !(o < *this); }
	constexpr bool operator>=(const Amount& o) const { return !(*this < o); }

	constexpr Amount operator+(const Amount& o) const {
		const Amount &big = *this < o ? o : *this, &small = *this < o ? *this : o;
		return Amount(big.m_digits + small.At(big.m_exponent), big.m_exponent);
	}
	// never below zero: a fine takes what there is
	constexpr Amount operator-(const Amount& o) const {
		if (*this <= o) {
			return Amount();
		}
		if (m_exponent == 0) {
			return Amount(m_digits - o.m_digits);
		}
		// one digit more than is kept, so 1.00000M - 1 is 999999 and not a million
		uint32_t part = o.m_exponent >= m_exponent ? o.m_digits * 10 : o.At(m_exponent - 1);
		return Amount(m_digits * 10 - part, m_exponent - 1);
	}
	constexpr Amount& operator+=(const Amount& o) { return *this = *this + o; }
	constexpr Amount& operator-=(const Amount& o) { return *this = *this - o; }

	// times a factor in hundredths: 250 is two and a half times. Up to 4294 (six digits times it fit 32 bits);
	// a bigger one is several of these
	constexpr Amount Percent(uint32_t hundredths) const { return Scale(hundredths, -2); }
	// times factor * 10^power, the factor up to 4294 again. Rounds down
	constexpr Amount Scale(uint32_t factor, int16_t power) const {
		uint32_t product = m_digits * factor;
		int32_t exponent = int32_t(m_exponent) + power;
		for (; exponent < 0 && product; exponent++) {
			product /= 10;
		}
		return Amount(product, exponent < 0 ? 0 : exponent);
	}
	// times two, `times` times
	constexpr Amount Doubled(uint8_t times) const {
		Amount a = *this;
		for (; times >= 10; times -= 10) {
			a = a.Scale(1024, 0);
		}
		return a.Scale(1u << times, 0);
	}
	constexpr Amount Half(void) const { return Percent(50); }

	// the square root, rounded down, good to four digits
	constexpr Amount Root(void) const {
		uint32_t value = m_digits;
		int32_t exponent = m_exponent;
		// two more digits to work with, taken from the exponent; an odd one gives one more
		if (exponent >= 2) {
			value *= 100;
			exponent -= 2;
		}
		if (exponent & 1) {
			value *= 10;
			exponent--;
		}
		uint32_t root = 0;
		for (uint32_t bit = 1u << 15; bit; bit >>= 1) {
			if ((root | bit) * (root | bit) <= value) {
				root |= bit;
			}
		}
		return Amount(root, exponent / 2);
	}

	// how far along this is towards `whole`, 0 to 100
	constexpr uint8_t PercentOf(const Amount& whole) const {
		if (*this >= whole) {
			return 100;
		}
		uint32_t part = At(whole.m_exponent), all = whole.m_digits;
		return part * 100 / all;
	}

	// "999999", "1.23M", "45.6B", "789T", then "1.23e15". `size` 12 fits everything
	void Print(char* out, size_t size) const;

  private:
	constexpr Amount(uint32_t value, uint32_t exponent) : m_digits(value), m_exponent(exponent) {
		if (!m_digits) {
			m_exponent = 0;
		}
		while (m_digits >= DIGITS) {
			m_digits /= 10;
			m_exponent++;
		}
		// back to full digits, so equal values are equal
		while (m_exponent && m_digits < DIGITS / 10) {
			m_digits *= 10;
			m_exponent--;
		}
	}
	// the digits this has at a bigger exponent
	constexpr uint32_t At(uint16_t exponent) const {
		uint32_t digits = m_digits;
		for (uint16_t e = m_exponent; e < exponent && digits; e++) {
			digits /= 10;
		}
		return digits;
	}

	uint32_t m_digits = 0;
	uint16_t m_exponent = 0;
};

// for a printf: AmountText(cash).text
struct AmountText {
	char text[12];
	explicit AmountText(const Amount& a) { a.Print(text, sizeof(text)); }
};
