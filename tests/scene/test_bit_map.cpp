/**************************************************************************/
/*  test_bit_map.cpp                                                      */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_bit_map)

#include "scene/resources/bit_map.h"

namespace TestBitMap {

static const Size2i SIZE_256(256, 256);
static const Rect2i WHOLE_MAP(0, 0, 256, 256);
static const Rect2i SQUARE_64(96, 96, 64, 64);

// Bits one step outside, and one step inside, the edge of SQUARE_64.
static const Point2i JUST_OUTSIDE_SQUARE[] = { Point2i(95, 128), Point2i(160, 128), Point2i(128, 95), Point2i(128, 160) };
static const Point2i ON_SQUARE_EDGE[] = { Point2i(96, 129), Point2i(159, 129), Point2i(129, 96), Point2i(129, 159) };

static void clear_all_bits(BitMap &in_map) {
	in_map.set_bit_rect(Rect2i(Point2i(), in_map.get_size()), false);
}

template <size_t COUNT>
static void check_bits(const BitMap &in_map, const Point2i (&in_points)[COUNT], bool in_expected) {
	for (const Point2i &point : in_points) {
		CAPTURE(point.x);
		CAPTURE(point.y);
		CHECK(in_map.get_bitv(point) == in_expected);
	}
}

static Ref<Image> make_alpha_ramp() {
	Ref<Image> image = Image::create_empty(3, 3, false, Image::Format::FORMAT_RGBA8);
	image->set_pixel(0, 0, Color(0, 0, 0, 0));
	image->set_pixel(0, 1, Color(0, 0, 0, 0.09f));
	image->set_pixel(0, 2, Color(0, 0, 0, 0.25f));
	image->set_pixel(1, 0, Color(0, 0, 0, 0.5f));
	image->set_pixel(1, 1, Color(0, 0, 0, 0.75f));
	image->set_pixel(1, 2, Color(0, 0, 0, 0.99f));
	image->set_pixel(2, 0, Color(0, 0, 0, 1.f));
	return image;
}

TEST_CASE("[BitMap] a new bit map is empty") {
	BitMap bit_map;
	CHECK(bit_map.get_size() == Size2i(0, 0));
	CHECK(bit_map.get_true_bit_count() == 0);
}

TEST_CASE("[BitMap] create gives the requested size with every bit cleared") {
	BitMap bit_map;
	bit_map.create(Size2i(256, 512));
	CHECK(bit_map.get_size() == Size2i(256, 512));
	// Counting walks the whole bit mask, so this also checks that it was sized correctly.
	CHECK(bit_map.get_true_bit_count() == 0);

	bit_map.create(Size2i(256, 128));
	CHECK(bit_map.get_size() == Size2i(256, 128));
}

TEST_CASE("[BitMap] create keeps the old size when the new one is not allowed") {
	// 46341 * 46341 is 2147488281, which is one step past what an int can count.
	const Size2i refused_sizes[] = { Size2i(0, 256), Size2i(512, 0), Size2i(-1, 0), Size2i(46341, 46341) };
	BitMap bit_map;
	bit_map.create(Size2i(256, 512));

	MUTE_ERROR_PRINTING;
	for (const Size2i &size : refused_sizes) {
		CAPTURE(size.x);
		CAPTURE(size.y);
		bit_map.create(size);
		CHECK(bit_map.get_size() == Size2i(256, 512));
	}
	UNMUTE_ERROR_PRINTING;
}

TEST_CASE("[BitMap] create_from_image_alpha keeps the old size when the image cannot be used") {
	BitMap bit_map;
	bit_map.create(SIZE_256);
	Ref<Image> empty_image = heap_new(Image);
	Ref<Image> compressed_image = Image::create_empty(3, 3, false, Image::Format::FORMAT_DXT1);

	MUTE_ERROR_PRINTING;
	bit_map.create_from_image_alpha(Ref<Image>());
	CHECK_MESSAGE(bit_map.get_size() == SIZE_256, "A null image is refused.");
	bit_map.create_from_image_alpha(empty_image);
	CHECK_MESSAGE(bit_map.get_size() == SIZE_256, "An image with no pixels is refused.");
	bit_map.create_from_image_alpha(compressed_image);
	CHECK_MESSAGE(bit_map.get_size() == SIZE_256, "A compressed image cannot be read pixel by pixel.");
	UNMUTE_ERROR_PRINTING;
}

TEST_CASE("[BitMap] create_from_image_alpha sets the pixels whose alpha is above the threshold") {
	struct ThresholdCase {
		float threshold;
		int expected_true_bits;
	};
	// The two pixels the ramp leaves unset have alpha 0, so they never count.
	const ThresholdCase cases[] = { { 0.1f, 5 }, { 0.08f, 6 }, { 1.f, 0 } };
	const Ref<Image> image = make_alpha_ramp();
	BitMap bit_map;

	bit_map.create_from_image_alpha(image);
	CHECK_MESSAGE(bit_map.get_true_bit_count() == 5, "The default threshold is 0.1.");
	CHECK(bit_map.get_size() == Size2i(3, 3));

	for (const ThresholdCase &test : cases) {
		CAPTURE(test.threshold);
		bit_map.create_from_image_alpha(image, test.threshold);
		CHECK(bit_map.get_true_bit_count() == test.expected_true_bits);
	}
}

TEST_CASE("[BitMap] set_bitv changes one bit") {
	BitMap bit_map;
	bit_map.create(SIZE_256);
	CHECK(bit_map.get_true_bit_count() == 0);

	bit_map.set_bitv(Point2i(128, 128), true);
	CHECK(bit_map.get_true_bit_count() == 1);
	CHECK(bit_map.get_bitv(Point2i(128, 128)));

	bit_map.set_bitv(Point2i(128, 128), false);
	CHECK(bit_map.get_true_bit_count() == 0);
	CHECK_FALSE(bit_map.get_bitv(Point2i(128, 128)));
}

TEST_CASE("[BitMap] set_bitv ignores a position outside the bit map") {
	BitMap bit_map;

	MUTE_ERROR_PRINTING;
	bit_map.set_bitv(Point2i(128, 128), true);
	CHECK_MESSAGE(bit_map.get_size() == Size2i(0, 0), "Setting a bit before create must not crash or grow the map.");

	bit_map.create(SIZE_256);
	bit_map.set_bitv(Point2i(512, 512), true);
	UNMUTE_ERROR_PRINTING;
	CHECK(bit_map.get_true_bit_count() == 0);
}

TEST_CASE("[BitMap] get_bitv is false outside the bit map") {
	BitMap bit_map;

	MUTE_ERROR_PRINTING;
	CHECK_FALSE(bit_map.get_bitv(Point2i(128, 128)));

	bit_map.create(SIZE_256);
	CHECK_FALSE(bit_map.get_bitv(Point2i(128, 128)));

	// The rectangle sticks out by one bit on the low side, so only the valid range [0, 256) is set.
	bit_map.set_bit_rect(Rect2i(-1, -1, 257, 257), true);
	const Point2i inside[] = { Point2i(0, 0), Point2i(128, 128), Point2i(255, 255) };
	const Point2i outside[] = { Point2i(-1, 0), Point2i(256, 256), Point2i(257, 257) };
	check_bits(bit_map, inside, true);
	check_bits(bit_map, outside, false);
	UNMUTE_ERROR_PRINTING;
}

TEST_CASE("[BitMap] set_bit_rect fills the part of the rectangle that is inside the map") {
	struct RectCase {
		Rect2i rect;
		int expected_true_bits;
	};
	const RectCase cases[] = {
		{ WHOLE_MAP, 65536 },
		{ Rect2i(128, 128, 256, 256), 16384 },
		{ Rect2i(-128, -128, 256, 256), 16384 },
		{ Rect2i(-128, -128, 512, 512), 65536 },
	};
	BitMap bit_map;
	bit_map.set_bit_rect(Rect2i(0, 0, 128, 128), true);
	CHECK_MESSAGE(bit_map.get_size() == Size2i(0, 0), "A rectangle on a bit map that was never created has nothing to fill.");

	bit_map.create(SIZE_256);
	CHECK(bit_map.get_true_bit_count() == 0);

	MUTE_ERROR_PRINTING;
	for (const RectCase &test : cases) {
		CAPTURE(test.rect.position.x);
		CAPTURE(test.rect.position.y);
		CAPTURE(test.rect.size.x);
		clear_all_bits(bit_map);
		bit_map.set_bit_rect(test.rect, true);
		CHECK(bit_map.get_true_bit_count() == test.expected_true_bits);
	}
	UNMUTE_ERROR_PRINTING;
}

TEST_CASE("[BitMap] the true bit count follows every edit") {
	BitMap bit_map;
	bit_map.create(SIZE_256);

	bit_map.set_bit_rect(WHOLE_MAP, true);
	CHECK(bit_map.get_true_bit_count() == 65536);
	bit_map.set_bitv(Point2i(0, 0), false);
	CHECK(bit_map.get_true_bit_count() == 65535);
	bit_map.set_bit_rect(WHOLE_MAP, false);
	CHECK(bit_map.get_true_bit_count() == 0);
}

TEST_CASE("[BitMap] resize rescales the bits to the new size") {
	BitMap bit_map;
	bit_map.resize(Size2i(128, 128));
	CHECK_MESSAGE(bit_map.get_size() == Size2i(128, 128), "Resizing a map that was never created gives it that size.");

	// Two 10 by 10 blocks, one in each of two opposite corners.
	bit_map.set_bit_rect(Rect2i(0, 0, 10, 10), true);
	bit_map.set_bit_rect(Rect2i(118, 118, 10, 10), true);
	CHECK(bit_map.get_true_bit_count() == 200);

	bit_map.resize(Size2i(64, 64));
	CHECK_MESSAGE(bit_map.get_true_bit_count() == 50, "Halving the size turns each block into 5 by 5.");

	bit_map.create(Size2i(128, 128));
	bit_map.set_bit_rect(Rect2i(0, 0, 10, 10), true);
	bit_map.set_bit_rect(Rect2i(118, 118, 10, 10), true);
	bit_map.resize(Size2i(256, 256));
	CHECK(bit_map.get_size() == Size2i(256, 256));
	CHECK_MESSAGE(bit_map.get_true_bit_count() == 800, "Doubling the size stretches every bit into 2 by 2, and the new area has no extra bits.");
}

TEST_CASE("[BitMap] resize keeps the size when the new one is not allowed") {
	BitMap bit_map;
	bit_map.create(Size2i(128, 128));

	MUTE_ERROR_PRINTING;
	bit_map.resize(Size2i(-1, 128));
	UNMUTE_ERROR_PRINTING;
	CHECK(bit_map.get_size() == Size2i(128, 128));
}

TEST_CASE("[BitMap] grow_mask on a bit map that was never created does nothing") {
	BitMap bit_map;

	MUTE_ERROR_PRINTING;
	bit_map.grow_mask(100, Rect2i(0, 0, 128, 128));
	UNMUTE_ERROR_PRINTING;
	CHECK(bit_map.get_size() == Size2i(0, 0));
}

TEST_CASE("[BitMap] growing a square by zero changes nothing") {
	BitMap bit_map;
	bit_map.create(SIZE_256);
	bit_map.set_bit_rect(SQUARE_64, true);
	CHECK(bit_map.get_true_bit_count() == 4096);

	bit_map.grow_mask(0, WHOLE_MAP);
	CHECK(bit_map.get_true_bit_count() == 4096);
}

TEST_CASE("[BitMap] growing a square by one adds a ring of bits around it") {
	BitMap bit_map;
	bit_map.create(SIZE_256);
	bit_map.set_bit_rect(SQUARE_64, true);
	check_bits(bit_map, JUST_OUTSIDE_SQUARE, false);

	bit_map.grow_mask(1, WHOLE_MAP);
	CHECK_MESSAGE(bit_map.get_true_bit_count() == 4352, "One bit along each of the four sides of 64 bits adds 4 * 64.");
	check_bits(bit_map, JUST_OUTSIDE_SQUARE, true);
}

TEST_CASE("[BitMap] shrinking a square by one removes its outer ring of bits") {
	BitMap bit_map;
	bit_map.create(SIZE_256);
	bit_map.set_bit_rect(SQUARE_64, true);
	check_bits(bit_map, ON_SQUARE_EDGE, true);

	bit_map.grow_mask(-1, WHOLE_MAP);
	CHECK_MESSAGE(bit_map.get_true_bit_count() == 3844, "The square is now 62 by 62.");
	check_bits(bit_map, ON_SQUARE_EDGE, false);
}

TEST_CASE("[BitMap] shrinking by more than the width of a shape removes it") {
	BitMap bit_map;
	bit_map.create(SIZE_256);
	bit_map.set_bit_rect(Rect2i(123, 123, 10, 10), true);
	CHECK(bit_map.get_true_bit_count() == 100);

	bit_map.grow_mask(-11, WHOLE_MAP);
	CHECK(bit_map.get_true_bit_count() == 0);
}

TEST_CASE("[BitMap] growing one bit by a radius makes a disc") {
	BitMap bit_map;
	bit_map.create(SIZE_256);
	bit_map.set_bit_rect(Rect2i(127, 127, 1, 1), true);
	CHECK(bit_map.get_true_bit_count() == 1);

	bit_map.grow_mask(32, WHOLE_MAP);
	CHECK_MESSAGE(bit_map.get_true_bit_count() == 3209, "3209 is how many whole bits lie within a distance of 32 from the starting bit.");
}

TEST_CASE("[BitMap] growing one bit by one, many times, makes a diamond") {
	BitMap bit_map;
	bit_map.create(SIZE_256);
	bit_map.set_bit_rect(Rect2i(127, 127, 1, 1), true);

	for (int step = 0; step < 32; step++) {
		bit_map.grow_mask(1, WHOLE_MAP);
	}
	CHECK_MESSAGE(bit_map.get_true_bit_count() == 2113, "Each step reaches the four direct neighbors only, so the shape has diagonals of 65 bits.");
}

TEST_CASE("[BitMap] growing by one fills next to a shape but not its diagonal corners") {
	// Two upright bars joined by a bar along the bottom, 16 bits in all.
	BitMap bit_map;
	bit_map.create(SIZE_256);
	bit_map.set_bit_rect(Rect2i(125, 125, 1, 6), true);
	bit_map.set_bit_rect(Rect2i(130, 125, 1, 6), true);
	bit_map.set_bit_rect(Rect2i(125, 130, 6, 1), true);
	CHECK(bit_map.get_true_bit_count() == 16);

	const Point2i beside_the_shape[] = { Point2i(125, 131), Point2i(131, 130), Point2i(125, 124), Point2i(130, 124) };
	const Point2i diagonal_corners[] = { Point2i(124, 124), Point2i(126, 124), Point2i(124, 131), Point2i(131, 131) };
	check_bits(bit_map, beside_the_shape, false);

	bit_map.grow_mask(1, WHOLE_MAP);
	CHECK(bit_map.get_true_bit_count() == 48);
	check_bits(bit_map, beside_the_shape, true);
	check_bits(bit_map, diagonal_corners, false);
}

TEST_CASE("[BitMap] blit tolerates a missing or uncreated bit map") {
	const Point2i position(128, 128);
	BitMap bit_map;
	Ref<BitMap> source;

	MUTE_ERROR_PRINTING;
	bit_map.blit(position, source);
	UNMUTE_ERROR_PRINTING;

	source = heap_new(BitMap);
	bit_map.blit(position, source);
	CHECK_MESSAGE(bit_map.get_size() == Size2i(0, 0), "Neither side exists yet.");

	source->create(Size2i(32, 32));
	bit_map.blit(position, source);
	CHECK_MESSAGE(bit_map.get_size() == Size2i(0, 0), "The target does not exist yet.");

	bit_map.create(SIZE_256);
	source = heap_new(BitMap);
	bit_map.blit(position, source);
	CHECK_MESSAGE(bit_map.get_true_bit_count() == 0, "The source does not exist yet.");
}

TEST_CASE("[BitMap] blit adds the true bits of the source at the position") {
	Ref<BitMap> source = heap_new(BitMap);
	source->create(Size2i(32, 32));
	BitMap bit_map;
	bit_map.create(SIZE_256);

	bit_map.set_bit_rect(Rect2i(127, 127, 3, 3), true);
	bit_map.blit(Point2i(112, 112), source);
	CHECK_MESSAGE(bit_map.get_true_bit_count() == 9, "A source with only false bits leaves the target as it was.");

	clear_all_bits(bit_map);
	source->set_bit_rect(Rect2i(15, 15, 3, 3), true);
	bit_map.blit(Point2i(112, 112), source);
	CHECK_MESSAGE(bit_map.get_true_bit_count() == 9, "Nothing but the nine copied bits is set.");
	for (int x = 127; x < 130; x++) {
		for (int y = 127; y < 130; y++) {
			CAPTURE(x);
			CAPTURE(y);
			CHECK(bit_map.get_bitv(Point2i(x, y)));
		}
	}
}

TEST_CASE("[BitMap] convert_to_image of an uncreated bit map is an empty image") {
	BitMap bit_map;

	MUTE_ERROR_PRINTING;
	const Ref<Image> image = bit_map.convert_to_image();
	UNMUTE_ERROR_PRINTING;

	CHECK(image.is_valid());
	CHECK(image->get_format() == Image::FORMAT_L8);
	CHECK(image->get_size() == Size2i(0, 0));
}

TEST_CASE("[BitMap] convert_to_image paints true bits white and false bits black") {
	BitMap bit_map;
	bit_map.create(SIZE_256);

	Ref<Image> image = bit_map.convert_to_image();
	CHECK(image->get_size() == SIZE_256);
	CHECK(image->get_pixel(0, 0).is_equal_approx(Color(0, 0, 0)));

	bit_map.set_bit_rect(Rect2i(0, 0, 128, 128), true);
	image = bit_map.convert_to_image();
	CHECK_MESSAGE(image->get_pixel(0, 0).is_equal_approx(Color(1, 1, 1)), "The top left quarter is set.");
	CHECK_MESSAGE(image->get_pixel(255, 255).is_equal_approx(Color(0, 0, 0)), "The other quarters are not.");
}

TEST_CASE("[BitMap] clip_opaque_to_polygons finds no polygon without true bits") {
	BitMap bit_map;

	MUTE_ERROR_PRINTING;
	CHECK_MESSAGE(bit_map.clip_opaque_to_polygons(Rect2i(0, 0, 128, 128)).is_empty(), "The bit map was never created.");
	UNMUTE_ERROR_PRINTING;

	bit_map.create(SIZE_256);
	CHECK_MESSAGE(bit_map.clip_opaque_to_polygons(Rect2i(0, 0, 128, 128)).is_empty(), "Every bit is false.");
}

TEST_CASE("[BitMap] clip_opaque_to_polygons outlines each connected group of true bits") {
	struct OutlineCase {
		const char *shape;
		Vector<Rect2i> filled;
		Rect2i clip;
		Vector<int> points_per_polygon;
	};
	const OutlineCase cases[] = {
		{ "one square", { Rect2i(0, 0, 64, 64) }, Rect2i(0, 0, 128, 128), { 4 } },
		{ "two separate squares", { Rect2i(0, 0, 32, 32), Rect2i(64, 64, 32, 32) }, Rect2i(0, 0, 128, 128), { 4, 4 } },
		{ "a cross", { Rect2i(124, 112, 8, 32), Rect2i(112, 124, 32, 8) }, Rect2i(0, 0, 256, 256), { 12 } },
		{ "a cross cut by the clip rectangle", { Rect2i(124, 112, 8, 32), Rect2i(112, 124, 32, 8) }, Rect2i(0, 0, 128, 128), { 6 } },
		{ "four squares, two touching at a corner", { Rect2i(0, 0, 64, 64), Rect2i(64, 64, 64, 64), Rect2i(192, 128, 64, 64), Rect2i(128, 192, 64, 64) }, Rect2i(0, 0, 256, 256), { 4, 4, 4, 4 } },
		{ "three single bits and a bar", { Rect2i(0, 0, 1, 1), Rect2i(2, 0, 1, 1), Rect2i(1, 1, 1, 2) }, Rect2i(0, 0, 3, 3), { 4, 4, 4 } },
		{ "a ring with a gap", { Rect2i(0, 0, 2, 1), Rect2i(0, 2, 3, 1), Rect2i(0, 1, 1, 1), Rect2i(2, 1, 1, 1) }, Rect2i(0, 0, 4, 4), { 6 } },
	};
	BitMap bit_map;
	bit_map.create(SIZE_256);

	for (const OutlineCase &test : cases) {
		CAPTURE(test.shape);
		clear_all_bits(bit_map);
		for (const Rect2i &block : test.filled) {
			bit_map.set_bit_rect(block, true);
		}

		const Vector<Vector<Vector2>> polygons = bit_map.clip_opaque_to_polygons(test.clip);
		CHECK_MESSAGE(polygons.size() == test.points_per_polygon.size(), "The number of polygons differs.");
		for (int index = 0; index < MIN(polygons.size(), test.points_per_polygon.size()); index++) {
			CAPTURE(index);
			CHECK(polygons[index].size() == test.points_per_polygon[index]);
		}
	}
}

} // namespace TestBitMap
