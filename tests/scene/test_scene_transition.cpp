/**************************************************************************/
/*  test_scene_transition.cpp                                             */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_scene_transition)

#include "core/io/file_access.h"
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
	SceneTransition *transition = memnew(SceneTransition);

	Rig() {
		transition->set_duration(1.0f);
		transition->set_transition(Tween::TRANS_LINEAR);
		Stage::get_singleton()->get_root()->add_child(transition);
	}

	~Rig() { memdelete(transition); }

	// Loads run on a worker thread, so the test polls with no time passing until the load ends.
	bool wait_for_load() const {
		for (int i = 0; i < 5000 && transition->is_loading(); i++) {
			transition->step(0.0f);
			OS::get_singleton()->delay_usec(1000);
		}
		return !transition->is_loading();
	}
};

String save_scene(const String &p_file, const String &p_name) {
	Entity *scene = memnew(Entity);
	scene->set_name(p_name);
	Ref<Prefab> prefab;
	prefab.instantiate();
	REQUIRE(prefab->pack(scene) == OK);
	memdelete(scene);

	const String path = TestUtils::get_temp_path(p_file);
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
	SIGNAL_WATCH(rig.transition, SNAME("covered"));
	REQUIRE(rig.transition->change_scene_to_file(save_scene("transition_ramp.oscn", "Ramp")) == OK);
	CHECK(rig.transition->is_transitioning());

	rig.transition->step(0.5f);
	CHECK(rig.transition->get_cover() == doctest::Approx(0.5f));
	SIGNAL_CHECK_FALSE(SNAME("covered"));

	rig.transition->step(0.5f);
	CHECK(rig.transition->get_cover() == doctest::Approx(1.0f));
	Array signal_args = { {} };
	SIGNAL_CHECK(SNAME("covered"), signal_args);
	SIGNAL_UNWATCH(rig.transition, SNAME("covered"));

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
	ERR_PRINT_OFF;
	CHECK(rig.transition->change_scene_to_file(path) == ERR_BUSY);
	ERR_PRINT_ON;

	rig.transition->step(1.0f);
	rig.wait_for_load();
	Stage::get_singleton()->process(0);
	Stage::get_singleton()->unload_current_scene();
}

TEST_CASE("[Stage][SceneTransition] A missing file is refused and the screen stays clear") {
	Rig rig;
	ERR_PRINT_OFF;
	CHECK(rig.transition->change_scene_to_file("user://no_such_scene.oscn") != OK);
	ERR_PRINT_ON;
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

	SIGNAL_WATCH(rig.transition, SNAME("failed"));
	ERR_PRINT_OFF;
	REQUIRE(rig.transition->change_scene_to_file(path) == OK);
	rig.transition->step(1.0f);
	CHECK(rig.wait_for_load());
	ERR_PRINT_ON;

	Array signal_args = { { path } };
	SIGNAL_CHECK(SNAME("failed"), signal_args);
	SIGNAL_UNWATCH(rig.transition, SNAME("failed"));
	CHECK_FALSE(Stage::get_singleton()->is_scene_change_pending());

	rig.transition->step(1.0f);
	CHECK_FALSE(rig.transition->is_transitioning());
	CHECK(rig.transition->get_cover() == doctest::Approx(0.0f));
}

TEST_CASE("[Stage][SceneTransition] The scene swaps while covered and the reveal follows") {
	Rig rig;
	SIGNAL_WATCH(rig.transition, SNAME("revealed"));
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
	SIGNAL_CHECK_FALSE(SNAME("revealed"));

	rig.transition->step(0.75f);
	CHECK(rig.transition->get_cover() == doctest::Approx(0.0f));
	CHECK_FALSE(rig.transition->is_transitioning());
	Array signal_args = { {} };
	SIGNAL_CHECK(SNAME("revealed"), signal_args);
	SIGNAL_UNWATCH(rig.transition, SNAME("revealed"));

	Stage::get_singleton()->unload_current_scene();
}

TEST_CASE("[Stage][SceneTransition] A transition inside the current scene is refused") {
	Rig rig;
	Stage::get_singleton()->get_root()->remove_child(rig.transition);
	Entity *scene = memnew(Entity);
	scene->add_child(rig.transition);
	Stage::get_singleton()->get_root()->add_child(scene);
	Stage::get_singleton()->set_current_scene(scene);

	const String path = save_scene("transition_inside.oscn", "Inside");
	ERR_PRINT_OFF;
	CHECK(rig.transition->change_scene_to_file(path) == ERR_UNCONFIGURED);
	ERR_PRINT_ON;
	CHECK_FALSE(rig.transition->is_transitioning());

	scene->remove_child(rig.transition);
	Stage::get_singleton()->set_current_scene(nullptr);
	memdelete(scene);
	Stage::get_singleton()->get_root()->add_child(rig.transition);
}

TEST_CASE("[Stage][SceneTransition] Reload needs a current scene") {
	Rig rig;
	ERR_PRINT_OFF;
	CHECK(rig.transition->reload_current_scene() == ERR_UNCONFIGURED);
	ERR_PRINT_ON;
}

TEST_CASE("[Stage][SceneTransition] A pattern turns the cover into a shader") {
	Rig rig;
	CHECK(rig.transition->get_pattern().is_null());
	Ref<Texture2D> pattern = memnew(PlaceholderTexture2D);
	rig.transition->set_pattern(pattern);
	CHECK(rig.transition->get_pattern() == pattern);
}

TEST_CASE("[Stage][SceneTransition] The pattern shader compiles") {
	ShaderLanguage language;
	ShaderLanguage::ShaderCompileInfo info;
	info.functions = ShaderTypes::get_singleton()->get_functions(RSE::SHADER_CANVAS_ITEM);
	info.render_modes = ShaderTypes::get_singleton()->get_modes(RSE::SHADER_CANVAS_ITEM);
	info.shader_types = ShaderTypes::get_singleton()->get_types();

	CHECK_MESSAGE(language.compile(SceneTransitionShader::PATTERN, info) == OK, language.get_error_text());
}

} // namespace TestSceneTransition
