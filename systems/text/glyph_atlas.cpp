/**************************************************************************/
/*  glyph_atlas.cpp                                                       */

#include "glyph_atlas.h"

#include "core/error/error_macros.h"
#include "core/math/math_funcs.h"

GlyphSlot GlyphAtlasPage::reserve(int32_t in_page_index, int32_t in_glyph_width, int32_t in_glyph_height) {
	int32_t used_height = 0;
	int32_t best_shelf = -1;
	int32_t least_waste = INT32_MAX;

	for (int32_t i = 0; i < shelves.size(); i++) {
		Shelf &shelf = shelves.write[i];
		used_height += shelf.shelf_height;
		if (in_glyph_width > shelf.free_width || in_glyph_height > shelf.shelf_height) {
			continue;
		}
		if (in_glyph_height == shelf.shelf_height) {
			return shelf.take(in_page_index, in_glyph_width);
		}
		int32_t waste = (shelf.shelf_height - in_glyph_height) * in_glyph_width;
		if (waste < least_waste) {
			least_waste = waste;
			best_shelf = i;
		}
	}
	if (best_shelf != -1) {
		return shelves.write[best_shelf].take(in_page_index, in_glyph_width);
	}

	bool fits_under_last_shelf = in_glyph_height <= height - used_height && in_glyph_width <= width;
	if (!fits_under_last_shelf) {
		return GlyphSlot();
	}
	Shelf new_shelf;
	new_shelf.top = used_height;
	new_shelf.free_width = width;
	new_shelf.shelf_height = in_glyph_height;
	shelves.push_back(new_shelf);
	return shelves.write[shelves.size() - 1].take(in_page_index, in_glyph_width);
}

void GlyphAtlasPage::upload_if_dirty(bool in_with_mipmaps, bool in_fix_alpha_edges) {
	if (!dirty) {
		return;
	}
	Ref<Image> source = image;
	if (in_fix_alpha_edges) {
		source->fix_alpha_edges();
	}
	if (in_with_mipmaps && !source->has_mipmaps()) {
		// The page keeps its mipmap-free image so later glyphs can still be written to it.
		source = image->duplicate();
		source->generate_mipmaps();
	}
	if (texture.is_null()) {
		texture = ImageTexture::create_from_image(source);
	} else {
		texture->update(source);
	}
	dirty = false;
}

void GlyphAtlasPage::adopt_image(const Ref<Image> &in_image, bool in_with_mipmaps) {
	image = in_image;
	width = in_image->get_width();
	height = in_image->get_height();

	Ref<Image> source = in_image;
	if (in_with_mipmaps && !source->has_mipmaps()) {
		source = in_image->duplicate();
		source->generate_mipmaps();
	}
	texture = ImageTexture::create_from_image(source);
	dirty = false;
}

void GlyphAtlasPage::set_shelf_offsets(const PackedInt32Array &in_offsets) {
	shelves.clear();
	for (int32_t i = 0; i + 3 < in_offsets.size(); i += 4) {
		Shelf shelf;
		shelf.left = in_offsets[i];
		shelf.top = in_offsets[i + 1];
		shelf.free_width = in_offsets[i + 2];
		shelf.shelf_height = in_offsets[i + 3];
		shelves.push_back(shelf);
	}
}

PackedInt32Array GlyphAtlasPage::get_shelf_offsets() const {
	PackedInt32Array offsets;
	offsets.resize(shelves.size() * 4);
	int32_t *out = offsets.ptrw();
	for (int32_t i = 0; i < shelves.size(); i++) {
		out[i * 4] = shelves[i].left;
		out[i * 4 + 1] = shelves[i].top;
		out[i * 4 + 2] = shelves[i].free_width;
		out[i * 4 + 3] = shelves[i].shelf_height;
	}
	return offsets;
}

// Zeroes an empty page. Gray and colour pages start white so that scaling a glyph
// with filtering does not pull dark pixels in from the border. Distance field pages
// start black, because black means "far outside" there.
static bool fill_blank_page(const Ref<Image> &in_image, int32_t in_edge, int32_t in_bytes_per_pixel, bool in_is_msdf) {
	RETURN_VALUE_IF(in_edge * in_edge * in_bytes_per_pixel > in_image->get_data_size(), false);
	uint8_t *pixels = in_image->ptrw();
	const int32_t byte_count = in_edge * in_edge * in_bytes_per_pixel;
	if (in_bytes_per_pixel == 2) {
		for (int32_t i = 0; i < byte_count; i += 2) {
			pixels[i] = 255;
			pixels[i + 1] = 0;
		}
		return true;
	}
	if (in_bytes_per_pixel == 4) {
		const uint8_t colour = in_is_msdf ? 0 : 255;
		for (int32_t i = 0; i < byte_count; i += 4) {
			pixels[i] = colour;
			pixels[i + 1] = colour;
			pixels[i + 2] = colour;
			pixels[i + 3] = 0;
		}
		return true;
	}
	RETURN_VALUE_AFTER_ERROR(false);
}

// A new page is a power of two, a little larger for large fonts, and at least as large as the glyph.
static int32_t pick_page_edge(const GlyphSlotRequest &in_request) {
	const int32_t cap = in_request.is_msdf ? 2048 : 1024;
	int32_t edge = Math::next_power_of_2((uint32_t)MAX(in_request.font_size_x * 0.125, 256));
	edge = MIN(edge, cap);
	if (in_request.glyph_width > edge) {
		edge = Math::next_power_of_2((uint32_t)in_request.glyph_width);
	}
	if (in_request.glyph_height > edge) {
		edge = Math::next_power_of_2((uint32_t)in_request.glyph_height);
	}
	return edge;
}

GlyphSlot reserve_glyph_slot(Vector<GlyphAtlasPage> &in_pages, const GlyphSlotRequest &in_request) {
	for (int32_t i = 0; i < in_pages.size(); i++) {
		const GlyphAtlasPage &page = in_pages[i];
		if (page.image.is_null() || page.image->get_format() != in_request.format) {
			continue;
		}
		if (in_request.glyph_width > page.width || in_request.glyph_height > page.height) {
			continue;
		}
		GlyphSlot slot = in_pages.write[i].reserve(i, in_request.glyph_width, in_request.glyph_height);
		if (slot.is_found()) {
			return slot;
		}
	}

	const int32_t edge = pick_page_edge(in_request);
	GlyphAtlasPage page(edge, edge);
	page.image = Image::create_empty(edge, edge, false, in_request.format);
	if (!fill_blank_page(page.image, edge, Image::get_format_pixel_size(in_request.format), in_request.is_msdf)) {
		return GlyphSlot();
	}
	in_pages.push_back(page);
	const int32_t last = in_pages.size() - 1;
	return in_pages.write[last].reserve(last, in_request.glyph_width, in_request.glyph_height);
}
