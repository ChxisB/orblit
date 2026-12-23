/**************************************************************************/
/*  test_animation_track_rules.cpp                                        */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_animation_track_rules)

#ifdef TOOLS_ENABLED

#include "editor/animation/animation_track_rules.h"

namespace TestAnimationTrackRules {

using namespace AnimationTrackRules;

TEST_CASE("[Editor] Only value, blend shape and transform tracks interpolate") {
	CHECK(has_interpolation(Animation::TYPE_VALUE));
	CHECK(has_interpolation(Animation::TYPE_BLEND_SHAPE));
	CHECK(has_interpolation(Animation::TYPE_POSITION_3D));
	CHECK(has_interpolation(Animation::TYPE_ROTATION_3D));
	CHECK(has_interpolation(Animation::TYPE_SCALE_3D));
	CHECK_FALSE(has_interpolation(Animation::TYPE_METHOD));
	CHECK_FALSE(has_interpolation(Animation::TYPE_BEZIER));
	CHECK_FALSE(has_interpolation(Animation::TYPE_AUDIO));
	CHECK_FALSE(has_interpolation(Animation::TYPE_ANIMATION));
}

TEST_CASE("[Editor] The interpolation menu order round-trips with the enum") {
	for (int type = 0; type < 7; type++) {
		const Animation::InterpolationType original = Animation::InterpolationType(type);
		CHECK(get_interpolation_for_menu_index(get_interpolation_menu_index(original)) == original);
	}
	// Makima sits next to cubic in the menu.
	CHECK(get_interpolation_menu_index(Animation::INTERPOLATION_MAKIMA) == 3);
	CHECK(get_interpolation_for_menu_index(3) == Animation::INTERPOLATION_MAKIMA);
	CHECK(get_interpolation_for_menu_index(0) == Animation::INTERPOLATION_NEAREST);
	CHECK(get_interpolation_for_menu_index(6) == Animation::INTERPOLATION_MAKIMA_ANGLE);
}

TEST_CASE("[Editor] A method key reads as a call") {
	Dictionary key;
	CHECK(format_method_call(key) == "()");

	key["method"] = StringName("jump");
	CHECK(format_method_call(key) == "jump()");

	Array args;
	args.push_back(3);
	args.push_back(String("up"));
	key["args"] = args;
	CHECK(format_method_call(key) == "jump(3, \"up\")");
}

TEST_CASE("[Editor] A track group is named by the node path alone") {
	CHECK(get_track_group_path(EntityPath("Player/Arm:rotation")) == "Player/Arm");
	CHECK(get_track_group_path(EntityPath("Player/Arm")) == "Player/Arm");
}

TEST_CASE("[Editor] An unknown handle mode reads as its number") {
	CHECK(get_handle_mode_label(17) == "17");
	CHECK(get_handle_mode_label(Animation::HANDLE_MODE_LINEAR) == TTR("Linear", "Bezier Handle Mode"));
}

TEST_CASE("[Editor] An audio stream label falls back through file, name and class") {
	CHECK(get_stream_label(Ref<Resource>()) == "null");

	Ref<Resource> named;
	named.instantiate();
	CHECK(get_stream_label(named) == "Resource");
	named->set_name("Footstep");
	CHECK(get_stream_label(named) == "Footstep");
}

TEST_CASE("[Editor] Only tracks that hold a property value can be reset") {
	CHECK(is_resettable(Animation::TYPE_VALUE));
	CHECK(is_resettable(Animation::TYPE_BEZIER));
	CHECK(is_resettable(Animation::TYPE_BLEND_SHAPE));
	CHECK(is_resettable(Animation::TYPE_POSITION_3D));
	CHECK(is_resettable(Animation::TYPE_ROTATION_3D));
	CHECK(is_resettable(Animation::TYPE_SCALE_3D));
	CHECK_FALSE(is_resettable(Animation::TYPE_METHOD));
	CHECK_FALSE(is_resettable(Animation::TYPE_AUDIO));
	CHECK_FALSE(is_resettable(Animation::TYPE_ANIMATION));
}

TEST_CASE("[Editor] The copy dialog names the track type except for value tracks") {
	CHECK(get_copy_dialog_type_label(Animation::TYPE_POSITION_3D) == "Position");
	CHECK(get_copy_dialog_type_label(Animation::TYPE_METHOD) == "Methods");
	CHECK(get_copy_dialog_type_label(Animation::TYPE_VALUE).is_empty());
	CHECK(get_copy_dialog_type_label(Animation::TYPE_ANIMATION).is_empty());
}

} //namespace TestAnimationTrackRules

#endif
