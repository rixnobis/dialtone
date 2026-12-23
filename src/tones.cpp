#include "tones.hh"

#include "madnight.hh"

#include <psyqo/spu.hh>

static constexpr uint32_t TONE_SPU_ADDR = 0x7f000;
static constexpr uint8_t SAMPLES_PER_PERIOD = 28; // one ADPCM block
static constexpr uint16_t VOLUME_KEYPAD = 0x1400;
static constexpr uint16_t VOLUME_LINE = 0x0e00;

// one sine period, 4-bit, as nibbles in [-7, 7]
static constexpr int8_t c_sine[SAMPLES_PER_PERIOD] = {0, 2, 3, 4, 5, 6, 7, 7, 7, 6, 5, 4, 3, 2,
													 0, -2, -3, -4, -5, -6, -7, -7, -7, -6, -5, -4, -3, -2};

static VagEntry s_tone;

static uint16_t PitchFor(uint16_t frequency) {
	return uint32_t(frequency) * SAMPLES_PER_PERIOD * SPU_NOMINAL_PITCH / psyqo::SPU::BASE_SAMPLE_RATE;
}

void Tones::Init(void) {
	// Two blocks of one sine period each, filter 0, shift 1 (each nibble lands as nibble << 11).
	// The first carries loop start, the second end + repeat (flag byte exactly 3), so the voice
	// loops over both. A single block flagged 0x07 plays once and mutes in Redux, which only
	// repeats on an end block whose flag byte is 3.
	alignas(4) uint8_t block[2 * psyqo::SPU::ADPCM_BLOCK_SIZE];
	for (uint8_t b = 0; b < 2; b++) {
		uint8_t* p = block + b * psyqo::SPU::ADPCM_BLOCK_SIZE;
		p[0] = 0x01;
		p[1] = b == 0 ? 0x04 : 0x03;
		for (uint8_t i = 0; i < SAMPLES_PER_PERIOD; i += 2) {
			p[2 + i / 2] = (c_sine[i] & 0xf) | ((c_sine[i + 1] & 0xf) << 4);
		}
	}
	psyqo::SPU::dmaWrite(TONE_SPU_ADDR, block, sizeof(block));

	s_tone.spuAddr = TONE_SPU_ADDR;
	s_tone.size = sizeof(block);
	m_ready = true;
}

void Tones::Play(uint8_t voice, uint16_t frequency, uint16_t volume) {
	if (!m_ready) {
		return;
	}
	auto& sound = g_madnightEngine.m_soundManager;
	s_tone.pitch = PitchFor(frequency);
	sound.PlayVAGFile(&s_tone, voice, sound.CreatePlaybackConfig(&s_tone, volume), true);
}

void Tones::Stop(uint8_t voiceMask) { g_madnightEngine.m_soundManager.SilenceChannels(voiceMask); }

void Tones::Digit(char digit) {
	static constexpr uint16_t rows[] = {697, 770, 852, 941};
	static constexpr uint16_t cols[] = {1209, 1336, 1477};
	uint8_t row, col;
	if (digit == '*' || digit == '0' || digit == '#') {
		row = 3, col = digit == '*' ? 0 : (digit == '0' ? 1 : 2);
	} else {
		uint8_t n = digit - '1';
		row = n / 3, col = n % 3;
	}
	Play(0, rows[row], VOLUME_KEYPAD);
	Play(1, cols[col], VOLUME_KEYPAD);
	m_digitTimer = 6;
}

void Tones::Line(uint8_t line, Cue cue) {
	m_lines[line].cue = cue;
	m_lines[line].t = 0;
	Stop(0b11 << (2 + line * 2));
	TickLine(line);
}

bool Tones::Ringing(void) const {
	for (const auto& v : m_lines) {
		if (v.cue == Cue::RingbackUS || v.cue == Cue::Ring || v.cue == Cue::RingInside) {
			return true;
		}
	}
	return false;
}

void Tones::Hush(void) {
	Stop(0xff);
	m_goalNext |= m_goal && m_winTimer; // cut off, it plays when the game goes on
	m_digitTimer = m_winTimer = 0;
	m_hushed = true;
}

void Tones::Win(void) {
	m_goalNext |= m_goal && m_winTimer;
	m_winStep = 0;
	m_winTimer = 1;
	m_goal = false;
}

void Tones::Goal(void) {
	if (m_winTimer) {
		m_goalNext = true;
		return;
	}
	Win();
	m_goal = true;
}

void Tones::TickLine(uint8_t line) {
	auto& v = m_lines[line];
	uint8_t a = 2 + line * 2;
	uint16_t lo = 0, hi = 0, on = 0, period = 0;
	switch (v.cue) {
		case Cue::RingbackUS:
			lo = 440, hi = 480, on = 120, period = 360;
			break;
		case Cue::DialTone:
			lo = 350, hi = 440, on = 60000, period = 60000; // never off
			break;
		case Cue::Busy:
			lo = 480, hi = 620, on = 25, period = 50;
			break;
		case Cue::Ring:
		case Cue::RingInside: {
			// a bell: a burst of short pulses, then quiet, louder than a ringback
			auto sounds = [&](uint16_t t) {
				uint16_t phase = t % 300;
				bool burst = v.cue == Cue::Ring ? phase < 120 : phase < 40 || (phase >= 64 && phase < 104);
				return burst && (phase / 8) % 2 == 0;
			};
			bool pulse = sounds(v.t);
			bool was = v.t > 0 && sounds(v.t - 1);
			if (pulse && !was) {
				Play(a, 680, VOLUME_KEYPAD);
				Play(a + 1, 900, VOLUME_KEYPAD);
			} else if (!pulse && was) {
				Stop(0b11 << a);
			}
			v.t++;
			return;
		}
		default:
			return;
	}

	uint16_t phase = v.t % period;
	if (phase == 0 || (m_hushed && phase < on)) {
		uint16_t volume = line == 0 ? VOLUME_LINE : VOLUME_LINE / 2;
		Play(a, lo, volume);
		Play(a + 1, hi, volume);
	} else if (phase == on) {
		Stop(0b11 << a);
	}
	v.t++;
}

void Tones::Tick(uint32_t ticks) {
	while (ticks--) {
		if (m_digitTimer && --m_digitTimer == 0) {
			Stop(0b11);
		}

		for (uint8_t i = 0; i < 2; i++) {
			TickLine(i);
		}
		m_hushed = false;

		if (m_goalNext && !m_winTimer) {
			m_goalNext = false;
			Goal();
		}
		if (m_winTimer && --m_winTimer == 0) {
			static constexpr uint16_t win[] = {523, 659, 784, 1047, 0}, goal[] = {392, 392, 587, 784, 0};
			uint16_t note = (m_goal ? goal : win)[m_winStep++];
			if (note) {
				Play(6, note, VOLUME_KEYPAD);
				Play(7, note / 2, VOLUME_KEYPAD / 2);
				m_winTimer = m_winStep == 4 ? (m_goal ? 60 : 30) : m_goal ? 14 : 9;
			} else {
				Stop(0b11 << 6);
			}
		}
	}
}
