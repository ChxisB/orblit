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
		free_sounds();
		DirAccess::remove_absolute(dir.path_join("main.oscn"));
		TestProjectSettingsInternalsAccessor::resource_path() = old_resource_path;
	}

	// A deleted player leaves its sound to the mixer thread. It fades out there, and
	// later updates free it. Leaving sooner would leak every sound still playing.
	static void free_sounds() {
		for (int i = 0; i < 50; i++) {
			OS::get_singleton()->delay_usec(4000);
			AudioSystem::get_singleton()->update();
		}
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

TEST_CASE("[Stage][ProjectTemplate] Flood station hides, catches, and lets the player out once powered") {
	for (const char *action : { "interact", "torch", "restart" }) {
		InputMap::get_singleton()->add_action(action);
	}
	Stage *stage = Stage::get_singleton();
	for (const bool escaping : { false, true }) {
		Written written("flood_station");
		Ref<Script> script = written.scene->get_entity(EntityPath("Rules"))->get_script();
		REQUIRE(script.is_valid());
		CHECK(String(Dictionary(JSON::parse_string(script->call("get_document"))).get("error", "")) == "");
		stage->get_root()->add_child(written.scene);
		const auto at = [&written](const char *in_path) { return written.scene->get_entity(EntityPath(in_path)); };
		const auto text = [&at](const char *in_label) { return String(at(in_label)->get("text")); };
		const auto step = [stage]() {
			MessageQueue::get_singleton()->flush();
			stage->physics_process(1.0 / 60);
			stage->process(1.0 / 60);
		};
		Entity *use = at("Player/Camera/Use");
		const auto take = [&use, &at](const char *in_path) { use->emit_signal("interacted", at(in_path)); };
		step();

		if (!escaping) {
			// In a locker the Wader walks past. Out of it, the same spot is the end.
			const Vector3 before = at("Player")->get("global_position");
			take("Locker 1");
			at("Wader")->set("global_position", Vector3(at("Player")->get("global_position")) + Vector3(0.6, 0, 0));
			step();
			CHECK_FALSE(bool(at("Screen/End")->get("visible")));
			for (int i = 0; i < 30; i++) {
				stage->process(1.0 / 60);
			}
			Input::get_singleton()->action_press("interact");
			stage->process(1.0 / 60);
			Input::get_singleton()->action_release("interact");
			CHECK(Vector3(at("Player")->get("global_position")).distance_to(before) < 0.5);
			at("Wader")->set("global_position", Vector3(at("Player")->get("global_position")) + Vector3(0.6, 0, 0));
			step();
			CHECK(bool(at("Screen/End")->get("visible")));
			CHECK(text("Screen/End/Title") == "The Wader took you.");
		} else {
			take("Breakers");
			CHECK(text("Screen/Message") == "The board needs all three fuses.");
			take("Reader");
			CHECK(text("Screen/Message") == "Locked. The reader wants a key card.");
			for (const char *fuse : { "Fuse 1", "Fuse 2", "Fuse 3" }) {
				take(fuse);
				CHECK(at(fuse)->is_queued_for_deletion());
			}
			CHECK(text("Screen/Objective") == "Take the fuses to the breaker board");
			take("Keycard");
			take("Reader");
			CHECK(double(Vector3(at("Door")->get("position")).y) < -1.0);
			take("Breakers");
			CHECK(text("Screen/Objective") == "Leave by the hatch");
			take("Hatch");
			CHECK(text("Screen/End/Title") == "You got out.");
		}
		stage->get_root()->remove_child(written.scene);
	}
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

// Runs without the editor hint, so the scripts run as they do in a game.
TEST_CASE("[Stage][ProjectTemplate] Block wilds streams chunks, digs, builds, lights and reloads") {
	// The graph reads the number keys through the singleton's name. The test runner leaves
	// that name pointing at nothing.
	Engine::get_singleton()->remove_singleton("Input");
	Engine::get_singleton()->add_singleton(Engine::Singleton("Input", Input::get_singleton()));
	Playing wilds("block_wilds", { "break_block", "place_block", "block_1", "block_2", "block_3", "block_4", "block_5", "block_6", "craft_planks", "craft_lantern", "save_world", "load_world" });
	Entity *world = wilds.at("World");
	Entity *rules = wilds.at("Rules");
	const auto built = [rules]() { return Dictionary(rules->get("built")).size(); };
	const auto item_at = [world](const Vector3i &in_cell) { return int(world->call("get_cell_item", in_cell)); };
	// Aim runs each frame on what the last physics step saw.
	const auto run = [&wilds](int in_frames = 1) {
		for (int i = 0; i < in_frames; i++) {
			wilds.step();
			wilds.frame();
		}
	};
	// The chunks around the start are there at once, and the rest follow one a frame.
	CHECK(built() == 9);
	CHECK(int(Array(world->call("get_used_cells_by_item", 5)).size()) > 0);
	CHECK(int(Array(world->call("get_used_cells_by_item", 7)).size()) >= 2);
	run(60);
	CHECK(built() == 49);

	const Vector3 feet = wilds.where("Player");
	const Vector3i under(0, int(Math::round(feet.y)) - 1, 0);
	REQUIRE(item_at(under) == 0);

	// Turf breaks into soil.
	wilds.at("Player/Camera/Ray")->set("target_position", Vector3(2, -2.5, 0));
	run();
	const Vector3i hit = rules->get("aim");
	REQUIRE(item_at(hit) == 0);
	rules->call("dig");
	CHECK(item_at(hit) == -1);
	CHECK(wilds.text("Screen/Counts/Count0") == "1");

	// The same ray now finds the block below, and the soil goes back where the turf was.
	run();
	const Vector3i spot = rules->get("spot");
	REQUIRE(spot == hit);
	rules->call("place");
	CHECK(item_at(spot) == 1);
	CHECK(wilds.text("Screen/Counts/Count0") == "0");

	// A game makes its user folder as it starts, and a test has to.
	OS::get_singleton()->ensure_user_data_dir();
	const String save = "user://wilds.save";

	// A folder where the file goes stops the save, and the player is told.
	DirAccess::remove_absolute(save);
	DirAccess::make_dir_absolute(save);
	MUTE_ERROR_PRINTING;
	rules->call("save_world");
	UNMUTE_ERROR_PRINTING;
	CHECK(wilds.text("Screen/Message") == "Could not save.");
	DirAccess::remove_absolute(save);

	// What was dug and built comes back after a load.
	rules->call("save_world");
	CHECK(wilds.text("Screen/Message") == "World saved.");
	run();
	rules->call("dig");
	CHECK(item_at(spot) == -1);
	rules->call("load_world");
	CHECK(wilds.text("Screen/Message") == "World loaded.");
	CHECK(item_at(spot) == 1);
	CHECK(wilds.text("Screen/Counts/Count0") == "0");
	DirAccess::remove_absolute(save);

	// A lantern comes from a crystal and two planks, and lights where it stands.
	Array bag = rules->get("bag");
	bag[5] = 1;
	bag[7] = 1;
	rules->call("make_planks");
	rules->call("make_lantern");
	CHECK(int(bag[8]) == 2);
	CHECK(int(bag[9]) == 1);
	rules->set("chosen", 5);
	rules->call("dig");
	run();
	const Vector3i lamp = rules->get("spot");
	rules->call("place");
	CHECK(item_at(lamp) == 9);
	CHECK(wilds.at("Lamps")->get_child_count() == 1);
	CHECK(wilds.text("Screen/Goal") == "Light the wilds. Lanterns placed 1 of 5");

	// The keys and the mouse button reach the same functions. These come last, because a
	// press in a test never stops being new.
	Input::get_singleton()->action_press("block_2");
	run();
	CHECK(wilds.text("Screen/Name") == "Stone");
	run();
	const Vector3i aimed = rules->get("aim");
	REQUIRE(item_at(aimed) >= 0);
	Input::get_singleton()->action_press("break_block");
	wilds.frame();
	CHECK(item_at(aimed) == -1);
}

// The drone yard's graph reads the number keys through the singleton's name, which the
// test runner leaves pointing at nothing.
static const Vector<String> YARD_ACTIONS = { "fire", "view", "swap", "reload", "restart", "weapon_1", "weapon_2", "weapon_3" };

TEST_CASE("[Stage][ProjectTemplate] Drone yard sends waves, shoots them down and swaps views") {
	Engine::get_singleton()->remove_singleton("Input");
	Engine::get_singleton()->add_singleton(Engine::Singleton("Input", Input::get_singleton()));
	Playing yard("drone_yard", YARD_ACTIONS);
	Entity *rules = yard.at("Rules");
	Entity *first = yard.at("Drones/Drone0");
	const auto entry = [rules](const char *in_name, int in_index) { return Array(rules->get(in_name))[in_index]; };
	CHECK(yard.text("Screen/Wave") == "Wave 1 of 5");
	CHECK(Array(rules->get("line")).size() == 4);

	// A drone flies in through a gate, and bites what it reaches.
	rules->call("spawn", 2.0);
	CHECK(bool(entry("alive", 0)));
	CHECK(bool(first->get("visible")));
	first->set("global_position", yard.where("Player") + Vector3(0, 1.3, -0.6));
	rules->call("drones", 2.0);
	CHECK(int(rules->get("health")) == 92);

	// Two blaster rounds bring a wasp down.
	first->set("global_position", yard.where("Player/Camera") + Vector3(0, 0, -6));
	yard.step();
	rules->call("shoot");
	CHECK(int(entry("clip", 0)) == 29);
	CHECK(double(entry("hp", 0)) == doctest::Approx(9.0));
	rules->call("shoot");
	CHECK_FALSE(bool(entry("alive", 0)));
	CHECK(int(rules->get("score")) == 10);
	CHECK(yard.where("Drones/Drone0").y < -20);

	// Another weapon shows in the hands and on the screen, and reloads from its spares.
	rules->call("draw", 1);
	yard.frame();
	CHECK(yard.text("Screen/Ammo") == "Scatter  6 / 36");
	CHECK(bool(yard.at("Player/Camera/Scatter")->get("visible")));
	rules->call("shoot");
	Input::get_singleton()->action_press("reload");
	rules->call("weapon", 0.02);
	rules->call("weapon", 2.0);
	CHECK(int(entry("clip", 1)) == 6);
	CHECK(int(entry("spare", 1)) == 35);

	// An empty sky ends the wave, and the next one follows after a rest.
	Array(rules->get("line")).clear();
	rules->call("spawn", 0.02);
	CHECK(yard.text("Screen/Message") == "Wave cleared.");
	rules->call("spawn", 5.0);
	CHECK(yard.text("Screen/Wave") == "Wave 2 of 5");

	Input::get_singleton()->action_press("view");
	yard.frame();
	CHECK(String(yard.at("Player/Views")->call("get_active_name")) == "Chase");
	CHECK(bool(yard.at("Player/Body")->get("visible")));
	CHECK_FALSE(bool(yard.at("Player/Camera/Scatter")->get("visible")));
	CHECK(EntityPath(yard.at("Player/Input")->get("controller")) == EntityPath("../Views/Chase"));

	rules->call("hurt", 200);
	CHECK(bool(rules->get("over")));
	CHECK(yard.text("Screen/Message").begins_with("Overrun"));
}

TEST_CASE("[Stage][ProjectTemplate] Drone yard for touch has sticks and buttons, and both samplers follow the view") {
	Engine::get_singleton()->remove_singleton("Input");
	Engine::get_singleton()->add_singleton(Engine::Singleton("Input", Input::get_singleton()));
	Playing yard("drone_yard_touch", YARD_ACTIONS);
	CHECK(count_class(yard.written.scene, "VirtualJoystick") == 2);
	CHECK(count_class(yard.written.scene, "TouchScreenButton") == 6);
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
		InputMap::get_singleton()->add_action("sprint");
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

	// Two players only, so the other two seats stay empty.
	at(host, "Screen/Lobby/Bots")->set("button_pressed", false);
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
	CHECK(match.run_until([&]() { return String(at(guest, "Screen/Scores")->get("text")).contains("01   Player"); }));
	CHECK(String(at(host, "Screen/Scores")->get("text")) == String(at(guest, "Screen/Scores")->get("text")));
	CHECK(Vector3(at(guest, "Orbs/Orb 3")->get("position")) == Vector3(at(host, "Orbs/Orb 3")->get("position")));
}

TEST_CASE("[Stage][ProjectTemplate] Orb rush fills seats with bots, ends on time and plays again") {
	// The graph frees the mouse through the singleton's name. The test runner leaves
	// that name pointing at nothing.
	Engine::get_singleton()->remove_singleton("Input");
	Engine::get_singleton()->add_singleton(Engine::Singleton("Input", Input::get_singleton()));
	Playing solo("orb_rush", { "sprint" });
	Entity *rules = solo.at("Rules");
	const auto press = [&solo](const char *in_button) { solo.at(in_button)->emit_signal(StringName("pressed")); };
	const auto run_until = [&solo](const auto &in_holds) {
		for (int i = 0; i < 400 && !in_holds(); i++) {
			solo.step();
			solo.frame();
			OS::get_singleton()->delay_usec(2000);
		}
		return in_holds();
	};
	press("Screen/Lobby/Host");
	REQUIRE(run_until([&]() { return bool(solo.at("Screen/Lobby/Start")->get("visible")); }));
	press("Screen/Lobby/Start");
	REQUIRE(run_until([&]() { return bool(solo.at("Players/Seat 4")->get("visible")); }));
	CHECK(solo.text("Screen/Scores").contains("Bot Dune"));

	// A bot walks toward the nearest orb on the host's clock.
	const Vector3 before = solo.where("Players/Seat 2");
	CHECK(run_until([&]() { return solo.where("Players/Seat 2").distance_to(before) > 1.0; }));

	rules->set("time", 0.01);
	CHECK(run_until([&]() { return bool(solo.at("Screen/Result")->get("visible")); }));
	CHECK_FALSE(bool(rules->get("playing")));
	press("Screen/Result/Again");
	CHECK(run_until([&]() { return bool(rules->get("playing")); }));
	CHECK(double(rules->get("time")) > 85.0);
	solo.at("Session")->call("leave");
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
