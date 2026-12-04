/**************************************************************************/
/*  test_animated_sprite_spatial.cpp                                      */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_animated_sprite_spatial)

#ifndef SPATIAL_DISABLED

#include "scene/resources/sprite_frames.h"
#include "scene/spatial/sprite_spatial.h"
#include "scene/stage/stage.h"
#include "scene/stage/window.h"

namespace TestAnimatedSprite3D {

TEST_CASE("[Stage][AnimatedSprite3D] A long frame after a short one is not skipped") {
	Ref<SpriteFrames> frames = heap_new(SpriteFrames);
	frames->set_animation_speed("default", 1.0);
	frames->add_frame("default", Ref<Texture2D>(), 0.01);
	frames->add_frame("default", Ref<Texture2D>(), 99.0);
	frames->add_frame("default", Ref<Texture2D>(), 1.0);

	AnimatedSprite3D *sprite = heap_new(AnimatedSprite3D);
	sprite->set_sprite_frames(frames);
	Stage::get_singleton()->get_root()->add_child(sprite);
	sprite->play("default");

	// The first frame ends after 0.01 s. The rest of the step belongs to the long frame.
	Stage::get_singleton()->process(0.5);

	CHECK(sprite->get_frame() == 1);
	CHECK(sprite->get_frame_progress() == doctest::Approx(0.49 / 99.0));

	heap_delete(sprite);
}

TEST_CASE("[Stage][AnimatedSprite3D] Ping pong turns around at the last frame") {
	Ref<SpriteFrames> frames = heap_new(SpriteFrames);
	frames->set_animation_speed("default", 1.0);
	frames->set_animation_loop_mode("default", SpriteFrames::LOOP_PINGPONG);
	for (int i = 0; i < 3; i++) {
		frames->add_frame("default", Ref<Texture2D>());
	}

	AnimatedSprite3D *sprite = heap_new(AnimatedSprite3D);
	sprite->set_sprite_frames(frames);
	Stage::get_singleton()->get_root()->add_child(sprite);
	sprite->play("default");
	Stage::get_singleton()->process(3.5);

	// The last frame plays once each way.
	CHECK(sprite->get_frame() == 2);
	CHECK(sprite->get_frame_progress() == doctest::Approx(0.5));
	CHECK(sprite->get_playing_speed() == -1.0);

	heap_delete(sprite);
}

TEST_CASE("[Stage][Sprite3D] Changing the columns keeps the frame's row and column") {
	Sprite3D *sprite = heap_new(Sprite3D);
	sprite->set_hframes(3);
	sprite->set_vframes(3);
	sprite->set_frame_coords(Vector2i(1, 1));

	sprite->set_hframes(2);
	CHECK(sprite->get_frame_coords() == Vector2i(1, 1));

	// The column is gone.
	sprite->set_hframes(1);
	CHECK(sprite->get_frame() == 0);

	heap_delete(sprite);
}

} // namespace TestAnimatedSprite3D

#endif // SPATIAL_DISABLED
