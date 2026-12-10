/**************************************************************************/
/*  wgsl_globals.cpp                                                      */

#include "wgsl_emitter.h"

#include "core/string/char_utils.h"

void WgslEmitter::note_written(uint32_t in_pointer) {
	written_variables.insert(pointer_roots.has(in_pointer) ? pointer_roots[in_pointer] : in_pointer);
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
bool needs_derivatives(spv::Op in_op) {
	switch (in_op) {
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

uint32_t WgslEmitter::resource_type(uint32_t in_var_arg) const {
	const uint32_t type = pointee(value_type(in_var_arg));
	return module.op_of(type) == spv::Op::OpTypeArray ? module.defs[type].operand(1) : type;
}

uint32_t WgslEmitter::resource_count(uint32_t in_var_arg) {
	const uint32_t type = pointee(value_type(in_var_arg));
	return module.op_of(type) == spv::Op::OpTypeArray ? array_length(module.defs[type].operand(2)) : 1;
}

// A variable or a parameter that holds an image or a sampler. WGSL has no pointer to one, so it passes by value.
bool WgslEmitter::is_resource_pointer(uint32_t in_id_arg) const {
	const spv::Op op = module.op_of(in_id_arg);
	if (op != spv::Op::OpVariable && op != spv::Op::OpFunctionParameter) {
		return false;
	}
	const SpirvInstruction &type = module.defs[value_type(in_id_arg)];
	return type.op == spv::Op::OpTypePointer && spv::StorageClass(type.operand(1)) == spv::StorageClass::UniformConstant;
}

WgslOrigin WgslEmitter::resource_origin(uint32_t in_var_arg, uint32_t in_index) const {
	const spv::Op kind = module.op_of(resource_type(in_var_arg));
	WgslOrigin origin;
	origin.image = kind == spv::Op::OpTypeSampler ? 0 : in_var_arg;
	origin.sampler = kind == spv::Op::OpTypeImage ? 0 : in_var_arg;
	origin.index = in_index;
	return origin;
}

// A literal that equals a variable id marks it used too. That keeps a declaration it could have left out, which is safe.
void WgslEmitter::note_used_variables(const SpirvInstruction &in_inst) {
	for (uint32_t i = 0; i < in_inst.count; i++) {
		if (module.op_of(in_inst.operand(i)) == spv::Op::OpVariable) {
			used_variables.insert(in_inst.operand(i));
		}
	}
}

// WGSL counts every declaration against the limits of a stage. A sampler that one stage compares with and another
// never touches would also be two types for one binding. So a stage declares only the resources it names.
bool WgslEmitter::is_unused_resource(uint32_t in_id_arg) const {
	switch (spv::StorageClass(module.defs[in_id_arg].operand(2))) {
		case spv::StorageClass::UniformConstant:
		case spv::StorageClass::Uniform:
		case spv::StorageClass::StorageBuffer:
		case spv::StorageClass::PushConstant:
			return !used_variables.has(in_id_arg);
		default:
			return false;
	}
}

// Finds which variable an image or sampler value was loaded from. WGSL needs to know the use
// up front, because a sampler used for comparison is a different type.
void WgslEmitter::scan_instruction(const SpirvInstruction &in_inst) {
	uses_derivatives = uses_derivatives || needs_derivatives(in_inst.op);
	WgslOrigin origin;
	switch (in_inst.op) {
		case spv::Op::OpLoad:
			scan_load(in_inst);
			return;
		case spv::Op::OpSampledImage:
			origin.image = origins[in_inst.operand(2)].image;
			origin.index = origins[in_inst.operand(2)].index;
			origin.sampler = origins[in_inst.operand(3)].sampler;
			origins[in_inst.operand(1)] = origin;
			return;
		case spv::Op::OpImage:
			origin.image = origins[in_inst.operand(2)].image;
			origin.index = origins[in_inst.operand(2)].index;
			origins[in_inst.operand(1)] = origin;
			return;
		case spv::Op::OpImageSampleDrefImplicitLod:
		case spv::Op::OpImageSampleDrefExplicitLod:
		case spv::Op::OpImageSampleProjDrefImplicitLod:
		case spv::Op::OpImageSampleProjDrefExplicitLod:
		case spv::Op::OpImageDrefGather:
			origin = origins[in_inst.operand(2)];
			depth_textures.insert(origin.image);
			comparison_samplers.insert(origin.sampler);
			return;
		case spv::Op::OpAccessChain:
		case spv::Op::OpInBoundsAccessChain:
			scan_access_chain(in_inst);
			return;
		case spv::Op::OpStore:
		case spv::Op::OpCopyMemory:
			note_written(in_inst.operand(0));
			return;
		case spv::Op::OpFunctionCall:
			scan_call(in_inst);
			return;
		default:
			if (atomic_function(in_inst.op) != nullptr) {
				scan_atomic(in_inst);
			}
			return;
	}
}

// Only a variable, or one member of a struct, can be atomic in this translator. The rest is an error.
void WgslEmitter::scan_atomic(const SpirvInstruction &in_inst) {
	const uint32_t pointer = in_inst.operand(in_inst.op == spv::Op::OpAtomicStore ? 0 : 2);
	const uint64_t *member = member_pointers.getptr(pointer);
	if (member != nullptr) {
		atomic_members.insert(*member);
	} else if (module.op_of(pointer) == spv::Op::OpVariable) {
		atomic_variables.insert(pointer);
	} else {
		fail(describe(in_inst) + " is only supported on a variable or on one member of a struct.");
	}
	note_written(pointer);
}

bool WgslEmitter::is_atomic_pointer(uint32_t in_id_arg) const {
	const uint64_t *member = member_pointers.getptr(in_id_arg);
	return atomic_variables.has(in_id_arg) || (member != nullptr && atomic_members.has(*member));
}

void WgslEmitter::scan_load(const SpirvInstruction &in_inst) {
	const WgslOrigin *element = element_pointers.getptr(in_inst.operand(2));
	if (element != nullptr) {
		origins[in_inst.operand(1)] = *element;
	} else if (is_resource_pointer(in_inst.operand(2))) {
		origins[in_inst.operand(1)] = resource_origin(in_inst.operand(2), 0);
	}
}

void WgslEmitter::scan_access_chain(const SpirvInstruction &in_inst) {
	pointer_roots[in_inst.operand(1)] = pointer_roots.has(in_inst.operand(2)) ? pointer_roots[in_inst.operand(2)] : in_inst.operand(2);
	if (is_resource_pointer(in_inst.operand(2)) && in_inst.count == 4) {
		element_pointers[in_inst.operand(1)] = resource_origin(in_inst.operand(2), in_inst.operand(3));
	}
	const uint32_t base_type = pointee(value_type(in_inst.operand(2)));
	if (in_inst.count == 4 && module.op_of(base_type) == spv::Op::OpTypeStruct && module.op_of(in_inst.operand(3)) == spv::Op::OpConstant) {
		member_pointers[in_inst.operand(1)] = member_key(base_type, module.defs[in_inst.operand(3)].operand(2));
	}
}

// A callee can store through any pointer it is given.
void WgslEmitter::scan_call(const SpirvInstruction &in_inst) {
	for (uint32_t i = 3; i < in_inst.count; i++) {
		if (module.op_of(value_type(in_inst.operand(i))) == spv::Op::OpTypePointer) {
			note_written(in_inst.operand(i));
		}
		if (is_resource_pointer(in_inst.operand(i)) || element_pointers.has(in_inst.operand(i))) {
			resource_calls.push_back(&in_inst);
		}
	}
}

// A sampler that a callee uses for comparison is one in the caller too, and so is the depth texture beside it.
bool WgslEmitter::propagate_call(const SpirvInstruction &in_call) {
	const SpirvFunction *callee = nullptr;
	for (const SpirvFunction &candidate : module.functions) {
		callee = candidate.id == in_call.operand(2) ? &candidate : callee;
	}
	bool changed = false;
	for (uint32_t i = 0; callee != nullptr && i < callee->params.size(); i++) {
		const uint32_t param = callee->params[i].operand(1);
		const WgslOrigin *element = element_pointers.getptr(in_call.operand(3 + i));
		const uint32_t argument = element != nullptr ? element->image : in_call.operand(3 + i);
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

WgslImageInfo WgslEmitter::image_info(uint32_t in_image_type) const {
	const SpirvInstruction &t = module.defs[in_image_type];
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

void WgslEmitter::declare_global(uint32_t in_id_arg) {
	global_names[in_id_arg] = ident("g", in_id_arg);
	switch (spv::StorageClass(module.defs[in_id_arg].operand(2))) {
		case spv::StorageClass::UniformConstant:
			declare_resource(in_id_arg);
			break;
		case spv::StorageClass::Uniform:
		case spv::StorageClass::StorageBuffer:
		case spv::StorageClass::PushConstant:
			declare_block(in_id_arg);
			break;
		case spv::StorageClass::Private:
		case spv::StorageClass::Workgroup:
		case spv::StorageClass::Input:
		case spv::StorageClass::Output:
			declare_plain(in_id_arg);
			break;
		default:
			fail(String("A variable in the ") + spv::StorageClassToString(spv::StorageClass(module.defs[in_id_arg].operand(2))) + " storage class is not supported.");
			break;
	}
}

// A resource at SPIR-V binding b takes WGSL binding 2b. The sampler half of a combined sampler takes 2b + 1.
// An element of an array of images takes the place that WGSL_ARRAY_BINDING_BASE describes.
String WgslEmitter::binding_attributes(uint32_t in_id_arg, uint32_t in_half, int in_element) {
	if (!module.has_decoration(in_id_arg, spv::Decoration::DescriptorSet) || !module.has_decoration(in_id_arg, spv::Decoration::Binding)) {
		fail(module.name(in_id_arg) + " has no descriptor set and binding.");
	}
	const uint32_t set = module.decoration_argument(in_id_arg, spv::Decoration::DescriptorSet);
	const uint32_t binding = module.decoration_argument(in_id_arg, spv::Decoration::Binding);
	const uint32_t slot = in_element < 0 ? binding * 2 + in_half : WGSL_ARRAY_BINDING_BASE + binding * WGSL_ARRAY_BINDING_STRIDE + uint32_t(in_element);
	return "@group(" + number(set) + ") @binding(" + number(slot) + ") ";
}

String WgslEmitter::storage_access(uint32_t in_var_id) {
	const bool no_write = module.has_decoration(in_var_id, spv::Decoration::NonWritable);
	const bool no_read = module.has_decoration(in_var_id, spv::Decoration::NonReadable);
	if (no_write) {
		return "read";
	}
	return no_read ? "write" : "read_write";
}

static const char *storage_format(spv::ImageFormat in_format_arg) {
	switch (in_format_arg) {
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

static const char *dimension_suffix(spv::Dim in_dim, bool in_arrayed) {
	switch (in_dim) {
		case spv::Dim::Dim1D:
			return in_arrayed ? nullptr : "1d";
		case spv::Dim::Dim2D:
			return in_arrayed ? "2d_array" : "2d";
		case spv::Dim::Dim3D:
			return in_arrayed ? nullptr : "3d";
		case spv::Dim::Cube:
			return in_arrayed ? "cube_array" : "cube";
		default:
			return nullptr;
	}
}

String WgslEmitter::texture_type(uint32_t in_var_id, const WgslImageInfo &in_info) {
	const char *suffix = dimension_suffix(in_info.dim, in_info.arrayed);
	if (suffix == nullptr) {
		fail("An image of this dimension is not supported: " + module.name(in_var_id));
		return "texture_2d<f32>";
	}
	if (in_info.sampled == 2) {
		const char *format = storage_format(in_info.format);
		if (format == nullptr) {
			fail(String("A storage image of the format ") + spv::ImageFormatToString(in_info.format) + " is not supported: " + module.name(in_var_id));
			format = "rgba8unorm";
		}
		return String("texture_storage_") + suffix + "<" + format + ", " + storage_access(in_var_id) + ">";
	}
	if (is_depth_texture(in_var_id, in_info)) {
		return String("texture_depth_") + (in_info.multisampled ? "multisampled_" : "") + suffix;
	}
	return String("texture_") + (in_info.multisampled ? "multisampled_" : "") + suffix + "<" + scalar_name(in_info.sampled_type) + ">";
}

String WgslEmitter::resource_error(uint32_t in_id_arg, spv::Op in_kind, bool in_arrayed) {
	if (in_kind != spv::Op::OpTypeSampledImage && in_kind != spv::Op::OpTypeImage && in_kind != spv::Op::OpTypeSampler) {
		return "A resource of this type is not supported: " + module.name(in_id_arg);
	}
	// Each element of a combined array would need a sampler binding of its own, and the binding map has no room for one.
	if (in_arrayed && (in_kind != spv::Op::OpTypeImage || resource_count(in_id_arg) > WGSL_ARRAY_BINDING_STRIDE)) {
		return "An array of samplers or combined image samplers, or of more than " + number(WGSL_ARRAY_BINDING_STRIDE) + " images, is not supported: " + module.name(in_id_arg);
	}
	return String();
}

void WgslEmitter::declare_images(uint32_t in_id_arg, const WgslImageInfo &in_info, bool in_arrayed) {
	if (in_info.subpass && !reads_subpass_input) {
		reads_subpass_input = true;
		globals += "var<private> subpass_position: vec4<f32>;\n";
	}
	const uint32_t count = resource_count(in_id_arg);
	for (uint32_t i = 0; i < count; i++) {
		const String name = in_arrayed ? texture_name(in_id_arg) + "_" + number(i) : texture_name(in_id_arg);
		globals += binding_attributes(in_id_arg, 0, in_arrayed ? int(i) : -1) + "var " + name + ": " + texture_type(in_id_arg, in_info) + ";\n";
	}
}

void WgslEmitter::declare_resource(uint32_t in_id_arg) {
	const uint32_t type = resource_type(in_id_arg);
	const spv::Op kind = module.op_of(type);
	const bool arrayed = module.op_of(pointee(value_type(in_id_arg))) == spv::Op::OpTypeArray;
	const bool combined = kind == spv::Op::OpTypeSampledImage;
	const String problem = resource_error(in_id_arg, kind, arrayed);
	if (!problem.is_empty()) {
		fail(problem);
		return;
	}
	if (combined || kind == spv::Op::OpTypeImage) {
		declare_images(in_id_arg, image_info(combined ? module.defs[type].operand(1) : type), arrayed);
	}
	if (combined || kind == spv::Op::OpTypeSampler) {
		globals += binding_attributes(in_id_arg, combined ? 1 : 0) + "var " + sampler_name(in_id_arg) + ": " + sampler_type(in_id_arg) + ";\n";
	}
}

String WgslEmitter::resource_parameters(uint32_t in_id_arg) {
	const uint32_t type = resource_type(in_id_arg);
	const bool combined = module.op_of(type) == spv::Op::OpTypeSampledImage;
	String list;
	if (combined || module.op_of(type) == spv::Op::OpTypeImage) {
		append_argument(list, texture_name(in_id_arg) + ": " + texture_type(in_id_arg, image_info(combined ? module.defs[type].operand(1) : type)));
	}
	if (combined || module.op_of(type) == spv::Op::OpTypeSampler) {
		append_argument(list, sampler_name(in_id_arg) + ": " + sampler_type(in_id_arg));
	}
	return list;
}

String WgslEmitter::resource_arguments(uint32_t in_id_arg) {
	if (!is_resource_pointer(in_id_arg)) {
		fail("An image or sampler is passed to a function from somewhere that is not a variable or a parameter.");
		return "0";
	}
	const spv::Op kind = module.op_of(resource_type(in_id_arg));
	String list;
	if (kind != spv::Op::OpTypeSampler) {
		append_argument(list, texture_name(in_id_arg));
	}
	if (kind != spv::Op::OpTypeImage) {
		append_argument(list, sampler_name(in_id_arg));
	}
	return list;
}

void WgslEmitter::declare_block(uint32_t in_id_arg) {
	const spv::StorageClass storage = spv::StorageClass(module.defs[in_id_arg].operand(2));
	const uint32_t block = pointee(value_type(in_id_arg));
	if (module.op_of(block) != spv::Op::OpTypeStruct) {
		fail("A buffer that is not one block is not supported: " + module.name(in_id_arg));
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
		attributes = binding_attributes(in_id_arg, 0);
	}
	if (storage_buffer) {
		space = String("var<storage, ") + (written_variables.has(in_id_arg) ? "read_write" : "read") + ">";
	}
	globals += attributes + space + " " + global_names[in_id_arg] + ": " + type + ";\n";
}

void WgslEmitter::declare_plain(uint32_t in_id_arg) {
	const SpirvInstruction &var = module.defs[in_id_arg];
	const spv::StorageClass storage = spv::StorageClass(var.operand(2));
	const bool workgroup = storage == spv::StorageClass::Workgroup;
	String initial;
	if (var.count > 3 && storage == spv::StorageClass::Private) {
		initial = " = " + const_expr(var.operand(3));
		check_module_initializer(initial, global_names[in_id_arg]);
	} else if (var.count > 3 && workgroup) {
		fail("A workgroup variable cannot have an initializer in WGSL: " + module.name(in_id_arg));
	}
	const String type = type_name(pointee(var.operand(0)));
	globals += String(workgroup ? "var<workgroup> " : "var<private> ") + global_names[in_id_arg] + ": " + (atomic_variables.has(in_id_arg) ? "atomic<" + type + ">" : type) + initial + ";\n";
}

// Struct members and entry point interface members are named the same way, so a place can be written down.
String WgslEmitter::builtin_attribute(spv::BuiltIn in_builtin, String &out_type_arg) {
	out_type_arg = "u32";
	switch (in_builtin) {
		case spv::BuiltIn::Position:
		case spv::BuiltIn::FragCoord:
			out_type_arg = "vec4<f32>";
			return "position";
		case spv::BuiltIn::FrontFacing:
			out_type_arg = "bool";
			return "front_facing";
		case spv::BuiltIn::VertexIndex:
			return "vertex_index";
		case spv::BuiltIn::InstanceIndex:
			return "instance_index";
		case spv::BuiltIn::GlobalInvocationId:
			out_type_arg = "vec3<u32>";
			return "global_invocation_id";
		case spv::BuiltIn::LocalInvocationId:
			out_type_arg = "vec3<u32>";
			return "local_invocation_id";
		case spv::BuiltIn::WorkgroupId:
			out_type_arg = "vec3<u32>";
			return "workgroup_id";
		case spv::BuiltIn::NumWorkgroups:
			out_type_arg = "vec3<u32>";
			return "num_workgroups";
		case spv::BuiltIn::LocalInvocationIndex:
			return "local_invocation_index";
		case spv::BuiltIn::SampleId:
			return "sample_index";
		case spv::BuiltIn::FragDepth:
			out_type_arg = "f32";
			return "frag_depth";
		default:
			fail(String("The built-in ") + spv::BuiltInToString(in_builtin) + " is not supported.");
			return "position";
	}
}

void WgslEmitter::add_io_entry(uint32_t in_owner, int in_member, uint32_t in_type_arg, const String &in_place_arg, LocalVector<WgslIoEntry> &out_entries) {
	WgslIoEntry entry;
	entry.place = in_place_arg;
	entry.type = in_type_arg;
	if (module.has_decoration(in_owner, spv::Decoration::BuiltIn, in_member)) {
		entry.builtin = spv::BuiltIn(module.decoration_argument(in_owner, spv::Decoration::BuiltIn, in_member));
		// WGSL has no point size. A clip or cull distance that a shader writes fails in the access chain.
		if (entry.builtin == spv::BuiltIn::PointSize || entry.builtin == spv::BuiltIn::ClipDistance || entry.builtin == spv::BuiltIn::CullDistance) {
			return;
		}
		entry.is_builtin = true;
		out_entries.push_back(entry);
		return;
	}
	if (!module.has_decoration(in_owner, spv::Decoration::Location, in_member)) {
		fail("An interface variable has no location or built-in: " + in_place_arg);
		return;
	}
	if (module.has_decoration(in_owner, spv::Decoration::Component, in_member) || module.has_decoration(in_owner, spv::Decoration::Index, in_member)) {
		fail("A component or dual source index on an interface variable is not supported: " + in_place_arg);
	}
	const spv::Op shape = module.op_of(in_type_arg);
	const spv::Op kind = module.op_of(component_type(in_type_arg));
	const bool plain = shape == spv::Op::OpTypeVector || shape == spv::Op::OpTypeInt || shape == spv::Op::OpTypeFloat;
	if (!plain || (kind != spv::Op::OpTypeInt && kind != spv::Op::OpTypeFloat)) {
		fail("An interface variable that is a matrix, array, struct or bool is not supported: " + in_place_arg);
	}
	entry.location = module.decoration_argument(in_owner, spv::Decoration::Location, in_member);
	const bool flat = module.has_decoration(in_owner, spv::Decoration::Flat, in_member);
	const bool linear = module.has_decoration(in_owner, spv::Decoration::NoPerspective, in_member);
	String sampling;
	if (module.has_decoration(in_owner, spv::Decoration::Centroid, in_member)) {
		sampling = ", centroid";
	} else if (module.has_decoration(in_owner, spv::Decoration::Sample, in_member)) {
		sampling = ", sample";
	}
	if (flat) {
		entry.interpolation = "@interpolate(flat) ";
	} else if (linear || !sampling.is_empty()) {
		entry.interpolation = String("@interpolate(") + (linear ? "linear" : "perspective") + sampling + ") ";
	}
	out_entries.push_back(entry);
}

// WGSL stage interfaces take no arrays, so each element becomes a member on the next location.
void WgslEmitter::add_io_array(uint32_t in_id_arg, uint32_t in_array_type, LocalVector<WgslIoEntry> &out_entries) {
	const uint32_t count = array_length(module.defs[in_array_type].operand(2));
	for (uint32_t i = 0; i < count; i++) {
		const uint32_t before = out_entries.size();
		add_io_entry(in_id_arg, -1, module.defs[in_array_type].operand(1), global_names[in_id_arg] + "[" + number(i) + "]", out_entries);
		for (uint32_t e = before; e < out_entries.size(); e++) {
			out_entries[e].location += i;
		}
	}
}

void WgslEmitter::collect_io(const SpirvEntryPoint &in_entry, spv::StorageClass in_class, LocalVector<WgslIoEntry> &out_entries) {
	for (const uint32_t id : in_entry.interface) {
		if (module.op_of(id) != spv::Op::OpVariable || spv::StorageClass(module.defs[id].operand(2)) != in_class) {
			continue;
		}
		const uint32_t type = pointee(value_type(id));
		if (module.op_of(type) == spv::Op::OpTypeArray) {
			add_io_array(id, type, out_entries);
			continue;
		}
		if (module.op_of(type) != spv::Op::OpTypeStruct) {
			add_io_entry(id, -1, type, global_names[id], out_entries);
			continue;
		}
		for (uint32_t i = 0; i + 1 < module.defs[type].count; i++) {
			add_io_entry(type, int(i), module.defs[type].operand(1 + i), global_names[id] + "." + member_name(type, i), out_entries);
		}
	}
}

String WgslEmitter::io_member(const WgslIoEntry &in_entry, const String &in_name_arg, bool in_vertex_output, bool in_fragment_input) {
	if (in_entry.is_builtin) {
		String type;
		const String attribute = builtin_attribute(in_entry.builtin, type);
		return "\t@builtin(" + attribute + ") " + in_name_arg + ": " + type + ",\n";
	}
	const String interpolation = (in_vertex_output || in_fragment_input) ? in_entry.interpolation : String();
	return "\t@location(" + number(in_entry.location) + ") " + interpolation + in_name_arg + ": " + type_name(in_entry.type) + ",\n";
}

// The constituents of a WorkgroupSize constant win over the LocalSize mode, because they can be specialization constants.
String WgslEmitter::workgroup_size(const SpirvEntryPoint &in_entry) {
	uint32_t ids[3] = { in_entry.local_size_ids[0], in_entry.local_size_ids[1], in_entry.local_size_ids[2] };
	for (const uint32_t id : module.globals) {
		if ((module.op_of(id) == spv::Op::OpSpecConstantComposite || module.op_of(id) == spv::Op::OpConstantComposite) && module.has_decoration(id, spv::Decoration::BuiltIn) && spv::BuiltIn(module.decoration_argument(id, spv::Decoration::BuiltIn)) == spv::BuiltIn::WorkgroupSize) {
			for (uint32_t i = 0; i < 3; i++) {
				ids[i] = module.defs[id].operand(2 + i);
			}
		}
	}
	String sizes;
	for (uint32_t i = 0; i < 3; i++) {
		String size = number(in_entry.local_size[i]);
		if (ids[i] != 0) {
			size = module.op_of(ids[i]) == spv::Op::OpConstant ? number(module.defs[ids[i]].operand(2)) : value(ids[i]);
		}
		sizes += String(i > 0 ? ", " : "") + size;
	}
	return "@workgroup_size(" + sizes + ")";
}

static bool writes_position(const LocalVector<WgslIoEntry> &in_outputs) {
	for (const WgslIoEntry &entry : in_outputs) {
		if (entry.is_builtin && entry.builtin == spv::BuiltIn::Position) {
			return true;
		}
	}
	return false;
}

// Declares the input struct and appends the statements that copy it into the globals the shader reads.
String WgslEmitter::entry_inputs(const String &in_prefix, const LocalVector<WgslIoEntry> &in_inputs, bool in_fragment, String &out_copies) {
	if (in_inputs.is_empty()) {
		return String();
	}
	String text = "struct " + in_prefix + "In {\n";
	for (uint32_t i = 0; i < in_inputs.size(); i++) {
		const String member = "i" + number(i);
		text += io_member(in_inputs[i], member, false, in_fragment);
		String canonical = type_name(in_inputs[i].type);
		if (in_inputs[i].is_builtin) {
			(void)builtin_attribute(in_inputs[i].builtin, canonical);
		}
		const String read = "in." + member;
		out_copies += "\t" + in_inputs[i].place + " = " + (canonical == type_name(in_inputs[i].type) ? read : type_name(in_inputs[i].type) + "(" + read + ")") + ";\n";
	}
	return text + "};\n\n";
}

// Declares the output struct and appends the statements that fill it from the globals the shader wrote.
String WgslEmitter::entry_outputs(const String &in_prefix, const LocalVector<WgslIoEntry> &in_outputs, bool in_vertex, String &out_writes) {
	if (in_outputs.is_empty()) {
		return String();
	}
	String text = "struct " + in_prefix + "Out {\n";
	out_writes += "\tvar out: " + in_prefix + "Out;\n";
	for (uint32_t i = 0; i < in_outputs.size(); i++) {
		text += io_member(in_outputs[i], "o" + number(i), in_vertex, false);
		String canonical = type_name(in_outputs[i].type);
		if (in_outputs[i].is_builtin) {
			(void)builtin_attribute(in_outputs[i].builtin, canonical);
		}
		String write = in_outputs[i].place;
		if (canonical != type_name(in_outputs[i].type)) {
			write = canonical + "(" + write + ")";
		}
		if (in_vertex && in_outputs[i].is_builtin && in_outputs[i].builtin == spv::BuiltIn::Position && options.flip_vertex_y) {
			write = "vec4<f32>(" + in_outputs[i].place + ".x, -" + in_outputs[i].place + ".y, " + in_outputs[i].place + ".z, " + in_outputs[i].place + ".w)";
		}
		out_writes += "\tout.o" + number(i) + " = " + write + ";\n";
	}
	out_writes += "\treturn out;\n";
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
String WgslEmitter::add_subpass_position(LocalVector<WgslIoEntry> &out_inputs) {
	for (const WgslIoEntry &input : out_inputs) {
		if (input.is_builtin && input.builtin == spv::BuiltIn::FragCoord) {
			return "\tsubpass_position = " + input.place + ";\n";
		}
	}
	WgslIoEntry entry;
	entry.place = "subpass_position";
	entry.type = float4_type();
	entry.is_builtin = true;
	entry.builtin = spv::BuiltIn::FragCoord;
	out_inputs.push_back(entry);
	return String();
}

void WgslEmitter::emit_entry_point(uint32_t in_index) {
	const SpirvEntryPoint &entry = module.entry_points[in_index];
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
	const String prefix = "Ep" + number(in_index);
	String copies;
	String writes;
	String text = entry_inputs(prefix, inputs, fragment, copies) + entry_outputs(prefix, outputs, vertex, writes);
	copies += subpass_copy;
	const String stage = vertex ? "@vertex" : (fragment ? "@fragment" : "@compute " + workgroup_size(entry));
	const String parameter = inputs.is_empty() ? String() : "in: " + prefix + "In";
	const String result = outputs.is_empty() ? String() : " -> " + prefix + "Out";
	entries += text + stage + " fn " + entry.name + "(" + parameter + ")" + result + " {\n" + copies + "\t" + ident("f", entry.function) + "();\n" + writes + "}\n\n";
}
