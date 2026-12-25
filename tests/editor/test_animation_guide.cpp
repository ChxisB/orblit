/**************************************************************************/
/*  test_animation_guide.cpp                                              */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_animation_guide)

#ifdef TOOLS_ENABLED

#include "editor/animation/animation_track_editor.h"
#include "editor/animation/editor_animation_guide.h"
#include "scene/ui/button.h"

namespace TestAnimationGuide {

TEST_CASE("[Editor][AnimationGuide] The next step follows from what is missing") {
	Ref<Animation> animation;
	CHECK(EditorAnimationGuide::get_next_step(false, animation) == EditorAnimationGuide::STEP_PLAYER);
	CHECK(EditorAnimationGuide::get_next_step(true, animation) == EditorAnimationGuide::STEP_ANIMATION);

	animation.instantiate();
	CHECK(EditorAnimationGuide::get_next_step(true, animation) == EditorAnimationGuide::STEP_TRACK);

	const int track = animation->add_track(Animation::TYPE_VALUE);
	CHECK(EditorAnimationGuide::get_next_step(true, animation) == EditorAnimationGuide::STEP_POSES);

	animation->track_insert_key(track, 0.0, 0.0);
	CHECK(EditorAnimationGuide::get_next_step(true, animation) == EditorAnimationGuide::STEP_POSES);

	animation->track_insert_key(track, 0.5, 1.0);
	CHECK(EditorAnimationGuide::get_next_step(true, animation) == EditorAnimationGuide::STEP_DONE);
}

TEST_CASE("[Editor][AnimationGuide] The card offers the next step as its button") {
	EditorAnimationGuide *guide = heap_new(EditorAnimationGuide);

	guide->show_step(EditorAnimationGuide::STEP_PLAYER, true);
	CHECK(guide->is_visible());
	CHECK(guide->get_button()->get_text() == "Add animation player");
	CHECK_FALSE(guide->get_button()->is_disabled());

	guide->show_step(EditorAnimationGuide::STEP_PLAYER, false);
	CHECK(guide->get_button()->is_disabled());
	CHECK(guide->get_note() == "Open or create a scene first.");

	guide->show_step(EditorAnimationGuide::STEP_ANIMATION, true);
	CHECK(guide->get_button()->get_text() == "New animation");

	guide->show_step(EditorAnimationGuide::STEP_ANIMATION, false);
	CHECK(guide->get_button()->is_disabled());
	CHECK(guide->get_note() == "This player's animations are read-only.");

	guide->show_step(EditorAnimationGuide::STEP_TRACK, true);
	CHECK(guide->get_button()->get_text() == "Add something to move");

	guide->show_step(EditorAnimationGuide::STEP_POSES, true);
	CHECK_FALSE(guide->is_visible());

	heap_delete(guide);
}

TEST_CASE("[Editor][AnimationGuide] A track row names its setting in plain words") {
	CHECK(AnimationTrackEdit::get_property_label("Sprite2D", "modulate") == "Tint");
	CHECK(AnimationTrackEdit::get_property_label("Sprite2D", "modulate:a") == U"Tint · A");
	CHECK(AnimationTrackEdit::get_property_label("Entity2D", "position") == "Position");
	CHECK(AnimationTrackEdit::get_property_label("MeshInstance3D", "surface_material_override/glow_color") == "Glow Color");
	CHECK(AnimationTrackEdit::get_property_label("Entity2D", "") == "");
}

} // namespace TestAnimationGuide

#endif // TOOLS_ENABLED
