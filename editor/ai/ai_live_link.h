/**************************************************************************/
/*  ai_live_link.h                                                        */

#pragma once

#include "editor/ai/ai_link_http.h"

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
	using Handler = std::function<String(const String &in_message)>;

private:
	// Only the time to receive a request counts. A tool call may run for as long as it needs.
	int64_t receive_timeout_msec;
	String token;
	Handler handler;
	Ref<TCPServer> server;
	Thread thread;
	SafeFlag stopping;
	AiMainThread *main_thread = nullptr;

	static void _thread_main(void *in_link);
	void _serve();
	void _answer(const Ref<StreamPeerTCP> &in_peer);
	bool _receive_head(const Ref<StreamPeerTCP> &in_peer, Vector<uint8_t> &out_received, int &out_head_end) const;
	bool _receive_body(const Ref<StreamPeerTCP> &in_peer, int64_t in_length_arg, Vector<uint8_t> &out_received, int in_head_end) const;
	bool _receive_more(const Ref<StreamPeerTCP> &in_peer, Vector<uint8_t> &out_received, uint64_t in_deadline_msec) const;
	void _send(const Ref<StreamPeerTCP> &in_peer, int in_status, const String &in_body) const;

public:
	explicit AiLiveLink(int64_t in_receive_timeout_msec = 10000);
	~AiLiveLink();
	AiLiveLink(const AiLiveLink &) = delete;
	AiLiveLink &operator=(const AiLiveLink &) = delete;

	// Listens on a free port of the loopback. The token is what a request must carry.
	Error start(const String &in_token, const Handler &in_handler);
	// The tool call in flight is let go with no answer, and the thread ends.
	void stop();

	bool is_on() const { return server.is_valid() && server->is_listening(); }
	int get_port() const { return is_on() ? server->get_local_port() : 0; }
};
