/**************************************************************************/
/*  webgpu_pass_bindings.h                                                */
/**************************************************************************/

#pragma once

#include "engine/backends/webgpu/webgpu_commands.h"

#include <algorithm>

namespace WebGPU {

// What the open pass already holds. A repeat of a bind or a state call costs words on the wire and a JavaScript call,
// and RenderingDevice repeats them often, so each setter writes to the stream only when the value changes.
// A new pass starts empty. RenderingDevice does not bind again after a subpass change, so replay puts the state back.
class PassBindings final {
public:
	static constexpr uint32_t GROUPS = 4;
	static constexpr uint32_t VERTEX_SLOTS = 8;
	// Eight dynamic buffers and the push constant ring.
	static constexpr uint32_t MAX_OFFSETS = 9;

private:
	struct Group {
		int handle = 0;
		uint32_t offset_count = 0;
		uint32_t offsets[MAX_OFFSETS] = {};
	};

	struct VertexSlot {
		int buffer = 0;
		uint32_t offset = 0;
	};

	int pipeline = 0;
	Group groups[GROUPS];
	VertexSlot vertices[VERTEX_SLOTS];
	int index_buffer = 0;
	IndexFormat index_format = IndexFormat::UINT16;
	uint32_t index_offset = 0;
	bool has_viewport = false;
	float viewport[6] = {};
	bool has_scissor = false;
	uint32_t scissor[4] = {};
	bool has_blend_constant = false;
	float blend_constant[4] = {};
	bool has_stencil_reference = false;
	uint32_t stencil_reference = 0;

	void emit_group(CommandStream &r_stream, uint32_t p_index) const { r_stream.set_bind_group_handle(p_index, groups[p_index].handle, groups[p_index].offsets, groups[p_index].offset_count); }

public:
	void reset() { *this = PassBindings(); }

	[[nodiscard]] int get_pipeline() const { return pipeline; }
	[[nodiscard]] bool has_group(uint32_t p_index) const { return groups[p_index].handle != 0; }

	// Returns false when the pipeline is already set.
	bool set_pipeline(CommandStream &r_stream, int p_handle) {
		if (p_handle == pipeline) {
			return false;
		}
		pipeline = p_handle;
		r_stream.set_pipeline_handle(p_handle);
		return true;
	}

	void set_group(CommandStream &r_stream, uint32_t p_index, int p_handle, const uint32_t *p_offsets, uint32_t p_offset_count) {
		Group &group = groups[p_index];
		if (group.handle == p_handle && group.offset_count == p_offset_count && std::equal(p_offsets, p_offsets + p_offset_count, group.offsets)) {
			return;
		}
		group.handle = p_handle;
		group.offset_count = p_offset_count;
		std::copy(p_offsets, p_offsets + p_offset_count, group.offsets);
		emit_group(r_stream, p_index);
	}

	void set_vertex_buffer(CommandStream &r_stream, uint32_t p_slot, int p_buffer, uint32_t p_offset) {
		VertexSlot &slot = vertices[p_slot];
		if (slot.buffer == p_buffer && slot.offset == p_offset) {
			return;
		}
		slot = { p_buffer, p_offset };
		r_stream.set_vertex_buffer_handle(p_slot, p_buffer, p_offset, 0);
	}

	void set_index_buffer(CommandStream &r_stream, int p_buffer, IndexFormat p_format, uint32_t p_offset) {
		if (index_buffer == p_buffer && index_format == p_format && index_offset == p_offset) {
			return;
		}
		index_buffer = p_buffer;
		index_format = p_format;
		index_offset = p_offset;
		r_stream.set_index_buffer_handle(p_buffer, p_format, p_offset, 0);
	}

	void set_viewport(CommandStream &r_stream, const float (&p_rect)[4]) {
		const float next[6] = { p_rect[0], p_rect[1], p_rect[2], p_rect[3], 0.0f, 1.0f };
		if (has_viewport && std::equal(next, next + 6, viewport)) {
			return;
		}
		has_viewport = true;
		std::copy(next, next + 6, viewport);
		r_stream.set_viewport(next[0], next[1], next[2], next[3], next[4], next[5]);
	}

	void set_scissor(CommandStream &r_stream, const uint32_t (&p_rect)[4]) {
		if (has_scissor && std::equal(p_rect, p_rect + 4, scissor)) {
			return;
		}
		has_scissor = true;
		std::copy(p_rect, p_rect + 4, scissor);
		r_stream.set_scissor(p_rect[0], p_rect[1], p_rect[2], p_rect[3]);
	}

	void set_blend_constant(CommandStream &r_stream, const float (&p_color)[4]) {
		if (has_blend_constant && std::equal(p_color, p_color + 4, blend_constant)) {
			return;
		}
		has_blend_constant = true;
		std::copy(p_color, p_color + 4, blend_constant);
		r_stream.set_blend_constant(p_color);
	}

	void set_stencil_reference(CommandStream &r_stream, uint32_t p_value) {
		if (has_stencil_reference && stencil_reference == p_value) {
			return;
		}
		has_stencil_reference = true;
		stencil_reference = p_value;
		r_stream.set_stencil_reference(p_value);
	}

	// Writes everything but the pipeline, which belongs to the subpass the pass ran. The pipeline is forgotten, so
	// the next draw binds it again.
	void replay(CommandStream &r_stream) {
		pipeline = 0;
		for (uint32_t i = 0; i < GROUPS; i++) {
			if (groups[i].handle != 0) {
				emit_group(r_stream, i);
			}
		}
		for (uint32_t i = 0; i < VERTEX_SLOTS; i++) {
			if (vertices[i].buffer != 0) {
				r_stream.set_vertex_buffer_handle(i, vertices[i].buffer, vertices[i].offset, 0);
			}
		}
		if (index_buffer != 0) {
			r_stream.set_index_buffer_handle(index_buffer, index_format, index_offset, 0);
		}
		if (has_viewport) {
			r_stream.set_viewport(viewport[0], viewport[1], viewport[2], viewport[3], viewport[4], viewport[5]);
		}
		if (has_scissor) {
			r_stream.set_scissor(scissor[0], scissor[1], scissor[2], scissor[3]);
		}
		if (has_blend_constant) {
			r_stream.set_blend_constant(blend_constant);
		}
		if (has_stencil_reference) {
			r_stream.set_stencil_reference(stencil_reference);
		}
	}
};

} //namespace WebGPU
