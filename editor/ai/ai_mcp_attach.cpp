/**************************************************************************/
/*  ai_mcp_attach.cpp                                                     */

#include "ai_mcp_attach.h"

#include "core/io/ip_address.h"
#include "core/io/json.h"
#include "core/io/stream_peer_tcp.h"
#include "core/os/os.h"
#include "editor/ai/ai_link_http.h"
#include "editor/ai/ai_mcp_server.h"

#include <cstdio>
#include <iostream>
#include <string>

namespace {

const char *NOT_OPEN = "No editor has this project open with its AI link on. Open the project in the editor, turn the AI link on, then call again.";
const int POLL_USEC = 2000;
const int CONNECT_MSEC = 5000;

// The id of a message, or null when it is a notification or not a message at all.
Variant _get_id(const String &in_line) {
	Ref<JSON> json;
	json.instantiate();
	if (json->parse(in_line) != OK || json->get_data().get_type() != Variant::DICTIONARY) {
		return Variant();
	}
	return Dictionary(json->get_data()).get("id", Variant());
}

String _fail(const String &in_line, const String &in_message) {
	const Variant id = _get_id(in_line);
	return id.get_type() == Variant::NIL ? String() : AiMcpServer::build_error(id, AiMcpAttach::UNAVAILABLE, in_message);
}

bool _connect(const Ref<StreamPeerTCP> &in_peer, int in_port_arg) {
	if (in_peer->connect_to_host(IPAddress("127.0.0.1"), in_port_arg) != OK) {
		return false;
	}
	const uint64_t deadline = OS::get_singleton()->get_ticks_msec() + CONNECT_MSEC;
	while (OS::get_singleton()->get_ticks_msec() < deadline) {
		in_peer->poll();
		if (in_peer->get_status() != StreamPeerTCP::STATUS_CONNECTING) {
			return in_peer->get_status() == StreamPeerTCP::STATUS_CONNECTED;
		}
		OS::get_singleton()->delay_usec(POLL_USEC);
	}
	return false;
}

// Everything the link sends until it closes the connection, which it does after each answer.
Vector<uint8_t> _read_all(const Ref<StreamPeerTCP> &in_peer) {
	Vector<uint8_t> received;
	while (true) {
		in_peer->poll();
		// The poll closes the socket once the link has hung up and nothing is left to read.
		if (in_peer->get_status() != StreamPeerTCP::STATUS_CONNECTED) {
			return received;
		}
		const int available = in_peer->get_available_bytes();
		if (available > 0) {
			const int before = received.size();
			received.resize(before + available);
			int count = 0;
			in_peer->get_partial_data(received.ptrw() + before, available, count);
			received.resize(before + count);
		} else {
			OS::get_singleton()->delay_usec(POLL_USEC);
		}
	}
}

AiMcpAttach::Reply _parse_reply(const Vector<uint8_t> &in_received) {
	AiMcpAttach::Reply reply;
	const int head_end = AiHttpHead::find_end(in_received);
	if (head_end < 0) {
		return reply;
	}
	const String head = String::utf8((const char *)in_received.ptr(), head_end);
	const Vector<String> status_line = head.get_slicec('\n', 0).strip_edges().split(" ");
	if (status_line.size() < 2 || !status_line[1].is_valid_int()) {
		return reply;
	}
	const int body_start = head_end + AiHttpHead::END_LENGTH;
	reply.reached = true;
	reply.status = status_line[1].to_int();
	reply.body = String::utf8((const char *)in_received.ptr() + body_start, in_received.size() - body_start);
	return reply;
}

bool _read_standard_input(String &out_line_arg) {
	std::string line;
	if (!std::getline(std::cin, line)) {
		return false;
	}
	out_line_arg = String::utf8(line.c_str(), line.size());
	return true;
}

void _write_standard_output(const String &in_line) {
	const CharString bytes = (in_line + "\n").utf8();
	fwrite(bytes.get_data(), 1, bytes.length(), stdout);
	fflush(stdout);
}

// The folder of the project the client opens, from the argument after --project.
String _get_project(const List<String> &in_arguments) {
	for (const List<String>::Element *argument = in_arguments.front(); argument; argument = argument->next()) {
		if (argument->get() == "--project" && argument->next()) {
			return argument->next()->get();
		}
	}
	return String();
}

} // namespace

String AiMcpAttach::answer(const AiLinkRecord &in_link, const Post &in_post, const String &in_line) {
	if (!in_link.is_open()) {
		return _fail(in_line, NOT_OPEN);
	}
	const Reply reply = in_post(in_link.get_port(), in_link.get_token(), in_line);
	if (!reply.reached) {
		return _fail(in_line, NOT_OPEN);
	}
	if (reply.status == 200) {
		return reply.body;
	}
	if (reply.status == 202) {
		return String();
	}
	return _fail(in_line, vformat("The editor's link answered %d. Turn the AI link off and on again in the editor.", reply.status));
}

void AiMcpAttach::run(const String &in_record_file, const Post &in_post, const ReadLine &in_read, const WriteLine &in_write) {
	String line;
	while (in_read(line)) {
		if (line.strip_edges().is_empty()) {
			continue;
		}
		const String reply = answer(AiLinkRecord::read(in_record_file), in_post, line);
		if (!reply.is_empty()) {
			in_write(reply);
		}
	}
}

AiMcpAttach::Reply AiMcpAttach::post_http(int in_port_arg, const String &in_token, const String &in_message) {
	Ref<StreamPeerTCP> peer;
	peer.instantiate();
	if (!_connect(peer, in_port_arg)) {
		return Reply();
	}
	const CharString body = in_message.utf8();
	const String head = vformat("POST / HTTP/1.1\r\nHost: 127.0.0.1:%d\r\nAuthorization: Bearer %s\r\nContent-Type: application/json\r\nContent-Length: %d\r\nConnection: close\r\n\r\n", in_port_arg, in_token, body.length());
	const CharString head_bytes = head.utf8();
	if (peer->put_data((const uint8_t *)head_bytes.get_data(), head_bytes.length()) != OK || peer->put_data((const uint8_t *)body.get_data(), body.length()) != OK) {
		return Reply();
	}
	return _parse_reply(_read_all(peer));
}

int AiMcpAttach::run_from_arguments(const List<String> &in_arguments) {
	const String project = _get_project(in_arguments);
	if (project.is_empty() || !in_arguments.find("--attach")) {
		OS::get_singleton()->printerr("--mcp needs --attach and --project <folder>.\n");
		return 1;
	}
	run(AiLinkRecord::get_path_for(AiLinkRecord::get_folder(), project), post_http, _read_standard_input, _write_standard_output);
	return 0;
}
