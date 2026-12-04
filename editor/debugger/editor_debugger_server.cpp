/**************************************************************************/
/*  editor_debugger_server.cpp                                            */

#include "editor_debugger_server.h"

#include "core/io/tcp_server.h"
#include "core/io/uds_server.h"
#include "core/os/thread.h"
#include "editor/editor_log.h"
#include "editor/editor_node.h"
#include "editor/settings/editor_settings.h"

template <typename T>
class EditorDebuggerServerSocket : public EditorDebuggerServer {
	ORBLIT_SOFTCLASS(EditorDebuggerServerSocket, EditorDebuggerServer);

protected:
	Ref<T> server;
	String endpoint;

public:
	virtual void poll() override {}
	virtual String get_uri() const override;
	virtual void stop() override;
	virtual bool is_active() const override;
	virtual bool is_connection_available() const override;
	virtual Ref<RemoteDebuggerPeer> take_connection() override;

	EditorDebuggerServerSocket();
};

class EditorDebuggerServerTCP : public EditorDebuggerServerSocket<TCPServer> {
public:
	static Ref<EditorDebuggerServer> create(const String &in_protocol);

	virtual Error start(const String &in_uri) override;
};

Ref<EditorDebuggerServer> EditorDebuggerServerTCP::create(const String &in_protocol) {
	RETURN_VALUE_IF(in_protocol != "tcp://", nullptr);
	return heap_new(EditorDebuggerServerTCP);
}

template <typename T>
EditorDebuggerServerSocket<T>::EditorDebuggerServerSocket() {
	server.instantiate();
}

template <typename T>
String EditorDebuggerServerSocket<T>::get_uri() const {
	return endpoint;
}

Error EditorDebuggerServerTCP::start(const String &in_uri) {
	// Default host and port
	String bind_host = (String)GET_EDITOR_SETTING("network/debug/remote_host");
	int bind_port = (int)GET_EDITOR_SETTING("network/debug/remote_port");

	// Optionally override
	if (!in_uri.is_empty() && in_uri != "tcp://") {
		String scheme, path, fragment;
		Error err = in_uri.parse_url(scheme, bind_host, bind_port, path, fragment);
		RETURN_VALUE_IF(err != OK, ERR_INVALID_PARAMETER);
		RETURN_VALUE_IF(!bind_host.is_valid_ip_address() && bind_host != "*", ERR_INVALID_PARAMETER);
	}

	// Try listening on ports
	const int max_attempts = 5;
	for (int attempt = 1;; ++attempt) {
		const Error err = server->listen(bind_port, bind_host);
		if (err == OK) {
			break;
		}
		if (attempt >= max_attempts) {
			EditorNode::get_log()->add_message(vformat("Cannot listen on port %d, remote debugging unavailable.", bind_port), EditorLog::MSG_TYPE_ERROR);
			return err;
		}
		int last_port = bind_port++;
		EditorNode::get_log()->add_message(vformat("Cannot listen on port %d, trying %d instead.", last_port, bind_port), EditorLog::MSG_TYPE_WARNING);
	}

	// Endpoint that the client should connect to
	endpoint = vformat("tcp://%s:%d", bind_host, bind_port);

	return OK;
}

template <typename T>
void EditorDebuggerServerSocket<T>::stop() {
	server->stop();
}

template <typename T>
bool EditorDebuggerServerSocket<T>::is_active() const {
	return server->is_listening();
}

template <typename T>
bool EditorDebuggerServerSocket<T>::is_connection_available() const {
	return server->is_listening() && server->is_connection_available();
}

template <typename T>
Ref<RemoteDebuggerPeer> EditorDebuggerServerSocket<T>::take_connection() {
	const Ref<RemoteDebuggerPeer> out;
	RETURN_VALUE_IF(!is_connection_available(), out);
	Ref<StreamPeerSocket> stream = server->take_socket_connection();
	RETURN_VALUE_IF(stream.is_null(), out);
	return heap_new(RemoteDebuggerPeerTCP(stream));
}

class EditorDebuggerServerUDS : public EditorDebuggerServerSocket<UDSServer> {
public:
	static Ref<EditorDebuggerServer> create(const String &in_protocol);

	virtual Error start(const String &in_uri) override;
};

Ref<EditorDebuggerServer> EditorDebuggerServerUDS::create(const String &in_protocol) {
	RETURN_VALUE_IF(in_protocol != "unix://", nullptr);
	return heap_new(EditorDebuggerServerUDS);
}

Error EditorDebuggerServerUDS::start(const String &in_uri) {
	String bind_path = in_uri.is_empty() ? String("/tmp/orblit_debugger.sock") : in_uri.replace("unix://", "");

	const Error err = server->listen(bind_path);
	if (err != OK) {
		EditorNode::get_log()->add_message(vformat("Cannot listen at path %s, remote debugging unavailable.", bind_path), EditorLog::MSG_TYPE_ERROR);
		return err;
	}
	endpoint = "unix://" + bind_path;
	return OK;
}

/// EditorDebuggerServer
HashMap<StringName, EditorDebuggerServer::CreateServerFunc> EditorDebuggerServer::protocols;

Ref<EditorDebuggerServer> EditorDebuggerServer::create(const String &in_protocol) {
	CreateServerFunc *create_fn = protocols.getptr(in_protocol);
	RETURN_VALUE_IF_NULL(create_fn, nullptr);
	return (*create_fn)(in_protocol);
}

void EditorDebuggerServer::register_protocol_handler(const String &in_protocol, CreateServerFunc in_func_arg) {
	RETURN_IF(protocols.has(in_protocol));
	protocols[in_protocol] = in_func_arg;
}

void EditorDebuggerServer::initialize() {
	register_protocol_handler("tcp://", EditorDebuggerServerTCP::create);
#if defined(UNIX_ENABLED)
	register_protocol_handler("unix://", EditorDebuggerServerUDS::create);
#endif
}

void EditorDebuggerServer::deinitialize() {
	protocols.clear();
}
