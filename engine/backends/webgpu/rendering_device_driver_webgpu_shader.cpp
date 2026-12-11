/**************************************************************************/
/*  rendering_device_driver_webgpu_shader.cpp                             */
/**************************************************************************/

#include "engine/backends/webgpu/rendering_device_driver_webgpu.h"

#include "backends/webgpu/wgsl_bindings.h"

#include <algorithm>
#include <string>
#include <string_view>

using RDC = RenderingDeviceCommons;

namespace {

// The stages a WebGPU shader has, in the order of ShaderInfo::stages.
struct StageMap {
	RDC::ShaderStage stage;
	RDC::ShaderStage stage_bit;
	uint32_t webgpu;
};

constexpr StageMap SHADER_STAGES[] = {
	{ RDC::SHADER_STAGE_VERTEX, RDC::SHADER_STAGE_VERTEX_BIT, WebGPU::ShaderStage::VERTEX },
	{ RDC::SHADER_STAGE_FRAGMENT, RDC::SHADER_STAGE_FRAGMENT_BIT, WebGPU::ShaderStage::FRAGMENT },
	{ RDC::SHADER_STAGE_COMPUTE, RDC::SHADER_STAGE_COMPUTE_BIT, WebGPU::ShaderStage::COMPUTE },
};

uint32_t webgpu_stages(BitField<RDC::ShaderStage> p_stages) {
	uint32_t mask = 0;
	for (const StageMap &entry : SHADER_STAGES) {
		if (p_stages.has_flag(entry.stage_bit)) {
			mask |= entry.webgpu;
		}
	}
	return mask;
}

// A buffer takes SPIR-V binding b to WGSL binding 2b, so the reflection of binding slot / 2 says whether it is dynamic.
bool is_dynamic_binding(const RDC::ShaderReflection &p_reflection, uint32_t p_group, uint32_t p_slot) {
	if (p_group >= p_reflection.uniform_sets.size() || p_slot % 2 != 0) {
		return false;
	}
	for (const RDC::ShaderUniform &uniform : p_reflection.uniform_sets[p_group]) {
		if (uniform.binding == p_slot / 2) {
			return uniform.type == RDC::UNIFORM_TYPE_UNIFORM_BUFFER_DYNAMIC || uniform.type == RDC::UNIFORM_TYPE_STORAGE_BUFFER_DYNAMIC;
		}
	}
	return false;
}

bool has_slot(const std::vector<WebGPU::BindGroupLayoutEntry> &p_entries, uint32_t p_slot) {
	return std::any_of(p_entries.begin(), p_entries.end(), [p_slot](const WebGPU::BindGroupLayoutEntry &p_entry) { return p_entry.binding == p_slot; });
}

} //namespace

bool RenderingDeviceDriverWebGPU::_shader_stages_create(ShaderInfo &r_info, const RenderingShaderContainerWebGPU &p_container, std::vector<WebGPU::StageBinding> &r_merged) {
	for (uint32_t i = 0; i < SHADER_STAGE_COUNT; i++) {
		const CharString source = p_container.get_stage_source(SHADER_STAGES[i].stage).utf8();
		if (source.length() == 0) {
			continue;
		}
		const std::string_view wgsl(source.get_data(), source.length());
		std::vector<WebGPU::WgslBinding> bindings;
		std::string error;
		ERR_FAIL_COND_V_MSG(!WebGPU::wgsl_parse_bindings(wgsl, bindings, error) || !WebGPU::wgsl_merge_bindings(bindings, SHADER_STAGES[i].webgpu, r_merged, error), false, String::utf8(error.c_str()));
		r_info.stages[i].module = WebGPU::shader_module_create(source.get_data());
		r_info.stages[i].override_ids = WebGPU::wgsl_parse_override_ids(wgsl);
	}
	return true;
}

bool RenderingDeviceDriverWebGPU::_shader_layouts_create(ShaderInfo &r_info, const ShaderReflection &p_reflection, const std::vector<WebGPU::StageBinding> &p_merged) {
	ERR_FAIL_COND_V_MSG(!ring, false, "The driver is not initialized.");
	ERR_FAIL_COND_V_MSG(p_reflection.push_constant_size > PUSH_CONSTANT_SIZE, false, vformat("The shader has %d bytes of push constants. WebGPU takes %d.", p_reflection.push_constant_size, PUSH_CONSTANT_SIZE));
	r_info.has_ring = p_reflection.push_constant_size > 0;
	const uint32_t set_count = MAX(static_cast<uint32_t>(p_reflection.uniform_sets.size()), r_info.has_ring ? 1u : 0u);
	ERR_FAIL_COND_V_MSG(set_count > WebGPU::device_limit("maxBindGroups"), false, vformat("The shader has %d uniform sets. The device takes %d.", set_count, WebGPU::device_limit("maxBindGroups")));
	r_info.sets.resize(set_count);

	// A sampler in the shader means a filtering one, so its float textures must be filterable.
	const bool filtering = std::any_of(p_merged.begin(), p_merged.end(), [](const WebGPU::StageBinding &p_merged_binding) { return p_merged_binding.binding.kind == WebGPU::WgslBinding::Kind::SAMPLER; });
	for (const WebGPU::StageBinding &merged : p_merged) {
		const WebGPU::WgslBinding &binding = merged.binding;
		ERR_FAIL_COND_V_MSG(binding.group >= set_count, false, vformat("The module uses group %d, which the shader has no uniform set for.", binding.group));
		const bool is_ring = binding.group == RenderingShaderContainerWebGPU::RING_GROUP && binding.slot == RenderingShaderContainerWebGPU::RING_BINDING;
		r_info.sets[binding.group].entries.push_back(WebGPU::wgsl_layout_entry(binding, merged.stages, is_ring || is_dynamic_binding(p_reflection, binding.group, binding.slot), filtering));
	}
	// A module that reads its push constants declares the ring itself. One that does not still gets the entry.
	if (r_info.has_ring && !has_slot(r_info.sets[RenderingShaderContainerWebGPU::RING_GROUP].entries, RenderingShaderContainerWebGPU::RING_BINDING)) {
		const uint32_t stages = webgpu_stages(p_reflection.push_constant_stages);
		r_info.sets[RenderingShaderContainerWebGPU::RING_GROUP].entries.push_back(WebGPU::BindGroupLayoutEntry::buffer(RenderingShaderContainerWebGPU::RING_BINDING, stages, WebGPU::BufferBindingType::READ_ONLY_STORAGE, true));
	}

	std::vector<const WebGPU::BindGroupLayout *> layouts;
	for (ShaderSetInfo &set : r_info.sets) {
		std::sort(set.entries.begin(), set.entries.end(), [](const WebGPU::BindGroupLayoutEntry &p_a, const WebGPU::BindGroupLayoutEntry &p_b) { return p_a.binding < p_b.binding; });
		set.layout_id = _set_layout_id(set.entries);
		set.layout = WebGPU::bind_group_layout_create(set.entries.data(), static_cast<int>(set.entries.size()));
		if (set.entries.empty()) {
			set.empty_group = WebGPU::bind_group_create(set.layout, nullptr, 0);
		}
		layouts.push_back(&set.layout);
	}
	r_info.pipeline_layout = WebGPU::pipeline_layout_create(layouts.data(), static_cast<int>(layouts.size()));
	ERR_FAIL_COND_V_MSG(!r_info.pipeline_layout.is_valid(), false, "The browser refused the pipeline layout.");

	// RenderingDevice makes no uniform set for a set the shader does not have, so the ring needs a bind group of its own.
	ShaderSetInfo *first = r_info.sets.empty() ? nullptr : &r_info.sets[RenderingShaderContainerWebGPU::RING_GROUP];
	if (r_info.has_ring && first->entries.size() == 1) {
		const WebGPU::BindGroupEntry entry = WebGPU::BindGroupEntry::buffer(RenderingShaderContainerWebGPU::RING_BINDING, ring->get_buffer(), 0, PUSH_CONSTANT_SIZE);
		r_info.ring_group = WebGPU::bind_group_create(first->layout, &entry, 1);
	}
	return true;
}

RDD::ShaderID RenderingDeviceDriverWebGPU::shader_create_from_container(const Ref<RenderingShaderContainer> &p_shader_container, const Vector<ImmutableSampler> &p_immutable_samplers) {
	// RenderingDevice still lists an immutable sampler in the uniform set, so the bind group carries it like any other.
	const RenderingShaderContainerWebGPU *container = Object::cast_to<RenderingShaderContainerWebGPU>(p_shader_container.ptr());
	ERR_FAIL_NULL_V_MSG(container, ShaderID(), "The shader container is not a WebGPU one.");
	const ShaderReflection reflection = container->get_shader_reflection();

	ShaderInfo *info = shaders.alloc();
	std::vector<WebGPU::StageBinding> merged;
	if (!_shader_stages_create(*info, *container, merged) || !_shader_layouts_create(*info, reflection, merged)) {
		shaders.free(info);
		return ShaderID();
	}
	return ShaderID(info);
}

void RenderingDeviceDriverWebGPU::shader_free(ShaderID p_shader) {
	shaders.free(reinterpret_cast<ShaderInfo *>(p_shader.id));
}

void RenderingDeviceDriverWebGPU::shader_destroy_modules(ShaderID p_shader) {
	// RenderingDevice calls this once every pipeline it wants is made, so the modules have no more use.
	ShaderInfo *info = reinterpret_cast<ShaderInfo *>(p_shader.id);
	for (ShaderStageInfo &stage : info->stages) {
		stage.module.reset();
	}
}

bool RenderingDeviceDriverWebGPU::_uniform_buffer_entry(const BoundUniform &p_uniform, bool p_dynamic, LocalVector<SetEntry> &r_entries) const {
	ERR_FAIL_COND_V_MSG(p_uniform.ids.size() != 1, false, "A buffer uniform binds one buffer.");
	const BufferInfo *buffer = reinterpret_cast<const BufferInfo *>(p_uniform.ids[0].id);
	ERR_FAIL_COND_V_MSG(buffer->dynamic != p_dynamic, false, "A dynamic uniform needs a dynamic buffer, and a plain one needs a plain buffer.");
	// A dynamic buffer binds one slice and the offset picks the frame. Zero binds the whole buffer.
	const uint32_t size = p_dynamic ? static_cast<uint32_t>(buffer->size) : 0;
	r_entries.push_back({ WebGPU::BindGroupEntry::buffer(p_uniform.binding * 2, buffer->gpu, 0, size), p_dynamic ? buffer : nullptr });
	return true;
}

bool RenderingDeviceDriverWebGPU::_uniform_entries(const BoundUniform &p_uniform, LocalVector<SetEntry> &r_entries) const {
	const uint32_t slot = p_uniform.binding * 2;
	switch (p_uniform.type) {
		case UNIFORM_TYPE_UNIFORM_BUFFER:
		case UNIFORM_TYPE_STORAGE_BUFFER:
			return _uniform_buffer_entry(p_uniform, false, r_entries);
		case UNIFORM_TYPE_UNIFORM_BUFFER_DYNAMIC:
		case UNIFORM_TYPE_STORAGE_BUFFER_DYNAMIC:
			return _uniform_buffer_entry(p_uniform, true, r_entries);
		case UNIFORM_TYPE_SAMPLER:
			ERR_FAIL_COND_V_MSG(p_uniform.ids.size() != 1, false, "WebGPU takes one sampler for a sampler uniform, not an array.");
			r_entries.push_back({ WebGPU::BindGroupEntry::sampler(slot, reinterpret_cast<const SamplerInfo *>(p_uniform.ids[0].id)->gpu), nullptr });
			return true;
		case UNIFORM_TYPE_SAMPLER_WITH_TEXTURE:
			ERR_FAIL_COND_V_MSG(p_uniform.ids.size() != 2, false, "WebGPU takes one combined texture and sampler, not an array of them.");
			r_entries.push_back({ WebGPU::BindGroupEntry::sampler(slot + 1, reinterpret_cast<const SamplerInfo *>(p_uniform.ids[0].id)->gpu), nullptr });
			r_entries.push_back({ WebGPU::BindGroupEntry::view(slot, reinterpret_cast<const TextureInfo *>(p_uniform.ids[1].id)->view), nullptr });
			return true;
		case UNIFORM_TYPE_TEXTURE:
		case UNIFORM_TYPE_INPUT_ATTACHMENT:
		case UNIFORM_TYPE_IMAGE: {
			// One image takes the plain slot, or the slot of an array of one. A set keeps only the slots its shader declares.
			if (p_uniform.ids.size() == 1) {
				r_entries.push_back({ WebGPU::BindGroupEntry::view(slot, reinterpret_cast<const TextureInfo *>(p_uniform.ids[0].id)->view), nullptr });
			}
			for (uint32_t i = 0; i < p_uniform.ids.size(); i++) {
				const uint32_t element_slot = WebGPU::ARRAY_BINDING_BASE + p_uniform.binding * WebGPU::ARRAY_BINDING_STRIDE + i;
				r_entries.push_back({ WebGPU::BindGroupEntry::view(element_slot, reinterpret_cast<const TextureInfo *>(p_uniform.ids[i].id)->view), nullptr });
			}
			return true;
		}
		default:
			ERR_FAIL_V_MSG(false, vformat("WebGPU has no uniform of type %d.", static_cast<int>(p_uniform.type)));
	}
}

uint32_t RenderingDeviceDriverWebGPU::_set_layout_id(const std::vector<WebGPU::BindGroupLayoutEntry> &p_entries) {
	const auto found = std::find(set_layouts.begin(), set_layouts.end(), p_entries);
	if (found != set_layouts.end()) {
		return static_cast<uint32_t>(found - set_layouts.begin());
	}
	set_layouts.push_back(p_entries);
	return static_cast<uint32_t>(set_layouts.size() - 1);
}

const RenderingDeviceDriverWebGPU::SetGroup *RenderingDeviceDriverWebGPU::_set_group(UniformSetInfo &r_set, const ShaderInfo &p_shader, uint32_t p_set_index) const {
	ERR_FAIL_COND_V_MSG(p_set_index >= p_shader.sets.size(), nullptr, vformat("The shader has no uniform set %d.", p_set_index));
	const ShaderSetInfo &target = p_shader.sets[p_set_index];
	for (const SetGroup &known : r_set.groups) {
		if (known.layout_id == target.layout_id) {
			return &known;
		}
	}

	// The module of a stage leaves out a resource it never names. Shaders of one family then take different parts of a set, and each part needs a group of its own.
	SetGroup made;
	std::vector<WebGPU::BindGroupEntry> group_entries;
	for (const SetEntry &set_entry : r_set.entries) {
		if (!has_slot(target.entries, set_entry.entry.binding)) {
			continue;
		}
		group_entries.push_back(set_entry.entry);
		if (set_entry.dynamic != nullptr) {
			made.dynamic_buffers.push_back(set_entry.dynamic);
		}
	}
	ERR_FAIL_COND_V_MSG(group_entries.size() != target.entries.size(), nullptr, vformat("Uniform set %d binds %d resources. The shader declares %d.", p_set_index, static_cast<int>(group_entries.size()), static_cast<int>(target.entries.size())));
	ERR_FAIL_COND_V_MSG(made.dynamic_buffers.size() > MAX_DYNAMIC_BUFFERS, nullptr, vformat("A uniform set takes at most %d dynamic buffers.", MAX_DYNAMIC_BUFFERS));

	made.layout_id = target.layout_id;
	made.has_ring = p_set_index == RenderingShaderContainerWebGPU::RING_GROUP && has_slot(target.entries, RenderingShaderContainerWebGPU::RING_BINDING);
	made.group = WebGPU::bind_group_create(target.layout, group_entries.data(), static_cast<int>(group_entries.size()));
	return &r_set.groups.emplace_back(std::move(made));
}

RDD::UniformSetID RenderingDeviceDriverWebGPU::uniform_set_create(VectorView<BoundUniform> p_uniforms, ShaderID p_shader, uint32_t p_set_index, int p_linear_pool_index) {
	const ShaderInfo *shader = reinterpret_cast<const ShaderInfo *>(p_shader.id);
	ERR_FAIL_COND_V_MSG(p_set_index >= shader->sets.size(), UniformSetID(), vformat("The shader has no uniform set %d.", p_set_index));

	UniformSetInfo *info = uniform_sets.alloc();
	bool made = true;
	for (uint32_t i = 0; made && i < p_uniforms.size(); i++) {
		made = _uniform_entries(p_uniforms[i], info->entries);
	}
	if (made && shader->has_ring && p_set_index == RenderingShaderContainerWebGPU::RING_GROUP) {
		info->entries.push_back({ WebGPU::BindGroupEntry::buffer(RenderingShaderContainerWebGPU::RING_BINDING, ring->get_buffer(), 0, PUSH_CONSTANT_SIZE), nullptr });
	}
	std::sort(info->entries.ptr(), info->entries.ptr() + info->entries.size(), [](const SetEntry &p_a, const SetEntry &p_b) { return p_a.entry.binding < p_b.entry.binding; });

	// The first bind makes the groups of other layouts. The shader the set is made for checks it binds what that shader declares.
	if (!made || _set_group(*info, *shader, p_set_index) == nullptr) {
		uniform_sets.free(info);
		return UniformSetID();
	}
	return UniformSetID(info);
}

void RenderingDeviceDriverWebGPU::uniform_set_free(UniformSetID p_uniform_set) {
	uniform_sets.free(reinterpret_cast<UniformSetInfo *>(p_uniform_set.id));
}

uint32_t RenderingDeviceDriverWebGPU::uniform_sets_get_dynamic_offsets(VectorView<UniformSetID> p_uniform_sets, ShaderID p_shader, uint32_t p_first_set_index, uint32_t p_set_count) const {
	uint32_t mask = 0;
	uint32_t shift = 0;
	for (uint32_t i = 0; i < p_set_count; i++) {
		UniformSetInfo *set = reinterpret_cast<UniformSetInfo *>(p_uniform_sets[i].id);
		const SetGroup *group = _set_group(*set, *reinterpret_cast<const ShaderInfo *>(p_shader.id), p_first_set_index + i);
		if (group == nullptr) {
			continue;
		}
		for (const BufferInfo *buffer : group->dynamic_buffers) {
			mask |= buffer->slice << shift;
			shift += 4;
		}
	}
	return mask;
}

void RenderingDeviceDriverWebGPU::command_uniform_set_prepare_for_use(CommandBufferID p_cmd_buffer, UniformSetID p_uniform_set, ShaderID p_shader, uint32_t p_set_index) {
	// A bind group needs no transition. WebGPU tracks the use of each resource itself.
}

const RenderingShaderContainerFormat &RenderingDeviceDriverWebGPU::get_shader_container_format() const {
	return shader_container_format;
}
