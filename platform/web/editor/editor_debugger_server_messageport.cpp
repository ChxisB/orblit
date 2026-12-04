/**************************************************************************/
/*  editor_debugger_server_messageport.cpp                                */

#include "editor_debugger_server_messageport.h"

#include "editor/editor_log.h"
#include "editor/editor_node.h"

extern "C" {
bool orblit_js_editor_debugger_active();
void orblit_js_editor_debugger_cb(void (*in_callback)(int in_id_arg));
}

EditorDebuggerServerMessagePort *EditorDebuggerServerMessagePort::singleton = nullptr;

void EditorDebuggerServerMessagePort::_add_session(int in_session_arg) {
	RETURN_IF_NULL(singleton);
	singleton->pending.push_back(in_session_arg);
}

void EditorDebuggerServerMessagePort::initialize() {
	EditorDebuggerServer::register_protocol_handler("messageport://", EditorDebuggerServerMessagePort::create);
}

void EditorDebuggerServerMessagePort::poll() {
}

String EditorDebuggerServerMessagePort::get_uri() const {
	return "messageport://";
}

Error EditorDebuggerServerMessagePort::start(const String &in_uri) {
	orblit_js_editor_debugger_cb(&_add_session);
	return OK;
}

void EditorDebuggerServerMessagePort::stop() {
	orblit_js_editor_debugger_cb(nullptr);
	pending.clear();
}

bool EditorDebuggerServerMessagePort::is_active() const {
	return orblit_js_editor_debugger_active();
}

bool EditorDebuggerServerMessagePort::is_connection_available() const {
	return pending.size();
}

Ref<RemoteDebuggerPeer> EditorDebuggerServerMessagePort::take_connection() {
	RETURN_VALUE_IF(!is_connection_available(), Ref<RemoteDebuggerPeer>());
	Ref<RemoteDebuggerPeerMessagePort> peer = heap_new(RemoteDebuggerPeerMessagePort(pending.front()->get()));
	pending.pop_front();
	return peer;
}

EditorDebuggerServerMessagePort::EditorDebuggerServerMessagePort() {
	RETURN_IF(singleton != nullptr);
	singleton = this;
}

EditorDebuggerServerMessagePort::~EditorDebuggerServerMessagePort() {
	stop();
	singleton = nullptr;
}

Ref<EditorDebuggerServer> EditorDebuggerServerMessagePort::create(const String &in_protocol) {
	RETURN_VALUE_IF(in_protocol != "messageport://", nullptr);
	return heap_new(EditorDebuggerServerMessagePort);
}
