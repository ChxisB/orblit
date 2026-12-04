/**************************************************************************/
/*  test_scene_transition.cpp                                             */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_scene_transition)

#include "core/io/file_access.h"
#include "core/io/resource_loader.h"
#include "core/io/resource_saver.h"
#include "core/os/os.h"
#include "scene/resources/placeholder_textures.h"
#include "scene/resources/prefab.h"
#include "scene/stage/scene_transition.h"
#include "scene/stage/scene_transition_shader.h"
#include "scene/stage/stage.h"
#include "scene/stage/window.h"
#include "systems/rendering/shader_language.h"
#include "systems/rendering/shader_types.h"
#include "tests/signal_watcher.h"
#include "tests/test_utils.h"

namespace TestSceneTransition {

// A transition one second long, in the root so it outlives any scene it swaps.
struct Rig {
	SceneTransition *transition = heap_new(SceneTransition);

	Rig() {
		transition->set_duration(1.0f);
		transition->set_transition(Tween::TRANS_LINEAR);
		Stage::get_singleton()->get_root()->add_child(transition);
	}

	~Rig() { heap_delete(transition); }

	// Loads run on a worker thread, so the test polls with no time passing until the load ends.
	bool wait_for_load() const {
		for (int i = 0; i < 5000 && transition->is_loading(); i++) {
			transition->step(0.0f);
			OS::get_singleton()->delay_usec(1000);
		}
		return !transition->is_loading();
	}
};

String save_scene(const String &in_file, const String &in_name_arg) {
	Entity *scene = heap_new(Entity);
	scene->set_name(in_name_arg);
	Ref<Prefab> prefab;
	prefab.instantiate();
	REQUIRE(prefab->pack(scene) == OK);
	heap_delete(scene);

	const String path = TestUtils::get_temp_path(in_file);
	REQUIRE(ResourceSaver::save(prefab, path) == OK);
	return path;
}

TEST_CASE("[Stage][SceneTransition] A new transition is idle and clear") {
	Rig rig;
	CHECK_FALSE(rig.transition->is_transitioning());
	CHECK_FALSE(rig.transition->is_loading());
	CHECK(rig.transition->get_cover() == doctest::Approx(0.0f));
}

TEST_CASE("[Stage][SceneTransition] The cover ramps up over the duration, then the covered signal fires") {
	Rig rig;
	SIGNAL_WATCH(rig.transition, CACHED_NAME("covered"));
	REQUIRE(rig.transition->change_scene_to_file(save_scene("transition_ramp.oscn", "Ramp")) == OK);
	CHECK(rig.transition->is_transitioning());

	rig.transition->step(0.5f);
	CHECK(rig.transition->get_cover() == doctest::Approx(0.5f));
	SIGNAL_CHECK_FALSE(CACHED_NAME("covered"));

	rig.transition->step(0.5f);
	CHECK(rig.transition->get_cover() == doctest::Approx(1.0f));
	Array signal_args = { {} };
	SIGNAL_CHECK(CACHED_NAME("covered"), signal_args);
	SIGNAL_UNWATCH(rig.transition, CACHED_NAME("covered"));

	rig.wait_for_load();
	Stage::get_singleton()->process(0);
	Stage::get_singleton()->unload_current_scene();
}

TEST_CASE("[Stage][SceneTransition] The ease shapes the cover") {
	Rig rig;
	rig.transition->set_transition(Tween::TRANS_QUAD);
	rig.transition->set_ease(Tween::EASE_IN);
	REQUIRE(rig.transition->change_scene_to_file(save_scene("transition_ease.oscn", "Ease")) == OK);

	rig.transition->step(0.5f);
	CHECK(rig.transition->get_cover() == doctest::Approx(0.25f));

	rig.transition->step(0.5f);
	rig.wait_for_load();
	Stage::get_singleton()->process(0);
	Stage::get_singleton()->unload_current_scene();
}

TEST_CASE("[Stage][SceneTransition] A second change is refused while one runs") {
	Rig rig;
	const String path = save_scene("transition_busy.oscn", "Busy");
	REQUIRE(rig.transition->change_scene_to_file(path) == OK);
	MUTE_ERROR_PRINTING;
	CHECK(rig.transition->change_scene_to_file(path) == ERR_BUSY);
	UNMUTE_ERROR_PRINTING;

	rig.transition->step(1.0f);
	rig.wait_for_load();
	Stage::get_singleton()->process(0);
	Stage::get_singleton()->unload_current_scene();
}

TEST_CASE("[Stage][SceneTransition] A missing file is refused and the screen stays clear") {
	Rig rig;
	MUTE_ERROR_PRINTING;
	CHECK(rig.transition->change_scene_to_file("user://no_such_scene.oscn") != OK);
	UNMUTE_ERROR_PRINTING;
	CHECK_FALSE(rig.transition->is_transitioning());
	CHECK(rig.transition->get_cover() == doctest::Approx(0.0f));
}

TEST_CASE("[Stage][SceneTransition] A file that fails to load reveals the screen and emits failed") {
	Rig rig;
	const String path = TestUtils::get_temp_path("transition_broken.oscn");
	Ref<FileAccess> file = FileAccess::open(path, FileAccess::WRITE);
	REQUIRE(file.is_valid());
	file->store_string("this is not a scene");
	file.unref();

	SIGNAL_WATCH(rig.transition, CACHED_NAME("failed"));
	MUTE_ERROR_PRINTING;
	REQUIRE(rig.transition->change_scene_to_file(path) == OK);
	rig.transition->step(1.0f);
	CHECK(rig.wait_for_load());
	UNMUTE_ERROR_PRINTING;

	Array signal_args = { { path } };
	SIGNAL_CHECK(CACHED_NAME("failed"), signal_args);
	SIGNAL_UNWATCH(rig.transition, CACHED_NAME("failed"));
	CHECK_FALSE(Stage::get_singleton()->is_scene_change_pending());

	rig.transition->step(1.0f);
	CHECK_FALSE(rig.transition->is_transitioning());
	CHECK(rig.transition->get_cover() == doctest::Approx(0.0f));
}

TEST_CASE("[Stage][SceneTransition] The scene swaps while covered and the reveal follows") {
	Rig rig;
	SIGNAL_WATCH(rig.transition, CACHED_NAME("revealed"));
	REQUIRE(rig.transition->change_scene_to_file(save_scene("transition_swap.oscn", "Next")) == OK);
	rig.transition->step(1.0f);
	REQUIRE(rig.wait_for_load());
	CHECK(rig.transition->get_load_progress() == doctest::Approx(1.0f));
	CHECK(rig.transition->get_cover() == doctest::Approx(1.0f));
	CHECK(Stage::get_singleton()->is_scene_change_pending());

	Stage::get_singleton()->process(0);
	REQUIRE(Stage::get_singleton()->get_current_scene() != nullptr);
	CHECK(Stage::get_singleton()->get_current_scene()->get_name() == "Next");

	// The step after the swap starts the reveal, and the cover falls as it runs.
	rig.transition->step(0.0f);
	rig.transition->step(0.25f);
	CHECK(rig.transition->get_cover() == doctest::Approx(0.75f));
	SIGNAL_CHECK_FALSE(CACHED_NAME("revealed"));

	rig.transition->step(0.75f);
	CHECK(rig.transition->get_cover() == doctest::Approx(0.0f));
	CHECK_FALSE(rig.transition->is_transitioning());
	Array signal_args = { {} };
	SIGNAL_CHECK(CACHED_NAME("revealed"), signal_args);
	SIGNAL_UNWATCH(rig.transition, CACHED_NAME("revealed"));

	Stage::get_singleton()->unload_current_scene();
}

TEST_CASE("[Stage][SceneTransition] A transition inside the current scene is refused") {
	Rig rig;
	Stage::get_singleton()->get_root()->remove_child(rig.transition);
	Entity *scene = heap_new(Entity);
	scene->add_child(rig.transition);
	Stage::get_singleton()->get_root()->add_child(scene);
	Stage::get_singleton()->set_current_scene(scene);

	const String path = save_scene("transition_inside.oscn", "Inside");
	MUTE_ERROR_PRINTING;
	CHECK(rig.transition->change_scene_to_file(path) == ERR_UNCONFIGURED);
	UNMUTE_ERROR_PRINTING;
	CHECK_FALSE(rig.transition->is_transitioning());

	scene->remove_child(rig.transition);
	Stage::get_singleton()->set_current_scene(nullptr);
	heap_delete(scene);
	Stage::get_singleton()->get_root()->add_child(rig.transition);
}

TEST_CASE("[Stage][SceneTransition] Reload needs a current scene") {
	Rig rig;
	MUTE_ERROR_PRINTING;
	CHECK(rig.transition->reload_current_scene() == ERR_UNCONFIGURED);
	UNMUTE_ERROR_PRINTING;
}

TEST_CASE("[Stage][SceneTransition] Reload refuses a scene that was not loaded from a file") {
	Rig rig;
	Entity *scene = heap_new(Entity);
	Stage::get_singleton()->get_root()->add_child(scene);
	Stage::get_singleton()->set_current_scene(scene);

	MUTE_ERROR_PRINTING;
	CHECK(rig.transition->reload_current_scene() == ERR_UNCONFIGURED);
	UNMUTE_ERROR_PRINTING;
	CHECK_FALSE(rig.transition->is_transitioning());

	Stage::get_singleton()->set_current_scene(nullptr);
	Stage::get_singleton()->get_root()->remove_child(scene);
	heap_delete(scene);
}

TEST_CASE("[Stage][SceneTransition] A preloaded scene is ready when the cover closes") {
	Rig rig;
	const String path = save_scene("transition_preload.oscn", "Preloaded");
	REQUIRE(rig.transition->preload_scene(path) == OK);
	for (int i = 0; i < 5000 && ResourceLoader::load_threaded_get_status(path) == ResourceLoader::THREAD_LOAD_IN_PROGRESS; i++) {
		OS::get_singleton()->delay_usec(1000);
	}

	REQUIRE(rig.transition->change_scene_to_file(path) == OK);
	rig.transition->step(1.0f);
	rig.transition->step(0.0f);
	CHECK_FALSE(rig.transition->is_loading());
	CHECK(rig.transition->get_load_progress() == doctest::Approx(1.0f));

	Stage::get_singleton()->process(0);
	REQUIRE(Stage::get_singleton()->get_current_scene() != nullptr);
	CHECK(Stage::get_singleton()->get_current_scene()->get_name() == "Preloaded");
	Stage::get_singleton()->unload_current_scene();
}

TEST_CASE("[Stage][SceneTransition] Leaving the stage mid-load collects the request") {
	Rig rig;
	const String path = save_scene("transition_leave.oscn", "Leave");
	REQUIRE(rig.transition->change_scene_to_file(path) == OK);
	rig.transition->step(1.0f);
	CHECK(rig.transition->is_loading());

	Stage::get_singleton()->get_root()->remove_child(rig.transition);
	CHECK_FALSE(rig.transition->is_transitioning());
	CHECK(ResourceLoader::load_threaded_get_status(path) == ResourceLoader::THREAD_LOAD_INVALID_RESOURCE);
}

TEST_CASE("[Stage][SceneTransition] A negative delta does not run the cover backwards") {
	Rig rig;
	REQUIRE(rig.transition->change_scene_to_file(save_scene("transition_negative.oscn", "Negative")) == OK);
	rig.transition->step(0.5f);
	rig.transition->step(-1.0f);
	CHECK(rig.transition->get_cover() == doctest::Approx(0.5f));

	rig.transition->step(0.5f);
	rig.wait_for_load();
	Stage::get_singleton()->process(0);
	Stage::get_singleton()->unload_current_scene();
}

TEST_CASE("[Stage][SceneTransition] The cover keeps running while the stage is paused") {
	Rig rig;
	CHECK(rig.transition->get_run_mode() == Entity::RUN_MODE_ALWAYS);
	Stage::get_singleton()->set_pause(true);
	CHECK(rig.transition->can_run());
	Stage::get_singleton()->set_pause(false);
}

TEST_CASE("[Stage][SceneTransition] A pattern turns the cover into a shader") {
	Rig rig;
	CHECK(rig.transition->get_pattern().is_null());
	Ref<Texture2D> pattern = heap_new(PlaceholderTexture2D);
	rig.transition->set_pattern(pattern);
	CHECK(rig.transition->get_pattern() == pattern);
}

TEST_CASE("[Stage][SceneTransition] The pattern shader compiles") {
	ShaderLanguage language;
	ShaderLanguage::ShaderCompileInfo info;
	info.functions = ShaderTypes::get_singleton()->get_functions(RenderingSystemEnums::SHADER_CANVAS_ITEM);
	info.render_modes = ShaderTypes::get_singleton()->get_modes(RenderingSystemEnums::SHADER_CANVAS_ITEM);
	info.shader_types = ShaderTypes::get_singleton()->get_types();

	CHECK_MESSAGE(language.compile(SceneTransitionShader::PATTERN, info) == OK, language.get_error_text());
}

} // namespace TestSceneTransition
