/**************************************************************************/
/*  webgpu_render_state.cpp                                               */

#include "webgpu_render_state.h"

#include <cstring>

namespace WebGPU {

namespace {

uint32_t float_bits(float in_value) {
	uint32_t out = 0;
	std::memcpy(&out, &in_value, sizeof(out));
	return out;
}

// Zero means no format, so a format word is the index plus one.
uint32_t format_word(Format in_format_arg) {
	return static_cast<uint32_t>(in_format_arg) + 1;
}

uint32_t stencil_word(const StencilFace &in_face) {
	return static_cast<uint32_t>(in_face.compare) | static_cast<uint32_t>(in_face.fail) << 4 | static_cast<uint32_t>(in_face.depth_fail) << 8 | static_cast<uint32_t>(in_face.pass) << 12;
}

void push_color_target(std::vector<uint32_t> &out_words, const ColorTarget &in_target) {
	if (!in_target.present) {
		out_words.insert(out_words.end(), COLOR_TARGET_WORDS, 0);
		return;
	}
	out_words.push_back(format_word(in_target.format));
	out_words.push_back(in_target.blend ? 1 : 0);
	for (const BlendComponent &c : { in_target.color, in_target.alpha }) {
		out_words.push_back(static_cast<uint32_t>(c.op));
		out_words.push_back(static_cast<uint32_t>(c.src));
		out_words.push_back(static_cast<uint32_t>(c.dst));
	}
	out_words.push_back(in_target.write_mask);
}

void push_vertex_buffer(std::vector<uint32_t> &out_words, const VertexBufferLayout &in_layout) {
	out_words.push_back(in_layout.stride);
	out_words.push_back(static_cast<uint32_t>(in_layout.step));
	out_words.push_back(static_cast<uint32_t>(in_layout.attributes.size()));
	for (const VertexAttribute &a : in_layout.attributes) {
		out_words.push_back(static_cast<uint32_t>(a.format));
		out_words.push_back(a.offset);
		out_words.push_back(a.location);
	}
}

// Words 9 to 18 of the fixed block.
void push_depth_stencil(std::vector<uint32_t> &out_words, const RenderPipelineDesc &in_desc_arg) {
	const DepthStencilState &d = in_desc_arg.depth_stencil;
	const bool on = in_desc_arg.has_depth_stencil;
	out_words.push_back(on ? format_word(d.format) : 0);
	out_words.push_back(d.depth_write ? 1 : 0);
	out_words.push_back(static_cast<uint32_t>(d.depth_compare));
	out_words.push_back(stencil_word(d.front));
	out_words.push_back(stencil_word(d.back));
	out_words.push_back(d.stencil_read_mask);
	out_words.push_back(d.stencil_write_mask);
	out_words.push_back(static_cast<uint32_t>(d.bias));
	out_words.push_back(float_bits(d.bias_slope));
	out_words.push_back(float_bits(d.bias_clamp));
}

} //namespace

std::vector<uint32_t> constant_words(const std::vector<PipelineConstant> &in_constants) {
	std::vector<uint32_t> w;
	w.push_back(static_cast<uint32_t>(in_constants.size()));
	for (const PipelineConstant &c : in_constants) {
		w.push_back(c.id);
		w.push_back(c.bits);
		w.push_back(c.is_float ? 1 : 0);
	}
	return w;
}

std::vector<uint32_t> render_pipeline_words(const RenderPipelineDesc &in_desc_arg) {
	std::vector<uint32_t> w;
	w.push_back(static_cast<uint32_t>(in_desc_arg.layout));
	w.push_back(static_cast<uint32_t>(in_desc_arg.vertex_module));
	w.push_back(static_cast<uint32_t>(reinterpret_cast<uintptr_t>(in_desc_arg.vertex_entry)));
	w.push_back(static_cast<uint32_t>(in_desc_arg.fragment_module));
	w.push_back(static_cast<uint32_t>(reinterpret_cast<uintptr_t>(in_desc_arg.fragment_entry)));
	w.push_back(static_cast<uint32_t>(in_desc_arg.topology));
	w.push_back(in_desc_arg.strip_index_format);
	w.push_back(static_cast<uint32_t>(in_desc_arg.front_face));
	w.push_back(static_cast<uint32_t>(in_desc_arg.cull_mode));
	push_depth_stencil(w, in_desc_arg);
	w.push_back(in_desc_arg.samples);
	w.push_back(in_desc_arg.alpha_to_coverage ? 1 : 0);
	w.push_back(static_cast<uint32_t>(in_desc_arg.colors.size()));
	w.push_back(static_cast<uint32_t>(in_desc_arg.vertex_buffers.size()));
	for (const ColorTarget &c : in_desc_arg.colors) {
		push_color_target(w, c);
	}
	for (const VertexBufferLayout &v : in_desc_arg.vertex_buffers) {
		push_vertex_buffer(w, v);
	}
	for (const std::vector<PipelineConstant> *stage : { &in_desc_arg.vertex_constants, &in_desc_arg.fragment_constants }) {
		const std::vector<uint32_t> block = constant_words(*stage);
		w.insert(w.end(), block.begin(), block.end());
	}
	return w;
}

std::vector<uint32_t> bundle_words(const BundleDesc &in_desc_arg) {
	std::vector<uint32_t> w;
	w.push_back(static_cast<uint32_t>(in_desc_arg.colors.size()));
	w.push_back(in_desc_arg.has_depth ? format_word(in_desc_arg.depth_format) : 0);
	w.push_back(in_desc_arg.samples);
	for (const ColorTarget &c : in_desc_arg.colors) {
		w.push_back(c.present ? format_word(c.format) : 0);
	}
	return w;
}

} //namespace WebGPU
