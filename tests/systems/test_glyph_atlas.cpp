/**************************************************************************/
/*  test_glyph_atlas.cpp                                                  */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_glyph_atlas)

#include "systems/text/glyph_atlas.h"
#include "tests/test_tools.h"

namespace TestGlyphAtlas {

TEST_CASE("[GlyphAtlas] A glyph of the same height joins the shelf") {
	GlyphAtlasPage page(64, 64);
	GlyphSlot first = page.reserve(3, 10, 10);
	GlyphSlot second = page.reserve(3, 12, 10);

	CHECK(first.page == 3);
	CHECK(first.x == 0);
	CHECK(first.y == 0);
	CHECK(second.page == 3);
	CHECK(second.x == 10);
	CHECK(second.y == 0);
}

TEST_CASE("[GlyphAtlas] A glyph of another height opens a new shelf below") {
	GlyphAtlasPage page(64, 64);
	page.reserve(0, 10, 10);
	GlyphSlot taller = page.reserve(0, 10, 20);
	GlyphSlot shorter_than_first = page.reserve(0, 10, 5);

	CHECK(taller.x == 0);
	CHECK(taller.y == 10);
	// The first shelf is 10 tall and 5 fits in it, so no third shelf is needed.
	CHECK(shorter_than_first.y == 0);
	CHECK(shorter_than_first.x == 10);
}

TEST_CASE("[GlyphAtlas] A shorter glyph joins a taller shelf that has room") {
	GlyphAtlasPage page(64, 64);
	page.reserve(0, 4, 30);

	GlyphSlot slot = page.reserve(0, 4, 12);

	CHECK(slot.y == 0);
	CHECK(slot.x == 4);
}

TEST_CASE("[GlyphAtlas] A glyph takes the shelf that wastes the least height") {
	GlyphAtlasPage page(64, 64);
	page.reserve(0, 4, 12);
	page.reserve(0, 4, 30);

	GlyphSlot slot = page.reserve(0, 4, 10);

	CHECK(slot.y == 0);
	CHECK(slot.x == 8 - 4);
}

TEST_CASE("[GlyphAtlas] An exact height match wins over an earlier loose fit") {
	GlyphAtlasPage page(32, 64);
	page.reserve(0, 28, 20);
	page.reserve(0, 10, 10);

	GlyphSlot slot = page.reserve(0, 4, 10);

	CHECK(slot.y == 20);
	CHECK(slot.x == 10);
}

TEST_CASE("[GlyphAtlas] A full shelf pushes the glyph to a new shelf") {
	GlyphAtlasPage page(32, 64);
	page.reserve(0, 16, 10);
	page.reserve(0, 16, 10);
	GlyphSlot third = page.reserve(0, 16, 10);

	CHECK(third.x == 0);
	CHECK(third.y == 10);
}

TEST_CASE("[GlyphAtlas] A glyph that cannot fit is not found") {
	GlyphAtlasPage page(64, 32);

	CHECK_FALSE(page.reserve(0, 65, 10).is_found());
	CHECK_FALSE(page.reserve(0, 10, 33).is_found());
	CHECK(page.reserve(0, 64, 32).is_found());
	CHECK_FALSE(page.reserve(0, 1, 1).is_found());
}

TEST_CASE("[GlyphAtlas] Shelves are saved and restored as groups of four numbers") {
	GlyphAtlasPage page(64, 64);
	page.reserve(0, 10, 10);
	page.reserve(0, 10, 20);

	PackedInt32Array saved = page.get_shelf_offsets();
	REQUIRE(saved.size() == 8);
	CHECK(saved[0] == 10);
	CHECK(saved[1] == 0);
	CHECK(saved[2] == 54);
	CHECK(saved[3] == 10);
	CHECK(saved[4] == 10);
	CHECK(saved[5] == 10);
	CHECK(saved[6] == 54);
	CHECK(saved[7] == 20);

	GlyphAtlasPage restored(64, 64);
	restored.set_shelf_offsets(saved);
	GlyphSlot next = restored.reserve(0, 10, 20);
	CHECK(next.x == 10);
	CHECK(next.y == 10);
}

TEST_CASE("[GlyphAtlas] A saved list that stops mid group drops the partial shelf") {
	GlyphAtlasPage page(64, 64);
	PackedInt32Array partial;
	partial.push_back(0);
	partial.push_back(0);
	partial.push_back(64);
	partial.push_back(10);
	partial.push_back(7);
	partial.push_back(7);

	page.set_shelf_offsets(partial);

	CHECK(page.get_shelf_offsets().size() == 4);
}

static GlyphAtlasPage first_page_for(const GlyphSlotRequest &in_request) {
	Vector<GlyphAtlasPage> pages;
	REQUIRE(reserve_glyph_slot(pages, in_request).is_found());
	REQUIRE(pages.size() == 1);
	return pages[0];
}

static GlyphSlotRequest small_glyph_for_font(int32_t in_pixel_size) {
	GlyphSlotRequest request;
	request.font_size_x = in_pixel_size * 64;
	request.glyph_width = 20;
	request.glyph_height = 20;
	return request;
}

TEST_CASE("[GlyphAtlas] A page for a small font is 256 wide") {
	GlyphAtlasPage page = first_page_for(small_glyph_for_font(16));

	CHECK(page.width == 256);
	CHECK(page.height == 256);
}

TEST_CASE("[GlyphAtlas] A page grows with the font and stops at 1024") {
	CHECK(first_page_for(small_glyph_for_font(2000)).width == 1024);
	CHECK(first_page_for(small_glyph_for_font(5000)).width == 1024);
}

TEST_CASE("[GlyphAtlas] A distance field page may grow to 2048") {
	GlyphSlotRequest request = small_glyph_for_font(40000);
	request.format = Image::FORMAT_RGBA8;
	request.is_msdf = true;

	CHECK(first_page_for(request).width == 2048);
}

TEST_CASE("[GlyphAtlas] A page is never smaller than its glyph") {
	GlyphSlotRequest wide = small_glyph_for_font(16);
	wide.glyph_width = 300;
	CHECK(first_page_for(wide).width == 512);

	GlyphSlotRequest tall = small_glyph_for_font(16);
	tall.glyph_height = 600;
	CHECK(first_page_for(tall).width == 1024);
}

TEST_CASE("[GlyphAtlas] Glyphs of the same format share a page and other formats get their own") {
	Vector<GlyphAtlasPage> pages;
	GlyphSlotRequest gray;
	gray.font_size_x = 16 * 64;
	gray.glyph_width = 20;
	gray.glyph_height = 20;

	GlyphSlot first = reserve_glyph_slot(pages, gray);
	GlyphSlot second = reserve_glyph_slot(pages, gray);
	GlyphSlotRequest colour = gray;
	colour.format = Image::FORMAT_RGBA8;
	GlyphSlot third = reserve_glyph_slot(pages, colour);

	CHECK(first.page == 0);
	CHECK(second.page == 0);
	CHECK(second.x == 20);
	CHECK(third.page == 1);
	CHECK(pages.size() == 2);
}

TEST_CASE("[GlyphAtlas] A full page makes the next glyph open a second page") {
	Vector<GlyphAtlasPage> pages;
	GlyphSlotRequest request;
	request.font_size_x = 16 * 64;
	request.glyph_width = 256;
	request.glyph_height = 256;

	CHECK(reserve_glyph_slot(pages, request).page == 0);
	CHECK(reserve_glyph_slot(pages, request).page == 1);
	CHECK(pages.size() == 2);
}

TEST_CASE("[GlyphAtlas] A new page starts white") {
	GlyphSlotRequest request = small_glyph_for_font(16);
	GlyphAtlasPage grey_page = first_page_for(request);
	request.format = Image::FORMAT_RGBA8;
	GlyphAtlasPage colour_page = first_page_for(request);

	PackedByteArray gray = grey_page.image->get_data();
	CHECK(gray[0] == 255);
	CHECK(gray[1] == 0);
	CHECK(gray[gray.size() - 2] == 255);
	CHECK(gray[gray.size() - 1] == 0);

	PackedByteArray colour = colour_page.image->get_data();
	CHECK(colour[0] == 255);
	CHECK(colour[1] == 255);
	CHECK(colour[2] == 255);
	CHECK(colour[3] == 0);
}

TEST_CASE("[GlyphAtlas] A distance field page starts black and clear") {
	GlyphSlotRequest request = small_glyph_for_font(16);
	request.format = Image::FORMAT_RGBA8;
	request.is_msdf = true;

	PackedByteArray distance_field = first_page_for(request).image->get_data();

	CHECK(distance_field[0] == 0);
	CHECK(distance_field[1] == 0);
	CHECK(distance_field[2] == 0);
	CHECK(distance_field[3] == 0);
}

TEST_CASE("[GlyphAtlas] A format without a blank fill gets no page") {
	Vector<GlyphAtlasPage> pages;
	GlyphSlotRequest request;
	request.font_size_x = 16 * 64;
	request.glyph_width = 4;
	request.glyph_height = 4;
	request.format = Image::FORMAT_L8;

	ErrorDetector detector;
	GlyphSlot slot = reserve_glyph_slot(pages, request);

	CHECK(detector.has_error);
	CHECK_FALSE(slot.is_found());
	CHECK(pages.is_empty());
}

TEST_CASE("[Stage][GlyphAtlas] Upload makes the texture once and then waits for new glyphs") {
	Vector<GlyphAtlasPage> pages;
	GlyphSlotRequest request;
	request.font_size_x = 16 * 64;
	request.glyph_width = 4;
	request.glyph_height = 4;
	reserve_glyph_slot(pages, request);
	GlyphAtlasPage &page = pages.write[0];
	REQUIRE(page.dirty);
	REQUIRE(page.texture.is_null());

	page.upload_if_dirty(false, false);
	CHECK_FALSE(page.dirty);
	REQUIRE(page.texture.is_valid());
	Ref<ImageTexture> first_texture = page.texture;

	page.dirty = true;
	page.upload_if_dirty(false, false);
	CHECK_FALSE(page.dirty);
	CHECK(page.texture == first_texture);
}

TEST_CASE("[Stage][GlyphAtlas] Mipmaps are built on a copy so the page image stays writable") {
	GlyphAtlasPage page(64, 64);
	page.image = Image::create_empty(64, 64, false, Image::FORMAT_RGBA8);

	page.upload_if_dirty(true, false);

	REQUIRE(page.texture.is_valid());
	CHECK_FALSE(page.image->has_mipmaps());
}

TEST_CASE("[Stage][GlyphAtlas] An adopted image sets the page size and is ready to draw") {
	GlyphAtlasPage page;
	Ref<Image> drawn = Image::create_empty(128, 32, false, Image::FORMAT_RGBA8);

	page.adopt_image(drawn, false);

	CHECK(page.width == 128);
	CHECK(page.height == 32);
	CHECK(page.image == drawn);
	CHECK_FALSE(page.dirty);
	CHECK(page.texture.is_valid());
}

} // namespace TestGlyphAtlas
