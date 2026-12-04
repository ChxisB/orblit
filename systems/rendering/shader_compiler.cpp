/**************************************************************************/
/*  shader_compiler.cpp                                                   */

#include "shader_compiler.h"

#include "systems/rendering/rendering_system.h"
#include "systems/rendering/rendering_system_globals.h"
#include "systems/rendering/shader_types.h"

#define SL ShaderLanguage

static String _mktab(int in_level) {
	return String("\t").repeat(in_level);
}

// GLSL reserves names with a double underscore.
static String _mkid(const String &in_id) {
	const String id = "m_" + in_id.replace("__", "_dus_");
	return id.replace("__", "_dus_");
}

static String _typestr(SL::DataType in_type) {
	const String type = SL::get_datatype_name(in_type);
	// Vulkan GLSL declares textures and samplers apart.
	if (!RS::get_singleton()->is_low_end() && SL::is_sampler_type(in_type)) {
		return type.replace("sampler", "texture");
	}
	return type;
}

static String _prestr(SL::DataPrecision in_precision, bool in_force_highp = false) {
	switch (in_precision) {
		case SL::PRECISION_LOWP:
			return "lowp ";
		case SL::PRECISION_MEDIUMP:
			return "mediump ";
		case SL::PRECISION_HIGHP:
			return "highp ";
		case SL::PRECISION_DEFAULT:
			break;
	}
	return in_force_highp ? "highp " : "";
}

// A type as a declaration spells it. A struct goes by its own name and takes no precision.
static String _declared_type(SL::DataType in_type, const String &in_struct_name, SL::DataPrecision in_precision = SL::PRECISION_DEFAULT, bool in_force_highp = false) {
	if (in_type == SL::TYPE_STRUCT) {
		return _mkid(in_struct_name);
	}
	return _prestr(in_precision, in_force_highp) + _typestr(in_type);
}

static String _array_suffix(int in_size) {
	return in_size > 0 ? "[" + itos(in_size) + "]" : String();
}

static const char *_constr(bool in_is_const) {
	return in_is_const ? "const " : "";
}

static const char *_qualstr(SL::ArgumentQualifier in_qualifier) {
	switch (in_qualifier) {
		case SL::ARGUMENT_QUALIFIER_IN:
			return "";
		case SL::ARGUMENT_QUALIFIER_OUT:
			return "out ";
		case SL::ARGUMENT_QUALIFIER_INOUT:
			return "inout ";
	}
	return "";
}

static String _function_header(const SL::FunctionNode &in_function) {
	String header = _declared_type(in_function.return_type, in_function.return_struct_name) + _array_suffix(in_function.return_array_size) + " " + _mkid(in_function.rname) + "(";
	for (int i = 0; i < in_function.arguments.size(); i++) {
		const SL::FunctionNode::Argument &argument = in_function.arguments[i];
		header += i > 0 ? ", " : "";
		header += _constr(argument.is_const);
		header += _qualstr(argument.qualifier);
		header += _declared_type(argument.type, argument.struct_name, argument.precision) + " " + _mkid(argument.name) + _array_suffix(argument.array_size);
	}
	return header + ")\n";
}

static int _round_up(int in_value, int in_multiple) {
	const int rest = in_value % in_multiple;
	return rest ? in_value + in_multiple - rest : in_value;
}

// std140 alignment of a uniform. A matrix is laid out as vec4 columns.
static int _get_datatype_alignment(SL::DataType in_type) {
	if (in_type >= SL::TYPE_MAT2 && in_type <= SL::TYPE_MAT4) {
		return 16;
	}
	const int components = SL::get_cardinality(in_type);
	return components > 2 ? 16 : components * 4;
}

struct UniformSlot {
	String declaration;
	int size = 0;
	int alignment = 0;
};

static UniformSlot _uniform_slot(const StringName &in_name, const SL::ShaderNode::Uniform &in_uniform) {
	UniformSlot slot;
	if (in_uniform.scope == SL::ShaderNode::Uniform::SCOPE_GLOBAL) {
		// A global uniform is an index into the global table.
		slot.declaration = _typestr(SL::TYPE_UINT);
		slot.size = SL::get_datatype_size(SL::TYPE_UINT);
		slot.alignment = _get_datatype_alignment(SL::TYPE_UINT);
	} else {
		slot.declaration = _prestr(in_uniform.precision, SL::is_float_type(in_uniform.type)) + _typestr(in_uniform.type);
		slot.size = SL::get_datatype_size(in_uniform.type);
		slot.alignment = _get_datatype_alignment(in_uniform.type);
		if (in_uniform.array_size > 0) {
			// Every array element takes a multiple of 16 bytes.
			slot.size = _round_up(slot.size * in_uniform.array_size, 16 * in_uniform.array_size);
			slot.alignment = 16;
		}
	}
	slot.declaration += " " + _mkid(in_name) + _array_suffix(in_uniform.array_size) + ";\n";
	return slot;
}

static void _lay_out_uniforms(const Vector<UniformSlot> &in_slots, ShaderCompiler::GeneratedCode &out_code) {
	int offset = 0;
	for (const UniformSlot &slot : in_slots) {
		out_code.uniforms += slot.declaration;
		offset = _round_up(offset, slot.alignment);
		out_code.uniform_offsets.push_back(offset);
		offset += slot.size;
	}
	// A uniform buffer is a multiple of 16 bytes long.
	out_code.uniform_total_size = _round_up(offset, 16);
}

// The buffer the renderer binds for a hint, or null when the shader declares the texture itself.
static const char *_engine_texture_name(SL::ShaderNode::Uniform::Hint in_hint) {
	switch (in_hint) {
		case SL::ShaderNode::Uniform::HINT_SCREEN_TEXTURE:
			return "color_buffer";
		case SL::ShaderNode::Uniform::HINT_NORMAL_ROUGHNESS_TEXTURE:
			return "normal_roughness_buffer";
		case SL::ShaderNode::Uniform::HINT_DEPTH_TEXTURE:
			return "depth_buffer";
		case SL::ShaderNode::Uniform::HINT_BLIT_SOURCE0:
			return "source0";
		case SL::ShaderNode::Uniform::HINT_BLIT_SOURCE1:
			return "source1";
		case SL::ShaderNode::Uniform::HINT_BLIT_SOURCE2:
			return "source2";
		case SL::ShaderNode::Uniform::HINT_BLIT_SOURCE3:
			return "source3";
		default:
			return nullptr;
	}
}

static int _count_uniform_slots(const SL::ShaderNode &in_shader, bool in_textures) {
	int count = 0;
	for (const KeyValue<StringName, SL::ShaderNode::Uniform> &entry : in_shader.uniforms) {
		const SL::ShaderNode::Uniform &uniform = entry.value;
		if (SL::is_sampler_type(uniform.type) != in_textures) {
			continue;
		}
		// Instance uniforms and engine textures get no declaration.
		if (uniform.scope != SL::ShaderNode::Uniform::SCOPE_INSTANCE && !_engine_texture_name(uniform.hint)) {
			count++;
		}
	}
	return count;
}

// Declaration order must not depend on a hash map, or the same shader would give different code.
template <typename T>
static Vector<StringName> _sorted_names(const HashMap<StringName, T> &in_map) {
	Vector<StringName> names;
	for (const KeyValue<StringName, T> &entry : in_map) {
		names.push_back(entry.key);
	}
	names.template sort_custom<StringName::AlphCompare>();
	return names;
}

static String _f2sp0(float in_value) {
	const String text = String::num_scientific(in_value);
	if (text.contains_char('.') || text.contains_char('e')) {
		return text;
	}
	return text + ".0";
}

static String _scalar_text(SL::DataType in_scalar_type, const SL::Scalar &in_value) {
	switch (in_scalar_type) {
		case SL::TYPE_BOOL:
			return in_value.boolean ? "true" : "false";
		case SL::TYPE_INT:
			return itos(in_value.sint);
		case SL::TYPE_UINT:
			return itos(in_value.uint) + "u";
		default:
			return _f2sp0(in_value.real);
	}
}

static String _constant_text(SL::DataType in_type, const Vector<SL::Scalar> &in_values) {
	const SL::DataType scalar = SL::get_scalar_type(in_type);
	RETURN_VALUE_IF(scalar == SL::TYPE_VOID, String());
	if (in_type == scalar) {
		return _scalar_text(scalar, in_values[0]);
	}
	String text = SL::get_datatype_name(in_type) + "(";
	for (int i = 0; i < in_values.size(); i++) {
		text += i > 0 ? "," : "";
		text += _scalar_text(scalar, in_values[i]);
	}
	return text + ")";
}

// The name a variable or array node refers to, or an empty name for any other node.
static StringName _referenced_name(const SL::Node &in_node) {
	if (in_node.type == SL::Node::NODE_TYPE_VARIABLE) {
		return static_cast<const SL::VariableNode &>(in_node).name;
	}
	if (in_node.type == SL::Node::NODE_TYPE_ARRAY) {
		return static_cast<const SL::ArrayNode &>(in_node).name;
	}
	return StringName();
}

// The parser sees one source, with "@@>path" and "@@<path" lines around each include.
static HashMap<String, Vector<String>> _split_includes(const String &in_code) {
	HashMap<String, Vector<String>> files;
	files[""] = Vector<String>();
	Vector<String> parents;
	String current;
	for (const String &line : in_code.split("\n")) {
		if (line.begins_with("@@>")) {
			const String included = line.replace_first("@@>", "");
			files[current].append("#include \"" + included + "\"");
			parents.push_back(current);
			current = included;
			files[included] = Vector<String>();
		} else if (!line.begins_with("@@<")) {
			files[current].push_back(line);
		} else if (!parents.is_empty()) {
			current = parents[parents.size() - 1];
			parents.resize(parents.size() - 1);
		}
	}
	return files;
}

// Two lines before the error, the marked error line and two after.
static void _print_around(const Vector<String> &in_lines, int in_error_line) {
	for (int i = 0; i < in_lines.size(); i++) {
		if (i == in_error_line - 1) {
			print_line(vformat("E%4d-> %s", i + 1, in_lines[i]));
		} else if (i >= in_error_line - 3 && i <= in_error_line + 1) {
			print_line(vformat("%5d | %s", i + 1, in_lines[i]));
		}
	}
}

static void _report_error(SL &in_parser, const String &in_code, const String &in_path) {
	const Vector<SL::FilePosition> positions = in_parser.get_include_positions();
	for (const KeyValue<String, Vector<String>> &file : _split_includes(in_code)) {
		int error_line = -1;
		for (const SL::FilePosition &position : positions) {
			if (position.file == file.key) {
				error_line = position.line;
			}
		}
		if (error_line < 0) {
			continue;
		}
		const String main_name = in_path.is_empty() ? String("Main Shader") : in_path;
		print_line("--" + (file.key.is_empty() ? main_name : file.key) + "--");
		_print_around(file.value, error_line);
	}

	const bool in_include = positions.size() > 1;
	const String file = in_include ? positions[positions.size() - 1].file : in_path;
	const int line = in_include ? positions[positions.size() - 1].line : in_parser.get_error_line();
	_err_print_error(nullptr, file.utf8().get_data(), line, in_parser.get_error_text().utf8().get_data(), false, ERR_HANDLER_SHADER);
}

// uniforms, uniform_offsets and texture_uniforms belong to the caller's object and are not emptied.
static void _clear_for_compile(ShaderCompiler::GeneratedCode &out_code) {
	out_code.defines.clear();
	out_code.code.clear();
	for (String &globals : out_code.stage_globals) {
		globals = String();
	}
	out_code.uses_global_textures = false;
	out_code.uses_fragment_time = false;
	out_code.uses_vertex_time = false;
	out_code.uses_screen_texture_mipmaps = false;
	out_code.uses_screen_texture = false;
	out_code.uses_depth_texture = false;
	out_code.uses_normal_roughness_texture = false;
}

String ShaderCompiler::_get_sampler_name(SL::TextureFilter in_filter, SL::TextureRepeat in_repeat) const {
	static constexpr const char *names[] = {
		"SAMPLER_NEAREST_CLAMP",
		"SAMPLER_LINEAR_CLAMP",
		"SAMPLER_NEAREST_WITH_MIPMAPS_CLAMP",
		"SAMPLER_LINEAR_WITH_MIPMAPS_CLAMP",
		"SAMPLER_NEAREST_WITH_MIPMAPS_ANISOTROPIC_CLAMP",
		"SAMPLER_LINEAR_WITH_MIPMAPS_ANISOTROPIC_CLAMP",
		"SAMPLER_NEAREST_REPEAT",
		"SAMPLER_LINEAR_REPEAT",
		"SAMPLER_NEAREST_WITH_MIPMAPS_REPEAT",
		"SAMPLER_LINEAR_WITH_MIPMAPS_REPEAT",
		"SAMPLER_NEAREST_WITH_MIPMAPS_ANISOTROPIC_REPEAT",
		"SAMPLER_LINEAR_WITH_MIPMAPS_ANISOTROPIC_REPEAT"
	};
	const SL::TextureFilter filter = in_filter == SL::FILTER_DEFAULT ? actions.default_filter : in_filter;
	const SL::TextureRepeat repeat = in_repeat == SL::REPEAT_DEFAULT ? actions.default_repeat : in_repeat;
	RETURN_VALUE_IF(filter == SL::FILTER_DEFAULT || repeat == SL::REPEAT_DEFAULT, String());
	// The repeating samplers follow the clamping ones, one for each filter.
	return names[filter + (repeat == SL::REPEAT_ENABLE ? SL::FILTER_DEFAULT : 0)];
}

void ShaderCompiler::_write_to_every_stage(const String &in_code) {
	for (String &globals : output->stage_globals) {
		globals += in_code;
	}
}

// Parsing rejects a repeated mode, so each define is added once.
void ShaderCompiler::_write_modes() {
	for (const StringName &mode : shader->render_modes) {
		if (const String *define = actions.render_mode_defines.getptr(mode)) {
			output->defines.push_back(*define);
		}
		if (bool **flag = requests->render_mode_flags.getptr(mode)) {
			**flag = true;
		}
		if (const Pair<int *, int> *value = requests->render_mode_values.getptr(mode)) {
			*value->first = value->second;
		}
	}
	for (const StringName &mode : shader->stencil_modes) {
		if (const String *define = actions.stencil_mode_defines.getptr(mode)) {
			output->defines.push_back(*define);
		}
		if (const Pair<int *, int> *value = requests->stencil_mode_values.getptr(mode)) {
			*value->first = value->second;
		}
	}
	if (requests->stencil_reference && shader->stencil_reference != -1) {
		*requests->stencil_reference = shader->stencil_reference;
	}
}

void ShaderCompiler::_write_structs() {
	for (const SL::ShaderNode::Struct &entry : shader->vstructs) {
		String code = "struct " + _mkid(entry.name) + " {\n";
		for (const SL::MemberNode *member : entry.shader_struct->members) {
			code += _declared_type(member->datatype, member->struct_name, member->precision);
			code += " " + _mkid(member->name) + _array_suffix(member->array_size) + ";\n";
		}
		_write_to_every_stage(code + "};\n");
	}
}

void ShaderCompiler::_write_texture_uniform(const StringName &in_name, const SL::ShaderNode::Uniform &in_uniform) {
	String declaration;
	// OpenGL GLSL binds textures without a layout.
	if (!RS::get_singleton()->is_low_end()) {
		declaration = "layout(set = " + itos(actions.texture_layout_set) + ", binding = " + itos(actions.base_texture_binding_index + in_uniform.texture_binding) + ") ";
	}
	declaration += "uniform " + _prestr(in_uniform.precision, SL::is_float_type(in_uniform.type)) + _typestr(in_uniform.type);
	_write_to_every_stage(declaration + " " + _mkid(in_name) + _array_suffix(in_uniform.array_size) + ";\n");

	GeneratedCode::Texture texture;
	texture.name = in_name;
	texture.type = in_uniform.type;
	texture.hint = in_uniform.hint;
	texture.use_color = in_uniform.use_color;
	texture.filter = in_uniform.filter;
	texture.repeat = in_uniform.repeat;
	texture.global = in_uniform.scope == SL::ShaderNode::Uniform::SCOPE_GLOBAL;
	texture.array_size = in_uniform.array_size;
	output->uses_global_textures |= texture.global;
	output->texture_uniforms.write[in_uniform.texture_order] = texture;
}

void ShaderCompiler::_write_uniforms() {
	output->texture_uniforms.resize(_count_uniform_slots(*shader, true));
	Vector<UniformSlot> slots;
	slots.resize(_count_uniform_slots(*shader, false));

	for (const StringName &name : _sorted_names(shader->uniforms)) {
		const SL::ShaderNode::Uniform &uniform = shader->uniforms[name];
		if (_engine_texture_name(uniform.hint)) {
			continue;
		}
		// Instance uniforms are read straight from the global table, so they are only reported.
		if (uniform.scope != SL::ShaderNode::Uniform::SCOPE_INSTANCE) {
			if (SL::is_sampler_type(uniform.type)) {
				_write_texture_uniform(name, uniform);
			} else {
				slots.write[uniform.order] = _uniform_slot(name, uniform);
			}
		}
		requests->uniforms->insert(name, uniform);
	}

	_lay_out_uniforms(slots, *output);
}

void ShaderCompiler::_write_vertex_varying(const StringName &in_name, const SL::ShaderNode::Varying &in_varying, uint32_t in_location) {
	String declaration = _prestr(in_varying.precision, SL::is_float_type(in_varying.type)) + _typestr(in_varying.type);
	declaration += " " + _mkid(in_name) + _array_suffix(in_varying.array_size) + ";\n";
	// GLSL ES 3.0 has no layout qualifiers for varyings.
	const String layout = RS::get_singleton()->is_low_end() ? String() : "layout(location=" + itos(in_location) + ") ";
	const String interpolation = in_varying.interpolation == SL::INTERPOLATION_FLAT ? "flat " : "";
	output->stage_globals[STAGE_VERTEX] += layout + interpolation + "out " + declaration;
	output->stage_globals[STAGE_FRAGMENT] += layout + interpolation + "in " + declaration;
}

void ShaderCompiler::_write_varyings() {
	uint32_t location = actions.base_varying_index;
	String set_by_fragment;
	for (const StringName &name : _sorted_names(shader->varyings)) {
		const SL::ShaderNode::Varying &varying = shader->varyings[name];
		if (varying.stage == SL::ShaderNode::Varying::STAGE_FRAGMENT) {
			fragment_varyings.insert(name);
			set_by_fragment += "\t" + _prestr(varying.precision) + _typestr(varying.type) + " " + _mkid(name) + _array_suffix(varying.array_size) + ";\n";
		} else if (varying.type >= SL::TYPE_INT) {
			// Declaring a boolean varying would crash the GLSL compiler.
			_write_vertex_varying(name, varying, location);
			location += varying.get_size();
		}
	}
	if (!set_by_fragment.is_empty()) {
		output->stage_globals[STAGE_FRAGMENT] += "\n\nstruct {\n" + set_by_fragment + "} frag_to_light;\n";
	}
}

void ShaderCompiler::_write_constants() {
	for (const SL::ShaderNode::Constant &constant : shader->vconstants) {
		String code = "const " + _declared_type(constant.type, constant.struct_name, constant.precision, SL::is_float_type(constant.type));
		code += " " + _mkid(constant.name) + _array_suffix(constant.array_size) + "=";
		code += _dump_node_code(constant.initializer, 1, false);
		_write_to_every_stage(code + ";\n");
	}
}

const SL::ShaderNode::Function *ShaderCompiler::_find_function(const StringName &in_name) const {
	for (const SL::ShaderNode::Function &entry : shader->vfunctions) {
		if (entry.name == in_name) {
			return &entry;
		}
	}
	return nullptr;
}

// Writes what in_caller calls, callees first and each once.
void ShaderCompiler::_write_function_deps(const StringName &in_caller, const HashMap<StringName, String> &in_bodies, String &r_code, HashSet<StringName> &r_added) const {
	const SL::ShaderNode::Function *caller = _find_function(in_caller);
	RETURN_IF_NULL(caller);

	Vector<StringName> callees;
	for (const StringName &callee : caller->uses_function) {
		callees.push_back(callee);
	}
	callees.sort_custom<StringName::AlphCompare>(); // The same shader must give the same code.

	for (const StringName &callee : callees) {
		if (r_added.has(callee)) {
			continue;
		}
		_write_function_deps(callee, in_bodies, r_code, r_added);
		const SL::ShaderNode::Function *entry = _find_function(callee);
		RETURN_IF_NULL(entry);
		r_code += "\n" + _function_header(*entry->function);
		r_code += in_bodies[callee];
		r_added.insert(callee);
	}
}

void ShaderCompiler::_write_functions() {
	HashMap<StringName, String> bodies;
	for (const SL::ShaderNode::Function &entry : shader->vfunctions) {
		function = entry.function;
		current_func_name = function->name;
		bodies[current_func_name] = _dump_node_code(function->body, 2, false);
	}
	function = nullptr;

	HashSet<StringName> added[STAGE_MAX];
	for (const SL::ShaderNode::Function &entry : shader->vfunctions) {
		const StringName &name = entry.function->name;
		if (const Stage *stage = requests->entry_point_stages.getptr(name)) {
			_write_function_deps(name, bodies, output->stage_globals[*stage], added[*stage]);
			output->code[name] = bodies[name];
		}
	}
}

void ShaderCompiler::_write_shader() {
	_write_modes();
	_write_structs();
	_write_uniforms();
	_write_varyings();
	_write_constants();
	_write_functions();
}

bool ShaderCompiler::_is_in_stage(Stage in_stage) const {
	const Stage *stage = requests->entry_point_stages.getptr(current_func_name);
	return stage && *stage == in_stage;
}

bool ShaderCompiler::_is_parameter(const StringName &in_name) const {
	if (!function) {
		return false;
	}
	for (const SL::FunctionNode::Argument &argument : function->arguments) {
		if (argument.name == in_name) {
			return true;
		}
	}
	return false;
}

// Outside the vertex stage, what the fragment stage wrote is read back through frag_to_light.
// An assignment counts every name in it as written, so a vertex varying used there as an index
// takes the prefix too.
bool ShaderCompiler::_is_fragment_varying(const StringName &in_name) const {
	return !_is_in_stage(STAGE_VERTEX) && fragment_varyings.has(in_name);
}

void ShaderCompiler::_note_write(const StringName &in_name) {
	if (bool **flag = requests->write_flag_pointers.getptr(in_name)) {
		**flag = true;
	}
}

void ShaderCompiler::_note_use_flag(const StringName &in_name) {
	if (bool **flag = requests->usage_flag_pointers.getptr(in_name)) {
		**flag = true;
	}
}

void ShaderCompiler::_note_use(const StringName &in_name) {
	const String *define = actions.usage_defines.getptr(in_name);
	if (define && !used_name_defines.has(in_name)) {
		// "@NAME" stands for the define that NAME has.
		output->defines.push_back(define->begins_with("@") ? actions.usage_defines.get(define->substr(1)) : *define);
		used_name_defines.insert(in_name);
	}
	_note_use_flag(in_name);
}

void ShaderCompiler::_note_reference(const StringName &in_name, bool in_assigning) {
	if (in_assigning) {
		_note_write(in_name);
	}
	_note_use(in_name);
	if (in_name == CACHED_NAME("TIME")) {
		output->uses_vertex_time |= _is_in_stage(STAGE_VERTEX);
		output->uses_fragment_time |= _is_in_stage(STAGE_FRAGMENT);
	}
}

// Reads a value out of the global uniform table, where each entry is a vec4.
String ShaderCompiler::_global_table_value(const String &in_index, SL::DataType in_type) const {
	const bool is_texture = actions.global_buffer_array_is_texture;
	const auto entry = [&](int in_offset) {
		const String index = in_offset ? in_index + "+" + itos(in_offset) + "u" : in_index;
		return actions.global_buffer_array_variable + (is_texture ? "(" : "[") + index + (is_texture ? ")" : "]");
	};
	static constexpr const char *swizzles[] = { ".x", ".xy", ".xyz", ".xyzw" };

	if (in_type >= SL::TYPE_MAT2 && in_type <= SL::TYPE_MAT4) {
		const int columns = in_type - SL::TYPE_MAT2 + 2;
		String matrix = SL::get_datatype_name(in_type) + "(";
		for (int column = 0; column < columns; column++) {
			matrix += column > 0 ? "," : "";
			matrix += entry(column) + swizzles[columns - 1];
		}
		return matrix + ")";
	}

	const SL::DataType scalar = SL::get_scalar_type(in_type);
	RETURN_VALUE_IF(scalar == SL::TYPE_VOID, "void");
	const String value = entry(0) + swizzles[SL::get_cardinality(in_type) - 1];
	switch (scalar) {
		case SL::TYPE_BOOL:
			return SL::get_datatype_name(in_type) + "(floatBitsToUint(" + value + "))";
		case SL::TYPE_INT:
			return "floatBitsToInt(" + value + ")";
		case SL::TYPE_UINT:
			return "floatBitsToUint(" + value + ")";
		default:
			return "(" + value + ")";
	}
}

String ShaderCompiler::_dump_uniform_name(const StringName &in_name, const SL::ShaderNode::Uniform &in_uniform) {
	if (in_uniform.is_texture()) {
		const char *engine_name = _engine_texture_name(in_uniform.hint);
		if (!engine_name) {
			return _mkid(in_name);
		}
		if (in_uniform.hint == SL::ShaderNode::Uniform::HINT_SCREEN_TEXTURE) {
			output->uses_screen_texture = true;
			output->uses_screen_texture_mipmaps |= in_uniform.filter >= SL::FILTER_NEAREST_MIPMAP;
		}
		output->uses_normal_roughness_texture |= in_uniform.hint == SL::ShaderNode::Uniform::HINT_NORMAL_ROUGHNESS_TEXTURE;
		output->uses_depth_texture |= in_uniform.hint == SL::ShaderNode::Uniform::HINT_DEPTH_TEXTURE;
		return engine_name;
	}
	if (in_uniform.scope == SL::ShaderNode::Uniform::SCOPE_GLOBAL) {
		// The uniform buffer holds where the value sits in the global table.
		return _global_table_value(actions.base_uniform_string + _mkid(in_name), in_uniform.type);
	}
	if (in_uniform.scope == SL::ShaderNode::Uniform::SCOPE_INSTANCE) {
		return _global_table_value("(" + actions.instance_uniform_index_variable + "+" + itos(in_uniform.instance_index) + "u)", in_uniform.type);
	}
	return actions.base_uniform_string + _mkid(in_name);
}

String ShaderCompiler::_dump_name(const StringName &in_name, bool in_from_fragment) {
	if (const String *renamed = actions.renames.getptr(in_name)) {
		return *renamed;
	}
	if (!_is_parameter(in_name) && shader->uniforms.has(in_name)) {
		return _dump_uniform_name(in_name, shader->uniforms[in_name]);
	}
	return (in_from_fragment ? "frag_to_light." : "") + _mkid(in_name);
}

String ShaderCompiler::_dump_variable(const SL::VariableNode &in_node, bool in_assigning) {
	const bool from_fragment = !in_node.is_local && _is_fragment_varying(in_node.name);
	_note_reference(in_node.name, in_assigning);
	return _dump_name(in_node.name, from_fragment);
}

String ShaderCompiler::_dump_array(const SL::ArrayNode &in_node, int in_level, bool in_assigning) {
	const bool from_fragment = !in_node.is_local && _is_fragment_varying(in_node.name);
	_note_reference(in_node.name, in_assigning);
	const String name = _dump_name(in_node.name, from_fragment);
	if (in_node.call_expression) {
		return name + "." + _dump_node_code(in_node.call_expression, in_level, in_assigning, false);
	}
	if (in_node.index_expression) {
		return name + "[" + _dump_node_code(in_node.index_expression, in_level, in_assigning) + "]";
	}
	if (in_node.assign_expression) {
		return name + "=" + _dump_node_code(in_node.assign_expression, in_level, true, false);
	}
	return name;
}

String ShaderCompiler::_dump_member(const SL::MemberNode &in_node, int in_level, bool in_assigning) {
	String code = _dump_node_code(in_node.owner, in_level, in_assigning) + ".";
	code += in_node.basetype == SL::TYPE_STRUCT ? _mkid(in_node.name) : String(in_node.name);
	if (in_node.index_expression) {
		return code + "[" + _dump_node_code(in_node.index_expression, in_level, in_assigning) + "]";
	}
	if (in_node.assign_expression) {
		return code + "=" + _dump_node_code(in_node.assign_expression, in_level, true, false);
	}
	if (in_node.call_expression) {
		return code + "." + _dump_node_code(in_node.call_expression, in_level, in_assigning, false);
	}
	return code;
}

String ShaderCompiler::_dump_list(Span<SL::Node *> in_nodes, const char *in_separator, int in_level, bool in_assigning) {
	String code;
	for (uint64_t i = 0; i < in_nodes.size(); i++) {
		code += i > 0 ? in_separator : "";
		code += _dump_node_code(in_nodes[i], in_level, in_assigning);
	}
	return code;
}

String ShaderCompiler::_dump_block(const SL::BlockNode &in_block, int in_level, bool in_assigning) {
	String code;
	if (!in_block.single_statement) {
		code += _mktab(in_level - 1) + "{\n";
	}
	int remaining = in_block.statements.size();
	for (const SL::Node *statement : in_block.statements) {
		const String text = _dump_node_code(statement, in_level, in_assigning);
		remaining--;
		if (statement->type != SL::Node::NODE_TYPE_CONTROL_FLOW && !in_block.single_statement) {
			code += _mktab(in_level) + text + ";\n";
			continue;
		}
		code += text;
		if (in_block.use_comma_between_statements && remaining > 0) {
			code += ",";
		}
	}
	if (!in_block.single_statement) {
		code += _mktab(in_level - 1) + "}\n";
	}
	return code;
}

String ShaderCompiler::_dump_declaration(const SL::VariableDeclarationNode &in_node, int in_level, bool in_assigning) {
	String code = _constr(in_node.is_const) + _declared_type(in_node.datatype, in_node.struct_name, in_node.precision) + " ";
	for (int i = 0; i < in_node.declarations.size(); i++) {
		const SL::VariableDeclarationNode::Declaration &declaration = in_node.declarations[i];
		code += i > 0 ? "," : "";
		code += _mkid(declaration.name);
		if (declaration.size > 0) {
			code += "[";
			code += declaration.size_expression ? _dump_node_code(declaration.size_expression, in_level, in_assigning) : itos(declaration.size);
			code += "]";
		}
		if (declaration.initializer.is_empty()) {
			continue;
		}
		code += "=";
		if (declaration.size == 0 || declaration.single_expression) {
			code += _dump_node_code(declaration.initializer[0], in_level, in_assigning);
			continue;
		}
		code += _declared_type(in_node.datatype, in_node.struct_name) + _array_suffix(declaration.initializer.size());
		code += "(" + _dump_list(declaration.initializer.span(), ",", in_level, in_assigning) + ")";
	}
	return code;
}

String ShaderCompiler::_dump_constant(const SL::ConstantNode &in_node, int in_level, bool in_assigning) {
	if (in_node.array_size == 0) {
		return _constant_text(in_node.datatype, in_node.values);
	}
	const Span<SL::Node *> elements(in_node.array_declarations[0].initializer.ptr(), in_node.array_size);
	const String type = _declared_type(in_node.datatype, in_node.struct_name) + _array_suffix(in_node.array_size);
	return type + "(" + _dump_list(elements, ",", in_level, in_assigning) + ")";
}

bool ShaderCompiler::_is_out_parameter(const SL::VariableNode &in_callee, int in_parameter) const {
	if (internal_functions.has(in_callee.name)) {
		return SL::is_builtin_func_out_parameter(in_callee.name, in_parameter);
	}
	const SL::ShaderNode::Function *entry = _find_function(in_callee.name);
	if (!entry) {
		return false;
	}
	const SL::ArgumentQualifier qualifier = entry->function->arguments[in_parameter].qualifier;
	return qualifier == SL::ARGUMENT_QUALIFIER_OUT || qualifier == SL::ARGUMENT_QUALIFIER_INOUT;
}

// A call writes the variable behind an out argument, whichever member of it is passed.
void ShaderCompiler::_note_written_argument(const SL::Node *in_argument) {
	while (in_argument->type == SL::Node::NODE_TYPE_MEMBER) {
		in_argument = static_cast<const SL::MemberNode *>(in_argument)->owner;
	}
	if (in_argument->type == SL::Node::NODE_TYPE_VARIABLE) {
		_note_write(static_cast<const SL::VariableNode *>(in_argument)->name);
	}
}

ShaderCompiler::SamplerBinding ShaderCompiler::_find_sampler(const StringName &in_texture) const {
	if (const String *custom = actions.custom_samplers.getptr(in_texture)) {
		return { *custom };
	}
	if (const SL::ShaderNode::Uniform *uniform = shader->uniforms.getptr(in_texture)) {
		return { _get_sampler_name(uniform->filter, uniform->repeat), uniform->hint };
	}
	// Otherwise the texture is a parameter, and parsing recorded what its callers pass in.
	for (const SL::FunctionNode::Argument &argument : function->arguments) {
		if (argument.name != in_texture) {
			continue;
		}
		if (argument.tex_builtin_check) {
			CONTINUE_IF(!actions.custom_samplers.has(argument.tex_builtin));
			return { actions.custom_samplers[argument.tex_builtin] };
		}
		if (argument.tex_argument_check) {
			return { _get_sampler_name(argument.tex_argument_filter, argument.tex_argument_repeat), argument.tex_hint };
		}
	}
	// An unused function. The GLSL compiler drops it, so any sampler does.
	return { _get_sampler_name(SL::FILTER_DEFAULT, SL::REPEAT_DEFAULT) };
}

// The first argument of a texture function, the texture itself.
String ShaderCompiler::_dump_sampled_texture(const SL::Node &in_argument, const String &in_code, TextureSample &r_sample) const {
	const StringName texture = _referenced_name(in_argument);
	if (texture == StringName()) {
		return in_code;
	}

	if (RS::get_singleton()->is_low_end()) {
		// OpenGL samples the texture directly.
		if (const SL::ShaderNode::Uniform *uniform = shader->uniforms.getptr(texture)) {
			const SL::ShaderNode::Uniform::Hint hint = uniform->hint;
			r_sample.screen = hint == SL::ShaderNode::Uniform::HINT_SCREEN_TEXTURE;
			const bool per_view = r_sample.screen || hint == SL::ShaderNode::Uniform::HINT_DEPTH_TEXTURE || hint == SL::ShaderNode::Uniform::HINT_NORMAL_ROUGHNESS_TEXTURE;
			r_sample.multiview_uv = actions.check_multiview_samplers && per_view;
		}
		return in_code;
	}

	// Vulkan GLSL samples through a sampler built from the texture and a sampler state.
	const SamplerBinding binding = _find_sampler(texture);
	r_sample.screen = binding.hint == SL::ShaderNode::Uniform::HINT_SCREEN_TEXTURE;
	r_sample.normal_roughness = binding.hint == SL::ShaderNode::Uniform::HINT_NORMAL_ROUGHNESS_TEXTURE;
	r_sample.radiance = texture == CACHED_NAME("RADIANCE");
	const bool per_view = r_sample.screen || r_sample.normal_roughness || binding.hint == SL::ShaderNode::Uniform::HINT_DEPTH_TEXTURE;
	r_sample.multiview_uv = actions.check_multiview_samplers && per_view;

	String type;
	if (r_sample.multiview_uv) {
		type = "multiviewSampler";
	} else if (r_sample.radiance) {
		type = "sampler2D";
	} else {
		type = SL::get_datatype_name(in_argument.get_datatype());
	}
	return type + "(" + in_code + ", " + binding.sampler + ")";
}

// The second argument of a texture function, as the sampled texture needs it.
String ShaderCompiler::_dump_coordinates(const String &in_code, const TextureSample &in_sample, bool in_needs_level) const {
	if (in_sample.multiview_uv) {
		return "multiview_uv(" + in_code + ".xy)";
	}
	if (!in_sample.radiance) {
		return in_code;
	}
	// The sky radiance map is octahedral. A sample at an implicit level of detail shows its folds.
	const String folded = "vec3_to_oct_with_border(" + in_code + ", params.border_size)";
	return in_needs_level ? folded + ", 0.0" : folded;
}

// Screen and normal buffers hold encoded values, so a sample of them is converted back.
String ShaderCompiler::_adapt_sample(const String &in_code, const TextureSample &in_sample) const {
	String code = in_code;
	if (in_sample.screen && actions.apply_luminance_multiplier) {
		if (RS::get_singleton()->is_low_end()) {
			code = "(" + code + " / vec4(vec3(scene_data_block.data.luminance_multiplier), 1.0))";
		} else {
			code = "(" + code + " * vec4(vec3(sc_luminance_multiplier()), 1.0))";
		}
	}
	if (in_sample.normal_roughness) {
		code = "normal_roughness_compatibility(" + code + ")";
	}
	return code;
}

String ShaderCompiler::_dump_callee(SL::Operator in_op, const SL::VariableNode &in_callee) {
	if (in_op == SL::OP_STRUCT) {
		return _mkid(in_callee.name);
	}
	if (in_op == SL::OP_CONSTRUCT) {
		return String(in_callee.name);
	}
	_note_use_flag(in_callee.name);
	if (internal_functions.has(in_callee.name)) {
		return String(in_callee.name);
	}
	if (const String *renamed = actions.renames.getptr(in_callee.name)) {
		return *renamed;
	}
	return _mkid(in_callee.rname);
}

String ShaderCompiler::_dump_call(const SL::OperatorNode &in_call, int in_level, bool in_assigning) {
	RETURN_VALUE_IF(in_call.arguments[0]->type != SL::Node::NODE_TYPE_VARIABLE, String());
	const SL::VariableNode &callee = *static_cast<const SL::VariableNode *>(in_call.arguments[0]);
	const bool is_texture_call = in_call.op == SL::OP_CALL && texture_functions.has(callee.name);
	// textureSize and textureQueryLevels take no coordinates. These two and textureQueryLod return no texels.
	const bool takes_coordinates = callee.name != CACHED_NAME("textureSize") && callee.name != CACHED_NAME("textureQueryLevels");
	const bool returns_texels = takes_coordinates && callee.name != CACHED_NAME("textureQueryLod");
	const bool is_plain_sample = is_texture_call && callee.name == CACHED_NAME("texture");

	String name = _dump_callee(in_call.op, callee);
	String arguments;
	TextureSample sample;
	for (int i = 1; i < in_call.arguments.size(); i++) {
		arguments += i > 1 ? ", " : "";
		if (_is_out_parameter(callee, i - 1)) {
			_note_written_argument(in_call.arguments[i]);
		}
		const String argument = _dump_node_code(in_call.arguments[i], in_level, in_assigning);
		if (is_texture_call && i == 1) {
			arguments += _dump_sampled_texture(*in_call.arguments[i], argument, sample);
		} else if (i == 2 && takes_coordinates) {
			arguments += _dump_coordinates(argument, sample, is_plain_sample && in_call.arguments.size() == 3);
		} else {
			arguments += argument;
		}
	}

	if (is_plain_sample && sample.radiance && !sample.multiview_uv) {
		name = "textureLod";
	}
	const String code = name + "(" + arguments + ")";
	return returns_texels ? _adapt_sample(code, sample) : code;
}

String ShaderCompiler::_dump_operator(const SL::OperatorNode &in_node, int in_level, bool in_assigning, bool in_scoped) {
	const auto operand = [&](int in_index) {
		return _dump_node_code(in_node.arguments[in_index], in_level, in_assigning);
	};
	if (in_node.op >= SL::OP_ASSIGN && in_node.op <= SL::OP_ASSIGN_BIT_XOR) {
		const String target = _dump_node_code(in_node.arguments[0], in_level, true);
		return target + SL::get_operator_text(in_node.op) + operand(1);
	}

	switch (in_node.op) {
		case SL::OP_BIT_INVERT:
		case SL::OP_NEGATE:
		case SL::OP_NOT:
		case SL::OP_DECREMENT:
		case SL::OP_INCREMENT: {
			const String value = operand(0);
			// A second minus would read as a decrement.
			if (in_node.op == SL::OP_NEGATE && value.begins_with("-")) {
				return value;
			}
			return SL::get_operator_text(in_node.op) + value;
		}
		case SL::OP_POST_DECREMENT:
		case SL::OP_POST_INCREMENT:
			return operand(0) + SL::get_operator_text(in_node.op);
		case SL::OP_CALL:
		case SL::OP_STRUCT:
		case SL::OP_CONSTRUCT:
			return _dump_call(in_node, in_level, in_assigning);
		case SL::OP_INDEX: {
			const String base = operand(0);
			return base + "[" + operand(1) + "]";
		}
		case SL::OP_SELECT_IF: {
			const String condition = operand(0);
			const String if_true = operand(1);
			return "(" + condition + "?" + if_true + ":" + operand(2) + ")";
		}
		case SL::OP_EMPTY:
			return String();
		default: {
			const String left = operand(0);
			const String binary = left + " " + SL::get_operator_text(in_node.op) + " " + operand(1);
			return in_scoped ? "(" + binary + ")" : binary;
		}
	}
}

// The control flow that has no body of its own.
String ShaderCompiler::_dump_jump(const SL::ControlFlowNode &in_node, int in_level, bool in_assigning) {
	switch (in_node.flow_op) {
		case SL::FLOW_OP_RETURN:
			if (in_node.expressions.is_empty()) {
				return "return;";
			}
			return "return " + _dump_node_code(in_node.expressions[0], in_level, in_assigning) + ";";
		case SL::FLOW_OP_DISCARD:
			_note_use(CACHED_NAME("DISCARD"));
			return "discard;";
		case SL::FLOW_OP_CONTINUE:
			return "continue;";
		case SL::FLOW_OP_BREAK:
			return "break;";
		default:
			return String();
	}
}

String ShaderCompiler::_dump_control_flow(const SL::ControlFlowNode &in_node, int in_level, bool in_assigning) {
	const auto expression = [&](int in_index) {
		return _dump_node_code(in_node.expressions[in_index], in_level, in_assigning);
	};
	const auto body = [&](int in_index) {
		return _dump_node_code(in_node.blocks[in_index], in_level + 1, in_assigning);
	};
	const String tab = _mktab(in_level);

	String code;
	switch (in_node.flow_op) {
		case SL::FLOW_OP_IF:
			code = tab + "if (" + expression(0) + ")\n";
			code += body(0);
			if (in_node.blocks.size() == 2) {
				code += tab + "else\n";
				code += body(1);
			}
			return code;
		case SL::FLOW_OP_SWITCH:
			code = tab + "switch (" + expression(0) + ")\n";
			return code + body(0);
		case SL::FLOW_OP_CASE:
			code = tab + "case " + expression(0) + ":\n";
			return code + body(0);
		case SL::FLOW_OP_DEFAULT:
			return tab + "default:\n" + body(0);
		case SL::FLOW_OP_WHILE:
			code = tab + "while (" + expression(0) + ")\n";
			return code + body(0);
		case SL::FLOW_OP_DO:
			code = tab + "do" + body(0);
			return code + tab + "while (" + expression(0) + ");";
		case SL::FLOW_OP_FOR: {
			// The three parts of the header are parsed as blocks, as the body is.
			String header;
			for (int part = 0; part < 3; part++) {
				header += part > 0 ? ";" : "";
				header += _dump_node_code(in_node.blocks[part], in_level, in_assigning);
			}
			code = tab + "for (" + header + ")\n";
			return code + body(3);
		}
		default:
			return _dump_jump(in_node, in_level, in_assigning);
	}
}

String ShaderCompiler::_dump_node_code(const SL::Node *in_node, int in_level, bool in_assigning, bool in_scoped) {
	switch (in_node->type) {
		case SL::Node::NODE_TYPE_BLOCK:
			return _dump_block(*static_cast<const SL::BlockNode *>(in_node), in_level, in_assigning);
		case SL::Node::NODE_TYPE_VARIABLE:
			return _dump_variable(*static_cast<const SL::VariableNode *>(in_node), in_assigning);
		case SL::Node::NODE_TYPE_VARIABLE_DECLARATION:
			return _dump_declaration(*static_cast<const SL::VariableDeclarationNode *>(in_node), in_level, in_assigning);
		case SL::Node::NODE_TYPE_CONSTANT:
			return _dump_constant(*static_cast<const SL::ConstantNode *>(in_node), in_level, in_assigning);
		case SL::Node::NODE_TYPE_OPERATOR:
			return _dump_operator(*static_cast<const SL::OperatorNode *>(in_node), in_level, in_assigning, in_scoped);
		case SL::Node::NODE_TYPE_CONTROL_FLOW:
			return _dump_control_flow(*static_cast<const SL::ControlFlowNode *>(in_node), in_level, in_assigning);
		case SL::Node::NODE_TYPE_MEMBER:
			return _dump_member(*static_cast<const SL::MemberNode *>(in_node), in_level, in_assigning);
		case SL::Node::NODE_TYPE_ARRAY:
			return _dump_array(*static_cast<const SL::ArrayNode *>(in_node), in_level, in_assigning);
		case SL::Node::NODE_TYPE_ARRAY_CONSTRUCT: {
			const SL::ArrayConstructNode &array = *static_cast<const SL::ArrayConstructNode *>(in_node);
			const String type = _declared_type(array.datatype, array.struct_name) + _array_suffix(array.initializer.size());
			return type + "(" + _dump_list(array.initializer.span(), ", ", in_level, in_assigning) + ")";
		}
		case SL::Node::NODE_TYPE_SHADER:
		case SL::Node::NODE_TYPE_STRUCT:
		case SL::Node::NODE_TYPE_FUNCTION:
			// _write_shader() writes these.
			break;
	}
	return String();
}

ShaderLanguage::DataType ShaderCompiler::_get_global_shader_uniform_type(const StringName &in_name) {
	const RenderingSystemEnums::GlobalShaderParameterType type = RSG::material_storage->global_shader_parameter_get_type(in_name);
	return (SL::DataType)RS::global_shader_uniform_type_get_shader_datatype(type);
}

Error ShaderCompiler::compile(RenderingSystemEnums::ShaderMode in_mode, const String &in_code_arg, IdentifierActions *in_actions, const String &in_path, GeneratedCode &out_gen_code) {
	ShaderTypes *types = ShaderTypes::get_singleton();
	SL::ShaderCompileInfo info;
	info.functions = types->get_functions(in_mode);
	info.render_modes = types->get_modes(in_mode);
	info.stencil_modes = types->get_stencil_modes(in_mode);
	info.shader_types = types->get_types();
	info.global_shader_uniform_type_func = _get_global_shader_uniform_type;
	info.base_varying_index = actions.base_varying_index;

	const Error err = parser.compile(in_code_arg, info);
	if (err != OK) {
		_report_error(parser, in_code_arg, in_path);
		return err;
	}

	_clear_for_compile(out_gen_code);
	used_name_defines.clear();
	fragment_varyings.clear();
	shader = parser.get_shader();
	function = nullptr;
	current_func_name = StringName();
	requests = in_actions;
	output = &out_gen_code;
	_write_shader();
	return OK;
}

void ShaderCompiler::initialize(DefaultIdentifierActions in_actions) {
	actions = in_actions;

	List<String> builtins;
	SL::get_builtin_funcs(&builtins);
	for (const String &name : builtins) {
		internal_functions.insert(name);
	}
	for (const char *name : { "texture", "textureProj", "textureLod", "textureProjLod", "textureGrad", "textureProjGrad", "textureGather", "textureSize", "textureQueryLod", "textureQueryLevels", "texelFetch" }) {
		texture_functions.insert(name);
	}
}

ShaderCompiler::ShaderCompiler() {
}
