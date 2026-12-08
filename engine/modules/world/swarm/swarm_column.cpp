/**************************************************************************/
/*  swarm_column.cpp                                                      */

#include "swarm_column.h"

#include "core/os/memory.h"

SwarmColumn::SwarmColumn(const SwarmComponent &p_component) :
		stride(p_component.size), align(p_component.align), defaults(p_component.defaults) {
}

SwarmColumn::SwarmColumn(SwarmColumn &&p_other) noexcept :
		data(p_other.data), stride(p_other.stride), align(p_other.align), defaults(std::move(p_other.defaults)) {
	p_other.data = nullptr;
}

SwarmColumn &SwarmColumn::operator=(SwarmColumn &&p_other) noexcept {
	if (this != &p_other) {
		_release();
		data = p_other.data;
		stride = p_other.stride;
		align = p_other.align;
		defaults = std::move(p_other.defaults);
		p_other.data = nullptr;
	}
	return *this;
}

void SwarmColumn::_release() {
	if (data != nullptr) {
		Memory::free_aligned_static(data);
		data = nullptr;
	}
}

void SwarmColumn::resize(uint32_t p_old_capacity, uint32_t p_new_capacity) {
	if (stride == 0) {
		return;
	}
	const size_t old_bytes = size_t(p_old_capacity) * stride;
	const size_t new_bytes = size_t(p_new_capacity) * stride;
	if (data == nullptr) {
		data = static_cast<uint8_t *>(Memory::alloc_aligned_static(new_bytes, align));
	} else {
		data = static_cast<uint8_t *>(Memory::realloc_aligned_static(data, new_bytes, old_bytes, align));
	}
	CRASH_COND_MSG(data == nullptr, "Out of memory");
}

void SwarmColumn::write_default(uint32_t p_row) {
	if (stride != 0) {
		memcpy(get_row(p_row), defaults.ptr(), stride);
	}
}

void SwarmColumn::copy_row(uint32_t p_to, uint32_t p_from) {
	if (stride != 0) {
		memcpy(get_row(p_to), get_row(p_from), stride);
	}
}

void SwarmColumn::copy_row_from(uint32_t p_to, const SwarmColumn &p_source, uint32_t p_from) {
	if (stride != 0) {
		memcpy(get_row(p_to), p_source.get_row(p_from), stride);
	}
}
