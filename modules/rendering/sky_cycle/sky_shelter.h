/**************************************************************************/
/*  sky_shelter.h                                                         */

#pragma once

#include "core/math/vector2.h"
#include "core/math/vector2i.h"
#include "scene/resources/image_texture.h"

// The height of the highest roof over each cell of a square grid around a
// point. Rain and snow read it as a texture and are not drawn under a roof.
// A cell is kept in the texel its index wraps to, so a move casts only the new
// cells and the shader needs no origin.
class SkyShelter {
public:
	static constexpr int CELLS = 32;
	static constexpr real_t CELL_SIZE = 1.0;
	static constexpr float OPEN = -1.0e9f;

private:
	Vector2i held[CELLS * CELLS];
	Ref<Image> heights = Image::create_empty(CELLS, CELLS, false, Image::FORMAT_RF);
	Ref<ImageTexture> texture;
	Vector2 low;
	int next = 0;
	bool changed = false;

	static Vector2i cell_of(const Vector2 &in_at) { return Vector2i((in_at / CELL_SIZE).floor()); }
	static Vector2i texel_of(const Vector2i &in_cell) { return Vector2i(Math::posmod(in_cell.x, CELLS), Math::posmod(in_cell.y, CELLS)); }

	template <typename F>
	void cast(const Vector2i &in_cell, F &&in_height_at) {
		const Vector2i texel = texel_of(in_cell);
		const float height = in_height_at((Vector2(in_cell) + Vector2(0.5, 0.5)) * CELL_SIZE);
		if (height != heights->get_pixelv(texel).r) {
			heights->set_pixelv(texel, Color(height, 0, 0));
			changed = true;
		}
		held[texel.y * CELLS + texel.x] = in_cell;
	}

public:
	// Casts every cell the grid has moved onto, then `in_budget` of the rest in
	// turn, so a roof that moves is seen in the end.
	template <typename F>
	void update(const Vector2 &in_around, int in_budget, F &&in_height_at) {
		const Vector2i first = cell_of(in_around) - Vector2i(CELLS / 2, CELLS / 2);
		low = Vector2(first) * CELL_SIZE;
		for (int i = 0; i < CELLS * CELLS; i++) {
			const Vector2i cell = first + Vector2i(i % CELLS, i / CELLS);
			const Vector2i texel = texel_of(cell);
			if (held[texel.y * CELLS + texel.x] != cell) {
				cast(cell, in_height_at);
			}
		}
		for (int i = 0; i < in_budget; i++) {
			cast(held[next], in_height_at);
			next = (next + 1) % (CELLS * CELLS);
		}
		if (changed && texture.is_valid()) {
			texture->update(heights);
		}
		changed = false;
	}

	float get_height(const Vector2 &in_at) const {
		const Vector2i cell = cell_of(in_at);
		const Vector2i texel = texel_of(cell);
		return held[texel.y * CELLS + texel.x] == cell ? heights->get_pixelv(texel).r : OPEN;
	}

	// The corner the grid covers from. Past it the texels hold other places.
	Vector2 get_low() const { return low; }

	// Apart from the constructor, so a grid with no renderer can still be used.
	void make_texture() {
		if (texture.is_null()) {
			texture = ImageTexture::create_from_image(heights);
		}
	}

	const Ref<ImageTexture> &get_texture() const { return texture; }

	SkyShelter() {
		heights->fill(Color(OPEN, 0, 0));
		for (int i = 0; i < CELLS * CELLS; i++) {
			held[i] = Vector2i(INT32_MIN, INT32_MIN);
		}
	}
};
