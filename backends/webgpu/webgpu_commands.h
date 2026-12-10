/**************************************************************************/
/*  webgpu_commands.h                                                     */
/**************************************************************************/

#pragma once

#include "backends/webgpu/webgpu_binding.h"

#include <cstring>
#include <vector>

// A command buffer is a list of 32 bit words that the JavaScript side runs in one call.
// Leaving wasm costs the same for one op or a thousand, and a pthread build pays a thread hop
// on top of that, so the engine records here and crosses once per command buffer.
namespace WebGPU {

static_assert(sizeof(uintptr_t) == 4, "The descriptors carry string pointers as 32 bit values.");

// The numbers are the cases of draw_op and encode in library_webgpu.js.
enum class Op : uint32_t {
	RENDER_PASS_BEGIN = 1,
	RENDER_PASS_END = 2,
	SET_PIPELINE = 3,
	SET_BIND_GROUP = 4,
	SET_VERTEX_BUFFER = 5,
	SET_INDEX_BUFFER = 6,
	DRAW = 7,
	DRAW_INDEXED = 8,
	DRAW_INDIRECT = 9,
	DRAW_INDEXED_INDIRECT = 10,
	SET_VIEWPORT = 11,
	SET_SCISSOR = 12,
	SET_BLEND_CONSTANT = 13,
	SET_STENCIL_REFERENCE = 14,
	EXECUTE_BUNDLES = 15,
	COMPUTE_PASS_BEGIN = 16,
	COMPUTE_PASS_END = 17,
	DISPATCH = 18,
	DISPATCH_INDIRECT = 19,
	COPY_BUFFER_TO_BUFFER = 20,
	COPY_BUFFER_TO_TEXTURE = 21,
	COPY_TEXTURE_TO_BUFFER = 22,
	COPY_TEXTURE_TO_TEXTURE = 23,
	CLEAR_BUFFER = 24,
};

enum class LoadOp : uint32_t {
	LOAD,
	CLEAR,
};

enum class StoreOp : uint32_t {
	STORE,
	DISCARD,
};

enum class IndexFormat : uint32_t {
	UINT16,
	UINT32,
};

enum class Aspect : uint32_t {
	ALL,
	DEPTH_ONLY,
	STENCIL_ONLY,
};

struct ColorAttachment {
	int view = 0;
	// Zero is no resolve target.
	int resolve = 0;
	LoadOp load = LoadOp::CLEAR;
	StoreOp store = StoreOp::STORE;
	float clear[4] = { 0, 0, 0, 1 };
};

struct DepthStencilAttachment {
	int view = 0;
	LoadOp depth_load = LoadOp::CLEAR;
	StoreOp depth_store = StoreOp::STORE;
	float depth_clear = 1.0f;
	bool depth_read_only = false;
	// A depth only format must leave this false. The stencil fields are ignored then.
	bool has_stencil = false;
	LoadOp stencil_load = LoadOp::CLEAR;
	StoreOp stencil_store = StoreOp::STORE;
	uint32_t stencil_clear = 0;
	bool stencil_read_only = false;
};

struct TexelCopy {
	int texture = 0;
	uint32_t mip = 0;
	uint32_t x = 0;
	uint32_t y = 0;
	uint32_t z = 0;
	Aspect aspect = Aspect::ALL;
};

// How a buffer holds the texels. bytes_per_row must be a multiple of 256.
struct BufferLayout {
	uint32_t offset = 0;
	uint32_t bytes_per_row = 0;
	uint32_t rows_per_image = 0;
};

struct Extent {
	uint32_t width = 1;
	uint32_t height = 1;
	uint32_t depth = 1;
};

class CommandStream final {
	std::vector<uint32_t> words;

	static uint32_t bits(float in_value) {
		uint32_t out = 0;
		std::memcpy(&out, &in_value, sizeof(out));
		return out;
	}
	void op(Op in_op) { words.push_back(static_cast<uint32_t>(in_op)); }
	void push(uint32_t in_value) { words.push_back(in_value); }
	void push_float(float in_value) { words.push_back(bits(in_value)); }
	void push_texel_copy(const TexelCopy &in_copy) {
		push(static_cast<uint32_t>(in_copy.texture));
		push(in_copy.mip);
		push(in_copy.x);
		push(in_copy.y);
		push(in_copy.z);
		push(static_cast<uint32_t>(in_copy.aspect));
	}
	void push_extent(const Extent &in_extent) {
		push(in_extent.width);
		push(in_extent.height);
		push(in_extent.depth);
	}

public:
	[[nodiscard]] const uint32_t *data() const { return words.data(); }
	[[nodiscard]] int size() const { return static_cast<int>(words.size()); }
	[[nodiscard]] bool is_empty() const { return words.empty(); }
	void clear() { words.clear(); }
	// A secondary command buffer is a list of whole ops, so the primary runs it by taking the words.
	void append(const CommandStream &in_other) { words.insert(words.end(), in_other.words.begin(), in_other.words.end()); }

	void begin_render_pass(const ColorAttachment *in_colors, uint32_t in_color_count, const DepthStencilAttachment *in_depth);
	void end_render_pass() { op(Op::RENDER_PASS_END); }
	void begin_compute_pass() { op(Op::COMPUTE_PASS_BEGIN); }
	void end_compute_pass() { op(Op::COMPUTE_PASS_END); }

	void set_pipeline(const RenderPipeline &in_pipeline) { set_pipeline_handle(in_pipeline.get()); }
	void set_pipeline(const ComputePipeline &in_pipeline) { set_pipeline_handle(in_pipeline.get()); }
	void set_pipeline_handle(int in_handle_arg) {
		op(Op::SET_PIPELINE);
		push(static_cast<uint32_t>(in_handle_arg));
	}
	void set_bind_group(uint32_t in_index, const BindGroup &in_group_arg, const uint32_t *in_offsets = nullptr, uint32_t in_offset_count = 0) {
		set_bind_group_handle(in_index, in_group_arg.get(), in_offsets, in_offset_count);
	}
	void set_bind_group_handle(uint32_t in_index, int in_group_arg, const uint32_t *in_offsets, uint32_t in_offset_count);
	// A size of zero binds the rest of the buffer.
	void set_vertex_buffer(uint32_t in_slot, const Buffer &in_buffer_arg, uint32_t in_offset_arg = 0, uint32_t in_size_arg = 0) { set_vertex_buffer_handle(in_slot, in_buffer_arg.get(), in_offset_arg, in_size_arg); }
	void set_vertex_buffer_handle(uint32_t in_slot, int in_buffer_arg, uint32_t in_offset_arg, uint32_t in_size_arg);
	void set_index_buffer(const Buffer &in_buffer_arg, IndexFormat in_format_arg, uint32_t in_offset_arg = 0, uint32_t in_size_arg = 0) { set_index_buffer_handle(in_buffer_arg.get(), in_format_arg, in_offset_arg, in_size_arg); }
	void set_index_buffer_handle(int in_buffer_arg, IndexFormat in_format_arg, uint32_t in_offset_arg, uint32_t in_size_arg);

	void draw(uint32_t in_vertices, uint32_t in_instances = 1, uint32_t in_first_vertex = 0, uint32_t in_first_instance = 0);
	void draw_indexed(uint32_t in_indices_arg, uint32_t in_instances = 1, uint32_t in_first_index = 0, int32_t in_base_vertex = 0, uint32_t in_first_instance = 0);
	void draw_indirect(const Buffer &in_args, uint32_t in_offset_arg);
	void draw_indexed_indirect(const Buffer &in_args, uint32_t in_offset_arg);

	void set_viewport(float in_x_arg, float in_y_arg, float in_width_arg, float in_height_arg, float in_min_depth = 0.0f, float in_max_depth = 1.0f);
	void set_scissor(uint32_t in_x_arg, uint32_t in_y_arg, uint32_t in_width_arg, uint32_t in_height_arg);
	void set_blend_constant(const float (&in_color)[4]);
	void set_stencil_reference(uint32_t in_value);
	void execute_bundles(const RenderBundle *const *in_bundles, uint32_t in_count);

	void dispatch(uint32_t in_x_arg, uint32_t in_y_arg, uint32_t in_z);
	void dispatch_indirect(const Buffer &in_args, uint32_t in_offset_arg);

	void copy_buffer_to_buffer(const Buffer &in_src, uint32_t in_src_offset, const Buffer &in_dst, uint32_t in_dst_offset, uint32_t in_size_arg);
	void copy_buffer_to_texture(const Buffer &in_src, const BufferLayout &in_layout, const TexelCopy &in_dst, const Extent &in_extent);
	void copy_texture_to_buffer(const TexelCopy &in_src, const Buffer &in_dst, const BufferLayout &in_layout, const Extent &in_extent);
	void copy_texture_to_texture(const TexelCopy &in_src, const TexelCopy &in_dst, const Extent &in_extent);
	// A size of zero clears to the end.
	void clear_buffer(const Buffer &in_buffer_arg, uint32_t in_offset_arg, uint32_t in_size_arg);
};

inline void CommandStream::begin_render_pass(const ColorAttachment *in_colors, uint32_t in_color_count, const DepthStencilAttachment *in_depth) {
	op(Op::RENDER_PASS_BEGIN);
	push(in_color_count);
	push(in_depth ? 1 : 0);
	for (uint32_t i = 0; i < in_color_count; i++) {
		const ColorAttachment &c = in_colors[i];
		push(static_cast<uint32_t>(c.view));
		push(static_cast<uint32_t>(c.resolve));
		push(static_cast<uint32_t>(c.load));
		push(static_cast<uint32_t>(c.store));
		for (float v : c.clear) {
			push_float(v);
		}
	}
	if (!in_depth) {
		return;
	}
	push(static_cast<uint32_t>(in_depth->view));
	push(static_cast<uint32_t>(in_depth->depth_load));
	push(static_cast<uint32_t>(in_depth->depth_store));
	push_float(in_depth->depth_clear);
	push(in_depth->depth_read_only ? 1 : 0);
	push(static_cast<uint32_t>(in_depth->stencil_load));
	push(static_cast<uint32_t>(in_depth->stencil_store));
	push(in_depth->stencil_clear);
	push(in_depth->stencil_read_only ? 1 : 0);
	push(in_depth->has_stencil ? 1 : 0);
}

inline void CommandStream::set_bind_group_handle(uint32_t in_index, int in_group_arg, const uint32_t *in_offsets, uint32_t in_offset_count) {
	op(Op::SET_BIND_GROUP);
	push(in_index);
	push(static_cast<uint32_t>(in_group_arg));
	push(in_offset_count);
	for (uint32_t i = 0; i < in_offset_count; i++) {
		push(in_offsets[i]);
	}
}

inline void CommandStream::set_vertex_buffer_handle(uint32_t in_slot, int in_buffer_arg, uint32_t in_offset_arg, uint32_t in_size_arg) {
	op(Op::SET_VERTEX_BUFFER);
	push(in_slot);
	push(static_cast<uint32_t>(in_buffer_arg));
	push(in_offset_arg);
	push(in_size_arg);
}

inline void CommandStream::set_index_buffer_handle(int in_buffer_arg, IndexFormat in_format_arg, uint32_t in_offset_arg, uint32_t in_size_arg) {
	op(Op::SET_INDEX_BUFFER);
	push(static_cast<uint32_t>(in_buffer_arg));
	push(static_cast<uint32_t>(in_format_arg));
	push(in_offset_arg);
	push(in_size_arg);
}

inline void CommandStream::draw(uint32_t in_vertices, uint32_t in_instances, uint32_t in_first_vertex, uint32_t in_first_instance) {
	op(Op::DRAW);
	push(in_vertices);
	push(in_instances);
	push(in_first_vertex);
	push(in_first_instance);
}

inline void CommandStream::draw_indexed(uint32_t in_indices_arg, uint32_t in_instances, uint32_t in_first_index, int32_t in_base_vertex, uint32_t in_first_instance) {
	op(Op::DRAW_INDEXED);
	push(in_indices_arg);
	push(in_instances);
	push(in_first_index);
	push(static_cast<uint32_t>(in_base_vertex));
	push(in_first_instance);
}

inline void CommandStream::draw_indirect(const Buffer &in_args, uint32_t in_offset_arg) {
	op(Op::DRAW_INDIRECT);
	push(static_cast<uint32_t>(in_args.get()));
	push(in_offset_arg);
}

inline void CommandStream::draw_indexed_indirect(const Buffer &in_args, uint32_t in_offset_arg) {
	op(Op::DRAW_INDEXED_INDIRECT);
	push(static_cast<uint32_t>(in_args.get()));
	push(in_offset_arg);
}

inline void CommandStream::set_viewport(float in_x_arg, float in_y_arg, float in_width_arg, float in_height_arg, float in_min_depth, float in_max_depth) {
	op(Op::SET_VIEWPORT);
	for (float v : { in_x_arg, in_y_arg, in_width_arg, in_height_arg, in_min_depth, in_max_depth }) {
		push_float(v);
	}
}

inline void CommandStream::set_scissor(uint32_t in_x_arg, uint32_t in_y_arg, uint32_t in_width_arg, uint32_t in_height_arg) {
	op(Op::SET_SCISSOR);
	push(in_x_arg);
	push(in_y_arg);
	push(in_width_arg);
	push(in_height_arg);
}

inline void CommandStream::set_blend_constant(const float (&in_color)[4]) {
	op(Op::SET_BLEND_CONSTANT);
	for (float v : in_color) {
		push_float(v);
	}
}

inline void CommandStream::set_stencil_reference(uint32_t in_value) {
	op(Op::SET_STENCIL_REFERENCE);
	push(in_value);
}

inline void CommandStream::execute_bundles(const RenderBundle *const *in_bundles, uint32_t in_count) {
	op(Op::EXECUTE_BUNDLES);
	push(in_count);
	for (uint32_t i = 0; i < in_count; i++) {
		push(static_cast<uint32_t>(in_bundles[i]->get()));
	}
}

inline void CommandStream::dispatch(uint32_t in_x_arg, uint32_t in_y_arg, uint32_t in_z) {
	op(Op::DISPATCH);
	push(in_x_arg);
	push(in_y_arg);
	push(in_z);
}

inline void CommandStream::dispatch_indirect(const Buffer &in_args, uint32_t in_offset_arg) {
	op(Op::DISPATCH_INDIRECT);
	push(static_cast<uint32_t>(in_args.get()));
	push(in_offset_arg);
}

inline void CommandStream::copy_buffer_to_buffer(const Buffer &in_src, uint32_t in_src_offset, const Buffer &in_dst, uint32_t in_dst_offset, uint32_t in_size_arg) {
	op(Op::COPY_BUFFER_TO_BUFFER);
	push(static_cast<uint32_t>(in_src.get()));
	push(in_src_offset);
	push(static_cast<uint32_t>(in_dst.get()));
	push(in_dst_offset);
	push(in_size_arg);
}

inline void CommandStream::copy_buffer_to_texture(const Buffer &in_src, const BufferLayout &in_layout, const TexelCopy &in_dst, const Extent &in_extent) {
	op(Op::COPY_BUFFER_TO_TEXTURE);
	push(static_cast<uint32_t>(in_src.get()));
	push(in_layout.offset);
	push(in_layout.bytes_per_row);
	push(in_layout.rows_per_image);
	push_texel_copy(in_dst);
	push_extent(in_extent);
}

inline void CommandStream::copy_texture_to_buffer(const TexelCopy &in_src, const Buffer &in_dst, const BufferLayout &in_layout, const Extent &in_extent) {
	op(Op::COPY_TEXTURE_TO_BUFFER);
	push(static_cast<uint32_t>(in_dst.get()));
	push(in_layout.offset);
	push(in_layout.bytes_per_row);
	push(in_layout.rows_per_image);
	push_texel_copy(in_src);
	push_extent(in_extent);
}

inline void CommandStream::copy_texture_to_texture(const TexelCopy &in_src, const TexelCopy &in_dst, const Extent &in_extent) {
	op(Op::COPY_TEXTURE_TO_TEXTURE);
	push_texel_copy(in_src);
	push_texel_copy(in_dst);
	push_extent(in_extent);
}

inline void CommandStream::clear_buffer(const Buffer &in_buffer_arg, uint32_t in_offset_arg, uint32_t in_size_arg) {
	op(Op::CLEAR_BUFFER);
	push(static_cast<uint32_t>(in_buffer_arg.get()));
	push(in_offset_arg);
	push(in_size_arg);
}

inline void encode(const CommandEncoder &in_encoder, const CommandStream &in_stream) {
	encode(in_encoder, in_stream.data(), in_stream.size());
}

} //namespace WebGPU
