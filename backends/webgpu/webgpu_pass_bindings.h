/**************************************************************************/
/*  webgpu_pass_bindings.h                                                */
/**************************************************************************/

#pragma once

#include "backends/webgpu/webgpu_commands.h"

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

	void emit_group(CommandStream &out_stream_arg, uint32_t in_index) const { out_stream_arg.set_bind_group_handle(in_index, groups[in_index].handle, groups[in_index].offsets, groups[in_index].offset_count); }

public:
	void reset() { *this = PassBindings(); }

	[[nodiscard]] int get_pipeline() const { return pipeline; }
	[[nodiscard]] bool has_group(uint32_t in_index) const { return groups[in_index].handle != 0; }

	// Returns false when the pipeline is already set.
	bool set_pipeline(CommandStream &out_stream_arg, int in_handle_arg) {
		if (in_handle_arg == pipeline) {
			return false;
		}
		pipeline = in_handle_arg;
		out_stream_arg.set_pipeline_handle(in_handle_arg);
		return true;
	}

	void set_group(CommandStream &out_stream_arg, uint32_t in_index, int in_handle_arg, const uint32_t *in_offsets, uint32_t in_offset_count) {
		Group &group = groups[in_index];
		if (group.handle == in_handle_arg && group.offset_count == in_offset_count && std::equal(in_offsets, in_offsets + in_offset_count, group.offsets)) {
			return;
		}
		group.handle = in_handle_arg;
		group.offset_count = in_offset_count;
		std::copy(in_offsets, in_offsets + in_offset_count, group.offsets);
		emit_group(out_stream_arg, in_index);
	}

	void set_vertex_buffer(CommandStream &out_stream_arg, uint32_t in_slot, int in_buffer_arg, uint32_t in_offset_arg) {
		VertexSlot &slot = vertices[in_slot];
		if (slot.buffer == in_buffer_arg && slot.offset == in_offset_arg) {
			return;
		}
		slot = { in_buffer_arg, in_offset_arg };
		out_stream_arg.set_vertex_buffer_handle(in_slot, in_buffer_arg, in_offset_arg, 0);
	}

	void set_index_buffer(CommandStream &out_stream_arg, int in_buffer_arg, IndexFormat in_format_arg, uint32_t in_offset_arg) {
		if (index_buffer == in_buffer_arg && index_format == in_format_arg && index_offset == in_offset_arg) {
			return;
		}
		index_buffer = in_buffer_arg;
		index_format = in_format_arg;
		index_offset = in_offset_arg;
		out_stream_arg.set_index_buffer_handle(in_buffer_arg, in_format_arg, in_offset_arg, 0);
	}

	void set_viewport(CommandStream &out_stream_arg, const float (&in_rect_arg)[4]) {
		const float next[6] = { in_rect_arg[0], in_rect_arg[1], in_rect_arg[2], in_rect_arg[3], 0.0f, 1.0f };
		if (has_viewport && std::equal(next, next + 6, viewport)) {
			return;
		}
		has_viewport = true;
		std::copy(next, next + 6, viewport);
		out_stream_arg.set_viewport(next[0], next[1], next[2], next[3], next[4], next[5]);
	}

	void set_scissor(CommandStream &out_stream_arg, const uint32_t (&in_rect_arg)[4]) {
		if (has_scissor && std::equal(in_rect_arg, in_rect_arg + 4, scissor)) {
			return;
		}
		has_scissor = true;
		std::copy(in_rect_arg, in_rect_arg + 4, scissor);
		out_stream_arg.set_scissor(in_rect_arg[0], in_rect_arg[1], in_rect_arg[2], in_rect_arg[3]);
	}

	void set_blend_constant(CommandStream &out_stream_arg, const float (&in_color)[4]) {
		if (has_blend_constant && std::equal(in_color, in_color + 4, blend_constant)) {
			return;
		}
		has_blend_constant = true;
		std::copy(in_color, in_color + 4, blend_constant);
		out_stream_arg.set_blend_constant(in_color);
	}

	void set_stencil_reference(CommandStream &out_stream_arg, uint32_t in_value) {
		if (has_stencil_reference && stencil_reference == in_value) {
			return;
		}
		has_stencil_reference = true;
		stencil_reference = in_value;
		out_stream_arg.set_stencil_reference(in_value);
	}

	// Writes everything but the pipeline, which belongs to the subpass the pass ran. The pipeline is forgotten, so
	// the next draw binds it again.
	void replay(CommandStream &out_stream_arg) {
		pipeline = 0;
		for (uint32_t i = 0; i < GROUPS; i++) {
			if (groups[i].handle != 0) {
				emit_group(out_stream_arg, i);
			}
		}
		for (uint32_t i = 0; i < VERTEX_SLOTS; i++) {
			if (vertices[i].buffer != 0) {
				out_stream_arg.set_vertex_buffer_handle(i, vertices[i].buffer, vertices[i].offset, 0);
			}
		}
		if (index_buffer != 0) {
			out_stream_arg.set_index_buffer_handle(index_buffer, index_format, index_offset, 0);
		}
		if (has_viewport) {
			out_stream_arg.set_viewport(viewport[0], viewport[1], viewport[2], viewport[3], viewport[4], viewport[5]);
		}
		if (has_scissor) {
			out_stream_arg.set_scissor(scissor[0], scissor[1], scissor[2], scissor[3]);
		}
		if (has_blend_constant) {
			out_stream_arg.set_blend_constant(blend_constant);
		}
		if (has_stencil_reference) {
			out_stream_arg.set_stencil_reference(stencil_reference);
		}
	}
};

} //namespace WebGPU
