/**************************************************************************/
/*  webgpu_render_state.h                                                 */
/**************************************************************************/

#pragma once

#include "backends/webgpu/webgpu_binding.h"

#include <vector>

namespace WebGPU {

// The order of each enum matches the table of the same name in library_webgpu.js.
enum class Topology : uint32_t {
	POINT_LIST,
	LINE_LIST,
	LINE_STRIP,
	TRIANGLE_LIST,
	TRIANGLE_STRIP,
};

enum class FrontFace : uint32_t {
	CCW,
	CW,
};

enum class CullMode : uint32_t {
	NONE,
	FRONT,
	BACK,
};

enum class Compare : uint32_t {
	NEVER,
	LESS,
	EQUAL,
	LESS_EQUAL,
	GREATER,
	NOT_EQUAL,
	GREATER_EQUAL,
	ALWAYS,
};

enum class StencilOp : uint32_t {
	KEEP,
	ZERO,
	REPLACE,
	INVERT,
	INCREMENT_CLAMP,
	DECREMENT_CLAMP,
	INCREMENT_WRAP,
	DECREMENT_WRAP,
};

enum class BlendOp : uint32_t {
	ADD,
	SUBTRACT,
	REVERSE_SUBTRACT,
	MIN,
	MAX,
};

enum class BlendFactor : uint32_t {
	ZERO,
	ONE,
	SRC,
	ONE_MINUS_SRC,
	SRC_ALPHA,
	ONE_MINUS_SRC_ALPHA,
	DST,
	ONE_MINUS_DST,
	DST_ALPHA,
	ONE_MINUS_DST_ALPHA,
	SRC_ALPHA_SATURATED,
	CONSTANT,
	ONE_MINUS_CONSTANT,
};

enum class StepMode : uint32_t {
	VERTEX,
	INSTANCE,
};

enum class VertexFormat : uint32_t {
	UINT8X2,
	UINT8X4,
	SINT8X2,
	SINT8X4,
	UNORM8X2,
	UNORM8X4,
	SNORM8X2,
	SNORM8X4,
	UINT16X2,
	UINT16X4,
	SINT16X2,
	SINT16X4,
	UNORM16X2,
	UNORM16X4,
	SNORM16X2,
	SNORM16X4,
	FLOAT16X2,
	FLOAT16X4,
	FLOAT32,
	FLOAT32X2,
	FLOAT32X3,
	FLOAT32X4,
	UINT32,
	UINT32X2,
	UINT32X3,
	UINT32X4,
	SINT32,
	SINT32X2,
	SINT32X3,
	SINT32X4,
	UNORM10_10_10_2,
};

struct StencilFace {
	Compare compare = Compare::ALWAYS;
	StencilOp fail = StencilOp::KEEP;
	StencilOp depth_fail = StencilOp::KEEP;
	StencilOp pass = StencilOp::KEEP;
};

struct BlendComponent {
	BlendOp op = BlendOp::ADD;
	BlendFactor src = BlendFactor::ONE;
	BlendFactor dst = BlendFactor::ZERO;
};

struct ColorTarget {
	// A target that is not present leaves a hole, so the fragment shader can skip an output.
	bool present = true;
	Format format = Format::RGBA8_UNORM;
	bool blend = false;
	BlendComponent color;
	BlendComponent alpha;
	uint32_t write_mask = 15;
};

struct VertexAttribute {
	VertexFormat format = VertexFormat::FLOAT32X3;
	uint32_t offset = 0;
	uint32_t location = 0;
};

struct VertexBufferLayout {
	uint32_t stride = 0;
	StepMode step = StepMode::VERTEX;
	std::vector<VertexAttribute> attributes;
};

struct DepthStencilState {
	Format format = Format::DEPTH32_FLOAT;
	bool depth_write = true;
	Compare depth_compare = Compare::LESS;
	StencilFace front;
	StencilFace back;
	uint32_t stencil_read_mask = 0xFFFFFFFF;
	uint32_t stencil_write_mask = 0xFFFFFFFF;
	int32_t bias = 0;
	float bias_slope = 0.0f;
	float bias_clamp = 0.0f;
};

// A pipeline-overridable constant, which is what a SPIR-V specialization constant becomes in WGSL. An integer or a
// boolean is the integer in bits. A float is the bits of the float.
struct PipelineConstant {
	uint32_t id = 0;
	uint32_t bits = 0;
	bool is_float = false;
};

// The form the JavaScript side reads: a count, then an id, the bits and a float flag for each.
[[nodiscard]] std::vector<uint32_t> constant_words(const std::vector<PipelineConstant> &in_constants);

struct RenderPipelineDesc {
	int layout = 0;
	int vertex_module = 0;
	const char *vertex_entry = "main";
	// Zero is a pipeline with no fragment stage.
	int fragment_module = 0;
	const char *fragment_entry = "main";
	Topology topology = Topology::TRIANGLE_LIST;
	// Only strip topologies use an index format. Zero is none, 1 is uint16, 2 is uint32.
	uint32_t strip_index_format = 0;
	FrontFace front_face = FrontFace::CCW;
	CullMode cull_mode = CullMode::NONE;
	bool has_depth_stencil = false;
	DepthStencilState depth_stencil;
	uint32_t samples = 1;
	bool alpha_to_coverage = false;
	std::vector<ColorTarget> colors;
	std::vector<VertexBufferLayout> vertex_buffers;
	// A constant goes to the stage whose module declares it. The browser refuses one a module does not have.
	std::vector<PipelineConstant> vertex_constants;
	std::vector<PipelineConstant> fragment_constants;
};

constexpr uint32_t PIPELINE_FIXED_WORDS = 23;
constexpr uint32_t COLOR_TARGET_WORDS = 9;

// The form the JavaScript side reads. A cache key is built from the same words.
[[nodiscard]] std::vector<uint32_t> render_pipeline_words(const RenderPipelineDesc &in_desc_arg);

// The color and depth formats of the passes a bundle can run in.
struct BundleDesc {
	std::vector<ColorTarget> colors;
	bool has_depth = false;
	Format depth_format = Format::DEPTH32_FLOAT;
	uint32_t samples = 1;
};

[[nodiscard]] std::vector<uint32_t> bundle_words(const BundleDesc &in_desc_arg);

} //namespace WebGPU
