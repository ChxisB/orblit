/**************************************************************************/
/*  wgsl_bindings_test.cpp                                                */
/**************************************************************************/

#include "backends/webgpu/test/wgsl_bindings_test.h"

#include "backends/webgpu/webgpu_render_state.h"
#include "backends/webgpu/wgsl_bindings.h"

#include <cstdio>
#include <cstring>
#include <vector>

using namespace WebGPU;

namespace {

// A compute module that uses every kind of resource the parser reads, written the way the translator writes them.
const char *ALL_KINDS = R"(
struct Params { scale : vec4<f32> };
struct Items { values : array<u32> };
@group(0) @binding(0) var<uniform> params : Params;
@group(0) @binding(2) var<storage, read> items : Items;
@group(0) @binding(4) var<storage, read_write> results : Items;
@group(0) @binding(6) var color_texture : texture_2d<f32>;
@group(0) @binding(7) var color_sampler : sampler;
@group(0) @binding(8) var shadow_texture : texture_depth_2d;
@group(0) @binding(9) var shadow_sampler : sampler_comparison;
@group(0) @binding(10) var ids : texture_2d<u32>;
@group(0) @binding(12) var layers : texture_2d_array<f32>;
@group(0) @binding(14) var sky : texture_cube<f32>;
@group(0) @binding(16) var volume : texture_3d<f32>;
@group(0) @binding(18) var resolved : texture_multisampled_2d<f32>;
@group(0) @binding(20) var output_image : texture_storage_2d<rgba8unorm, write>;
@group(1) @binding(0) var<storage, read> second_group : Items;
@compute @workgroup_size(1)
fn main() {
	let uv = vec2<f32>(0.5, 0.5);
	let colour = textureSampleLevel(color_texture, color_sampler, uv, 0.0) + textureSampleLevel(layers, color_sampler, uv, 0, 0.0);
	let sky_colour = textureSampleLevel(sky, color_sampler, vec3<f32>(0.0, 1.0, 0.0), 0.0) + textureSampleLevel(volume, color_sampler, vec3<f32>(uv, 0.5), 0.0);
	let shadow = textureSampleCompareLevel(shadow_texture, shadow_sampler, uv, 0.5);
	let id = textureLoad(ids, vec2<i32>(0, 0), 0).x;
	let sample = textureLoad(resolved, vec2<i32>(0, 0), 0);
	results.values[0] = items.values[0] + second_group.values[0] + id + u32(params.scale.x * (colour.x + sky_colour.x + shadow + sample.x));
	textureStore(output_image, vec2<i32>(0, 0), colour);
}
)";

// Override constants as the translator writes a specialization constant, and one entry point that reads them.
const char *OVERRIDES = R"(
@id(5) override count : u32 = 1u;
@id(7) override scale : f32 = 1.0;
@id(9) override enabled : bool = false;
@group(0) @binding(0) var<storage, read_write> data : array<f32>;
@compute @workgroup_size(1)
fn main() {
	if (enabled) {
		data[0] = scale * f32(count);
	}
}
)";

constexpr int SETTLE_FRAMES = 10;

int failures = 0;
int frames = 0;
Future pipeline_future;
Future override_future;
Future refused_future;
ComputePipeline sync_pipeline;
ShaderModule module;
ShaderModule override_module;
BindGroupLayout override_layout;
PipelineLayout override_pipeline_layout;
std::vector<BindGroupLayout> layouts;
PipelineLayout pipeline_layout;

void check(bool in_ok_arg, const char *in_what) {
	if (!in_ok_arg) {
		failures++;
		printf("FAIL %s\n", in_what);
	}
}

bool parse(const char *in_wgsl, std::vector<WgslBinding> &out_bindings) {
	std::string error;
	return wgsl_parse_bindings(in_wgsl, out_bindings, error);
}

void check_kind(const std::vector<WgslBinding> &in_bindings, uint32_t in_group_arg, uint32_t in_slot, WgslBinding::Kind in_kind, const char *in_what) {
	for (const WgslBinding &binding : in_bindings) {
		if (binding.group == in_group_arg && binding.slot == in_slot) {
			check(binding.kind == in_kind, in_what);
			return;
		}
	}
	check(false, in_what);
}

void check_parse(const std::vector<WgslBinding> &in_bindings) {
	using Kind = WgslBinding::Kind;
	check(in_bindings.size() == 14, "every declaration is read");
	check_kind(in_bindings, 0, 0, Kind::UNIFORM_BUFFER, "a uniform buffer");
	check_kind(in_bindings, 0, 2, Kind::READ_ONLY_STORAGE_BUFFER, "a read only storage buffer");
	check_kind(in_bindings, 0, 4, Kind::STORAGE_BUFFER, "a read write storage buffer");
	check_kind(in_bindings, 0, 6, Kind::FLOAT_TEXTURE, "a float texture");
	check_kind(in_bindings, 0, 7, Kind::SAMPLER, "a sampler");
	check_kind(in_bindings, 0, 8, Kind::DEPTH_TEXTURE, "a depth texture");
	check_kind(in_bindings, 0, 9, Kind::COMPARISON_SAMPLER, "a comparison sampler");
	check_kind(in_bindings, 0, 10, Kind::UINT_TEXTURE, "an unsigned integer texture");
	check_kind(in_bindings, 0, 20, Kind::STORAGE_TEXTURE, "a storage texture");
	check_kind(in_bindings, 1, 0, Kind::READ_ONLY_STORAGE_BUFFER, "a binding in the second group");
	for (const WgslBinding &binding : in_bindings) {
		if (binding.slot == 12) {
			check(binding.dimension == ViewDimension::D2_ARRAY, "an array texture keeps its dimension");
		} else if (binding.slot == 14) {
			check(binding.dimension == ViewDimension::CUBE, "a cube texture keeps its dimension");
		} else if (binding.slot == 16) {
			check(binding.dimension == ViewDimension::D3, "a volume texture keeps its dimension");
		} else if (binding.slot == 18) {
			check(binding.multisampled, "a multisampled texture is marked");
		} else if (binding.slot == 20) {
			check(binding.access == WgslBinding::Access::WRITE && binding.storage_format == Format::RGBA8_UNORM, "a storage texture keeps its format and access");
		}
	}
}

void check_unknown_declarations() {
	std::vector<WgslBinding> bindings;
	check(!parse("@group(0) @binding(0) var<private> x : i32;", bindings), "a private variable is refused");
	check(!parse("@group(0) @binding(0) var t : texture_2d<f16>;", bindings), "a half float texture is refused");
	check(!parse("@group(0) @binding(0) var t : texture_storage_2d<nothing, write>;", bindings), "an unknown storage format is refused");
	check(!parse("@group(0) @binding(0) var t : texture_storage_2d<rgba8unorm, sideways>;", bindings), "an unknown storage access is refused");
	check(!parse("@group(0) @binding(0) var t : binding_array<sampler, 4>;", bindings), "a binding array is refused");
	check(parse("fn main() {}\n// @group(0) is only text here\n", bindings) && bindings.empty(), "a module with no resources is empty");
	check(parse("\t@group(2) @binding(4) var<uniform> x : i32;", bindings) && bindings.size() == 1 && bindings[0].group == 2, "an indented declaration is read");
}

void check_override_ids() {
	const std::vector<uint32_t> ids = wgsl_parse_override_ids(OVERRIDES);
	check(ids.size() == 3 && ids[0] == 5 && ids[1] == 7 && ids[2] == 9, "the override ids of a module are read in order");
	check(wgsl_parse_override_ids(ALL_KINDS).empty(), "a module with no overrides has no ids");
	check(wgsl_parse_override_ids("  @id(3) override x : f32 = 1.0;").size() == 1, "an indented override is read");
}

// A binding both stages declare is one entry seen by both. A binding they declare differently is refused.
void check_merge_bindings() {
	std::vector<WgslBinding> vertex, fragment;
	std::string error;
	check(parse("@group(0) @binding(0) var<uniform> a : A;\n@group(0) @binding(2) var<uniform> b : B;", vertex), "the vertex module parses");
	check(parse("@group(0) @binding(0) var<uniform> a : A;\n@group(1) @binding(0) var t : texture_2d<f32>;", fragment), "the fragment module parses");
	std::vector<StageBinding> merged;
	check(wgsl_merge_bindings(vertex, ShaderStage::VERTEX, merged, error) && wgsl_merge_bindings(fragment, ShaderStage::FRAGMENT, merged, error), "stages that agree merge");
	check(merged.size() == 3, "a shared binding is one entry");
	check(merged[0].stages == (ShaderStage::VERTEX | ShaderStage::FRAGMENT), "a shared binding is visible to both stages");
	check(merged[1].stages == ShaderStage::VERTEX && merged[2].stages == ShaderStage::FRAGMENT, "a binding of one stage stays with it");
	std::vector<WgslBinding> clash;
	check(parse("@group(0) @binding(0) var<storage, read> a : A;", clash), "the clashing module parses");
	check(!wgsl_merge_bindings(clash, ShaderStage::COMPUTE, merged, error) && !error.empty(), "stages that disagree are refused");
}

PipelineConstant float_constant(uint32_t in_id_arg, float in_value) {
	PipelineConstant constant;
	constant.id = in_id_arg;
	constant.is_float = true;
	std::memcpy(&constant.bits, &in_value, sizeof(float));
	return constant;
}

PipelineConstant integer_constant(uint32_t in_id_arg, uint32_t in_value) {
	PipelineConstant constant;
	constant.id = in_id_arg;
	constant.bits = in_value;
	return constant;
}

// One pipeline sets all three kinds of constant. The other names an id the module does not have.
void make_override_pipelines() {
	override_module = shader_module_create(OVERRIDES);
	const BindGroupLayoutEntry entry = BindGroupLayoutEntry::buffer(0, ShaderStage::COMPUTE, BufferBindingType::STORAGE);
	override_layout = bind_group_layout_create(&entry, 1);
	const BindGroupLayout *pointer = &override_layout;
	override_pipeline_layout = pipeline_layout_create(&pointer, 1);
	const std::vector<uint32_t> good = constant_words({ integer_constant(5, 3), float_constant(7, 2.5f), integer_constant(9, 1) });
	const std::vector<uint32_t> bad = constant_words({ integer_constant(99, 1) });
	override_future = compute_pipeline_create_async(override_pipeline_layout, override_module, "main", good.data());
	refused_future = compute_pipeline_create_async(override_pipeline_layout, override_module, "main", bad.data());
	sync_pipeline = compute_pipeline_create(override_pipeline_layout, override_module, "main", good.data());
}

// A layout per group with the entries of that group. A sampler in the module means a filtering one.
void make_layouts(const std::vector<WgslBinding> &in_bindings) {
	bool filtering = false;
	uint32_t group_count = 0;
	for (const WgslBinding &binding : in_bindings) {
		filtering = filtering || binding.kind == WgslBinding::Kind::SAMPLER;
		group_count = binding.group + 1 > group_count ? binding.group + 1 : group_count;
	}
	for (uint32_t group = 0; group < group_count; group++) {
		std::vector<BindGroupLayoutEntry> entries;
		for (const WgslBinding &binding : in_bindings) {
			if (binding.group == group) {
				// The first uniform buffer is dynamic, as a draw's own data is.
				const bool dynamic = binding.kind == WgslBinding::Kind::UNIFORM_BUFFER;
				entries.push_back(wgsl_layout_entry(binding, ShaderStage::COMPUTE, dynamic, filtering));
			}
		}
		layouts.push_back(bind_group_layout_create(entries.data(), static_cast<int>(entries.size())));
	}
	std::vector<const BindGroupLayout *> pointers;
	for (const BindGroupLayout &layout : layouts) {
		pointers.push_back(&layout);
	}
	pipeline_layout = pipeline_layout_create(pointers.data(), static_cast<int>(pointers.size()));
}

} //namespace

void wgsl_bindings_test_start() {
	failures = 0;
	frames = 0;
	std::vector<WgslBinding> bindings;
	check(parse(ALL_KINDS, bindings), "the module with every kind of resource is read");
	check_parse(bindings);
	check_unknown_declarations();
	make_layouts(bindings);
	module = shader_module_create(ALL_KINDS);
	pipeline_future = compute_pipeline_create_async(pipeline_layout, module, "main");
	check_override_ids();
	check_merge_bindings();
	make_override_pipelines();
}

bool wgsl_bindings_test_step() {
	const bool waiting = future_state(pipeline_future) == FutureState::PENDING || future_state(override_future) == FutureState::PENDING || future_state(refused_future) == FutureState::PENDING;
	if (waiting || ++frames < SETTLE_FRAMES) {
		return true;
	}
	check(future_state(override_future) == FutureState::READY, "a pipeline takes integer, float and boolean constants");
	check(future_state(refused_future) == FutureState::FAILED, "a constant the module does not declare is refused");
	check(sync_pipeline.is_valid(), "a pipeline made without waiting has a handle");
	if (future_state(override_future) == FutureState::READY) {
		const ComputePipeline pipeline = take_result<Kind::COMPUTE_PIPELINE>(override_future);
	}
	const bool made = future_state(pipeline_future) == FutureState::READY;
	check(made, "a pipeline takes the layouts built from the module");
	if (made) {
		// Taking the result gives the pipeline an owner, which frees it at the end of this scope.
		const ComputePipeline pipeline = take_result<Kind::COMPUTE_PIPELINE>(pipeline_future);
	}
	check(error_count() == 0, "the browser reports no validation error for those layouts");
	pipeline_future.reset();
	override_future.reset();
	refused_future.reset();
	sync_pipeline.reset();
	override_module.reset();
	override_pipeline_layout.reset();
	override_layout.reset();
	module.reset();
	pipeline_layout.reset();
	layouts.clear();
	return false;
}

int wgsl_bindings_test_failures() {
	return failures;
}
