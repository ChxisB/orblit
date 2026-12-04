/**************************************************************************/
/*  stream_peer.h                                                         */

#pragma once

#include "core/native_extension/ext_wrappers.gen.h"
#include "core/object/orblit_virtual.gen.h"
#include "core/object/ref_counted.h"
#include "core/variant/native_ptr.h"

class StreamPeer : public RefCounted {
	ORBLIT_CLASS(StreamPeer, RefCounted);

protected:
	static void register_members();

	//bind helpers
	Error _put_data(const Vector<uint8_t> &in_data_arg);
	Array _put_partial_data(const Vector<uint8_t> &in_data_arg);

	Array _get_data(int in_bytes_arg);
	Array _get_partial_data(int in_bytes_arg);

	bool big_endian = false;

public:
	virtual Error put_data(const uint8_t *in_data_arg, int in_bytes_arg) = 0; ///< put a whole chunk of data, blocking until it sent
	virtual Error put_partial_data(const uint8_t *in_data_arg, int in_bytes_arg, int &out_sent) = 0; ///< put as much data as possible, without blocking.

	virtual Error get_data(uint8_t *in_buffer_arg, int in_bytes_arg) = 0; ///< read in_bytes_arg of data, if in_bytes_arg > available, it will block
	virtual Error get_partial_data(uint8_t *in_buffer_arg, int in_bytes_arg, int &out_received) = 0; ///< read as much data as in_bytes_arg into buffer, if less was read, return in out_received

	virtual int get_available_bytes() const = 0;

	/* helpers */
	void set_big_endian(bool in_big_endian);
	bool is_big_endian_enabled() const;

	void put_8(int8_t in_val);
	void put_u8(uint8_t in_val);
	void put_16(int16_t in_val);
	void put_u16(uint16_t in_val);
	void put_32(int32_t in_val);
	void put_u32(uint32_t in_val);
	void put_64(int64_t in_val);
	void put_u64(uint64_t in_val);
	void put_half(float in_val);
	void put_float(float in_val);
	void put_double(double in_val);
	void put_string(const String &in_string_arg);
	void put_utf8_string(const String &in_string_arg);
	void put_var(const Variant &in_variant, bool in_full_objects = false);

	uint8_t get_u8();
	int8_t get_8();
	uint16_t get_u16();
	int16_t get_16();
	uint32_t get_u32();
	int32_t get_32();
	uint64_t get_u64();
	int64_t get_64();
	float get_half();
	float get_float();
	double get_double();
	String get_string(int in_bytes_arg = -1);
	String get_utf8_string(int in_bytes_arg = -1);
	Variant get_var(bool in_allow_objects = false);
};

class StreamPeerExtension : public StreamPeer {
	ORBLIT_CLASS(StreamPeerExtension, StreamPeer);

protected:
	static void register_members();

public:
	virtual Error put_data(const uint8_t *in_data_arg, int in_bytes_arg) override;
	ORBLIT_VIRTUAL3R(Error, _put_data, NativeExtensionPtr<const uint8_t>, int, NativeExtensionPtr<int>);

	virtual Error put_partial_data(const uint8_t *in_data_arg, int in_bytes_arg, int &out_sent) override;
	ORBLIT_VIRTUAL3R(Error, _put_partial_data, NativeExtensionPtr<const uint8_t>, int, NativeExtensionPtr<int>);

	virtual Error get_data(uint8_t *in_buffer_arg, int in_bytes_arg) override;
	ORBLIT_VIRTUAL3R(Error, _get_data, NativeExtensionPtr<uint8_t>, int, NativeExtensionPtr<int>);

	virtual Error get_partial_data(uint8_t *in_buffer_arg, int in_bytes_arg, int &out_received) override;
	ORBLIT_VIRTUAL3R(Error, _get_partial_data, NativeExtensionPtr<uint8_t>, int, NativeExtensionPtr<int>);

	EXBIND0RC(int, get_available_bytes);
};

class StreamPeerBuffer : public StreamPeer {
	ORBLIT_CLASS(StreamPeerBuffer, StreamPeer);

	Vector<uint8_t> data;
	int pointer = 0;

protected:
	static void register_members();

public:
	Error put_data(const uint8_t *in_data_arg, int in_bytes_arg) override;
	Error put_partial_data(const uint8_t *in_data_arg, int in_bytes_arg, int &out_sent) override;

	Error get_data(uint8_t *in_buffer_arg, int in_bytes_arg) override;
	Error get_partial_data(uint8_t *in_buffer_arg, int in_bytes_arg, int &out_received) override;

	virtual int get_available_bytes() const override;

	void seek(int in_pos_arg);
	int get_size() const;
	int get_position() const;
	void resize(int in_size_arg);

	void set_data_array(const Vector<uint8_t> &in_data_arg);
	const Vector<uint8_t> &get_data_array() const _LIFETIME_BOUND_;

	void clear();

	Ref<StreamPeerBuffer> duplicate() const;
};
