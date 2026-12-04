/**************************************************************************/
/*  glyph_atlas.h                                                         */

#pragma once

#include "core/containers/vector.h"
#include "core/io/image.h"
#include "core/variant/variant.h"
#include "scene/resources/image_texture.h"

// Where a glyph bitmap landed. A page of -1 means nothing fit.
struct GlyphSlot {
	int32_t page = -1;
	int32_t x = 0;
	int32_t y = 0;

	bool is_found() const { return page != -1; }
};

// One texture of a font's glyph atlas. Glyphs are packed into horizontal
// shelves. A shelf is as tall as the first glyph placed on it and fills left to right.
class GlyphAtlasPage {
public:
	int32_t width = 1024;
	int32_t height = 1024;

	Ref<Image> image;
	Ref<ImageTexture> texture;
	bool dirty = true;

	GlyphAtlasPage() {}
	GlyphAtlasPage(int32_t in_width, int32_t in_height) :
			width(in_width), height(in_height) {}

	// Places a glyph on the shelf that wastes the least height, or on a new shelf.
	// The page index is only echoed into the returned slot.
	GlyphSlot reserve(int32_t in_page_index, int32_t in_glyph_width, int32_t in_glyph_height);

	// Sends the image to the GPU texture when glyphs were added since the last call.
	// Colour glyphs from SVG need their transparent border colors fixed first.
	void upload_if_dirty(bool in_with_mipmaps, bool in_fix_alpha_edges);

	// Uses an image that was drawn elsewhere, for example by an importer. The page keeps
	// its shelves, so call set_shelf_offsets as well if more glyphs may be added.
	void adopt_image(const Ref<Image> &in_image, bool in_with_mipmaps);

	// The shelves as flat groups of four numbers: left, top, free width and height.
	// This is the form a saved font cache uses.
	void set_shelf_offsets(const PackedInt32Array &in_offsets);
	PackedInt32Array get_shelf_offsets() const;

private:
	struct Shelf {
		int32_t left = 0; // Next free column.
		int32_t top = 0;
		int32_t free_width = 0;
		int32_t shelf_height = 0;

		GlyphSlot take(int32_t in_page_index, int32_t in_glyph_width) {
			GlyphSlot slot;
			slot.page = in_page_index;
			slot.x = left;
			slot.y = top;
			left += in_glyph_width;
			free_width -= in_glyph_width;
			return slot;
		}
	};

	Vector<Shelf> shelves;
};

// What a new glyph bitmap needs from an atlas.
struct GlyphSlotRequest {
	int32_t font_size_x = 0; // Font size in 26.6 fixed point. Larger fonts get larger pages.
	int32_t glyph_width = 0;
	int32_t glyph_height = 0;
	Image::Format format = Image::FORMAT_LA8; // LA8 for gray glyphs, RGBA8 for colour and distance fields.
	bool is_msdf = false;
};

// Finds room for a glyph in the existing pages of the same format, and adds a page when none has room.
// Returns an unfound slot if a page of this format cannot be made.
GlyphSlot reserve_glyph_slot(Vector<GlyphAtlasPage> &in_pages, const GlyphSlotRequest &in_request);
