/**************************************************************************/
/*  wgsl_globals.cpp                                                      */

#include "wgsl_emitter.h"

#include "core/string/char_utils.h"

void WgslEmitter::note_written(uint32_t p_pointer) {
	written_variables.insert(pointer_roots.has(p_pointer) ? pointer_roots[p_pointer] : p_pointer);
}

void WgslEmitter::scan_resources() {
	for (const SpirvFunction &function : module.functions) {
		for (const SpirvBlock &block : function.blocks) {
			for (const SpirvInstruction &inst : block.body) {
				note_used_variables(inst);
				scan_instruction(inst);
			}
		}
	}
	propagate_resource_kinds();
}

namespace {

// Implicit level of detail and derivatives need uniform control flow in WGSL. GLSL does not ask for it.
bool needs_derivatives(spv::Op p_op) {
	switch (p_op) {
		case spv::Op::OpImageSampleImplicitLod:
		case spv::Op::OpImageSampleDrefImplicitLod:
		case spv::Op::OpImageSampleProjImplicitLod:
		case spv::Op::OpImageSampleProjDrefImplicitLod:
		case spv::Op::OpDPdx:
		case spv::Op::OpDPdy:
		case spv::Op::OpFwidth:
		case spv::Op::OpDPdxFine:
		case spv::Op::OpDPdyFine:
		case spv::Op::OpFwidthFine:
		case spv::Op::OpDPdxCoarse:
		case spv::Op::OpDPdyCoarse:
		case spv::Op::OpFwidthCoarse:
			return true;
		default:
			return false;
	}
}

} // namespace

uint32_t WgslEmitter::resource_type(uint32_t p_var) const {
	const uint32_t type = pointee(value_type(p_var));
	return module.op_of(type) == spv::Op::OpTypeArray ? module.defs[type].operand(1) : type;
}

uint32_t WgslEmitter::resource_count(uint32_t p_var) {
	const uint32_t type = pointee(value_type(p_var));
	return module.op_of(type) == spv::Op::OpTypeArray ? array_length(module.defs[type].operand(2)) : 1;
}

// A variable or a parameter that holds an image or a sampler. WGSL has no pointer to one, so it passes by value.
bool WgslEmitter::is_resource_pointer(uint32_t p_id) const {
	const spv::Op op = module.op_of(p_id);
	if (op != spv::Op::OpVariable && op != spv::Op::OpFunctionParameter) {
		return false;
	}
	const SpirvInstruction &type = module.defs[value_type(p_id)];
	return type.op == spv::Op::OpTypePointer && spv::StorageClass(type.operand(1)) == spv::StorageClass::UniformConstant;
}

WgslOrigin WgslEmitter::resource_origin(uint32_t p_var, uint32_t p_index) const {
	const spv::Op kind = module.op_of(resource_type(p_var));
	WgslOrigin origin;
	origin.image = kind == spv::Op::OpTypeSampler ? 0 : p_var;
	origin.sampler = kind == spv::Op::OpTypeImage ? 0 : p_var;
	origin.index = p_index;
	return origin;
}

// A literal that equals a variable id marks it used too. That keeps a declaration it could have left out, which is safe.
void WgslEmitter::note_used_variables(const SpirvInstruction &p_inst) {
	for (uint32_t i = 0; i < p_inst.count; i++) {
		if (module.op_of(p_inst.operand(i)) == spv::Op::OpVariable) {
			used_variables.insert(p_inst.operand(i));
		}
	}
}

// WGSL counts every declaration against the limits of a stage. A sampler that one stage compares with and another
// never touches would also be two types for one binding. So a stage declares only the resources it names.
bool WgslEmitter::is_unused_resource(uint32_t p_id) const {
	switch (spv::StorageClass(module.defs[p_id].operand(2))) {
		case spv::StorageClass::UniformConstant:
		case spv::StorageClass::Uniform:
		case spv::StorageClass::StorageBuffer:
		case spv::StorageClass::PushConstant:
			return !used_variables.has(p_id);
		default:
			return false;
	}
}

// Finds which variable an image or sampler value was loaded from. WGSL needs to know the use
// up front, because a sampler used for comparison is a different type.
void WgslEmitter::scan_instruction(const SpirvInstruction &p_inst) {
	uses_derivatives = uses_derivatives || needs_derivatives(p_inst.op);
	WgslOrigin origin;
	switch (p_inst.op) {
		case spv::Op::OpLoad:
			scan_load(p_inst);
			return;
		case spv::Op::OpSampledImage:
			origin.image = origins[p_inst.operand(2)].image;
			origin.index = origins[p_inst.operand(2)].index;
			origin.sampler = origins[p_inst.operand(3)].sampler;
			origins[p_inst.operand(1)] = origin;
			return;
		case spv::Op::OpImage:
			origin.image = origins[p_inst.operand(2)].image;
			origin.index = origins[p_inst.operand(2)].index;
			origins[p_inst.operand(1)] = origin;
			return;
		case spv::Op::OpImageSampleDrefImplicitLod:
		case spv::Op::OpImageSampleDrefExplicitLod:
		case spv::Op::OpImageSampleProjDrefImplicitLod:
		case spv::Op::OpImageSampleProjDrefExplicitLod:
		case spv::Op::OpImageDrefGather:
			origin = origins[p_inst.operand(2)];
			depth_textures.insert(origin.image);
			comparison_samplers.insert(origin.sampler);
			return;
		case spv::Op::OpAccessChain:
		case spv::Op::OpInBoundsAccessChain:
			scan_access_chain(p_inst);
			return;
		case spv::Op::OpStore:
		case spv::Op::OpCopyMemory:
			note_written(p_inst.operand(0));
			return;
		case spv::Op::OpFunctionCall:
			scan_call(p_inst);
			return;
		default:
			if (atomic_function(p_inst.op) != nullptr) {
				scan_atomic(p_inst);
			}
			return;
	}
}

// Only a variable, or one member of a struct, can be atomic in this translator. The rest is an error.
void WgslEmitter::scan_atomic(const SpirvInstruction &p_inst) {
	const uint32_t pointer = p_inst.operand(p_inst.op == spv::Op::OpAtomicStore ? 0 : 2);
	const uint64_t *member = member_pointers.getptr(pointer);
	if (member != nullptr) {
		atomic_members.insert(*member);
	} else if (module.op_of(pointer) == spv::Op::OpVariable) {
		atomic_variables.insert(pointer);
	} else {
		fail(describe(p_inst) + " is only supported on a variable or on one member of a struct.");
	}
	note_written(pointer);
}

bool WgslEmitter::is_atomic_pointer(uint32_t p_id) const {
	const uint64_t *member = member_pointers.getptr(p_id);
	return atomic_variables.has(p_id) || (member != nullptr && atomic_members.has(*member));
}

void WgslEmitter::scan_load(const SpirvInstruction &p_inst) {
	const WgslOrigin *element = element_pointers.getptr(p_inst.operand(2));
	if (element != nullptr) {
		origins[p_inst.operand(1)] = *element;
	} else if (is_resource_pointer(p_inst.operand(2))) {
		origins[p_inst.operand(1)] = resource_origin(p_inst.operand(2), 0);
	}
}

void WgslEmitter::scan_access_chain(const SpirvInstruction &p_inst) {
	pointer_roots[p_inst.operand(1)] = pointer_roots.has(p_inst.operand(2)) ? pointer_roots[p_inst.operand(2)] : p_inst.operand(2);
	if (is_resource_pointer(p_inst.operand(2)) && p_inst.count == 4) {
		element_pointers[p_inst.operand(1)] = resource_origin(p_inst.operand(2), p_inst.operand(3));
	}
	const uint32_t base_type = pointee(value_type(p_inst.operand(2)));
	if (p_inst.count == 4 && module.op_of(base_type) == spv::Op::OpTypeStruct && module.op_of(p_inst.operand(3)) == spv::Op::OpConstant) {
		member_pointers[p_inst.operand(1)] = member_key(base_type, module.defs[p_inst.operand(3)].operand(2));
	}
}

// A callee can store through any pointer it is given.
void WgslEmitter::scan_call(const SpirvInstruction &p_inst) {
	for (uint32_t i = 3; i < p_inst.count; i++) {
		if (module.op_of(value_type(p_inst.operand(i))) == spv::Op::OpTypePointer) {
			note_written(p_inst.operand(i));
		}
		if (is_resource_pointer(p_inst.operand(i)) || element_pointers.has(p_inst.operand(i))) {
			resource_calls.push_back(&p_inst);
		}
	}
}

// A sampler that a callee uses for comparison is one in the caller too, and so is the depth texture beside it.
bool WgslEmitter::propagate_call(const SpirvInstruction &p_call) {
	const SpirvFunction *callee = nullptr;
	for (const SpirvFunction &candidate : module.functions) {
		callee = candidate.id == p_call.operand(2) ? &candidate : callee;
	}
	bool changed = false;
	for (uint32_t i = 0; callee != nullptr && i < callee->params.size(); i++) {
		const uint32_t param = callee->params[i].operand(1);
		const WgslOrigin *element = element_pointers.getptr(p_call.operand(3 + i));
		const uint32_t argument = element != nullptr ? element->image : p_call.operand(3 + i);
		if (depth_textures.has(param) && !depth_textures.has(argument)) {
			depth_textures.insert(argument);
			changed = true;
		}
		if (comparison_samplers.has(param) && !comparison_samplers.has(argument)) {
			comparison_samplers.insert(argument);
			changed = true;
		}
	}
	return changed;
}

void WgslEmitter::propagate_resource_kinds() {
	bool changed = true;
	while (changed) {
		changed = false;
		for (const SpirvInstruction *call : resource_calls) {
			changed = propagate_call(*call) || changed;
		}
	}
}

WgslImageInfo WgslEmitter::image_info(uint32_t p_image_type) const {
	const SpirvInstruction &t = module.defs[p_image_type];
	WgslImageInfo info;
	info.sampled_type = t.operand(1);
	info.dim = spv::Dim(t.operand(2));
	info.depth = t.operand(3) == 1;
	info.arrayed = t.operand(4) != 0;
	info.multisampled = t.operand(5) != 0;
	info.sampled = t.operand(6);
	info.format = spv::ImageFormat(t.operand(7));
	if (info.dim == spv::Dim::SubpassData) {
		info.subpass = true;
		info.dim = spv::Dim::Dim2D;
		info.sampled = 1;
	}
	return info;
}

void WgslEmitter::declare_globals() {
	for (const uint32_t id : module.globals) {
		if (module.op_of(id) == spv::Op::OpVariable && !is_unused_resource(id)) {
			declare_global(id);
		}
	}
}

void WgslEmitter::declare_global(uint32_t p_id) {
	global_names[p_id] = ident("g", p_id);
	switch (spv::StorageClass(module.defs[p_id].operand(2))) {
		case spv::StorageClass::UniformConstant:
			declare_resource(p_id);
			break;
		case spv::StorageClass::Uniform:
		case spv::StorageClass::StorageBuffer:
		case spv::StorageClass::PushConstant:
			declare_block(p_id);
			break;
		case spv::StorageClass::Private:
		case spv::StorageClass::Workgroup:
		case spv::StorageClass::Input:
		case spv::StorageClass::Output:
			declare_plain(p_id);
			break;
		default:
			fail(String("A variable in the ") + spv::StorageClassToString(spv::StorageClass(module.defs[p_id].operand(2))) + " storage class is not supported.");
			break;
	}
}

// A resource at SPIR-V binding b takes WGSL binding 2b. The sampler half of a combined sampler takes 2b + 1.
// An element of an array of images takes the place that WGSL_ARRAY_BINDING_BASE describes.
String WgslEmitter::binding_attributes(uint32_t p_id, uint32_t p_half, int p_element) {
	if (!module.has_decoration(p_id, spv::Decoration::DescriptorSet) || !module.has_decoration(p_id, spv::Decoration::Binding)) {
		fail(module.name(p_id) + " has no descriptor set and binding.");
	}
	const uint32_t set = module.decoration_argument(p_id, spv::Decoration::DescriptorSet);
	const uint32_t binding = module.decoration_argument(p_id, spv::Decoration::Binding);
	const uint32_t slot = p_element < 0 ? binding * 2 + p_half : WGSL_ARRAY_BINDING_BASE + binding * WGSL_ARRAY_BINDING_STRIDE + uint32_t(p_element);
	return "@group(" + number(set) + ") @binding(" + number(slot) + ") ";
}

String WgslEmitter::storage_access(uint32_t p_var_id) {
	const bool no_write = module.has_decoration(p_var_id, spv::Decoration::NonWritable);
	const bool no_read = module.has_decoration(p_var_id, spv::Decoration::NonReadable);
	if (no_write) {
		return "read";
	}
	return no_read ? "write" : "read_write";
}

static const char *storage_format(spv::ImageFormat p_format) {
	switch (p_format) {
		case spv::ImageFormat::R8:
			return "r8unorm";
		case spv::ImageFormat::Rg8:
			return "rg8unorm";
		case spv::ImageFormat::R8ui:
			return "r8uint";
		case spv::ImageFormat::Rg8ui:
			return "rg8uint";
		case spv::ImageFormat::R16ui:
			return "r16uint";
		case spv::ImageFormat::Rg16i:
			return "rg16sint";
		case spv::ImageFormat::R16Snorm:
			return "r16snorm";
		case spv::ImageFormat::Rgb10A2:
			return "rgb10a2unorm";
		case spv::ImageFormat::R16f:
			return "r16float";
		case spv::ImageFormat::Rg16f:
			return "rg16float";
		case spv::ImageFormat::Rgba8:
			return "rgba8unorm";
		case spv::ImageFormat::Rgba8Snorm:
			return "rgba8snorm";
		case spv::ImageFormat::Rgba8ui:
			return "rgba8uint";
		case spv::ImageFormat::Rgba8i:
			return "rgba8sint";
		case spv::ImageFormat::Rgba16ui:
			return "rgba16uint";
		case spv::ImageFormat::Rgba16i:
			return "rgba16sint";
		case spv::ImageFormat::Rgba16f:
			return "rgba16float";
		case spv::ImageFormat::R32ui:
			return "r32uint";
		case spv::ImageFormat::R32i:
			return "r32sint";
		case spv::ImageFormat::R32f:
			return "r32float";
		case spv::ImageFormat::Rg32ui:
			return "rg32uint";
		case spv::ImageFormat::Rg32i:
			return "rg32sint";
		case spv::ImageFormat::Rg32f:
			return "rg32float";
		case spv::ImageFormat::Rgba32ui:
			return "rgba32uint";
		case spv::ImageFormat::Rgba32i:
			return "rgba32sint";
		case spv::ImageFormat::Rgba32f:
			return "rgba32float";
		default:
			return nullptr;
	}
}

static const char *dimension_suffix(spv::Dim p_dim, bool p_arrayed) {
	switch (p_dim) {
		case spv::Dim::Dim1D:
			return p_arrayed ? nullptr : "1d";
		case spv::Dim::Dim2D:
			return p_arrayed ? "2d_array" : "2d";
		case spv::Dim::Dim3D:
			return p_arrayed ? nullptr : "3d";
		case spv::Dim::Cube:
			return p_arrayed ? "cube_array" : "cube";
		default:
			return nullptr;
	}
}

String WgslEmitter::texture_type(uint32_t p_var_id, const WgslImageInfo &p_info) {
	const char *suffix = dimension_suffix(p_info.dim, p_info.arrayed);
	if (suffix == nullptr) {
		fail("An image of this dimension is not supported: " + module.name(p_var_id));
		return "texture_2d<f32>";
	}
	if (p_info.sampled == 2) {
		const char *format = storage_format(p_info.format);
		if (format == nullptr) {
			fail(String("A storage image of the format ") + spv::ImageFormatToString(p_info.format) + " is not supported: " + module.name(p_var_id));
			format = "rgba8unorm";
		}
		return String("texture_storage_") + suffix + "<" + format + ", " + storage_access(p_var_id) + ">";
	}
	if (is_depth_texture(p_var_id, p_info)) {
		return String("texture_depth_") + (p_info.multisampled ? "multisampled_" : "") + suffix;
	}
	return String("texture_") + (p_info.multisampled ? "multisampled_" : "") + suffix + "<" + scalar_name(p_info.sampled_type) + ">";
}

String WgslEmitter::resource_error(uint32_t p_id, spv::Op p_kind, bool p_arrayed) {
	if (p_kind != spv::Op::OpTypeSampledImage && p_kind != spv::Op::OpTypeImage && p_kind != spv::Op::OpTypeSampler) {
		return "A resource of this type is not supported: " + module.name(p_id);
	}
	// Each element of a combined array would need a sampler binding of its own, and the binding map has no room for one.
	if (p_arrayed && (p_kind != spv::Op::OpTypeImage || resource_count(p_id) > WGSL_ARRAY_BINDING_STRIDE)) {
		return "An array of samplers or combined image samplers, or of more than " + number(WGSL_ARRAY_BINDING_STRIDE) + " images, is not supported: " + module.name(p_id);
	}
	return String();
}

void WgslEmitter::declare_images(uint32_t p_id, const WgslImageInfo &p_info, bool p_arrayed) {
	if (p_info.subpass && !reads_subpass_input) {
		reads_subpass_input = true;
		globals += "var<private> subpass_position: vec4<f32>;\n";
	}
	const uint32_t count = resource_count(p_id);
	for (uint32_t i = 0; i < count; i++) {
		const String name = p_arrayed ? texture_name(p_id) + "_" + number(i) : texture_name(p_id);
		globals += binding_attributes(p_id, 0, p_arrayed ? int(i) : -1) + "var " + name + ": " + texture_type(p_id, p_info) + ";\n";
	}
}

void WgslEmitter::declare_resource(uint32_t p_id) {
	const uint32_t type = resource_type(p_id);
	const spv::Op kind = module.op_of(type);
	const bool arrayed = module.op_of(pointee(value_type(p_id))) == spv::Op::OpTypeArray;
	const bool combined = kind == spv::Op::OpTypeSampledImage;
	const String problem = resource_error(p_id, kind, arrayed);
	if (!problem.is_empty()) {
		fail(problem);
		return;
	}
	if (combined || kind == spv::Op::OpTypeImage) {
		declare_images(p_id, image_info(combined ? module.defs[type].operand(1) : type), arrayed);
	}
	if (combined || kind == spv::Op::OpTypeSampler) {
		globals += binding_attributes(p_id, combined ? 1 : 0) + "var " + sampler_name(p_id) + ": " + sampler_type(p_id) + ";\n";
	}
}

String WgslEmitter::resource_parameters(uint32_t p_id) {
	const uint32_t type = resource_type(p_id);
	const bool combined = module.op_of(type) == spv::Op::OpTypeSampledImage;
	String list;
	if (combined || module.op_of(type) == spv::Op::OpTypeImage) {
		append_argument(list, texture_name(p_id) + ": " + texture_type(p_id, image_info(combined ? module.defs[type].operand(1) : type)));
	}
	if (combined || module.op_of(type) == spv::Op::OpTypeSampler) {
		append_argument(list, sampler_name(p_id) + ": " + sampler_type(p_id));
	}
	return list;
}

String WgslEmitter::resource_arguments(uint32_t p_id) {
	if (!is_resource_pointer(p_id)) {
		fail("An image or sampler is passed to a function from somewhere that is not a variable or a parameter.");
		return "0";
	}
	const spv::Op kind = module.op_of(resource_type(p_id));
	String list;
	if (kind != spv::Op::OpTypeSampler) {
		append_argument(list, texture_name(p_id));
	}
	if (kind != spv::Op::OpTypeImage) {
		append_argument(list, sampler_name(p_id));
	}
	return list;
}

void WgslEmitter::declare_block(uint32_t p_id) {
	const spv::StorageClass storage = spv::StorageClass(module.defs[p_id].operand(2));
	const uint32_t block = pointee(value_type(p_id));
	if (module.op_of(block) != spv::Op::OpTypeStruct) {
		fail("A buffer that is not one block is not supported: " + module.name(p_id));
		return;
	}
	const bool storage_buffer = storage == spv::StorageClass::StorageBuffer || storage == spv::StorageClass::PushConstant || module.has_decoration(block, spv::Decoration::BufferBlock);
	uniform_layout = !storage_buffer;
	const String type = type_name(block);
	uniform_layout = false;
	String attributes;
	String space = "var<uniform>";
	if (storage == spv::StorageClass::PushConstant) {
		attributes = "@group(" + number(options.push_constant_group) + ") @binding(" + number(options.push_constant_binding) + ") ";
	} else {
		attributes = binding_attributes(p_id, 0);
	}
	if (storage_buffer) {
		space = String("var<storage, ") + (written_variables.has(p_id) ? "read_write" : "read") + ">";
	}
	globals += attributes + space + " " + global_names[p_id] + ": " + type + ";\n";
}

void WgslEmitter::declare_plain(uint32_t p_id) {
	const SpirvInstruction &var = module.defs[p_id];
	const spv::StorageClass storage = spv::StorageClass(var.operand(2));
	const bool workgroup = storage == spv::StorageClass::Workgroup;
	String initial;
	if (var.count > 3 && storage == spv::StorageClass::Private) {
		initial = " = " + const_expr(var.operand(3));
		check_module_initializer(initial, global_names[p_id]);
	} else if (var.count > 3 && workgroup) {
		fail("A workgroup variable cannot have an initializer in WGSL: " + module.name(p_id));
	}
	const String type = type_name(pointee(var.operand(0)));
	globals += String(workgroup ? "var<workgroup> " : "var<private> ") + global_names[p_id] + ": " + (atomic_variables.has(p_id) ? "atomic<" + type + ">" : type) + initial + ";\n";
}

// Struct members and entry point interface members are named the same way, so a place can be written down.
String WgslEmitter::builtin_attribute(spv::BuiltIn p_builtin, String &r_type) {
	r_type = "u32";
	switch (p_builtin) {
		case spv::BuiltIn::Position:
		case spv::BuiltIn::FragCoord:
			r_type = "vec4<f32>";
			return "position";
		case spv::BuiltIn::FrontFacing:
			r_type = "bool";
			return "front_facing";
		case spv::BuiltIn::VertexIndex:
			return "vertex_index";
		case spv::BuiltIn::InstanceIndex:
			return "instance_index";
		case spv::BuiltIn::GlobalInvocationId:
			r_type = "vec3<u32>";
			return "global_invocation_id";
		case spv::BuiltIn::LocalInvocationId:
			r_type = "vec3<u32>";
			return "local_invocation_id";
		case spv::BuiltIn::WorkgroupId:
			r_type = "vec3<u32>";
			return "workgroup_id";
		case spv::BuiltIn::NumWorkgroups:
			r_type = "vec3<u32>";
			return "num_workgroups";
		case spv::BuiltIn::LocalInvocationIndex:
			return "local_invocation_index";
		case spv::BuiltIn::SampleId:
			return "sample_index";
		case spv::BuiltIn::FragDepth:
			r_type = "f32";
			return "frag_depth";
		default:
			fail(String("The built-in ") + spv::BuiltInToString(p_builtin) + " is not supported.");
			return "position";
	}
}

void WgslEmitter::add_io_entry(uint32_t p_owner, int p_member, uint32_t p_type, const String &p_place, LocalVector<WgslIoEntry> &r_entries) {
	WgslIoEntry entry;
	entry.place = p_place;
	entry.type = p_type;
	if (module.has_decoration(p_owner, spv::Decoration::BuiltIn, p_member)) {
		entry.builtin = spv::BuiltIn(module.decoration_argument(p_owner, spv::Decoration::BuiltIn, p_member));
		// WGSL has no point size. A clip or cull distance that a shader writes fails in the access chain.
		if (entry.builtin == spv::BuiltIn::PointSize || entry.builtin == spv::BuiltIn::ClipDistance || entry.builtin == spv::BuiltIn::CullDistance) {
			return;
		}
		entry.is_builtin = true;
		r_entries.push_back(entry);
		return;
	}
	if (!module.has_decoration(p_owner, spv::Decoration::Location, p_member)) {
		fail("An interface variable has no location or built-in: " + p_place);
		return;
	}
	if (module.has_decoration(p_owner, spv::Decoration::Component, p_member) || module.has_decoration(p_owner, spv::Decoration::Index, p_member)) {
		fail("A component or dual source index on an interface variable is not supported: " + p_place);
	}
	const spv::Op shape = module.op_of(p_type);
	const spv::Op kind = module.op_of(component_type(p_type));
	const bool plain = shape == spv::Op::OpTypeVector || shape == spv::Op::OpTypeInt || shape == spv::Op::OpTypeFloat;
	if (!plain || (kind != spv::Op::OpTypeInt && kind != spv::Op::OpTypeFloat)) {
		fail("An interface variable that is a matrix, array, struct or bool is not supported: " + p_place);
	}
	entry.location = module.decoration_argument(p_owner, spv::Decoration::Location, p_member);
	const bool flat = module.has_decoration(p_owner, spv::Decoration::Flat, p_member);
	const bool linear = module.has_decoration(p_owner, spv::Decoration::NoPerspective, p_member);
	String sampling;
	if (module.has_decoration(p_owner, spv::Decoration::Centroid, p_member)) {
		sampling = ", centroid";
	} else if (module.has_decoration(p_owner, spv::Decoration::Sample, p_member)) {
		sampling = ", sample";
	}
	if (flat) {
		entry.interpolation = "@interpolate(flat) ";
	} else if (linear || !sampling.is_empty()) {
		entry.interpolation = String("@interpolate(") + (linear ? "linear" : "perspective") + sampling + ") ";
	}
	r_entries.push_back(entry);
}

// WGSL stage interfaces take no arrays, so each element becomes a member on the next location.
void WgslEmitter::add_io_array(uint32_t p_id, uint32_t p_array_type, LocalVector<WgslIoEntry> &r_entries) {
	const uint32_t count = array_length(module.defs[p_array_type].operand(2));
	for (uint32_t i = 0; i < count; i++) {
		const uint32_t before = r_entries.size();
		add_io_entry(p_id, -1, module.defs[p_array_type].operand(1), global_names[p_id] + "[" + number(i) + "]", r_entries);
		for (uint32_t e = before; e < r_entries.size(); e++) {
			r_entries[e].location += i;
		}
	}
}

void WgslEmitter::collect_io(const SpirvEntryPoint &p_entry, spv::StorageClass p_class, LocalVector<WgslIoEntry> &r_entries) {
	for (const uint32_t id : p_entry.interface) {
		if (module.op_of(id) != spv::Op::OpVariable || spv::StorageClass(module.defs[id].operand(2)) != p_class) {
			continue;
		}
		const uint32_t type = pointee(value_type(id));
		if (module.op_of(type) == spv::Op::OpTypeArray) {
			add_io_array(id, type, r_entries);
			continue;
		}
		if (module.op_of(type) != spv::Op::OpTypeStruct) {
			add_io_entry(id, -1, type, global_names[id], r_entries);
			continue;
		}
		for (uint32_t i = 0; i + 1 < module.defs[type].count; i++) {
			add_io_entry(type, int(i), module.defs[type].operand(1 + i), global_names[id] + "." + member_name(type, i), r_entries);
		}
	}
}

String WgslEmitter::io_member(const WgslIoEntry &p_entry, const String &p_name, bool p_vertex_output, bool p_fragment_input) {
	if (p_entry.is_builtin) {
		String type;
		const String attribute = builtin_attribute(p_entry.builtin, type);
		return "\t@builtin(" + attribute + ") " + p_name + ": " + type + ",\n";
	}
	const String interpolation = (p_vertex_output || p_fragment_input) ? p_entry.interpolation : String();
	return "\t@location(" + number(p_entry.location) + ") " + interpolation + p_name + ": " + type_name(p_entry.type) + ",\n";
}

// The constituents of a WorkgroupSize constant win over the LocalSize mode, because they can be specialization constants.
String WgslEmitter::workgroup_size(const SpirvEntryPoint &p_entry) {
	uint32_t ids[3] = { p_entry.local_size_ids[0], p_entry.local_size_ids[1], p_entry.local_size_ids[2] };
	for (const uint32_t id : module.globals) {
		if ((module.op_of(id) == spv::Op::OpSpecConstantComposite || module.op_of(id) == spv::Op::OpConstantComposite) && module.has_decoration(id, spv::Decoration::BuiltIn) && spv::BuiltIn(module.decoration_argument(id, spv::Decoration::BuiltIn)) == spv::BuiltIn::WorkgroupSize) {
			for (uint32_t i = 0; i < 3; i++) {
				ids[i] = module.defs[id].operand(2 + i);
			}
		}
	}
	String sizes;
	for (uint32_t i = 0; i < 3; i++) {
		String size = number(p_entry.local_size[i]);
		if (ids[i] != 0) {
			size = module.op_of(ids[i]) == spv::Op::OpConstant ? number(module.defs[ids[i]].operand(2)) : value(ids[i]);
		}
		sizes += String(i > 0 ? ", " : "") + size;
	}
	return "@workgroup_size(" + sizes + ")";
}

static bool writes_position(const LocalVector<WgslIoEntry> &p_outputs) {
	for (const WgslIoEntry &entry : p_outputs) {
		if (entry.is_builtin && entry.builtin == spv::BuiltIn::Position) {
			return true;
		}
	}
	return false;
}

// Declares the input struct and appends the statements that copy it into the globals the shader reads.
String WgslEmitter::entry_inputs(const String &p_prefix, const LocalVector<WgslIoEntry> &p_inputs, bool p_fragment, String &r_copies) {
	if (p_inputs.is_empty()) {
		return String();
	}
	String text = "struct " + p_prefix + "In {\n";
	for (uint32_t i = 0; i < p_inputs.size(); i++) {
		const String member = "i" + number(i);
		text += io_member(p_inputs[i], member, false, p_fragment);
		String canonical = type_name(p_inputs[i].type);
		if (p_inputs[i].is_builtin) {
			(void)builtin_attribute(p_inputs[i].builtin, canonical);
		}
		const String read = "in." + member;
		r_copies += "\t" + p_inputs[i].place + " = " + (canonical == type_name(p_inputs[i].type) ? read : type_name(p_inputs[i].type) + "(" + read + ")") + ";\n";
	}
	return text + "};\n\n";
}

// Declares the output struct and appends the statements that fill it from the globals the shader wrote.
String WgslEmitter::entry_outputs(const String &p_prefix, const LocalVector<WgslIoEntry> &p_outputs, bool p_vertex, String &r_writes) {
	if (p_outputs.is_empty()) {
		return String();
	}
	String text = "struct " + p_prefix + "Out {\n";
	r_writes += "\tvar out: " + p_prefix + "Out;\n";
	for (uint32_t i = 0; i < p_outputs.size(); i++) {
		text += io_member(p_outputs[i], "o" + number(i), p_vertex, false);
		String canonical = type_name(p_outputs[i].type);
		if (p_outputs[i].is_builtin) {
			(void)builtin_attribute(p_outputs[i].builtin, canonical);
		}
		String write = p_outputs[i].place;
		if (canonical != type_name(p_outputs[i].type)) {
			write = canonical + "(" + write + ")";
		}
		if (p_vertex && p_outputs[i].is_builtin && p_outputs[i].builtin == spv::BuiltIn::Position && options.flip_vertex_y) {
			write = "vec4<f32>(" + p_outputs[i].place + ".x, -" + p_outputs[i].place + ".y, " + p_outputs[i].place + ".z, " + p_outputs[i].place + ".w)";
		}
		r_writes += "\tout.o" + number(i) + " = " + write + ";\n";
	}
	r_writes += "\treturn out;\n";
	return text + "};\n\n";
}

// The vector type of four floats that a subpass read returns.
uint32_t WgslEmitter::float4_type() {
	for (const uint32_t id : module.globals) {
		if (module.op_of(id) != spv::Op::OpTypeVector || module.defs[id].operand(2) != 4) {
			continue;
		}
		const SpirvInstruction &component = module.defs[module.defs[id].operand(1)];
		if (component.op == spv::Op::OpTypeFloat && component.operand(1) == 32) {
			return id;
		}
	}
	fail("A subpass input needs a vector of four floats.");
	return 0;
}

// WGSL has no subpass input, so a fragment stage reads the texel under its own position. The reads use a private copy of that position.
// The copy statement comes back when the shader already takes the position. A second position input is not allowed.
String WgslEmitter::add_subpass_position(LocalVector<WgslIoEntry> &r_inputs) {
	for (const WgslIoEntry &input : r_inputs) {
		if (input.is_builtin && input.builtin == spv::BuiltIn::FragCoord) {
			return "\tsubpass_position = " + input.place + ";\n";
		}
	}
	WgslIoEntry entry;
	entry.place = "subpass_position";
	entry.type = float4_type();
	entry.is_builtin = true;
	entry.builtin = spv::BuiltIn::FragCoord;
	r_inputs.push_back(entry);
	return String();
}

void WgslEmitter::emit_entry_point(uint32_t p_index) {
	const SpirvEntryPoint &entry = module.entry_points[p_index];
	const bool vertex = entry.model == spv::ExecutionModel::Vertex;
	const bool fragment = entry.model == spv::ExecutionModel::Fragment;
	if (!vertex && !fragment && entry.model != spv::ExecutionModel::GLCompute) {
		fail(String("The execution model ") + spv::ExecutionModelToString(entry.model) + " is not supported.");
		return;
	}
	LocalVector<WgslIoEntry> inputs;
	LocalVector<WgslIoEntry> outputs;
	collect_io(entry, spv::StorageClass::Input, inputs);
	collect_io(entry, spv::StorageClass::Output, outputs);
	const String subpass_copy = fragment && reads_subpass_input ? add_subpass_position(inputs) : String();
	if (vertex && !writes_position(outputs)) {
		fail("The vertex stage never writes a position.");
		return;
	}
	for (int i = 0; i < entry.name.length(); i++) {
		if (!is_ascii_alphanumeric_char(entry.name[i]) && entry.name[i] != '_') {
			fail("The entry point name is not a WGSL identifier: " + entry.name);
		}
	}
	const String prefix = "Ep" + number(p_index);
	String copies;
	String writes;
	String text = entry_inputs(prefix, inputs, fragment, copies) + entry_outputs(prefix, outputs, vertex, writes);
	copies += subpass_copy;
	const String stage = vertex ? "@vertex" : (fragment ? "@fragment" : "@compute " + workgroup_size(entry));
	const String parameter = inputs.is_empty() ? String() : "in: " + prefix + "In";
	const String result = outputs.is_empty() ? String() : " -> " + prefix + "Out";
	entries += text + stage + " fn " + entry.name + "(" + parameter + ")" + result + " {\n" + copies + "\t" + ident("f", entry.function) + "();\n" + writes + "}\n\n";
}
