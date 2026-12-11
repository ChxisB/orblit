/**************************************************************************/
/*  rendering_device_driver_webgpu_shader.cpp                             */
/**************************************************************************/

#include "backends/webgpu/rendering_device_driver_webgpu.h"
#include "backends/webgpu/wgsl_bindings.h"

#include <algorithm>
#include <string>
#include <string_view>

namespace {

// The stages a WebGPU shader has, in the order of ShaderInfo::stages.
struct StageMap {
	RenderingDeviceCommons::ShaderStage stage;
	RenderingDeviceCommons::ShaderStage stage_bit;
	uint32_t webgpu;
};

constexpr StageMap SHADER_STAGES[] = {
	{ RenderingDeviceCommons::SHADER_STAGE_VERTEX, RenderingDeviceCommons::SHADER_STAGE_VERTEX_BIT, WebGPU::ShaderStage::VERTEX },
	{ RenderingDeviceCommons::SHADER_STAGE_FRAGMENT, RenderingDeviceCommons::SHADER_STAGE_FRAGMENT_BIT, WebGPU::ShaderStage::FRAGMENT },
	{ RenderingDeviceCommons::SHADER_STAGE_COMPUTE, RenderingDeviceCommons::SHADER_STAGE_COMPUTE_BIT, WebGPU::ShaderStage::COMPUTE },
};

uint32_t webgpu_stages(BitField<RenderingDeviceCommons::ShaderStage> in_stages) {
	uint32_t mask = 0;
	for (const StageMap &entry : SHADER_STAGES) {
		if (in_stages.has_flag(entry.stage_bit)) {
			mask |= entry.webgpu;
		}
	}
	return mask;
}

// A buffer takes SPIR-V binding b to WGSL binding 2b, so the reflection of binding slot / 2 says whether it is dynamic.
bool is_dynamic_binding(const RenderingDeviceCommons::ShaderReflection &in_reflection, uint32_t in_group_arg, uint32_t in_slot) {
	if (in_group_arg >= in_reflection.uniform_sets.size() || in_slot % 2 != 0) {
		return false;
	}
	for (const RenderingDeviceCommons::ShaderUniform &uniform : in_reflection.uniform_sets[in_group_arg]) {
		if (uniform.binding == in_slot / 2) {
			return uniform.type == RenderingDeviceCommons::UNIFORM_TYPE_UNIFORM_BUFFER_DYNAMIC || uniform.type == RenderingDeviceCommons::UNIFORM_TYPE_STORAGE_BUFFER_DYNAMIC;
		}
	}
	return false;
}

bool has_slot(const std::vector<WebGPU::BindGroupLayoutEntry> &in_entries, uint32_t in_slot) {
	return std::any_of(in_entries.begin(), in_entries.end(), [in_slot](const WebGPU::BindGroupLayoutEntry &in_entry) { return in_entry.binding == in_slot; });
}

} //namespace

bool RenderingDeviceDriverWebGPU::_shader_stages_create(ShaderInfo &out_info_arg, const RenderingShaderContainerWebGPU &in_container_arg, std::vector<WebGPU::StageBinding> &out_merged) {
	for (uint32_t i = 0; i < SHADER_STAGE_COUNT; i++) {
		const CharString source = in_container_arg.get_stage_source(SHADER_STAGES[i].stage).utf8();
		if (source.length() == 0) {
			continue;
		}
		const std::string_view wgsl(source.get_data(), source.length());
		std::vector<WebGPU::WgslBinding> bindings;
		std::string error;
		RETURN_VALUE_IF_MSG(!WebGPU::wgsl_parse_bindings(wgsl, bindings, error) || !WebGPU::wgsl_merge_bindings(bindings, SHADER_STAGES[i].webgpu, out_merged, error), false, String::utf8(error.c_str()));
		out_info_arg.stages[i].module = WebGPU::shader_module_create(source.get_data());
		out_info_arg.stages[i].override_ids = WebGPU::wgsl_parse_override_ids(wgsl);
	}
	return true;
}

bool RenderingDeviceDriverWebGPU::_shader_layouts_create(ShaderInfo &out_info_arg, const ShaderReflection &in_reflection, const std::vector<WebGPU::StageBinding> &in_merged) {
	RETURN_VALUE_IF_MSG(!ring, false, "The driver is not initialized.");
	RETURN_VALUE_IF_MSG(in_reflection.push_constant_size > PUSH_CONSTANT_SIZE, false, vformat("The shader has %d bytes of push constants. WebGPU takes %d.", in_reflection.push_constant_size, PUSH_CONSTANT_SIZE));
	out_info_arg.has_ring = in_reflection.push_constant_size > 0;
	const uint32_t set_count = MAX(static_cast<uint32_t>(in_reflection.uniform_sets.size()), out_info_arg.has_ring ? 1u : 0u);
	RETURN_VALUE_IF_MSG(set_count > WebGPU::device_limit("maxBindGroups"), false, vformat("The shader has %d uniform sets. The device takes %d.", set_count, WebGPU::device_limit("maxBindGroups")));
	out_info_arg.sets.resize(set_count);

	// A sampler in the shader means a filtering one, so its float textures must be filterable.
	const bool filtering = std::any_of(in_merged.begin(), in_merged.end(), [](const WebGPU::StageBinding &in_merged_binding) { return in_merged_binding.binding.kind == WebGPU::WgslBinding::Kind::SAMPLER; });
	for (const WebGPU::StageBinding &merged : in_merged) {
		const WebGPU::WgslBinding &binding = merged.binding;
		RETURN_VALUE_IF_MSG(binding.group >= set_count, false, vformat("The module uses group %d, which the shader has no uniform set for.", binding.group));
		const bool is_ring = binding.group == RenderingShaderContainerWebGPU::RING_GROUP && binding.slot == RenderingShaderContainerWebGPU::RING_BINDING;
		out_info_arg.sets[binding.group].entries.push_back(WebGPU::wgsl_layout_entry(binding, merged.stages, is_ring || is_dynamic_binding(in_reflection, binding.group, binding.slot), filtering));
	}
	// A module that reads its push constants declares the ring itself. One that does not still gets the entry.
	if (out_info_arg.has_ring && !has_slot(out_info_arg.sets[RenderingShaderContainerWebGPU::RING_GROUP].entries, RenderingShaderContainerWebGPU::RING_BINDING)) {
		const uint32_t stages = webgpu_stages(in_reflection.push_constant_stages);
		out_info_arg.sets[RenderingShaderContainerWebGPU::RING_GROUP].entries.push_back(WebGPU::BindGroupLayoutEntry::buffer(RenderingShaderContainerWebGPU::RING_BINDING, stages, WebGPU::BufferBindingType::READ_ONLY_STORAGE, true));
	}

	std::vector<const WebGPU::BindGroupLayout *> layouts;
	for (ShaderSetInfo &set : out_info_arg.sets) {
		std::sort(set.entries.begin(), set.entries.end(), [](const WebGPU::BindGroupLayoutEntry &in_a_arg, const WebGPU::BindGroupLayoutEntry &in_b_arg) { return in_a_arg.binding < in_b_arg.binding; });
		set.layout_id = _set_layout_id(set.entries);
		set.layout = WebGPU::bind_group_layout_create(set.entries.data(), static_cast<int>(set.entries.size()));
		if (set.entries.empty()) {
			set.empty_group = WebGPU::bind_group_create(set.layout, nullptr, 0);
		}
		layouts.push_back(&set.layout);
	}
	out_info_arg.pipeline_layout = WebGPU::pipeline_layout_create(layouts.data(), static_cast<int>(layouts.size()));
	RETURN_VALUE_IF_MSG(!out_info_arg.pipeline_layout.is_valid(), false, "The browser refused the pipeline layout.");

	// RenderingDevice makes no uniform set for a set the shader does not have, so the ring needs a bind group of its own.
	ShaderSetInfo *first = out_info_arg.sets.empty() ? nullptr : &out_info_arg.sets[RenderingShaderContainerWebGPU::RING_GROUP];
	if (out_info_arg.has_ring && first->entries.size() == 1) {
		const WebGPU::BindGroupEntry entry = WebGPU::BindGroupEntry::buffer(RenderingShaderContainerWebGPU::RING_BINDING, ring->get_buffer(), 0, PUSH_CONSTANT_SIZE);
		out_info_arg.ring_group = WebGPU::bind_group_create(first->layout, &entry, 1);
	}
	return true;
}

RenderingDeviceDriver::ShaderID RenderingDeviceDriverWebGPU::shader_create_from_container(const Ref<RenderingShaderContainer> &in_shader_container, const Vector<ImmutableSampler> &in_immutable_samplers) {
	// RenderingDevice still lists an immutable sampler in the uniform set, so the bind group carries it like any other.
	const RenderingShaderContainerWebGPU *container = Object::cast_to<RenderingShaderContainerWebGPU>(in_shader_container.ptr());
	RETURN_VALUE_IF_NULL_MSG(container, ShaderID(), "The shader container is not a WebGPU one.");
	const ShaderReflection reflection = container->get_shader_reflection();

	ShaderInfo *info = shaders.alloc();
	std::vector<WebGPU::StageBinding> merged;
	if (!_shader_stages_create(*info, *container, merged) || !_shader_layouts_create(*info, reflection, merged)) {
		shaders.free(info);
		return ShaderID();
	}
	return ShaderID(info);
}

void RenderingDeviceDriverWebGPU::shader_free(ShaderID in_shader) {
	shaders.free(reinterpret_cast<ShaderInfo *>(in_shader.id));
}

void RenderingDeviceDriverWebGPU::shader_destroy_modules(ShaderID in_shader) {
	// RenderingDevice calls this once every pipeline it wants is made, so the modules have no more use.
	ShaderInfo *info = reinterpret_cast<ShaderInfo *>(in_shader.id);
	for (ShaderStageInfo &stage : info->stages) {
		stage.module.reset();
	}
}

bool RenderingDeviceDriverWebGPU::_uniform_buffer_entry(const BoundUniform &in_uniform, bool in_dynamic, LocalVector<SetEntry> &out_entries) const {
	RETURN_VALUE_IF_MSG(in_uniform.ids.size() != 1, false, "A buffer uniform binds one buffer.");
	const BufferInfo *buffer = reinterpret_cast<const BufferInfo *>(in_uniform.ids[0].id);
	RETURN_VALUE_IF_MSG(buffer->dynamic != in_dynamic, false, "A dynamic uniform needs a dynamic buffer, and a plain one needs a plain buffer.");
	// A dynamic buffer binds one slice and the offset picks the frame. Zero binds the whole buffer.
	const uint32_t size = in_dynamic ? static_cast<uint32_t>(buffer->size) : 0;
	out_entries.push_back({ WebGPU::BindGroupEntry::buffer(in_uniform.binding * 2, buffer->gpu, 0, size), in_dynamic ? buffer : nullptr });
	return true;
}

bool RenderingDeviceDriverWebGPU::_uniform_entries(const BoundUniform &in_uniform, LocalVector<SetEntry> &out_entries) const {
	const uint32_t slot = in_uniform.binding * 2;
	switch (in_uniform.type) {
		case UNIFORM_TYPE_UNIFORM_BUFFER:
		case UNIFORM_TYPE_STORAGE_BUFFER:
			return _uniform_buffer_entry(in_uniform, false, out_entries);
		case UNIFORM_TYPE_UNIFORM_BUFFER_DYNAMIC:
		case UNIFORM_TYPE_STORAGE_BUFFER_DYNAMIC:
			return _uniform_buffer_entry(in_uniform, true, out_entries);
		case UNIFORM_TYPE_SAMPLER:
			RETURN_VALUE_IF_MSG(in_uniform.ids.size() != 1, false, "WebGPU takes one sampler for a sampler uniform, not an array.");
			out_entries.push_back({ WebGPU::BindGroupEntry::sampler(slot, reinterpret_cast<const SamplerInfo *>(in_uniform.ids[0].id)->gpu), nullptr });
			return true;
		case UNIFORM_TYPE_SAMPLER_WITH_TEXTURE:
			RETURN_VALUE_IF_MSG(in_uniform.ids.size() != 2, false, "WebGPU takes one combined texture and sampler, not an array of them.");
			out_entries.push_back({ WebGPU::BindGroupEntry::sampler(slot + 1, reinterpret_cast<const SamplerInfo *>(in_uniform.ids[0].id)->gpu), nullptr });
			out_entries.push_back({ WebGPU::BindGroupEntry::view(slot, reinterpret_cast<const TextureInfo *>(in_uniform.ids[1].id)->view), nullptr });
			return true;
		case UNIFORM_TYPE_TEXTURE:
		case UNIFORM_TYPE_INPUT_ATTACHMENT:
		case UNIFORM_TYPE_IMAGE: {
			// One image takes the plain slot, or the slot of an array of one. A set keeps only the slots its shader declares.
			if (in_uniform.ids.size() == 1) {
				out_entries.push_back({ WebGPU::BindGroupEntry::view(slot, reinterpret_cast<const TextureInfo *>(in_uniform.ids[0].id)->view), nullptr });
			}
			for (uint32_t i = 0; i < in_uniform.ids.size(); i++) {
				const uint32_t element_slot = WebGPU::ARRAY_BINDING_BASE + in_uniform.binding * WebGPU::ARRAY_BINDING_STRIDE + i;
				out_entries.push_back({ WebGPU::BindGroupEntry::view(element_slot, reinterpret_cast<const TextureInfo *>(in_uniform.ids[i].id)->view), nullptr });
			}
			return true;
		}
		default:
			RETURN_VALUE_AFTER_ERROR_MSG(false, vformat("WebGPU has no uniform of type %d.", static_cast<int>(in_uniform.type)));
	}
}

uint32_t RenderingDeviceDriverWebGPU::_set_layout_id(const std::vector<WebGPU::BindGroupLayoutEntry> &in_entries) {
	const auto found = std::find(set_layouts.begin(), set_layouts.end(), in_entries);
	if (found != set_layouts.end()) {
		return static_cast<uint32_t>(found - set_layouts.begin());
	}
	set_layouts.push_back(in_entries);
	return static_cast<uint32_t>(set_layouts.size() - 1);
}

const RenderingDeviceDriverWebGPU::SetGroup *RenderingDeviceDriverWebGPU::_set_group(UniformSetInfo &out_set, const ShaderInfo &in_shader, uint32_t in_set_index) const {
	RETURN_VALUE_IF_MSG(in_set_index >= in_shader.sets.size(), nullptr, vformat("The shader has no uniform set %d.", in_set_index));
	const ShaderSetInfo &target = in_shader.sets[in_set_index];
	for (const SetGroup &known : out_set.groups) {
		if (known.layout_id == target.layout_id) {
			return &known;
		}
	}

	// The module of a stage leaves out a resource it never names. Shaders of one family then take different parts of a set, and each part needs a group of its own.
	SetGroup made;
	std::vector<WebGPU::BindGroupEntry> group_entries;
	for (const SetEntry &set_entry : out_set.entries) {
		if (!has_slot(target.entries, set_entry.entry.binding)) {
			continue;
		}
		group_entries.push_back(set_entry.entry);
		if (set_entry.dynamic != nullptr) {
			made.dynamic_buffers.push_back(set_entry.dynamic);
		}
	}
	RETURN_VALUE_IF_MSG(group_entries.size() != target.entries.size(), nullptr, vformat("Uniform set %d binds %d resources. The shader declares %d.", in_set_index, static_cast<int>(group_entries.size()), static_cast<int>(target.entries.size())));
	RETURN_VALUE_IF_MSG(made.dynamic_buffers.size() > MAX_DYNAMIC_BUFFERS, nullptr, vformat("A uniform set takes at most %d dynamic buffers.", MAX_DYNAMIC_BUFFERS));

	made.layout_id = target.layout_id;
	made.has_ring = in_set_index == RenderingShaderContainerWebGPU::RING_GROUP && has_slot(target.entries, RenderingShaderContainerWebGPU::RING_BINDING);
	made.group = WebGPU::bind_group_create(target.layout, group_entries.data(), static_cast<int>(group_entries.size()));
	return &out_set.groups.emplace_back(std::move(made));
}

RenderingDeviceDriver::UniformSetID RenderingDeviceDriverWebGPU::uniform_set_create(VectorView<BoundUniform> in_uniforms, ShaderID in_shader, uint32_t in_set_index, int in_linear_pool_index) {
	const ShaderInfo *shader = reinterpret_cast<const ShaderInfo *>(in_shader.id);
	RETURN_VALUE_IF_MSG(in_set_index >= shader->sets.size(), UniformSetID(), vformat("The shader has no uniform set %d.", in_set_index));

	UniformSetInfo *info = uniform_sets.alloc();
	bool made = true;
	for (uint32_t i = 0; made && i < in_uniforms.size(); i++) {
		made = _uniform_entries(in_uniforms[i], info->entries);
	}
	if (made && shader->has_ring && in_set_index == RenderingShaderContainerWebGPU::RING_GROUP) {
		info->entries.push_back({ WebGPU::BindGroupEntry::buffer(RenderingShaderContainerWebGPU::RING_BINDING, ring->get_buffer(), 0, PUSH_CONSTANT_SIZE), nullptr });
	}
	std::sort(info->entries.ptr(), info->entries.ptr() + info->entries.size(), [](const SetEntry &in_a_arg, const SetEntry &in_b_arg) { return in_a_arg.entry.binding < in_b_arg.entry.binding; });

	// The first bind makes the groups of other layouts. The shader the set is made for checks it binds what that shader declares.
	if (!made || _set_group(*info, *shader, in_set_index) == nullptr) {
		uniform_sets.free(info);
		return UniformSetID();
	}
	return UniformSetID(info);
}

void RenderingDeviceDriverWebGPU::uniform_set_free(UniformSetID in_uniform_set) {
	uniform_sets.free(reinterpret_cast<UniformSetInfo *>(in_uniform_set.id));
}

uint32_t RenderingDeviceDriverWebGPU::uniform_sets_get_dynamic_offsets(VectorView<UniformSetID> in_uniform_sets, ShaderID in_shader, uint32_t in_first_set_index, uint32_t in_set_count) const {
	uint32_t mask = 0;
	uint32_t shift = 0;
	for (uint32_t i = 0; i < in_set_count; i++) {
		UniformSetInfo *set = reinterpret_cast<UniformSetInfo *>(in_uniform_sets[i].id);
		const SetGroup *group = _set_group(*set, *reinterpret_cast<const ShaderInfo *>(in_shader.id), in_first_set_index + i);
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

void RenderingDeviceDriverWebGPU::command_uniform_set_prepare_for_use(CommandBufferID in_cmd_buffer, UniformSetID in_uniform_set, ShaderID in_shader, uint32_t in_set_index) {
	// A bind group needs no transition. WebGPU tracks the use of each resource itself.
}

const RenderingShaderContainerFormat &RenderingDeviceDriverWebGPU::get_shader_container_format() const {
	return shader_container_format;
}
