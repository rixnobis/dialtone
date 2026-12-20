#pragma once

#include "key_glyphs.hh"

#include "render/camera.hh"

#include <psyqo/advancedpad.hh>
#include <psyqo/scene.hh>
#include <psyqo/vector.hh>

class GameObject;

// what both games share at the desk: the phone's keypad, the text colours, the objects on the desk
static constexpr uint8_t KEYPAD_COLS = 3;
static constexpr uint8_t KEYPAD_ROWS = 4;
static constexpr uint8_t KEY_COUNT = KEYPAD_COLS * KEYPAD_ROWS;
// text rows a scene can put over the desk
static constexpr uint8_t MAX_TEXT_ROWS = 32;

static constexpr psyqo::Color c_bg = {.r = 12, .g = 10, .b = 18};
static constexpr psyqo::Color c_white = {.r = 255, .g = 255, .b = 255};
static constexpr psyqo::Color c_grey = {.r = 150, .g = 150, .b = 150};
static constexpr psyqo::Color c_amber = {.r = 255, .g = 176, .b = 32};
static constexpr psyqo::Color c_green = {.r = 96, .g = 255, .b = 112};
static constexpr psyqo::Color c_red = {.r = 255, .g = 96, .b = 80};
static constexpr psyqo::Color c_band = {.r = 0, .g = 0, .b = 0};
static constexpr psyqo::Color c_ink = {.r = 40, .g = 20, .b = 12};

static constexpr char c_keys[KEYPAD_ROWS][KEYPAD_COLS] = {
	{'1', '2', '3'}, {'4', '5', '6'}, {'7', '8', '9'}, {'*', '0', '#'}};

static constexpr const char* c_keyMeshes[] = {"MODELS/KEY.MB", "MODELS/KEYSEL.MB", "MODELS/KEYLIT.MB"};
static constexpr const char* c_lampMeshes[] = {"MODELS/LAMP.MB", "MODELS/LAMPLIT.MB"};

// 555-0188 with blanks for what is not dialed yet
void FormatNumber(char* out, const char* digits, uint8_t count);
GameObject* Place(const char* name, const char* mesh, const psyqo::Vec3& pos);
void SetMeshIfChanged(GameObject* object, uint8_t& current, uint8_t wanted, const char* const* meshes);

// the seat at the desk, the digits on the keypad and the text rows over it
class DeskScene : public psyqo::Scene {
  protected:
	// lights the desk, sets the lens and gives the pad to HandleButton; on the first start it also
	// seats the camera and returns true, for the scene to add its rows and desk
	bool StartDesk(StartReason reason);
	virtual void HandleButton(psyqo::AdvancedPad::Button button) = 0;
	void DrawKeyDigits(void);
	// a text row over the desk: placed once, then written and cleared as the game goes
	void PlaceRow(uint8_t row, int16_t x, int16_t y);
	void SetRow(uint8_t row, psyqo::Color colour, const char* fmt, ...);
	void ClearRow(uint8_t row) { m_rows[row].text[0] = 0; }
	// chains every row's text after whatever was chained before it, so it lands on top of the bands
	void DrawRows(void);

	Camera m_camera;
	static constexpr uint8_t ROW_TEXT = 64;
	struct TextRow {
		char text[ROW_TEXT] = {0};
		psyqo::Color colour = {.r = 255, .g = 255, .b = 255};
		int16_t x = 0, y = 0;
	};
	TextRow m_rows[MAX_TEXT_ROWS];
	KeyGlyphs m_glyphs;
};
