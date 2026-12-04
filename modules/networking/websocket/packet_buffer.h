/**************************************************************************/
/*  packet_buffer.h                                                       */

#pragma once

#include "core/containers/ring_buffer.h"

template <typename T>
class PacketBuffer {
private:
	typedef struct {
		uint32_t size;
		T info;
	} _Packet;

	Vector<_Packet> _packets;
	int _queued = 0;
	int _write_pos = 0;
	int _read_pos = 0;
	RingBuffer<uint8_t> _payload;

public:
	Error write_packet(const uint8_t *in_payload, uint32_t in_size_arg, const T *in_info) {
		RETURN_VALUE_IF_MSG(in_payload && (uint32_t)_payload.space_left() < in_size_arg, ERR_OUT_OF_MEMORY, "Buffer payload full! Dropping data.");
		RETURN_VALUE_IF_MSG(in_info && _queued >= _packets.size(), ERR_OUT_OF_MEMORY, "Too many packets in queue! Dropping data.");

		// If in_info is nullptr, only the payload is written
		if (in_info) {
			RETURN_VALUE_IF(_write_pos > _packets.size(), ERR_OUT_OF_MEMORY);
			_Packet p;
			p.size = in_size_arg;
			p.info = *in_info;
			_packets.write[_write_pos] = p;
			_queued += 1;
			_write_pos++;
			if (_write_pos >= _packets.size()) {
				_write_pos = 0;
			}
		}

		// If in_payload is nullptr, only the packet information is written.
		if (in_payload) {
			_payload.write((const uint8_t *)in_payload, in_size_arg);
		}

		return OK;
	}

	Error read_packet(uint8_t *out_payload, int in_bytes_arg, T *out_info_arg, int &out_read) {
		RETURN_VALUE_IF(_queued < 1, ERR_UNAVAILABLE);
		_Packet p = _packets[_read_pos];
		_read_pos += 1;
		if (_read_pos >= _packets.size()) {
			_read_pos = 0;
		}
		_queued -= 1;

		RETURN_VALUE_IF(_payload.data_left() < (int)p.size, ERR_BUG);
		RETURN_VALUE_IF(in_bytes_arg < (int)p.size, ERR_OUT_OF_MEMORY);

		out_read = p.size;
		memcpy(out_info_arg, &p.info, sizeof(T));
		_payload.read(out_payload, p.size);
		return OK;
	}

	void resize(int in_buf_shift, int in_max_packets) {
		_payload.resize(in_buf_shift);
		_packets.resize(in_max_packets);
		_read_pos = 0;
		_write_pos = 0;
		_queued = 0;
	}

	int packets_left() const {
		return _queued;
	}

	int payload_space_left() const {
		return _payload.space_left();
	}

	int packets_space_left() const {
		return _packets.size() - _queued;
	}

	void clear() {
		_payload.resize(0);
		_packets.resize(0);
		_read_pos = 0;
		_write_pos = 0;
		_queued = 0;
	}

	PacketBuffer() {
		clear();
	}

	~PacketBuffer() {
		clear();
	}
};
