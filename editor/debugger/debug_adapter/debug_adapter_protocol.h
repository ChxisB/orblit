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

struct DAPeer : RefCounted {
	Ref<StreamPeerTCP> connection;

	uint8_t req_buf[DAP_MAX_BUFFER_SIZE];
	int req_pos = 0;
	bool has_header = false;
	int content_length = 0;
	List<Dictionary> res_queue;
	int seq = 0;
	uint64_t timestamp = 0;

	// Client specific info
	bool linesStartAt1 = false;
	bool columnsStartAt1 = false;
	bool supportsVariableType = false;
	bool supportsInvalidatedEvent = false;
	bool supportsCustomData = false;

	// Internal client info
	bool attached = false;
	Dictionary pending_launch;

	Error handle_data();
	Error send_data();
	Vector<uint8_t> format_output(const Dictionary &in_params) const;
};

class DebugAdapterProtocol : public Object {
	ORBLIT_CLASS(DebugAdapterProtocol, Object)

	friend class DebugAdapterParser;

	using DAPVarID = int;
	using DAPStackFrameID = int;

private:
	static DebugAdapterProtocol *singleton;
	DebugAdapterParser *parser = nullptr;

	List<Ref<DAPeer>> clients;
	Ref<TCPServer> server;

	Error on_client_connected();
	void on_client_disconnected(const Ref<DAPeer> &in_peer);
	void on_debug_paused();
	void on_debug_stopped();
	void on_debug_output(const String &in_message, int in_type_arg);
	void on_debug_breaked(const bool &in_reallydid, const bool &in_can_debug, const String &in_reason, const bool &in_has_stackdump);
	void on_debug_breakpoint_toggled(const String &in_path, const int &in_line, const bool &in_enabled);
	void on_debug_stack_dump(const Array &in_stack_dump);
	void on_debug_stack_frame_vars(const int &in_size_arg);
	void on_debug_stack_frame_var(const Array &in_data_arg);
	void on_debug_data(const String &in_msg_arg, const Array &in_data_arg);

	void reset_current_info();
	void reset_ids();
	void reset_stack_info();

	int parse_variant(const Variant &in_var_arg);
	void parse_object(SceneDebuggerObject &in_obj);
	const Variant parse_object_variable(const SceneDebuggerObject::SceneDebuggerProperty &in_property);
	void parse_evaluation(DebuggerMarshalls::ScriptStackVariable &in_var_arg);

	ObjectID search_object_id(DAPVarID in_var_id);
	bool request_remote_object(const ObjectID &in_object_id);
	bool request_remote_evaluate(const String &in_eval, int in_stack_frame);

	const DAP::Source &fetch_source(const String &in_path);
	void update_source(const String &in_path);

	bool _initialized = false;
	bool _processing_breakpoint = false;
	bool _stepping = false;
	bool _processing_stackdump = false;
	int _remaining_vars = 0;
	int _current_frame = 0;
	uint64_t _request_timeout = 5000;
	bool _sync_breakpoints = false;

	String _current_request;
	Ref<DAPeer> _current_peer;

	int breakpoint_id = 0;
	int stackframe_id = 0;
	DAPVarID variable_id = 0;
	List<DAP::Breakpoint> breakpoint_list;
	HashMap<String, DAP::Source> breakpoint_source_list;
	List<DAP::StackFrame> stackframe_list;
	HashMap<DAPStackFrameID, Vector<int>> scope_list;
	HashMap<DAPVarID, Array> variable_list;

	HashMap<ObjectID, DAPVarID> object_list;
	HashSet<ObjectID> object_pending_set;

	HashMap<String, DAP::Variable> eval_list;
	HashSet<String> eval_pending_list;

public:
	friend class DebugAdapterServer;

	_FORCE_INLINE_ static DebugAdapterProtocol *get_singleton() { return singleton; }
	_FORCE_INLINE_ bool is_active() const { return _initialized && clients.size() > 0; }

	bool process_message(const String &in_text);

	String get_current_request() const { return _current_request; }
	Ref<DAPeer> get_current_peer() const { return _current_peer; }

	void notify_initialized();
	void notify_process();
	void notify_terminated();
	void notify_exited(const int &in_exitcode = 0);
	void notify_stopped_paused();
	void notify_stopped_exception(const String &in_error_arg);
	void notify_stopped_breakpoint(const int &in_id_arg);
	void notify_stopped_step();
	void notify_continued();
	void notify_output(const String &in_message, RemoteDebugger::MessageType in_type_arg);
	void notify_custom_data(const String &in_msg_arg, const Array &in_data_arg);
	void notify_breakpoint(const DAP::Breakpoint &in_breakpoint, const bool &in_enabled);

	Array update_breakpoints(const String &in_path, const Array &in_lines);

	void poll();
	Error start(int in_port_arg, const IPAddress &in_bind_ip);
	void stop();

	DebugAdapterProtocol();
	~DebugAdapterProtocol();
};
