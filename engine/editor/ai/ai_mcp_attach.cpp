/**************************************************************************/
/*  ai_mcp_attach.cpp                                                     */

#include "ai_mcp_attach.h"

#include "engine/editor/ai/ai_link_http.h"
#include "engine/editor/ai/ai_mcp_server.h"

#include "core/io/ip_address.h"
#include "core/io/json.h"
#include "core/io/stream_peer_tcp.h"
#include "core/os/os.h"

#include <cstdio>
#include <iostream>
#include <string>

namespace {

const char *NOT_OPEN = "No editor has this project open with its AI link on. Open the project in the editor, turn the AI link on, then call again.";
const int POLL_USEC = 2000;
const int CONNECT_MSEC = 5000;

// The id of a message, or null when it is a notification or not a message at all.
Variant _get_id(const String &p_line) {
	Ref<JSON> json;
	json.instantiate();
	if (json->parse(p_line) != OK || json->get_data().get_type() != Variant::DICTIONARY) {
		return Variant();
	}
	return Dictionary(json->get_data()).get("id", Variant());
}

String _fail(const String &p_line, const String &p_message) {
	const Variant id = _get_id(p_line);
	return id.get_type() == Variant::NIL ? String() : AiMcpServer::build_error(id, AiMcpAttach::UNAVAILABLE, p_message);
}

bool _connect(const Ref<StreamPeerTCP> &p_peer, int p_port) {
	if (p_peer->connect_to_host(IPAddress("127.0.0.1"), p_port) != OK) {
		return false;
	}
	const uint64_t deadline = OS::get_singleton()->get_ticks_msec() + CONNECT_MSEC;
	while (OS::get_singleton()->get_ticks_msec() < deadline) {
		p_peer->poll();
		if (p_peer->get_status() != StreamPeerTCP::STATUS_CONNECTING) {
			return p_peer->get_status() == StreamPeerTCP::STATUS_CONNECTED;
		}
		OS::get_singleton()->delay_usec(POLL_USEC);
	}
	return false;
}

// Everything the link sends until it closes the connection, which it does after each answer.
Vector<uint8_t> _read_all(const Ref<StreamPeerTCP> &p_peer) {
	Vector<uint8_t> received;
	while (true) {
		p_peer->poll();
		// The poll closes the socket once the link has hung up and nothing is left to read.
		if (p_peer->get_status() != StreamPeerTCP::STATUS_CONNECTED) {
			return received;
		}
		const int available = p_peer->get_available_bytes();
		if (available > 0) {
			const int before = received.size();
			received.resize(before + available);
			int count = 0;
			p_peer->get_partial_data(received.ptrw() + before, available, count);
			received.resize(before + count);
		} else {
			OS::get_singleton()->delay_usec(POLL_USEC);
		}
	}
}

AiMcpAttach::Reply _parse_reply(const Vector<uint8_t> &p_received) {
	AiMcpAttach::Reply reply;
	const int head_end = AiHttpHead::find_end(p_received);
	if (head_end < 0) {
		return reply;
	}
	const String head = String::utf8((const char *)p_received.ptr(), head_end);
	const Vector<String> status_line = head.get_slicec('\n', 0).strip_edges().split(" ");
	if (status_line.size() < 2 || !status_line[1].is_valid_int()) {
		return reply;
	}
	const int body_start = head_end + AiHttpHead::END_LENGTH;
	reply.reached = true;
	reply.status = status_line[1].to_int();
	reply.body = String::utf8((const char *)p_received.ptr() + body_start, p_received.size() - body_start);
	return reply;
}

bool _read_standard_input(String &r_line) {
	std::string line;
	if (!std::getline(std::cin, line)) {
		return false;
	}
	r_line = String::utf8(line.c_str(), line.size());
	return true;
}

void _write_standard_output(const String &p_line) {
	const CharString bytes = (p_line + "\n").utf8();
	fwrite(bytes.get_data(), 1, bytes.length(), stdout);
	fflush(stdout);
}

// The folder of the project the client opens, from the argument after --project.
String _get_project(const List<String> &p_arguments) {
	for (const List<String>::Element *argument = p_arguments.front(); argument; argument = argument->next()) {
		if (argument->get() == "--project" && argument->next()) {
			return argument->next()->get();
		}
	}
	return String();
}

} // namespace

String AiMcpAttach::answer(const AiLinkRecord &p_link, const Post &p_post, const String &p_line) {
	if (!p_link.is_open()) {
		return _fail(p_line, NOT_OPEN);
	}
	const Reply reply = p_post(p_link.get_port(), p_link.get_token(), p_line);
	if (!reply.reached) {
		return _fail(p_line, NOT_OPEN);
	}
	if (reply.status == 200) {
		return reply.body;
	}
	if (reply.status == 202) {
		return String();
	}
	return _fail(p_line, vformat("The editor's link answered %d. Turn the AI link off and on again in the editor.", reply.status));
}

void AiMcpAttach::run(const String &p_record_file, const Post &p_post, const ReadLine &p_read, const WriteLine &p_write) {
	String line;
	while (p_read(line)) {
		if (line.strip_edges().is_empty()) {
			continue;
		}
		const String reply = answer(AiLinkRecord::read(p_record_file), p_post, line);
		if (!reply.is_empty()) {
			p_write(reply);
		}
	}
}

AiMcpAttach::Reply AiMcpAttach::post_http(int p_port, const String &p_token, const String &p_message) {
	Ref<StreamPeerTCP> peer;
	peer.instantiate();
	if (!_connect(peer, p_port)) {
		return Reply();
	}
	const CharString body = p_message.utf8();
	const String head = vformat("POST / HTTP/1.1\r\nHost: 127.0.0.1:%d\r\nAuthorization: Bearer %s\r\nContent-Type: application/json\r\nContent-Length: %d\r\nConnection: close\r\n\r\n", p_port, p_token, body.length());
	const CharString head_bytes = head.utf8();
	if (peer->put_data((const uint8_t *)head_bytes.get_data(), head_bytes.length()) != OK || peer->put_data((const uint8_t *)body.get_data(), body.length()) != OK) {
		return Reply();
	}
	return _parse_reply(_read_all(peer));
}

int AiMcpAttach::run_from_arguments(const List<String> &p_arguments) {
	const String project = _get_project(p_arguments);
	if (project.is_empty() || !p_arguments.find("--attach")) {
		OS::get_singleton()->printerr("--mcp needs --attach and --project <folder>.\n");
		return 1;
	}
	run(AiLinkRecord::get_path_for(AiLinkRecord::get_folder(), project), post_http, _read_standard_input, _write_standard_output);
	return 0;
}
