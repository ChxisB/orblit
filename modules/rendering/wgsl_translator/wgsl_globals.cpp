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
				scan_instruction(inst);
			}
		}
	}
}

// Finds which global an image or sampler value was loaded from. WGSL needs to know the use
// up front, because a sampler used for comparison is a different type.
void WgslEmitter::scan_instruction(const SpirvInstruction &in_inst) {
	WgslOrigin origin;
	switch (in_inst.op) {
		case spv::Op::OpLoad: {
			const uint32_t var = in_inst.operand(2);
			if (module.op_of(var) != spv::Op::OpVariable || spv::StorageClass(module.defs[var].operand(2)) != spv::StorageClass::UniformConstant) {
				return;
			}
			const spv::Op kind = module.op_of(pointee(value_type(var)));
			origin.image = kind == spv::Op::OpTypeSampler ? 0 : var;
			origin.sampler = kind == spv::Op::OpTypeImage ? 0 : var;
			origins[in_inst.operand(1)] = origin;
			return;
		}
		case spv::Op::OpSampledImage:
			origin.image = origins[in_inst.operand(2)].image;
			origin.sampler = origins[in_inst.operand(3)].sampler;
			origins[in_inst.operand(1)] = origin;
			return;
		case spv::Op::OpImage:
			origin.image = origins[in_inst.operand(2)].image;
			origins[in_inst.operand(1)] = origin;
			return;
		case spv::Op::OpImageSampleDrefImplicitLod:
		case spv::Op::OpImageSampleDrefExplicitLod:
		case spv::Op::OpImageDrefGather:
			origin = origins[in_inst.operand(2)];
			depth_textures.insert(origin.image);
			comparison_samplers.insert(origin.sampler);
			return;
		case spv::Op::OpAccessChain:
		case spv::Op::OpInBoundsAccessChain:
			pointer_roots[in_inst.operand(1)] = pointer_roots.has(in_inst.operand(2)) ? pointer_roots[in_inst.operand(2)] : in_inst.operand(2);
			return;
		case spv::Op::OpStore:
		case spv::Op::OpCopyMemory:
			note_written(in_inst.operand(0));
			return;
		case spv::Op::OpFunctionCall:
			// A callee can store through any pointer it is given.
			for (uint32_t i = 3; i < in_inst.count; i++) {
				if (module.op_of(value_type(in_inst.operand(i))) == spv::Op::OpTypePointer) {
					note_written(in_inst.operand(i));
				}
			}
			return;
		default:
			return;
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
	return info;
}

void WgslEmitter::declare_globals() {
	for (const uint32_t id : module.globals) {
		if (module.op_of(id) == spv::Op::OpVariable) {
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
String WgslEmitter::binding_attributes(uint32_t in_id_arg, uint32_t in_half) {
	if (!module.has_decoration(in_id_arg, spv::Decoration::DescriptorSet) || !module.has_decoration(in_id_arg, spv::Decoration::Binding)) {
		fail(module.name(in_id_arg) + " has no descriptor set and binding.");
	}
	const uint32_t set = module.decoration_argument(in_id_arg, spv::Decoration::DescriptorSet);
	const uint32_t binding = module.decoration_argument(in_id_arg, spv::Decoration::Binding);
	return "@group(" + number(set) + ") @binding(" + number(binding * 2 + in_half) + ") ";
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

void WgslEmitter::declare_resource(uint32_t in_id_arg) {
	const uint32_t type = pointee(value_type(in_id_arg));
	const SpirvInstruction &t = module.defs[type];
	const bool combined = t.op == spv::Op::OpTypeSampledImage;
	if (combined || t.op == spv::Op::OpTypeImage) {
		const WgslImageInfo info = image_info(combined ? t.operand(1) : type);
		globals += binding_attributes(in_id_arg, 0) + "var " + texture_name(in_id_arg) + ": " + texture_type(in_id_arg, info) + ";\n";
	}
	if (combined || t.op == spv::Op::OpTypeSampler) {
		const String kind = comparison_samplers.has(in_id_arg) ? "sampler_comparison" : "sampler";
		globals += binding_attributes(in_id_arg, combined ? 1 : 0) + "var " + sampler_name(in_id_arg) + ": " + kind + ";\n";
	}
	if (!combined && t.op != spv::Op::OpTypeImage && t.op != spv::Op::OpTypeSampler) {
		fail("An array of images or samplers is not supported: " + module.name(in_id_arg));
	}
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
	} else if (var.count > 3 && workgroup) {
		fail("A workgroup variable cannot have an initializer in WGSL: " + module.name(in_id_arg));
	}
	globals += String(workgroup ? "var<workgroup> " : "var<private> ") + global_names[in_id_arg] + ": " + type_name(pointee(var.operand(0))) + initial + ";\n";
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
	const spv::Op kind = module.op_of(component_type(in_type_arg));
	if (module.op_of(in_type_arg) != spv::Op::OpTypeVector && kind != spv::Op::OpTypeInt && kind != spv::Op::OpTypeFloat) {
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

void WgslEmitter::collect_io(const SpirvEntryPoint &in_entry, spv::StorageClass in_class, LocalVector<WgslIoEntry> &out_entries) {
	for (const uint32_t id : in_entry.interface) {
		if (module.op_of(id) != spv::Op::OpVariable || spv::StorageClass(module.defs[id].operand(2)) != in_class) {
			continue;
		}
		const uint32_t type = pointee(value_type(id));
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
	const String stage = vertex ? "@vertex" : (fragment ? "@fragment" : "@compute " + workgroup_size(entry));
	const String parameter = inputs.is_empty() ? String() : "in: " + prefix + "In";
	const String result = outputs.is_empty() ? String() : " -> " + prefix + "Out";
	entries += text + stage + " fn " + entry.name + "(" + parameter + ")" + result + " {\n" + copies + "\t" + ident("f", entry.function) + "();\n" + writes + "}\n\n";
}
