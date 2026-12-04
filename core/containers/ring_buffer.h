/**************************************************************************/
/*  ring_buffer.h                                                         */

#pragma once

#include "core/containers/local_vector.h"

template <typename T>
class _WARN_UNUSED_ RingBuffer {
	LocalVector<T> data;
	int read_pos = 0;
	int write_pos = 0;
	int size_mask;

	inline int inc(int &in_var_arg, int in_size_arg) const {
		int ret = in_var_arg;
		in_var_arg += in_size_arg;
		in_var_arg = in_var_arg & size_mask;
		return ret;
	}

public:
	T read() {
		RETURN_VALUE_IF(data_left() < 1, T());
		return data.ptr()[inc(read_pos, 1)];
	}

	int read(T *in_buf_arg, int in_size_arg, bool in_advance = true) {
		int left = data_left();
		in_size_arg = MIN(left, in_size_arg);
		int pos = read_pos;
		int to_read = in_size_arg;
		int dst = 0;
		while (to_read) {
			int end = pos + to_read;
			end = MIN(end, size());
			int total = end - pos;
			const T *read = data.ptr();
			for (int i = 0; i < total; i++) {
				in_buf_arg[dst++] = read[pos + i];
			}
			to_read -= total;
			pos = 0;
		}
		if (in_advance) {
			inc(read_pos, in_size_arg);
		}
		return in_size_arg;
	}

	int copy(T *in_buf_arg, int in_offset_arg, int in_size_arg) const {
		int left = data_left();
		if ((in_offset_arg + in_size_arg) > left) {
			in_size_arg = left - in_offset_arg;
			if (in_size_arg <= 0) {
				return 0;
			}
		}
		in_size_arg = MIN(left, in_size_arg);
		int pos = read_pos;
		inc(pos, in_offset_arg);
		int to_read = in_size_arg;
		int dst = 0;
		while (to_read) {
			int end = pos + to_read;
			end = MIN(end, size());
			int total = end - pos;
			for (int i = 0; i < total; i++) {
				in_buf_arg[dst++] = data[pos + i];
			}
			to_read -= total;
			pos = 0;
		}
		return in_size_arg;
	}

	int find(const T &in_value, int in_offset_arg, int in_max_size) const {
		int left = data_left();
		if ((in_offset_arg + in_max_size) > left) {
			in_max_size = left - in_offset_arg;
			if (in_max_size <= 0) {
				return 0;
			}
		}
		in_max_size = MIN(left, in_max_size);
		int pos = read_pos;
		inc(pos, in_offset_arg);
		int to_read = in_max_size;
		while (to_read) {
			int end = pos + to_read;
			end = MIN(end, size());
			int total = end - pos;
			for (int i = 0; i < total; i++) {
				if (data[pos + i] == in_value) {
					return i + (in_max_size - to_read);
				}
			}
			to_read -= total;
			pos = 0;
		}
		return -1;
	}

	inline int advance_read(int in_n) {
		in_n = MIN(in_n, data_left());
		inc(read_pos, in_n);
		return in_n;
	}

	inline int decrease_write(int in_n) {
		in_n = MIN(in_n, data_left());
		inc(write_pos, size_mask + 1 - in_n);
		return in_n;
	}

	Error write(const T &in_v_arg) {
		RETURN_VALUE_IF(space_left() < 1, FAILED);
		data[inc(write_pos, 1)] = in_v_arg;
		return OK;
	}

	int write(const T *in_buf_arg, int in_size_arg) {
		int left = space_left();
		in_size_arg = MIN(left, in_size_arg);

		int pos = write_pos;
		int to_write = in_size_arg;
		int src = 0;
		while (to_write) {
			int end = pos + to_write;
			end = MIN(end, size());
			int total = end - pos;

			for (int i = 0; i < total; i++) {
				data[pos + i] = in_buf_arg[src++];
			}
			to_write -= total;
			pos = 0;
		}

		inc(write_pos, in_size_arg);
		return in_size_arg;
	}

	inline int space_left() const {
		int left = read_pos - write_pos;
		if (left < 0) {
			return size() + left - 1;
		}
		if (left == 0) {
			return size() - 1;
		}
		return left - 1;
	}
	inline int data_left() const {
		return size() - space_left() - 1;
	}

	inline int size() const {
		return data.size();
	}

	inline void clear() {
		read_pos = 0;
		write_pos = 0;
	}

	void resize(int in_power) {
		int old_size = size();
		int new_size = 1 << in_power;
		int mask = new_size - 1;
		data.resize(int64_t(1) << int64_t(in_power));
		if (old_size < new_size && read_pos > write_pos) {
			for (int i = 0; i < write_pos; i++) {
				data[(old_size + i) & mask] = data[i];
			}
			write_pos = (old_size + write_pos) & mask;
		} else {
			read_pos = read_pos & mask;
			write_pos = write_pos & mask;
		}

		size_mask = mask;
	}

	RingBuffer(int in_power = 0) {
		resize(in_power);
	}
};
