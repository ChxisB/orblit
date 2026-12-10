/**************************************************************************/
/*  webgpu_render_state.cpp                                               */

#include "webgpu_render_state.h"

#include <cstring>

namespace WebGPU {

namespace {

uint32_t float_bits(float p_value) {
	uint32_t out = 0;
	std::memcpy(&out, &p_value, sizeof(out));
	return out;
}

// Zero means no format, so a format word is the index plus one.
uint32_t format_word(Format p_format) {
	return static_cast<uint32_t>(p_format) + 1;
}

uint32_t stencil_word(const StencilFace &p_face) {
	return static_cast<uint32_t>(p_face.compare) | static_cast<uint32_t>(p_face.fail) << 4 | static_cast<uint32_t>(p_face.depth_fail) << 8 | static_cast<uint32_t>(p_face.pass) << 12;
}

void push_color_target(std::vector<uint32_t> &r_words, const ColorTarget &p_target) {
	if (!p_target.present) {
		r_words.insert(r_words.end(), COLOR_TARGET_WORDS, 0);
		return;
	}
	r_words.push_back(format_word(p_target.format));
	r_words.push_back(p_target.blend ? 1 : 0);
	for (const BlendComponent &c : { p_target.color, p_target.alpha }) {
		r_words.push_back(static_cast<uint32_t>(c.op));
		r_words.push_back(static_cast<uint32_t>(c.src));
		r_words.push_back(static_cast<uint32_t>(c.dst));
	}
	r_words.push_back(p_target.write_mask);
}

void push_vertex_buffer(std::vector<uint32_t> &r_words, const VertexBufferLayout &p_layout) {
	r_words.push_back(p_layout.stride);
	r_words.push_back(static_cast<uint32_t>(p_layout.step));
	r_words.push_back(static_cast<uint32_t>(p_layout.attributes.size()));
	for (const VertexAttribute &a : p_layout.attributes) {
		r_words.push_back(static_cast<uint32_t>(a.format));
		r_words.push_back(a.offset);
		r_words.push_back(a.location);
	}
}

// Words 9 to 18 of the fixed block.
void push_depth_stencil(std::vector<uint32_t> &r_words, const RenderPipelineDesc &p_desc) {
	const DepthStencilState &d = p_desc.depth_stencil;
	const bool on = p_desc.has_depth_stencil;
	r_words.push_back(on ? format_word(d.format) : 0);
	r_words.push_back(d.depth_write ? 1 : 0);
	r_words.push_back(static_cast<uint32_t>(d.depth_compare));
	r_words.push_back(stencil_word(d.front));
	r_words.push_back(stencil_word(d.back));
	r_words.push_back(d.stencil_read_mask);
	r_words.push_back(d.stencil_write_mask);
	r_words.push_back(static_cast<uint32_t>(d.bias));
	r_words.push_back(float_bits(d.bias_slope));
	r_words.push_back(float_bits(d.bias_clamp));
}

} //namespace

std::vector<uint32_t> constant_words(const std::vector<PipelineConstant> &p_constants) {
	std::vector<uint32_t> w;
	w.push_back(static_cast<uint32_t>(p_constants.size()));
	for (const PipelineConstant &c : p_constants) {
		w.push_back(c.id);
		w.push_back(c.bits);
		w.push_back(c.is_float ? 1 : 0);
	}
	return w;
}

std::vector<uint32_t> render_pipeline_words(const RenderPipelineDesc &p_desc) {
	std::vector<uint32_t> w;
	w.push_back(static_cast<uint32_t>(p_desc.layout));
	w.push_back(static_cast<uint32_t>(p_desc.vertex_module));
	w.push_back(static_cast<uint32_t>(reinterpret_cast<uintptr_t>(p_desc.vertex_entry)));
	w.push_back(static_cast<uint32_t>(p_desc.fragment_module));
	w.push_back(static_cast<uint32_t>(reinterpret_cast<uintptr_t>(p_desc.fragment_entry)));
	w.push_back(static_cast<uint32_t>(p_desc.topology));
	w.push_back(p_desc.strip_index_format);
	w.push_back(static_cast<uint32_t>(p_desc.front_face));
	w.push_back(static_cast<uint32_t>(p_desc.cull_mode));
	push_depth_stencil(w, p_desc);
	w.push_back(p_desc.samples);
	w.push_back(p_desc.alpha_to_coverage ? 1 : 0);
	w.push_back(static_cast<uint32_t>(p_desc.colors.size()));
	w.push_back(static_cast<uint32_t>(p_desc.vertex_buffers.size()));
	for (const ColorTarget &c : p_desc.colors) {
		push_color_target(w, c);
	}
	for (const VertexBufferLayout &v : p_desc.vertex_buffers) {
		push_vertex_buffer(w, v);
	}
	for (const std::vector<PipelineConstant> *stage : { &p_desc.vertex_constants, &p_desc.fragment_constants }) {
		const std::vector<uint32_t> block = constant_words(*stage);
		w.insert(w.end(), block.begin(), block.end());
	}
	return w;
}

std::vector<uint32_t> bundle_words(const BundleDesc &p_desc) {
	std::vector<uint32_t> w;
	w.push_back(static_cast<uint32_t>(p_desc.colors.size()));
	w.push_back(p_desc.has_depth ? format_word(p_desc.depth_format) : 0);
	w.push_back(p_desc.samples);
	for (const ColorTarget &c : p_desc.colors) {
		w.push_back(c.present ? format_word(c.format) : 0);
	}
	return w;
}

} //namespace WebGPU
