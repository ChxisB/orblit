/**************************************************************************/
/*  glyph_outline.h                                                       */

#pragma once

#include "core/containers/hashfuncs.h"
#include "core/containers/local_vector.h"
#include "core/containers/vector.h"
#include "core/math/math_funcs.h"
#include "core/math/vector2.h"
#include "core/variant/dictionary.h"

// One corner of a glyph outline after its curves were cut into short straight pieces.
struct OutlinePoint {
	Vector2 position;
	// True where the font puts a point on the curve. The wall of an extruded glyph is
	// shaded flat towards the next point there. A point cut from a curve blends the
	// directions of both neighboring pieces, so a curved wall looks smooth.
	bool is_corner = false;
};

// One closed loop of an outline: the edge of a letter or the edge of a hole in it.
struct OutlineLoop {
	Vector<OutlinePoint> points;
	// The distance around the loop. It spreads the wall texture along the loop.
	real_t perimeter = 0.0;
	// Holes run clockwise. The wall of a hole samples another strip of the texture.
	bool counter_clockwise = true;
};

// A glyph as the text mesh needs it: loops for the walls, triangles for the faces
// and the box around both. All positions are scaled by the pixel size already.
struct GlyphOutline {
	Vector<OutlineLoop> loops;
	// Three entries per triangle.
	Vector<Vector2> triangles;
	Vector2 min_corner = Vector2(Math::INF, Math::INF);
	Vector2 max_corner = Vector2(-Math::INF, -Math::INF);
};

// A glyph of one font. The same glyph at another size is another font size, and
// the font resource differs, so the font id and the glyph index are enough.
struct GlyphOutlineKey {
	uint64_t font_id;
	uint32_t glyph_index;

	bool operator==(const GlyphOutlineKey &in_other) const {
		return font_id == in_other.font_id && glyph_index == in_other.glyph_index;
	}
};

// Hashes the two fields on their own. Hashing the struct as raw bytes would read its padding.
struct GlyphOutlineKeyHasher {
	static uint32_t hash(const GlyphOutlineKey &in_key) {
		return hash_murmur3_one_64(in_key.font_id, hash_murmur3_one_32(in_key.glyph_index));
	}
};

// Turns the contours a font returns for one glyph into an outline.
// in_font_contours holds "points" (x, y and a curve tag in z), "contours" (the index of the
// last point of each contour) and "orientation" (true when the font winds outer loops
// counter-clockwise). On malformed input an error is printed and the outline comes back empty.
[[nodiscard]] GlyphOutline build_glyph_outline(const Dictionary &in_font_contours, real_t in_curve_step, real_t in_pixel_size);

// Where one glyph, or one repeat of a repeated glyph, sits in the text.
struct GlyphPlacement {
	// Null for the box drawn in place of a glyph the font does not have.
	const GlyphOutline *outline = nullptr;
	// The position of the glyph's origin on its line.
	Vector2 pen;
	// The glyph's own offset from that origin.
	Vector2 shift;
	// The size of the box, used when there is no outline.
	Size2 box_size;
};

// Every glyph of a text, with the numbers the mesh arrays are sized and mapped by.
// The placements point into the outline cache, so a layout is only good until the cache changes.
struct TextLayout {
	bool has_depth = false;
	LocalVector<GlyphPlacement> glyphs;
	// The box around all outlines. It maps the texture over the whole text.
	Vector2 min_corner = Vector2(Math::INF, Math::INF);
	Vector2 max_corner = Vector2(-Math::INF, -Math::INF);
	// What the mesh arrays will hold, counted while placing so they are allocated once.
	int vertex_count = 0;
	int index_count = 0;

	explicit TextLayout(bool in_has_depth) :
			has_depth(in_has_depth) {}

	void add_outline(const GlyphOutline &in_outline, const Vector2 &in_pen, const Vector2 &in_shift);
	// A box does not widen min_corner and max_corner, so it never changes the texture mapping.
	void add_box(const Size2 &in_box_size, const Vector2 &in_pen);
};
