/**************************************************************************/
/*  packet_peer.cpp                                                       */

#include "packet_peer.h"

#include "core/config/project_settings.h"
#include "core/io/marshalls.h"
#include "core/object/class_registry.h"

/* helpers / binders */

void PacketPeer::set_encode_buffer_max_size(int in_max_size) {
	RETURN_IF_MSG(in_max_size < 1024, "Max encode buffer must be at least 1024 bytes");
	RETURN_IF_MSG(in_max_size > 256 * 1024 * 1024, "Max encode buffer cannot exceed 256 MiB");
	encode_buffer_max_size = Math::next_power_of_2((uint32_t)in_max_size);
	encode_buffer.clear();
}

int PacketPeer::get_encode_buffer_max_size() const {
	return encode_buffer_max_size;
}

Error PacketPeer::get_packet_buffer(Vector<uint8_t> &out_buffer_arg) {
	const uint8_t *buffer;
	int buffer_size;
	RETURN_IF_ERROR(get_packet(&buffer, buffer_size));

	out_buffer_arg.resize(buffer_size);
	if (buffer_size == 0) {
		return OK;
	}

	uint8_t *w = out_buffer_arg.ptrw();
	for (int i = 0; i < buffer_size; i++) {
		w[i] = buffer[i];
	}

	return OK;
}

Error PacketPeer::put_packet_buffer(const Vector<uint8_t> &in_buffer_arg) {
	int len = in_buffer_arg.size();
	if (len == 0) {
		return OK;
	}

	const uint8_t *r = in_buffer_arg.ptr();
	return put_packet(&r[0], len);
}

Error PacketPeer::get_var(Variant &out_variant, bool in_allow_objects) {
	const uint8_t *buffer;
	int buffer_size;
	RETURN_IF_ERROR(get_packet(&buffer, buffer_size));

	return decode_variant(out_variant, buffer, buffer_size, nullptr, in_allow_objects);
}

Error PacketPeer::put_var(const Variant &in_packet, bool in_full_objects) {
	int len;
	Error err = encode_variant(in_packet, nullptr, len, in_full_objects); // compute len first
	if (err) {
		return err;
	}

	if (len == 0) {
		return OK;
	}

	RETURN_VALUE_IF_MSG(len > encode_buffer_max_size, ERR_OUT_OF_MEMORY, "Failed to encode variant, encode size is bigger then encode_buffer_max_size. Consider raising it via 'set_encode_buffer_max_size'.");

	if (unlikely(encode_buffer.size() < len)) {
		encode_buffer.resize(0); // Avoid realloc
		encode_buffer.resize(Math::next_power_of_2((uint32_t)len));
	}

	uint8_t *w = encode_buffer.ptrw();
	err = encode_variant(in_packet, w, len, in_full_objects);
	RETURN_VALUE_IF_MSG(err != OK, err, "Error when trying to encode Variant.");

	return put_packet(w, len);
}

Variant PacketPeer::_bnd_get_var(bool in_allow_objects) {
	Variant var;
	Error err = get_var(var, in_allow_objects);

	RETURN_VALUE_IF(err != OK, Variant());
	return var;
}

Error PacketPeer::_put_packet(const Vector<uint8_t> &in_buffer_arg) {
	return put_packet_buffer(in_buffer_arg);
}

Vector<uint8_t> PacketPeer::_get_packet() {
	Vector<uint8_t> raw;
	last_get_error = get_packet_buffer(raw);
	return raw;
}

Error PacketPeer::_get_packet_error() const {
	return last_get_error;
}

void PacketPeer::register_members() {
	ClassRegistry::bind_method(D_METHOD("get_var", "allow_objects"), &PacketPeer::_bnd_get_var, DEFVAL(false));
	ClassRegistry::bind_method(D_METHOD("put_var", "var", "full_objects"), &PacketPeer::put_var, DEFVAL(false));

	ClassRegistry::bind_method(D_METHOD("get_packet"), &PacketPeer::_get_packet);
	ClassRegistry::bind_method(D_METHOD("put_packet", "buffer"), &PacketPeer::_put_packet);
	ClassRegistry::bind_method(D_METHOD("get_packet_error"), &PacketPeer::_get_packet_error);
	ClassRegistry::bind_method(D_METHOD("get_available_packet_count"), &PacketPeer::get_available_packet_count);

	ClassRegistry::bind_method(D_METHOD("get_encode_buffer_max_size"), &PacketPeer::get_encode_buffer_max_size);
	ClassRegistry::bind_method(D_METHOD("set_encode_buffer_max_size", "max_size"), &PacketPeer::set_encode_buffer_max_size);

	ADD_PROPERTY(PropertyInfo(Variant::INT, "encode_buffer_max_size"), "set_encode_buffer_max_size", "get_encode_buffer_max_size");
}

/***************/

Error PacketPeerExtension::get_packet(const uint8_t **out_buffer_arg, int &out_buffer_size) {
	Error err;
	if (ORBLIT_VIRTUAL_CALL(_get_packet, out_buffer_arg, &out_buffer_size, err)) {
		return err;
	}
	PRINT_WARNING_ONCE("PacketPeerExtension::_get_packet_native is unimplemented!");
	return FAILED;
}

Error PacketPeerExtension::put_packet(const uint8_t *in_buffer_arg, int in_buffer_size) {
	Error err;
	if (ORBLIT_VIRTUAL_CALL(_put_packet, in_buffer_arg, in_buffer_size, err)) {
		return err;
	}
	PRINT_WARNING_ONCE("PacketPeerExtension::_put_packet_native is unimplemented!");
	return FAILED;
}

void PacketPeerExtension::register_members() {
	ORBLIT_VIRTUAL_BIND(_get_packet, "r_buffer", "r_buffer_size");
	ORBLIT_VIRTUAL_BIND(_put_packet, "buffer", "buffer_size");
	ORBLIT_VIRTUAL_BIND(_get_available_packet_count);
	ORBLIT_VIRTUAL_BIND(_get_max_packet_size);
}

/***************/

void PacketPeerStream::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_stream_peer", "peer"), &PacketPeerStream::set_stream_peer);
	ClassRegistry::bind_method(D_METHOD("get_stream_peer"), &PacketPeerStream::get_stream_peer);
	ClassRegistry::bind_method(D_METHOD("set_input_buffer_max_size", "max_size_bytes"), &PacketPeerStream::set_input_buffer_max_size);
	ClassRegistry::bind_method(D_METHOD("set_output_buffer_max_size", "max_size_bytes"), &PacketPeerStream::set_output_buffer_max_size);
	ClassRegistry::bind_method(D_METHOD("get_input_buffer_max_size"), &PacketPeerStream::get_input_buffer_max_size);
	ClassRegistry::bind_method(D_METHOD("get_output_buffer_max_size"), &PacketPeerStream::get_output_buffer_max_size);

	ADD_PROPERTY(PropertyInfo(Variant::INT, "input_buffer_max_size"), "set_input_buffer_max_size", "get_input_buffer_max_size");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "output_buffer_max_size"), "set_output_buffer_max_size", "get_output_buffer_max_size");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "stream_peer", PROPERTY_HINT_RESOURCE_TYPE, StreamPeer::get_static_class_name(), PROPERTY_USAGE_NONE), "set_stream_peer", "get_stream_peer");
}

Error PacketPeerStream::_poll_buffer() const {
	RETURN_VALUE_IF(peer.is_null(), ERR_UNCONFIGURED);

	int read = 0;
	RETURN_VALUE_IF(input_buffer.size() < ring_buffer.space_left(), ERR_UNAVAILABLE);
	RETURN_IF_ERROR(peer->get_partial_data(input_buffer.ptrw(), ring_buffer.space_left(), read));
	if (read == 0) {
		return OK;
	}

	int w = ring_buffer.write(&input_buffer[0], read);
	RETURN_VALUE_IF(w != read, ERR_BUG);

	return OK;
}

int PacketPeerStream::get_available_packet_count() const {
	_poll_buffer();

	uint32_t remaining = ring_buffer.data_left();

	int ofs = 0;
	int count = 0;

	while (remaining >= 4) {
		uint8_t lbuf[4];
		ring_buffer.copy(lbuf, ofs, 4);
		uint32_t len = decode_uint32(lbuf);
		remaining -= 4;
		ofs += 4;
		if (len > remaining) {
			break;
		}
		remaining -= len;
		ofs += len;
		count++;
	}

	return count;
}

Error PacketPeerStream::get_packet(const uint8_t **out_buffer_arg, int &out_buffer_size) {
	RETURN_VALUE_IF(peer.is_null(), ERR_UNCONFIGURED);
	_poll_buffer();

	int remaining = ring_buffer.data_left();
	RETURN_VALUE_IF(remaining < 4, ERR_UNAVAILABLE);
	uint8_t lbuf[4];
	ring_buffer.copy(lbuf, 0, 4);
	remaining -= 4;
	uint32_t len = decode_uint32(lbuf);
	RETURN_VALUE_IF(remaining < (int)len, ERR_UNAVAILABLE);

	RETURN_VALUE_IF(input_buffer.size() < (int)len, ERR_UNAVAILABLE);
	ring_buffer.read(lbuf, 4); //get rid of first 4 bytes
	ring_buffer.read(input_buffer.ptrw(), len); // read packet

	*out_buffer_arg = &input_buffer[0];
	out_buffer_size = len;
	return OK;
}

Error PacketPeerStream::put_packet(const uint8_t *in_buffer_arg, int in_buffer_size) {
	RETURN_VALUE_IF(peer.is_null(), ERR_UNCONFIGURED);
	Error err = _poll_buffer(); //won't hurt to poll here too

	if (err) {
		return err;
	}

	if (in_buffer_size == 0) {
		return OK;
	}

	RETURN_VALUE_IF(in_buffer_size < 0, ERR_INVALID_PARAMETER);
	RETURN_VALUE_IF(in_buffer_size + 4 > output_buffer.size(), ERR_INVALID_PARAMETER);

	encode_uint32(in_buffer_size, output_buffer.ptrw());
	uint8_t *dst = &output_buffer.write[4];
	for (int i = 0; i < in_buffer_size; i++) {
		dst[i] = in_buffer_arg[i];
	}

	return peer->put_data(&output_buffer[0], in_buffer_size + 4);
}

int PacketPeerStream::get_max_packet_size() const {
	return output_buffer.size();
}

void PacketPeerStream::set_stream_peer(const Ref<StreamPeer> &in_peer) {
	if (in_peer.ptr() != peer.ptr()) {
		ring_buffer.advance_read(ring_buffer.data_left()); // Reset the ring buffer.
	}

	peer = in_peer;
}

Ref<StreamPeer> PacketPeerStream::get_stream_peer() const {
	return peer;
}

void PacketPeerStream::set_input_buffer_max_size(int in_max_size) {
	RETURN_IF_MSG(in_max_size < 0, "Max size of input buffer size cannot be smaller than 0.");
	// WARNING: May lose packets.
	RETURN_IF_MSG(ring_buffer.data_left(), "Buffer in use, resizing would cause loss of data.");
	ring_buffer.resize(Math::nearest_shift(Math::next_power_of_2((uint32_t)in_max_size + (uint32_t)4)) - 1);
	input_buffer.resize(Math::next_power_of_2((uint32_t)in_max_size + (uint32_t)4));
}

int PacketPeerStream::get_input_buffer_max_size() const {
	return input_buffer.size() - 4;
}

void PacketPeerStream::set_output_buffer_max_size(int in_max_size) {
	output_buffer.resize(Math::next_power_of_2((uint32_t)in_max_size + (uint32_t)4));
}

int PacketPeerStream::get_output_buffer_max_size() const {
	return output_buffer.size() - 4;
}

PacketPeerStream::PacketPeerStream() {
	int64_t rbsize = GET_PROJECT_SETTING("network/limits/packet_peer_stream/max_buffer_po2");

	ring_buffer.resize(rbsize);
	input_buffer.resize(int64_t(1) << rbsize);
	output_buffer.resize(int64_t(1) << rbsize);
}
