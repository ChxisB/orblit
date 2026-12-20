/**************************************************************************/
/*  test_ground_palette.h                                                 */

#pragma once

#include "../ground_palette.h"
#include "../ground_slot.h"
#include "../ground_spatial.h"

#include "scene/resources/image_texture.h"
#include "tests/signal_watcher.h"
#include "tests/test_macros.h"

namespace TestGroundPalette {

static Ref<ImageTexture> make_texture(int in_size_arg, const Color &in_color) {
	const Ref<Image> image = Image::create_empty(in_size_arg, in_size_arg, false, Image::FORMAT_RGBA8);
	image->fill(in_color);
	return ImageTexture::create_from_image(image);
}

static Ref<GroundSlot> make_slot(const Ref<Texture2D> &in_albedo, const Ref<Texture2D> &in_normal = Ref<Texture2D>()) {
	Ref<GroundSlot> slot;
	slot.instantiate();
	slot->set_albedo(in_albedo);
	slot->set_normal(in_normal);
	return slot;
}

static Ref<GroundPalette> make_palette(const Vector<Ref<GroundSlot>> &in_slots) {
	TypedArray<GroundSlot> slots;
	for (const Ref<GroundSlot> &slot : in_slots) {
		slots.push_back(slot);
	}
	Ref<GroundPalette> palette;
	palette.instantiate();
	palette->set_slots(slots);
	return palette;
}

static Array emitted(int in_count) {
	Array entries;
	for (int i = 0; i < in_count; i++) {
		entries.push_back(Array());
	}
	return entries;
}

static void check_color(const Color &in_actual, const Color &in_expected) {
	CHECK(in_actual.r == doctest::Approx(in_expected.r).epsilon(0.01));
	CHECK(in_actual.g == doctest::Approx(in_expected.g).epsilon(0.01));
	CHECK(in_actual.b == doctest::Approx(in_expected.b).epsilon(0.01));
	CHECK(in_actual.a == doctest::Approx(in_expected.a).epsilon(0.01));
}

TEST_CASE("[Ground][Palette] A repeat length must be above zero") {
	Ref<GroundSlot> slot;
	slot.instantiate();
	CHECK(slot->get_repeat_length() == GroundSlot::DEFAULT_REPEAT_LENGTH);
	MUTE_ERROR_PRINTING;
	slot->set_repeat_length(0.0f);
	slot->set_repeat_length(-2.0f);
	slot->set_repeat_length(Math::NaN);
	UNMUTE_ERROR_PRINTING;
	CHECK(slot->get_repeat_length() == GroundSlot::DEFAULT_REPEAT_LENGTH);
	slot->set_repeat_length(4.0f);
	CHECK(slot->get_repeat_length() == 4.0f);
}

TEST_CASE("[Ground][Palette] A palette holds at most 32 slots") {
	Vector<Ref<GroundSlot>> slots;
	for (int i = 0; i < GroundPalette::MAX_SLOTS; i++) {
		slots.push_back(make_slot(Ref<Texture2D>()));
	}
	Ref<GroundPalette> palette = make_palette(slots);
	CHECK(palette->get_slot_count() == GroundPalette::MAX_SLOTS);

	slots.push_back(make_slot(Ref<Texture2D>()));
	TypedArray<GroundSlot> too_many;
	for (const Ref<GroundSlot> &slot : slots) {
		too_many.push_back(slot);
	}
	MUTE_ERROR_PRINTING;
	palette->set_slots(too_many);
	UNMUTE_ERROR_PRINTING;
	CHECK(palette->get_slot_count() == GroundPalette::MAX_SLOTS);
}

TEST_CASE("[Ground][Palette] The rule values are checked") {
	Ref<GroundPalette> palette;
	palette.instantiate();
	MUTE_ERROR_PRINTING;
	palette->set_auto_base(GroundPalette::MAX_SLOTS);
	palette->set_auto_overlay(-1);
	palette->set_auto_slope(91.0f);
	palette->set_blend_depth(0.0f);
	palette->set_blend_depth(1.5f);
	UNMUTE_ERROR_PRINTING;
	CHECK(palette->get_auto_base() == 0);
	CHECK(palette->get_auto_overlay() == 1);
	CHECK(palette->get_auto_slope() == 35.0f);
	CHECK(palette->get_blend_depth() == doctest::Approx(0.2f));
	palette->set_auto_slope(90.0f);
	palette->set_blend_depth(1.0f);
	CHECK(palette->get_auto_slope() == 90.0f);
	CHECK(palette->get_blend_depth() == 1.0f);
}

TEST_CASE("[Ground][Palette] A change to a slot reaches the palette until the slot is dropped") {
	const Ref<GroundSlot> slot = make_slot(Ref<Texture2D>());
	Ref<GroundPalette> palette = make_palette({ slot });
	SIGNAL_WATCH(palette.ptr(), "changed");

	slot->set_repeat_length(5.0f);
	SIGNAL_CHECK("changed", emitted(1));
	slot->set_albedo(make_texture(4, Color(1, 0, 0, 1)));
	SIGNAL_CHECK("changed", emitted(1));

	palette->set_slots(TypedArray<GroundSlot>());
	SIGNAL_CHECK("changed", emitted(1));
	slot->set_repeat_length(6.0f);
	SIGNAL_CHECK_FALSE("changed");
	SIGNAL_UNWATCH(palette.ptr(), "changed");
}

TEST_CASE("[Ground][Palette] Albedo images take the size of the first texture and keep their alpha") {
	const Ref<GroundPalette> palette = make_palette({
			make_slot(make_texture(8, Color(1, 0, 0, 0.25f))),
			Ref<GroundSlot>(),
			make_slot(make_texture(4, Color(0, 1, 0, 1))),
	});
	const Vector<Ref<Image>> images = palette->make_images(GroundPalette::KIND_ALBEDO);
	REQUIRE(images.size() == 3);
	for (const Ref<Image> &image : images) {
		CHECK(image->get_width() == 8);
		CHECK(image->get_height() == 8);
		CHECK(image->get_format() == Image::FORMAT_RGBA8);
		CHECK(image->has_mipmaps());
	}
	check_color(images[0]->get_pixel(3, 3), Color(1, 0, 0, 0.25f));
	check_color(images[1]->get_pixel(3, 3), Color(0.5f, 0.5f, 0.5f, 0.5f));
	check_color(images[2]->get_pixel(3, 3), Color(0, 1, 0, 1));
}

TEST_CASE("[Ground][Palette] A slot with only an albedo still gets a flat normal layer") {
	const Ref<GroundPalette> palette = make_palette({ make_slot(make_texture(8, Color(1, 1, 1, 1))) });
	const Vector<Ref<Image>> normals = palette->make_images(GroundPalette::KIND_NORMAL);
	REQUIRE(normals.size() == 1);
	CHECK(normals[0]->get_width() == 8);
	check_color(normals[0]->get_pixel(2, 2), Color(0.5f, 0.5f, 1.0f, 1.0f));
}

TEST_CASE("[Ground][Palette] A palette with no textures makes no images") {
	const Ref<GroundPalette> palette = make_palette({ make_slot(Ref<Texture2D>()), Ref<GroundSlot>() });
	CHECK(palette->make_images(GroundPalette::KIND_ALBEDO).is_empty());
	CHECK(palette->make_images(GroundPalette::KIND_NORMAL).is_empty());
}

TEST_CASE("[Ground][Palette] Repeat lengths are 32 values and empty slots take the default") {
	const Ref<GroundSlot> slot = make_slot(Ref<Texture2D>());
	slot->set_repeat_length(2.5f);
	const Ref<GroundPalette> palette = make_palette({ Ref<GroundSlot>(), slot });
	const Vector<float> lengths = palette->get_repeat_lengths();
	REQUIRE(lengths.size() == GroundPalette::MAX_SLOTS);
	CHECK(lengths[0] == GroundSlot::DEFAULT_REPEAT_LENGTH);
	CHECK(lengths[1] == 2.5f);
	CHECK(lengths[31] == GroundSlot::DEFAULT_REPEAT_LENGTH);
}

TEST_CASE("[Ground][Palette] A ground keeps the palette it is given") {
	Ground3D *ground = heap_new(Ground3D);
	const Ref<GroundPalette> palette = make_palette({ make_slot(make_texture(8, Color(1, 1, 1, 1))) });
	ground->set_palette(palette);
	CHECK(ground->get_palette() == palette);
	palette->set_blend_depth(0.5f);
	ground->set_palette(Ref<GroundPalette>());
	CHECK(ground->get_palette().is_null());
	heap_delete(ground);
}

} // namespace TestGroundPalette
