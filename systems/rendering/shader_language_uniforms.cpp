/**************************************************************************/
/*  shader_language_uniforms.cpp                                          */

#include "core/config/engine.h"
#include "core/os/os.h"
#include "systems/rendering/shader_completion_context.h"
#include "systems/rendering/shader_language.h"

/* Uniforms and varyings: the qualifiers, the type and name, and for uniforms the hints and default value. */

namespace shader_uniforms {

using SL = ShaderLanguage;

struct HintEntry {
	SL::TokenType token;
	SL::ShaderNode::Uniform::Hint hint;
};

/* Hints that only name a kind of texture. */
static const HintEntry texture_kind_hints[] = {
	{ SL::TK_HINT_DEFAULT_BLACK_TEXTURE, SL::ShaderNode::Uniform::HINT_DEFAULT_BLACK },
	{ SL::TK_HINT_DEFAULT_WHITE_TEXTURE, SL::ShaderNode::Uniform::HINT_DEFAULT_WHITE },
	{ SL::TK_HINT_DEFAULT_TRANSPARENT_TEXTURE, SL::ShaderNode::Uniform::HINT_DEFAULT_TRANSPARENT },
	{ SL::TK_HINT_NORMAL_TEXTURE, SL::ShaderNode::Uniform::HINT_NORMAL },
	{ SL::TK_HINT_ROUGHNESS_NORMAL_TEXTURE, SL::ShaderNode::Uniform::HINT_ROUGHNESS_NORMAL },
	{ SL::TK_HINT_ROUGHNESS_R, SL::ShaderNode::Uniform::HINT_ROUGHNESS_R },
	{ SL::TK_HINT_ROUGHNESS_G, SL::ShaderNode::Uniform::HINT_ROUGHNESS_G },
	{ SL::TK_HINT_ROUGHNESS_B, SL::ShaderNode::Uniform::HINT_ROUGHNESS_B },
	{ SL::TK_HINT_ROUGHNESS_A, SL::ShaderNode::Uniform::HINT_ROUGHNESS_A },
	{ SL::TK_HINT_ROUGHNESS_GRAY, SL::ShaderNode::Uniform::HINT_ROUGHNESS_GRAY },
	{ SL::TK_HINT_ANISOTROPY_TEXTURE, SL::ShaderNode::Uniform::HINT_ANISOTROPY },
};

/* Hints that bind a texture the renderer supplies, so the uniform takes no texture slot of its own. */
static const HintEntry supplied_texture_hints[] = {
	{ SL::TK_HINT_SCREEN_TEXTURE, SL::ShaderNode::Uniform::HINT_SCREEN_TEXTURE },
	{ SL::TK_HINT_NORMAL_ROUGHNESS_TEXTURE, SL::ShaderNode::Uniform::HINT_NORMAL_ROUGHNESS_TEXTURE },
	{ SL::TK_HINT_DEPTH_TEXTURE, SL::ShaderNode::Uniform::HINT_DEPTH_TEXTURE },
	{ SL::TK_HINT_BLIT_SOURCE0, SL::ShaderNode::Uniform::HINT_BLIT_SOURCE0 },
	{ SL::TK_HINT_BLIT_SOURCE1, SL::ShaderNode::Uniform::HINT_BLIT_SOURCE1 },
	{ SL::TK_HINT_BLIT_SOURCE2, SL::ShaderNode::Uniform::HINT_BLIT_SOURCE2 },
	{ SL::TK_HINT_BLIT_SOURCE3, SL::ShaderNode::Uniform::HINT_BLIT_SOURCE3 },
};

struct FilterEntry {
	SL::TokenType token;
	SL::TextureFilter filter;
};

static const FilterEntry filter_hints[] = {
	{ SL::TK_FILTER_NEAREST, SL::FILTER_NEAREST },
	{ SL::TK_FILTER_LINEAR, SL::FILTER_LINEAR },
	{ SL::TK_FILTER_NEAREST_MIPMAP, SL::FILTER_NEAREST_MIPMAP },
	{ SL::TK_FILTER_LINEAR_MIPMAP, SL::FILTER_LINEAR_MIPMAP },
	{ SL::TK_FILTER_NEAREST_MIPMAP_ANISOTROPIC, SL::FILTER_NEAREST_MIPMAP_ANISOTROPIC },
	{ SL::TK_FILTER_LINEAR_MIPMAP_ANISOTROPIC, SL::FILTER_LINEAR_MIPMAP_ANISOTROPIC },
};

/* Hints that a uniform array accepts. */
static bool array_accepts_hint(SL::TokenType in_token) {
	static const SL::TokenType accepted[] = {
		SL::TK_HINT_SOURCE_COLOR, SL::TK_HINT_COLOR_CONVERSION_DISABLED, SL::TK_REPEAT_DISABLE, SL::TK_REPEAT_ENABLE,
		SL::TK_FILTER_LINEAR, SL::TK_FILTER_LINEAR_MIPMAP, SL::TK_FILTER_LINEAR_MIPMAP_ANISOTROPIC,
		SL::TK_FILTER_NEAREST, SL::TK_FILTER_NEAREST_MIPMAP, SL::TK_FILTER_NEAREST_MIPMAP_ANISOTROPIC,
		SL::TK_HINT_NO_STORAGE, SL::TK_HINT_NO_EDITOR
	};
	for (const SL::TokenType token : accepted) {
		if (token == in_token) {
			return true;
		}
	}
	return false;
}

/* True for hints that choose a texture kind, which only samplers can have. */
static bool is_sampler_only_hint(SL::ShaderNode::Uniform::Hint in_hint) {
	switch (in_hint) {
		case SL::ShaderNode::Uniform::HINT_NONE:
		case SL::ShaderNode::Uniform::HINT_SOURCE_COLOR:
		case SL::ShaderNode::Uniform::HINT_COLOR_CONVERSION_DISABLED:
		case SL::ShaderNode::Uniform::HINT_RANGE:
		case SL::ShaderNode::Uniform::HINT_ENUM:
			return false;
		default:
			return true;
	}
}

} // namespace shader_uniforms

/* Handles the optional `global` or `instance` word in front of `uniform`. The token ends up on `uniform` or `varying`. */
Error ShaderLanguage::_read_variable_prefix(GlobalScope &io_scope, Token &io_token) {
	if (io_token.type == TK_GLOBAL) {
#ifdef DEBUG_ENABLED
		_offer_uniform_keyword();
#endif // DEBUG_ENABLED
		io_token = _get_token();
		if (io_token.type != TK_UNIFORM) {
			_set_expected_after_error("uniform", "global");
			return ERR_PARSE_ERROR;
		}
		io_scope.uniform_scope = ShaderNode::Uniform::SCOPE_GLOBAL;
		return OK;
	}

	if (io_token.type == TK_INSTANCE) {
#ifdef DEBUG_ENABLED
		_offer_uniform_keyword();
#endif // DEBUG_ENABLED
		if (!_supports_shader_type({ "spatial", "canvas_item" })) {
			_set_error(vformat(RTR("Uniform instances are not yet implemented for '%s' shaders."), shader_type_identifier));
			return ERR_PARSE_ERROR;
		}
		if (io_scope.uniform_scope == ShaderNode::Uniform::SCOPE_LOCAL) {
			io_token = _get_token();
			if (io_token.type != TK_UNIFORM) {
				_set_expected_after_error("uniform", "instance");
				return ERR_PARSE_ERROR;
			}
			io_scope.uniform_scope = ShaderNode::Uniform::SCOPE_INSTANCE;
		}
	}
	return OK;
}

/* True when the shader type is not known yet, or is one of the listed types. */
bool ShaderLanguage::_supports_shader_type(std::initializer_list<const char *> in_types) const {
	if (shader_type_identifier == StringName()) {
		return true;
	}
	for (const char *type : in_types) {
		if (String(shader_type_identifier) == type) {
			return true;
		}
	}
	return false;
}

Error ShaderLanguage::_parse_uniform_or_varying(GlobalScope &io_scope, const Token &in_token) {
	Token tk = in_token;
	RETURN_IF_ERROR(_read_variable_prefix(io_scope, tk));

	GlobalVariableHead head;
	head.is_uniform = tk.type == TK_UNIFORM;
	RETURN_IF_ERROR(_parse_global_variable_head(io_scope, head));
	return head.is_uniform ? _parse_uniform(io_scope, head) : _parse_varying(io_scope, head);
}

/* Reads the part both kinds share: qualifiers, data type, array size and name. */
Error ShaderLanguage::_parse_global_variable_head(const GlobalScope &in_scope, GlobalVariableHead &io_head) {
#ifdef DEBUG_ENABLED
	keyword_completion_context = CF_UNSPECIFIED;
#endif // DEBUG_ENABLED
	if (!io_head.is_uniform && (shader_type_identifier == "particles" || shader_type_identifier == "sky" || shader_type_identifier == "fog")) {
		_set_error(vformat(RTR("Varyings cannot be used in '%s' shaders."), shader_type_identifier));
		return ERR_PARSE_ERROR;
	}

	Token tk = _get_token();
	RETURN_IF_ERROR(_read_variable_qualifiers(tk, io_head));
	RETURN_IF_ERROR(_read_variable_type(tk, io_head));
	return _read_variable_name(in_scope, io_head);
}

/* Reads an interpolation qualifier and a precision, each optional. The token is left on the data type. */
Error ShaderLanguage::_read_variable_qualifiers(Token &io_token, GlobalVariableHead &io_head) {
#ifdef DEBUG_ENABLED
	_begin_variable_completion(io_head.is_uniform);
#endif // DEBUG_ENABLED

	if (is_token_interpolation(io_token.type)) {
		const bool misplaced = io_head.is_uniform;
		if (misplaced) {
			_set_error(RTR("Interpolation qualifiers are not supported for uniforms."));
		}
#ifndef DEBUG_ENABLED
		if (misplaced) {
			return ERR_PARSE_ERROR;
		}
#endif // DEBUG_ENABLED
		io_head.interpolation = get_token_interpolation(io_token.type);
		io_token = _get_token();
#ifdef DEBUG_ENABLED
		// Completion is updated before the error is returned, so it still works at this spot.
		_narrow_variable_completion_after_interpolation(io_head.is_uniform);
		if (misplaced) {
			return ERR_PARSE_ERROR;
		}
#endif // DEBUG_ENABLED
	}

	if (is_token_precision(io_token.type)) {
		io_head.precision = get_token_precision(io_token.type);
		io_token = _get_token();
#ifdef DEBUG_ENABLED
		_narrow_variable_completion_after_precision();
#endif // DEBUG_ENABLED
	}
	return OK;
}

Error ShaderLanguage::_read_variable_type(const Token &in_token, GlobalVariableHead &io_head) {
	if (shader->structs.has(in_token.text)) {
		_set_error(io_head.is_uniform ? vformat(RTR("The '%s' data type is not supported for uniforms."), "struct") : vformat(RTR("The '%s' data type is not allowed here."), "struct"));
		return ERR_PARSE_ERROR;
	}
	if (!is_token_datatype(in_token.type)) {
		_set_error(RTR("Expected data type."));
		return ERR_PARSE_ERROR;
	}

	io_head.type = get_token_datatype(in_token.type);
	if (io_head.precision != PRECISION_DEFAULT && _validate_precision(io_head.type, io_head.precision) != OK) {
		return ERR_PARSE_ERROR;
	}
	if (io_head.type == TYPE_VOID) {
		_set_error(vformat(RTR("The '%s' data type is not allowed here."), "void"));
		return ERR_PARSE_ERROR;
	}
	if (!io_head.is_uniform && io_head.interpolation != INTERPOLATION_DEFAULT && io_head.type < TYPE_INT) {
		_set_error(vformat(RTR("Interpolation modifier '%s' cannot be used with boolean types."), get_interpolation_name(io_head.interpolation)));
		return ERR_PARSE_ERROR;
	}
	if (!io_head.is_uniform && io_head.type > TYPE_MAT4) {
		_set_error(RTR("Invalid data type for varying."));
		return ERR_PARSE_ERROR;
	}
	return OK;
}

/* Reads the array size, if any, and the name, and rejects a name that is taken. */
Error ShaderLanguage::_read_variable_name(const GlobalScope &in_scope, GlobalVariableHead &io_head) {
#ifdef DEBUG_ENABLED
	keyword_completion_context = CF_UNSPECIFIED;
#endif // DEBUG_ENABLED
	Token tk = _get_token();
	if (tk.type != TK_IDENTIFIER && tk.type != TK_BRACKET_OPEN) {
		_set_error(RTR("Expected an identifier or '['."));
		return ERR_PARSE_ERROR;
	}
	if (tk.type == TK_BRACKET_OPEN) {
		RETURN_IF_ERROR(_parse_array_size(nullptr, in_scope.constants, true, nullptr, &io_head.array_size, nullptr));
		tk = _get_token();
	}
	if (tk.type != TK_IDENTIFIER) {
		_set_error(RTR("Expected an identifier."));
		return ERR_PARSE_ERROR;
	}

	io_head.after_name = _get_tkpos();
	io_head.name = tk.text;
	if (_find_identifier(nullptr, false, in_scope.constants, io_head.name) || has_builtin(in_scope.functions, io_head.name)) {
		_set_redefinition_error(String(io_head.name));
		return ERR_PARSE_ERROR;
	}
	return OK;
}

Error ShaderLanguage::_parse_varying(GlobalScope &io_scope, const GlobalVariableHead &in_head) {
	ShaderNode::Varying varying;
	varying.type = in_head.type;
	varying.precision = in_head.precision;
	varying.interpolation = in_head.interpolation;
	varying.tkpos = in_head.after_name;
	varying.array_size = in_head.array_size;

	Token tk = _get_token();
	if (tk.type != TK_SEMICOLON && tk.type != TK_BRACKET_OPEN) {
		if (in_head.array_size == 0) {
			_set_expected_error(";", "[");
		} else {
			_set_expected_error(";");
		}
		return ERR_PARSE_ERROR;
	}
	if (tk.type == TK_BRACKET_OPEN) {
		RETURN_IF_ERROR(_parse_array_size(nullptr, io_scope.constants, true, nullptr, &varying.array_size, nullptr));
		// The token after the closing bracket is taken without a check.
		_get_token();
	}

	shader->varyings[in_head.name] = varying;
#ifdef DEBUG_ENABLED
	if (_is_warning_enabled(ShaderWarning::UNUSED_VARYING_FLAG)) {
		used_varyings.insert(in_head.name, Usage(tk_line));
	}
#endif // DEBUG_ENABLED
	return OK;
}

Error ShaderLanguage::_parse_uniform(GlobalScope &io_scope, const GlobalVariableHead &in_head) {
	RETURN_IF_ERROR(_check_global_uniform_type(io_scope, in_head));

	ShaderNode::Uniform uniform;
	uniform.type = in_head.type;
	uniform.scope = io_scope.uniform_scope;
	uniform.precision = in_head.precision;
	uniform.array_size = in_head.array_size;
	uniform.group = current_uniform_group_name;

	Token tk = _get_token();
	if (tk.type == TK_BRACKET_OPEN) {
		RETURN_IF_ERROR(_parse_array_size(nullptr, io_scope.constants, true, nullptr, &uniform.array_size, nullptr));
		tk = _get_token();
	}

	RETURN_IF_ERROR(_assign_uniform_slot(io_scope, uniform));
	RETURN_IF_ERROR(_check_uniform_array_scope(io_scope, uniform));

	HintTarget hint_target = { io_scope, uniform };
	if (tk.type == TK_COLON) {
		RETURN_IF_ERROR(_parse_uniform_hints(hint_target, tk));
	}
	RETURN_IF_ERROR(_assign_instance_index(io_scope, uniform, hint_target.custom_instance_index));

	if (tk.type == TK_OP_ASSIGN) {
		RETURN_IF_ERROR(_parse_uniform_default(io_scope, uniform));
		tk = _get_token();
	}

	shader->uniforms[in_head.name] = uniform;
#ifdef DEBUG_ENABLED
	if (_is_warning_enabled(ShaderWarning::UNUSED_UNIFORM_FLAG)) {
		used_uniforms.insert(in_head.name, Usage(tk_line));
	}
#endif // DEBUG_ENABLED

	io_scope.uniform_scope = ShaderNode::Uniform::SCOPE_LOCAL;
	if (tk.type != TK_SEMICOLON) {
		_set_expected_error(";");
		return ERR_PARSE_ERROR;
	}

#ifdef DEBUG_ENABLED
	keyword_completion_context = CF_GLOBAL_SPACE;
#endif // DEBUG_ENABLED
	_reset_uniform_completion();
	return OK;
}

/* The completion state that describes the uniform being typed goes back to its defaults. */
void ShaderLanguage::_reset_uniform_completion() {
	completion_type = COMPLETION_NONE;
	current_uniform_hint = ShaderNode::Uniform::HINT_NONE;
	current_uniform_filter = FILTER_DEFAULT;
	current_uniform_repeat = REPEAT_DEFAULT;
	current_uniform_instance_index_defined = false;
	current_property_usage = PROPERTY_USAGE_DEFAULT;
}

/* A global uniform is checked against the project settings, in the editor only. */
Error ShaderLanguage::_check_global_uniform_type(const GlobalScope &in_scope, const GlobalVariableHead &in_head) {
	if (in_scope.uniform_scope != ShaderNode::Uniform::SCOPE_GLOBAL || !Engine::get_singleton()->is_editor_hint()) {
		return OK;
	}

	const DataType project_type = global_shader_uniform_get_type_func(in_head.name);
	if (project_type == TYPE_MAX) {
		_set_error(vformat(RTR("Global uniform '%s' does not exist. Create it in Project Settings."), String(in_head.name)));
		return ERR_PARSE_ERROR;
	}
	if (in_head.type != project_type) {
		_set_error(vformat(RTR("Global uniform '%s' must be of type '%s'."), String(in_head.name), get_datatype_name(project_type)));
		return ERR_PARSE_ERROR;
	}
	return OK;
}

/* Gives the uniform its texture slot or its place in the uniform buffer. Instance uniforms live elsewhere. */
Error ShaderLanguage::_assign_uniform_slot(GlobalScope &io_scope, ShaderNode::Uniform &io_uniform) {
	const bool is_instance = io_scope.uniform_scope == ShaderNode::Uniform::SCOPE_INSTANCE;

	if (is_sampler_type(io_uniform.type)) {
		if (is_instance) {
			_set_error(vformat(RTR("The '%s' qualifier is not supported for sampler types."), "SCOPE_INSTANCE"));
			return ERR_PARSE_ERROR;
		}
		io_uniform.texture_order = io_scope.texture_uniforms++;
		io_uniform.texture_binding = io_scope.texture_binding;
		io_scope.texture_binding += io_uniform.array_size > 0 ? io_uniform.array_size : 1;
		io_uniform.order = -1;
		io_uniform.prop_order = io_scope.prop_index++;
		return OK;
	}

	if (is_instance && (io_uniform.type == TYPE_MAT2 || io_uniform.type == TYPE_MAT3 || io_uniform.type == TYPE_MAT4)) {
		_set_error(vformat(RTR("The '%s' qualifier is not supported for matrix types."), "SCOPE_INSTANCE"));
		return ERR_PARSE_ERROR;
	}
	io_uniform.texture_order = -1;
	if (!is_instance) {
		io_uniform.order = io_scope.uniforms++;
		io_uniform.prop_order = io_scope.prop_index++;
#ifdef DEBUG_ENABLED
		_account_uniform_buffer(io_scope, io_uniform);
#endif // DEBUG_ENABLED
	}
	return OK;
}

#ifdef DEBUG_ENABLED
/* Adds the uniform to the running buffer size and notes the line where the device limit is first passed. */
void ShaderLanguage::_account_uniform_buffer(GlobalScope &io_scope, const ShaderNode::Uniform &in_uniform) {
	if (!io_scope.check_device_limit_warnings) {
		return;
	}

	if (in_uniform.array_size > 0) {
		int size = get_datatype_size(in_uniform.type) * in_uniform.array_size;
		const int stride = 16 * in_uniform.array_size;
		if ((size % stride) != 0U) {
			size += stride - (size % stride);
		}
		io_scope.uniform_buffer_size += size;
	} else {
		io_scope.uniform_buffer_size += get_datatype_size(in_uniform.type);
	}

	if (io_scope.uniform_buffer_exceeded_line == -1 && io_scope.uniform_buffer_size > io_scope.max_uniform_buffer_size) {
		io_scope.uniform_buffer_exceeded_line = tk_line;
	}
}
#endif // DEBUG_ENABLED

Error ShaderLanguage::_check_uniform_array_scope(const GlobalScope &in_scope, const ShaderNode::Uniform &in_uniform) {
	if (in_uniform.array_size <= 0) {
		return OK;
	}
	if (in_scope.uniform_scope == ShaderNode::Uniform::SCOPE_GLOBAL) {
		_set_error(vformat(RTR("The '%s' qualifier is not supported for uniform arrays."), "SCOPE_GLOBAL"));
		return ERR_PARSE_ERROR;
	}
	if (in_scope.uniform_scope == ShaderNode::Uniform::SCOPE_INSTANCE) {
		_set_error(vformat(RTR("The '%s' qualifier is not supported for uniform arrays."), "SCOPE_INSTANCE"));
		return ERR_PARSE_ERROR;
	}
	return OK;
}

/* An instance uniform uses the index given by `instance_index(n)`, or else the next free one. */
Error ShaderLanguage::_assign_instance_index(GlobalScope &io_scope, ShaderNode::Uniform &io_uniform, int in_custom_index) {
	if (io_scope.uniform_scope != ShaderNode::Uniform::SCOPE_INSTANCE) {
		return OK;
	}
	if (in_custom_index >= 0) {
		io_uniform.instance_index = in_custom_index;
		return OK;
	}

	io_uniform.instance_index = io_scope.instance_index++;
	if (io_scope.instance_index > MAX_INSTANCE_UNIFORM_INDICES) {
		_set_error(vformat(RTR("Too many '%s' uniforms in shader, maximum supported is %d."), "instance", MAX_INSTANCE_UNIFORM_INDICES));
		return ERR_PARSE_ERROR;
	}
	return OK;
}

/* Reads `= value` after a uniform. Arrays cannot have one, and the value must be a constant that converts to the type. */
Error ShaderLanguage::_parse_uniform_default(const GlobalScope &in_scope, ShaderNode::Uniform &io_uniform) {
	if (io_uniform.array_size > 0) {
		_set_error(RTR("Setting default values to uniform arrays is not supported."));
		return ERR_PARSE_ERROR;
	}

	Node *value = _parse_and_reduce_expression(nullptr, in_scope.constants);
	if (!value) {
		return ERR_PARSE_ERROR;
	}
	if (value->type != Node::NODE_TYPE_CONSTANT) {
		_set_error(RTR("Expected constant expression after '='."));
		return ERR_PARSE_ERROR;
	}

	ConstantNode *constant = static_cast<ConstantNode *>(value);
	io_uniform.default_value.resize(constant->values.size());
	if (!convert_constant(constant, io_uniform.type, io_uniform.default_value.ptrw())) {
		_set_error(vformat(RTR("Can't convert constant to '%s'."), get_datatype_name(io_uniform.type)));
		return ERR_PARSE_ERROR;
	}
	return OK;
}

/* Reads the hints after the colon, separated by commas. The token ends on the one after the last hint. */
Error ShaderLanguage::_parse_uniform_hints(HintTarget &io_target, Token &io_token) {
	completion_type = COMPLETION_HINT;
	completion_base = io_target.uniform.type;
	completion_base_array = io_target.uniform.array_size > 0;

	do {
		io_token = _get_token();
		completion_line = io_token.line;
		if (!is_token_hint(io_token.type)) {
			_set_error(RTR("Expected valid type hint after ':'."));
			return ERR_PARSE_ERROR;
		}
		if (io_target.uniform.array_size > 0 && !shader_uniforms::array_accepts_hint(io_token.type)) {
			_set_error(RTR("This hint is not supported for uniform arrays."));
			return ERR_PARSE_ERROR;
		}

		HintChange change;
		RETURN_IF_ERROR(_read_uniform_hint(io_target, io_token.type, change));
		RETURN_IF_ERROR(_apply_hint_change(io_target.uniform, change));
		io_token = _get_token();
	} while (io_token.type == TK_COMMA);
	return OK;
}

/* Reads what one hint asks for. Hints with arguments read them here. */
Error ShaderLanguage::_read_uniform_hint(HintTarget &io_target, TokenType in_hint_token, HintChange &out_change) {
	ShaderNode::Uniform &uniform = io_target.uniform;
	switch (in_hint_token) {
		case TK_HINT_SOURCE_COLOR:
			return _read_source_color_hint(uniform, out_change);
		case TK_HINT_COLOR_CONVERSION_DISABLED:
			return _read_color_conversion_hint(uniform, out_change);
		case TK_HINT_RANGE:
			return _read_range_hint(io_target.scope.constants, uniform, out_change);
		case TK_HINT_ENUM:
			return _read_enum_hint(uniform, out_change);
		case TK_HINT_NO_STORAGE:
			out_change.unset_usage = PROPERTY_USAGE_STORAGE;
			return OK;
		case TK_HINT_NO_EDITOR:
			out_change.unset_usage = PROPERTY_USAGE_EDITOR;
			return OK;
		case TK_HINT_INSTANCE_INDEX:
			return _read_instance_index_hint(io_target);
		case TK_REPEAT_DISABLE:
			out_change.repeat = REPEAT_DISABLE;
			return OK;
		case TK_REPEAT_ENABLE:
			out_change.repeat = REPEAT_ENABLE;
			return OK;
		default:
			break;
	}

	for (const shader_uniforms::HintEntry &entry : shader_uniforms::texture_kind_hints) {
		if (entry.token == in_hint_token) {
			out_change.hint = entry.hint;
			return OK;
		}
	}
	for (const shader_uniforms::FilterEntry &entry : shader_uniforms::filter_hints) {
		if (entry.token == in_hint_token) {
			out_change.filter = entry.filter;
			return OK;
		}
	}
	for (const shader_uniforms::HintEntry &entry : shader_uniforms::supplied_texture_hints) {
		if (entry.token == in_hint_token) {
			out_change.hint = entry.hint;
			--io_target.scope.texture_uniforms;
			--io_target.scope.texture_binding;
			return _check_supplied_texture_hint(in_hint_token);
		}
	}
	return OK;
}

Error ShaderLanguage::_read_source_color_hint(ShaderNode::Uniform &io_uniform, HintChange &out_change) {
	if (io_uniform.type != TYPE_VEC3 && io_uniform.type != TYPE_VEC4 && !is_sampler_type(io_uniform.type)) {
		_set_error(vformat(RTR("Source color hint is for '%s', '%s' or sampler types only."), "vec3", "vec4"));
		return ERR_PARSE_ERROR;
	}

	if (!is_sampler_type(io_uniform.type)) {
		out_change.hint = ShaderNode::Uniform::HINT_SOURCE_COLOR;
		return OK;
	}
	if (io_uniform.use_color) {
		_set_error(vformat(RTR("Duplicated hint: '%s'."), "source_color"));
		return ERR_PARSE_ERROR;
	}
	io_uniform.use_color = true;
	return OK;
}

Error ShaderLanguage::_read_color_conversion_hint(ShaderNode::Uniform &io_uniform, HintChange &out_change) {
	if (io_uniform.type != TYPE_VEC3 && io_uniform.type != TYPE_VEC4) {
		_set_error(vformat(RTR("Source color conversion disabled hint is for '%s', '%s'."), "vec3", "vec4"));
		return ERR_PARSE_ERROR;
	}
	if (io_uniform.hint != ShaderNode::Uniform::HINT_SOURCE_COLOR) {
		_set_error(vformat(RTR("Hint '%s' should be preceded by '%s'."), "color_conversion_disabled", "source_color"));
		return ERR_PARSE_ERROR;
	}
	// The source color hint is replaced by the conversion hint.
	io_uniform.hint = ShaderNode::Uniform::HINT_NONE;
	out_change.hint = ShaderNode::Uniform::HINT_COLOR_CONVERSION_DISABLED;
	return OK;
}

/* Reads `(min, max)` or `(min, max, step)` after hint_range. */
Error ShaderLanguage::_read_range_hint(const FunctionInfo &in_constants, ShaderNode::Uniform &io_uniform, HintChange &out_change) {
	if (io_uniform.type != TYPE_FLOAT && io_uniform.type != TYPE_INT) {
		_set_error(vformat(RTR("Range hint is for '%s' and '%s' only."), "float", "int"));
		return ERR_PARSE_ERROR;
	}

	RETURN_IF_ERROR(_expect_token_after(TK_PARENTHESIS_OPEN, "(", "hint_range"));
	if (!_parse_numeric_constant_expression(in_constants, io_uniform.hint_range[0])) {
		_set_error(RTR("Expected a valid numeric expression."));
		return ERR_PARSE_ERROR;
	}
	RETURN_IF_ERROR(_expect_token(TK_COMMA, ","));
	if (!_parse_numeric_constant_expression(in_constants, io_uniform.hint_range[1])) {
		_set_error(RTR("Expected a valid numeric expression after ','."));
		return ERR_PARSE_ERROR;
	}

	Token tk = _get_token();
	if (tk.type == TK_COMMA) {
		if (!_parse_numeric_constant_expression(in_constants, io_uniform.hint_range[2])) {
			_set_error(RTR("Expected a valid numeric expression after ','."));
			return ERR_PARSE_ERROR;
		}
		tk = _get_token();
	} else {
		io_uniform.hint_range[2] = io_uniform.type == TYPE_INT ? 1 : 0.001;
	}
	if (tk.type != TK_PARENTHESIS_CLOSE) {
		_set_expected_error(")");
		return ERR_PARSE_ERROR;
	}

	out_change.hint = ShaderNode::Uniform::HINT_RANGE;
	return OK;
}

/* Reads `("name", "name", ...)` after hint_enum. */
Error ShaderLanguage::_read_enum_hint(ShaderNode::Uniform &io_uniform, HintChange &out_change) {
	if (io_uniform.type != TYPE_INT) {
		_set_error(vformat(RTR("Enum hint is for '%s' only."), "int"));
		return ERR_PARSE_ERROR;
	}
	RETURN_IF_ERROR(_expect_token_after(TK_PARENTHESIS_OPEN, "(", "hint_enum"));

	while (true) {
		Token tk = _get_token();
		if (tk.type != TK_STRING_CONSTANT) {
			_set_error(RTR("Expected a string constant."));
			return ERR_PARSE_ERROR;
		}
		io_uniform.hint_enum_names.push_back(tk.text);

		tk = _get_token();
		if (tk.type == TK_PARENTHESIS_CLOSE) {
			break;
		}
		if (tk.type != TK_COMMA) {
			_set_error(RTR("Expected ',' or ')' after string constant."));
			return ERR_PARSE_ERROR;
		}
	}

	out_change.hint = ShaderNode::Uniform::HINT_ENUM;
	return OK;
}

/* Reads `(n)` after instance_index. The index may be given once and must fit the instance table. */
Error ShaderLanguage::_read_instance_index_hint(HintTarget &io_target) {
	if (io_target.custom_instance_index != -1) {
		_set_error(vformat(RTR("Can only specify '%s' once."), "instance_index"));
		return ERR_PARSE_ERROR;
	}
	RETURN_IF_ERROR(_expect_token_after(TK_PARENTHESIS_OPEN, "(", "instance_index"));

	const Token tk = _get_token();
	if (tk.type == TK_OP_SUB) {
		_set_error(RTR("The instance index can't be negative."));
		return ERR_PARSE_ERROR;
	}
	if (!tk.is_integer_constant()) {
		_set_error(RTR("Expected an integer constant."));
		return ERR_PARSE_ERROR;
	}

	io_target.custom_instance_index = tk.constant;
	current_uniform_instance_index_defined = true;
	if (io_target.custom_instance_index >= MAX_INSTANCE_UNIFORM_INDICES) {
		_set_error(vformat(RTR("Allowed instance uniform indices must be within [0..%d] range."), MAX_INSTANCE_UNIFORM_INDICES - 1));
		return ERR_PARSE_ERROR;
	}
	return _expect_token(TK_PARENTHESIS_CLOSE, ")");
}

/* Each hint for a texture the renderer supplies is limited to some shader types. */
Error ShaderLanguage::_check_supplied_texture_hint(TokenType in_hint_token) {
	switch (in_hint_token) {
		case TK_HINT_SCREEN_TEXTURE:
			if (!_supports_shader_type({ "spatial", "canvas_item" })) {
				_set_error(vformat(RTR("'hint_screen_texture' is not supported in '%s' shaders."), shader_type_identifier));
				return ERR_PARSE_ERROR;
			}
			break;
		case TK_HINT_NORMAL_ROUGHNESS_TEXTURE:
			if (OS::get_singleton()->get_current_rendering_method() != "forward_plus") {
				_set_error(RTR("'hint_normal_roughness_texture' is only available when using the Forward+ renderer."));
				return ERR_PARSE_ERROR;
			}
			if (!_supports_shader_type({ "spatial" })) {
				_set_error(vformat(RTR("'hint_normal_roughness_texture' is not supported in '%s' shaders."), shader_type_identifier));
				return ERR_PARSE_ERROR;
			}
			break;
		case TK_HINT_DEPTH_TEXTURE:
			if (!_supports_shader_type({ "spatial" })) {
				_set_error(vformat(RTR("'hint_depth_texture' is not supported in '%s' shaders."), shader_type_identifier));
				return ERR_PARSE_ERROR;
			}
			break;
		default:
			if (!_supports_shader_type({ "texture_blit" })) {
				_set_error(vformat(RTR("'hint_blit_source' is not supported in '%s' shaders."), shader_type_identifier));
				return ERR_PARSE_ERROR;
			}
			break;
	}
	return OK;
}

/* Checks a hint against the ones already given, then records it. A kind of hint may be given once. */
Error ShaderLanguage::_apply_hint_change(ShaderNode::Uniform &io_uniform, const HintChange &in_change) {
	const bool needs_sampler = in_change.filter != FILTER_DEFAULT || in_change.repeat != REPEAT_DEFAULT || shader_uniforms::is_sampler_only_hint(in_change.hint);
	if (needs_sampler && !is_sampler_type(io_uniform.type)) {
		_set_error(RTR("This hint is only for sampler types."));
		return ERR_PARSE_ERROR;
	}

	RETURN_IF_ERROR(_apply_hint(io_uniform, in_change.hint));
	RETURN_IF_ERROR(_apply_unset_usage(io_uniform, in_change.unset_usage));
	RETURN_IF_ERROR(_apply_filter(io_uniform, in_change.filter));
	return _apply_repeat(io_uniform, in_change.repeat);
}

Error ShaderLanguage::_apply_hint(ShaderNode::Uniform &io_uniform, ShaderNode::Uniform::Hint in_hint) {
	if (in_hint == ShaderNode::Uniform::HINT_NONE) {
		return OK;
	}
	if (io_uniform.hint != ShaderNode::Uniform::HINT_NONE) {
		if (io_uniform.hint == in_hint) {
			_set_error(vformat(RTR("Duplicated hint: '%s'."), get_uniform_hint_name(in_hint)));
		} else {
			_set_error(vformat(RTR("Redefinition of hint: '%s'. The hint has already been set to '%s'."), get_uniform_hint_name(in_hint), get_uniform_hint_name(io_uniform.hint)));
		}
		return ERR_PARSE_ERROR;
	}
	io_uniform.hint = in_hint;
	current_uniform_hint = in_hint;
	return OK;
}

Error ShaderLanguage::_apply_unset_usage(ShaderNode::Uniform &io_uniform, PropertyUsageFlags in_usage) {
	if (in_usage == PROPERTY_USAGE_NONE) {
		return OK;
	}
	if (!(io_uniform.property_usage & in_usage)) {
		_set_error(vformat(RTR("Duplicated property usage flag '%s'."), get_unset_property_usage_name(in_usage)));
		return ERR_PARSE_ERROR;
	}
	io_uniform.property_usage &= ~in_usage;
	current_property_usage = io_uniform.property_usage;
	return OK;
}

Error ShaderLanguage::_apply_filter(ShaderNode::Uniform &io_uniform, TextureFilter in_filter) {
	if (in_filter == FILTER_DEFAULT) {
		return OK;
	}
	if (io_uniform.filter != FILTER_DEFAULT) {
		if (io_uniform.filter == in_filter) {
			_set_error(vformat(RTR("Duplicated filter mode: '%s'."), get_texture_filter_name(in_filter)));
		} else {
			_set_error(vformat(RTR("Redefinition of filter mode: '%s'. The filter mode has already been set to '%s'."), get_texture_filter_name(in_filter), get_texture_filter_name(io_uniform.filter)));
		}
		return ERR_PARSE_ERROR;
	}
	io_uniform.filter = in_filter;
	current_uniform_filter = in_filter;
	return OK;
}

Error ShaderLanguage::_apply_repeat(ShaderNode::Uniform &io_uniform, TextureRepeat in_repeat) {
	if (in_repeat == REPEAT_DEFAULT) {
		return OK;
	}
	if (io_uniform.repeat != REPEAT_DEFAULT) {
		if (io_uniform.repeat == in_repeat) {
			_set_error(vformat(RTR("Duplicated repeat mode: '%s'."), get_texture_repeat_name(in_repeat)));
		} else {
			_set_error(vformat(RTR("Redefinition of repeat mode: '%s'. The repeat mode has already been set to '%s'."), get_texture_repeat_name(in_repeat), get_texture_repeat_name(io_uniform.repeat)));
		}
		return ERR_PARSE_ERROR;
	}
	io_uniform.repeat = in_repeat;
	current_uniform_repeat = in_repeat;
	return OK;
}

#ifdef DEBUG_ENABLED
/* After `global` or `instance`, completion offers `uniform` unless it is already typed. */
void ShaderLanguage::_offer_uniform_keyword() {
	keyword_completion_context = CF_UNIFORM_KEYWORD;
	Token next;
	if (_lookup_next(next) && next.type == TK_UNIFORM) {
		keyword_completion_context ^= CF_UNIFORM_KEYWORD;
	}
}

/* Completion at the start of a uniform or varying offers its qualifiers and data types, minus what the next token already is. */
void ShaderLanguage::_begin_variable_completion(bool in_is_uniform) {
	const uint32_t datatype_flag = in_is_uniform ? CF_UNIFORM_TYPE : CF_VARYING_TYPE;
	Token next;
	if (in_is_uniform) {
		keyword_completion_context = CF_PRECISION_MODIFIER | datatype_flag;
		if (_lookup_next(next)) {
			if (is_token_precision(next.type)) {
				keyword_completion_context ^= (CF_PRECISION_MODIFIER | datatype_flag);
			} else if (is_token_datatype(next.type)) {
				keyword_completion_context ^= datatype_flag;
			}
		}
		return;
	}

	keyword_completion_context = CF_INTERPOLATION_QUALIFIER | CF_PRECISION_MODIFIER | datatype_flag;
	if (_lookup_next(next)) {
		if (is_token_interpolation(next.type)) {
			keyword_completion_context ^= (CF_INTERPOLATION_QUALIFIER | datatype_flag);
		} else if (is_token_precision(next.type)) {
			keyword_completion_context ^= (CF_PRECISION_MODIFIER | datatype_flag);
		} else if (is_token_datatype(next.type)) {
			keyword_completion_context ^= datatype_flag;
		}
	}
}

void ShaderLanguage::_narrow_variable_completion_after_interpolation(bool in_is_uniform) {
	const uint32_t datatype_flag = in_is_uniform ? CF_UNIFORM_TYPE : CF_VARYING_TYPE;
	if (keyword_completion_context & CF_INTERPOLATION_QUALIFIER) {
		keyword_completion_context ^= CF_INTERPOLATION_QUALIFIER;
	}
	Token next;
	if (_lookup_next(next)) {
		if (is_token_precision(next.type)) {
			keyword_completion_context ^= CF_PRECISION_MODIFIER;
		} else if (is_token_datatype(next.type)) {
			keyword_completion_context ^= datatype_flag;
		}
	}
}

void ShaderLanguage::_narrow_variable_completion_after_precision() {
	if (keyword_completion_context & CF_INTERPOLATION_QUALIFIER) {
		keyword_completion_context ^= CF_INTERPOLATION_QUALIFIER;
	}
	if (keyword_completion_context & CF_PRECISION_MODIFIER) {
		keyword_completion_context ^= CF_PRECISION_MODIFIER;
	}
	Token next;
	if (_lookup_next(next) && is_token_datatype(next.type)) {
		keyword_completion_context = CF_UNSPECIFIED;
	}
}
#endif // DEBUG_ENABLED
