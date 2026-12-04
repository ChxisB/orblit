/**************************************************************************/
/*  test_color.cpp                                                        */
/**************************************************************************/

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_color)

#include "core/math/color.h"

namespace TestColor {

void expect_color(const Color &in_actual, const Color &in_expected, const char *in_label) {
	CHECK_MESSAGE(in_actual.is_equal_approx(in_expected), vformat("%s: got %s, expected %s.", in_label, String(in_actual), String(in_expected)));
}

TEST_CASE("[Color] Every constructor reads the same blue") {
	constexpr Color blue(0.25098, 0.376471, 1, 0.501961);

	expect_color(Color::html("#4060ff80"), blue, "HTML code");
	expect_color(Color::hex(0x4060ff80), blue, "32 bit number");
	expect_color(Color::hex64(0x4040'6060'ffff'8080), blue, "64 bit number");

	// A broken HTML code falls back to the default color and logs an error.
	MUTE_ERROR_PRINTING;
	const Color broken = Color::html("invalid");
	UNMUTE_ERROR_PRINTING;
	expect_color(broken, Color(), "invalid HTML code");

	expect_color(Color::from_hsv(120 / 360.0, 1, 1, 0.25), Color(0, 1, 0, 0.25), "hue, saturation and value");
}

TEST_CASE("[Color] Operators work per channel, alpha included") {
	constexpr Color blue(0.2, 0.2, 1);
	constexpr Color dark_red(0.3, 0.1, 0.1);

	// Channels may go negative, and alpha may pass 1.
	expect_color(blue + dark_red, Color(0.5, 0.3, 1.1, 2), "addition");
	expect_color(blue - dark_red, Color(-0.1, 0.1, 0.9, 0), "subtraction");
	expect_color(blue * 2, Color(0.4, 0.4, 2, 2), "scaling up");
	expect_color(blue / 2, Color(0.1, 0.1, 0.5, 0.5), "scaling down");
	expect_color(blue * dark_red, Color(0.06, 0.02, 0.1), "channel product");
	expect_color(blue / dark_red, Color(0.666667, 2, 10), "channel quotient");
	// Unlike invert(), negation flips the alpha channel too.
	expect_color(-blue, Color(0.8, 0.8, 0, 0), "negation");
}

TEST_CASE("[Color] Different colors hash differently") {
	const Color red(1, 0, 0, 1);
	const Color yellow(1, 1, 0, 1);

	CHECK(red.hash() != yellow.hash());
}

TEST_CASE("[Color] Hue, saturation and value of a dark blue") {
	constexpr Color dark_blue(0, 0, 0.5, 0.4);

	CHECK_MESSAGE(dark_blue.get_h() == doctest::Approx(240.0f / 360.0f), "Hue of blue is 240 degrees, stored as a fraction of a turn.");
	CHECK_MESSAGE(dark_blue.get_s() == doctest::Approx(1.0f), "A pure blue is fully saturated.");
	CHECK_MESSAGE(dark_blue.get_v() == doctest::Approx(0.5f), "Value is the largest channel.");
}

TEST_CASE("[Color] Packed numbers and text") {
	constexpr Color cyan(0, 1, 1);
	constexpr Color clear_cyan(0, 1, 1, 0);

	CHECK(cyan.to_html() == "00ffffff");
	CHECK(clear_cyan.to_html() == "00ffff00");

	// Each packing puts a different channel in the top bits.
	CHECK_MESSAGE(cyan.to_argb32() == 0xff00ffff, "ARGB 32 bit.");
	CHECK_MESSAGE(cyan.to_abgr32() == 0xffffff00, "ABGR 32 bit.");
	CHECK_MESSAGE(cyan.to_rgba32() == 0x00ffffff, "RGBA 32 bit.");
	CHECK_MESSAGE(cyan.to_argb64() == 0xffff'0000'ffff'ffff, "ARGB 64 bit.");
	CHECK_MESSAGE(cyan.to_abgr64() == 0xffff'ffff'ffff'0000, "ABGR 64 bit.");
	CHECK_MESSAGE(cyan.to_rgba64() == 0x0000'ffff'ffff'ffff, "RGBA 64 bit.");

	CHECK(String(cyan) == "(0.0, 1.0, 1.0, 1.0)");
}

TEST_CASE("[Color] Linear and sRGB conversion") {
	constexpr Color srgb(0.35, 0.5, 0.6, 0.7);
	const Color linear = srgb.srgb_to_linear();
	const Color encoded = srgb.linear_to_srgb();

	// Alpha never changes. Only the three color channels follow the transfer curve.
	expect_color(linear, Color(0.100481, 0.214041, 0.318547, 0.7), "sRGB to linear");
	expect_color(encoded, Color(0.62621, 0.735357, 0.797738, 0.7), "linear to sRGB");
	expect_color(linear.linear_to_srgb(), srgb, "round trip from sRGB");
	expect_color(encoded.srgb_to_linear(), srgb, "round trip from linear");

	constexpr Color white(1, 1, 1, 1);
	CHECK_MESSAGE(white.srgb_to_linear() == white, "White stays exactly white going to linear.");
	CHECK_MESSAGE(white.linear_to_srgb() == white, "White stays exactly white going to sRGB.");
}

TEST_CASE("[Color] Named colors") {
	expect_color(Color::named("red"), Color::hex(0xFF0000FF), "red");

	// Names are normalized, so case, spaces and underscores do not matter.
	expect_color(Color::named("white_smoke"), Color::hex(0xF5F5F5FF), "white_smoke");
	expect_color(Color::named("Slate Blue"), Color::hex(0x6A5ACDFF), "Slate Blue");

	MUTE_ERROR_PRINTING;
	const Color unknown = Color::named("doesn't exist");
	UNMUTE_ERROR_PRINTING;
	expect_color(unknown, Color(), "unknown name falls back to the default color");
}

TEST_CASE("[Color] HTML code validation") {
	CHECK_MESSAGE(Color::html_is_valid("#4080ff"), "The leading # is allowed.");
	CHECK_MESSAGE(Color::html_is_valid("4080ff"), "The leading # is optional.");
	CHECK_FALSE_MESSAGE(Color::html_is_valid("12345"), "Five digits are not a color.");
	CHECK_FALSE_MESSAGE(Color::html_is_valid("#fuf"), "Only hexadecimal digits are allowed.");
}

TEST_CASE("[Color] Inverted, lightened, darkened and mixed colors") {
	expect_color(Color(0, 0, 1, 0.4).inverted(), Color(1, 1, 0, 0.4), "inverted keeps alpha");

	constexpr Color purple(0.5, 0.2, 0.5, 0.25);
	expect_color(purple.lightened(0.2), Color(0.6, 0.36, 0.6, 0.25), "lightened");
	expect_color(purple.darkened(0.2), Color(0.4, 0.16, 0.4, 0.25), "darkened");

	constexpr Color red(1, 0, 0, 0.2);
	constexpr Color yellow(1, 1, 0, 0.8);
	expect_color(red.lerp(yellow, 0.5), Color(1, 0.5, 0, 0.5), "halfway from red to yellow is orange");
}

} // namespace TestColor
