/**************************************************************************/
/*  webgpu_commands.h                                                     */
/**************************************************************************/

#pragma once

#include "engine/backends/webgpu/webgpu_binding.h"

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

	static uint32_t bits(float p_value) {
		uint32_t out = 0;
		std::memcpy(&out, &p_value, sizeof(out));
		return out;
	}
	void op(Op p_op) { words.push_back(static_cast<uint32_t>(p_op)); }
	void push(uint32_t p_value) { words.push_back(p_value); }
	void push_float(float p_value) { words.push_back(bits(p_value)); }
	void push_texel_copy(const TexelCopy &p_copy) {
		push(static_cast<uint32_t>(p_copy.texture));
		push(p_copy.mip);
		push(p_copy.x);
		push(p_copy.y);
		push(p_copy.z);
		push(static_cast<uint32_t>(p_copy.aspect));
	}
	void push_extent(const Extent &p_extent) {
		push(p_extent.width);
		push(p_extent.height);
		push(p_extent.depth);
	}

public:
	[[nodiscard]] const uint32_t *data() const { return words.data(); }
	[[nodiscard]] int size() const { return static_cast<int>(words.size()); }
	[[nodiscard]] bool is_empty() const { return words.empty(); }
	void clear() { words.clear(); }
	// A secondary command buffer is a list of whole ops, so the primary runs it by taking the words.
	void append(const CommandStream &p_other) { words.insert(words.end(), p_other.words.begin(), p_other.words.end()); }

	void begin_render_pass(const ColorAttachment *p_colors, uint32_t p_color_count, const DepthStencilAttachment *p_depth);
	void end_render_pass() { op(Op::RENDER_PASS_END); }
	void begin_compute_pass() { op(Op::COMPUTE_PASS_BEGIN); }
	void end_compute_pass() { op(Op::COMPUTE_PASS_END); }

	void set_pipeline(const RenderPipeline &p_pipeline) { set_pipeline_handle(p_pipeline.get()); }
	void set_pipeline(const ComputePipeline &p_pipeline) { set_pipeline_handle(p_pipeline.get()); }
	void set_pipeline_handle(int p_handle) {
		op(Op::SET_PIPELINE);
		push(static_cast<uint32_t>(p_handle));
	}
	void set_bind_group(uint32_t p_index, const BindGroup &p_group, const uint32_t *p_offsets = nullptr, uint32_t p_offset_count = 0) {
		set_bind_group_handle(p_index, p_group.get(), p_offsets, p_offset_count);
	}
	void set_bind_group_handle(uint32_t p_index, int p_group, const uint32_t *p_offsets, uint32_t p_offset_count);
	// A size of zero binds the rest of the buffer.
	void set_vertex_buffer(uint32_t p_slot, const Buffer &p_buffer, uint32_t p_offset = 0, uint32_t p_size = 0) { set_vertex_buffer_handle(p_slot, p_buffer.get(), p_offset, p_size); }
	void set_vertex_buffer_handle(uint32_t p_slot, int p_buffer, uint32_t p_offset, uint32_t p_size);
	void set_index_buffer(const Buffer &p_buffer, IndexFormat p_format, uint32_t p_offset = 0, uint32_t p_size = 0) { set_index_buffer_handle(p_buffer.get(), p_format, p_offset, p_size); }
	void set_index_buffer_handle(int p_buffer, IndexFormat p_format, uint32_t p_offset, uint32_t p_size);

	void draw(uint32_t p_vertices, uint32_t p_instances = 1, uint32_t p_first_vertex = 0, uint32_t p_first_instance = 0);
	void draw_indexed(uint32_t p_indices, uint32_t p_instances = 1, uint32_t p_first_index = 0, int32_t p_base_vertex = 0, uint32_t p_first_instance = 0);
	void draw_indirect(const Buffer &p_args, uint32_t p_offset);
	void draw_indexed_indirect(const Buffer &p_args, uint32_t p_offset);

	void set_viewport(float p_x, float p_y, float p_width, float p_height, float p_min_depth = 0.0f, float p_max_depth = 1.0f);
	void set_scissor(uint32_t p_x, uint32_t p_y, uint32_t p_width, uint32_t p_height);
	void set_blend_constant(const float (&p_color)[4]);
	void set_stencil_reference(uint32_t p_value);
	void execute_bundles(const RenderBundle *const *p_bundles, uint32_t p_count);

	void dispatch(uint32_t p_x, uint32_t p_y, uint32_t p_z);
	void dispatch_indirect(const Buffer &p_args, uint32_t p_offset);

	void copy_buffer_to_buffer(const Buffer &p_src, uint32_t p_src_offset, const Buffer &p_dst, uint32_t p_dst_offset, uint32_t p_size);
	void copy_buffer_to_texture(const Buffer &p_src, const BufferLayout &p_layout, const TexelCopy &p_dst, const Extent &p_extent);
	void copy_texture_to_buffer(const TexelCopy &p_src, const Buffer &p_dst, const BufferLayout &p_layout, const Extent &p_extent);
	void copy_texture_to_texture(const TexelCopy &p_src, const TexelCopy &p_dst, const Extent &p_extent);
	// A size of zero clears to the end.
	void clear_buffer(const Buffer &p_buffer, uint32_t p_offset, uint32_t p_size);
};

inline void CommandStream::begin_render_pass(const ColorAttachment *p_colors, uint32_t p_color_count, const DepthStencilAttachment *p_depth) {
	op(Op::RENDER_PASS_BEGIN);
	push(p_color_count);
	push(p_depth ? 1 : 0);
	for (uint32_t i = 0; i < p_color_count; i++) {
		const ColorAttachment &c = p_colors[i];
		push(static_cast<uint32_t>(c.view));
		push(static_cast<uint32_t>(c.resolve));
		push(static_cast<uint32_t>(c.load));
		push(static_cast<uint32_t>(c.store));
		for (float v : c.clear) {
			push_float(v);
		}
	}
	if (!p_depth) {
		return;
	}
	push(static_cast<uint32_t>(p_depth->view));
	push(static_cast<uint32_t>(p_depth->depth_load));
	push(static_cast<uint32_t>(p_depth->depth_store));
	push_float(p_depth->depth_clear);
	push(p_depth->depth_read_only ? 1 : 0);
	push(static_cast<uint32_t>(p_depth->stencil_load));
	push(static_cast<uint32_t>(p_depth->stencil_store));
	push(p_depth->stencil_clear);
	push(p_depth->stencil_read_only ? 1 : 0);
	push(p_depth->has_stencil ? 1 : 0);
}

inline void CommandStream::set_bind_group_handle(uint32_t p_index, int p_group, const uint32_t *p_offsets, uint32_t p_offset_count) {
	op(Op::SET_BIND_GROUP);
	push(p_index);
	push(static_cast<uint32_t>(p_group));
	push(p_offset_count);
	for (uint32_t i = 0; i < p_offset_count; i++) {
		push(p_offsets[i]);
	}
}

inline void CommandStream::set_vertex_buffer_handle(uint32_t p_slot, int p_buffer, uint32_t p_offset, uint32_t p_size) {
	op(Op::SET_VERTEX_BUFFER);
	push(p_slot);
	push(static_cast<uint32_t>(p_buffer));
	push(p_offset);
	push(p_size);
}

inline void CommandStream::set_index_buffer_handle(int p_buffer, IndexFormat p_format, uint32_t p_offset, uint32_t p_size) {
	op(Op::SET_INDEX_BUFFER);
	push(static_cast<uint32_t>(p_buffer));
	push(static_cast<uint32_t>(p_format));
	push(p_offset);
	push(p_size);
}

inline void CommandStream::draw(uint32_t p_vertices, uint32_t p_instances, uint32_t p_first_vertex, uint32_t p_first_instance) {
	op(Op::DRAW);
	push(p_vertices);
	push(p_instances);
	push(p_first_vertex);
	push(p_first_instance);
}

inline void CommandStream::draw_indexed(uint32_t p_indices, uint32_t p_instances, uint32_t p_first_index, int32_t p_base_vertex, uint32_t p_first_instance) {
	op(Op::DRAW_INDEXED);
	push(p_indices);
	push(p_instances);
	push(p_first_index);
	push(static_cast<uint32_t>(p_base_vertex));
	push(p_first_instance);
}

inline void CommandStream::draw_indirect(const Buffer &p_args, uint32_t p_offset) {
	op(Op::DRAW_INDIRECT);
	push(static_cast<uint32_t>(p_args.get()));
	push(p_offset);
}

inline void CommandStream::draw_indexed_indirect(const Buffer &p_args, uint32_t p_offset) {
	op(Op::DRAW_INDEXED_INDIRECT);
	push(static_cast<uint32_t>(p_args.get()));
	push(p_offset);
}

inline void CommandStream::set_viewport(float p_x, float p_y, float p_width, float p_height, float p_min_depth, float p_max_depth) {
	op(Op::SET_VIEWPORT);
	for (float v : { p_x, p_y, p_width, p_height, p_min_depth, p_max_depth }) {
		push_float(v);
	}
}

inline void CommandStream::set_scissor(uint32_t p_x, uint32_t p_y, uint32_t p_width, uint32_t p_height) {
	op(Op::SET_SCISSOR);
	push(p_x);
	push(p_y);
	push(p_width);
	push(p_height);
}

inline void CommandStream::set_blend_constant(const float (&p_color)[4]) {
	op(Op::SET_BLEND_CONSTANT);
	for (float v : p_color) {
		push_float(v);
	}
}

inline void CommandStream::set_stencil_reference(uint32_t p_value) {
	op(Op::SET_STENCIL_REFERENCE);
	push(p_value);
}

inline void CommandStream::execute_bundles(const RenderBundle *const *p_bundles, uint32_t p_count) {
	op(Op::EXECUTE_BUNDLES);
	push(p_count);
	for (uint32_t i = 0; i < p_count; i++) {
		push(static_cast<uint32_t>(p_bundles[i]->get()));
	}
}

inline void CommandStream::dispatch(uint32_t p_x, uint32_t p_y, uint32_t p_z) {
	op(Op::DISPATCH);
	push(p_x);
	push(p_y);
	push(p_z);
}

inline void CommandStream::dispatch_indirect(const Buffer &p_args, uint32_t p_offset) {
	op(Op::DISPATCH_INDIRECT);
	push(static_cast<uint32_t>(p_args.get()));
	push(p_offset);
}

inline void CommandStream::copy_buffer_to_buffer(const Buffer &p_src, uint32_t p_src_offset, const Buffer &p_dst, uint32_t p_dst_offset, uint32_t p_size) {
	op(Op::COPY_BUFFER_TO_BUFFER);
	push(static_cast<uint32_t>(p_src.get()));
	push(p_src_offset);
	push(static_cast<uint32_t>(p_dst.get()));
	push(p_dst_offset);
	push(p_size);
}

inline void CommandStream::copy_buffer_to_texture(const Buffer &p_src, const BufferLayout &p_layout, const TexelCopy &p_dst, const Extent &p_extent) {
	op(Op::COPY_BUFFER_TO_TEXTURE);
	push(static_cast<uint32_t>(p_src.get()));
	push(p_layout.offset);
	push(p_layout.bytes_per_row);
	push(p_layout.rows_per_image);
	push_texel_copy(p_dst);
	push_extent(p_extent);
}

inline void CommandStream::copy_texture_to_buffer(const TexelCopy &p_src, const Buffer &p_dst, const BufferLayout &p_layout, const Extent &p_extent) {
	op(Op::COPY_TEXTURE_TO_BUFFER);
	push(static_cast<uint32_t>(p_dst.get()));
	push(p_layout.offset);
	push(p_layout.bytes_per_row);
	push(p_layout.rows_per_image);
	push_texel_copy(p_src);
	push_extent(p_extent);
}

inline void CommandStream::copy_texture_to_texture(const TexelCopy &p_src, const TexelCopy &p_dst, const Extent &p_extent) {
	op(Op::COPY_TEXTURE_TO_TEXTURE);
	push_texel_copy(p_src);
	push_texel_copy(p_dst);
	push_extent(p_extent);
}

inline void CommandStream::clear_buffer(const Buffer &p_buffer, uint32_t p_offset, uint32_t p_size) {
	op(Op::CLEAR_BUFFER);
	push(static_cast<uint32_t>(p_buffer.get()));
	push(p_offset);
	push(p_size);
}

inline void encode(const CommandEncoder &p_encoder, const CommandStream &p_stream) {
	encode(p_encoder, p_stream.data(), p_stream.size());
}

} //namespace WebGPU
