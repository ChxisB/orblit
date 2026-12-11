/**************************************************************************/
/*  test_editor_property_rules.cpp                                        */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_editor_property_rules)

#ifdef TOOLS_ENABLED

#include "editor/inspector/editor_property_rules.h"

namespace TestEditorPropertyRules {

using namespace EditorPropertyRules;

TEST_CASE("[Editor][PropertyRules] Flag options take their bit from the position unless a value is given") {
	const Vector<FlagOption> flags = parse_flag_options({ "Alpha", "Beta:4", " ", "Zero:0", "Delta" });

	REQUIRE(flags.size() == 3);
	CHECK(flags[0].name == "Alpha");
	CHECK(flags[0].value == 1);
	CHECK(flags[1].name == "Beta");
	CHECK(flags[1].value == 4);
	CHECK(flags[2].name == "Delta");
	CHECK(flags[2].value == (1u << 4));
}

TEST_CASE("[Editor][PropertyRules] Enum options that share a value become one choice") {
	const Vector<EnumChoice> choices = group_enum_options({ "A", "B:5", "C", "D:5" });

	REQUIRE(choices.size() == 3);
	CHECK(choices[0].label == "A");
	CHECK(choices[0].value == 0);
	CHECK(choices[1].label == "B, D");
	CHECK(choices[1].value == 5);
	CHECK(choices[2].label == "C");
	CHECK(choices[2].value == 6);
}

TEST_CASE("[Editor][PropertyRules] A path property checks the drag type and the dropped paths") {
	SUBCASE("drag types") {
		CHECK(accepts_path_drag_type("files", false));
		CHECK_FALSE(accepts_path_drag_type("files", true));
		CHECK(accepts_path_drag_type("files_and_dirs", true));
		CHECK_FALSE(accepts_path_drag_type("files_and_dirs", false));
	}

	SUBCASE("folders") {
		CHECK(can_drop_paths({ "res://a" }, true, {}));
		CHECK(can_drop_paths({ "res://a/", "res://b/" }, true, {}));
		CHECK_FALSE(can_drop_paths({ "res://a/", "res://b" }, true, {}));
	}

	SUBCASE("files") {
		const Vector<String> extensions = { "*.png", "*.jpg" };
		CHECK(can_drop_paths({ "res://a.png" }, false, extensions));
		CHECK(can_drop_paths({ "res://b.jpg", "res://c.gif" }, false, extensions));
		CHECK_FALSE(can_drop_paths({ "res://a.gif" }, false, extensions));
		CHECK_FALSE(can_drop_paths({}, false, extensions));
	}
}

TEST_CASE("[Editor][PropertyRules] Clicking a layer cell flips it or replaces the mask") {
	CHECK(toggle_layer_cell(0b0100, 1, false) == 0b0110);
	CHECK(toggle_layer_cell(0b0110, 1, false) == 0b0100);
	CHECK(toggle_layer_cell(0b0100, 1, true) == 0b0010);
	CHECK(toggle_layer_cell(0b0010, 1, true) == 0xFFFFFFFDu);
	CHECK(toggle_layer_cell(0, 31, true) == 0x80000000u);
}

TEST_CASE("[Editor][PropertyRules] The layers grid folds into rows only when it is expanded") {
	const Size2 size(200, 40);

	SUBCASE("a folded grid stops at the first row of blocks") {
		const LayersGridLayout layout = layout_layers_grid(size, 4, 32, false);
		CHECK(layout.cells.size() == 16);
		CHECK(layout.laid_out == 16);
		CHECK(layout.expansion_rows == 1);
		CHECK(layout.cells[0] == Rect2(4, 3, 16, 16));
		CHECK(layout.cells[8] == Rect2(75, 3, 16, 16));
		CHECK(layout.arrow_position == Point2(142, 36));
	}

	SUBCASE("an expanded grid starts a new row of blocks") {
		const LayersGridLayout layout = layout_layers_grid(size, 4, 32, true);
		CHECK(layout.cells.size() == 32);
		CHECK(layout.laid_out == 32);
		CHECK(layout.expansion_rows == 1);
		CHECK(layout.cells[16] == Rect2(4, 40, 16, 16));
		CHECK(layout.arrow_position == Point2(142, 36));
	}

	SUBCASE("a grid that fits has no expansion and the arrow follows the last cell") {
		const LayersGridLayout layout = layout_layers_grid(size, 4, 8, false);
		CHECK(layout.cells.size() == 8);
		CHECK(layout.expansion_rows == 0);
		CHECK(layout.arrow_position == Point2(71, 36));
	}
}

TEST_CASE("[Editor][PropertyRules] Dragging an easing exponent moves it on a log scale") {
	CHECK(drag_easing_exponent(1, 0, false) == doctest::Approx(1));
	CHECK(drag_easing_exponent(2, 20, false) == doctest::Approx(4));
	CHECK(drag_easing_exponent(2, 20, true) == doctest::Approx(1));
	CHECK(drag_easing_exponent(-2, 20, false) == doctest::Approx(-4));
	CHECK(drag_easing_exponent(0, 5, false) == doctest::Approx(0.00001));
	CHECK(drag_easing_exponent(1'000'000, 100, false) == doctest::Approx(1'000'000));
	CHECK(drag_easing_exponent(-1'000'000, 100, false) == doctest::Approx(-1'000'000));
}

TEST_CASE("[Editor][PropertyRules] Small easing exponents show more decimals") {
	CHECK(get_easing_decimals(0.05f) == 4);
	CHECK(get_easing_decimals(-0.05f) == 4);
	CHECK(get_easing_decimals(0.1f) == 3);
	CHECK(get_easing_decimals(0.5f) == 3);
	CHECK(get_easing_decimals(1) == 2);
	CHECK(get_easing_decimals(5) == 2);
	CHECK(get_easing_decimals(10) == 1);
	CHECK(get_easing_decimals(50) == 1);
}

TEST_CASE("[Editor][PropertyRules] The easing curve is sampled top down and can be mirrored") {
	const Size2 size(100, 50);

	SUBCASE("a linear exponent gives a straight line") {
		const Vector<Point2> points = sample_easing_curve(1, false, size, 4);
		REQUIRE(points.size() == 5);
		CHECK(points[0].is_equal_approx(Point2(0, 50)));
		CHECK(points[1].is_equal_approx(Point2(25, 37.5)));
		CHECK(points[4].is_equal_approx(Point2(100, 0)));
	}

	SUBCASE("the flip mirrors the x axis") {
		const Vector<Point2> points = sample_easing_curve(1, true, size, 4);
		REQUIRE(points.size() == 5);
		CHECK(points[0].is_equal_approx(Point2(100, 50)));
		CHECK(points[4].is_equal_approx(Point2(0, 0)));
	}
}

TEST_CASE("[Editor][PropertyRules] A range hint lists min, max, step and flags") {
	SUBCASE("full range") {
		const EditorPropertyRangeHint hint = parse_range_hint(PROPERTY_HINT_RANGE, "-5,10,0.5,or_greater,suffix:m", 0.01);
		CHECK(hint.min == -5);
		CHECK(hint.max == 10);
		CHECK(hint.step == 0.5);
		CHECK(hint.or_greater);
		CHECK_FALSE(hint.or_less);
		CHECK_FALSE(hint.hide_control);
		CHECK(hint.suffix == " m");
	}

	SUBCASE("a flag in the third slice keeps the default step") {
		const EditorPropertyRangeHint hint = parse_range_hint(PROPERTY_HINT_RANGE, "0,1,exp,hide_control,prefer_slider,or_less", 0.25);
		CHECK(hint.step == 0.25);
		CHECK(hint.exp_range);
		CHECK(hint.hide_control);
		CHECK(hint.prefer_slider);
		CHECK(hint.or_less);
		CHECK_FALSE(hint.or_greater);
	}

	SUBCASE("a hint of another kind only reads units") {
		const EditorPropertyRangeHint hint = parse_range_hint(PROPERTY_HINT_NONE, "suffix:px", 1, true);
		CHECK(hint.suffix == " px");
		CHECK(hint.step == 1);
		CHECK(hint.or_less);
		CHECK(hint.or_greater);
		CHECK_FALSE(hint.hide_control);
	}

	SUBCASE("degrees add a suffix when none is given") {
		const EditorPropertyRangeHint radians = parse_range_hint(PROPERTY_HINT_RANGE, "0,6.28,0.01,radians_as_degrees", 0.01);
		CHECK(radians.radians_as_degrees);
		CHECK(radians.suffix == U"\u00B0");

		const EditorPropertyRangeHint degrees = parse_range_hint(PROPERTY_HINT_RANGE, "0,360,1,degrees", 0.01);
		CHECK_FALSE(degrees.radians_as_degrees);
		CHECK(degrees.suffix == U"\u00B0");

		const EditorPropertyRangeHint named = parse_range_hint(PROPERTY_HINT_RANGE, "0,360,1,degrees,suffix:deg", 0.01);
		CHECK(named.suffix == " deg");
	}

	SUBCASE("bad hints fall back to the defaults") {
		MUTE_ERROR_PRINTING;
		const EditorPropertyRangeHint missing = parse_range_hint(PROPERTY_HINT_RANGE, "7", 0.5);
		CHECK(missing.min == 0);
		CHECK(missing.max == 0);
		CHECK(missing.step == 0.5);

		const EditorPropertyRangeHint zero_step = parse_range_hint(PROPERTY_HINT_RANGE, "0,1,0", 0.5);
		UNMUTE_ERROR_PRINTING;
		CHECK(zero_step.max == 1);
		CHECK(zero_step.step == 0);
	}
}

TEST_CASE("[Editor][PropertyRules] A quaternion round trips through Euler degrees") {
	const Vector3 degrees(10, 20, 30);
	const Quaternion quaternion = euler_degrees_to_quaternion(degrees);

	CHECK(quaternion_to_euler_degrees(quaternion).is_equal_approx(degrees));
	CHECK(quaternion_to_euler_degrees(Quaternion()).is_equal_approx(Vector3()));
	CHECK(quaternion_to_euler_degrees(quaternion * 3.0f).is_equal_approx(degrees));
}

TEST_CASE("[Editor][PropertyRules] A color tooltip shows two decimals per channel") {
	const Color color(1, 0.5, 0.25, 0.75);

	CHECK(format_color_tooltip(color, true) == "R: 1.00\nG: 0.50\nB: 0.25\nA: 0.75");
	CHECK(format_color_tooltip(color, false) == "R: 1.00\nG: 0.50\nB: 0.25");
}

} // namespace TestEditorPropertyRules

#endif // TOOLS_ENABLED
