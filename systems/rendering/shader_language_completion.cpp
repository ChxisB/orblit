/**************************************************************************/
/*  shader_language_completion.cpp                                        */

#include "systems/rendering/shader_language.h"

#ifdef TOOLS_ENABLED

#include "systems/rendering/rendering_system.h"
#include "systems/rendering/shader_completion_context.h"
#include "systems/rendering/shader_types.h"

/* Code completion for the shader editor. The parser runs over the text up to the cursor and records in the completion fields what stands at the cursor. These functions read those fields and list the options that fit. */

Error ShaderLanguage::complete(const String &in_code_arg, const ShaderCompileInfo &in_info, List<EditorLanguage::CompletionOption> *out_options, String &out_call_hint) {
	clear();
	is_shader_inc = in_info.is_include;

	code = in_code_arg;
	varying_function_names = in_info.varying_function_names;

	nodes = nullptr;
	global_shader_uniform_get_type_func = in_info.global_shader_uniform_type_func;

	shader = alloc_node<ShaderNode>();
	_parse_shader(in_info.functions, in_info.render_modes, in_info.stencil_modes, in_info.shader_types);

	_complete_context_keywords(out_options);

	switch (completion_type) {
		case COMPLETION_NONE:
			return OK;
		case COMPLETION_SHADER_TYPE:
			for (const String &shader_type : in_info.shader_types) {
				out_options->push_back(EditorLanguage::CompletionOption(shader_type, EditorLanguage::CompletionKind::PLAIN_TEXT));
			}
			return OK;
		case COMPLETION_RENDER_MODE:
			_complete_render_modes(in_info, out_options);
			return OK;
		case COMPLETION_STENCIL_MODE:
			_complete_stencil_modes(in_info, out_options);
			return OK;
		case COMPLETION_STRUCT:
			_complete_struct_members(out_options);
			return OK;
		case COMPLETION_MAIN_FUNCTION:
			_complete_main_functions(in_info, out_options);
			return OK;
		case COMPLETION_IDENTIFIER:
		case COMPLETION_FUNCTION_CALL:
			_complete_names(in_info, out_options);
			return OK;
		case COMPLETION_CALL_ARGUMENTS:
			_complete_call_hint(out_call_hint);
			return OK;
		case COMPLETION_INDEX:
			_complete_swizzle(out_options);
			return ERR_PARSE_ERROR;
		case COMPLETION_HINT:
			_complete_uniform_hints(out_options);
			return ERR_PARSE_ERROR;
	}
	return ERR_PARSE_ERROR;
}

/* Offers the keywords that the parser accepts at the cursor. The keyword list ends with the entries that carry no flags. Those are the hint keywords, which the hint completion offers. */
void ShaderLanguage::_complete_context_keywords(List<EditorLanguage::CompletionOption> *out_options) const {
	if (keyword_completion_context == CF_UNSPECIFIED) {
		return;
	}
	for (const KeyWord *keyword = keyword_list; keyword->flags != CF_UNSPECIFIED; keyword++) {
		if (!(keyword->flags & keyword_completion_context)) {
			continue;
		}
		if (keyword->excluded_shader_types.has(shader_type_identifier) || keyword->excluded_functions.has(current_function)) {
			continue;
		}
		out_options->push_back(EditorLanguage::CompletionOption(keyword->text, EditorLanguage::CompletionKind::KEYWORD));
	}
}

void ShaderLanguage::_complete_render_modes(const ShaderCompileInfo &in_info, List<EditorLanguage::CompletionOption> *out_options) {
	if (!is_shader_inc) {
		_add_mode_options(in_info.render_modes, shader->render_modes, out_options);
		return;
	}
	// An include file may be used by any shader type, so every type's modes are offered.
	for (int i = 0; i < RenderingSystemEnums::SHADER_MAX; i++) {
		_add_mode_options(ShaderTypes::get_singleton()->get_modes(RenderingSystemEnums::ShaderMode(i)), shader->render_modes, out_options);
	}
}

void ShaderLanguage::_complete_stencil_modes(const ShaderCompileInfo &in_info, List<EditorLanguage::CompletionOption> *out_options) {
	if (!is_shader_inc) {
		_add_mode_options(in_info.stencil_modes, shader->stencil_modes, out_options);
		return;
	}
	for (int i = 0; i < RenderingSystemEnums::SHADER_MAX; i++) {
		_add_mode_options(ShaderTypes::get_singleton()->get_stencil_modes(RenderingSystemEnums::ShaderMode(i)), shader->stencil_modes, out_options);
	}
}

/* A mode with options is offered as one entry for each option, unless the shader already sets one of them. A mode without options is offered unless the shader already sets it. */
void ShaderLanguage::_add_mode_options(const Vector<ModeInfo> &in_modes, const Vector<StringName> &in_defined, List<EditorLanguage::CompletionOption> *out_options) {
	for (const ModeInfo &mode : in_modes) {
		const String name = String(mode.name);
		if (mode.options.is_empty()) {
			if (!in_defined.has(name)) {
				out_options->push_back(EditorLanguage::CompletionOption(name, EditorLanguage::CompletionKind::PLAIN_TEXT));
			}
			continue;
		}

		bool is_set = false;
		for (const StringName &option : mode.options) {
			if (in_defined.has(name + "_" + String(option))) {
				is_set = true;
			}
		}
		if (is_set) {
			continue;
		}
		for (const StringName &option : mode.options) {
			out_options->push_back(EditorLanguage::CompletionOption(name + "_" + String(option), EditorLanguage::CompletionKind::PLAIN_TEXT));
		}
	}
}

void ShaderLanguage::_complete_struct_members(List<EditorLanguage::CompletionOption> *out_options) {
	if (!shader->structs.has(completion_struct)) {
		return;
	}
	for (const MemberNode *member : shader->structs[completion_struct].shader_struct->members) {
		out_options->push_back(EditorLanguage::CompletionOption(member->name, EditorLanguage::CompletionKind::MEMBER_VARIABLE));
	}
}

/* Offers the entry functions of the shader type that the shader has not defined yet. */
void ShaderLanguage::_complete_main_functions(const ShaderCompileInfo &in_info, List<EditorLanguage::CompletionOption> *out_options) {
	for (const KeyValue<StringName, FunctionInfo> &function : in_info.functions) {
		if (function.value.main_function && !_is_function_defined(function.key)) {
			out_options->push_back(EditorLanguage::CompletionOption(function.key, EditorLanguage::CompletionKind::FUNCTION));
		}
	}
}

bool ShaderLanguage::_is_function_defined(const StringName &in_name) const {
	for (const ShaderNode::Function &function : shader->vfunctions) {
		if (function.name == in_name) {
			return true;
		}
	}
	return false;
}

/* Names that can start an expression: variables, constants, uniforms, varyings, built-in values and functions. After a dot on an array only the array methods are offered. */
void ShaderLanguage::_complete_names(const ShaderCompileInfo &in_info, List<EditorLanguage::CompletionOption> *out_options) {
	const bool includes_values = completion_type == COMPLETION_IDENTIFIER;
	CompletionMatches matches;

	if (completion_class == TAG_GLOBAL) {
		StringName current;
		_collect_scope_names(includes_values, matches, current);
		if (includes_values) {
			_collect_global_names(in_info, current, matches);
		}
		_collect_function_names(current, matches);
	} else {
		_collect_array_method_names(matches);
	}

	for (const KeyValue<String, EditorLanguage::CompletionKind> &match : matches) {
		EditorLanguage::CompletionOption option(match.key, match.value);
		if (match.value == EditorLanguage::CompletionKind::FUNCTION) {
			option.insert_text += "(";
		}
		out_options->push_back(option);
	}
}

/* Walks out from the block at the cursor. Gives the variables declared above the cursor and the parameters of the function around it. Returns that function's name, which is not offered as a call inside itself. */
void ShaderLanguage::_collect_scope_names(bool in_include_values, CompletionMatches &io_matches, StringName &out_function) const {
	for (const BlockNode *block = completion_block; block; block = block->parent_block) {
		if (in_include_values) {
			for (const KeyValue<StringName, BlockNode::Variable> &variable : block->variables) {
				if (variable.value.line < completion_line) {
					io_matches.insert(variable.key, EditorLanguage::CompletionKind::VARIABLE);
				}
			}
		}
		if (!block->parent_function) {
			continue;
		}
		if (in_include_values) {
			for (const FunctionNode::Argument &parameter : block->parent_function->arguments) {
				io_matches.insert(parameter.name, EditorLanguage::CompletionKind::VARIABLE);
			}
		}
		out_function = block->parent_function->name;
	}
}

/* The built-in values of the shader type or, in an include file, of every shader type, then the constants, varyings and uniforms the shader declares. */
void ShaderLanguage::_collect_global_names(const ShaderCompileInfo &in_info, const StringName &in_function, CompletionMatches &io_matches) const {
	if (is_shader_inc) {
		for (int i = 0; i < RenderingSystemEnums::SHADER_MAX; i++) {
			_collect_builtin_names(ShaderTypes::get_singleton()->get_functions(RenderingSystemEnums::ShaderMode(i)), in_function, io_matches);
		}
	} else {
		_collect_builtin_names(in_info.functions, in_function, io_matches);
	}

	for (const KeyValue<StringName, ShaderNode::Constant> &constant : shader->constants) {
		io_matches.insert(constant.key, EditorLanguage::CompletionKind::CONSTANT);
	}
	for (const KeyValue<StringName, ShaderNode::Varying> &varying : shader->varyings) {
		io_matches.insert(varying.key, EditorLanguage::CompletionKind::VARIABLE);
	}
	for (const KeyValue<StringName, ShaderNode::Uniform> &uniform : shader->uniforms) {
		io_matches.insert(uniform.key, EditorLanguage::CompletionKind::MEMBER_VARIABLE);
	}
}

/* The built-in values that every function sees, the shader type's constants and the values of the function at the cursor. */
void ShaderLanguage::_collect_builtin_names(const HashMap<StringName, FunctionInfo> &in_functions, const StringName &in_function, CompletionMatches &io_matches) const {
	const StringName groups[] = { "global", "constants", in_function };
	for (const StringName &group : groups) {
		if (group == StringName() || !in_functions.has(group)) {
			continue;
		}
		for (const KeyValue<StringName, BuiltInInfo> &builtin : in_functions[group].built_ins) {
			io_matches.insert(builtin.key, builtin.value.constant ? EditorLanguage::CompletionKind::CONSTANT : EditorLanguage::CompletionKind::MEMBER_VARIABLE);
		}
	}
}

/* Functions of the shader, the stage functions and the built-in functions that the function at the cursor may call. */
void ShaderLanguage::_collect_function_names(const StringName &in_function, CompletionMatches &io_matches) const {
	for (const ShaderNode::Function &function : shader->vfunctions) {
		if (function.callable && function.name != in_function) {
			io_matches.insert(String(function.rname), EditorLanguage::CompletionKind::FUNCTION);
		}
	}

	if (stages) {
		// Stage functions can be used in custom functions as well, so all stages are searched.
		for (const KeyValue<StringName, FunctionInfo> &stage : *stages) {
			for (const KeyValue<StringName, StageFunctionInfo> &stage_function : stage.value.stage_functions) {
				if (stage_function.value.skip_function == in_function && stages->has(in_function)) {
					continue;
				}
				io_matches.insert(String(stage_function.key), EditorLanguage::CompletionKind::FUNCTION);
			}
		}
	}

	const bool low_end = RenderingSystem::get_singleton()->is_low_end();
	for (int i = 0; builtin_func_defs[i].name; i++) {
		if ((low_end && builtin_func_defs[i].high_end) || _check_restricted_func(builtin_func_defs[i].name, in_function)) {
			continue;
		}
		io_matches.insert(String(builtin_func_defs[i].name), EditorLanguage::CompletionKind::FUNCTION);
	}
}

/* The methods of the array that the cursor follows, such as length. */
void ShaderLanguage::_collect_array_method_names(CompletionMatches &io_matches) const {
	const bool low_end = RenderingSystem::get_singleton()->is_low_end();
	for (int i = 0; builtin_func_defs[i].name; i++) {
		if (low_end && builtin_func_defs[i].high_end) {
			continue;
		}
		if (builtin_func_defs[i].tag == completion_class) {
			io_matches.insert(String(builtin_func_defs[i].name), EditorLanguage::CompletionKind::FUNCTION);
		}
	}
}

/* The call hint lists the signatures of the function being called, one on each line, with the argument at the cursor between two 0xFFFF marks. A function of the shader wins over a stage function, and a stage function over a built-in. */
void ShaderLanguage::_complete_call_hint(String &out_call_hint) {
	String hint;
	if (!_describe_user_function_call(hint) && !_describe_stage_function_call(hint)) {
		_describe_builtin_function_call(_get_outermost_function_name(completion_block), hint);
	}
	out_call_hint = hint;
}

/* Adds the signatures of the overloads. Returns true when the shader holds a function of that name. */
bool ShaderLanguage::_describe_user_function_call(String &io_hint) {
	int overload_index = 0;
	for (const ShaderNode::Function &function : shader->vfunctions) {
		if (!function.callable || function.rname != completion_function) {
			continue;
		}
		io_hint += _describe_function(function);
		if (overload_index >= function_overload_count[function.rname]) {
			return true;
		}
		overload_index++;
		io_hint += "\n";
	}
	return false;
}

String ShaderLanguage::_describe_function(const ShaderNode::Function &in_function) const {
	const FunctionNode *function = in_function.function;
	String signature = function->return_type == TYPE_STRUCT ? String(function->return_struct_name) : get_datatype_name(function->return_type);
	if (function->return_array_size > 0) {
		signature += "[" + itos(function->return_array_size) + "]";
	}

	Vector<String> parameters;
	for (const FunctionNode::Argument &argument : function->arguments) {
		String text;
		if (argument.is_const) {
			text += "const ";
		}
		if (argument.qualifier == ArgumentQualifier::ARGUMENT_QUALIFIER_OUT) {
			text += "out ";
		} else if (argument.qualifier == ArgumentQualifier::ARGUMENT_QUALIFIER_INOUT) {
			text += "inout ";
		}
		text += (argument.type == TYPE_STRUCT ? String(argument.struct_name) : get_datatype_name(argument.type)) + " " + argument.name;
		if (argument.array_size > 0) {
			text += "[" + itos(argument.array_size) + "]";
		}
		parameters.push_back(text);
	}
	return signature + " " + in_function.rname + "(" + _format_argument_list(parameters);
}

/* Adds the signature of a stage function. Returns true when a stage function has the name. */
bool ShaderLanguage::_describe_stage_function_call(String &io_hint) const {
	if (!stages) {
		return false;
	}
	// Stage functions can be used in custom functions as well, so all stages are searched.
	for (const KeyValue<StringName, FunctionInfo> &stage : *stages) {
		for (const KeyValue<StringName, StageFunctionInfo> &function : stage.value.stage_functions) {
			if (completion_function != function.key) {
				continue;
			}
			Vector<String> parameters;
			for (const StageFunctionInfo::Argument &argument : function.value.arguments) {
				parameters.push_back(get_datatype_name(argument.type) + " " + argument.name);
			}
			io_hint += get_datatype_name(function.value.return_type) + " " + function.key + "(" + _format_argument_list(parameters);
			return true;
		}
	}
	return false;
}

/* Adds the signature of each built-in function of the name that the function at the cursor may call. */
void ShaderLanguage::_describe_builtin_function_call(const StringName &in_block_function, String &io_hint) const {
	const bool low_end = RenderingSystem::get_singleton()->is_low_end();
	for (int i = 0; builtin_func_defs[i].name; i++) {
		const BuiltinFuncDef &builtin = builtin_func_defs[i];
		if ((low_end && builtin.high_end) || _check_restricted_func(builtin.name, in_block_function)) {
			continue;
		}
		if (completion_function != builtin.name || builtin.tag != completion_class) {
			continue;
		}

		const HashSet<int> out_arguments = _get_out_argument_indices(builtin.name);
		Vector<String> parameters;
		for (int j = 0; j < BuiltinFuncDef::MAX_ARGS - 1 && builtin.args[j] != TYPE_VOID; j++) {
			String text = (out_arguments.has(j) ? "out " : "") + get_datatype_name(builtin.args[j]);
			const String name = String(builtin.args_names[j]);
			if (!name.is_empty()) {
				text += " " + name;
			}
			parameters.push_back(text);
		}

		if (!io_hint.is_empty()) {
			io_hint += "\n";
		}
		io_hint += get_datatype_name(builtin.rettype) + " " + builtin.name + "(" + _format_argument_list(parameters);
	}
}

/* The positions of the arguments that a built-in function writes. */
HashSet<int> ShaderLanguage::_get_out_argument_indices(const char *in_function) const {
	HashSet<int> indices;
	for (int i = 0; builtin_func_out_args[i].name != nullptr; i++) {
		if (strcmp(builtin_func_out_args[i].name, in_function) != 0) {
			continue;
		}
		for (int j = 0; j < BuiltinFuncOutArgs::MAX_ARGS && builtin_func_out_args[i].arguments[j] != -1; j++) {
			indices.insert(builtin_func_out_args[i].arguments[j]);
		}
		break;
	}
	return indices;
}

/* The arguments of a signature and the closing parenthesis. The argument at the cursor sits between two 0xFFFF marks, which the editor shows in bold. */
String ShaderLanguage::_format_argument_list(const Vector<String> &in_arguments) const {
	String list;
	for (int i = 0; i < in_arguments.size(); i++) {
		const String mark = i == completion_argument ? String::chr(0xFFFF) : String();
		list += (i > 0 ? ", " : " ") + mark + in_arguments[i] + mark;
	}
	if (!in_arguments.is_empty()) {
		list += " ";
	}
	return list + ")";
}

/* The letters that can follow a dot on a vector: three names for each component. */
void ShaderLanguage::_complete_swizzle(List<EditorLanguage::CompletionOption> *out_options) const {
	static const char *const axis_colors[] = { "axis_x_color", "axis_y_color", "axis_z_color", "axis_w_color" };
	const int size = _get_vector_size(completion_base);
	for (int i = 0; i < size; i++) {
		for (int set = 0; set < swizzle_set_count; set++) {
			out_options->push_back(EditorLanguage::CompletionOption(String::chr(swizzle_sets[set][i]), EditorLanguage::CompletionKind::PLAIN_TEXT, EditorLanguage::CompletionLocation::OTHER, axis_colors[i]));
		}
	}
}

/* The hints that fit the type of the uniform being declared. A hint is offered only while none is set. */
void ShaderLanguage::_complete_uniform_hints(List<EditorLanguage::CompletionOption> *out_options) const {
	if (completion_base == TYPE_VEC3 || completion_base == TYPE_VEC4) {
		_complete_color_hints(out_options);
	} else if ((completion_base == TYPE_INT || completion_base == TYPE_FLOAT) && !completion_base_array) {
		_complete_scalar_hints(out_options);
	} else if (int(completion_base) > int(TYPE_MAT4) && int(completion_base) < int(TYPE_STRUCT)) {
		_complete_texture_hints(out_options);
	}

	if (!completion_base_array && !current_uniform_instance_index_defined) {
		EditorLanguage::CompletionOption option("instance_index", EditorLanguage::CompletionKind::PLAIN_TEXT);
		option.insert_text = "instance_index(0)";
		out_options->push_back(option);
	}
	if (current_property_usage & PROPERTY_USAGE_STORAGE) {
		out_options->push_back({ "no_storage", EditorLanguage::CompletionKind::PLAIN_TEXT });
	}
	if (current_property_usage & PROPERTY_USAGE_EDITOR) {
		out_options->push_back({ "no_editor", EditorLanguage::CompletionKind::PLAIN_TEXT });
	}
}

void ShaderLanguage::_complete_color_hints(List<EditorLanguage::CompletionOption> *out_options) const {
	if (current_uniform_hint != ShaderNode::Uniform::HINT_NONE) {
		return;
	}
	out_options->push_back(EditorLanguage::CompletionOption("source_color", EditorLanguage::CompletionKind::PLAIN_TEXT));
	out_options->push_back({ "color_conversion_disabled", EditorLanguage::CompletionKind::PLAIN_TEXT });
}

/* Range and enum hints are offered with an example in their brackets. */
void ShaderLanguage::_complete_scalar_hints(List<EditorLanguage::CompletionOption> *out_options) const {
	if (current_uniform_hint != ShaderNode::Uniform::HINT_NONE) {
		return;
	}
	Vector<String> examples;
	if (completion_base == TYPE_INT) {
		examples.push_back("hint_range(0, 100, 1)");
		examples.push_back("hint_enum(\"Zero\", \"One\", \"Two\")");
	} else {
		examples.push_back("hint_range(0.0, 1.0, 0.1)");
	}

	for (const String &example : examples) {
		EditorLanguage::CompletionOption option(example.substr(0, example.find_char(char32_t('('))), EditorLanguage::CompletionKind::PLAIN_TEXT);
		option.insert_text = example;
		out_options->push_back(option);
	}
}

void ShaderLanguage::_complete_texture_hints(List<EditorLanguage::CompletionOption> *out_options) const {
	static const char *const filters[] = {
		"filter_linear", "filter_linear_mipmap", "filter_linear_mipmap_anisotropic",
		"filter_nearest", "filter_nearest_mipmap", "filter_nearest_mipmap_anisotropic"
	};
	static const char *const repeats[] = { "repeat_enable", "repeat_disable" };
	static const char *const texture_hints[] = {
		"hint_anisotropy", "hint_default_black", "hint_default_white", "hint_default_transparent",
		"hint_normal", "hint_roughness_a", "hint_roughness_b", "hint_roughness_g", "hint_roughness_gray",
		"hint_roughness_normal", "hint_roughness_r", "hint_screen_texture", "hint_normal_roughness_texture",
		"hint_depth_texture", "hint_blit_source0", "hint_blit_source1", "hint_blit_source2", "hint_blit_source3"
	};

	Vector<String> names;
	if (current_uniform_filter == FILTER_DEFAULT) {
		for (const char *filter : filters) {
			names.push_back(filter);
		}
	}
	if (current_uniform_repeat == REPEAT_DEFAULT) {
		for (const char *repeat : repeats) {
			names.push_back(repeat);
		}
	}
	if (current_uniform_hint == ShaderNode::Uniform::HINT_NONE) {
		// A texture array takes no hint that names a kind of texture.
		if (!completion_base_array) {
			for (const char *hint : texture_hints) {
				names.push_back(hint);
			}
		}
		names.push_back("source_color");
	}

	for (const String &name : names) {
		out_options->push_back(EditorLanguage::CompletionOption(name, EditorLanguage::CompletionKind::PLAIN_TEXT));
	}
}

#endif // TOOLS_ENABLED
