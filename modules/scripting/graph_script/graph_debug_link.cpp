/**************************************************************************/
/*  graph_debug_link.cpp                                                  */

#include "graph_debug_link.h"

#include "core/containers/local_vector.h"
#include "core/io/ip_address.h"
#include "core/io/json.h"
#include "core/object/class_registry.h"
#include "startup/performance.h"

namespace {

// The commands the game's debug loop answers by running on, or by stopping.
const char *const COMMANDS[] = { "step", "next", "out", "continue", "break" };

// A variable arrives as [name, scope, type, value, hint]. Scope 0 is a local and 1 is a member.
constexpr int LOCAL_SCOPE = 0;
constexpr int MEMBER_SCOPE = 1;

// A live entity arrives as [child count, name, type, id, scene file, view flags].
constexpr int ENTITY_FIELDS = 6;

Dictionary make_row(const String &in_name_arg, const Variant &in_value) {
	Dictionary row;
	row["name"] = in_name_arg;
	row["value"] = in_value.stringify();
	return row;
}

} // namespace

void GraphDebugLink::register_members() {
	ClassRegistry::bind_method(D_METHOD("listen", "port"), &GraphDebugLink::listen);
	ClassRegistry::bind_method(D_METHOD("get_port"), &GraphDebugLink::get_port);
	ClassRegistry::bind_method(D_METHOD("poll"), &GraphDebugLink::poll);
	ClassRegistry::bind_method(D_METHOD("send_command", "command"), &GraphDebugLink::send_command);
	ClassRegistry::bind_method(D_METHOD("set_breakpoint", "source", "step", "set"), &GraphDebugLink::set_breakpoint);
	ClassRegistry::bind_method(D_METHOD("request_variables", "level"), &GraphDebugLink::request_variables);
	ClassRegistry::bind_method(D_METHOD("request_wire", "level", "step", "port"), &GraphDebugLink::request_wire);
	ClassRegistry::bind_method(D_METHOD("get_state"), &GraphDebugLink::get_state);
}

// The monitors stay out until the game sends its first frame, so the editor can tell none from zero.
void GraphDebugLink::_reset_state() {
	state.clear();
	state["connected"] = peer.is_valid();
	state["scene"] = Array();
	_reset_stop();
}

void GraphDebugLink::_reset_stop() {
	thread = Thread::MAIN_ID;
	state["stopped"] = false;
	state["reason"] = "";
	state["stack"] = Array();
	state["level"] = 0;
	state["locals"] = Array();
	state["members"] = Array();
	state["wire"] = Dictionary();
}

GraphDebugLink::GraphDebugLink() {
	_reset_state();
}

Error GraphDebugLink::listen(int in_port_arg) {
	// A bind that fails must not drop the server that already listens.
	Ref<TCPServer> next;
	next.instantiate();
	const Error error = next->listen(in_port_arg, IPAddress("127.0.0.1"));
	if (error == OK) {
		server = next;
	}
	return error;
}

int GraphDebugLink::get_port() const {
	return server.is_valid() ? server->get_local_port() : 0;
}

// One game at a time. A game that connects while another is attached replaces it.
void GraphDebugLink::_accept(const Ref<StreamPeerSocket> &in_socket) {
	peer = Ref<RemoteDebuggerPeerTCP>(heap_new(RemoteDebuggerPeerTCP(in_socket)));
	_reset_state();
}

void GraphDebugLink::poll() {
	if (server.is_valid() && server->is_connection_available()) {
		_accept(server->take_connection());
	}
	if (peer.is_null()) {
		return;
	}
	while (peer->has_message()) {
		_handle(peer->get_message());
	}
	if (!peer->is_peer_connected()) {
		peer.unref();
		_reset_state();
	}
}

void GraphDebugLink::_send(const String &in_command, const Array &in_data_arg) {
	if (peer.is_valid()) {
		peer->put_message(Array{ in_command, thread, in_data_arg });
	}
}

void GraphDebugLink::_handle(const Array &in_message) {
	if (in_message.size() != 3 || in_message[0].get_type() != Variant::STRING || in_message[2].get_type() != Variant::ARRAY) {
		return;
	}
	const String command = in_message[0];
	const Array data = in_message[2];
	if (command == "debug_enter") {
		_on_enter(data);
	} else if (command == "stack_dump") {
		_on_stack_dump(data);
	} else if (command == "stack_frame_vars") {
		state["locals"] = Array();
		state["members"] = Array();
	} else if (command == "stack_frame_var") {
		_on_variable(data);
	} else if (command == "debug_exit") {
		_reset_stop();
	} else if (command == "graph_debug:wire") {
		_on_wire(data);
	} else if (command == "performance:profile_frame") {
		_on_profile_frame(data);
	} else if (command == "scene:scene_tree") {
		_on_scene_tree(data);
	}
}

// The game stopped. It is waiting for the commands that ask what it holds, so the stack and the
// innermost level come first.
void GraphDebugLink::_on_enter(const Array &in_data_arg) {
	RETURN_IF(in_data_arg.size() != 4);
	thread = in_data_arg[3];
	state["stopped"] = true;
	state["reason"] = in_data_arg[1];
	_send("get_stack_dump", Array());
}

void GraphDebugLink::_on_stack_dump(const Array &in_data_arg) {
	RETURN_IF(in_data_arg.is_empty());
	const int count = int(in_data_arg[0]) / 3;
	RETURN_IF(in_data_arg.size() != 1 + count * 3);
	Array stack;
	for (int i = 0; i < count; i++) {
		Dictionary frame;
		frame["source"] = in_data_arg[1 + i * 3];
		frame["line"] = in_data_arg[2 + i * 3];
		frame["function"] = in_data_arg[3 + i * 3];
		stack.push_back(frame);
	}
	state["stack"] = stack;
	request_variables(0);
}

void GraphDebugLink::_on_variable(const Array &in_data_arg) {
	RETURN_IF(in_data_arg.size() != 5);
	const int scope = in_data_arg[1];
	if (scope == LOCAL_SCOPE || scope == MEMBER_SCOPE) {
		Array rows = state[scope == LOCAL_SCOPE ? "locals" : "members"];
		rows.push_back(make_row(in_data_arg[0], in_data_arg[3]));
	}
}

void GraphDebugLink::_on_wire(const Array &in_data_arg) {
	RETURN_IF(in_data_arg.size() != 4);
	Dictionary wire;
	wire["level"] = in_data_arg[0];
	wire["step"] = in_data_arg[1];
	wire["port"] = in_data_arg[2];
	wire["value"] = in_data_arg[3];
	state["wire"] = wire;
}

// The game sends a frame of its monitors each second while it runs. It sends its tree only when asked,
// so each frame asks for the tree too.
// shortcut: the whole tree comes each second, which is a lot of traffic for a scene of many thousands of
// entities. Ask only while the editor shows the tree then.
void GraphDebugLink::_on_profile_frame(const Array &in_data_arg) {
	RETURN_IF(in_data_arg.size() < Performance::MONITOR_MAX);
	Dictionary monitors;
	monitors["fps"] = in_data_arg[Performance::TIME_FPS];
	monitors["process"] = in_data_arg[Performance::TIME_PROCESS];
	monitors["physics"] = in_data_arg[Performance::TIME_PHYSICS_PROCESS];
	monitors["draw_calls"] = in_data_arg[Performance::RENDER_TOTAL_DRAW_CALLS_IN_FRAME];
	monitors["objects"] = in_data_arg[Performance::OBJECT_COUNT];
	monitors["video_memory"] = in_data_arg[Performance::RENDER_VIDEO_MEM_USED];
	state["monitors"] = monitors;
	_send("scene:request_scene_tree", Array());
}

// The tree comes depth first, each entity with its child count. The open entities and the children each
// has left give the depth. The first entity is the game's window, which the rows leave out.
void GraphDebugLink::_on_scene_tree(const Array &in_data_arg) {
	RETURN_IF(in_data_arg.size() % ENTITY_FIELDS != 0);
	Array rows;
	LocalVector<int> left;
	for (int i = 0; i < in_data_arg.size(); i += ENTITY_FIELDS) {
		while (!left.is_empty() && left[left.size() - 1] == 0) {
			left.resize(left.size() - 1);
		}
		const int depth = int(left.size()) - 1;
		if (!left.is_empty()) {
			left[left.size() - 1]--;
		}
		left.push_back(in_data_arg[i]);
		if (depth >= 0) {
			Dictionary row;
			row["name"] = String(in_data_arg[i + 1]);
			row["type"] = String(in_data_arg[i + 2]);
			row["depth"] = depth;
			rows.push_back(row);
		}
	}
	state["scene"] = rows;
}

void GraphDebugLink::send_command(const String &in_command) {
	for (const char *known : COMMANDS) {
		if (in_command == known) {
			_send(in_command, Array());
			return;
		}
	}
	PRINT_ERROR(vformat("Unknown debug command '%s'.", in_command));
}

void GraphDebugLink::set_breakpoint(const String &in_source, int in_step_arg, bool in_set_arg) {
	_send("breakpoint", Array{ in_source, in_step_arg, in_set_arg });
}

void GraphDebugLink::request_variables(int in_level) {
	state["level"] = in_level;
	_send("get_stack_frame_vars", Array{ in_level });
}

void GraphDebugLink::request_wire(int in_level, int in_step_arg, int in_port_arg) {
	_send("graph_debug:wire", Array{ in_level, in_step_arg, in_port_arg });
}

String GraphDebugLink::get_state() const {
	return JSON::stringify(state);
}
