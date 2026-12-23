/**************************************************************************/
/*  debug_adapter_protocol.cpp                                            */

#include "debug_adapter_protocol.h"

#include "core/config/project_settings.h"
#include "core/io/json.h"
#include "core/io/marshalls.h"
#include "core/object/callable_mp.h"
#include "core/os/os.h"
#include "editor/debugger/debug_adapter/debug_adapter_parser.h"
#include "editor/debugger/debug_adapter/debug_adapter_variables.h"
#include "editor/debugger/script_editor_debugger.h"
#include "editor/editor_log.h"
#include "editor/editor_node.h"
#include "editor/run/editor_run_bar.h"
#include "editor/settings/editor_settings.h"

DebugAdapterProtocol *DebugAdapterProtocol::singleton = nullptr;

static ScriptEditorDebugger *default_debugger() {
	return EditorDebuggerNode::get_singleton()->get_default_debugger();
}

Error DAPeer::handle_data() {
	if (!has_header) {
		if (!connection->get_available_bytes()) {
			return OK;
		}
		// One byte at a time, so nothing past the header is taken off the socket.
		while (!has_header) {
			if (req_pos >= DAP_MAX_BUFFER_SIZE) {
				req_pos = 0;
				RETURN_VALUE_AFTER_ERROR_MSG(ERR_OUT_OF_MEMORY, "Response header too big");
			}
			int read = 0;
			if (connection->get_partial_data(&req_buf[req_pos], 1, read) != OK) {
				return FAILED;
			}
			if (read != 1) {
				// The rest comes with a later poll.
				return ERR_BUSY;
			}
			_scan_header_byte();
		}
	}
	return _read_content();
}

// A blank line ends the header. Its one field is Content-Length.
void DAPeer::_scan_header_byte() {
	if (req_pos <= 3 || memcmp(&req_buf[req_pos - 3], "\r\n\r\n", 4) != 0) {
		req_pos++;
		return;
	}
	req_buf[req_pos - 3] = '\0';
	// Skips the "Content-Length: " in front of the number.
	content_length = String::utf8((const char *)req_buf).substr(16).to_int();
	has_header = true;
	req_pos = 0;
}

Error DAPeer::_read_content() {
	if (req_pos < content_length) {
		if (content_length > DAP_MAX_BUFFER_SIZE) {
			req_pos = 0;
			has_header = false;
			RETURN_VALUE_AFTER_ERROR_MSG(ERR_OUT_OF_MEMORY, "Response content too big");
		}
		int read = 0;
		if (connection->get_partial_data(&req_buf[req_pos], content_length - req_pos, read) != OK) {
			return FAILED;
		}
		req_pos += read;
		if (req_pos < content_length) {
			return ERR_BUSY;
		}
	}

	const String message = String::utf8((const char *)req_buf, req_pos);
	// The timeout counts from the first time the whole request is here.
	if (!timestamp) {
		timestamp = OS::get_singleton()->get_ticks_msec();
	}
	// A request that is still waiting for the debuggee stays in the buffer.
	if (DebugAdapterProtocol::get_singleton()->process_message(message)) {
		req_pos = 0;
		has_header = false;
		timestamp = 0;
	}
	return OK;
}

Error DAPeer::send_data() {
	while (!res_queue.is_empty()) {
		Dictionary message = res_queue.front()->get();
		if (!message.has("seq")) {
			message["seq"] = ++seq;
		}
		const Vector<uint8_t> bytes = format_output(message);
		for (int sent = 0; sent < bytes.size();) {
			int step = 0;
			RETURN_IF_ERROR(connection->put_partial_data(bytes.ptr() + sent, bytes.size() - sent, step));
			sent += step;
		}
		res_queue.pop_front();
	}
	return OK;
}

Vector<uint8_t> DAPeer::format_output(const Dictionary &p_message) const {
	const Vector<uint8_t> content = Variant(p_message).to_json_string().to_utf8_buffer();
	Vector<uint8_t> framed = vformat("Content-Length: %d\r\n\r\n", content.size()).to_utf8_buffer();
	framed.append_array(content);
	return framed;
}

Error DebugAdapterProtocol::on_client_connected() {
	RETURN_VALUE_IF_MSG(clients.size() >= DAP_MAX_CLIENTS, FAILED, "Max client limits reached");

	Ref<StreamPeerTCP> tcp_peer = server->take_connection();
	RETURN_VALUE_IF_MSG(tcp_peer.is_null(), FAILED, "Failed to take incoming DAP connection.");
	tcp_peer->set_no_delay(true);

	Ref<DAPeer> peer = heap_new(DAPeer);
	peer->connection = tcp_peer;
	clients.push_back(peer);

	// The client has the focus while it debugs, so the editor must not take it.
	default_debugger()->set_move_to_foreground(false);
	EditorNode::get_log()->add_message("[DAP] Connection Taken", EditorLog::MSG_TYPE_EDITOR);
	return OK;
}

void DebugAdapterProtocol::on_client_disconnected(const Ref<DAPeer> &p_peer) {
	clients.erase(p_peer);
	if (clients.is_empty()) {
		reset_ids();
		default_debugger()->set_move_to_foreground(true);
	}
	EditorNode::get_log()->add_message("[DAP] Disconnected", EditorLog::MSG_TYPE_EDITOR);
}

void DebugAdapterProtocol::reset_ids() {
	breakpoint_id = 0;
	breakpoint_list.clear();
	breakpoint_source_list.clear();

	reset_stack_info();
}

void DebugAdapterProtocol::reset_stack_info() {
	stackframe_id = 0;
	stackframe_list.clear();
	scope_list.clear();

	// 0 means "cannot be opened", so numbering starts at 1.
	variable_id = 1;
	variable_list.clear();
	object_list.clear();
	object_pending_set.clear();
}

int DebugAdapterProtocol::parse_variant(const Variant &p_value) {
	const Variant::Type type = p_value.get_type();
	if (type == Variant::OBJECT) {
		return _queue_object(p_value);
	}
	if (!DebugAdapterVariables::has_rows(type)) {
		return 0;
	}

	// Numbered before its children, which take the numbers after it.
	const int id = variable_id++;
	Array rows;
	for (const DebugAdapterVariables::Row &row : DebugAdapterVariables::list_rows(p_value)) {
		DAP::Variable variable;
		variable.name = row.name;
		variable.type = row.type;
		variable.value = row.text;
		variable.variablesReference = parse_variant(row.child);
		rows.push_back(variable.to_json());
	}
	variable_list.insert(id, rows);
	return id;
}

// Properties are only fetched once a client opens the object, as that is slow.
int DebugAdapterProtocol::_queue_object(const Variant &p_value) {
	const EncodedObjectAsID *encoded = Object::cast_to<EncodedObjectAsID>(p_value);
	if (!encoded) {
		return 0;
	}

	const ObjectID object_id = encoded->get_object_id();
	if (object_list.has(object_id)) {
		return object_list[object_id];
	}
	const int id = variable_id++;
	object_list.insert(object_id, id);
	return id;
}

DAP::Variable DebugAdapterProtocol::_make_variable(const String &p_name, const Variant &p_value) {
	DAP::Variable variable;
	variable.name = p_name;
	variable.value = p_value;
	variable.type = Variant::get_type_name(p_value.get_type());
	variable.variablesReference = parse_variant(p_value);
	return variable;
}

Dictionary DebugAdapterProtocol::_store_category(DAP::Variable &p_category, const Array &p_rows) {
	p_category.value = itos(p_rows.size());
	variable_list.insert(p_category.variablesReference, p_rows);
	return p_category.to_json();
}

void DebugAdapterProtocol::parse_object(SceneDebuggerObject &p_object) {
	// Only objects a client asked for are of any use.
	const ObjectID object_id = p_object.id;
	if (!object_pending_set.erase(object_id)) {
		return;
	}

	// Script members carry a prefix. Each group gets a category ahead of the class ones.
	static const char *const GROUPS[3] = { "Members", "Constants", "Entity" };
	Array groups[3];
	Array properties;
	// Properties listed before any category go under a nameless one.
	DAP::Variable category;
	Array rows;

	for (SceneDebuggerObject::SceneDebuggerProperty &property : p_object.properties) {
		PropertyInfo &info = property.first;
		int group = 0;
		while (group < 3 && !info.name.begins_with(String(GROUPS[group]) + "/")) {
			group++;
		}

		if (group < 3) {
			info.name = info.name.trim_prefix(String(GROUPS[group]) + "/");
			groups[group].push_back(parse_object_variable(property));
		} else if (info.type != Variant::NIL) {
			rows.push_back(parse_object_variable(property));
		} else {
			if (!rows.is_empty()) {
				properties.push_back(_store_category(category, rows));
			}
			category.name = info.name;
			category.type = "Category";
			category.variablesReference = variable_id++;
			// A new array: the stored one is shared with variable_list.
			rows = Array();
		}
	}
	if (!rows.is_empty()) {
		properties.push_back(_store_category(category, rows));
	}

	// Pushed to the front last first, so they read Members, Constants, Entity.
	for (int group = 2; group >= 0; group--) {
		if (groups[group].is_empty()) {
			continue;
		}
		DAP::Variable header;
		header.name = GROUPS[group];
		header.type = "Category";
		header.variablesReference = variable_id++;
		properties.push_front(_store_category(header, groups[group]));
	}

	RETURN_IF(!object_list.has(object_id));
	variable_list.insert(object_list[object_id], properties);
}

void DebugAdapterProtocol::parse_evaluation(DebuggerMarshalls::ScriptStackVariable &p_result) {
	// The debuggee names an evaluation after its expression.
	const String expression = p_result.name;
	if (!eval_pending_list.erase(expression)) {
		return;
	}
	eval_list.insert(expression, _make_variable(expression, p_result.value));
}

const Variant DebugAdapterProtocol::parse_object_variable(const SceneDebuggerObject::SceneDebuggerProperty &p_property) {
	const PropertyInfo &info = p_property.first;
	DAP::Variable variable = _make_variable(info.name, p_property.second);
	// The declared type says more than the value's when the value is null.
	variable.type = Variant::get_type_name(info.type);
	return variable.to_json();
}

ObjectID DebugAdapterProtocol::search_object_id(DAPVarID p_id) {
	for (const KeyValue<ObjectID, DAPVarID> &entry : object_list) {
		if (entry.value == p_id) {
			return entry.key;
		}
	}
	return ObjectID();
}

// Returns false if the answer is already on its way.
bool DebugAdapterProtocol::request_remote_object(const ObjectID &p_object_id) {
	if (object_pending_set.has(p_object_id)) {
		return false;
	}
	TypedArray<uint64_t> ids;
	ids.append(p_object_id);
	default_debugger()->request_remote_objects(ids);
	object_pending_set.insert(p_object_id);
	return true;
}

bool DebugAdapterProtocol::request_remote_evaluate(const String &p_expression, int p_stack_frame) {
	if (eval_pending_list.has(p_expression)) {
		return false;
	}
	default_debugger()->request_remote_evaluate(p_expression, p_stack_frame);
	eval_pending_list.insert(p_expression);
	return true;
}

DAP::Breakpoint DebugAdapterProtocol::_breakpoint_at(const String &p_path, int p_line) {
	DAP::Breakpoint breakpoint(fetch_source(p_path));
	breakpoint.line = p_line;
	return breakpoint;
}

const DAP::Source &DebugAdapterProtocol::fetch_source(const String &p_path) {
	const String global_path = ProjectSettings::get_singleton()->globalize_path(p_path);

	HashMap<String, DAP::Source>::Iterator found = breakpoint_source_list.find(global_path);
	if (found != breakpoint_source_list.end()) {
		return found->value;
	}
	// Checksums read the whole file, so each source is built once.
	DAP::Source &source = breakpoint_source_list.insert(global_path, DAP::Source())->value;
	source.name = global_path.get_file();
	source.path = global_path;
	source.compute_checksums();
	return source;
}

void DebugAdapterProtocol::update_source(const String &p_path) {
	const String global_path = ProjectSettings::get_singleton()->globalize_path(p_path);

	HashMap<String, DAP::Source>::Iterator found = breakpoint_source_list.find(global_path);
	if (found != breakpoint_source_list.end()) {
		found->value.compute_checksums();
	}
}

bool DebugAdapterProtocol::process_message(const String &in_text) {
	JSON json;
	RETURN_VALUE_IF_MSG(json.parse(in_text) != OK, true, "Malformed message!");
	Dictionary params = json.get_data();

	// JSON does not tell integers from floats, and the protocol wants an integer.
	if (params.has("seq")) {
		params["seq"] = (int)params["seq"];
	}

	if (OS::get_singleton()->get_ticks_msec() - _current_peer->timestamp > _request_timeout) {
		_current_peer->res_queue.push_front(parser->prepare_error_response(params, DAP::ErrorType::TIMEOUT));
		return true;
	}

	// The prefix keeps a client from calling anything but request handlers.
	const String command = "req_" + (String)params["command"];
	bool completed = true;
	if (parser->has_method(command)) {
		_current_request = params["command"];

		const Dictionary response = parser->callv(command, { params });
		if (!response.is_empty()) {
			_current_peer->res_queue.push_front(response);
		} else {
			// An empty answer means "ask again". A launch waits for configurationDone instead.
			completed = command == "req_launch";
		}
	}

	_current_request = "";
	_current_peer.unref();
	return completed;
}

void DebugAdapterProtocol::_broadcast(const Dictionary &p_event, const Ref<DAPeer> &p_skip) {
	for (const Ref<DAPeer> &peer : clients) {
		if (peer != p_skip) {
			peer->res_queue.push_back(p_event);
		}
	}
}

Ref<DAPeer> DebugAdapterProtocol::_requester_of(const char *p_request) const {
	return _current_request == p_request ? _current_peer : Ref<DAPeer>();
}

Ref<DAPeer> DebugAdapterProtocol::_launching_peer() const {
	const Ref<DAPeer> launcher = _requester_of("launch");
	return launcher.is_valid() ? launcher : _requester_of("restart");
}

void DebugAdapterProtocol::notify_initialized() {
	_current_peer->res_queue.push_back(parser->ev_initialized());
}

void DebugAdapterProtocol::notify_process() {
	_broadcast(parser->ev_process(_current_peer->attached ? "attach" : "launch"));
}

void DebugAdapterProtocol::notify_terminated() {
	_broadcast(parser->ev_terminated(), _launching_peer());
}

void DebugAdapterProtocol::notify_exited(const int &p_exit_code) {
	_broadcast(parser->ev_exited(p_exit_code), _launching_peer());
}

void DebugAdapterProtocol::notify_stopped_paused() {
	_broadcast(parser->ev_stopped_paused());
}

void DebugAdapterProtocol::notify_stopped_exception(const String &p_error) {
	_broadcast(parser->ev_stopped_exception(p_error));
}

void DebugAdapterProtocol::notify_stopped_breakpoint(const int &p_id) {
	_broadcast(parser->ev_stopped_breakpoint(p_id));
}

void DebugAdapterProtocol::notify_stopped_step() {
	_broadcast(parser->ev_stopped_step());
}

void DebugAdapterProtocol::notify_continued() {
	_broadcast(parser->ev_continued(), _requester_of("continue"));
	// Everything numbered while stopped is stale once the run goes on.
	reset_stack_info();
}

void DebugAdapterProtocol::notify_output(const String &p_message, RemoteDebugger::MessageType p_type) {
	_broadcast(parser->ev_output(p_message, p_type));
}

void DebugAdapterProtocol::notify_custom_data(const String &p_message, const Array &p_data) {
	const Dictionary event = parser->ev_custom_data(p_message, p_data);
	for (const Ref<DAPeer> &peer : clients) {
		if (peer->supportsCustomData) {
			peer->res_queue.push_back(event);
		}
	}
}

void DebugAdapterProtocol::notify_breakpoint(const DAP::Breakpoint &p_breakpoint, const bool &p_enabled) {
	_broadcast(parser->ev_breakpoint(p_breakpoint, p_enabled), _requester_of("setBreakpoints"));
}

Array DebugAdapterProtocol::update_breakpoints(const String &p_path, const Array &p_lines) {
	Array updated_breakpoints;
	for (int i = 0; i < p_lines.size(); i++) {
		const DAP::Breakpoint breakpoint = _breakpoint_at(p_path, p_lines[i]);
		const List<DAP::Breakpoint>::Element *existing = breakpoint_list.find(breakpoint);
		if (existing) {
			updated_breakpoints.push_back(existing->get().to_json());
			continue;
		}

		// The debugger signals back, and that appends to breakpoint_list.
		default_debugger()->_set_breakpoint(p_path, p_lines[i], true);
		List<DAP::Breakpoint>::Element *added_breakpoint = breakpoint_list.back();
		RETURN_VALUE_IF_NULL(added_breakpoint, Array());
		RETURN_VALUE_IF(!(added_breakpoint->get() == breakpoint), Array());
		updated_breakpoints.push_back(added_breakpoint->get().to_json());
	}

	_remove_breakpoints(p_path, p_lines);
	return updated_breakpoints;
}

// Removes the file's breakpoints that are no longer wanted.
void DebugAdapterProtocol::_remove_breakpoints(const String &p_path, const Array &p_kept_lines) {
	// Collected first, because each removal edits breakpoint_list.
	Vector<int> stale;
	for (const DAP::Breakpoint &breakpoint : breakpoint_list) {
		if (breakpoint.source->path == p_path && !p_kept_lines.has(breakpoint.line)) {
			stale.push_back(breakpoint.line);
		}
	}
	for (const int line : stale) {
		default_debugger()->_set_breakpoint(p_path, line, false);
	}
}

void DebugAdapterProtocol::on_debug_paused() {
	if (EditorRunBar::get_singleton()->get_pause_button()->is_pressed()) {
		notify_stopped_paused();
	} else {
		notify_continued();
	}
}

void DebugAdapterProtocol::on_debug_stopped() {
	notify_exited();
	notify_terminated();
	reset_ids();
}

void DebugAdapterProtocol::on_debug_output(const String &p_message, int p_type) {
	notify_output(p_message, RemoteDebugger::MessageType(p_type));
}

void DebugAdapterProtocol::on_debug_breaked(const bool &p_really, const bool &p_can_debug, const String &p_reason, const bool &p_has_stackdump) {
	if (!p_really) {
		notify_continued();
		return;
	}

	if (p_reason != "Breakpoint") {
		notify_stopped_exception(p_reason);
	} else if (_stepping) {
		notify_stopped_step();
		_stepping = false;
	} else {
		// Which breakpoint it was is known once the stack arrives.
		_processing_breakpoint = true;
	}
	_processing_stackdump = p_has_stackdump;
}

void DebugAdapterProtocol::on_debug_breakpoint_toggled(const String &p_path, const int &p_line, const bool &p_enabled) {
	DAP::Breakpoint breakpoint = _breakpoint_at(p_path, p_line);
	breakpoint.verified = true;

	if (p_enabled) {
		breakpoint.id = breakpoint_id++;
		breakpoint_list.push_back(breakpoint);
	} else {
		List<DAP::Breakpoint>::Element *existing = breakpoint_list.find(breakpoint);
		if (existing) {
			breakpoint.id = existing->get().id;
			breakpoint_list.erase(existing);
		}
	}

	notify_breakpoint(breakpoint, p_enabled);
}

void DebugAdapterProtocol::_report_breakpoint_hit(const Dictionary &p_top_frame) {
	const DAP::Breakpoint breakpoint = _breakpoint_at(p_top_frame["file"], p_top_frame["line"]);
	const List<DAP::Breakpoint>::Element *existing = breakpoint_list.find(breakpoint);
	if (existing) {
		notify_stopped_breakpoint(existing->get().id);
	}
	_processing_breakpoint = false;
}

void DebugAdapterProtocol::_load_stack_frames(const Array &p_stack) {
	stackframe_id = 0;
	stackframe_list.clear();
	scope_list.clear();

	for (int i = 0; i < p_stack.size(); i++) {
		const Dictionary info = p_stack[i];
		DAP::StackFrame frame(fetch_source(info["file"]));
		frame.id = stackframe_id++;
		frame.name = info["function"];
		frame.line = info["line"];
		frame.column = 0;
		stackframe_list.push_back(frame);

		// Each frame reserves a number for Locals, Members and Globals.
		scope_list.insert(frame.id, { variable_id, variable_id + 1, variable_id + 2 });
		variable_id += 3;
	}
}

void DebugAdapterProtocol::on_debug_stack_dump(const Array &p_stack) {
	if (_processing_breakpoint && !p_stack.is_empty()) {
		_report_breakpoint_hit(p_stack[0]);
	}
	_load_stack_frames(p_stack);
	_current_frame = 0;
	_processing_stackdump = false;
}

void DebugAdapterProtocol::on_debug_stack_frame_vars(const int &p_count) {
	_remaining_vars = p_count;
	RETURN_IF(!scope_list.has(_current_frame));
	for (const int var_id : scope_list[_current_frame]) {
		// Cleared in place: an answer still in a queue shares the array.
		variable_list[var_id].clear();
	}
}

void DebugAdapterProtocol::on_debug_stack_frame_var(const Array &p_data) {
	DebuggerMarshalls::ScriptStackVariable stack_var;
	stack_var.deserialize(p_data);

	RETURN_IF(!scope_list.has(_current_frame));
	const Vector<int> scope_ids = scope_list[_current_frame];

	RETURN_IF(scope_ids.size() != 3);
	RETURN_IF_BAD_INDEX(stack_var.type, scope_ids.size());
	const int var_id = scope_ids[stack_var.type];

	// Parsed before the lookup, since parsing adds to variable_list.
	const Dictionary row = _make_variable(stack_var.name, stack_var.value).to_json();
	variable_list[var_id].push_back(row);
	_remaining_vars--;
}

void DebugAdapterProtocol::on_debug_data(const String &p_message, const Array &p_data) {
	// These reach the clients through their own signals.
	static const char *const HANDLED[] = { "debug_enter", "debug_exit", "stack_dump", "stack_frame_vars", "stack_frame_var", "output", "request_quit" };
	for (const char *handled : HANDLED) {
		if (p_message == handled) {
			return;
		}
	}

	if (p_message == "scene:inspect_objects") {
		if (!p_data.is_empty()) {
			SceneDebuggerObject object;
			object.deserialize(p_data[0]);
			parse_object(object);
		}
	} else if (p_message == "evaluation_return") {
		DebuggerMarshalls::ScriptStackVariable result;
		result.deserialize(p_data);
		parse_evaluation(result);
	}

	notify_custom_data(p_message, p_data);
}

static bool is_broken(Error p_error) {
	return p_error != OK && p_error != ERR_BUSY;
}

void DebugAdapterProtocol::poll() {
	if (server->is_connection_available()) {
		on_client_connected();
	}

	// Dropped after the loop, which walks the client list.
	List<Ref<DAPeer>> dropped;
	for (const Ref<DAPeer> &peer : clients) {
		peer->connection->poll();
		const StreamPeerTCP::Status status = peer->connection->get_status();
		if (status == StreamPeerTCP::STATUS_NONE || status == StreamPeerTCP::STATUS_ERROR) {
			dropped.push_back(peer);
			continue;
		}
		_current_peer = peer;
		if (is_broken(peer->handle_data())) {
			dropped.push_back(peer);
		}
		if (is_broken(peer->send_data())) {
			dropped.push_back(peer);
		}
	}

	for (const Ref<DAPeer> &peer : dropped) {
		on_client_disconnected(peer);
	}
}

Error DebugAdapterProtocol::start(int p_port, const IPAddress &p_bind_ip) {
	_request_timeout = (uint64_t)_EDITOR_GET("network/debug_adapter/request_timeout");
	_sync_breakpoints = (bool)_EDITOR_GET("network/debug_adapter/sync_breakpoints");
	_initialized = true;
	return server->listen(p_port, p_bind_ip);
}

void DebugAdapterProtocol::stop() {
	for (const Ref<DAPeer> &peer : clients) {
		peer->connection->disconnect_from_host();
	}

	clients.clear();
	server->stop();
	_initialized = false;
}

DebugAdapterProtocol::DebugAdapterProtocol() {
	singleton = this;
	server.instantiate();
	parser = heap_new(DebugAdapterParser);
	reset_ids();

	EditorRunBar::get_singleton()->get_pause_button()->connect(SCENE_NAME(pressed), member_callable(this, &DebugAdapterProtocol::on_debug_paused));
	EditorDebuggerNode::get_singleton()->connect("breakpoint_toggled", member_callable(this, &DebugAdapterProtocol::on_debug_breakpoint_toggled));

	ScriptEditorDebugger *debugger = default_debugger();
	debugger->connect("stopped", member_callable(this, &DebugAdapterProtocol::on_debug_stopped));
	debugger->connect(SCENE_NAME(output), member_callable(this, &DebugAdapterProtocol::on_debug_output));
	debugger->connect("breaked", member_callable(this, &DebugAdapterProtocol::on_debug_breaked));
	debugger->connect("stack_dump", member_callable(this, &DebugAdapterProtocol::on_debug_stack_dump));
	debugger->connect("stack_frame_vars", member_callable(this, &DebugAdapterProtocol::on_debug_stack_frame_vars));
	debugger->connect("stack_frame_var", member_callable(this, &DebugAdapterProtocol::on_debug_stack_frame_var));
	debugger->connect("debug_data", member_callable(this, &DebugAdapterProtocol::on_debug_data));
}

DebugAdapterProtocol::~DebugAdapterProtocol() {
	heap_delete(parser);
}
