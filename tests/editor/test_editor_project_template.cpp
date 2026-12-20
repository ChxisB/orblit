/**************************************************************************/
/*  test_editor_project_template.cpp                                      */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_editor_project_template)

#ifdef TOOLS_ENABLED

#include "core/config/engine.h"
#include "core/config/project_settings.h"
#include "core/input/input.h"
#include "core/input/input_map.h"
#include "core/io/dir_access.h"
#include "core/io/json.h"
#include "core/io/resource_loader.h"
#include "core/object/message_queue.h"
#include "core/object/script_language.h"
#include "core/os/os.h"
#include "editor/project_manager/project_template.h"
#include "scene/resources/prefab.h"
#include "scene/stage/entity.h"
#include "scene/stage/multiplayer_api.h"
#include "scene/stage/stage.h"
#include "scene/stage/window.h"
#include "systems/audio/audio_driver.h"
#include "systems/audio/audio_system.h"
#include "systems/physics_spatial/physics_system_spatial.h"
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
		DirAccess::remove_absolute(dir.path_join("main.oscn"));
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
	for (const char *action : { "break_block", "place_block", "next_block", "block_1", "block_2", "block_3", "block_4", "block_5", "block_6" }) {
		InputMap::get_singleton()->add_action(action);
	}
	// The graph reads the number keys through the singleton's name. The test runner leaves
	// that name pointing at nothing.
	Engine::get_singleton()->remove_singleton("Input");
	Engine::get_singleton()->add_singleton(Engine::Singleton("Input", Input::get_singleton()));

	Ref<Script> script = written.scene->get_entity(EntityPath("Builder"))->get_script();
	REQUIRE(script.is_valid());
	// A function that does not compile only reports when it is first called.
	CHECK(String(Dictionary(JSON::parse_string(script->call("get_document"))).get("error", "")) == "");

	Entity *ray = written.scene->get_entity(EntityPath("Player/Camera/Ray"));
	ray->set("target_position", Vector3(0, -5, 0));
	// Standing on the middle column, which is six blocks high.
	written.scene->get_entity(EntityPath("Player"))->set("position", Vector3(0.5, 6, 0.5));
	Stage *stage = Stage::get_singleton();
	stage->get_root()->add_child(written.scene);

	Entity *island = written.scene->get_entity(EntityPath("Island"));
	const auto item_at = [island](int in_x, int in_y) { return int(island->call("get_cell_item", Vector3i(in_x, in_y, 0))); };
	const auto step = [stage]() {
		// The island rebuilds its collision from a queued call.
		MessageQueue::get_singleton()->flush();
		stage->physics_process(1.0 / 60);
	};
	step();
	stage->process(1.0 / 60);
	step();
	REQUIRE(bool(ray->call("is_colliding")));
	REQUIRE(item_at(0, 5) >= 0);
	REQUIRE(item_at(0, 6) == -1);

	// The test never advances the frame counters, so a press stays new for the
	// rest of the case. Each check below allows for the presses before it.
	const Entity *marker = written.scene->get_entity(EntityPath("Screen/Hotbar/Chosen"));
	const float first = Vector2(marker->get("position")).x;
	const auto chosen = [&written]() { return String(written.scene->get_entity(EntityPath("Screen/Block"))->get("text")); };

	// A number key picks its block and moves the marker along the hotbar.
	Input::get_singleton()->action_press("block_3");
	stage->process(1.0 / 60);
	CHECK(chosen() == "Stone");
	CHECK(Vector2(marker->get("position")).x == doctest::Approx(first + 80));

	// Q takes the one after it.
	Input::get_singleton()->action_press("next_block");
	stage->process(1.0 / 60);
	CHECK(chosen() == "Sand");

	// Looking straight down, the block would land inside the player.
	Input::get_singleton()->action_press("place_block");
	step();
	CHECK(item_at(0, 6) == -1);

	// Looking a column over, there is room.
	ray->set("target_position", Vector3(3, -3.5, 0));
	step();
	CHECK(item_at(1, 6) == 3);

	// Breaking wins over placing when both are pressed.
	Input::get_singleton()->action_press("break_block");
	step();
	CHECK(item_at(1, 6) == -1);
	CHECK(item_at(1, 5) >= 0);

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

// Two machines in one stage, each with its own multiplayer, talking over the loopback.
struct TwoPlayers {
	Stage *stage = Stage::get_singleton();
	Written host_side{ "orb_rush" };
	Written guest_side{ "orb_rush" };

	TwoPlayers() {
		host_side.scene->set_name("HostSide");
		guest_side.scene->set_name("GuestSide");
		for (Written *side : { &host_side, &guest_side }) {
			stage->get_root()->add_child(side->scene);
		}
		// Each script makes its session's multiplayer the stage's own as it enters.
		// A game has one session, so here each side is then given back its own.
		stage->set_multiplayer(MultiplayerAPI::create_default_interface());
		for (Written *side : { &host_side, &guest_side }) {
			const EntityPath root = side->scene->get_path();
			Ref<MultiplayerAPI> own = side->scene->get_entity(EntityPath("Session"))->call("get_scene_multiplayer");
			stage->set_multiplayer(own, root);
		}
	}

	~TwoPlayers() {
		for (Written *side : { &host_side, &guest_side }) {
			const EntityPath root = side->scene->get_path();
			side->scene->get_entity(EntityPath("Session"))->call("leave");
			stage->get_root()->remove_child(side->scene);
			stage->set_multiplayer(Ref<MultiplayerAPI>(), root);
		}
	}

	// Runs frames until the test holds, or for two seconds.
	template <typename Test>
	bool run_until(const Test &in_holds) const {
		for (int i = 0; i < 400 && !in_holds(); i++) {
			MessageQueue::get_singleton()->flush();
			stage->physics_process(1.0 / 60);
			stage->process(1.0 / 60);
			OS::get_singleton()->delay_usec(5000);
		}
		return in_holds();
	}
};

TEST_CASE("[Stage][ProjectTemplate] Orb rush hosts, joins, seats both players and shares what happens") {
	TwoPlayers match;
	Entity *host = match.host_side.scene;
	Entity *guest = match.guest_side.scene;
	const auto state = [](Entity *in_side) { return int(in_side->get_entity(EntityPath("Session"))->call("get_state")); };
	const auto press = [](Entity *in_side, const char *in_button) {
		in_side->get_entity(EntityPath(in_button))->emit_signal(StringName("pressed"));
	};
	const auto at = [](Entity *in_side, const char *in_path) { return in_side->get_entity(EntityPath(in_path)); };

	press(host, "Screen/Lobby/Host");
	press(guest, "Screen/Lobby/Join");
	Entity *host_session = at(host, "Session");
	REQUIRE(match.run_until([&]() {
		const PackedInt32Array ids = host_session->call("get_player_ids");
		return state(guest) == 2 && ids.size() == 2 && bool(host_session->call("is_player_ready", ids[1]));
	}));
	CHECK(bool(at(host, "Screen/Lobby/Start")->get("visible")));
	CHECK_FALSE(bool(at(guest, "Screen/Lobby/Start")->get("visible")));

	press(host, "Screen/Lobby/Start");
	REQUIRE(match.run_until([&]() { return state(guest) == 3; }));
	const int guest_id = at(guest, "Session")->call("get_local_id");
	for (Entity *side : { host, guest }) {
		CHECK(at(side, "Players/Seat 1")->get_multiplayer_authority() == 1);
		CHECK(at(side, "Players/Seat 2")->get_multiplayer_authority() == guest_id);
		CHECK_FALSE(bool(at(side, "Players/Seat 3")->get("visible")));
	}
	CHECK(at(host, "Players/Seat 1/Walk")->get_run_mode() == Entity::RUN_MODE_INHERIT);
	CHECK(at(host, "Players/Seat 2/Walk")->get_run_mode() == Entity::RUN_MODE_DISABLED);
	CHECK(at(guest, "Players/Seat 2/Walk")->get_run_mode() == Entity::RUN_MODE_INHERIT);

	// The guest owns the second seat, so where it goes there shows up at the host.
	at(guest, "Players/Seat 2")->set("position", Vector3(3, 0.1, 3));
	CHECK(match.run_until([&]() {
		return Vector3(at(host, "Players/Seat 2")->get("position")).distance_to(Vector3(3, 0.1, 3)) < 0.5;
	}));

	// The host alone judges an orb as taken, and tells the guest.
	const Vector3 seat = at(host, "Players/Seat 2")->get("position");
	at(host, "Orbs/Orb 3")->set("position", seat + Vector3(0, 0.9, 0));
	CHECK(match.run_until([&]() { return String(at(guest, "Screen/Scores")->get("text")).contains("Player: 1"); }));
	CHECK(String(at(host, "Screen/Scores")->get("text")) == String(at(guest, "Screen/Scores")->get("text")));
	CHECK(Vector3(at(guest, "Orbs/Orb 3")->get("position")) == Vector3(at(host, "Orbs/Orb 3")->get("position")));
}

TEST_CASE("[Stage][ProjectTemplate] Car yard browses the cars, then drives the picked one") {
	Playing yard("car_yard", { "drive", "back", "reset", "paint", "drag", "move_left", "move_right", "move_forward", "move_back", "jump" });
	// A game names this test run's input once it exists. The test runner makes a new one for
	// each case and leaves the name pointing at nothing.
	Engine::get_singleton()->remove_singleton("Input");
	Engine::get_singleton()->add_singleton(Engine::Singleton("Input", Input::get_singleton()));
	Entity *cars = yard.at("Cars");
	CHECK(cars->get_child_count() == 24);
	const auto tap = [&](const char *in_action) {
		Input::get_singleton()->action_press(in_action);
		yard.frame();
		Input::get_singleton()->action_release(in_action);
		MessageQueue::get_singleton()->flush();
	};
	const auto shown = [&]() {
		int count = 0;
		int which = -1;
		for (int i = 0; i < cars->get_child_count(); i++) {
			if (bool(cars->get_child(i)->get("visible"))) {
				count++;
				which = i;
			}
		}
		CHECK(count == 1);
		return which;
	};
	CHECK(shown() == 0);
	CHECK(yard.text("Screen/Title").begins_with("1 of 24"));

	// Round from the first to the last, then on again.
	yard.at("Screen/Garage/Prev")->emit_signal(StringName("pressed"));
	CHECK(shown() == 23);
	CHECK(yard.text("Screen/Title").begins_with("24 of 24"));
	yard.at("Screen/Garage/Next")->emit_signal(StringName("pressed"));
	yard.at("Screen/Garage/Next")->emit_signal(StringName("pressed"));
	CHECK(shown() == 1);
	CHECK(yard.text("Screen/Specs").contains("kg"));

	const Ref<Resource> paint = cars->get_child(1)->get_child(0)->get("surface_material_override/0");
	REQUIRE(paint.is_valid());
	const Color before = paint->get("albedo_color");
	yard.at("Screen/Garage/Paint")->emit_signal(StringName("pressed"));
	CHECK(Color(paint->get("albedo_color")) != before);

	tap("drive");
	Entity *car = cars->get_child(1);
	CHECK_FALSE(bool(car->get("freeze")));
	CHECK(bool(yard.at("Chase")->get("current")));
	CHECK(bool(yard.at("Screen/Road")->get("visible")));
	const Vector3 start = car->get("global_position");
	CHECK(start.x == doctest::Approx(200));

	Input::get_singleton()->action_press("move_forward");
	PhysicsSystem3D *physics = PhysicsSystem3D::get_singleton();
	for (int i = 0; i < 240; i++) {
		physics->sync();
		physics->flush_queries();
		physics->end_sync();
		yard.step();
		physics->step(1.0 / 60);
		yard.frame();
	}
	const Vector3 reached = car->get("global_position");
	MESSAGE("The car reached ", reached, " after four seconds.");
	CHECK(reached.z > start.z + 8);
	CHECK(Math::abs(reached.x - start.x) < 3);
	CHECK(yard.text("Screen/Road/Speed").ends_with("km/h"));
	// The chase camera keeps behind it.
	CHECK(yard.where("Chase").z < reached.z - 2);
	Input::get_singleton()->action_release("move_forward");

	yard.at("Screen/Road/Back")->emit_signal(StringName("pressed"));
	CHECK(bool(car->get("freeze")));
	CHECK(Vector3(car->get("position")).is_equal_approx(Vector3(0, 0.1, 0)));
	CHECK(bool(yard.at("Showroom")->get("current")));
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
