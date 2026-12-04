/**************************************************************************/
/*  stream_peer.cpp                                                       */

#include "stream_peer.h"

#include "core/io/marshalls.h"
#include "core/object/class_registry.h"

Error StreamPeer::_put_data(const Vector<uint8_t> &in_data_arg) {
	int len = in_data_arg.size();
	if (len == 0) {
		return OK;
	}
	const uint8_t *r = in_data_arg.ptr();
	return put_data(&r[0], len);
}

Array StreamPeer::_put_partial_data(const Vector<uint8_t> &in_data_arg) {
	Array ret;

	int len = in_data_arg.size();
	if (len == 0) {
		ret.push_back(OK);
		ret.push_back(0);
		return ret;
	}

	const uint8_t *r = in_data_arg.ptr();
	int sent;
	Error err = put_partial_data(&r[0], len, sent);

	if (err != OK) {
		sent = 0;
	}
	ret.push_back(err);
	ret.push_back(sent);
	return ret;
}

Array StreamPeer::_get_data(int in_bytes_arg) {
	Array ret;

	Vector<uint8_t> data;
	data.resize(in_bytes_arg);
	if (data.size() != in_bytes_arg) {
		ret.push_back(ERR_OUT_OF_MEMORY);
		ret.push_back(Vector<uint8_t>());
		return ret;
	}

	uint8_t *w = data.ptrw();
	Error err = get_data(&w[0], in_bytes_arg);

	ret.push_back(err);
	ret.push_back(data);
	return ret;
}

Array StreamPeer::_get_partial_data(int in_bytes_arg) {
	Array ret;

	Vector<uint8_t> data;
	data.resize(in_bytes_arg);
	if (data.size() != in_bytes_arg) {
		ret.push_back(ERR_OUT_OF_MEMORY);
		ret.push_back(Vector<uint8_t>());
		return ret;
	}

	uint8_t *w = data.ptrw();
	int received;
	Error err = get_partial_data(&w[0], in_bytes_arg, received);

	if (err != OK) {
		data.clear();
	} else if (received != data.size()) {
		data.resize(received);
	}

	ret.push_back(err);
	ret.push_back(data);
	return ret;
}

void StreamPeer::set_big_endian(bool in_big_endian) {
	big_endian = in_big_endian;
}

bool StreamPeer::is_big_endian_enabled() const {
	return big_endian;
}

void StreamPeer::put_u8(uint8_t in_val) {
	put_data((const uint8_t *)&in_val, 1);
}

void StreamPeer::put_8(int8_t in_val) {
	put_data((const uint8_t *)&in_val, 1);
}

void StreamPeer::put_u16(uint16_t in_val) {
	if (big_endian) {
		in_val = BSWAP16(in_val);
	}
	uint8_t buf[2];
	encode_uint16(in_val, buf);
	put_data(buf, 2);
}

void StreamPeer::put_16(int16_t in_val) {
	if (big_endian) {
		in_val = BSWAP16(in_val);
	}
	uint8_t buf[2];
	encode_uint16(in_val, buf);
	put_data(buf, 2);
}

void StreamPeer::put_u32(uint32_t in_val) {
	if (big_endian) {
		in_val = BSWAP32(in_val);
	}
	uint8_t buf[4];
	encode_uint32(in_val, buf);
	put_data(buf, 4);
}

void StreamPeer::put_32(int32_t in_val) {
	if (big_endian) {
		in_val = BSWAP32(in_val);
	}
	uint8_t buf[4];
	encode_uint32(in_val, buf);
	put_data(buf, 4);
}

void StreamPeer::put_u64(uint64_t in_val) {
	if (big_endian) {
		in_val = BSWAP64(in_val);
	}
	uint8_t buf[8];
	encode_uint64(in_val, buf);
	put_data(buf, 8);
}

void StreamPeer::put_64(int64_t in_val) {
	if (big_endian) {
		in_val = BSWAP64(in_val);
	}
	uint8_t buf[8];
	encode_uint64(in_val, buf);
	put_data(buf, 8);
}

void StreamPeer::put_half(float in_val) {
	uint8_t buf[2];

	encode_half(in_val, buf);
	uint16_t *p16 = (uint16_t *)buf;
	if (big_endian) {
		*p16 = BSWAP16(*p16);
	}

	put_data(buf, 2);
}

void StreamPeer::put_float(float in_val) {
	uint8_t buf[4];

	encode_float(in_val, buf);
	if (big_endian) {
		uint32_t *p32 = (uint32_t *)buf;
		*p32 = BSWAP32(*p32);
	}

	put_data(buf, 4);
}

void StreamPeer::put_double(double in_val) {
	uint8_t buf[8];

	encode_double(in_val, buf);
	if (big_endian) {
		uint64_t *p64 = (uint64_t *)buf;
		*p64 = BSWAP64(*p64);
	}

	put_data(buf, 8);
}

void StreamPeer::put_string(const String &in_string_arg) {
	CharString cs = in_string_arg.ascii();
	put_u32(cs.length());
	put_data((const uint8_t *)cs.get_data(), cs.length());
}

void StreamPeer::put_utf8_string(const String &in_string_arg) {
	CharString cs = in_string_arg.utf8();
	put_u32(cs.length());
	put_data((const uint8_t *)cs.get_data(), cs.length());
}

void StreamPeer::put_var(const Variant &in_variant, bool in_full_objects) {
	int len = 0;
	Vector<uint8_t> buf;
	encode_variant(in_variant, nullptr, len, in_full_objects);
	buf.resize(len);
	put_32(len);
	encode_variant(in_variant, buf.ptrw(), len, in_full_objects);
	put_data(buf.ptr(), buf.size());
}

uint8_t StreamPeer::get_u8() {
	uint8_t buf[1] = {};
	get_data(buf, 1);
	return buf[0];
}

int8_t StreamPeer::get_8() {
	uint8_t buf[1] = {};
	get_data(buf, 1);
	return int8_t(buf[0]);
}

uint16_t StreamPeer::get_u16() {
	uint8_t buf[2];
	get_data(buf, 2);

	uint16_t r = decode_uint16(buf);
	if (big_endian) {
		r = BSWAP16(r);
	}

	return r;
}

int16_t StreamPeer::get_16() {
	uint8_t buf[2];
	get_data(buf, 2);

	uint16_t r = decode_uint16(buf);
	if (big_endian) {
		r = BSWAP16(r);
	}

	return int16_t(r);
}

uint32_t StreamPeer::get_u32() {
	uint8_t buf[4];
	get_data(buf, 4);

	uint32_t r = decode_uint32(buf);
	if (big_endian) {
		r = BSWAP32(r);
	}

	return r;
}

int32_t StreamPeer::get_32() {
	uint8_t buf[4];
	get_data(buf, 4);

	uint32_t r = decode_uint32(buf);
	if (big_endian) {
		r = BSWAP32(r);
	}

	return int32_t(r);
}

uint64_t StreamPeer::get_u64() {
	uint8_t buf[8];
	get_data(buf, 8);

	uint64_t r = decode_uint64(buf);
	if (big_endian) {
		r = BSWAP64(r);
	}

	return r;
}

int64_t StreamPeer::get_64() {
	uint8_t buf[8];
	get_data(buf, 8);

	uint64_t r = decode_uint64(buf);
	if (big_endian) {
		r = BSWAP64(r);
	}

	return int64_t(r);
}

float StreamPeer::get_half() {
	uint8_t buf[2];
	get_data(buf, 2);

	if (big_endian) {
		uint16_t *p16 = (uint16_t *)buf;
		*p16 = BSWAP16(*p16);
	}

	return decode_half(buf);
}

float StreamPeer::get_float() {
	uint8_t buf[4];
	get_data(buf, 4);

	if (big_endian) {
		uint32_t *p32 = (uint32_t *)buf;
		*p32 = BSWAP32(*p32);
	}

	return decode_float(buf);
}

double StreamPeer::get_double() {
	uint8_t buf[8];
	get_data(buf, 8);

	if (big_endian) {
		uint64_t *p64 = (uint64_t *)buf;
		*p64 = BSWAP64(*p64);
	}

	return decode_double(buf);
}

String StreamPeer::get_string(int in_bytes_arg) {
	if (in_bytes_arg < 0) {
		in_bytes_arg = get_32();
	}
	RETURN_VALUE_IF(in_bytes_arg < 0, String());

	Vector<char> buf;
	Error err = buf.resize(in_bytes_arg + 1);
	RETURN_VALUE_IF(err != OK, String());
	err = get_data((uint8_t *)&buf[0], in_bytes_arg);
	RETURN_VALUE_IF(err != OK, String());
	buf.write[in_bytes_arg] = 0;
	return buf.ptr();
}

String StreamPeer::get_utf8_string(int in_bytes_arg) {
	if (in_bytes_arg < 0) {
		in_bytes_arg = get_32();
	}
	RETURN_VALUE_IF(in_bytes_arg < 0, String());

	Vector<uint8_t> buf;
	Error err = buf.resize(in_bytes_arg);
	RETURN_VALUE_IF(err != OK, String());
	err = get_data(buf.ptrw(), in_bytes_arg);
	RETURN_VALUE_IF(err != OK, String());

	return String::utf8((const char *)buf.ptr(), buf.size());
}

Variant StreamPeer::get_var(bool in_allow_objects) {
	int len = get_32();
	Vector<uint8_t> var;
	Error err = var.resize(len);
	RETURN_VALUE_IF(err != OK, Variant());
	err = get_data(var.ptrw(), len);
	RETURN_VALUE_IF(err != OK, Variant());

	Variant ret;
	err = decode_variant(ret, var.ptr(), len, nullptr, in_allow_objects);
	RETURN_VALUE_IF_MSG(err != OK, Variant(), "Error when trying to decode Variant.");

	return ret;
}

void StreamPeer::register_members() {
	ClassRegistry::bind_method(D_METHOD("put_data", "data"), &StreamPeer::_put_data);
	ClassRegistry::bind_method(D_METHOD("put_partial_data", "data"), &StreamPeer::_put_partial_data);

	ClassRegistry::bind_method(D_METHOD("get_data", "bytes"), &StreamPeer::_get_data);
	ClassRegistry::bind_method(D_METHOD("get_partial_data", "bytes"), &StreamPeer::_get_partial_data);

	ClassRegistry::bind_method(D_METHOD("get_available_bytes"), &StreamPeer::get_available_bytes);

	ClassRegistry::bind_method(D_METHOD("set_big_endian", "enable"), &StreamPeer::set_big_endian);
	ClassRegistry::bind_method(D_METHOD("is_big_endian_enabled"), &StreamPeer::is_big_endian_enabled);

	ClassRegistry::bind_method(D_METHOD("put_8", "value"), &StreamPeer::put_8);
	ClassRegistry::bind_method(D_METHOD("put_u8", "value"), &StreamPeer::put_u8);
	ClassRegistry::bind_method(D_METHOD("put_16", "value"), &StreamPeer::put_16);
	ClassRegistry::bind_method(D_METHOD("put_u16", "value"), &StreamPeer::put_u16);
	ClassRegistry::bind_method(D_METHOD("put_32", "value"), &StreamPeer::put_32);
	ClassRegistry::bind_method(D_METHOD("put_u32", "value"), &StreamPeer::put_u32);
	ClassRegistry::bind_method(D_METHOD("put_64", "value"), &StreamPeer::put_64);
	ClassRegistry::bind_method(D_METHOD("put_u64", "value"), &StreamPeer::put_u64);
	ClassRegistry::bind_method(D_METHOD("put_half", "value"), &StreamPeer::put_half);
	ClassRegistry::bind_method(D_METHOD("put_float", "value"), &StreamPeer::put_float);
	ClassRegistry::bind_method(D_METHOD("put_double", "value"), &StreamPeer::put_double);
	ClassRegistry::bind_method(D_METHOD("put_string", "value"), &StreamPeer::put_string);
	ClassRegistry::bind_method(D_METHOD("put_utf8_string", "value"), &StreamPeer::put_utf8_string);
	ClassRegistry::bind_method(D_METHOD("put_var", "value", "full_objects"), &StreamPeer::put_var, DEFVAL(false));

	ClassRegistry::bind_method(D_METHOD("get_8"), &StreamPeer::get_8);
	ClassRegistry::bind_method(D_METHOD("get_u8"), &StreamPeer::get_u8);
	ClassRegistry::bind_method(D_METHOD("get_16"), &StreamPeer::get_16);
	ClassRegistry::bind_method(D_METHOD("get_u16"), &StreamPeer::get_u16);
	ClassRegistry::bind_method(D_METHOD("get_32"), &StreamPeer::get_32);
	ClassRegistry::bind_method(D_METHOD("get_u32"), &StreamPeer::get_u32);
	ClassRegistry::bind_method(D_METHOD("get_64"), &StreamPeer::get_64);
	ClassRegistry::bind_method(D_METHOD("get_u64"), &StreamPeer::get_u64);
	ClassRegistry::bind_method(D_METHOD("get_half"), &StreamPeer::get_half);
	ClassRegistry::bind_method(D_METHOD("get_float"), &StreamPeer::get_float);
	ClassRegistry::bind_method(D_METHOD("get_double"), &StreamPeer::get_double);
	ClassRegistry::bind_method(D_METHOD("get_string", "bytes"), &StreamPeer::get_string, DEFVAL(-1));
	ClassRegistry::bind_method(D_METHOD("get_utf8_string", "bytes"), &StreamPeer::get_utf8_string, DEFVAL(-1));
	ClassRegistry::bind_method(D_METHOD("get_var", "allow_objects"), &StreamPeer::get_var, DEFVAL(false));

	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "big_endian"), "set_big_endian", "is_big_endian_enabled");
}

////////////////////////////////

Error StreamPeerExtension::get_data(uint8_t *out_buffer_arg, int in_bytes_arg) {
	Error err;
	int received = 0;
	if (ORBLIT_VIRTUAL_CALL(_get_data, out_buffer_arg, in_bytes_arg, &received, err)) {
		return err;
	}
	PRINT_WARNING_ONCE("StreamPeerExtension::_get_data is unimplemented!");
	return FAILED;
}

Error StreamPeerExtension::get_partial_data(uint8_t *out_buffer_arg, int in_bytes_arg, int &out_received) {
	Error err;
	if (ORBLIT_VIRTUAL_CALL(_get_partial_data, out_buffer_arg, in_bytes_arg, &out_received, err)) {
		return err;
	}
	PRINT_WARNING_ONCE("StreamPeerExtension::_get_partial_data is unimplemented!");
	return FAILED;
}

Error StreamPeerExtension::put_data(const uint8_t *in_data_arg, int in_bytes_arg) {
	Error err;
	int sent = 0;
	if (ORBLIT_VIRTUAL_CALL(_put_data, in_data_arg, in_bytes_arg, &sent, err)) {
		return err;
	}
	PRINT_WARNING_ONCE("StreamPeerExtension::_put_data is unimplemented!");
	return FAILED;
}

Error StreamPeerExtension::put_partial_data(const uint8_t *in_data_arg, int in_bytes_arg, int &out_sent) {
	Error err;
	if (ORBLIT_VIRTUAL_CALL(_put_partial_data, in_data_arg, in_bytes_arg, &out_sent, err)) {
		return err;
	}
	PRINT_WARNING_ONCE("StreamPeerExtension::_put_partial_data is unimplemented!");
	return FAILED;
}

void StreamPeerExtension::register_members() {
	ORBLIT_VIRTUAL_BIND(_get_data, "r_buffer", "r_bytes", "r_received");
	ORBLIT_VIRTUAL_BIND(_get_partial_data, "r_buffer", "r_bytes", "r_received");
	ORBLIT_VIRTUAL_BIND(_put_data, "data", "bytes", "r_sent");
	ORBLIT_VIRTUAL_BIND(_put_partial_data, "data", "bytes", "r_sent");
	ORBLIT_VIRTUAL_BIND(_get_available_bytes);
}

////////////////////////////////

void StreamPeerBuffer::register_members() {
	ClassRegistry::bind_method(D_METHOD("seek", "position"), &StreamPeerBuffer::seek);
	ClassRegistry::bind_method(D_METHOD("get_size"), &StreamPeerBuffer::get_size);
	ClassRegistry::bind_method(D_METHOD("get_position"), &StreamPeerBuffer::get_position);
	ClassRegistry::bind_method(D_METHOD("resize", "size"), &StreamPeerBuffer::resize);
	ClassRegistry::bind_method(D_METHOD("set_data_array", "data"), &StreamPeerBuffer::set_data_array);
	ClassRegistry::bind_method(D_METHOD("get_data_array"), &StreamPeerBuffer::get_data_array);
	ClassRegistry::bind_method(D_METHOD("clear"), &StreamPeerBuffer::clear);
	ClassRegistry::bind_method(D_METHOD("duplicate"), &StreamPeerBuffer::duplicate);

	ADD_PROPERTY(PropertyInfo(Variant::PACKED_BYTE_ARRAY, "data_array"), "set_data_array", "get_data_array");
}

Error StreamPeerBuffer::put_data(const uint8_t *in_data_arg, int in_bytes_arg) {
	if (in_bytes_arg <= 0 || !in_data_arg) {
		return OK;
	}

	if (pointer + in_bytes_arg > data.size()) {
		data.resize(pointer + in_bytes_arg);
	}

	uint8_t *w = data.ptrw();
	memcpy(&w[pointer], in_data_arg, in_bytes_arg);

	pointer += in_bytes_arg;
	return OK;
}

Error StreamPeerBuffer::put_partial_data(const uint8_t *in_data_arg, int in_bytes_arg, int &out_sent) {
	out_sent = in_bytes_arg;
	return put_data(in_data_arg, in_bytes_arg);
}

Error StreamPeerBuffer::get_data(uint8_t *in_buffer_arg, int in_bytes_arg) {
	int recv;
	get_partial_data(in_buffer_arg, in_bytes_arg, recv);
	if (recv != in_bytes_arg) {
		return ERR_INVALID_PARAMETER;
	}

	return OK;
}

Error StreamPeerBuffer::get_partial_data(uint8_t *in_buffer_arg, int in_bytes_arg, int &out_received) {
	if (!in_bytes_arg) {
		out_received = 0;
		return OK;
	}

	if (pointer + in_bytes_arg > data.size()) {
		out_received = data.size() - pointer;
		if (out_received <= 0) {
			out_received = 0;
			return OK; //you got 0
		}
	} else {
		out_received = in_bytes_arg;
	}

	const uint8_t *r = data.ptr();
	memcpy(in_buffer_arg, r + pointer, out_received);

	pointer += out_received;
	// FIXME: return what? OK or ERR_*
	// return OK for now so we don't maybe return garbage
	return OK;
}

int StreamPeerBuffer::get_available_bytes() const {
	return data.size() - pointer;
}

void StreamPeerBuffer::seek(int in_pos_arg) {
	RETURN_IF(in_pos_arg < 0);
	RETURN_IF(in_pos_arg > data.size());
	pointer = in_pos_arg;
}

int StreamPeerBuffer::get_size() const {
	return data.size();
}

int StreamPeerBuffer::get_position() const {
	return pointer;
}

void StreamPeerBuffer::resize(int in_size_arg) {
	data.resize(in_size_arg);
}

void StreamPeerBuffer::set_data_array(const Vector<uint8_t> &in_data_arg) {
	data = in_data_arg;
	pointer = 0;
}

const Vector<uint8_t> &StreamPeerBuffer::get_data_array() const {
	return data;
}

void StreamPeerBuffer::clear() {
	data.clear();
	pointer = 0;
}

Ref<StreamPeerBuffer> StreamPeerBuffer::duplicate() const {
	Ref<StreamPeerBuffer> spb;
	spb.instantiate();
	spb->data = data;
	return spb;
}
