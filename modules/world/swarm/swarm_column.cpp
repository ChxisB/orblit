/**************************************************************************/
/*  swarm_column.cpp                                                      */

#include "swarm_column.h"

#include "core/os/memory.h"

SwarmColumn::SwarmColumn(const SwarmComponent &in_component) :
		stride(in_component.size), align(in_component.align), defaults(in_component.defaults) {
}

SwarmColumn::SwarmColumn(SwarmColumn &&in_other) noexcept :
		data(in_other.data), stride(in_other.stride), align(in_other.align), defaults(std::move(in_other.defaults)) {
	in_other.data = nullptr;
}

SwarmColumn &SwarmColumn::operator=(SwarmColumn &&in_other) noexcept {
	if (this != &in_other) {
		_release();
		data = in_other.data;
		stride = in_other.stride;
		align = in_other.align;
		defaults = std::move(in_other.defaults);
		in_other.data = nullptr;
	}
	return *this;
}

void SwarmColumn::_release() {
	if (data != nullptr) {
		Memory::free_aligned_static(data);
		data = nullptr;
	}
}

void SwarmColumn::resize(uint32_t in_old_capacity, uint32_t in_new_capacity) {
	if (stride == 0) {
		return;
	}
	const size_t old_bytes = size_t(in_old_capacity) * stride;
	const size_t new_bytes = size_t(in_new_capacity) * stride;
	if (data == nullptr) {
		data = static_cast<uint8_t *>(Memory::alloc_aligned_static(new_bytes, align));
	} else {
		data = static_cast<uint8_t *>(Memory::realloc_aligned_static(data, new_bytes, old_bytes, align));
	}
	CRASH_IF_MSG(data == nullptr, "Out of memory");
}

void SwarmColumn::write_default(uint32_t in_row_arg) {
	if (stride != 0) {
		memcpy(get_row(in_row_arg), defaults.ptr(), stride);
	}
}

void SwarmColumn::copy_row(uint32_t in_to, uint32_t in_from) {
	if (stride != 0) {
		memcpy(get_row(in_to), get_row(in_from), stride);
	}
}

void SwarmColumn::copy_row_from(uint32_t in_to, const SwarmColumn &in_source, uint32_t in_from) {
	if (stride != 0) {
		memcpy(get_row(in_to), in_source.get_row(in_from), stride);
	}
}
