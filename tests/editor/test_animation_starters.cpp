/**************************************************************************/
/*  test_animation_starters.cpp                                           */
/**************************************************************************/

#include "tests/test_macros.h"
#include "tests/test_tools.h"

TEST_FORCE_LINK(test_animation_starters)

#ifdef TOOLS_ENABLED

#include "editor/animation/animation_starters.h"
#include "scene/planar/entity_planar.h"
#include "scene/spatial/entity_spatial.h"
#include "scene/spatial/light_spatial.h"

namespace TestAnimationStarters {

static float key(const Ref<Animation> &in_anim, int in_key) {
	return in_anim->track_get_key_value(0, in_key);
}

static float last_key(const Ref<Animation> &in_anim) {
	return key(in_anim, in_anim->track_get_key_count(0) - 1);
}

static String track(const Ref<Animation> &in_anim) {
	RETURN_VALUE_IF(in_anim.is_null() || in_anim->get_track_count() != 1, String());
	return String(in_anim->track_get_path(0));
}

static String takes(const Entity *in_node) {
	String taken;
	for (int i = 0; i < AnimationStarters::COUNT; i++) {
		const AnimationStarter starter = AnimationStarter(i);
		if (AnimationStarters::can_take(in_node, starter)) {
			taken += String(AnimationStarters::get_animation_name(starter)) + " ";
		}
	}
	return taken.strip_edges();
}

TEST_CASE("[Stage][Editor] An animation starter needs something it can move") {
	OmniLight3D *lamp = heap_new(OmniLight3D);
	Entity3D *spatial = heap_new(Entity3D);
	Entity2D *flat = heap_new(Entity2D);
	Entity *plain = heap_new(Entity);

	CHECK(takes(lamp) == "flicker fade_in swing bounce");
	CHECK(takes(spatial) == "swing bounce");
	CHECK(takes(flat) == "flicker fade_in swing bounce");
	CHECK(takes(plain) == "");
	// Nothing selected is asked about on every selection change.
	ErrorDetector errors;
	CHECK(takes(nullptr) == "");
	CHECK_FALSE(errors.has_error);
	CHECK(AnimationStarters::make(plain, ".", AnimationStarter::SWING).is_null());

	heap_delete(plain);
	heap_delete(flat);
	heap_delete(spatial);
	heap_delete(lamp);
}

TEST_CASE("[Stage][Editor] A light's starters work from its own brightness") {
	OmniLight3D *lamp = heap_new(OmniLight3D);
	lamp->set_param(Light3D::PARAM_ENERGY, 2.0);

	const Ref<Animation> flicker = AnimationStarters::make(lamp, "Lamp", AnimationStarter::FLICKER);
	CHECK(track(flicker) == "Lamp:light_energy");
	CHECK(flicker->get_loop_mode() == Animation::LOOP_LINEAR);
	CHECK(key(flicker, 0) == doctest::Approx(2.0));
	CHECK(key(flicker, 1) < 2.0);
	CHECK(last_key(flicker) == doctest::Approx(2.0));

	const Ref<Animation> fade = AnimationStarters::make(lamp, "Lamp", AnimationStarter::FADE_IN);
	CHECK(track(fade) == "Lamp:light_energy");
	CHECK(fade->get_loop_mode() == Animation::LOOP_NONE);
	CHECK(key(fade, 0) == doctest::Approx(0.0));
	CHECK(last_key(fade) == doctest::Approx(2.0));

	heap_delete(lamp);
}

TEST_CASE("[Stage][Editor] A 3D node swings and bounces around where it stands") {
	Entity3D *sign = heap_new(Entity3D);
	sign->set_position(Vector3(0, 3, 0));

	const Ref<Animation> swing = AnimationStarters::make(sign, "Sign", AnimationStarter::SWING);
	CHECK(track(swing) == "Sign:rotation:z");
	CHECK(key(swing, 0) == doctest::Approx(0.0));
	CHECK(key(swing, 1) == doctest::Approx(0.3));
	CHECK(key(swing, 2) == doctest::Approx(-0.3));

	const Ref<Animation> bounce = AnimationStarters::make(sign, "Sign", AnimationStarter::BOUNCE);
	CHECK(track(bounce) == "Sign:position:y");
	CHECK(key(bounce, 0) == doctest::Approx(3.0));
	CHECK(key(bounce, 1) == doctest::Approx(3.5));
	CHECK(last_key(bounce) == doctest::Approx(3.0));

	heap_delete(sign);
}

TEST_CASE("[Stage][Editor] A 2D item fades through its colour and bounces upward") {
	Entity2D *badge = heap_new(Entity2D);
	badge->set_position(Vector2(0, 100));

	const Ref<Animation> fade = AnimationStarters::make(badge, "Badge", AnimationStarter::FADE_IN);
	CHECK(track(fade) == "Badge:modulate:a");
	CHECK(key(fade, 0) == doctest::Approx(0.0));
	CHECK(last_key(fade) == doctest::Approx(1.0));

	CHECK(track(AnimationStarters::make(badge, "Badge", AnimationStarter::SWING)) == "Badge:rotation");

	const Ref<Animation> bounce = AnimationStarters::make(badge, "Badge", AnimationStarter::BOUNCE);
	CHECK(track(bounce) == "Badge:position:y");
	CHECK(key(bounce, 1) == doctest::Approx(60.0));

	heap_delete(badge);
}

TEST_CASE("[Stage][Editor] A starter's reset holds the value the node has now") {
	Entity3D *sign = heap_new(Entity3D);
	sign->set_position(Vector3(0, 3, 0));

	const Ref<Animation> bounce = AnimationStarters::make(sign, "Sign", AnimationStarter::BOUNCE);
	const Ref<Animation> reset = AnimationStarters::make_reset(sign, bounce);
	CHECK(reset->get_name() == "RESET");
	CHECK(track(reset) == "Sign:position:y");
	CHECK(reset->track_get_key_count(0) == 1);
	CHECK(key(reset, 0) == doctest::Approx(3.0));
	MUTE_ERROR_PRINTING
	CHECK(AnimationStarters::make_reset(sign, Ref<Animation>()).is_null());
	UNMUTE_ERROR_PRINTING

	heap_delete(sign);
}

TEST_CASE("[Stage][Editor] A reset that is there keeps its values and takes new tracks") {
	Entity3D *sign = heap_new(Entity3D);
	sign->set_position(Vector3(0, 3, 0));
	const Ref<Animation> bounce = AnimationStarters::make(sign, "Sign", AnimationStarter::BOUNCE);
	const Ref<Animation> held = AnimationStarters::make_reset(sign, bounce);

	sign->set_position(Vector3(0, 5, 0));
	const Ref<Animation> swing = AnimationStarters::make(sign, "Sign", AnimationStarter::SWING);
	const Ref<Animation> merged = AnimationStarters::merge_reset(held, AnimationStarters::make_reset(sign, swing));
	CHECK(merged->get_track_count() == 2);
	CHECK(key(merged, 0) == doctest::Approx(3.0));
	CHECK(held->get_track_count() == 1);

	const Ref<Animation> again = AnimationStarters::merge_reset(merged, AnimationStarters::make_reset(sign, bounce));
	CHECK(again->get_track_count() == 2);
	CHECK(key(again, 0) == doctest::Approx(3.0));

	heap_delete(sign);
}

} //namespace TestAnimationStarters

#endif // TOOLS_ENABLED
