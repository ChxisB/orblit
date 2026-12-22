/**************************************************************************/
/*  test_animation_player_rules.cpp                                       */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_animation_player_rules)

#ifdef TOOLS_ENABLED

#include "editor/animation/animation_player_rules.h"

namespace TestAnimationPlayerRules {

using namespace AnimationPlayerRules;

// Three value keys at 0.2, 0.5 and 1.0 on one track, a second track with a key at 0.8 and a bezier key at 0.3.
static Ref<Animation> make_animation() {
	Ref<Animation> anim;
	anim.instantiate();
	anim->set_length(2.0);
	const int first = anim->add_track(Animation::TYPE_VALUE);
	for (double time : { 0.2, 0.5, 1.0 }) {
		anim->track_insert_key(first, time, 1.0);
	}
	const int second = anim->add_track(Animation::TYPE_VALUE);
	anim->track_insert_key(second, 0.8, 1.0);
	const int curve = anim->add_track(Animation::TYPE_BEZIER);
	anim->bezier_track_insert_key(curve, 0.3, 1.0, Vector2(), Vector2());
	return anim;
}

TEST_CASE("[Editor][AnimationPlayerRules] Library prefix and bare name") {
	CHECK(get_library_prefix("walk") == "");
	CHECK(get_library_prefix("moves/walk") == "moves/");
	CHECK(get_bare_name("walk") == "walk");
	CHECK(get_bare_name("moves/walk") == "walk");
	CHECK(get_path_prefix("") == "");
	CHECK(get_path_prefix("moves") == "moves/");
}

TEST_CASE("[Editor][AnimationPlayerRules] A new name skips the taken ones") {
	const auto taken_none = [](const String &) { return false; };
	CHECK(get_new_name("new_animation", "", taken_none) == "new_animation");

	const auto taken_two = [](const String &in_name) {
		return in_name == "moves/new_animation" || in_name == "moves/new_animation_2";
	};
	CHECK(get_new_name("new_animation", "moves/", taken_two) == "new_animation_3");
	CHECK(get_new_name("new_animation", "", taken_two) == "new_animation");
}

TEST_CASE("[Editor][AnimationPlayerRules] A copy name counts up a trailing number") {
	const auto taken_none = [](const String &) { return false; };
	CHECK(get_copy_name("walk", taken_none) == "walk_2");
	CHECK(get_copy_name("walk_4", taken_none) == "walk_4");
	CHECK(get_copy_name("moves/walk_4", taken_none) == "walk_4");

	const auto taken = [](const String &in_name) { return in_name == "walk_2" || in_name == "walk_3"; };
	CHECK(get_copy_name("walk", taken) == "walk_4");
	CHECK(get_copy_name("walk_2", taken) == "walk_4");
	// A part after the last underscore that is not a number stays in the stem.
	CHECK(get_copy_name("walk_fast", taken_none) == "walk_fast_2");
}

TEST_CASE("[Editor][AnimationPlayerRules] The nearest key follows the direction") {
	const Ref<Animation> anim = make_animation();
	KeySearch search;
	search.time = 0.5;

	CHECK(get_nearest_key_time(**anim, Vector<int>(), search) == doctest::Approx(0.8));
	search.backward = true;
	CHECK(get_nearest_key_time(**anim, Vector<int>(), search) == doctest::Approx(0.3));

	// Past the last key forward stops at the end of the animation, and backward at zero.
	search.time = 1.5;
	search.backward = false;
	CHECK(get_nearest_key_time(**anim, Vector<int>(), search) == doctest::Approx(2.0));
	search.time = 0.1;
	search.backward = true;
	CHECK(get_nearest_key_time(**anim, Vector<int>(), search) == doctest::Approx(0.0));
}

TEST_CASE("[Editor][AnimationPlayerRules] The nearest key can be limited to tracks") {
	const Ref<Animation> anim = make_animation();
	KeySearch search;
	search.time = 0.5;

	Vector<int> only_second;
	only_second.push_back(1);
	CHECK(get_nearest_key_time(**anim, only_second, search) == doctest::Approx(0.8));
	search.backward = true;
	CHECK(get_nearest_key_time(**anim, only_second, search) == doctest::Approx(0.0));

	search.bezier_only = true;
	CHECK(get_nearest_key_time(**anim, Vector<int>(), search) == doctest::Approx(0.3));
	CHECK(get_nearest_key_time(**anim, only_second, search) == doctest::Approx(0.0));
}

TEST_CASE("[Editor][AnimationPlayerRules] The seek position stays inside the animation") {
	CHECK(get_seek_position(2.0, 5.0, 10.0, 0.0) == doctest::Approx(1.0));
	CHECK(get_seek_position(2.0, 5.0, 10.0, 0.25) == doctest::Approx(1.0));
	CHECK(get_seek_position(2.0, 5.1, 10.0, 0.25) == doctest::Approx(1.0));
	CHECK(get_seek_position(2.0, 6.0, 10.0, 0.5) == doctest::Approx(1.0));
	CHECK(get_seek_position(2.0, -3.0, 10.0, 0.0) == doctest::Approx(0.0));
	// The end is left out, so a linear loop never wraps to its start.
	const double end = get_seek_position(2.0, 12.0, 10.0, 0.0);
	CHECK(end < 2.0);
	CHECK(end == doctest::Approx(2.0));
}

TEST_CASE("[Editor][AnimationPlayerRules] Onion captures and fades") {
	CHECK(get_capture_count(true, false, 3, false) == 3);
	CHECK(get_capture_count(true, true, 3, false) == 6);
	CHECK(get_capture_count(false, true, 2, true) == 3);
	CHECK(get_capture_count(true, true, 1, true) == 3);

	const LocalVector<float> past = get_onion_alphas(true, false, 2);
	REQUIRE(past.size() == 2);
	CHECK(past[0] == doctest::Approx(1.0f / 3));
	CHECK(past[1] == doctest::Approx(2.0f / 3));

	const LocalVector<float> both = get_onion_alphas(true, true, 1);
	REQUIRE(both.size() == 2);
	CHECK(both[0] == doctest::Approx(0.5f));
	CHECK(both[1] == doctest::Approx(0.5f));

	const LocalVector<float> future = get_onion_alphas(false, true, 3);
	REQUIRE(future.size() == 3);
	CHECK(future[0] == doctest::Approx(0.75f));
	CHECK(future[2] == doctest::Approx(0.25f));
	CHECK(get_onion_alphas(true, true, 2).size() == get_capture_count(true, true, 2, false));
}

TEST_CASE("[Editor][AnimationPlayerRules] Calm canvas state hides the helpers") {
	Dictionary state;
	state["show_origin"] = true;
	state["show_grid"] = true;
	state["show_rulers"] = true;
	state["zoom"] = 2.5;
	state["gizmos"] = true;

	const Dictionary calm = get_calm_canvas_state(state, false);
	for (const char *key : { "show_origin", "show_grid", "show_rulers", "show_guides", "show_helpers", "show_zoom_control", "show_edit_locks" }) {
		CHECK(calm[key] == Variant(false));
	}
	CHECK(calm["grid_visibility"] == Variant(2));
	CHECK(calm["show_transformation_gizmos"] == Variant(false));
	// The rest of the state passes through, and the saved state is not changed.
	CHECK(calm["zoom"] == Variant(2.5));
	CHECK(state["show_origin"] == Variant(true));

	CHECK(get_calm_canvas_state(state, true)["show_transformation_gizmos"] == Variant(true));
}

TEST_CASE("[Editor][AnimationPlayerRules] Calm spatial state changes the four viewports") {
	Array views;
	for (int i = 0; i < 4; i++) {
		Dictionary view;
		view["use_environment"] = true;
		view["gizmos"] = true;
		view["information"] = true;
		view["name"] = i;
		views.push_back(view);
	}
	Dictionary state;
	state["show_grid"] = true;
	state["show_origin"] = true;
	state["viewports"] = views;

	const Dictionary calm = get_calm_spatial_state(state, false);
	CHECK(calm["show_grid"] == Variant(false));
	const Array calm_views = calm["viewports"];
	REQUIRE(calm_views.size() == 4);
	for (int i = 0; i < 4; i++) {
		const Dictionary view = calm_views[i];
		CHECK(view["use_environment"] == Variant(false));
		CHECK(view["gizmos"] == Variant(false));
		CHECK(view["doppler"] == Variant(false));
		CHECK(view["name"] == Variant(i));
	}
	const Dictionary saved_view = ((Array)state["viewports"])[0];
	CHECK(saved_view["gizmos"] == Variant(true));

	const Array kept = get_calm_spatial_state(state, true)["viewports"];
	CHECK(((Dictionary)kept[1])["gizmos"] == Variant(true));
}

} //namespace TestAnimationPlayerRules

#endif // TOOLS_ENABLED
