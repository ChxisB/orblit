/**************************************************************************/
/*  test_image_layout.cpp                                                 */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_image_layout)

#include "core/io/image.h"

namespace TestImageLayout {

// Gives every pixel a distinct red and green value, so a moved pixel is easy to spot.
Ref<Image> make_numbered_rgba8(int in_width, int in_height) {
	Ref<Image> image = Image::create_empty(in_width, in_height, false, Image::FORMAT_RGBA8);
	for (int y = 0; y < in_height; y++) {
		for (int x = 0; x < in_width; x++) {
			image->set_pixel(x, y, Color::from_rgba8(x * 10 + 1, y * 10 + 2, 3, 255));
		}
	}
	return image;
}

Ref<Image> make_solid(int in_width, int in_height, Image::Format in_format, bool in_mipmaps, const Color &in_color) {
	Ref<Image> image = Image::create_empty(in_width, in_height, in_mipmaps, in_format);
	image->fill(in_color);
	return image;
}

uint8_t byte_at(const Ref<Image> &in_image, int in_x, int in_y, int in_channel) {
	return in_image->get_data()[(in_y * in_image->get_width() + in_x) * 4 + in_channel];
}

TEST_CASE("[Image] Data sizes of uncompressed and block formats") {
	CHECK(Image::get_image_data_size(10, 6, Image::FORMAT_L8) == 60);
	CHECK(Image::get_image_data_size(10, 6, Image::FORMAT_RGBA8) == 240);
	CHECK(Image::get_image_data_size(10, 6, Image::FORMAT_RGB565) == 120);
	CHECK(Image::get_image_data_size(10, 6, Image::FORMAT_RGBAF) == 960);
	CHECK(Image::get_image_data_size(10, 6, Image::FORMAT_RGBAH) == 480);
	CHECK(Image::get_image_data_size(10, 6, Image::FORMAT_RGBE9995) == 240);
	CHECK(Image::get_image_data_size(10, 6, Image::FORMAT_R16) == 120);

	// Block formats round each edge up to whole blocks.
	CHECK(Image::get_image_data_size(10, 6, Image::FORMAT_DXT1) == 3 * 2 * 8);
	CHECK(Image::get_image_data_size(10, 6, Image::FORMAT_DXT5) == 3 * 2 * 16);
	CHECK(Image::get_image_data_size(10, 6, Image::FORMAT_ASTC_8x8) == 2 * 1 * 16);
	CHECK(Image::get_image_data_size(10, 6, Image::FORMAT_ASTC_6x6) == 2 * 1 * 16);
}

TEST_CASE("[Image] Every format has a name and a pixel size") {
	for (int format = 0; format < Image::FORMAT_MAX; format++) {
		const Image::Format value = Image::Format(format);
		CHECK_FALSE(Image::get_format_name(value).is_empty());
		CHECK(Image::get_format_pixel_size(value) > 0);
		CHECK(Image::get_format_block_size(value) >= 1);
		CHECK(Image::is_format_compressed(value) == (Image::get_format_block_size(value) > 1));
	}
}

TEST_CASE("[Image] Mipmap chain layout") {
	CHECK(Image::get_image_required_mipmaps(64, 32, Image::FORMAT_RGBA8) == 6);
	CHECK(Image::get_image_required_mipmaps(1, 1, Image::FORMAT_RGBA8) == 0);
	CHECK(Image::get_image_required_mipmaps(5, 3, Image::FORMAT_L8) == 2);

	// 4x4 then 2x2 then 1x1 at four bytes a pixel.
	CHECK(Image::get_image_data_size(4, 4, Image::FORMAT_RGBA8, true) == 64 + 16 + 4);
	CHECK(Image::get_image_mipmap_offset(4, 4, Image::FORMAT_RGBA8, 0) == 0);
	CHECK(Image::get_image_mipmap_offset(4, 4, Image::FORMAT_RGBA8, 1) == 64);
	CHECK(Image::get_image_mipmap_offset(4, 4, Image::FORMAT_RGBA8, 2) == 80);

	int level_width = 0;
	int level_height = 0;
	CHECK(Image::get_image_mipmap_offset_and_dimensions(4, 4, Image::FORMAT_RGBA8, 2, level_width, level_height) == 80);
	CHECK(level_width == 1);
	CHECK(level_height == 1);

	Ref<Image> image = make_solid(16, 8, Image::FORMAT_RGBA8, true, Color(1, 0, 0, 1));
	CHECK(image->has_mipmaps());
	CHECK(image->get_mipmap_count() == 4);
	CHECK(image->get_data_size() == Image::get_image_data_size(16, 8, Image::FORMAT_RGBA8, true));

	int64_t offset = 0;
	int64_t size = 0;
	image->get_mipmap_offset_size_and_dimensions(2, offset, size, level_width, level_height);
	CHECK(level_width == 4);
	CHECK(level_height == 2);
	CHECK(size == 4 * 2 * 4);
	CHECK(offset == 16 * 8 * 4 + 8 * 4 * 4);
}

TEST_CASE("[Image] Mipmap levels of a solid colour keep the colour") {
	Ref<Image> image = make_solid(8, 8, Image::FORMAT_RGBA8, false, Color::from_rgba8(200, 100, 50, 255));
	CHECK(image->generate_mipmaps() == OK);
	CHECK(image->has_mipmaps());
	CHECK(image->get_mipmap_count() == 3);
	CHECK(image->get_data_size() == Image::get_image_data_size(8, 8, Image::FORMAT_RGBA8, true));

	for (int level = 0; level <= image->get_mipmap_count(); level++) {
		Ref<Image> level_image = image->get_image_from_mipmap(level);
		REQUIRE(level_image.is_valid());
		CHECK(level_image->get_width() == MAX(1, 8 >> level));
		CHECK(byte_at(level_image, 0, 0, 0) == 200);
		CHECK(byte_at(level_image, 0, 0, 1) == 100);
		CHECK(byte_at(level_image, 0, 0, 2) == 50);
	}

	image->clear_mipmaps();
	CHECK_FALSE(image->has_mipmaps());
	CHECK(image->get_data_size() == 8 * 8 * 4);
}

TEST_CASE("[Image] A mipmap level past the end is refused") {
	Ref<Image> image = make_solid(4, 4, Image::FORMAT_RGBA8, true, Color(0, 1, 0, 1));
	CHECK(image->get_image_from_mipmap(image->get_mipmap_count()).is_valid());

	MUTE_ERROR_PRINTING
	CHECK(image->get_image_from_mipmap(image->get_mipmap_count() + 1).is_null());
	CHECK(image->get_image_from_mipmap(-1).is_null());
	UNMUTE_ERROR_PRINTING
}

TEST_CASE("[Image] Roughness mipmaps need existing mipmaps") {
	Ref<Image> image = make_solid(4, 4, Image::FORMAT_RGBA8, false, Color(0.5, 0.5, 0.5, 1));
	Ref<Image> normal_map = make_solid(4, 4, Image::FORMAT_RGB8, false, Color(0.5, 0.5, 1, 1));
	CHECK(image->generate_mipmap_roughness(Image::ROUGHNESS_CHANNEL_R, normal_map) == OK);
	CHECK_FALSE(image->has_mipmaps());
}

TEST_CASE("[Image] Rotating and flipping move pixels to the expected places") {
	Ref<Image> source = make_numbered_rgba8(3, 2);

	Ref<Image> clockwise = make_numbered_rgba8(3, 2);
	clockwise->rotate_90(CLOCKWISE);
	REQUIRE(clockwise->get_width() == 2);
	REQUIRE(clockwise->get_height() == 3);
	for (int y = 0; y < clockwise->get_height(); y++) {
		for (int x = 0; x < clockwise->get_width(); x++) {
			// The top left pixel of the source ends up at the top right.
			const int source_x = y;
			const int source_y = source->get_height() - 1 - x;
			CHECK(byte_at(clockwise, x, y, 0) == byte_at(source, source_x, source_y, 0));
			CHECK(byte_at(clockwise, x, y, 1) == byte_at(source, source_x, source_y, 1));
		}
	}

	Ref<Image> flipped_x = make_numbered_rgba8(3, 2);
	flipped_x->flip_x();
	CHECK(byte_at(flipped_x, 0, 0, 0) == byte_at(source, 2, 0, 0));
	CHECK(byte_at(flipped_x, 2, 1, 1) == byte_at(source, 0, 1, 1));

	Ref<Image> flipped_y = make_numbered_rgba8(3, 2);
	flipped_y->flip_y();
	CHECK(byte_at(flipped_y, 0, 0, 1) == byte_at(source, 0, 1, 1));
	CHECK(byte_at(flipped_y, 1, 1, 0) == byte_at(source, 1, 0, 0));
}

TEST_CASE("[Image] Rotations and flips undo each other") {
	const Vector2i sizes[] = { Vector2i(1, 1), Vector2i(4, 4), Vector2i(5, 3), Vector2i(3, 5), Vector2i(7, 7), Vector2i(1, 6) };
	for (const Vector2i &size : sizes) {
		Ref<Image> source = make_numbered_rgba8(size.x, size.y);

		Ref<Image> turned = make_numbered_rgba8(size.x, size.y);
		turned->rotate_90(CLOCKWISE);
		turned->rotate_90(COUNTERCLOCKWISE);
		CHECK(turned->get_data() == source->get_data());

		Ref<Image> four_turns = make_numbered_rgba8(size.x, size.y);
		for (int turn = 0; turn < 4; turn++) {
			four_turns->rotate_90(CLOCKWISE);
		}
		CHECK(four_turns->get_data() == source->get_data());

		Ref<Image> half_turn = make_numbered_rgba8(size.x, size.y);
		half_turn->rotate_180();
		Ref<Image> both_flips = make_numbered_rgba8(size.x, size.y);
		both_flips->flip_x();
		both_flips->flip_y();
		CHECK(half_turn->get_data() == both_flips->get_data());

		half_turn->rotate_180();
		CHECK(half_turn->get_data() == source->get_data());
	}
}

TEST_CASE("[Image] Cropping keeps the overlap and fills new space with zero") {
	Ref<Image> image = make_numbered_rgba8(4, 4);
	Ref<Image> source = make_numbered_rgba8(4, 4);

	image->crop_from_point(1, 2, 2, 2);
	REQUIRE(image->get_width() == 2);
	REQUIRE(image->get_height() == 2);
	CHECK(byte_at(image, 0, 0, 0) == byte_at(source, 1, 2, 0));
	CHECK(byte_at(image, 1, 1, 1) == byte_at(source, 2, 3, 1));

	Ref<Image> grown = make_numbered_rgba8(2, 2);
	grown->crop(3, 3);
	REQUIRE(grown->get_width() == 3);
	REQUIRE(grown->get_height() == 3);
	CHECK(byte_at(grown, 1, 1, 0) == 11);
	CHECK(byte_at(grown, 2, 0, 3) == 0);
	CHECK(byte_at(grown, 0, 2, 0) == 0);
}

TEST_CASE("[Image] Resizing") {
	Ref<Image> nearest = make_numbered_rgba8(2, 2);
	nearest->resize(4, 4, Image::INTERPOLATE_NEAREST);
	REQUIRE(nearest->get_width() == 4);
	CHECK(byte_at(nearest, 0, 0, 0) == 1);
	CHECK(byte_at(nearest, 1, 1, 0) == 1);
	CHECK(byte_at(nearest, 2, 0, 0) == 11);
	CHECK(byte_at(nearest, 3, 3, 1) == 12);

	const Image::Interpolation modes[] = { Image::INTERPOLATE_NEAREST, Image::INTERPOLATE_BILINEAR, Image::INTERPOLATE_CUBIC, Image::INTERPOLATE_LANCZOS, Image::INTERPOLATE_TRILINEAR };
	for (const Image::Interpolation mode : modes) {
		Ref<Image> solid = make_solid(5, 3, Image::FORMAT_RGBA8, false, Color::from_rgba8(90, 120, 150, 255));
		solid->resize(9, 7, mode);
		CHECK(solid->get_width() == 9);
		CHECK(solid->get_height() == 7);
		CHECK(byte_at(solid, 4, 3, 0) == 90);
		CHECK(byte_at(solid, 4, 3, 1) == 120);
		CHECK(byte_at(solid, 4, 3, 2) == 150);
	}

	Ref<Image> power_of_two = make_solid(5, 3, Image::FORMAT_L8, false, Color(1, 1, 1, 1));
	CHECK_FALSE(power_of_two->is_size_po2());
	power_of_two->resize_to_po2();
	CHECK(power_of_two->get_width() == 8);
	CHECK(power_of_two->get_height() == 4);
	CHECK(power_of_two->is_size_po2());

	Ref<Image> square = make_solid(5, 3, Image::FORMAT_L8, false, Color(1, 1, 1, 1));
	square->resize_to_po2(true);
	CHECK(square->get_width() == 8);
	CHECK(square->get_height() == 8);

	Ref<Image> halved = make_solid(8, 6, Image::FORMAT_RGBA8, false, Color::from_rgba8(40, 80, 160, 255));
	halved->shrink_x2();
	CHECK(halved->get_width() == 4);
	CHECK(halved->get_height() == 3);
	CHECK(byte_at(halved, 3, 2, 2) == 160);
}

TEST_CASE("[Image] Converting between uncompressed formats") {
	Ref<Image> rgb = make_solid(3, 2, Image::FORMAT_RGB8, false, Color::from_rgba8(10, 20, 30, 255));
	rgb->convert(Image::FORMAT_RGBA8);
	CHECK(rgb->get_format() == Image::FORMAT_RGBA8);
	CHECK(byte_at(rgb, 2, 1, 0) == 10);
	CHECK(byte_at(rgb, 2, 1, 2) == 30);
	CHECK(byte_at(rgb, 2, 1, 3) == 255);

	rgb->convert(Image::FORMAT_RGB8);
	CHECK(rgb->get_data_size() == 3 * 2 * 3);
	CHECK(rgb->get_data()[3 * 2 + 1] == 20);

	Ref<Image> floats = make_solid(2, 2, Image::FORMAT_RGBAF, false, Color(1, 0.5, 0, 1));
	floats->convert(Image::FORMAT_RGBA8);
	CHECK(byte_at(floats, 1, 1, 0) == 255);
	CHECK(byte_at(floats, 1, 1, 1) == 128);
	CHECK(byte_at(floats, 1, 1, 2) == 0);

	floats->convert(Image::FORMAT_RGBAH);
	floats->convert(Image::FORMAT_RGBA8);
	CHECK(byte_at(floats, 0, 0, 0) == 255);
	CHECK(byte_at(floats, 0, 0, 3) == 255);
}

TEST_CASE("[Image] Pixels survive a round trip through every uncompressed format they fit in") {
	const Image::Format formats[] = {
		Image::FORMAT_RGBA8, Image::FORMAT_RGBAF, Image::FORMAT_RGBAH, Image::FORMAT_RGBA16,
		Image::FORMAT_RGBA4444, Image::FORMAT_RGB565, Image::FORMAT_RGBE9995
	};
	for (const Image::Format format : formats) {
		// Four bits per channel is the coarsest format here, so 1.0 and 0.0 are the only exact values.
		Ref<Image> image = make_solid(2, 2, format, false, Color(1, 0, 1, 1));
		const Color read_back = image->get_pixel(1, 1);
		CHECK_MESSAGE(Math::is_equal_approx(read_back.r, 1.0f, 0.02f), Image::get_format_name(format));
		CHECK_MESSAGE(Math::abs(read_back.g) < 0.02f, Image::get_format_name(format));
		CHECK_MESSAGE(Math::is_equal_approx(read_back.b, 1.0f, 0.02f), Image::get_format_name(format));
	}
}

TEST_CASE("[Image] Blitting and blending rectangles") {
	Ref<Image> source = make_numbered_rgba8(3, 3);

	Ref<Image> target = make_solid(5, 5, Image::FORMAT_RGBA8, false, Color(0, 0, 0, 1));
	target->blit_rect(source, Rect2i(1, 1, 2, 2), Point2i(2, 3));
	CHECK(byte_at(target, 2, 3, 0) == byte_at(source, 1, 1, 0));
	CHECK(byte_at(target, 3, 4, 1) == byte_at(source, 2, 2, 1));
	CHECK(byte_at(target, 1, 3, 0) == 0);

	// A copy that hangs over the corner is clipped, not rejected.
	Ref<Image> clipped = make_solid(5, 5, Image::FORMAT_RGBA8, false, Color(0, 0, 0, 1));
	clipped->blit_rect(source, Rect2i(0, 0, 3, 3), Point2i(-1, -2));
	CHECK(byte_at(clipped, 0, 0, 0) == byte_at(source, 1, 2, 0));
	CHECK(byte_at(clipped, 1, 0, 0) == byte_at(source, 2, 2, 0));
	CHECK(byte_at(clipped, 2, 0, 0) == 0);

	Ref<Image> masked = make_solid(3, 3, Image::FORMAT_RGBA8, false, Color(0, 0, 0, 1));
	Ref<Image> mask = make_solid(3, 3, Image::FORMAT_RGBA8, false, Color(0, 0, 0, 0));
	mask->set_pixel(1, 1, Color(0, 0, 0, 1));
	masked->blit_rect_mask(source, mask, Rect2i(0, 0, 3, 3), Point2i(0, 0));
	CHECK(byte_at(masked, 1, 1, 0) == byte_at(source, 1, 1, 0));
	CHECK(byte_at(masked, 0, 0, 0) == 0);

	Ref<Image> blended = make_solid(2, 2, Image::FORMAT_RGBA8, false, Color(1, 0, 0, 1));
	Ref<Image> opaque = make_solid(2, 2, Image::FORMAT_RGBA8, false, Color(0, 0, 1, 1));
	Ref<Image> clear = make_solid(2, 2, Image::FORMAT_RGBA8, false, Color(0, 1, 0, 0));
	blended->blend_rect(clear, Rect2i(0, 0, 2, 2), Point2i(0, 0));
	CHECK(byte_at(blended, 0, 0, 0) == 255);
	CHECK(byte_at(blended, 0, 0, 1) == 0);
	blended->blend_rect(opaque, Rect2i(0, 0, 1, 1), Point2i(0, 0));
	CHECK(byte_at(blended, 0, 0, 0) == 0);
	CHECK(byte_at(blended, 0, 0, 2) == 255);
	CHECK(byte_at(blended, 1, 1, 0) == 255);
}

TEST_CASE("[Image] Blitting between different formats is refused") {
	Ref<Image> target = make_solid(2, 2, Image::FORMAT_RGBA8, false, Color(0, 0, 0, 1));
	Ref<Image> other = make_solid(2, 2, Image::FORMAT_RGB8, false, Color(1, 1, 1, 1));

	MUTE_ERROR_PRINTING
	target->blit_rect(other, Rect2i(0, 0, 2, 2), Point2i(0, 0));
	UNMUTE_ERROR_PRINTING
	CHECK(byte_at(target, 0, 0, 0) == 0);
}

TEST_CASE("[Image] Filling rectangles and finding the used area") {
	Ref<Image> image = make_solid(6, 6, Image::FORMAT_RGBA8, false, Color(0, 0, 0, 0));
	CHECK(image->get_used_rect() == Rect2i());

	image->fill_rect(Rect2i(2, 1, 3, 2), Color(1, 1, 1, 1));
	CHECK(image->get_used_rect() == Rect2i(2, 1, 3, 2));
	CHECK(byte_at(image, 2, 1, 0) == 255);
	CHECK(byte_at(image, 1, 1, 0) == 0);

	// The part of the rectangle outside the image is ignored.
	image->fill_rect(Rect2i(5, 5, 4, 4), Color(1, 1, 1, 1));
	CHECK(byte_at(image, 5, 5, 3) == 255);

	Ref<Image> region = image->get_region(Rect2i(2, 1, 3, 2));
	CHECK(region->get_width() == 3);
	CHECK(region->get_height() == 2);
	CHECK(byte_at(region, 2, 1, 3) == 255);
}

TEST_CASE("[Image] Detecting alpha") {
	Ref<Image> opaque = make_solid(4, 4, Image::FORMAT_RGBA8, false, Color(1, 0, 0, 1));
	CHECK(opaque->detect_alpha() == Image::ALPHA_NONE);
	CHECK_FALSE(opaque->is_invisible());

	Ref<Image> cut_out = make_solid(4, 4, Image::FORMAT_RGBA8, false, Color(1, 0, 0, 1));
	cut_out->set_pixel(1, 1, Color(1, 0, 0, 0));
	CHECK(cut_out->detect_alpha() == Image::ALPHA_BIT);

	Ref<Image> soft = make_solid(4, 4, Image::FORMAT_RGBA8, false, Color(1, 0, 0, 1));
	soft->set_pixel(2, 2, Color(1, 0, 0, 0.5));
	CHECK(soft->detect_alpha() == Image::ALPHA_BLEND);

	Ref<Image> clear = make_solid(4, 4, Image::FORMAT_RGBA8, false, Color(1, 0, 0, 0));
	CHECK(clear->is_invisible());

	Ref<Image> no_alpha = make_solid(4, 4, Image::FORMAT_RGB8, false, Color(1, 0, 0, 1));
	CHECK(no_alpha->detect_alpha() == Image::ALPHA_NONE);
}

TEST_CASE("[Image] Detecting used channels") {
	CHECK(make_solid(2, 2, Image::FORMAT_L8, false, Color(0.5, 0.5, 0.5, 1))->detect_used_channels() == Image::USED_CHANNELS_L);
	CHECK(make_solid(2, 2, Image::FORMAT_RGBA8, false, Color(0.2, 0.4, 0.6, 1))->detect_used_channels() == Image::USED_CHANNELS_RGB);
	CHECK(make_solid(2, 2, Image::FORMAT_RGBA8, false, Color(0.2, 0.4, 0.6, 0.5))->detect_used_channels() == Image::USED_CHANNELS_RGBA);
}

TEST_CASE("[Image] sRGB conversion of 8 bit images") {
	Ref<Image> ramp = Image::create_empty(256, 1, false, Image::FORMAT_RGB8);
	for (int i = 0; i < 256; i++) {
		ramp->set_pixel(i, 0, Color::from_rgba8(i, i, i));
	}

	Ref<Image> linear = Image::create_from_data(256, 1, false, Image::FORMAT_RGB8, ramp->get_data());
	linear->srgb_to_linear();
	CHECK(linear->get_data()[0] == 0);
	CHECK(linear->get_data()[255 * 3] == 255);
	// 128 / 255 in sRGB is 0.2158 in linear light, which is 55 of 255.
	CHECK(linear->get_data()[128 * 3] == 55);
	for (int i = 1; i < 256; i++) {
		CHECK(linear->get_data()[i * 3] >= linear->get_data()[(i - 1) * 3]);
	}

	Ref<Image> encoded = Image::create_from_data(256, 1, false, Image::FORMAT_RGB8, ramp->get_data());
	encoded->linear_to_srgb();
	CHECK(encoded->get_data()[0] == 0);
	CHECK(encoded->get_data()[255 * 3] == 255);
	for (int i = 1; i < 256; i++) {
		CHECK(encoded->get_data()[i * 3] >= encoded->get_data()[(i - 1) * 3]);
	}
	// Encoding brightens the dark end, so every channel rises or stays put.
	for (int i = 0; i < 256; i++) {
		CHECK(encoded->get_data()[i * 3] >= i);
	}
}

TEST_CASE("[Image] Loading an XPM") {
	static const char *xpm[] = {
		"3 2 2 1",
		"a c #FF0000",
		"b c #0000FF",
		"aab",
		"baa",
	};
	Ref<Image> image = heap_new(Image(xpm));
	REQUIRE(image->get_width() == 3);
	REQUIRE(image->get_height() == 2);
	CHECK(image->get_pixel(0, 0) == Color::from_rgba8(255, 0, 0));
	CHECK(image->get_pixel(1, 0) == Color::from_rgba8(255, 0, 0));
	CHECK(image->get_pixel(2, 0) == Color::from_rgba8(0, 0, 255));
	CHECK(image->get_pixel(0, 1) == Color::from_rgba8(0, 0, 255));
	CHECK(image->get_pixel(2, 1) == Color::from_rgba8(255, 0, 0));
}

TEST_CASE("[Image] A broken XPM leaves the image empty") {
	static const char *negative_size[] = {
		"-3 2 1 1",
		"a c #FF0000",
		"aaa",
	};
	static const char *no_colors[] = {
		"3 1 0 1",
		"aaa",
	};

	MUTE_ERROR_PRINTING
	Ref<Image> first = heap_new(Image(negative_size));
	CHECK(first->is_empty());
	Ref<Image> second = heap_new(Image(no_colors));
	CHECK(second->is_empty());
	UNMUTE_ERROR_PRINTING
}

TEST_CASE("[Image] Creating an image with a bad size or data fails") {
	MUTE_ERROR_PRINTING
	Ref<Image> too_big = Image::create_empty(Image::MAX_WIDTH + 1, 1, false, Image::FORMAT_L8);
	CHECK(too_big->is_empty());

	Vector<uint8_t> short_data;
	short_data.resize(3);
	Ref<Image> short_image = Image::create_from_data(2, 2, false, Image::FORMAT_RGBA8, short_data);
	CHECK(short_image->is_empty());
	UNMUTE_ERROR_PRINTING
}

TEST_CASE("[Image] Scripting access to the whole image") {
	Ref<Image> image = make_numbered_rgba8(3, 2);
	Dictionary dictionary = image->get("data");
	CHECK(int(dictionary["width"]) == 3);
	CHECK(int(dictionary["height"]) == 2);
	CHECK(bool(dictionary["mipmaps"]) == false);
	CHECK(String(dictionary["format"]) == "RGBA8");

	Ref<Image> copy = heap_new(Image());
	copy->set("data", dictionary);
	CHECK(copy->get_width() == 3);
	CHECK(copy->get_data() == image->get_data());

	dictionary.erase("width");
	Ref<Image> untouched = heap_new(Image());
	MUTE_ERROR_PRINTING
	untouched->set("data", dictionary);
	UNMUTE_ERROR_PRINTING
	CHECK(untouched->is_empty());
}

TEST_CASE("[Image] Duplicates are independent") {
	Ref<Image> image = make_numbered_rgba8(2, 2);
	Ref<Image> copy = image->duplicate();
	copy->set_pixel(0, 0, Color(0, 0, 0, 0));
	CHECK(byte_at(image, 0, 0, 0) == 1);
	CHECK(byte_at(copy, 0, 0, 0) == 0);
}

} // namespace TestImageLayout
