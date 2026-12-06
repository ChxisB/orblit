/**************************************************************************/
/*  ai_live_link.cpp                                                      */

#include "ai_live_link.h"

#include "engine/editor/ai/ai_link_http.h"
#include "engine/editor/ai/ai_main_thread.h"

#include "core/os/os.h"

namespace {

const int POLL_USEC = 2000;
const int MAX_HEAD_BYTES = 16 * 1024;

String _text_of(const Vector<uint8_t> &p_bytes, int p_from, int p_to) {
	return String::utf8((const char *)p_bytes.ptr() + p_from, p_to - p_from);
}

} // namespace

AiLiveLink::AiLiveLink(int64_t p_receive_timeout_msec) :
		receive_timeout_msec(p_receive_timeout_msec) {}

AiLiveLink::~AiLiveLink() {
	stop();
}

Error AiLiveLink::start(const String &p_token, const Handler &p_handler) {
	if (is_on()) {
		return ERR_ALREADY_IN_USE;
	}
	server.instantiate();
	// Port 0 asks for any free port, and the address keeps the link on this computer only.
	const Error listening = server->listen(0, IPAddress("127.0.0.1"));
	if (listening != OK) {
		server.unref();
		return listening;
	}
	token = p_token;
	handler = p_handler;
	stopping.clear();
	main_thread = memnew(AiMainThread);
	thread.start(_thread_main, this);
	return OK;
}

void AiLiveLink::stop() {
	if (!thread.is_started()) {
		return;
	}
	stopping.set();
	// The thread may be waiting on the main thread, which is this one, so it is let go before the join.
	main_thread->close();
	thread.wait_to_finish();
	memdelete(main_thread);
	main_thread = nullptr;
	server->stop();
	server.unref();
}

void AiLiveLink::_thread_main(void *p_link) {
	static_cast<AiLiveLink *>(p_link)->_serve();
}

void AiLiveLink::_serve() {
	while (!stopping.is_set()) {
		const Ref<StreamPeerTCP> peer = server->take_connection();
		if (peer.is_null()) {
			OS::get_singleton()->delay_usec(POLL_USEC);
			continue;
		}
		_answer(peer);
		peer->disconnect_from_host();
	}
}

bool AiLiveLink::_receive_more(const Ref<StreamPeerTCP> &p_peer, Vector<uint8_t> &r_received, uint64_t p_deadline_msec) const {
	while (OS::get_singleton()->get_ticks_msec() < p_deadline_msec && !stopping.is_set()) {
		p_peer->poll();
		if (p_peer->get_status() != StreamPeerTCP::STATUS_CONNECTED) {
			return false;
		}
		const int available = p_peer->get_available_bytes();
		if (available > 0) {
			const int before = r_received.size();
			r_received.resize(before + available);
			int received = 0;
			const Error error = p_peer->get_partial_data(r_received.ptrw() + before, available, received);
			r_received.resize(before + received);
			return error == OK;
		}
		OS::get_singleton()->delay_usec(POLL_USEC);
	}
	return false;
}

bool AiLiveLink::_receive_head(const Ref<StreamPeerTCP> &p_peer, Vector<uint8_t> &r_received, int &r_head_end) const {
	const uint64_t deadline = OS::get_singleton()->get_ticks_msec() + receive_timeout_msec;
	r_head_end = AiHttpHead::find_end(r_received);
	while (r_head_end < 0 && r_received.size() <= MAX_HEAD_BYTES) {
		if (!_receive_more(p_peer, r_received, deadline)) {
			return false;
		}
		r_head_end = AiHttpHead::find_end(r_received);
	}
	return r_head_end >= 0;
}

bool AiLiveLink::_receive_body(const Ref<StreamPeerTCP> &p_peer, int64_t p_length, Vector<uint8_t> &r_received, int p_head_end) const {
	// A client that promises a body and stops sending would hold the one thread that serves every call, so the
	// request is dropped when the body is late.
	const uint64_t deadline = OS::get_singleton()->get_ticks_msec() + receive_timeout_msec;
	const int64_t wanted = p_head_end + AiHttpHead::END_LENGTH + p_length;
	while (r_received.size() < wanted) {
		if (!_receive_more(p_peer, r_received, deadline)) {
			return false;
		}
	}
	return true;
}

// A client that stops reading would hold the one thread that serves every call, so a send that stalls is dropped.
void AiLiveLink::_send(const Ref<StreamPeerTCP> &p_peer, int p_status, const String &p_body) const {
	const CharString bytes = AiLinkRules::build_response(p_status, p_body).utf8();
	const uint64_t deadline = OS::get_singleton()->get_ticks_msec() + receive_timeout_msec;
	int total = 0;
	while (total < bytes.length() && OS::get_singleton()->get_ticks_msec() < deadline && !stopping.is_set()) {
		int sent = 0;
		if (p_peer->put_partial_data((const uint8_t *)bytes.get_data() + total, bytes.length() - total, sent) != OK) {
			return;
		}
		total += sent;
		if (sent == 0) {
			OS::get_singleton()->delay_usec(POLL_USEC);
		}
	}
}

void AiLiveLink::_answer(const Ref<StreamPeerTCP> &p_peer) {
	Vector<uint8_t> received;
	int head_end = -1;
	if (!_receive_head(p_peer, received, head_end)) {
		return;
	}
	const AiHttpHead head = AiHttpHead::parse(_text_of(received, 0, head_end));
	const int refusal = AiLinkRules::get_refusal(head, token, get_port());
	if (refusal != 200) {
		_send(p_peer, refusal, String());
		return;
	}
	const int64_t length = head.get_content_length();
	if (!_receive_body(p_peer, length, received, head_end)) {
		return;
	}
	const String message = _text_of(received, head_end + AiHttpHead::END_LENGTH, head_end + AiHttpHead::END_LENGTH + length);
	String answer;
	if (main_thread->run([this, &message]() { return handler(message); }, answer) != OK) {
		return;
	}
	_send(p_peer, answer.is_empty() ? 202 : 200, answer);
}
