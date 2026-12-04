/**************************************************************************/
/*  remote_debugger_peer.cpp                                              */

#include "remote_debugger_peer.h"

#include "core/config/project_settings.h"
#include "core/io/marshalls.h"
#include "core/io/stream_peer_socket.h"
#include "core/io/stream_peer_tcp.h"
#include "core/io/stream_peer_uds.h"
#include "core/os/os.h"

bool RemoteDebuggerPeerTCP::is_peer_connected() {
	return connected.is_set();
}

int RemoteDebuggerPeerTCP::_get_queued_in() const {
	MutexLock lock(mutex);
	return in_queue.size();
}

bool RemoteDebuggerPeerTCP::has_message() {
	return _get_queued_in() > 0;
}

Array RemoteDebuggerPeerTCP::get_message() {
	MutexLock lock(mutex);
	List<Array>::Element *E = in_queue.front();
	RETURN_VALUE_IF_NULL_MSG(E, Array(), "No remote debugger messages in queue.");

	Array out = E->get();
	in_queue.pop_front();
	return out;
}

Error RemoteDebuggerPeerTCP::put_message(const Array &in_arr) {
	MutexLock lock(mutex);
	if (out_queue.size() >= max_queued_messages) {
		return ERR_OUT_OF_MEMORY;
	}

	out_queue.push_back(in_arr);
	return OK;
}

int RemoteDebuggerPeerTCP::get_max_message_size() const {
	return 8 << 20; // 8 MiB
}

void RemoteDebuggerPeerTCP::close() {
	running.clear();
	if (thread.is_started()) {
		thread.wait_to_finish();
	}
	tcp_client->disconnect_from_host();
	out_buf.clear();
	in_buf.clear();
}

RemoteDebuggerPeerTCP::RemoteDebuggerPeerTCP() {
	// This means remote debugger takes 16 MiB just because it exists...
	in_buf.resize((8 << 20) + 4); // 8 MiB should be way more than enough (need 4 extra bytes for encoding packet size).
	out_buf.resize(8 << 20); // 8 MiB should be way more than enough
}

RemoteDebuggerPeerTCP::RemoteDebuggerPeerTCP(Ref<StreamPeerSocket> in_stream) :
		RemoteDebuggerPeerTCP() {
	ASSERT_IN_DEV_BUILD(in_stream.is_valid());
	tcp_client = in_stream;
	connected.set();
	running.set();
	thread.start(_thread_func, this);
}

RemoteDebuggerPeerTCP::~RemoteDebuggerPeerTCP() {
	close();
}

void RemoteDebuggerPeerTCP::_write_out() {
	while (tcp_client->get_status() == StreamPeerTCP::STATUS_CONNECTED && tcp_client->wait(NetSocket::POLL_TYPE_OUT) == OK) {
		uint8_t *buf = out_buf.ptrw();
		if (out_left <= 0) {
			mutex.lock();
			List<Array>::Element *E = out_queue.front();
			if (!E) {
				mutex.unlock();
				break;
			}
			Variant var = E->get();
			out_queue.pop_front();
			mutex.unlock();
			int size = 0;
			Error err = encode_variant(var, nullptr, size);
			CONTINUE_IF(err != OK || size > out_buf.size() - 4); // 4 bytes separator.
			encode_uint32(size, buf);
			encode_variant(var, buf + 4, size);
			out_left = size + 4;
			out_pos = 0;
		}
		int sent = 0;
		tcp_client->put_partial_data(buf + out_pos, out_left, sent);
		out_left -= sent;
		out_pos += sent;
	}
}

void RemoteDebuggerPeerTCP::_read_in() {
	while (tcp_client->get_status() == StreamPeerTCP::STATUS_CONNECTED && tcp_client->wait(NetSocket::POLL_TYPE_IN) == OK) {
		uint8_t *buf = in_buf.ptrw();
		Error err = OK;
		if (in_left <= 0) {
			if (_get_queued_in() > max_queued_messages) {
				break; // Too many messages already in queue.
			}
			if (tcp_client->get_available_bytes() < 4) {
				break; // Need 4 more bytes.
			}
			uint32_t size = 0;
			int read = 0;
			err = tcp_client->get_partial_data((uint8_t *)&size, 4, read);
			if (err != OK || read != 4) {
				_disconnect_with_error("Remote debugger: Connection lost while reading packet size.");
				return;
			}
			if (size > (uint32_t)in_buf.size()) {
				_disconnect_with_error(vformat("Remote debugger: Packet too large (%s > %s bytes). Disconnecting.", String::num_uint64(size), String::num_int64(in_buf.size())));
				return;
			}
			in_left = size;
			in_pos = 0;
		}
		int read = 0;
		err = tcp_client->get_partial_data(buf + in_pos, in_left, read);
		if (err != OK || read == 0) {
			_disconnect_with_error("Remote debugger: Connection lost while reading packet payload.");
			return;
		}
		in_left -= read;
		in_pos += read;
		if (in_left == 0) {
			Variant var;
			err = decode_variant(var, buf, in_pos, &read);
			CONTINUE_IF(read != in_pos || err != OK);
			CONTINUE_IF_MSG(var.get_type() != Variant::ARRAY, "Malformed packet received, not an Array.");
			MutexLock lock(mutex);
			in_queue.push_back(var);
		}
	}
}

Error RemoteDebuggerPeerTCP::_try_connect(Ref<StreamPeerSocket> in_tcp_client) {
	const int tries = 6;
	const int waits[tries] = { 1, 10, 100, 1000, 1000, 1000 };

	for (int i = 0; i < tries; i++) {
		in_tcp_client->poll();
		if (in_tcp_client->get_status() == StreamPeerTCP::STATUS_CONNECTED) {
			print_verbose("Remote Debugger: Connected!");
			break;
		} else {
			const int ms = waits[i];
			OS::get_singleton()->delay_usec(ms * 1000);
			print_verbose("Remote Debugger: Connection failed with status: '" + String::num_int64(in_tcp_client->get_status()) + "', retrying in " + String::num_int64(ms) + " msec.");
		}
	}

	if (in_tcp_client->get_status() != StreamPeerTCP::STATUS_CONNECTED) {
		PRINT_ERROR(vformat("Remote Debugger: Unable to connect. Status: %s.", String::num_int64(in_tcp_client->get_status())));
		return FAILED;
	}
	return OK;
}

void RemoteDebuggerPeerTCP::_thread_func(void *in_ud) {
	// Update in time for 144hz monitors
	const uint64_t min_tick = 6900;
	RemoteDebuggerPeerTCP *peer = static_cast<RemoteDebuggerPeerTCP *>(in_ud);
	while (peer->running.is_set() && peer->is_peer_connected()) {
		uint64_t ticks_usec = OS::get_singleton()->get_ticks_usec();
		peer->_poll();
		if (!peer->is_peer_connected()) {
			break;
		}
		ticks_usec = OS::get_singleton()->get_ticks_usec() - ticks_usec;
		if (ticks_usec < min_tick) {
			OS::get_singleton()->delay_usec(min_tick - ticks_usec);
		}
	}
}

void RemoteDebuggerPeerTCP::poll() {
	// Nothing to do, polling is done in thread.
}

void RemoteDebuggerPeerTCP::_poll() {
	tcp_client->poll();
	if (connected.is_set()) {
		_write_out();
		_read_in();
		connected.set_to(tcp_client->get_status() == StreamPeerTCP::STATUS_CONNECTED);
	}
}

Ref<RemoteDebuggerPeer> RemoteDebuggerPeerTCP::create_tcp(const String &in_uri) {
	RETURN_VALUE_IF(!in_uri.begins_with("tcp://"), nullptr);

	String debug_host = in_uri.replace("tcp://", "");
	uint16_t debug_port = 6007;

	if (debug_host.contains_char(':')) {
		int sep_pos = debug_host.rfind_char(':');
		debug_port = debug_host.substr(sep_pos + 1).to_int();
		debug_host = debug_host.substr(0, sep_pos);
	}

	IPAddress ip;
	if (debug_host.is_valid_ip_address()) {
		ip = debug_host;
	} else {
		ip = IP::get_singleton()->resolve_hostname(debug_host);
	}

	Ref<StreamPeerTCP> stream;
	stream.instantiate();
	RETURN_VALUE_IF_MSG(stream->connect_to_host(ip, debug_port) != OK, nullptr, vformat("Remote Debugger: Unable to connect to host '%s:%d'.", debug_host, debug_port));
	RETURN_VALUE_IF(_try_connect(stream), nullptr);
	return heap_new(RemoteDebuggerPeerTCP(stream));
}

Ref<RemoteDebuggerPeer> RemoteDebuggerPeerTCP::create_unix(const String &in_uri) {
	RETURN_VALUE_IF(!in_uri.begins_with("unix://"), nullptr);

	String debug_path = in_uri.replace("unix://", "");
	Ref<StreamPeerUDS> stream;
	stream.instantiate();
	Error err = stream->connect_to_host(debug_path);
	RETURN_VALUE_IF_MSG(err != OK && err != ERR_BUSY, nullptr, vformat("Remote Debugger: Unable to connect to socket path '%s'.", debug_path));
	RETURN_VALUE_IF(_try_connect(stream), nullptr);
	return heap_new(RemoteDebuggerPeerTCP(stream));
}

RemoteDebuggerPeer::RemoteDebuggerPeer() {
	max_queued_messages = (int)GET_PROJECT_SETTING("network/limits/debugger/max_queued_messages");
}

void RemoteDebuggerPeerTCP::_disconnect_with_error(const String &in_reason) {
	PRINT_ERROR(in_reason);
	tcp_client->disconnect_from_host();
}
