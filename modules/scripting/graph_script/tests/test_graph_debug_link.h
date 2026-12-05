/**************************************************************************/
/*  test_graph_debug_link.h                                               */

#pragma once

#include "../graph_debug_link.h"

#include "core/config/project_settings.h"
#include "core/input/input_event_codec.h"
#include "core/io/json.h"
#include "core/os/main_loop.h"
#include "core/os/os.h"
#include "startup/performance.h"
#include "systems/display/display_system_enums.h"
#include "tests/test_macros.h"

namespace TestGraphDebugLink {

// The thread a running game reports when it stops, and the thread it listens on when it runs.
constexpr int STOPPED_THREAD = 5;
constexpr int MAIN_THREAD = 1;
constexpr int WAIT_TRIES = 400;
constexpr int WAIT_USEC = 5000;

// A game on the loopback address. It is the same peer class a running game uses, connected to the port the link listens on.
struct Game {
	Ref<GraphDebugLink> link;
	Ref<RemoteDebuggerPeer> peer;
	int settled = 0;

	static Ref<RemoteDebuggerPeer> connect(const Ref<GraphDebugLink> &in_link) {
		Ref<RemoteDebuggerPeer> peer = RemoteDebuggerPeerTCP::create_tcp(vformat("tcp://127.0.0.1:%d", in_link->get_port()));
		REQUIRE(peer.is_valid());
		return peer;
	}

	Game() {
		// The test run does not start the engine's own setup, which defines this limit. A peer reads it and an undefined limit is zero messages.
		DEFINE_PROJECT_SETTING("network/limits/debugger/max_queued_messages", 2048);
		link.instantiate();
		REQUIRE(link->listen(0) == OK);
		REQUIRE(link->get_port() != 0);
		peer = connect(link);
	}

	~Game() {
		peer->close();
	}

	Dictionary state() const {
		return JSON::parse_string(link->get_state());
	}

	template <typename Done>
	bool wait_for(Done in_done) {
		for (int i = 0; i < WAIT_TRIES; i++) {
			link->poll();
			if (in_done()) {
				return true;
			}
			OS::get_singleton()->delay_usec(WAIT_USEC);
		}
		return false;
	}

	bool wait_connected() {
		return wait_for([this]() { return bool(state()["connected"]); });
	}

	void say(const String &in_command, const Array &in_data_arg) {
		REQUIRE(peer->put_message(Array{ in_command, MAIN_THREAD, in_data_arg }) == OK);
	}

	// The next message the link sent the game. When none comes, a message with no command, so a check on it fails and does not index past the end.
	Array hear() {
		for (int i = 0; i < WAIT_TRIES; i++) {
			if (peer->has_message()) {
				return peer->get_message();
			}
			OS::get_singleton()->delay_usec(WAIT_USEC);
		}
		return Array{ "", 0, Array() };
	}

	// Messages are taken in order, so once the link shows a reply sent last, it has taken every message sent before it.
	void settle() {
		const String mark = vformat("settled %d", ++settled);
		say("graph_debug:wire", Array{ 0, 0, 0, mark });
		REQUIRE(wait_for([&]() { return Dictionary(state()["wire"]).get("value", "") == Variant(mark); }));
	}

	// The game stops at a breakpoint and the link has asked for the stack and the first level.
	void stop_at_breakpoint() {
		say("debug_enter", Array{ true, "Breakpoint", true, STOPPED_THREAD });
		REQUIRE(wait_for([this]() { return bool(state()["stopped"]); }));
		hear();
	}

	// A frame of monitors with each value set to its own index, as numbers.
	void send_frame() {
		Array frame;
		for (int i = 0; i < Performance::MONITOR_MAX; i++) {
			frame.push_back(double(i));
		}
		say("performance:profile_frame", frame);
		REQUIRE(wait_for([this]() { return state().has("monitors"); }));
	}

	void send_stack() {
		say("stack_dump", Array{ 6, "res://a.ograph#go", 3, "go", "res://a.ograph#helper", 2, "helper" });
		REQUIRE(wait_for([this]() { return Array(state()["stack"]).size() == 2; }));
	}
};

TEST_CASE("[GraphScript] A link that listens has a port, and a game that connects shows as connected") {
	Game game;
	CHECK(game.state()["connected"] == Variant(false));
	CHECK(game.wait_connected());
}

TEST_CASE("[GraphScript] A link that does not listen has no port and polls nothing") {
	Ref<GraphDebugLink> link;
	link.instantiate();
	CHECK(link->get_port() == 0);
	link->poll();
	link->send_command("continue");
	CHECK(JSON::parse_string(link->get_state()).operator Dictionary()["connected"] == Variant(false));
}

TEST_CASE("[GraphScript] A stop shows its reason and asks the game for the stack and the first level") {
	Game game;
	REQUIRE(game.wait_connected());
	game.say("debug_enter", Array{ true, "Breakpoint", true, STOPPED_THREAD });
	REQUIRE(game.wait_for([&]() { return bool(game.state()["stopped"]); }));
	CHECK(game.state()["reason"] == Variant("Breakpoint"));

	Array asked = game.hear();
	REQUIRE(asked.size() == 3);
	CHECK(asked[0] == Variant("get_stack_dump"));
	CHECK(asked[1] == Variant(STOPPED_THREAD));

	game.send_stack();
	Array frames = game.state()["stack"];
	Dictionary inner = frames[0];
	CHECK(inner["source"] == Variant("res://a.ograph#go"));
	CHECK(inner["line"] == Variant(3));
	CHECK(inner["function"] == Variant("go"));
	Dictionary outer = frames[1];
	CHECK(outer["function"] == Variant("helper"));

	asked = game.hear();
	CHECK(asked[0] == Variant("get_stack_frame_vars"));
	CHECK(asked[1] == Variant(STOPPED_THREAD));
	CHECK(Array(asked[2]) == Array{ 0 });
}

TEST_CASE("[GraphScript] The locals and members of a level replace the ones of the level before") {
	Game game;
	REQUIRE(game.wait_connected());
	game.stop_at_breakpoint();
	game.say("stack_frame_vars", Array{ 3 });
	game.say("stack_frame_var", Array{ "n", 0, 2, 5, 0 });
	game.say("stack_frame_var", Array{ "total", 1, 2, 7, 0 });
	game.say("stack_frame_var", Array{ "Engine", 2, 24, "x", 0 });
	game.settle();

	Array locals = game.state()["locals"];
	REQUIRE(locals.size() == 1);
	CHECK(Dictionary(locals[0])["name"] == Variant("n"));
	CHECK(Dictionary(locals[0])["value"] == Variant("5"));
	Array members = game.state()["members"];
	REQUIRE(members.size() == 1);
	CHECK(Dictionary(members[0])["name"] == Variant("total"));
	CHECK(Dictionary(members[0])["value"] == Variant("7"));

	game.say("stack_frame_vars", Array{ 1 });
	game.say("stack_frame_var", Array{ "m", 0, 2, 1, 0 });
	game.settle();
	CHECK(Array(game.state()["members"]).is_empty());
	Array second = game.state()["locals"];
	REQUIRE(second.size() == 1);
	CHECK(Dictionary(second[0])["name"] == Variant("m"));
}

TEST_CASE("[GraphScript] A request for a level asks the game for that level and remembers it") {
	Game game;
	REQUIRE(game.wait_connected());
	game.stop_at_breakpoint();
	game.link->request_variables(1);

	Array asked = game.hear();
	CHECK(asked[0] == Variant("get_stack_frame_vars"));
	CHECK(Array(asked[2]) == Array{ 1 });
	CHECK(game.state()["level"] == Variant(1));
}

TEST_CASE("[GraphScript] A command goes to the thread that waits, and to the main thread when none does") {
	Game game;
	REQUIRE(game.wait_connected());
	game.stop_at_breakpoint();

	game.link->send_command("step");
	Array stepped = game.hear();
	CHECK(stepped[0] == Variant("step"));
	CHECK(stepped[1] == Variant(STOPPED_THREAD));
	CHECK(Array(stepped[2]).is_empty());

	game.say("debug_exit", Array());
	REQUIRE(game.wait_for([&]() { return !bool(game.state()["stopped"]); }));
	game.link->send_command("break");
	Array broke = game.hear();
	CHECK(broke[0] == Variant("break"));
	CHECK(broke[1] == Variant(MAIN_THREAD));
}

TEST_CASE("[GraphScript] Each debug command reaches the game by its name") {
	Game game;
	REQUIRE(game.wait_connected());
	for (const char *command : { "step", "next", "out", "continue", "break" }) {
		game.link->send_command(command);
		CHECK(game.hear()[0] == Variant(command));
	}
}

TEST_CASE("[GraphScript] A listen that fails leaves the link on the port it already had") {
	Game game;
	REQUIRE(game.wait_connected());
	const int port = game.link->get_port();
	Ref<GraphDebugLink> taken;
	taken.instantiate();
	REQUIRE(taken->listen(0) == OK);

	CHECK(game.link->listen(taken->get_port()) != OK);

	CHECK(game.link->get_port() == port);
	Ref<RemoteDebuggerPeer> second = Game::connect(game.link);
	REQUIRE(game.wait_for([&]() {
		game.link->send_command("continue");
		return second->has_message();
	}));
	CHECK(second->get_message()[0] == Variant("continue"));
	second->close();
}

TEST_CASE("[GraphScript] A game that connects replaces the one attached, and the stop of the first goes with it") {
	Game game;
	REQUIRE(game.wait_connected());
	game.stop_at_breakpoint();
	game.send_stack();
	// The stack makes the link ask for the first level. Take that, so the check below sees only what comes after.
	game.hear();

	Ref<RemoteDebuggerPeer> second = Game::connect(game.link);
	REQUIRE(game.wait_for([&]() { return !bool(game.state()["stopped"]); }));
	CHECK(game.state()["connected"] == Variant(true));
	CHECK(Array(game.state()["stack"]).is_empty());

	game.link->send_command("continue");
	for (int i = 0; i < WAIT_TRIES && !second->has_message(); i++) {
		OS::get_singleton()->delay_usec(WAIT_USEC);
	}
	REQUIRE(second->has_message());
	CHECK(second->get_message()[0] == Variant("continue"));
	CHECK(!game.peer->has_message());
	second->close();
}

TEST_CASE("[GraphScript] A command the game does not know is not sent") {
	Game game;
	REQUIRE(game.wait_connected());
	MUTE_ERROR_PRINTING;
	game.link->send_command("explode");
	UNMUTE_ERROR_PRINTING;
	game.link->send_command("continue");
	CHECK(game.hear()[0] == Variant("continue"));
}

TEST_CASE("[GraphScript] A breakpoint goes to the game as a source, a step and a flag") {
	Game game;
	REQUIRE(game.wait_connected());
	game.link->set_breakpoint("res://a.ograph#go", 3, true);
	game.link->set_breakpoint("res://a.ograph#go", 3, false);

	Array set = game.hear();
	CHECK(set[0] == Variant("breakpoint"));
	CHECK(Array(set[2]) == Array{ "res://a.ograph#go", 3, true });
	CHECK(Array(game.hear()[2]) == Array{ "res://a.ograph#go", 3, false });
}

TEST_CASE("[GraphScript] A wire value comes back with the step and port it was asked for") {
	Game game;
	REQUIRE(game.wait_connected());
	game.stop_at_breakpoint();
	game.link->request_wire(0, 3, 1);

	Array asked = game.hear();
	CHECK(asked[0] == Variant("graph_debug:wire"));
	CHECK(Array(asked[2]) == Array{ 0, 3, 1 });

	game.say("graph_debug:wire", Array{ 0, 3, 1, "12" });
	REQUIRE(game.wait_for([&]() { return !Dictionary(game.state()["wire"]).is_empty(); }));
	Dictionary wire = game.state()["wire"];
	CHECK(wire["step"] == Variant(3));
	CHECK(wire["port"] == Variant(1));
	CHECK(wire["value"] == Variant("12"));
}

TEST_CASE("[GraphScript] A game that runs on leaves nothing of the stop behind") {
	Game game;
	REQUIRE(game.wait_connected());
	game.stop_at_breakpoint();
	game.send_stack();
	game.say("graph_debug:wire", Array{ 0, 3, 1, "12" });
	REQUIRE(game.wait_for([&]() { return !Dictionary(game.state()["wire"]).is_empty(); }));

	game.say("debug_exit", Array());
	REQUIRE(game.wait_for([&]() { return !bool(game.state()["stopped"]); }));
	Dictionary state = game.state();
	CHECK(state["connected"] == Variant(true));
	CHECK(state["reason"] == Variant(""));
	CHECK(Array(state["stack"]).is_empty());
	CHECK(Array(state["locals"]).is_empty());
	CHECK(Dictionary(state["wire"]).is_empty());
}

TEST_CASE("[GraphScript] A game shows no monitors until it sends a frame, and then each by its name") {
	Game game;
	REQUIRE(game.wait_connected());
	CHECK(!game.state().has("monitors"));

	game.send_frame();
	Dictionary monitors = game.state()["monitors"];
	CHECK(double(monitors["fps"]) == double(Performance::TIME_FPS));
	CHECK(double(monitors["process"]) == double(Performance::TIME_PROCESS));
	CHECK(double(monitors["physics"]) == double(Performance::TIME_PHYSICS_PROCESS));
	CHECK(double(monitors["draw_calls"]) == double(Performance::RENDER_TOTAL_DRAW_CALLS_IN_FRAME));
	CHECK(double(monitors["objects"]) == double(Performance::OBJECT_COUNT));
	CHECK(double(monitors["video_memory"]) == double(Performance::RENDER_VIDEO_MEM_USED));
}

TEST_CASE("[GraphScript] A frame of monitors asks the game for its tree") {
	Game game;
	REQUIRE(game.wait_connected());
	game.send_frame();

	Array asked = game.hear();
	CHECK(asked[0] == Variant("scene:request_scene_tree"));
	CHECK(asked[1] == Variant(MAIN_THREAD));
	CHECK(Array(asked[2]).is_empty());
}

TEST_CASE("[GraphScript] The tree shows each entity with its depth, and leaves the window out") {
	Game game;
	REQUIRE(game.wait_connected());
	CHECK(Array(game.state()["scene"]).is_empty());
	game.say("scene:scene_tree", Array{ 1, "root", "Window", 1, "", 0, // The game's window holds the level.
										 2, "Level", "Entity3D", 2, "res://level.oscn", 0, //
										 1, "Props", "Entity3D", 3, "", 0, //
										 0, "Crate", "MeshInstance3D", 4, "", 0, //
										 0, "Sun", "DirectionalLight3D", 5, "", 0 });
	REQUIRE(game.wait_for([&]() { return !Array(game.state()["scene"]).is_empty(); }));

	Array rows = game.state()["scene"];
	REQUIRE(rows.size() == 4);
	const char *names[] = { "Level", "Props", "Crate", "Sun" };
	const int depths[] = { 0, 1, 2, 1 };
	for (int i = 0; i < 4; i++) {
		Dictionary row = rows[i];
		CHECK(row["name"] == Variant(names[i]));
		CHECK(int(row["depth"]) == depths[i]);
	}
	CHECK(Dictionary(rows[2])["type"] == Variant("MeshInstance3D"));
}

TEST_CASE("[GraphScript] A stop that ends keeps the monitors and the tree") {
	Game game;
	REQUIRE(game.wait_connected());
	game.send_frame();
	game.say("scene:scene_tree", Array{ 1, "root", "Window", 1, "", 0, 0, "Level", "Entity3D", 2, "", 0 });
	REQUIRE(game.wait_for([&]() { return !Array(game.state()["scene"]).is_empty(); }));
	game.stop_at_breakpoint();

	game.say("debug_exit", Array());
	REQUIRE(game.wait_for([&]() { return !bool(game.state()["stopped"]); }));
	CHECK(game.state().has("monitors"));
	CHECK(Array(game.state()["scene"]).size() == 1);
}

TEST_CASE("[GraphScript] A game that goes away shows as not connected, and the next game takes its place") {
	Game game;
	REQUIRE(game.wait_connected());
	game.stop_at_breakpoint();
	game.peer->close();
	REQUIRE(game.wait_for([&]() { return !bool(game.state()["connected"]); }));
	CHECK(game.state()["stopped"] == Variant(false));
	game.link->send_command("continue");

	game.peer = Game::connect(game.link);
	CHECK(game.wait_connected());
	game.link->send_command("continue");
	CHECK(game.hear()[0] == Variant("continue"));
}

TEST_CASE("[GraphScript] A message that does not fit its command is ignored") {
	Game game;
	REQUIRE(game.wait_connected());
	MUTE_ERROR_PRINTING;
	REQUIRE(game.peer->put_message(Array{ "debug_enter" }) == OK);
	REQUIRE(game.peer->put_message(Array{ 5, MAIN_THREAD, Array() }) == OK);
	game.say("debug_enter", Array{ true });
	game.say("stack_dump", Array{ 6, "res://a.ograph#go" });
	game.say("graph_debug:wire", Array{ 0 });
	game.say("stack_frame_var", Array{ "n" });
	game.say("performance:profile_frame", Array{ 60.0 });
	game.say("scene:scene_tree", Array{ 0, "root", "Window" });
	game.say("unknown_command", Array());
	game.say("debug_enter", Array{ true, "Breakpoint", true, STOPPED_THREAD });
	const bool stopped = game.wait_for([&]() { return bool(game.state()["stopped"]); });
	UNMUTE_ERROR_PRINTING;

	REQUIRE(stopped);
	Dictionary state = game.state();
	CHECK(state["reason"] == Variant("Breakpoint"));
	CHECK(Array(state["stack"]).is_empty());
	CHECK(Dictionary(state["wire"]).is_empty());
	CHECK(!state.has("monitors"));
	CHECK(Array(state["scene"]).is_empty());
}

TEST_CASE("[GraphScript] The layer an embedded game draws in shows as its context id until the game goes") {
	Game game;
	REQUIRE(game.wait_connected());
	CHECK(game.state()["context_id"] == Variant(0));

	game.say("game_view:set_context_id", Array{ int64_t(2288060206) });
	REQUIRE(game.wait_for([&]() { return int64_t(game.state()["context_id"]) != 0; }));
	CHECK(int64_t(game.state()["context_id"]) == 2288060206);

	game.peer->close();
	REQUIRE(game.wait_for([&]() { return !bool(game.state()["connected"]); }));
	CHECK(game.state()["context_id"] == Variant(0));
}

TEST_CASE("[GraphScript] The size, the focus and the pointer of an embedded game reach it as embed messages") {
	Game game;
	REQUIRE(game.wait_connected());

	game.link->embed_window_size(1280, 720);
	Array sized = game.hear();
	CHECK(sized[0] == Variant("embed:window_size"));
	CHECK(Array(sized[2])[0] == Variant(Size2i(1280, 720)));

	game.link->embed_focus(true);
	CHECK(Array(game.hear()[2])[0] == Variant(int(DisplaySystemEnums::WINDOW_EVENT_FOCUS_IN)));
	Array lit = game.hear();
	CHECK(lit[0] == Variant("embed:notification"));
	CHECK(Array(lit[2])[0] == Variant(int(MainLoop::NOTIFICATION_APPLICATION_FOCUS_IN)));

	game.link->embed_focus(false);
	CHECK(Array(game.hear()[2])[0] == Variant(int(DisplaySystemEnums::WINDOW_EVENT_FOCUS_OUT)));
	CHECK(Array(game.hear()[2])[0] == Variant(int(MainLoop::NOTIFICATION_APPLICATION_FOCUS_OUT)));

	game.link->embed_pointer(true);
	Array entered = game.hear();
	CHECK(entered[0] == Variant("embed:win_event"));
	CHECK(Array(entered[2])[0] == Variant(int(DisplaySystemEnums::WINDOW_EVENT_MOUSE_ENTER)));
	game.link->embed_pointer(false);
	CHECK(Array(game.hear()[2])[0] == Variant(int(DisplaySystemEnums::WINDOW_EVENT_MOUSE_EXIT)));
}

TEST_CASE("[GraphScript] An input event reaches an embedded game encoded, and decodes to the same event") {
	Game game;
	REQUIRE(game.wait_connected());
	Ref<InputEventMouseButton> click;
	click.instantiate();
	click->set_button_index(MouseButton::LEFT);
	click->set_pressed(true);
	click->set_position(Vector2(40, 25));
	game.link->embed_event(click);

	Array heard = game.hear();
	REQUIRE(heard[0] == Variant("embed:event"));
	Ref<InputEvent> decoded;
	decode_input_event(Array(heard[2])[0], decoded);
	Ref<InputEventMouseButton> got = decoded;
	REQUIRE(got.is_valid());
	CHECK(got->get_button_index() == MouseButton::LEFT);
	CHECK(got->is_pressed());
	CHECK(got->get_position() == Vector2(40, 25));
}

TEST_CASE("[GraphScript] An event the codec does not carry is not sent") {
	Game game;
	REQUIRE(game.wait_connected());
	Ref<InputEventScreenTouch> touch;
	touch.instantiate();
	game.link->embed_event(touch);
	game.link->embed_pointer(true);
	CHECK(game.hear()[0] == Variant("embed:win_event"));
}

} // namespace TestGraphDebugLink
