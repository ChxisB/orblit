/**************************************************************************/
/*  ai_live_link.h                                                        */

#pragma once

#include "engine/editor/ai/ai_link_http.h"

#include "core/containers/safe_refcount.h"
#include "core/error/error_list.h"
#include "core/io/stream_peer_tcp.h"
#include "core/io/tcp_server.h"
#include "core/os/thread.h"

#include <functional>

class AiMainThread;

// Lets a program on this machine call the editor's tools over HTTP. The body of each POST is one JSON-RPC message.
// It listens on the loopback only, asks for a bearer token, and refuses a request that carries an Origin header or
// names another host, so a web page cannot reach it. It answers one request at a time, which keeps an assistant's
// calls in the order it made them. The handler runs on the main thread.
class AiLiveLink {
public:
	// The answer to a message, or an empty string for a notification.
	using Handler = std::function<String(const String &p_message)>;

private:
	// Only the time to receive a request counts. A tool call may run for as long as it needs.
	int64_t receive_timeout_msec;
	String token;
	Handler handler;
	Ref<TCPServer> server;
	Thread thread;
	SafeFlag stopping;
	AiMainThread *main_thread = nullptr;

	static void _thread_main(void *p_link);
	void _serve();
	void _answer(const Ref<StreamPeerTCP> &p_peer);
	bool _receive_head(const Ref<StreamPeerTCP> &p_peer, Vector<uint8_t> &r_received, int &r_head_end) const;
	bool _receive_body(const Ref<StreamPeerTCP> &p_peer, int64_t p_length, Vector<uint8_t> &r_received, int p_head_end) const;
	bool _receive_more(const Ref<StreamPeerTCP> &p_peer, Vector<uint8_t> &r_received, uint64_t p_deadline_msec) const;
	void _send(const Ref<StreamPeerTCP> &p_peer, int p_status, const String &p_body) const;

public:
	explicit AiLiveLink(int64_t p_receive_timeout_msec = 10000);
	~AiLiveLink();
	AiLiveLink(const AiLiveLink &) = delete;
	AiLiveLink &operator=(const AiLiveLink &) = delete;

	// Listens on a free port of the loopback. The token is what a request must carry.
	Error start(const String &p_token, const Handler &p_handler);
	// The tool call in flight is let go with no answer, and the thread ends.
	void stop();

	bool is_on() const { return server.is_valid() && server->is_listening(); }
	int get_port() const { return is_on() ? server->get_local_port() : 0; }
};
