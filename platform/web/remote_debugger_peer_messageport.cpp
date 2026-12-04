/**************************************************************************/
/*  remote_debugger_peer_messageport.cpp                                  */

#include "remote_debugger_peer_messageport.h"

#include "core/config/project_settings.h"
#include "core/io/marshalls.h"

extern "C" {
int orblit_js_debugger_bind(int in_id_arg, void (*in_callback)(void *in_ref, const uint8_t *in_buffer_arg, size_t in_len_arg), void *in_ref);
void orblit_js_debugger_post(int in_id_arg, const uint8_t *in_buffer_arg, size_t in_len_arg);
int orblit_js_debugger_active(int in_id_arg);
void orblit_js_debugger_unbind(int in_id_arg);
}

void RemoteDebuggerPeerMessagePort::on_debug_message(void *in_ref, const uint8_t *in_buffer_arg, size_t in_len_arg) {
	RemoteDebuggerPeerMessagePort *peer = static_cast<RemoteDebuggerPeerMessagePort *>(in_ref);
	RETURN_IF(peer->in_queue.size() >= peer->max_queued_messages);
	Variant var;
	Error err = decode_variant(var, in_buffer_arg, in_len_arg);
	RETURN_IF(err != OK);
	RETURN_IF(var.get_type() != Variant::ARRAY);
	peer->in_queue.push_back(var);
}

Error RemoteDebuggerPeerMessagePort::connect_to_host(const String &in_uri) {
	_js_id = orblit_js_debugger_bind(-1, &on_debug_message, this);
	return _js_id != -1 ? OK : FAILED;
}

bool RemoteDebuggerPeerMessagePort::is_peer_connected() {
	if (_js_id == -1) {
		return false;
	}
	return orblit_js_debugger_active(_js_id);
}

void RemoteDebuggerPeerMessagePort::poll() {
}

int RemoteDebuggerPeerMessagePort::get_max_message_size() const {
	return out_buffer.size();
}

bool RemoteDebuggerPeerMessagePort::has_message() {
	return in_queue.size() > 0;
}

Array RemoteDebuggerPeerMessagePort::get_message() {
	RETURN_VALUE_IF(in_queue.is_empty(), Array());
	const Array msg = in_queue.front()->get();
	in_queue.pop_front();
	return msg;
}

Error RemoteDebuggerPeerMessagePort::put_message(const Array &in_arr) {
	if (_js_id == -1) {
		return ERR_UNCONFIGURED;
	}
	Variant v = in_arr;
	int size = 0;
	Error err = encode_variant(v, nullptr, size);
	RETURN_VALUE_IF(err != OK || size < 1 || size > out_buffer.size(), FAILED);
	encode_variant(v, out_buffer.ptrw(), size);
	orblit_js_debugger_post(_js_id, out_buffer.ptr(), size);
	return OK;
}

void RemoteDebuggerPeerMessagePort::close() {
	if (_js_id == -1) {
		return;
	}
	orblit_js_debugger_unbind(_js_id);
	_js_id = -1;
}

bool RemoteDebuggerPeerMessagePort::can_block() const {
	return false;
}

RemoteDebuggerPeerMessagePort::RemoteDebuggerPeerMessagePort(int in_id_arg) {
	max_queued_messages = (int)GET_PROJECT_SETTING("network/limits/debugger/max_queued_messages");
	out_buffer.resize(1 << 18);
	if (in_id_arg != -1) {
		_js_id = orblit_js_debugger_bind(in_id_arg, &on_debug_message, this);
		RETURN_IF(_js_id == -1);
	}
}

RemoteDebuggerPeerMessagePort::~RemoteDebuggerPeerMessagePort() {
	close();
}

Ref<RemoteDebuggerPeer> RemoteDebuggerPeerMessagePort::create(const String &in_uri) {
	RETURN_VALUE_IF(!in_uri.begins_with("messageport://"), nullptr);
	Ref<RemoteDebuggerPeerMessagePort> peer;
	peer.instantiate();
	Error err = peer->connect_to_host(in_uri);
	if (err != OK) {
		return nullptr;
	}
	return peer;
}
