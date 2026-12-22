#pragma once

#include <psyqo/fragments.hh>
#include <psyqo/primitives/common.hh>
#include <psyqo/primitives/control.hh>
#include <psyqo/primitives/misc.hh>
#include <psyqo/primitives/sprites.hh>

// The parts of the desk that never move, drawn once and kept in VRAM as a 320x240 picture. The camera
// is fixed, so after that the 3D only has the keys, the handset and the lamps to do.
class Backdrop final {
  public:
	// behind everything the renderer is about to draw; light 128 is the picture as it was taken
	void Insert(uint8_t light);
	// right after Renderer::Render: keeps what is on the drawing buffer, then draws it back at `light`
	void Capture(uint8_t light);

  private:
	// 320 pixels of 15bpp are two texture pages wide, so two sprites
	static constexpr uint16_t X = 384, Y = 0, W = 320, H = 240, PAGE_W = 256;
	void Place(uint8_t half, uint8_t light);
	struct Copy {
		uint32_t command = 0x80000000; // GP0(80h), VRAM to VRAM
		psyqo::Vertex from, to, size;
	};
	psyqo::Fragments::SimpleFragment<psyqo::Prim::TPage> m_pages[2][2];
	psyqo::Fragments::SimpleFragment<psyqo::Prim::Sprite> m_sprites[2][2];
	psyqo::Fragments::SimpleFragment<Copy> m_copy[2];
	psyqo::Fragments::SimpleFragment<psyqo::Prim::FlushCache> m_flush[2];
};
