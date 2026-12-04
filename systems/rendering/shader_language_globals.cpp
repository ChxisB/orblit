/**************************************************************************/
/*  shader_language_globals.cpp                                           */

#include "systems/rendering/rendering_system_globals.h"
#include "systems/rendering/shader_completion_context.h"
#include "systems/rendering/shader_language.h"

/* The top level of a shader: the shader type line, render and stencil modes, structs, uniform groups and the hand-off to uniforms, constants and functions. */

Error ShaderLanguage::_parse_shader(const HashMap<StringName, FunctionInfo> &in_functions, const Vector<ModeInfo> &in_render_modes, const Vector<ModeInfo> &in_stencil_modes, const HashSet<String> &in_shader_types) {
	if (!is_shader_inc) {
		RETURN_IF_ERROR(_parse_shader_type(in_shader_types));
	}

#ifdef DEBUG_ENABLED
	keyword_completion_context = CF_GLOBAL_SPACE;
#endif // DEBUG_ENABLED
	Token tk = _get_token();

	stages = &in_functions;
	is_discard_supported = shader_type_identifier == "canvas_item" || shader_type_identifier == "spatial" || shader_type_identifier == StringName();
	is_supported_frag_only_funcs = is_discard_supported || shader_type_identifier == "sky" || shader_type_identifier == StringName();

	GlobalScope scope = { in_functions, in_render_modes, in_stencil_modes, in_functions.has("constants") ? in_functions["constants"] : FunctionInfo() };
#ifdef DEBUG_ENABLED
	scope.check_device_limit_warnings = _is_warning_enabled(ShaderWarning::DEVICE_LIMIT_EXCEEDED_FLAG);
#endif // DEBUG_ENABLED

	while (tk.type != TK_EOF) {
		RETURN_IF_ERROR(_parse_global_declaration(scope, tk));
		tk = _get_token();
	}

	RETURN_IF_ERROR(_check_varyings());
#ifdef DEBUG_ENABLED
	if (scope.check_device_limit_warnings && scope.uniform_buffer_exceeded_line != -1) {
		_add_warning(ShaderWarning::DEVICE_LIMIT_EXCEEDED, scope.uniform_buffer_exceeded_line, RTR("uniform buffer"), { scope.uniform_buffer_size, scope.max_uniform_buffer_size });
	}
#endif // DEBUG_ENABLED
	return OK;
}

/* Reads `shader_type name;` and stores the name. An included file has no such line. */
Error ShaderLanguage::_parse_shader_type(const HashSet<String> &in_shader_types) {
#ifdef DEBUG_ENABLED
	keyword_completion_context = CF_SHADER_TYPE;
#endif // DEBUG_ENABLED
	if (_get_token().type != TK_SHADER_TYPE) {
		_set_error(vformat(RTR("Expected '%s' at the beginning of shader. Valid types are: %s."), "shader_type", _get_shader_type_list(in_shader_types)));
		return ERR_PARSE_ERROR;
	}
#ifdef DEBUG_ENABLED
	keyword_completion_context = CF_UNSPECIFIED;
#endif // DEBUG_ENABLED

	_get_completable_identifier(nullptr, COMPLETION_SHADER_TYPE, shader_type_identifier);
	if (shader_type_identifier == StringName()) {
		_set_error(vformat(RTR("Expected an identifier after '%s', indicating the type of shader. Valid types are: %s."), "shader_type", _get_shader_type_list(in_shader_types)));
		return ERR_PARSE_ERROR;
	}
	if (!in_shader_types.has(shader_type_identifier)) {
		_set_error(vformat(RTR("Invalid shader type. Valid types are: %s"), _get_shader_type_list(in_shader_types)));
		return ERR_PARSE_ERROR;
	}

	const TkPos before_semicolon = _get_tkpos();
	if (_get_token().type != TK_SEMICOLON) {
		_set_tkpos(before_semicolon);
		_set_expected_after_error(";", "shader_type " + String(shader_type_identifier));
		return ERR_PARSE_ERROR;
	}
	return OK;
}

/* Reads one top-level declaration that starts with the given token. */
Error ShaderLanguage::_parse_global_declaration(GlobalScope &io_scope, const Token &in_token) {
	switch (in_token.type) {
		case TK_RENDER_MODE:
			return _parse_render_mode_list(io_scope);
		case TK_STENCIL_MODE:
			return _parse_stencil_mode_list(io_scope);
		case TK_STRUCT:
			return _parse_struct(io_scope);
		case TK_GLOBAL:
		case TK_INSTANCE:
		case TK_UNIFORM:
		case TK_VARYING:
			return _parse_uniform_or_varying(io_scope, in_token);
		case TK_UNIFORM_GROUP:
			return _parse_uniform_group();
		case TK_SHADER_TYPE:
			_set_error(RTR("Shader type is already defined."));
			return ERR_PARSE_ERROR;
		default:
			return _parse_constant_or_function(io_scope, in_token);
	}
}

/* After a mode, a comma asks for another one and a semicolon ends the list. */
Error ShaderLanguage::_read_mode_list_separator(bool &out_finished) {
	const Token tk = _get_token();
	out_finished = tk.type == TK_SEMICOLON;
	if (!out_finished && tk.type != TK_COMMA) {
		_set_error(vformat(RTR("Unexpected token: '%s'."), get_token_text(tk)));
		return ERR_PARSE_ERROR;
	}
	return OK;
}

Error ShaderLanguage::_parse_render_mode_list(GlobalScope &io_scope) {
#ifdef DEBUG_ENABLED
	keyword_completion_context = CF_UNSPECIFIED;
#endif // DEBUG_ENABLED
	bool finished = false;
	while (!finished) {
		RETURN_IF_ERROR(_parse_shader_mode(false, io_scope.render_modes, io_scope.defined_render_modes));
		RETURN_IF_ERROR(_read_mode_list_separator(finished));
	}
#ifdef DEBUG_ENABLED
	keyword_completion_context = CF_GLOBAL_SPACE;
#endif // DEBUG_ENABLED
	return OK;
}

/* A stencil mode list may also hold one reference value, such as `stencil_mode read, 4;`. */
Error ShaderLanguage::_parse_stencil_mode_list(GlobalScope &io_scope) {
#ifdef DEBUG_ENABLED
	keyword_completion_context = CF_UNSPECIFIED;
#endif // DEBUG_ENABLED
	bool finished = false;
	while (!finished) {
		const TkPos pos = _get_tkpos();
		const Token tk = _get_token();
		if (tk.is_integer_constant()) {
			RETURN_IF_ERROR(_set_stencil_reference(static_cast<int>(tk.constant)));
		} else {
			_set_tkpos(pos);
			RETURN_IF_ERROR(_parse_shader_mode(true, io_scope.stencil_modes, io_scope.defined_stencil_modes));
		}
		RETURN_IF_ERROR(_read_mode_list_separator(finished));
	}
#ifdef DEBUG_ENABLED
	keyword_completion_context = CF_GLOBAL_SPACE;
#endif // DEBUG_ENABLED
	return OK;
}

Error ShaderLanguage::_set_stencil_reference(int in_value) {
	if (shader->stencil_reference != -1) {
		_set_error(vformat(RTR("Duplicated stencil mode reference value: '%s'."), in_value));
		return ERR_PARSE_ERROR;
	}
	if (in_value < 0) {
		_set_error(vformat(RTR("Stencil mode reference value cannot be negative: '%s'."), in_value));
		return ERR_PARSE_ERROR;
	}
	if (in_value > 255) {
		_set_error(vformat(RTR("Stencil mode reference value cannot be greater than 255: '%s'."), in_value));
		return ERR_PARSE_ERROR;
	}
	shader->stencil_reference = in_value;
	return OK;
}

Error ShaderLanguage::_parse_struct(GlobalScope &io_scope) {
#ifdef DEBUG_ENABLED
	keyword_completion_context = CF_UNSPECIFIED;
#endif // DEBUG_ENABLED
	ShaderNode::Struct declared;
	RETURN_IF_ERROR(_parse_struct_head(declared));

	StructNode *node = alloc_node<StructNode>();
	declared.shader_struct = node;
	RETURN_IF_ERROR(_parse_struct_members(io_scope, node));

#ifdef DEBUG_ENABLED
	keyword_completion_context = CF_UNSPECIFIED;
#endif // DEBUG_ENABLED
	RETURN_IF_ERROR(_expect_token(TK_SEMICOLON, ";"));
#ifdef DEBUG_ENABLED
	keyword_completion_context = CF_GLOBAL_SPACE;
#endif // DEBUG_ENABLED

	shader->structs[declared.name] = declared;
	shader->vstructs.push_back(declared); // The order of structs matters to the generated code.
#ifdef DEBUG_ENABLED
	if (_is_warning_enabled(ShaderWarning::UNUSED_STRUCT_FLAG)) {
		used_structs.insert(declared.name, Usage(tk_line));
	}
#endif // DEBUG_ENABLED
	return OK;
}

/* Reads `name {` after the struct keyword. */
Error ShaderLanguage::_parse_struct_head(ShaderNode::Struct &out_struct) {
	Token tk = _get_token();
	if (tk.type != TK_IDENTIFIER) {
		_set_error(RTR("Expected a struct identifier."));
		return ERR_PARSE_ERROR;
	}

	out_struct.name = tk.text;
	if (shader->functions.has(out_struct.name) || shader->constants.has(out_struct.name) || shader->structs.has(out_struct.name)) {
		_set_redefinition_error(String(out_struct.name));
		return ERR_PARSE_ERROR;
	}
	return _expect_token(TK_CURLY_BRACKET_OPEN, "{");
}

/* Reads the member groups up to the closing brace. Every member name must be unique in the struct. */
Error ShaderLanguage::_parse_struct_members(const GlobalScope &in_scope, StructNode *io_struct) {
	HashSet<String> member_names;
	while (true) {
#ifdef DEBUG_ENABLED
		keyword_completion_context = CF_DATATYPE | CF_PRECISION_MODIFIER;
#endif // DEBUG_ENABLED
		const Token tk = _get_token();
		if (tk.type == TK_CURLY_BRACKET_CLOSE) {
			break;
		}
		RETURN_IF_ERROR(_parse_struct_member_group(in_scope, tk, io_struct, member_names));
	}

	if (io_struct->members.is_empty()) {
		_set_error(RTR("Empty structs are not allowed."));
		return ERR_PARSE_ERROR;
	}
	return OK;
}

/* Reads `highp vec3 a, b[2];` inside a struct. The first token is already read. */
Error ShaderLanguage::_parse_struct_member_group(const GlobalScope &in_scope, const Token &in_token, StructNode *io_struct, HashSet<String> &io_names) {
	if (in_token.type == TK_STRUCT) {
		_set_error(RTR("Nested structs are not allowed."));
		return ERR_PARSE_ERROR;
	}

	Token tk = in_token;
	StructMemberType member_type;
	if (is_token_precision(tk.type)) {
		member_type.precision = get_token_precision(tk.type);
		tk = _get_token();
#ifdef DEBUG_ENABLED
		keyword_completion_context ^= CF_PRECISION_MODIFIER;
#endif // DEBUG_ENABLED
	}

	const bool is_struct_type = shader->structs.has(tk.text);
	if (is_struct_type) {
		member_type.struct_name = tk.text;
#ifdef DEBUG_ENABLED
		_mark_struct_used(member_type.struct_name);
#endif // DEBUG_ENABLED
	}
	if (!is_token_datatype(tk.type) && !is_struct_type) {
		_set_error(RTR("Expected data type."));
		return ERR_PARSE_ERROR;
	}

	member_type.type = is_struct_type ? TYPE_STRUCT : get_token_datatype(tk.type);
	if (member_type.precision != PRECISION_DEFAULT && _validate_precision(member_type.type, member_type.precision) != OK) {
		return ERR_PARSE_ERROR;
	}
	if (member_type.type == TYPE_VOID || is_sampler_type(member_type.type)) {
		_set_error(vformat(RTR("A '%s' data type is not allowed here."), get_datatype_name(member_type.type)));
		return ERR_PARSE_ERROR;
	}
#ifdef DEBUG_ENABLED
	keyword_completion_context = CF_UNSPECIFIED;
#endif // DEBUG_ENABLED

	return _parse_struct_member_names(in_scope, member_type, io_struct, io_names);
}

/* Reads the names after the member type. An array size may follow the type, as in `float[2] a, b;`, or a name. */
Error ShaderLanguage::_parse_struct_member_names(const GlobalScope &in_scope, const StructMemberType &in_type, StructNode *io_struct, HashSet<String> &io_names) {
	bool first_name = true;
	bool fixed_array_size = false;
	int array_size = 0;
	Token tk;

	do {
		tk = _get_token();
		if (first_name) {
			first_name = false;
			if (tk.type != TK_IDENTIFIER && tk.type != TK_BRACKET_OPEN) {
				_set_error(RTR("Expected an identifier or '['."));
				return ERR_PARSE_ERROR;
			}
			if (tk.type == TK_BRACKET_OPEN) {
				RETURN_IF_ERROR(_parse_array_size(nullptr, in_scope.constants, true, nullptr, &array_size, nullptr));
				fixed_array_size = true;
				tk = _get_token();
			}
		}
		if (tk.type != TK_IDENTIFIER) {
			_set_error(RTR("Expected an identifier."));
			return ERR_PARSE_ERROR;
		}

		MemberNode *member = alloc_node<MemberNode>();
		member->precision = in_type.precision;
		member->datatype = in_type.type;
		member->struct_name = in_type.struct_name;
		member->name = tk.text;
		member->array_size = array_size;
		if (io_names.has(member->name)) {
			_set_redefinition_error(String(member->name));
			return ERR_PARSE_ERROR;
		}
		io_names.insert(member->name);

		tk = _get_token();
		if (tk.type == TK_BRACKET_OPEN) {
			RETURN_IF_ERROR(_parse_array_size(nullptr, in_scope.constants, true, nullptr, &member->array_size, nullptr));
			tk = _get_token();
		}
		if (!fixed_array_size) {
			array_size = 0;
		}
		if (tk.type != TK_SEMICOLON && tk.type != TK_COMMA) {
			_set_expected_error(",", ";");
			return ERR_PARSE_ERROR;
		}
		io_struct->members.push_back(member);
	} while (tk.type == TK_COMMA);
	return OK;
}

/* Reads `group_uniforms name.sub;` to open a group, or `group_uniforms;` to close it. */
Error ShaderLanguage::_parse_uniform_group() {
	Token tk = _get_token();
	if (tk.type != TK_IDENTIFIER) {
		return _close_uniform_group(tk);
	}

	current_uniform_group_name = tk.text;
	tk = _get_token();
	while (tk.type == TK_PERIOD) {
		tk = _get_token();
		if (tk.type != TK_IDENTIFIER) {
			_set_error(RTR("Expected an uniform subgroup identifier."));
			return ERR_PARSE_ERROR;
		}
		current_uniform_group_name += "/" + tk.text;
		tk = _get_token();
	}

	if (tk.type != TK_SEMICOLON) {
		_set_expected_error(";", ".");
		return ERR_PARSE_ERROR;
	}
	return OK;
}

Error ShaderLanguage::_close_uniform_group(const Token &in_token) {
	if (in_token.type != TK_SEMICOLON) {
		_set_error(current_uniform_group_name.is_empty() ? RTR("Expected an uniform group identifier.") : RTR("Expected an uniform group identifier or `;`."));
		return ERR_PARSE_ERROR;
	}
	if (current_uniform_group_name.is_empty()) {
		_set_error(RTR("Group needs to be opened before."));
		return ERR_PARSE_ERROR;
	}
	current_uniform_group_name = "";
	return OK;
}

/* Runs once the whole shader is read, because the limits need every varying: integer varyings must be flat, and the total size must fit the device. */
Error ShaderLanguage::_check_varyings() {
	uint32_t varying_index = base_varying_index;
	uint32_t max_varyings = 31;
	// Internal shaders made while the engine starts have no utilities yet.
	if (RSG::utilities) {
		max_varyings = RSG::utilities->get_maximum_shader_varyings();
	}

	for (const KeyValue<StringName, ShaderNode::Varying> &kv : shader->varyings) {
		if (kv.value.stage != ShaderNode::Varying::STAGE_FRAGMENT && (kv.value.type > TYPE_BVEC4 && kv.value.type < TYPE_FLOAT) && kv.value.interpolation != INTERPOLATION_FLAT) {
			_set_tkpos(kv.value.tkpos);
			_set_error(vformat(RTR("Varying with integer data type must be declared with `%s` interpolation qualifier."), "flat"));
			return ERR_PARSE_ERROR;
		}

		if (varying_index + kv.value.get_size() > max_varyings) {
			_set_tkpos(kv.value.tkpos);
			_set_error(vformat(RTR("Too many varyings used in shader (%d used, maximum supported is %d)."), varying_index + kv.value.get_size(), max_varyings));
			return ERR_PARSE_ERROR;
		}

		varying_index += kv.value.get_size();
	}
	return OK;
}
