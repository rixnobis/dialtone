#include "backdrop.hh"

#include "madnight.hh"
#include "render/renderer.hh"

void Backdrop::Place(uint8_t half, uint8_t light) {
	uint8_t buffer = g_madnightEngine.gpu().getParity();
	int16_t x = half ? PAGE_W : 0;
	auto& page = m_pages[buffer][half].primitive;
	page.attr.setPageX((X + x) / 64).setPageY(Y / 256).set(psyqo::Prim::TPageAttr::Tex16Bits);
	auto& sprite = m_sprites[buffer][half].primitive;
	sprite.position = {{.x = x, .y = 0}};
	sprite.size = {{.x = int16_t(half ? W - PAGE_W : PAGE_W), .y = H}};
	sprite.setColor({.r = light, .g = light, .b = light});
	sprite.texInfo = {0, Y % 256, psyqo::PrimPieces::ClutIndex(0, 0)};
}

void Backdrop::Insert(uint8_t light) {
	auto& ot = Renderer::Instance().CurrentOrderingTable();
	uint8_t buffer = g_madnightEngine.gpu().getParity();
	for (uint8_t half = 0; half < 2; half++) {
		Place(half, light);
		// a bucket draws its newest first
		ot.insert(m_sprites[buffer][half], ORDERING_TABLE_SIZE - 1);
		ot.insert(m_pages[buffer][half], ORDERING_TABLE_SIZE - 1);
	}
}

void Backdrop::Capture(uint8_t light) {
	auto& gpu = g_madnightEngine.gpu();
	uint8_t buffer = gpu.getParity();
	psyqo::Prim::FastFill fill;
	gpu.getNextClear(fill);
	auto& copy = m_copy[buffer].primitive;
	copy.from = fill.rect.pos;
	copy.to = {{.x = X, .y = Y}};
	copy.size = {{.x = W, .y = H}};
	gpu.chain(m_copy[buffer]);
	gpu.chain(m_flush[buffer]);
	for (uint8_t half = 0; half < 2; half++) {
		Place(half, light);
		gpu.chain(m_pages[buffer][half]);
		gpu.chain(m_sprites[buffer][half]);
	}
}
