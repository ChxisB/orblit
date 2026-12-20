/**************************************************************************/
/*  test_editor_project_template.cpp                                      */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_editor_project_template)

#ifdef TOOLS_ENABLED

#include "core/config/project_settings.h"
#include "core/input/input.h"
#include "core/input/input_map.h"
#include "core/io/dir_access.h"
#include "core/io/json.h"
#include "core/io/resource_loader.h"
#include "core/object/message_queue.h"
#include "core/object/script_language.h"
#include "editor/project_manager/project_template.h"
#include "scene/resources/prefab.h"
#include "scene/stage/entity.h"
#include "scene/stage/stage.h"
#include "scene/stage/window.h"
#include "tests/test_utils.h"

namespace TestEditorProjectTemplate {

static int count_class(const Entity *in_node_arg, const StringName &in_class) {
	int total = in_node_arg->is_class(in_class) ? 1 : 0;
	for (int i = 0; i < in_node_arg->get_child_count(); i++) {
		total += count_class(in_node_arg->get_child(i), in_class);
	}
	return total;
}

// A scene written by a template, loaded back from its folder.
struct Written {
	String dir = TestUtils::get_temp_path("project_template");
	const String old_resource_path = TestProjectSettingsInternalsAccessor::resource_path();
	ProjectSettings::CustomMap settings;
	Entity *scene = nullptr;

	explicit Written(const String &in_id_arg) {
		DirAccess::make_dir_recursive_absolute(dir);
		REQUIRE(ProjectTemplates::apply(in_id_arg, dir, settings) == OK);
		TestProjectSettingsInternalsAccessor::resource_path() = dir;
		Ref<Prefab> prefab = ResourceLoader::load(dir.path_join("main.oscn"), "", ResourceFormatLoader::CACHE_MODE_IGNORE);
		REQUIRE(prefab.is_valid());
		scene = prefab->instantiate(Prefab::GEN_EDIT_STATE_DISABLED);
		REQUIRE(scene != nullptr);
	}

	~Written() {
		heap_delete(scene);
		DirAccess::remove_file_or_error(dir.path_join("main.oscn"));
		TestProjectSettingsInternalsAccessor::resource_path() = old_resource_path;
	}
};

TEST_CASE("[Editor][ProjectTemplate] The picker lists each template once, with a title and a blurb") {
	CHECK(ProjectTemplates::get_count() >= 5);
	for (int i = 0; i < ProjectTemplates::get_count(); i++) {
		const ProjectTemplates::Entry &entry = ProjectTemplates::get_entry(i);
		CHECK(String(entry.title).length() > 0);
		CHECK(String(entry.blurb).length() > 0);
		CHECK(ProjectTemplates::find_index(entry.id) == i);
	}
	CHECK(ProjectTemplates::find_index("nothing") == -1);
}

TEST_CASE("[Editor][ProjectTemplate] Every template saves a scene that loads, and names it the main scene") {
	for (int i = 0; i < ProjectTemplates::get_count(); i++) {
		Written written(ProjectTemplates::get_entry(i).id);
		CHECK(written.scene->get_child_count() > 0);
		CHECK(String(written.settings["application/run/main_scene"]) == "res://main.oscn");
	}
}

TEST_CASE("[Editor][ProjectTemplate] Empty 3D and Empty 2D hold a root and a camera") {
	{
		Written flat("empty_2d");
		CHECK(flat.scene->is_class("Entity2D"));
		CHECK(count_class(flat.scene, "Camera2D") == 1);
	}
	{
		Written deep("empty_3d");
		CHECK(deep.scene->is_class("Entity3D"));
		CHECK(count_class(deep.scene, "Camera3D") == 1);
	}
}

TEST_CASE("[Editor][ProjectTemplate] Third person holds a body, a boom, a camera and a controller, and reads the movement actions") {
	Written written("third_person");
	CHECK(count_class(written.scene, "CharacterBody3D") == 1);
	CHECK(count_class(written.scene, "CameraBoom3D") == 1);
	CHECK(count_class(written.scene, "ThirdPersonController3D") == 1);
	CHECK(count_class(written.scene, "DeviceSampler") == 1);
	CHECK(count_class(written.scene, "StaticBody3D") >= 2);

	for (const char *action : { "move_forward", "move_back", "move_left", "move_right", "jump", "sprint", "crouch" }) {
		CHECK(written.settings.has(String("input/") + action));
	}
}

TEST_CASE("[Editor][ProjectTemplate] First person holds a body, a camera on it and a controller aimed at that camera") {
	Written written("first_person");
	CHECK(count_class(written.scene, "CharacterBody3D") == 1);
	CHECK(count_class(written.scene, "FirstPersonController3D") == 1);
	CHECK(count_class(written.scene, "DeviceSampler") == 1);
	CHECK(count_class(written.scene, "Camera3D") == 1);
	CHECK(written.settings.has("input/move_forward"));
}

// Runs without the editor hint, so the scripts run as they do in a game.
TEST_CASE("[Stage][ProjectTemplate] Block island picks, places and breaks blocks") {
	Written written("block_island");
	for (const char *action : { "break_block", "place_block", "next_block" }) {
		InputMap::get_singleton()->add_action(action);
	}

	Ref<Script> script = written.scene->get_entity(EntityPath("Builder"))->get_script();
	REQUIRE(script.is_valid());
	// A function that does not compile only reports when it is first called.
	CHECK(String(Dictionary(JSON::parse_string(script->call("get_document"))).get("error", "")) == "");

	Entity *ray = written.scene->get_entity(EntityPath("Player/Camera/Ray"));
	ray->set("target_position", Vector3(0, -5, 0));
	Stage *stage = Stage::get_singleton();
	stage->get_root()->add_child(written.scene);

	Entity *island = written.scene->get_entity(EntityPath("Island"));
	const auto item_at = [island](int in_y) { return int(island->call("get_cell_item", Vector3i(0, in_y, 0))); };
	const auto step = [stage]() {
		// The island rebuilds its collision from a queued call.
		MessageQueue::get_singleton()->flush();
		stage->physics_process(1.0 / 60);
	};
	step();
	stage->process(1.0 / 60);
	step();
	REQUIRE(bool(ray->call("is_colliding")));
	const int ground = Math::floor(Vector3(ray->call("get_collision_point")).y - 0.5);
	REQUIRE(item_at(ground) >= 0);
	REQUIRE(item_at(ground + 1) == -1);

	// A press lasts the whole frame here, so each one is followed by one call.
	Input::get_singleton()->action_press("next_block");
	stage->process(1.0 / 60);
	CHECK(String(written.scene->get_entity(EntityPath("Screen/Block"))->get("text")) == "Soil");

	Input::get_singleton()->action_press("place_block");
	step();
	CHECK(item_at(ground + 1) == 1);

	// Breaking wins over placing when both are pressed.
	Input::get_singleton()->action_press("break_block");
	step();
	CHECK(item_at(ground + 1) == -1);
	CHECK(item_at(ground) >= 0);

	stage->get_root()->remove_child(written.scene);
}

TEST_CASE("[Editor][ProjectTemplate] An unknown id writes nothing") {
	ProjectSettings::CustomMap settings;
	MUTE_ERROR_PRINTING;
	CHECK(ProjectTemplates::apply("nothing", TestUtils::get_temp_path("none"), settings) == ERR_DOES_NOT_EXIST);
	UNMUTE_ERROR_PRINTING;
	CHECK(settings.is_empty());
}

} // namespace TestEditorProjectTemplate

#endif // TOOLS_ENABLED
