/**************************************************************************/
/*  graph_debug_link.h                                                    */

#pragma once

#include "core/debugger/remote_debugger_peer.h"
#include "core/input/input_event.h"
#include "core/io/tcp_server.h"
#include "core/object/ref_counted.h"
#include "core/variant/dictionary.h"

// The editor's end of the debug channel to a running game. The game connects out to it, as it does
// to any editor, when it starts with --remote-debug tcp://127.0.0.1:<port>. The link keeps what the
// game last said as one state and sends the game commands. It listens on the loopback address only.
//
// The editor calls poll often. A poll takes in what the game said since the last one.
class GraphDebugLink : public RefCounted {
	ORBLIT_CLASS(GraphDebugLink, RefCounted);

	Ref<TCPServer> server;
	Ref<RemoteDebuggerPeerTCP> peer;
	// The thread that waits at the stop. Commands go to it, and to the main thread when none waits.
	int64_t thread = Thread::MAIN_ID;
	Dictionary state;

	void _reset_state();
	void _reset_stop();
	void _accept(const Ref<StreamPeerSocket> &in_socket);
	void _send(const String &in_command, const Array &in_data_arg);
	void _handle(const Array &in_message);
	void _on_enter(const Array &in_data_arg);
	void _on_stack_dump(const Array &in_data_arg);
	void _on_variable(const Array &in_data_arg);
	void _on_wire(const Array &in_data_arg);
	void _on_profile_frame(const Array &in_data_arg);
	void _on_scene_tree(const Array &in_data_arg);
	void _on_context_id(const Array &in_data_arg);

protected:
	static void register_members();

public:
	// Starts listening on the loopback address. Port 0 lets the system pick one, and get_port says which.
	Error listen(int in_port_arg);
	// The port the game connects to, or 0 when the link does not listen.
	int get_port() const;
	void poll();

	// Sends step, next, out, continue or break. Step goes into a call, next goes over it and out
	// leaves it. Break stops a game that is running.
	void send_command(const String &in_command);
	void set_breakpoint(const String &in_source, int in_step_arg, bool in_set_arg);
	// Asks for the locals and members of a level of the stack, the innermost first.
	void request_variables(int in_level);
	// Asks for the value on an input of a step at a level.
	void request_wire(int in_level, int in_step_arg, int in_port_arg);

	// A game that starts with --embedded has no window. It sends the id of the layer it draws in, which the
	// state holds as context_id, and the editor shows that layer where the game belongs. These send the game
	// the size of that place in pixels, whether it has focus, whether the pointer is over it, and its input.
	// Mouse positions are in points, and the game scales them.
	void embed_window_size(int in_width_arg, int in_height_arg);
	void embed_focus(bool in_focused);
	void embed_pointer(bool in_inside);
	void embed_event(const Ref<InputEvent> &in_event);

	// What the game last said, as JSON.
	String get_state() const;

	GraphDebugLink();
};
