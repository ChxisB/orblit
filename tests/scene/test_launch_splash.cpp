/**************************************************************************/
/*  test_launch_splash.cpp                                                */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_launch_splash)

#include "core/input/input_event.h"
#include "core/io/file_access.h"
#include "core/io/image.h"
#include "scene/resources/image_texture.h"
#include "scene/stage/stage.h"
#include "scene/stage/window.h"
#include "startup/launch_splash.h"
#include "tests/test_utils.h"

namespace TestLaunchSplash {

// Longer than any still screen lasts.
constexpr double ONE_SCREEN = 10.0;

// Loading the path finds this in the resource cache, so no file is needed.
static Ref<Texture2D> make_picture() {
	Ref<ImageTexture> picture = ImageTexture::create_from_image(Image::create_empty(4, 4, false, Image::FORMAT_RGBA8));
	picture->set_path("res://startup_screen.res", true);
	return picture;
}

// Without Theora video inside, this still loads as a video.
static String make_broken_video() {
	const String path = TestUtils::get_temp_path("broken_screen.ogv");
	FileAccess::open(path, FileAccess::WRITE)->store_string("not a video");
	return path;
}

static void press_space() {
	Ref<InputEventKey> key;
	key.instantiate();
	key->set_keycode(Key::SPACE);
	key->set_pressed(true);
	Stage::get_singleton()->get_root()->push_input(key);
}

static void click(MouseButton in_button, int in_device_arg) {
	Ref<InputEventMouseButton> button;
	button.instantiate();
	button->set_button_index(in_button);
	button->set_device(in_device_arg);
	button->set_pressed(true);
	Stage::get_singleton()->get_root()->push_input(button);
}

static LaunchSplash *show_screens(Entity *in_main_scene, const PackedStringArray &in_entries) {
	LaunchSplash *splash = heap_new(LaunchSplash(in_main_scene, in_entries));
	Stage::get_singleton()->get_root()->add_child(splash);
	return splash;
}

TEST_CASE("[Stage][LaunchSplash] The Orblit screen, each entry, then the main scene") {
	const Ref<Texture2D> picture = make_picture();
	Entity *main_scene = heap_new(Entity);
	LaunchSplash *splash = show_screens(main_scene, { picture->get_path() });

	CHECK(splash->get_screen().is_empty());
	CHECK_FALSE(main_scene->is_inside_stage());

	splash->advance(ONE_SCREEN);
	CHECK(splash->get_screen() == picture->get_path());
	CHECK_FALSE(main_scene->is_inside_stage());

	splash->advance(ONE_SCREEN);
	CHECK(Stage::get_singleton()->get_current_scene() == main_scene);
	CHECK(main_scene->is_inside_stage());

	heap_delete(main_scene);
}

TEST_CASE("[Stage][LaunchSplash] A screen fades in, holds and fades out") {
	const Ref<Texture2D> picture = make_picture();
	Entity *main_scene = heap_new(Entity);
	// The Orblit screen is not the last one here, so the main scene does not hold the fade out.
	LaunchSplash *splash = show_screens(main_scene, { picture->get_path() });

	CHECK(splash->get_opacity() == doctest::Approx(0.0));
	splash->advance(0.4);
	CHECK(splash->get_opacity() == doctest::Approx(0.5));
	splash->advance(1.0);
	CHECK(splash->get_opacity() == doctest::Approx(1.0));
	splash->advance(1.25);
	CHECK(splash->get_opacity() == doctest::Approx(0.5));

	heap_delete(splash);
}

// The Orblit screen is the last one. Its first 0.9 seconds end the fade in, which enters the main scene.
static LaunchSplash *show_warm_screen(Entity *in_main_scene) {
	LaunchSplash *splash = show_screens(in_main_scene, {});
	splash->advance(0.9);
	return splash;
}

static void run_quiet_frames(LaunchSplash *in_splash, int in_count) {
	for (int i = 0; i < in_count; i++) {
		in_splash->advance(0.016);
	}
}

TEST_CASE("[Stage][LaunchSplash] The main scene enters paused behind the last opaque screen") {
	Entity *main_scene = heap_new(Entity);
	LaunchSplash *splash = show_screens(main_scene, {});
	splash->advance(0.4);
	CHECK_FALSE(main_scene->is_inside_stage());

	splash->advance(0.5);
	CHECK(Stage::get_singleton()->get_current_scene() == main_scene);
	CHECK(Stage::get_singleton()->is_paused());
	CHECK(splash->get_opacity() == doctest::Approx(1.0));

	run_quiet_frames(splash, 4);
	splash->advance(ONE_SCREEN);
	CHECK_FALSE(Stage::get_singleton()->is_paused());
	CHECK(Stage::get_singleton()->get_current_scene() == main_scene);

	heap_delete(main_scene);
}

TEST_CASE("[Stage][LaunchSplash] Slow frames hold the screen opaque until the limit") {
	Entity *main_scene = heap_new(Entity);
	LaunchSplash *splash = show_warm_screen(main_scene);

	for (int i = 0; i < 29; i++) {
		splash->advance(0.1);
	}
	CHECK(splash->get_opacity() == doctest::Approx(1.0));
	CHECK(Stage::get_singleton()->is_paused());

	// Two more steps, so the sum of the 0.1 steps cannot stop short of the limit.
	splash->advance(0.1);
	splash->advance(0.1);
	CHECK(splash->get_opacity() < 1.0);

	splash->advance(ONE_SCREEN);
	heap_delete(main_scene);
}

TEST_CASE("[Stage][LaunchSplash] Four quick frames in a row end the wait") {
	Entity *main_scene = heap_new(Entity);
	LaunchSplash *splash = show_warm_screen(main_scene);

	run_quiet_frames(splash, 3);
	splash->advance(0.1);
	run_quiet_frames(splash, 3);
	splash->advance(1.6);
	CHECK(splash->get_opacity() == doctest::Approx(1.0));

	run_quiet_frames(splash, 3);
	CHECK(splash->get_opacity() == doctest::Approx(1.0));
	run_quiet_frames(splash, 1);
	CHECK(splash->get_opacity() < 1.0);

	splash->advance(ONE_SCREEN);
	heap_delete(main_scene);
}

TEST_CASE("[Stage][LaunchSplash] A pause the game had set is kept") {
	Stage::get_singleton()->set_pause(true);
	Entity *main_scene = heap_new(Entity);
	LaunchSplash *splash = show_warm_screen(main_scene);

	splash->advance(ONE_SCREEN);
	CHECK(Stage::get_singleton()->is_paused());

	Stage::get_singleton()->set_pause(false);
	heap_delete(main_scene);
}

TEST_CASE("[Stage][LaunchSplash] Quitting while the scene warms gives the pause back") {
	Entity *main_scene = heap_new(Entity);
	LaunchSplash *splash = show_warm_screen(main_scene);
	CHECK(Stage::get_singleton()->is_paused());

	heap_delete(splash);
	CHECK_FALSE(Stage::get_singleton()->is_paused());
	heap_delete(main_scene);
}

TEST_CASE("[Stage][LaunchSplash] A key skips an author's screen, not the Orblit screen") {
	const Ref<Texture2D> picture = make_picture();
	Entity *main_scene = heap_new(Entity);
	LaunchSplash *splash = show_screens(main_scene, { picture->get_path() });

	press_space();
	CHECK(splash->get_screen().is_empty());
	CHECK_FALSE(main_scene->is_inside_stage());

	splash->advance(ONE_SCREEN);
	press_space();
	CHECK(main_scene->is_inside_stage());

	heap_delete(main_scene);
}

TEST_CASE("[Stage][LaunchSplash] A scroll or a made-up click skips nothing") {
	const Ref<Texture2D> picture = make_picture();
	Entity *main_scene = heap_new(Entity);
	LaunchSplash *splash = show_screens(main_scene, { picture->get_path() });
	splash->advance(ONE_SCREEN);

	click(MouseButton::WHEEL_DOWN, 0);
	// The engine makes this one up from a tap, which arrives as well.
	click(MouseButton::LEFT, InputEvent::DEVICE_ID_EMULATION);
	CHECK_FALSE(main_scene->is_inside_stage());

	click(MouseButton::LEFT, 0);
	CHECK(main_scene->is_inside_stage());

	heap_delete(main_scene);
}

TEST_CASE("[Stage][LaunchSplash] An entry that cannot be opened is passed over") {
	const Ref<Texture2D> picture = make_picture();
	Entity *main_scene = heap_new(Entity);
	MUTE_ERROR_PRINTING;
	LaunchSplash *splash = show_screens(main_scene, { "res://no_such_screen.png", "res://no_such_screen.ogv", make_broken_video(), picture->get_path() });
	splash->advance(ONE_SCREEN);
	UNMUTE_ERROR_PRINTING;
	CHECK(splash->get_screen() == picture->get_path());

	heap_delete(splash);
}

TEST_CASE("[Stage][LaunchSplash] A scene the game chose itself is kept") {
	Entity *main_scene = heap_new(Entity);
	const ObjectID main_scene_id = main_scene->get_instance_id();
	Entity *chosen = heap_new(Entity);
	LaunchSplash *splash = show_screens(main_scene, {});
	Stage::get_singleton()->add_current_scene(chosen);

	splash->advance(ONE_SCREEN);
	CHECK(Stage::get_singleton()->get_current_scene() == chosen);
	CHECK(ObjectRegistry::get_instance(main_scene_id) == nullptr);

	heap_delete(chosen);
}

TEST_CASE("[Stage][LaunchSplash] A scene change still to come is kept") {
	Entity *main_scene = heap_new(Entity);
	const ObjectID main_scene_id = main_scene->get_instance_id();
	Entity *chosen = heap_new(Entity);
	LaunchSplash *splash = show_screens(main_scene, {});
	Stage::get_singleton()->change_scene_to_entity(chosen);

	splash->advance(ONE_SCREEN);
	CHECK(ObjectRegistry::get_instance(main_scene_id) == nullptr);
	Stage::get_singleton()->process(0);
	CHECK(Stage::get_singleton()->get_current_scene() == chosen);

	heap_delete(chosen);
}

TEST_CASE("[Stage][LaunchSplash] Quitting early frees the main scene") {
	Entity *main_scene = heap_new(Entity);
	const ObjectID main_scene_id = main_scene->get_instance_id();

	heap_delete(show_screens(main_scene, {}));
	CHECK(ObjectRegistry::get_instance(main_scene_id) == nullptr);
}

} // namespace TestLaunchSplash
