/**************************************************************************/
/*  test_image.cpp                                                        */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_image)

#include "core/io/file_access.h"
#include "core/io/image.h"
#include "tests/test_utils.h"

#include "modules/modules_enabled.gen.h" // For bmp, jpg, svg, webp, tga, exr.

namespace TestImage {

using BufferLoader = Error (Image::*)(const Vector<uint8_t> &);

struct CodecFile {
	const char *path; // Relative to tests/data.
	BufferLoader load;
};

// One sample file for every decoder that is compiled in.
const CodecFile CODEC_FILES[] = {
	{ "images/icon.png", &Image::load_png_from_buffer },
#ifdef MODULE_BMP_ENABLED
	{ "images/icon.bmp", &Image::load_bmp_from_buffer },
#endif
#ifdef MODULE_JPG_ENABLED
	{ "images/icon.jpg", &Image::load_jpg_from_buffer },
	{ "images/grayscale.jpg", &Image::load_jpg_from_buffer },
#endif
#ifdef MODULE_TINYEXR_ENABLED
	{ "images/icon.exr", &Image::load_exr_from_buffer },
#endif
#ifdef MODULE_WEBP_ENABLED
	{ "images/icon.webp", &Image::load_webp_from_buffer },
#endif
#ifdef MODULE_TGA_ENABLED
	{ "images/icon.tga", &Image::load_tga_from_buffer },
#endif
};

Error decode(const CodecFile &in_codec, const Vector<uint8_t> &in_bytes, Ref<Image> &out_image) {
	out_image = heap_new(Image());
	Image &target = *out_image.ptr();
	return (target.*in_codec.load)(in_bytes);
}

Vector<uint8_t> sample_file_bytes(const char *in_path) {
	Error err = OK;
	const Vector<uint8_t> bytes = FileAccess::get_file_as_bytes(TestUtils::get_data_path(in_path), &err);
	CHECK_MESSAGE(err == OK, in_path);
	return bytes;
}

// Every pixel differs from its neighbors, so a swapped row or column shows up.
Ref<Image> patterned_image(int in_width, int in_height) {
	Ref<Image> image = Image::create_empty(in_width, in_height, false, Image::FORMAT_RGBA8);
	for (int y = 0; y < in_height; y++) {
		for (int x = 0; x < in_width; x++) {
			image->set_pixel(x, y, Color::from_rgba8(x * 40 + 10, y * 40 + 10, (x + y) * 20, 255 - x * 8 - y * 4));
		}
	}
	return image;
}

// Checks the red, green, blue and alpha of every pixel of every mipmap level.
bool all_pixels_are(const Ref<Image> &in_image, const Color &in_colour) {
	constexpr float TOLERANCE = 0.001f;
	for (int level = 0; level <= in_image->get_mipmap_count(); level++) {
		const Ref<Image> view = in_image->get_image_from_mipmap(level);
		for (int y = 0; y < view->get_height(); y++) {
			for (int x = 0; x < view->get_width(); x++) {
				const Color pixel = view->get_pixel(x, y);
				const bool close = Math::is_equal_approx(pixel.r, in_colour.r, TOLERANCE) && Math::is_equal_approx(pixel.g, in_colour.g, TOLERANCE) && Math::is_equal_approx(pixel.b, in_colour.b, TOLERANCE) && Math::is_equal_approx(pixel.a, in_colour.a, TOLERANCE);
				if (!close) {
					return false;
				}
			}
		}
	}
	return true;
}

TEST_CASE("[Image] A new image is zeroed, uncompressed and invisible") {
	Ref<Image> image = heap_new(Image(8, 4, false, Image::FORMAT_RGBA8));
	CHECK(!image->is_empty());
	CHECK(image->is_invisible());
	CHECK(!image->is_compressed());
	CHECK(!image->has_mipmaps());

	const PackedByteArray bytes = image->get_data();
	CHECK(bytes.size() == 8 * 4 * 4);
	int nonzero_bytes = 0;
	for (const uint8_t byte : bytes) {
		nonzero_bytes += byte != 0 ? 1 : 0;
	}
	CHECK(nonzero_bytes == 0);
}

TEST_CASE("[Image] A default image has no pixels") {
	Ref<Image> image = heap_new(Image());
	CHECK(image->is_empty());
	CHECK(image->get_width() == 0);
	CHECK(image->get_height() == 0);
}

TEST_CASE("[Image] Copies carry the pixels of the original") {
	Ref<Image> original = patterned_image(5, 3);

	Ref<Image> internals_copy = heap_new(Image());
	internals_copy->copy_internals_from(original);
	CHECK(internals_copy->get_data() == original->get_data());
	CHECK(internals_copy->get_size() == original->get_size());

	Ref<Image> from_data = heap_new(Image(5, 3, false, Image::FORMAT_RGBA8, original->get_data()));
	CHECK(from_data->get_data() == original->get_data());

	// Changing the copy leaves the original alone.
	internals_copy->set_pixel(0, 0, Color(0, 0, 0, 0));
	CHECK(internals_copy->get_data() != original->get_data());
}

TEST_CASE("[Image] Each decoder reads its sample file") {
	for (const CodecFile &codec : CODEC_FILES) {
		Ref<Image> image;
		CHECK_MESSAGE(decode(codec, sample_file_bytes(codec.path), image) == OK, codec.path);
		CHECK_MESSAGE(!image->is_empty(), codec.path);
	}
}

TEST_CASE("[Image] Decoders ignore a byte after the end of the file") {
	for (const CodecFile &codec : CODEC_FILES) {
		Vector<uint8_t> bytes = sample_file_bytes(codec.path);
		bytes.push_back(0);
		Ref<Image> image;
		CHECK_MESSAGE(decode(codec, bytes, image) == OK, codec.path);
	}
}

TEST_CASE("[Image] Decoders refuse bytes that are not an image") {
	Vector<uint8_t> noise;
	noise.resize(16);
	noise.fill(0xA5);

	MUTE_ERROR_PRINTING;
	for (const CodecFile &codec : CODEC_FILES) {
		Ref<Image> from_noise;
		CHECK_MESSAGE(decode(codec, noise, from_noise) != OK, codec.path);
		Ref<Image> from_nothing;
		CHECK_MESSAGE(decode(codec, Vector<uint8_t>(), from_nothing) != OK, codec.path);
	}
	UNMUTE_ERROR_PRINTING;
}

TEST_CASE("[Image] The sample icon has the same size in every codec") {
	Ref<Image> png;
	CHECK(decode(CODEC_FILES[0], sample_file_bytes(CODEC_FILES[0].path), png) == OK);
	for (const CodecFile &codec : CODEC_FILES) {
		const String path = codec.path;
		if (path.contains("grayscale")) {
			continue;
		}
		Ref<Image> image;
		CHECK_MESSAGE(decode(codec, sample_file_bytes(codec.path), image) == OK, codec.path);
		CHECK_MESSAGE(image->get_size() == png->get_size(), codec.path);
	}
}

TEST_CASE("[Image] A PNG file keeps every pixel") {
	Ref<Image> image = patterned_image(6, 5);
	const String path = TestUtils::get_temp_path("image_round_trip.png");
	CHECK(image->save_png(path) == OK);

	Ref<Image> loaded = heap_new(Image());
	CHECK(loaded->load(path) == OK);
	CHECK(loaded->get_format() == Image::FORMAT_RGBA8);
	CHECK(loaded->get_data() == image->get_data());
}

TEST_CASE("[Image] A PNG buffer keeps every pixel") {
	Ref<Image> image = patterned_image(7, 2);
	const Vector<uint8_t> encoded = image->save_png_to_buffer();
	CHECK(!encoded.is_empty());

	Ref<Image> loaded = heap_new(Image());
	CHECK(loaded->load_png_from_buffer(encoded) == OK);
	CHECK(loaded->get_data() == image->get_data());
}

#ifdef MODULE_JPG_ENABLED
TEST_CASE("[Image] A JPG file keeps the image size") {
	Ref<Image> image = patterned_image(16, 8);
	const String path = TestUtils::get_temp_path("image_round_trip.jpg");
	CHECK(image->save_jpg(path) == OK);

	Ref<Image> loaded = heap_new(Image());
	CHECK(loaded->load(path) == OK);
	CHECK(loaded->get_size() == image->get_size());
}
#endif // MODULE_JPG_ENABLED

#ifdef MODULE_TINYEXR_ENABLED
TEST_CASE("[Image] An EXR file keeps the image size") {
	Ref<Image> image = patterned_image(4, 4);
	const String path = TestUtils::get_temp_path("image_round_trip.exr");
	CHECK(image->save_exr(path, false) == OK);

	Ref<Image> loaded = heap_new(Image());
	CHECK(loaded->load(path) == OK);
	CHECK(loaded->get_size() == image->get_size());
}
#endif // MODULE_TINYEXR_ENABLED

#if defined(MODULE_JPG_ENABLED) && defined(MODULE_SVG_ENABLED)
TEST_CASE("[Image] An SVG with an embedded JPG draws") {
	Ref<Image> image = heap_new(Image());
	CHECK(image->load_svg_from_buffer(sample_file_bytes("images/embedded_jpg.svg")) == OK);
	CHECK(!image->is_empty());
	CHECK(!image->is_invisible());
	CHECK(image->get_width() == image->get_height());
}
#endif // MODULE_JPG_ENABLED && MODULE_SVG_ENABLED

#ifdef MODULE_SVG_ENABLED
TEST_CASE("[Image] An SVG string is drawn at the requested scale") {
	const String svg = "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"10\" height=\"6\"><rect width=\"10\" height=\"6\" fill=\"#ff0000\"/></svg>";

	Ref<Image> actual_size = heap_new(Image());
	CHECK(actual_size->load_svg_from_string(svg) == OK);
	CHECK(actual_size->get_size() == Vector2(10, 6));
	CHECK(actual_size->get_pixel(5, 3).is_equal_approx(Color(1, 0, 0, 1)));

	Ref<Image> doubled = heap_new(Image());
	CHECK(doubled->load_svg_from_string(svg, 2.0) == OK);
	CHECK(doubled->get_size() == Vector2(20, 12));
}
#endif // MODULE_SVG_ENABLED

TEST_CASE("[Image] Size, format and region getters") {
	Ref<Image> image = heap_new(Image(8, 4, false, Image::FORMAT_LA8));
	CHECK(image->get_format() == Image::FORMAT_LA8);
	CHECK(image->get_height() == 4);
	CHECK(image->get_width() == 8);
	CHECK(image->get_size() == Vector2(image->get_width(), image->get_height()));
	CHECK(image->get_data().size() == 8 * 4 * 2);
	CHECK(image->get_used_rect() == Rect2i(0, 0, 0, 0));

	image->set_pixel(3, 2, Color(1, 1, 1, 1));
	const Ref<Image> region = image->get_region(Rect2i(2, 1, 3, 2));
	CHECK(region->get_size() == Vector2(3, 2));
	CHECK(region->get_format() == Image::FORMAT_LA8);
	CHECK(region->get_pixel(1, 1).is_equal_approx(Color(1, 1, 1, 1)));
	CHECK(region->get_pixel(0, 0).a == 0.0f);
}

TEST_CASE("[Image] Cropping keeps the chosen window") {
	Ref<Image> image = Image::create_empty(8, 8, false, Image::FORMAT_RGBA8);
	image->set_pixel(3, 4, Color(1, 0, 0, 1));

	image->crop_from_point(2, 3, 3, 2);
	CHECK(image->get_size() == Vector2(3, 2));
	CHECK(image->get_pixel(1, 1).is_equal_approx(Color(1, 0, 0, 1)));

	image->crop(2, 2);
	CHECK(image->get_size() == Vector2(2, 2));
	CHECK(image->get_pixel(1, 1).is_equal_approx(Color(1, 0, 0, 1)));

	MUTE_ERROR_PRINTING;
	image->crop_from_point(-1, 0, 1, 1);
	image->crop(0, 4);
	UNMUTE_ERROR_PRINTING;
	CHECK_MESSAGE(image->get_size() == Vector2(2, 2), "A refused crop should not change the size.");
}

TEST_CASE("[Image] Every interpolation mode resizes") {
	Ref<Image> source = Image::create_empty(4, 4, false, Image::FORMAT_RGBA8);
	source->set_pixel(0, 0, Color(1, 1, 1, 1));

	for (const Image::Interpolation mode : { Image::INTERPOLATE_NEAREST, Image::INTERPOLATE_BILINEAR, Image::INTERPOLATE_CUBIC, Image::INTERPOLATE_TRILINEAR, Image::INTERPOLATE_LANCZOS }) {
		Ref<Image> larger = heap_new(Image());
		larger->copy_internals_from(source);
		larger->resize(8, 8, mode);
		CHECK_MESSAGE(larger->get_size() == Vector2(8, 8), itos(mode));
		CHECK_MESSAGE(larger->get_pixel(1, 1).a > 0, itos(mode));
	}
}

TEST_CASE("[Image] shrink_x2 halves both sides") {
	Ref<Image> image = Image::create_empty(4, 4, false, Image::FORMAT_RGBA8);
	image->shrink_x2();
	CHECK(image->get_size() == Vector2(2, 2));
}

TEST_CASE("[Image] resize_to_po2 rounds each side up") {
	Ref<Image> image = Image::create_empty(14, 28, false, Image::FORMAT_RGBA8);
	CHECK(!image->is_size_po2());
	image->resize_to_po2();
	CHECK(image->get_size() == Vector2(16, 32));
	CHECK(image->is_size_po2());

	Ref<Image> square = Image::create_empty(14, 28, false, Image::FORMAT_RGBA8);
	square->resize_to_po2(true);
	CHECK_MESSAGE(square->get_size() == Vector2(32, 32), "The square option should use the larger side for both.");
}

TEST_CASE("[Image] A set pixel can be read back and makes the image visible") {
	Ref<Image> image = Image::create_empty(3, 3, false, Image::FORMAT_RGBA8);
	image->set_pixel(2, 1, Color(1, 1, 1, 1));
	CHECK(!image->is_invisible());
	CHECK(image->get_pixelv(Vector2(2, 1)).is_equal_approx(Color(1, 1, 1, 1)));
	CHECK(image->get_used_rect() == Rect2i(2, 1, 1, 1));

	image->set_pixelv(Vector2(0, 2), Color(0.5, 0.5, 0.5, 0.5));
	CHECK(image->get_pixel(0, 2).is_equal_approx(Color(128 / 255.0f, 128 / 255.0f, 128 / 255.0f, 128 / 255.0f)));
	CHECK(image->get_used_rect() == Rect2i(0, 1, 3, 2));
}

TEST_CASE("[Image] fill covers every mipmap level") {
	Ref<Image> image = Image::create_empty(5, 5, true, Image::FORMAT_RGBA8);
	CHECK(image->get_mipmap_count() > 0);
	image->fill(Color(0.5, 0.5, 0.5, 0.5));
	CHECK(all_pixels_are(image, Color(128 / 255.0f, 128 / 255.0f, 128 / 255.0f, 128 / 255.0f)));
}

TEST_CASE("[Image] fill_rect clips to the image") {
	const Rect2i rects[] = {
		Rect2i(),
		Rect2i(-4, -4, 3, 3),
		Rect2i(3, 0, 5, 5),
		Rect2i(0, 3, 5, 5),
		Rect2i(1, 1, 1, 1),
		Rect2i(0, 0, 3, 3),
		Rect2i(2, 0, -2, 3),
		Rect2i(-2, -2, 4, 4),
		Rect2i(1, -3, 1, 9),
	};

	for (const Rect2i &rect : rects) {
		Ref<Image> image = Image::create_empty(3, 3, false, Image::FORMAT_RGBA8);
		image->fill_rect(rect, Color(1, 1, 1, 1));

		// A negative size counts from the other corner.
		const int left = MIN(rect.position.x, rect.position.x + rect.size.x);
		const int right = MAX(rect.position.x, rect.position.x + rect.size.x);
		const int top = MIN(rect.position.y, rect.position.y + rect.size.y);
		const int bottom = MAX(rect.position.y, rect.position.y + rect.size.y);

		for (int y = 0; y < 3; y++) {
			for (int x = 0; x < 3; x++) {
				const bool inside = x >= left && x < right && y >= top && y < bottom;
				const Color expected = inside ? Color(1, 1, 1, 1) : Color(0, 0, 0, 0);
				CHECK_MESSAGE(image->get_pixel(x, y).is_equal_approx(expected), vformat("rect %s at (%d, %d)", String(rect), x, y));
			}
		}
	}
}

TEST_CASE("[Image] blend_rect mixes the alpha of both images") {
	Ref<Image> base = Image::create_empty(3, 3, false, Image::FORMAT_RGBA8);
	base->set_pixel(0, 0, Color(0.5, 0.5, 0.5, 0.5));
	Ref<Image> overlay = Image::create_empty(3, 3, false, Image::FORMAT_RGBA8);
	overlay->fill(Color(0.5, 0.5, 0.5, 0.5));

	base->blend_rect(overlay, Rect2i(Vector2i(), overlay->get_size()), Vector2i());
	CHECK(Math::is_equal_approx(base->get_pixel(0, 0).a, 0.75f, 0.01f));
	CHECK(Math::is_equal_approx(base->get_pixel(2, 2).a, 0.5f, 0.01f));
	CHECK(base->get_used_rect().size == base->get_size());
}

TEST_CASE("[Image] blit_rect replaces pixels and honors the destination") {
	Ref<Image> base = Image::create_empty(3, 3, false, Image::FORMAT_RGBA8);
	base->fill(Color(0, 0, 1, 1));
	Ref<Image> stamp = Image::create_empty(2, 2, false, Image::FORMAT_RGBA8);
	stamp->set_pixel(0, 0, Color(0, 1, 0, 1));

	base->blit_rect(stamp, Rect2i(Vector2i(), stamp->get_size()), Vector2i());
	CHECK_MESSAGE(base->get_pixel(0, 0).is_equal_approx(Color(0, 1, 0, 1)), "The stamp should replace the old color, not blend with it.");
	CHECK_MESSAGE(base->get_pixel(1, 0).is_equal_approx(Color(0, 0, 0, 0)), "A transparent stamp pixel still replaces.");
	CHECK_MESSAGE(base->get_pixel(2, 2).is_equal_approx(Color(0, 0, 1, 1)), "Pixels outside the stamp should stay.");

	base->blit_rect(stamp, Rect2i(0, 0, 1, 1), Vector2i(2, 2));
	CHECK(base->get_pixel(2, 2).is_equal_approx(Color(0, 1, 0, 1)));
	CHECK(base->get_pixel(1, 1).is_equal_approx(Color(0, 0, 0, 0)));
}

TEST_CASE("[Image] Flipping moves pixels across the axis") {
	Ref<Image> image = Image::create_empty(2, 2, false, Image::FORMAT_RGBA8);
	image->set_pixel(0, 0, Color(0, 1, 0, 1));

	image->flip_x();
	CHECK(image->get_pixel(1, 0).is_equal_approx(Color(0, 1, 0, 1)));
	CHECK(image->get_pixel(0, 0).is_equal_approx(Color(0, 0, 0, 0)));

	image->flip_y();
	CHECK(image->get_pixel(1, 1).is_equal_approx(Color(0, 1, 0, 1)));
	CHECK(image->get_pixel(1, 0).is_equal_approx(Color(0, 0, 0, 0)));
}

TEST_CASE("[Image] Premultiplied RGBA converts to gray by its alpha") {
	struct GrayCase {
		Point2i at;
		Color source;
		int expected_byte;
	};
	const GrayCase cases[] = {
		{ Point2i(0, 0), Color(1, 1, 1, 0), 0 },
		{ Point2i(1, 1), Color(1, 1, 1, 1), 255 },
		{ Point2i(1, 2), Color(0.5, 0.5, 0.5, 0.5), 64 },
		{ Point2i(2, 1), Color(1, 1, 1, 0.2), 51 },
		{ Point2i(2, 2), Color(0.6, 0.6, 0.6, 1), 153 },
	};

	Ref<Image> image = Image::create_empty(3, 3, false, Image::FORMAT_RGBA8);
	image->fill(Color(1, 1, 1, 0));
	for (const GrayCase &gray : cases) {
		image->set_pixelv(gray.at, gray.source);
	}
	image->premultiply_alpha();
	image->convert(Image::FORMAT_L8);

	for (const GrayCase &gray : cases) {
		const float level = gray.expected_byte / 255.0f;
		CHECK_MESSAGE(image->get_pixelv(gray.at).is_equal_approx(Color(level, level, level, 1)), vformat("pixel (%d, %d)", gray.at.x, gray.at.y));
	}
	CHECK_MESSAGE(image->get_pixel(0, 1).is_equal_approx(Color(0, 0, 0, 1)), "A pixel that was never set stays black.");
}

TEST_CASE("[Image] A single byte channel rounds to the nearest step") {
	Ref<Image> image = Image::create_empty(1, 1, false, Image::FORMAT_R8);
	for (int step = 0; step <= 1023; step++) {
		const float value = step / 1023.0f;
		image->set_pixel(0, 0, Color(value, 0, 0));
		const int expected_byte = CLAMP(int(Math::round(value * 255.0f)), 0, 255);
		CHECK_MESSAGE(image->get_data()[0] == expected_byte, vformat("step %d should store %d", step, expected_byte));
	}
}

constexpr int LEVEL_STEP = 5;

// Gives every byte of mipmap level N the value N * LEVEL_STEP.
Ref<Image> image_with_banded_levels() {
	Ref<Image> image = Image::create_empty(100, 100, false, Image::FORMAT_RGBA8);
	CHECK(image->generate_mipmaps() == OK);

	PackedByteArray bytes = image->get_data();
	uint8_t *writable = bytes.ptrw();
	for (int level = 0; level <= image->get_mipmap_count(); level++) {
		int64_t offset = 0;
		int64_t size = 0;
		image->get_mipmap_offset_and_size(level, offset, size);
		memset(writable + offset, level * LEVEL_STEP, size);
	}
	image->set_data(image->get_width(), image->get_height(), true, image->get_format(), bytes);
	return image;
}

// Visits every in_element_size bytes of every level. Stops at the first element that fails.
template <typename Matches>
bool every_level_element(const Ref<Image> &in_image, int in_element_size, Matches in_matches) {
	const PackedByteArray bytes = in_image->get_data();
	for (int level = 0; level <= in_image->get_mipmap_count(); level++) {
		int64_t offset = 0;
		int64_t size = 0;
		in_image->get_mipmap_offset_and_size(level, offset, size);
		for (int64_t at = 0; at < size; at += in_element_size) {
			if (!in_matches(level, bytes.ptr() + offset + at)) {
				return false;
			}
		}
	}
	return true;
}

TEST_CASE("[Image] Converting between byte formats keeps every mipmap value") {
	Ref<Image> banded = image_with_banded_levels();
	CHECK(banded->get_mipmap_count() + 1 == 7);

	for (int format = Image::FORMAT_L8; format <= Image::FORMAT_RGBA8; format++) {
		Ref<Image> converted = heap_new(Image());
		converted->copy_internals_from(banded);
		converted->convert(Image::Format(format));
		CHECK_MESSAGE(converted->has_mipmaps(), Image::format_names[format]);
		CHECK_MESSAGE(every_level_element(converted, 1, [](int in_level, const uint8_t *in_byte) { return *in_byte == in_level * LEVEL_STEP; }), Image::format_names[format]);
	}
}

TEST_CASE("[Image] Converting to float formats keeps every mipmap value") {
	Ref<Image> banded = image_with_banded_levels();

	for (int format = Image::FORMAT_RF; format <= Image::FORMAT_RGBAF; format++) {
		Ref<Image> converted = heap_new(Image());
		converted->copy_internals_from(banded);
		converted->convert(Image::Format(format));
		CHECK_MESSAGE(converted->has_mipmaps(), Image::format_names[format]);

		const auto holds_level_value = [](int in_level, const uint8_t *in_bytes) {
			float value = 0;
			memcpy(&value, in_bytes, sizeof(float));
			return Math::is_equal_approx(value * 255.0f, in_level * LEVEL_STEP);
		};
		CHECK_MESSAGE(every_level_element(converted, sizeof(float), holds_level_value), Image::format_names[format]);
	}
}

const Image::Format HALF_FLOAT_FORMATS[] = { Image::FORMAT_RGBH, Image::FORMAT_RGBAH };

TEST_CASE("[Image] Half-float formats convert between linear and sRGB on every level") {
	const Color linear_gray(0.5, 0.5, 0.5);
	const Color srgb_gray = linear_gray.linear_to_srgb();

	for (const Image::Format format : HALF_FLOAT_FORMATS) {
		const String name = Image::format_names[format];
		Ref<Image> mipmapped = Image::create_empty(8, 8, true, format);
		mipmapped->fill(linear_gray);

		mipmapped->linear_to_srgb();
		CHECK_MESSAGE(all_pixels_are(mipmapped, srgb_gray), (name + ": every mipmap level should turn to sRGB."));
		mipmapped->srgb_to_linear();
		CHECK_MESSAGE(all_pixels_are(mipmapped, linear_gray), (name + ": every mipmap level should return to linear."));
	}
}

TEST_CASE("[Image] Converting half-float data leaves other holders of the data alone") {
	const Color linear_gray(0.5, 0.5, 0.5);
	const Color srgb_gray = linear_gray.linear_to_srgb();
	constexpr int SIDE = 512;

	for (const Image::Format format : HALF_FLOAT_FORMATS) {
		const String name = Image::format_names[format];
		Ref<Image> image = Image::create_empty(SIDE, SIDE, false, format);
		image->fill(linear_gray);

		// Keeping a handle on the bytes forces the conversion to work on its own copy.
		const Vector<uint8_t> linear_bytes = image->get_data();
		image->linear_to_srgb();
		CHECK_MESSAGE(all_pixels_are(image, srgb_gray), (name + ": the converted image should be sRGB."));
		CHECK_MESSAGE(all_pixels_are(Image::create_from_data(SIDE, SIDE, false, format, linear_bytes), linear_gray), (name + ": the earlier bytes should stay linear."));

		const Vector<uint8_t> srgb_bytes = image->get_data();
		image->srgb_to_linear();
		CHECK_MESSAGE(all_pixels_are(image, linear_gray), (name + ": the converted image should be linear again."));
		CHECK_MESSAGE(all_pixels_are(Image::create_from_data(SIDE, SIDE, false, format, srgb_bytes), srgb_gray), (name + ": the earlier bytes should stay sRGB."));
	}
}

TEST_CASE("[Image] Every pair of float and packed formats converts") {
	for (int from = Image::FORMAT_RF; from < Image::FORMAT_RGBE9995; from++) {
		for (int to = Image::FORMAT_RF; to < Image::FORMAT_RGBE9995; to++) {
			Ref<Image> image = Image::create_empty(4, 4, false, Image::Format(from));
			image->convert(Image::Format(to));
			CHECK_MESSAGE(image->get_format() == to, vformat("Converting %s to %s", Image::format_names[from], Image::format_names[to]));
		}
	}
}

TEST_CASE("[Image] Converting to a format that does not exist changes nothing") {
	for (const int bad_format : { -1, int(Image::FORMAT_MAX), int(Image::FORMAT_MAX) + 1 }) {
		Ref<Image> image = Image::create_empty(4, 4, false, Image::FORMAT_RGBA8);
		image->set_pixel(1, 1, Color(1, 0, 0, 1));
		const PackedByteArray before = image->get_data();

		MUTE_ERROR_PRINTING;
		image->convert(Image::Format(bad_format));
		UNMUTE_ERROR_PRINTING;
		CHECK_MESSAGE(image->get_format() == Image::FORMAT_RGBA8, itos(bad_format));
		CHECK_MESSAGE(image->get_data() == before, itos(bad_format));
	}
}

TEST_CASE("[Image] Detect alpha in every uncompressed format with an alpha channel") {
	const Image::Format formats[] = {
		Image::FORMAT_LA8,
		Image::FORMAT_RGBA8,
		Image::FORMAT_RGBA4444,
		Image::FORMAT_RGBAH,
		Image::FORMAT_RGBAF,
		Image::FORMAT_RGBA16,
		Image::FORMAT_RGBA16I,
	};

	for (const Image::Format format : formats) {
		const String name = Image::format_names[format];
		Ref<Image> image = Image::create_empty(2, 2, false, format);

		image->fill(Color(1, 1, 1, 1));
		CHECK_MESSAGE(image->detect_alpha() == Image::ALPHA_NONE, name);

		image->set_pixel(1, 1, Color(1, 1, 1, 0));
		CHECK_MESSAGE(image->detect_alpha() == Image::ALPHA_BIT, name);

		// An integer format has no fractions, so it can't hold a partial alpha.
		if (format != Image::FORMAT_RGBA16I) {
			image->set_pixel(0, 1, Color(1, 1, 1, 0.5));
			CHECK_MESSAGE(image->detect_alpha() == Image::ALPHA_BLEND, name);
		}
	}
}

TEST_CASE("[Image] Detect alpha in formats without an alpha channel") {
	const Image::Format formats[] = { Image::FORMAT_L8, Image::FORMAT_RGB8, Image::FORMAT_RGBF, Image::FORMAT_RGB16 };

	for (const Image::Format format : formats) {
		Ref<Image> image = Image::create_empty(2, 2, false, format);
		image->fill(Color(1, 1, 1, 0));
		CHECK_MESSAGE(image->detect_alpha() == Image::ALPHA_NONE, Image::format_names[format]);
	}
}

#ifdef MODULE_KTX_ENABLED
TEST_CASE("[Image] A KTX level smaller than the image fails to load") {
	// A 4x4 RGBA8 header whose only level declares and holds 4 bytes of 64.
	const Vector<uint8_t> file = {
		0xAB, 0x4B, 0x54, 0x58, 0x20, 0x31, 0x31, 0xBB, 0x0D, 0x0A, 0x1A, 0x0A, 1, 2, 3, 4,
		0x01, 0x14, 0, 0, 1, 0, 0, 0, 0x08, 0x19, 0, 0, 0x58, 0x80, 0, 0,
		0x08, 0x19, 0, 0, 4, 0, 0, 0, 4, 0, 0, 0, 0, 0, 0, 0,
		0, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0,
		4, 0, 0, 0, 1, 2, 3, 4
	};
	Ref<Image> image;
	image.instantiate();

	MUTE_ERROR_PRINTING
	CHECK(image->load_ktx_from_buffer(file) != OK);
	UNMUTE_ERROR_PRINTING
}
#endif // MODULE_KTX_ENABLED

#ifdef MODULE_BCDEC_ENABLED
TEST_CASE("[Image] Blocks that hang over the edge of an image are cropped") {
	// Four solid DXT1 blocks: red, green, blue and white.
	const Vector<uint8_t> blocks = {
		0x00, 0xF8, 0x00, 0xF8, 0, 0, 0, 0, 0xE0, 0x07, 0xE0, 0x07, 0, 0, 0, 0,
		0x1F, 0x00, 0x1F, 0x00, 0, 0, 0, 0, 0xFF, 0xFF, 0xFF, 0xFF, 0, 0, 0, 0
	};
	const Ref<Image> image = Image::create_from_data(5, 6, false, Image::FORMAT_DXT1, blocks);

	CHECK(image->decompress() == OK);
	CHECK(image->get_pixel(3, 3) == Color(1, 0, 0));
	CHECK(image->get_pixel(4, 3) == Color(0, 1, 0));
	CHECK(image->get_pixel(3, 4) == Color(0, 0, 1));
	CHECK(image->get_pixel(4, 5) == Color(1, 1, 1));
}
#endif // MODULE_BCDEC_ENABLED

} // namespace TestImage
