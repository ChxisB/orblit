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
#include "systems/audio/audio_driver.h"
#include "systems/audio/audio_system.h"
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
		// Saving an area reads the audio buses, and these tests start no audio.
		if (AudioSystem::get_singleton() == nullptr) {
			AudioDriverManager::initialize(AudioDriverManager::get_driver_count() - 1);
			AudioSystem *audio = heap_new(AudioSystem);
			audio->init();
		}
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

TEST_CASE("[Stage][ProjectTemplate] Dark cellar hunts, counts fuses and lights the lamps") {
	Written written("dark_cellar");
	for (const char *action : { "interact", "torch" }) {
		InputMap::get_singleton()->add_action(action);
	}
	Ref<Script> script = written.scene->get_entity(EntityPath("Rules"))->get_script();
	REQUIRE(script.is_valid());
	CHECK(String(Dictionary(JSON::parse_string(script->call("get_document"))).get("error", "")) == "");

	Stage *stage = Stage::get_singleton();
	stage->get_root()->add_child(written.scene);
	const auto at = [&written](const char *in_path) { return written.scene->get_entity(EntityPath(in_path)); };
	const auto text = [&at](const char *in_label) { return String(at(in_label)->get("text")); };
	const auto where = [&at](const char *in_path) { return Vector3(at(in_path)->get("global_position")); };
	const auto step = [stage]() {
		MessageQueue::get_singleton()->flush();
		stage->physics_process(1.0 / 60);
	};
	const Vector3 start = where("Player");
	const Vector3 lair = where("Listener");

	// The torch gives the player away, then standing still in the dark hides them.
	at("Player")->set("global_position", lair + Vector3(-3, 0, 0));
	step();
	CHECK(where("Listener").x < lair.x);
	at("Player/Camera/Torch")->set("visible", false);
	const Vector3 waiting = where("Listener");
	step();
	CHECK(where("Listener") == waiting);
	at("Player")->set("global_position", waiting + Vector3(-1, 0, 0));
	step();
	CHECK(where("Player").distance_to(start) < 0.5);
	CHECK(where("Listener").is_equal_approx(lair));
	CHECK(text("Screen/Message") == "It heard you. Back to the start.");

	Input::get_singleton()->action_press("torch");
	stage->process(1.0 / 60);
	CHECK(bool(at("Player/Camera/Torch")->get("visible")));

	Entity *use = at("Player/Camera/Use");
	use->emit_signal("interacted", at("Breakers"));
	CHECK(text("Screen/Message") == "It needs all three fuses.");

	// A fuse in front of the eyes is found by the interactor, prompt and all.
	at("Fuse 1")->set("global_position", where("Player/Camera") + Vector3(0, 0, 1.5));
	step();
	use->call("rescan");
	CHECK(String(use->call("get_prompt")) == "Take the fuse");
	use->call("press");
	CHECK(text("Screen/Objective") == "Fuses: 1 of 3");
	CHECK(at("Fuse 1")->is_queued_for_deletion());

	use->emit_signal("interacted", at("Fuse 2"));
	use->emit_signal("interacted", at("Fuse 3"));
	CHECK(text("Screen/Objective") == "Fuses: 3 of 3. Find the breakers.");
	use->emit_signal("interacted", at("Breakers"));
	CHECK(double(at("Flicker")->get("light_energy")) == doctest::Approx(2.5));
	CHECK(double(at("Lamp 2")->get("light_energy")) == doctest::Approx(2.5));
	CHECK(text("Screen/Message") == "The power is back. You made it out.");

	stage->get_root()->remove_child(written.scene);
}

// Adds a template's scene to the stage and reads it by path.
struct Playing {
	Written written;
	Stage *stage = Stage::get_singleton();

	Playing(const String &in_id_arg, const Vector<String> &in_actions) :
			written(in_id_arg) {
		for (const String &action : in_actions) {
			InputMap::get_singleton()->add_action(action);
		}
		Ref<Script> script = written.scene->get_entity(EntityPath("Rules"))->get_script();
		REQUIRE(script.is_valid());
		// A function that does not compile only reports when it is first called.
		CHECK(String(Dictionary(JSON::parse_string(script->call("get_document"))).get("error", "")) == "");
		stage->get_root()->add_child(written.scene);
	}

	~Playing() { stage->get_root()->remove_child(written.scene); }

	Entity *at(const char *in_path) const { return written.scene->get_entity(EntityPath(in_path)); }
	String text(const char *in_label) const { return at(in_label)->get("text"); }
	Vector3 where(const char *in_path) const { return at(in_path)->get("global_position"); }
	void step() const {
		MessageQueue::get_singleton()->flush();
		stage->physics_process(1.0 / 60);
	}
	void frame() const { stage->process(1.0 / 60); }
};

TEST_CASE("[Stage][ProjectTemplate] Drone yard takes bites, shoots drones and swaps views") {
	Playing yard("drone_yard", { "fire", "view", "restart" });
	yard.step();

	// A drone that reaches the player bites once and starts again from the ring.
	yard.at("Drone 1")->set("global_position", Vector3(0.5, 1.6, 0));
	yard.step();
	CHECK(yard.text("Screen/Health") == "Health: 4");
	CHECK(yard.where("Drone 1").length() > 10);

	yard.at("Drone 2")->set("global_position", yard.where("Player/Camera") + Vector3(0, 0, -6));
	Input::get_singleton()->action_press("fire");
	yard.step();
	Input::get_singleton()->action_release("fire");
	CHECK(yard.text("Screen/Score") == "Score: 1");
	CHECK(yard.where("Drone 2").length() > 10);

	Input::get_singleton()->action_press("view");
	yard.frame();
	CHECK(String(yard.at("Player/Views")->call("get_active_name")) == "Chase");
	CHECK(bool(yard.at("Player/Body")->get("visible")));
	CHECK(EntityPath(yard.at("Player/Input")->get("controller")) == EntityPath("../Views/Chase"));

	for (const char *drone : { "Drone 3", "Drone 4", "Drone 5", "Drone 6" }) {
		yard.at(drone)->set("global_position", Vector3(0.4, 1.6, 0.4));
	}
	yard.step();
	CHECK(yard.text("Screen/Health") == "Health: 0");
	CHECK(yard.text("Screen/Message").begins_with("Overrun"));
}

TEST_CASE("[Stage][ProjectTemplate] Drone yard for touch has sticks and buttons, and both samplers follow the view") {
	Playing yard("drone_yard_touch", { "fire", "view", "restart" });
	CHECK(count_class(yard.written.scene, "VirtualJoystick") == 2);
	CHECK(count_class(yard.written.scene, "TouchScreenButton") == 4);
	Input::get_singleton()->action_press("view");
	yard.frame();
	for (const char *sampler : { "Player/Input", "Player/Touch" }) {
		CHECK(EntityPath(yard.at(sampler)->get("controller")) == EntityPath("../Views/Chase"));
	}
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
