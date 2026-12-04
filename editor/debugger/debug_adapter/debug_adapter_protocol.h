/**************************************************************************/
/*  debug_adapter_protocol.h                                              */

#pragma once

#include "core/debugger/debugger_marshalls.h"
#include "core/debugger/remote_debugger.h"
#include "core/io/stream_peer_tcp.h"
#include "core/io/tcp_server.h"
#include "editor/debugger/debug_adapter/debug_adapter_types.h"
#include "scene/debugger/scene_debugger_object.h"

#define DAP_MAX_BUFFER_SIZE 4194304 // 4MB
#define DAP_MAX_CLIENTS 8

class DebugAdapterParser;

// One connected client: its socket, its half read request and what it can handle.
struct DAPeer : RefCounted {
	Ref<StreamPeerTCP> connection;

	// Requests arrive as a header naming the length, then that many bytes of JSON.
	uint8_t req_buf[DAP_MAX_BUFFER_SIZE];
	int req_pos = 0;
	bool has_header = false;
	int content_length = 0;
	// When the request in the buffer was completed, or 0 before that.
	uint64_t timestamp = 0;

	List<Dictionary> res_queue;
	int seq = 0;

	// What the client said about itself when it initialized.
	// How it counts lines and columns.
	bool linesStartAt1 = false;
	bool columnsStartAt1 = false;
	// Which optional parts of the protocol it takes.
	bool supportsVariableType = false;
	bool supportsInvalidatedEvent = false;
	// Whether it wants the debuggee's own messages, which the protocol has no name for.
	bool supportsCustomData = false;

	bool attached = false;
	// Held until the client says it is done configuring.
	Dictionary pending_launch;

	Error handle_data();
	// Writes out the queued responses and events.
	Error send_data();
	Vector<uint8_t> format_output(const Dictionary &p_message) const;

private:
	void _scan_header_byte();
	Error _read_content();
};

// Speaks the debug adapter protocol: turns editor debugger signals into events
// for the clients, and keeps the numbered items they can ask about.
class DebugAdapterProtocol : public Object {
	ORBLIT_CLASS(DebugAdapterProtocol, Object)

	friend class DebugAdapterParser;

	using DAPVarID = int;
	using DAPStackFrameID = int;

	static DebugAdapterProtocol *singleton;
	DebugAdapterParser *parser = nullptr;

	// Connection.
	Ref<TCPServer> server;
	List<Ref<DAPeer>> clients;
	bool _initialized = false;
	uint64_t _request_timeout = 5000;
	// Set only while that client's request is being handled.
	String _current_request;
	Ref<DAPeer> _current_peer;

	// Execution state.
	bool _processing_breakpoint = false;
	bool _processing_stackdump = false;
	bool _stepping = false;
	int _current_frame = 0;
	int _remaining_vars = 0;

	// Breakpoints.
	bool _sync_breakpoints = false;
	int breakpoint_id = 0;
	List<DAP::Breakpoint> breakpoint_list;
	HashMap<String, DAP::Source> breakpoint_source_list;

	// Stack frames and the variables under them.
	int stackframe_id = 0;
	List<DAP::StackFrame> stackframe_list;
	HashMap<DAPStackFrameID, Vector<int>> scope_list;
	DAPVarID variable_id = 0;
	HashMap<DAPVarID, Array> variable_list;
	// Objects are numbered when seen and filled in once the debuggee answers.
	HashMap<ObjectID, DAPVarID> object_list;
	HashSet<ObjectID> object_pending_set;
	// Expressions that were answered, and those still waiting.
	HashMap<String, DAP::Variable> eval_list;
	HashSet<String> eval_pending_list;

	Error on_client_connected();
	void on_client_disconnected(const Ref<DAPeer> &p_peer);

	// Signals from the editor's debugger.
	void on_debug_paused();
	void on_debug_stopped();
	void on_debug_output(const String &p_message, int p_type);
	void on_debug_breaked(const bool &p_really, const bool &p_can_debug, const String &p_reason, const bool &p_has_stackdump);
	void on_debug_breakpoint_toggled(const String &p_path, const int &p_line, const bool &p_enabled);
	void on_debug_stack_dump(const Array &p_stack);
	void on_debug_stack_frame_vars(const int &p_count);
	void on_debug_stack_frame_var(const Array &p_data);
	void on_debug_data(const String &p_message, const Array &p_data);

	void reset_ids();
	void reset_stack_info();

	// Returns the number a client uses to open the value, or 0 if it cannot be opened.
	int parse_variant(const Variant &p_value);
	int _queue_object(const Variant &p_value);
	DAP::Variable _make_variable(const String &p_name, const Variant &p_value);
	Dictionary _store_category(DAP::Variable &p_category, const Array &p_rows);
	void parse_object(SceneDebuggerObject &p_object);
	const Variant parse_object_variable(const SceneDebuggerObject::SceneDebuggerProperty &p_property);
	void parse_evaluation(DebuggerMarshalls::ScriptStackVariable &p_result);

	ObjectID search_object_id(DAPVarID p_id);
	bool request_remote_object(const ObjectID &p_object_id);
	bool request_remote_evaluate(const String &p_expression, int p_stack_frame);

	const DAP::Source &fetch_source(const String &p_path);
	DAP::Breakpoint _breakpoint_at(const String &p_path, int p_line);
	void update_source(const String &p_path);
	void _remove_breakpoints(const String &p_path, const Array &p_kept_lines);
	void _report_breakpoint_hit(const Dictionary &p_top_frame);
	void _load_stack_frames(const Array &p_stack);

	// Queues an event for every client but p_skip.
	void _broadcast(const Dictionary &p_event, const Ref<DAPeer> &p_skip = Ref<DAPeer>());
	// The client whose request caused the current change already has its answer.
	[[nodiscard]] Ref<DAPeer> _requester_of(const char *p_request) const;
	// A client that launches or restarts is ending the old run itself.
	[[nodiscard]] Ref<DAPeer> _launching_peer() const;

public:
	friend class DebugAdapterServer;

	_FORCE_INLINE_ static DebugAdapterProtocol *get_singleton() { return singleton; }
	_FORCE_INLINE_ bool is_active() const { return _initialized && clients.size() > 0; }

	Error start(int p_port, const IPAddress &p_bind_ip);
	void stop();
	void poll();
	bool process_message(const String &in_text);

	String get_current_request() const { return _current_request; }
	Ref<DAPeer> get_current_peer() const { return _current_peer; }

	Array update_breakpoints(const String &p_path, const Array &p_lines);

	// The session.
	void notify_initialized();
	void notify_process();
	void notify_exited(const int &p_exit_code = 0);
	void notify_terminated();
	// Why the run stopped, and that it goes on.
	void notify_stopped_paused();
	void notify_stopped_exception(const String &p_error);
	void notify_stopped_breakpoint(const int &p_id);
	void notify_stopped_step();
	void notify_continued();
	void notify_output(const String &p_message, RemoteDebugger::MessageType p_type);
	void notify_custom_data(const String &p_message, const Array &p_data);
	void notify_breakpoint(const DAP::Breakpoint &p_breakpoint, const bool &p_enabled);

	DebugAdapterProtocol();
	~DebugAdapterProtocol();
};
