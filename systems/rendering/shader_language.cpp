/**************************************************************************/
/*  shader_language.cpp                                                   */

#include "shader_language.h"

#include "systems/rendering/rendering_system_enums.h"
#include "systems/rendering/shader_completion_context.h"
#include "systems/rendering/shader_types.h"

#define HAS_WARNING(flag) (warning_flags & flag)

SafeNumeric<int> ShaderLanguage::instance_counter;

String ShaderLanguage::get_operator_text(Operator in_op) {
	// Same order as the Operator enum.
	static const char *op_names[OP_MAX] = {
		"==", "!=", "<", "<=", ">", ">=", "&&",
		"||", "!", "-", "+", "-", "*", "/",
		"%", "<<", ">>", "=", "+=", "-=", "*=",
		"/=", "%=", "<<=", ">>=", "&=", "|=", "^=",
		"&", "|", "^", "~", "++", "--", "?",
		":", "++", "--", "()", "construct", "index", "empty"
	};

	return op_names[in_op];
}

// Same order as the TokenType enum.
const char *ShaderLanguage::token_names[TK_MAX] = {
	"EMPTY",
	"IDENTIFIER",
	"TRUE",
	"FALSE",
	"FLOAT_CONSTANT",
	"INT_CONSTANT",
	"UINT_CONSTANT",
	"STRING_CONSTANT",
	"TYPE_VOID",
	"TYPE_BOOL",
	"TYPE_BVEC2",
	"TYPE_BVEC3",
	"TYPE_BVEC4",
	"TYPE_INT",
	"TYPE_IVEC2",
	"TYPE_IVEC3",
	"TYPE_IVEC4",
	"TYPE_UINT",
	"TYPE_UVEC2",
	"TYPE_UVEC3",
	"TYPE_UVEC4",
	"TYPE_FLOAT",
	"TYPE_VEC2",
	"TYPE_VEC3",
	"TYPE_VEC4",
	"TYPE_MAT2",
	"TYPE_MAT3",
	"TYPE_MAT4",
	"TYPE_SAMPLER2D",
	"TYPE_ISAMPLER2D",
	"TYPE_USAMPLER2D",
	"TYPE_SAMPLER2DARRAY",
	"TYPE_ISAMPLER2DARRAY",
	"TYPE_USAMPLER2DARRAY",
	"TYPE_SAMPLER3D",
	"TYPE_ISAMPLER3D",
	"TYPE_USAMPLER3D",
	"TYPE_SAMPLERCUBE",
	"TYPE_SAMPLERCUBEARRAY",
	"TYPE_SAMPLEREXT",
	"INTERPOLATION_FLAT",
	"INTERPOLATION_SMOOTH",
	"CONST",
	"STRUCT",
	"PRECISION_LOW",
	"PRECISION_MID",
	"PRECISION_HIGH",
	"OP_EQUAL",
	"OP_NOT_EQUAL",
	"OP_LESS",
	"OP_LESS_EQUAL",
	"OP_GREATER",
	"OP_GREATER_EQUAL",
	"OP_AND",
	"OP_OR",
	"OP_NOT",
	"OP_ADD",
	"OP_SUB",
	"OP_MUL",
	"OP_DIV",
	"OP_MOD",
	"OP_SHIFT_LEFT",
	"OP_SHIFT_RIGHT",
	"OP_ASSIGN",
	"OP_ASSIGN_ADD",
	"OP_ASSIGN_SUB",
	"OP_ASSIGN_MUL",
	"OP_ASSIGN_DIV",
	"OP_ASSIGN_MOD",
	"OP_ASSIGN_SHIFT_LEFT",
	"OP_ASSIGN_SHIFT_RIGHT",
	"OP_ASSIGN_BIT_AND",
	"OP_ASSIGN_BIT_OR",
	"OP_ASSIGN_BIT_XOR",
	"OP_BIT_AND",
	"OP_BIT_OR",
	"OP_BIT_XOR",
	"OP_BIT_INVERT",
	"OP_INCREMENT",
	"OP_DECREMENT",
	"CF_IF",
	"CF_ELSE",
	"CF_FOR",
	"CF_WHILE",
	"CF_DO",
	"CF_SWITCH",
	"CF_CASE",
	"CF_DEFAULT",
	"CF_BREAK",
	"CF_CONTINUE",
	"CF_RETURN",
	"CF_DISCARD",
	"BRACKET_OPEN",
	"BRACKET_CLOSE",
	"CURLY_BRACKET_OPEN",
	"CURLY_BRACKET_CLOSE",
	"PARENTHESIS_OPEN",
	"PARENTHESIS_CLOSE",
	"QUESTION",
	"COMMA",
	"COLON",
	"SEMICOLON",
	"PERIOD",
	"UNIFORM",
	"UNIFORM_GROUP",
	"INSTANCE",
	"GLOBAL",
	"VARYING",
	"ARG_IN",
	"ARG_OUT",
	"ARG_INOUT",
	"RENDER_MODE",
	"HINT_DEFAULT_WHITE_TEXTURE",
	"HINT_DEFAULT_BLACK_TEXTURE",
	"HINT_DEFAULT_TRANSPARENT_TEXTURE",
	"HINT_NORMAL_TEXTURE",
	"HINT_ROUGHNESS_NORMAL_TEXTURE",
	"HINT_ROUGHNESS_R",
	"HINT_ROUGHNESS_G",
	"HINT_ROUGHNESS_B",
	"HINT_ROUGHNESS_A",
	"HINT_ROUGHNESS_GRAY",
	"HINT_ANISOTROPY_TEXTURE",
	"HINT_SOURCE_COLOR",
	"HINT_COLOR_CONVERSION_DISABLED",
	"HINT_RANGE",
	"HINT_ENUM",
	"HINT_INSTANCE_INDEX",
	"HINT_SCREEN_TEXTURE",
	"HINT_NORMAL_ROUGHNESS_TEXTURE",
	"HINT_DEPTH_TEXTURE",
	"HINT_BLIT_SOURCE0",
	"HINT_BLIT_SOURCE1",
	"HINT_BLIT_SOURCE2",
	"HINT_BLIT_SOURCE3",
	"FILTER_NEAREST",
	"FILTER_LINEAR",
	"FILTER_NEAREST_MIPMAP",
	"FILTER_LINEAR_MIPMAP",
	"FILTER_NEAREST_MIPMAP_ANISOTROPIC",
	"FILTER_LINEAR_MIPMAP_ANISOTROPIC",
	"REPEAT_ENABLE",
	"REPEAT_DISABLE",
	"NO_STORAGE",
	"NO_EDITOR",
	"SHADER_TYPE",
	"CURSOR",
	"ERROR",
	"EOF",
};

String ShaderLanguage::get_token_text(Token in_token) {
	String name = token_names[in_token.type];
	if (in_token.is_integer_constant() || in_token.type == TK_FLOAT_CONSTANT) {
		name += "(" + rtos(in_token.constant) + ")";
	} else if (in_token.type == TK_IDENTIFIER) {
		name += "(" + String(in_token.text) + ")";
	} else if (in_token.type == TK_ERROR) {
		name += "(" + String(in_token.text) + ")";
	}

	return name;
}

ShaderLanguage::Token ShaderLanguage::_make_token(TokenType in_type_arg, const StringName &in_text) {
	Token tk;
	tk.type = in_type_arg;
	tk.text = in_text;
	tk.line = tk_line;
	if (tk.type == TK_ERROR) {
		_set_error(in_text);
	}
	return tk;
}

const uint32_t KCF_DATATYPE = CF_BLOCK | CF_GLOBAL_SPACE | CF_DATATYPE | CF_FUNC_DECL_PARAM_TYPE | CF_UNIFORM_TYPE;
const uint32_t KCF_SAMPLER_DATATYPE = CF_FUNC_DECL_PARAM_TYPE | CF_UNIFORM_TYPE;

// A keyword that no shader type or function restricts.
#define KEYWORD(m_token, m_text, m_flags) \
	{ \
		m_token, m_text, m_flags, {}, {} \
	}

const ShaderLanguage::KeyWord ShaderLanguage::keyword_list[] = {
	KEYWORD(TK_TRUE, "true", CF_BLOCK | CF_IF_DECL | CF_BOOLEAN),
	KEYWORD(TK_FALSE, "false", CF_BLOCK | CF_IF_DECL | CF_BOOLEAN),

	// data types

	KEYWORD(TK_TYPE_VOID, "void", CF_GLOBAL_SPACE),
	KEYWORD(TK_TYPE_BOOL, "bool", KCF_DATATYPE),
	KEYWORD(TK_TYPE_BVEC2, "bvec2", KCF_DATATYPE),
	KEYWORD(TK_TYPE_BVEC3, "bvec3", KCF_DATATYPE),
	KEYWORD(TK_TYPE_BVEC4, "bvec4", KCF_DATATYPE),
	KEYWORD(TK_TYPE_INT, "int", KCF_DATATYPE),
	KEYWORD(TK_TYPE_IVEC2, "ivec2", KCF_DATATYPE),
	KEYWORD(TK_TYPE_IVEC3, "ivec3", KCF_DATATYPE),
	KEYWORD(TK_TYPE_IVEC4, "ivec4", KCF_DATATYPE),
	KEYWORD(TK_TYPE_UINT, "uint", KCF_DATATYPE),
	KEYWORD(TK_TYPE_UVEC2, "uvec2", KCF_DATATYPE),
	KEYWORD(TK_TYPE_UVEC3, "uvec3", KCF_DATATYPE),
	KEYWORD(TK_TYPE_UVEC4, "uvec4", KCF_DATATYPE),
	KEYWORD(TK_TYPE_FLOAT, "float", KCF_DATATYPE | CF_VARYING_TYPE),
	KEYWORD(TK_TYPE_VEC2, "vec2", KCF_DATATYPE | CF_VARYING_TYPE),
	KEYWORD(TK_TYPE_VEC3, "vec3", KCF_DATATYPE | CF_VARYING_TYPE),
	KEYWORD(TK_TYPE_VEC4, "vec4", KCF_DATATYPE | CF_VARYING_TYPE),
	KEYWORD(TK_TYPE_MAT2, "mat2", KCF_DATATYPE | CF_VARYING_TYPE),
	KEYWORD(TK_TYPE_MAT3, "mat3", KCF_DATATYPE | CF_VARYING_TYPE),
	KEYWORD(TK_TYPE_MAT4, "mat4", KCF_DATATYPE | CF_VARYING_TYPE),
	KEYWORD(TK_TYPE_SAMPLER2D, "sampler2D", KCF_SAMPLER_DATATYPE),
	KEYWORD(TK_TYPE_ISAMPLER2D, "isampler2D", KCF_SAMPLER_DATATYPE),
	KEYWORD(TK_TYPE_USAMPLER2D, "usampler2D", KCF_SAMPLER_DATATYPE),
	KEYWORD(TK_TYPE_SAMPLER2DARRAY, "sampler2DArray", KCF_SAMPLER_DATATYPE),
	KEYWORD(TK_TYPE_ISAMPLER2DARRAY, "isampler2DArray", KCF_SAMPLER_DATATYPE),
	KEYWORD(TK_TYPE_USAMPLER2DARRAY, "usampler2DArray", KCF_SAMPLER_DATATYPE),
	KEYWORD(TK_TYPE_SAMPLER3D, "sampler3D", KCF_SAMPLER_DATATYPE),
	KEYWORD(TK_TYPE_ISAMPLER3D, "isampler3D", KCF_SAMPLER_DATATYPE),
	KEYWORD(TK_TYPE_USAMPLER3D, "usampler3D", KCF_SAMPLER_DATATYPE),
	KEYWORD(TK_TYPE_SAMPLERCUBE, "samplerCube", KCF_SAMPLER_DATATYPE),
	KEYWORD(TK_TYPE_SAMPLERCUBEARRAY, "samplerCubeArray", KCF_SAMPLER_DATATYPE),
	KEYWORD(TK_TYPE_SAMPLEREXT, "samplerExternalOES", KCF_SAMPLER_DATATYPE),

	// interpolation qualifiers

	KEYWORD(TK_INTERPOLATION_FLAT, "flat", CF_INTERPOLATION_QUALIFIER),
	KEYWORD(TK_INTERPOLATION_SMOOTH, "smooth", CF_INTERPOLATION_QUALIFIER),

	// precision modifiers

	KEYWORD(TK_PRECISION_LOW, "lowp", CF_BLOCK | CF_PRECISION_MODIFIER),
	KEYWORD(TK_PRECISION_MID, "mediump", CF_BLOCK | CF_PRECISION_MODIFIER),
	KEYWORD(TK_PRECISION_HIGH, "highp", CF_BLOCK | CF_PRECISION_MODIFIER),

	// global space keywords

	KEYWORD(TK_UNIFORM, "uniform", CF_GLOBAL_SPACE | CF_UNIFORM_KEYWORD),
	KEYWORD(TK_UNIFORM_GROUP, "group_uniforms", CF_GLOBAL_SPACE),
	{ TK_VARYING, "varying", CF_GLOBAL_SPACE, { "particles", "sky", "fog" }, {} },
	KEYWORD(TK_CONST, "const", CF_BLOCK | CF_GLOBAL_SPACE | CF_CONST_KEYWORD),
	KEYWORD(TK_STRUCT, "struct", CF_GLOBAL_SPACE),
	KEYWORD(TK_SHADER_TYPE, "shader_type", CF_SHADER_TYPE),
	KEYWORD(TK_RENDER_MODE, "render_mode", CF_GLOBAL_SPACE),
	KEYWORD(TK_STENCIL_MODE, "stencil_mode", CF_GLOBAL_SPACE),

	// uniform qualifiers

	KEYWORD(TK_INSTANCE, "instance", CF_GLOBAL_SPACE | CF_UNIFORM_QUALIFIER),
	KEYWORD(TK_GLOBAL, "global", CF_GLOBAL_SPACE | CF_UNIFORM_QUALIFIER),

	// block keywords

	KEYWORD(TK_CF_IF, "if", CF_BLOCK),
	KEYWORD(TK_CF_ELSE, "else", CF_BLOCK),
	KEYWORD(TK_CF_FOR, "for", CF_BLOCK),
	KEYWORD(TK_CF_WHILE, "while", CF_BLOCK),
	KEYWORD(TK_CF_DO, "do", CF_BLOCK),
	KEYWORD(TK_CF_SWITCH, "switch", CF_BLOCK),
	KEYWORD(TK_CF_CASE, "case", CF_BLOCK),
	KEYWORD(TK_CF_DEFAULT, "default", CF_BLOCK),
	KEYWORD(TK_CF_BREAK, "break", CF_BLOCK),
	KEYWORD(TK_CF_CONTINUE, "continue", CF_BLOCK),
	KEYWORD(TK_CF_RETURN, "return", CF_BLOCK),
	{ TK_CF_DISCARD, "discard", CF_BLOCK, { "particles", "sky", "fog" }, { "vertex" } },

	// function specifier keywords

	KEYWORD(TK_ARG_IN, "in", CF_FUNC_DECL_PARAM_SPEC),
	KEYWORD(TK_ARG_OUT, "out", CF_FUNC_DECL_PARAM_SPEC),
	KEYWORD(TK_ARG_INOUT, "inout", CF_FUNC_DECL_PARAM_SPEC),

	// hints

	KEYWORD(TK_HINT_SOURCE_COLOR, "source_color", CF_UNSPECIFIED),
	KEYWORD(TK_HINT_COLOR_CONVERSION_DISABLED, "color_conversion_disabled", CF_UNSPECIFIED),
	KEYWORD(TK_HINT_RANGE, "hint_range", CF_UNSPECIFIED),
	KEYWORD(TK_HINT_ENUM, "hint_enum", CF_UNSPECIFIED),
	KEYWORD(TK_HINT_INSTANCE_INDEX, "instance_index", CF_UNSPECIFIED),

	// sampler hints

	KEYWORD(TK_HINT_NORMAL_TEXTURE, "hint_normal", CF_UNSPECIFIED),
	KEYWORD(TK_HINT_DEFAULT_WHITE_TEXTURE, "hint_default_white", CF_UNSPECIFIED),
	KEYWORD(TK_HINT_DEFAULT_BLACK_TEXTURE, "hint_default_black", CF_UNSPECIFIED),
	KEYWORD(TK_HINT_DEFAULT_TRANSPARENT_TEXTURE, "hint_default_transparent", CF_UNSPECIFIED),
	KEYWORD(TK_HINT_ANISOTROPY_TEXTURE, "hint_anisotropy", CF_UNSPECIFIED),
	KEYWORD(TK_HINT_ROUGHNESS_R, "hint_roughness_r", CF_UNSPECIFIED),
	KEYWORD(TK_HINT_ROUGHNESS_G, "hint_roughness_g", CF_UNSPECIFIED),
	KEYWORD(TK_HINT_ROUGHNESS_B, "hint_roughness_b", CF_UNSPECIFIED),
	KEYWORD(TK_HINT_ROUGHNESS_A, "hint_roughness_a", CF_UNSPECIFIED),
	KEYWORD(TK_HINT_ROUGHNESS_NORMAL_TEXTURE, "hint_roughness_normal", CF_UNSPECIFIED),
	KEYWORD(TK_HINT_ROUGHNESS_GRAY, "hint_roughness_gray", CF_UNSPECIFIED),
	KEYWORD(TK_HINT_SCREEN_TEXTURE, "hint_screen_texture", CF_UNSPECIFIED),
	KEYWORD(TK_HINT_NORMAL_ROUGHNESS_TEXTURE, "hint_normal_roughness_texture", CF_UNSPECIFIED),
	KEYWORD(TK_HINT_DEPTH_TEXTURE, "hint_depth_texture", CF_UNSPECIFIED),

	KEYWORD(TK_HINT_BLIT_SOURCE0, "hint_blit_source0", CF_UNSPECIFIED),
	KEYWORD(TK_HINT_BLIT_SOURCE1, "hint_blit_source1", CF_UNSPECIFIED),
	KEYWORD(TK_HINT_BLIT_SOURCE2, "hint_blit_source2", CF_UNSPECIFIED),
	KEYWORD(TK_HINT_BLIT_SOURCE3, "hint_blit_source3", CF_UNSPECIFIED),

	KEYWORD(TK_FILTER_NEAREST, "filter_nearest", CF_UNSPECIFIED),
	KEYWORD(TK_FILTER_LINEAR, "filter_linear", CF_UNSPECIFIED),
	KEYWORD(TK_FILTER_NEAREST_MIPMAP, "filter_nearest_mipmap", CF_UNSPECIFIED),
	KEYWORD(TK_FILTER_LINEAR_MIPMAP, "filter_linear_mipmap", CF_UNSPECIFIED),
	KEYWORD(TK_FILTER_NEAREST_MIPMAP_ANISOTROPIC, "filter_nearest_mipmap_anisotropic", CF_UNSPECIFIED),
	KEYWORD(TK_FILTER_LINEAR_MIPMAP_ANISOTROPIC, "filter_linear_mipmap_anisotropic", CF_UNSPECIFIED),
	KEYWORD(TK_REPEAT_ENABLE, "repeat_enable", CF_UNSPECIFIED),
	KEYWORD(TK_REPEAT_DISABLE, "repeat_disable", CF_UNSPECIFIED),

	// usage flags

	KEYWORD(TK_HINT_NO_STORAGE, "no_storage", CF_UNSPECIFIED),
	KEYWORD(TK_HINT_NO_EDITOR, "no_editor", CF_UNSPECIFIED),

	{ TK_ERROR, nullptr, CF_UNSPECIFIED, {}, {} }
};

#undef KEYWORD

bool ShaderLanguage::_lookup_next(Token &out_tk) {
	const TkPos start = _get_tkpos();
	_get_token(); // The token under the cursor.
	const Token following = _get_token();
	_set_tkpos(start);
	if (following.line != start.tk_line) {
		return false;
	}
	out_tk = following;
	return true;
}

ShaderLanguage::Token ShaderLanguage::_peek() {
	const TkPos start = _get_tkpos();
	const Token next = _get_token();
	_set_tkpos(start);
	return next;
}

String ShaderLanguage::token_debug(const String &in_code_arg) {
	clear();
	code = in_code_arg;

	String listing;
	for (Token tk = _get_token(); tk.type != TK_EOF && tk.type != TK_ERROR; tk = _get_token()) {
		listing += itos(tk_line) + ": " + get_token_text(tk) + "\n";
	}
	return listing;
}

bool ShaderLanguage::is_token_variable_datatype(TokenType in_type_arg) {
	return (
			in_type_arg == TK_TYPE_VOID ||
			in_type_arg == TK_TYPE_BOOL ||
			in_type_arg == TK_TYPE_BVEC2 ||
			in_type_arg == TK_TYPE_BVEC3 ||
			in_type_arg == TK_TYPE_BVEC4 ||
			in_type_arg == TK_TYPE_INT ||
			in_type_arg == TK_TYPE_IVEC2 ||
			in_type_arg == TK_TYPE_IVEC3 ||
			in_type_arg == TK_TYPE_IVEC4 ||
			in_type_arg == TK_TYPE_UINT ||
			in_type_arg == TK_TYPE_UVEC2 ||
			in_type_arg == TK_TYPE_UVEC3 ||
			in_type_arg == TK_TYPE_UVEC4 ||
			in_type_arg == TK_TYPE_FLOAT ||
			in_type_arg == TK_TYPE_VEC2 ||
			in_type_arg == TK_TYPE_VEC3 ||
			in_type_arg == TK_TYPE_VEC4 ||
			in_type_arg == TK_TYPE_MAT2 ||
			in_type_arg == TK_TYPE_MAT3 ||
			in_type_arg == TK_TYPE_MAT4);
}

bool ShaderLanguage::is_token_datatype(TokenType in_type_arg) {
	return (
			in_type_arg == TK_TYPE_VOID ||
			in_type_arg == TK_TYPE_BOOL ||
			in_type_arg == TK_TYPE_BVEC2 ||
			in_type_arg == TK_TYPE_BVEC3 ||
			in_type_arg == TK_TYPE_BVEC4 ||
			in_type_arg == TK_TYPE_INT ||
			in_type_arg == TK_TYPE_IVEC2 ||
			in_type_arg == TK_TYPE_IVEC3 ||
			in_type_arg == TK_TYPE_IVEC4 ||
			in_type_arg == TK_TYPE_UINT ||
			in_type_arg == TK_TYPE_UVEC2 ||
			in_type_arg == TK_TYPE_UVEC3 ||
			in_type_arg == TK_TYPE_UVEC4 ||
			in_type_arg == TK_TYPE_FLOAT ||
			in_type_arg == TK_TYPE_VEC2 ||
			in_type_arg == TK_TYPE_VEC3 ||
			in_type_arg == TK_TYPE_VEC4 ||
			in_type_arg == TK_TYPE_MAT2 ||
			in_type_arg == TK_TYPE_MAT3 ||
			in_type_arg == TK_TYPE_MAT4 ||
			in_type_arg == TK_TYPE_SAMPLER2D ||
			in_type_arg == TK_TYPE_ISAMPLER2D ||
			in_type_arg == TK_TYPE_USAMPLER2D ||
			in_type_arg == TK_TYPE_SAMPLER2DARRAY ||
			in_type_arg == TK_TYPE_ISAMPLER2DARRAY ||
			in_type_arg == TK_TYPE_USAMPLER2DARRAY ||
			in_type_arg == TK_TYPE_SAMPLER3D ||
			in_type_arg == TK_TYPE_ISAMPLER3D ||
			in_type_arg == TK_TYPE_USAMPLER3D ||
			in_type_arg == TK_TYPE_SAMPLERCUBE ||
			in_type_arg == TK_TYPE_SAMPLERCUBEARRAY ||
			in_type_arg == TK_TYPE_SAMPLEREXT);
}

ShaderLanguage::DataType ShaderLanguage::get_token_datatype(TokenType in_type_arg) {
	return DataType(in_type_arg - TK_TYPE_VOID);
}

bool ShaderLanguage::is_token_interpolation(TokenType in_type_arg) {
	return (
			in_type_arg == TK_INTERPOLATION_FLAT ||
			in_type_arg == TK_INTERPOLATION_SMOOTH);
}

ShaderLanguage::DataInterpolation ShaderLanguage::get_token_interpolation(TokenType in_type_arg) {
	if (in_type_arg == TK_INTERPOLATION_FLAT) {
		return INTERPOLATION_FLAT;
	} else {
		return INTERPOLATION_SMOOTH;
	}
}

bool ShaderLanguage::is_token_precision(TokenType in_type_arg) {
	return (
			in_type_arg == TK_PRECISION_LOW ||
			in_type_arg == TK_PRECISION_MID ||
			in_type_arg == TK_PRECISION_HIGH);
}

bool ShaderLanguage::is_token_arg_qual(TokenType in_type_arg) {
	return (
			in_type_arg == TK_ARG_IN ||
			in_type_arg == TK_ARG_OUT ||
			in_type_arg == TK_ARG_INOUT);
}

ShaderLanguage::DataPrecision ShaderLanguage::get_token_precision(TokenType in_type_arg) {
	if (in_type_arg == TK_PRECISION_LOW) {
		return PRECISION_LOWP;
	} else if (in_type_arg == TK_PRECISION_HIGH) {
		return PRECISION_HIGHP;
	} else {
		return PRECISION_MEDIUMP;
	}
}

String ShaderLanguage::get_precision_name(DataPrecision in_type_arg) {
	static const char *const names[] = { "lowp", "mediump", "highp" };
	return unsigned(in_type_arg) < std_size(names) ? names[in_type_arg] : "";
}

String ShaderLanguage::get_interpolation_name(DataInterpolation in_interpolation) {
	static const char *const names[] = { "flat", "smooth" };
	return unsigned(in_interpolation) < std_size(names) ? names[in_interpolation] : "";
}

namespace shader_datatypes {

/* What is known about each shader type. The size is the number of bytes the type takes in a uniform buffer. Samplers, structs and void have no scalar components. */
struct Facts {
	const char *name;
	uint32_t size;
	uint32_t components;
};

/* One row for each DataType, in enum order, and a last row for TYPE_MAX. */
constexpr Facts facts[] = {
	{ "void", 0, 0 },
	{ "bool", 4, 1 },
	{ "bvec2", 8, 2 },
	{ "bvec3", 12, 3 },
	{ "bvec4", 16, 4 },
	{ "int", 4, 1 },
	{ "ivec2", 8, 2 },
	{ "ivec3", 12, 3 },
	{ "ivec4", 16, 4 },
	{ "uint", 4, 1 },
	{ "uvec2", 8, 2 },
	{ "uvec3", 12, 3 },
	{ "uvec4", 16, 4 },
	{ "float", 4, 1 },
	{ "vec2", 8, 2 },
	{ "vec3", 12, 3 },
	{ "vec4", 16, 4 },
	{ "mat2", 32, 4 },
	{ "mat3", 48, 9 },
	{ "mat4", 64, 16 },
	{ "sampler2D", 16, 0 },
	{ "isampler2D", 16, 0 },
	{ "usampler2D", 16, 0 },
	{ "sampler2DArray", 16, 0 },
	{ "isampler2DArray", 16, 0 },
	{ "usampler2DArray", 16, 0 },
	{ "sampler3D", 16, 0 },
	{ "isampler3D", 16, 0 },
	{ "usampler3D", 16, 0 },
	{ "samplerCube", 16, 0 },
	{ "samplerCubeArray", 16, 0 },
	{ "samplerExternalOES", 16, 0 },
	{ "struct", 0, 0 },
	{ "invalid", 0, 0 },
};

static_assert(std_size(facts) == ShaderLanguage::TYPE_MAX + 1);

bool has_facts(ShaderLanguage::DataType in_type) {
	return unsigned(in_type) <= unsigned(ShaderLanguage::TYPE_MAX);
}

} // namespace shader_datatypes

String ShaderLanguage::get_datatype_name(DataType in_type_arg) {
	return shader_datatypes::has_facts(in_type_arg) ? shader_datatypes::facts[in_type_arg].name : "";
}

uint32_t ShaderLanguage::get_datatype_size(DataType in_type_arg) {
	if (in_type_arg == TYPE_MAX || !shader_datatypes::has_facts(in_type_arg)) {
		RETURN_VALUE_AFTER_ERROR(0);
	}
	return shader_datatypes::facts[in_type_arg].size;
}

uint32_t ShaderLanguage::get_datatype_component_count(DataType in_type_arg) {
	return shader_datatypes::has_facts(in_type_arg) ? shader_datatypes::facts[in_type_arg].components : 0U;
}

String ShaderLanguage::get_uniform_hint_name(ShaderNode::Uniform::Hint in_hint) {
	/* The keyword that writes each hint, in the order of the Hint enum. A hint without a keyword has an empty name. */
	static const char *const hint_names[] = {
		"",
		"hint_range",
		"hint_enum",
		"source_color",
		"color_conversion_disabled",
		"hint_normal",
		"hint_roughness_normal",
		"hint_roughness_r",
		"hint_roughness_g",
		"hint_roughness_b",
		"hint_roughness_a",
		"hint_roughness_gray",
		"hint_default_black",
		"hint_default_white",
		"hint_default_transparent",
		"hint_anisotropy",
		"hint_screen_texture",
		"hint_blit_source0",
		"hint_blit_source1",
		"hint_blit_source2",
		"hint_blit_source3",
		"hint_normal_roughness_texture",
		"hint_depth_texture",
		"",
	};
	static_assert(std_size(hint_names) == ShaderNode::Uniform::HINT_MAX + 1);

	return unsigned(in_hint) <= unsigned(ShaderNode::Uniform::HINT_MAX) ? hint_names[in_hint] : "";
}

String ShaderLanguage::get_texture_filter_name(TextureFilter in_filter) {
	static const char *const names[] = {
		"filter_nearest", "filter_linear", "filter_nearest_mipmap", "filter_linear_mipmap",
		"filter_nearest_mipmap_anisotropic", "filter_linear_mipmap_anisotropic"
	};
	return unsigned(in_filter) < std_size(names) ? names[in_filter] : "";
}

String ShaderLanguage::get_texture_repeat_name(TextureRepeat in_repeat) {
	static const char *const names[] = { "repeat_disable", "repeat_enable" };
	return unsigned(in_repeat) < std_size(names) ? names[in_repeat] : "";
}

String ShaderLanguage::get_unset_property_usage_name(PropertyUsageFlags in_usage) {
	if (in_usage == PROPERTY_USAGE_STORAGE) {
		return "no_storage";
	}
	return in_usage == PROPERTY_USAGE_EDITOR ? "no_editor" : "";
}

bool ShaderLanguage::is_token_nonvoid_datatype(TokenType in_type_arg) {
	return is_token_datatype(in_type_arg) && in_type_arg != TK_TYPE_VOID;
}

void ShaderLanguage::clear() {
	// Lexer position and error report.
	tk_line = 1;
	char_idx = 0;
	error_line = 0;
	error_set = false;
	error_str = "";

	// Parser state, including the parsed nodes.
	while (nodes) {
		Node *doomed = nodes;
		nodes = nodes->next;
		heap_delete(doomed);
	}
	is_const_decl = false;
	last_name = StringName();
	last_type = IDENTIFIER_MAX;
	current_function = StringName();
	current_property_usage = PROPERTY_USAGE_DEFAULT;
	current_uniform_group_name = "";
	current_uniform_hint = ShaderNode::Uniform::HINT_NONE;
	current_uniform_filter = FILTER_DEFAULT;
	current_uniform_repeat = REPEAT_DEFAULT;
	current_uniform_instance_index_defined = false;

	// Includes and calls collected on the way.
	include_positions.clear();
	include_positions.push_back(FilePosition());
	include_markers_handled.clear();
	function_overload_count.clear();
	calls_info.clear();

	// What the editor completes against.
	completion_type = COMPLETION_NONE;
	completion_block = nullptr;
	completion_function = StringName();
	completion_struct = StringName();
	completion_class = TAG_GLOBAL;
	completion_base = TYPE_VOID;
	completion_base_array = false;

#ifdef DEBUG_ENABLED
	keyword_completion_context = CF_UNSPECIFIED;
	warnings.clear();
	used_functions.clear();
	used_structs.clear();
	used_constants.clear();
	used_varyings.clear();
	used_uniforms.clear();
	used_local_vars.clear();
#endif // DEBUG_ENABLED
}

#ifdef DEBUG_ENABLED
void ShaderLanguage::_parse_used_identifier(const StringName &in_identifier, IdentifierType in_type_arg, const StringName &in_function) {
	switch (in_type_arg) {
		case IdentifierType::IDENTIFIER_CONSTANT:
			if (HAS_WARNING(ShaderWarning::UNUSED_CONSTANT_FLAG) && used_constants.has(in_identifier)) {
				used_constants[in_identifier].used = true;
			}
			break;
		case IdentifierType::IDENTIFIER_VARYING:
			if (HAS_WARNING(ShaderWarning::UNUSED_VARYING_FLAG) && used_varyings.has(in_identifier)) {
				if (shader->varyings[in_identifier].stage == ShaderNode::Varying::STAGE_UNKNOWN) {
					used_varyings[in_identifier].used = true;
				}
			}
			break;
		case IdentifierType::IDENTIFIER_UNIFORM:
			if (HAS_WARNING(ShaderWarning::UNUSED_UNIFORM_FLAG) && used_uniforms.has(in_identifier)) {
				used_uniforms[in_identifier].used = true;
			}
			break;
		case IdentifierType::IDENTIFIER_FUNCTION:
			if (HAS_WARNING(ShaderWarning::UNUSED_FUNCTION_FLAG) && used_functions.has(in_identifier)) {
				used_functions[in_identifier].used = true;
			}
			break;
		case IdentifierType::IDENTIFIER_LOCAL_VAR:
			if (HAS_WARNING(ShaderWarning::UNUSED_LOCAL_VARIABLE_FLAG) && used_local_vars.has(in_function) && used_local_vars[in_function].has(in_identifier)) {
				used_local_vars[in_function][in_identifier].used = true;
			}
			break;
		default:
			break;
	}
}
#endif // DEBUG_ENABLED

bool ShaderLanguage::_find_identifier(const BlockNode *in_block_arg, bool in_allow_reassign, const FunctionInfo &in_function_info, const StringName &in_identifier, DataType *out_data_type, IdentifierType *out_type_arg, bool *out_is_const, int *out_array_size, StringName *out_struct_name, Vector<Scalar> *out_constant_values) {
	if (is_shader_inc) {
		for (int i = 0; i < RenderingSystemEnums::SHADER_MAX; i++) {
			for (const KeyValue<StringName, FunctionInfo> &E : ShaderTypes::get_singleton()->get_functions(RenderingSystemEnums::ShaderMode(i))) {
				if ((current_function == E.key || E.key == "global" || E.key == "constants") && E.value.built_ins.has(in_identifier)) {
					if (out_data_type) {
						*out_data_type = E.value.built_ins[in_identifier].type;
					}
					if (out_is_const) {
						*out_is_const = E.value.built_ins[in_identifier].constant;
					}
					if (out_type_arg) {
						*out_type_arg = IDENTIFIER_BUILTIN_VAR;
					}
					return true;
				}
			}
		}
	} else {
		if (in_function_info.built_ins.has(in_identifier)) {
			if (out_data_type) {
				*out_data_type = in_function_info.built_ins[in_identifier].type;
			}
			if (out_is_const) {
				*out_is_const = in_function_info.built_ins[in_identifier].constant;
			}
			if (out_constant_values) {
				*out_constant_values = in_function_info.built_ins[in_identifier].values;
			}
			if (out_type_arg) {
				*out_type_arg = IDENTIFIER_BUILTIN_VAR;
			}
			return true;
		}
	}

	if (in_function_info.stage_functions.has(in_identifier)) {
		if (out_data_type) {
			*out_data_type = in_function_info.stage_functions[in_identifier].return_type;
		}
		if (out_is_const) {
			*out_is_const = true;
		}
		if (out_type_arg) {
			*out_type_arg = IDENTIFIER_FUNCTION;
		}
		return true;
	}

	FunctionNode *function = nullptr;

	while (in_block_arg) {
		if (in_block_arg->variables.has(in_identifier)) {
			if (out_data_type) {
				*out_data_type = in_block_arg->variables[in_identifier].type;
			}
			if (out_is_const) {
				*out_is_const = in_block_arg->variables[in_identifier].is_const;
			}
			if (out_array_size) {
				*out_array_size = in_block_arg->variables[in_identifier].array_size;
			}
			if (out_struct_name) {
				*out_struct_name = in_block_arg->variables[in_identifier].struct_name;
			}
			if (out_constant_values && !in_block_arg->variables[in_identifier].values.is_empty()) {
				*out_constant_values = in_block_arg->variables[in_identifier].values;
			}
			if (out_type_arg) {
				*out_type_arg = IDENTIFIER_LOCAL_VAR;
			}
			return true;
		}

		if (in_block_arg->parent_function) {
			function = in_block_arg->parent_function;
			break;
		} else {
			if (in_allow_reassign) {
				break;
			}
			RETURN_VALUE_IF_NULL(in_block_arg->parent_block, false);
			in_block_arg = in_block_arg->parent_block;
		}
	}

	if (function) {
		for (int i = 0; i < function->arguments.size(); i++) {
			if (function->arguments[i].name == in_identifier) {
				if (out_data_type) {
					*out_data_type = function->arguments[i].type;
				}
				if (out_struct_name) {
					*out_struct_name = function->arguments[i].struct_name;
				}
				if (out_array_size) {
					*out_array_size = function->arguments[i].array_size;
				}
				if (out_is_const) {
					*out_is_const = function->arguments[i].is_const;
				}
				if (out_type_arg) {
					*out_type_arg = IDENTIFIER_FUNCTION_ARGUMENT;
				}
				return true;
			}
		}
	}

	if (shader->varyings.has(in_identifier)) {
		if (out_data_type) {
			*out_data_type = shader->varyings[in_identifier].type;
		}
		if (out_array_size) {
			*out_array_size = shader->varyings[in_identifier].array_size;
		}
		if (out_type_arg) {
			*out_type_arg = IDENTIFIER_VARYING;
		}
		return true;
	}

	if (shader->uniforms.has(in_identifier)) {
		if (out_data_type) {
			*out_data_type = shader->uniforms[in_identifier].type;
		}
		if (out_array_size) {
			*out_array_size = shader->uniforms[in_identifier].array_size;
		}
		if (out_type_arg) {
			*out_type_arg = IDENTIFIER_UNIFORM;
		}
		return true;
	}

	if (shader->constants.has(in_identifier)) {
		if (out_is_const) {
			*out_is_const = true;
		}
		if (out_data_type) {
			*out_data_type = shader->constants[in_identifier].type;
		}
		if (out_array_size) {
			*out_array_size = shader->constants[in_identifier].array_size;
		}
		if (out_struct_name) {
			*out_struct_name = shader->constants[in_identifier].struct_name;
		}
		if (out_constant_values && shader->constants[in_identifier].initializer) {
			Vector<Scalar> values = _get_node_values(in_block_arg, in_function_info, shader->constants[in_identifier].initializer);
			if (!values.is_empty()) {
				*out_constant_values = values;
			}
		}
		if (out_type_arg) {
			*out_type_arg = IDENTIFIER_CONSTANT;
		}
		return true;
	}

	for (int i = 0; i < shader->vfunctions.size(); i++) {
		if (!shader->vfunctions[i].callable) {
			continue;
		}

		if (shader->vfunctions[i].name == in_identifier) {
			if (out_data_type) {
				*out_data_type = shader->vfunctions[i].function->return_type;
			}
			if (out_array_size) {
				*out_array_size = shader->vfunctions[i].function->return_array_size;
			}
			if (out_type_arg) {
				*out_type_arg = IDENTIFIER_FUNCTION;
			}
			return true;
		}
	}

	return false;
}

Vector<ShaderLanguage::Scalar> ShaderLanguage::_get_node_values(const BlockNode *in_block_arg, const FunctionInfo &in_function_info, Node *in_node_arg) {
	Vector<Scalar> result;

	switch (in_node_arg->type) {
		case Node::NODE_TYPE_VARIABLE: {
			_find_identifier(in_block_arg, false, in_function_info, static_cast<VariableNode *>(in_node_arg)->name, nullptr, nullptr, nullptr, nullptr, nullptr, &result);
		} break;
		default: {
			result = in_node_arg->get_values();
		} break;
	}

	return result;
}

ShaderLanguage::Scalar ShaderLanguage::_eval_unary_scalar(const Scalar &in_a_arg, Operator in_op, DataType in_ret_type) {
	Scalar scalar;

	switch (in_op) {
		case OP_NOT: {
			scalar.boolean = !in_a_arg.boolean;
		} break;
		case OP_NEGATE: {
			if (in_ret_type >= TYPE_INT && in_ret_type <= TYPE_IVEC4) {
				scalar.sint = -in_a_arg.sint;
			} else if (in_ret_type >= TYPE_UINT && in_ret_type <= TYPE_UVEC4) {
				// Intentionally wrap the unsigned int value, because GLSL does.
				scalar.uint = 0 - in_a_arg.uint;
			} else { // float types
				scalar.real = -scalar.real;
			}
		} break;
		case OP_BIT_INVERT: {
			if (in_ret_type >= TYPE_INT && in_ret_type <= TYPE_IVEC4) {
				scalar.sint = ~in_a_arg.sint;
			} else { // uint types
				scalar.uint = ~in_a_arg.uint;
			}
		} break;
		default: {
		} break;
	}

	return scalar;
}

ShaderLanguage::Scalar ShaderLanguage::_eval_scalar(const Scalar &in_a_arg, const Scalar &in_b_arg, Operator in_op, DataType in_ret_type, bool &out_is_valid) {
	Scalar scalar;

	switch (in_op) {
		case OP_EQUAL: {
			scalar.boolean = in_a_arg.boolean == in_b_arg.boolean;
		} break;
		case OP_NOT_EQUAL: {
			scalar.boolean = in_a_arg.boolean != in_b_arg.boolean;
		} break;
		case OP_LESS: {
			if (in_ret_type == TYPE_INT) {
				scalar.boolean = in_a_arg.sint < in_b_arg.sint;
			} else if (in_ret_type == TYPE_UINT) {
				scalar.boolean = in_a_arg.uint < in_b_arg.uint;
			} else { // float type
				scalar.boolean = in_a_arg.real < in_b_arg.real;
			}
		} break;
		case OP_LESS_EQUAL: {
			if (in_ret_type == TYPE_INT) {
				scalar.boolean = in_a_arg.sint <= in_b_arg.sint;
			} else if (in_ret_type == TYPE_UINT) {
				scalar.boolean = in_a_arg.uint <= in_b_arg.uint;
			} else { // float type
				scalar.boolean = in_a_arg.real <= in_b_arg.real;
			}
		} break;
		case OP_GREATER: {
			if (in_ret_type == TYPE_INT) {
				scalar.boolean = in_a_arg.sint > in_b_arg.sint;
			} else if (in_ret_type == TYPE_UINT) {
				scalar.boolean = in_a_arg.uint > in_b_arg.uint;
			} else { // float type
				scalar.boolean = in_a_arg.real > in_b_arg.real;
			}
		} break;
		case OP_GREATER_EQUAL: {
			if (in_ret_type == TYPE_INT) {
				scalar.boolean = in_a_arg.sint >= in_b_arg.sint;
			} else if (in_ret_type == TYPE_UINT) {
				scalar.boolean = in_a_arg.uint >= in_b_arg.uint;
			} else { // float type
				scalar.boolean = in_a_arg.real >= in_b_arg.real;
			}
		} break;
		case OP_AND: {
			scalar.boolean = in_a_arg.boolean && in_b_arg.boolean;
		} break;
		case OP_OR: {
			scalar.boolean = in_a_arg.boolean || in_b_arg.boolean;
		} break;
		case OP_ADD: {
			if (in_ret_type >= TYPE_INT && in_ret_type <= TYPE_IVEC4) {
				scalar.sint = in_a_arg.sint + in_b_arg.sint;
			} else if (in_ret_type >= TYPE_UINT && in_ret_type <= TYPE_UVEC4) {
				scalar.uint = in_a_arg.uint + in_b_arg.uint;
			} else { // float + matrix types
				scalar.real = in_a_arg.real + in_b_arg.real;
			}
		} break;
		case OP_SUB: {
			if (in_ret_type >= TYPE_INT && in_ret_type <= TYPE_IVEC4) {
				scalar.sint = in_a_arg.sint - in_b_arg.sint;
			} else if (in_ret_type >= TYPE_UINT && in_ret_type <= TYPE_UVEC4) {
				scalar.uint = in_a_arg.uint - in_b_arg.uint;
			} else { // float + matrix types
				scalar.real = in_a_arg.real - in_b_arg.real;
			}
		} break;
		case OP_MUL: {
			if (in_ret_type >= TYPE_INT && in_ret_type <= TYPE_IVEC4) {
				scalar.sint = in_a_arg.sint * in_b_arg.sint;
			} else if (in_ret_type >= TYPE_UINT && in_ret_type <= TYPE_UVEC4) {
				scalar.uint = in_a_arg.uint * in_b_arg.uint;
			} else { // float + matrix types
				scalar.real = in_a_arg.real * in_b_arg.real;
			}
		} break;
		case OP_DIV: {
			if (in_ret_type >= TYPE_INT && in_ret_type <= TYPE_IVEC4) {
				if (in_b_arg.sint == 0) {
					_set_error(RTR("Division by zero error."));
					out_is_valid = false;
					break;
				}
				scalar.sint = in_a_arg.sint / in_b_arg.sint;
			} else if (in_ret_type == TYPE_UINT && in_ret_type <= TYPE_UVEC4) {
				if (in_b_arg.uint == 0U) {
					_set_error(RTR("Division by zero error."));
					out_is_valid = false;
					break;
				}
				scalar.uint = in_a_arg.uint / in_b_arg.uint;
			} else { // float + matrix types
				scalar.real = in_a_arg.real / in_b_arg.real;
			}
		} break;
		case OP_MOD: {
			if (in_ret_type >= TYPE_INT && in_ret_type <= TYPE_IVEC4) {
				if (in_b_arg.sint == 0) {
					_set_error(RTR("Modulo by zero error."));
					out_is_valid = false;
					break;
				}
				scalar.sint = in_a_arg.sint % in_b_arg.sint;
			} else { // uint types
				if (in_b_arg.uint == 0U) {
					_set_error(RTR("Modulo by zero error."));
					out_is_valid = false;
					break;
				}
				scalar.uint = in_a_arg.uint % in_b_arg.uint;
			}
		} break;
		case OP_SHIFT_LEFT: {
			if (in_ret_type >= TYPE_INT && in_ret_type <= TYPE_IVEC4) {
				scalar.sint = in_a_arg.sint << in_b_arg.sint;
			} else { // uint types
				scalar.uint = in_a_arg.uint << in_b_arg.uint;
			}
		} break;
		case OP_SHIFT_RIGHT: {
			if (in_ret_type >= TYPE_INT && in_ret_type <= TYPE_IVEC4) {
				scalar.sint = in_a_arg.sint >> in_b_arg.sint;
			} else { // uint types
				scalar.uint = in_a_arg.uint >> in_b_arg.uint;
			}
		} break;
		case OP_BIT_AND: {
			if (in_ret_type >= TYPE_INT && in_ret_type <= TYPE_IVEC4) {
				scalar.sint = in_a_arg.sint & in_b_arg.sint;
			} else { // uint types
				scalar.uint = in_a_arg.uint & in_b_arg.uint;
			}
		} break;
		case OP_BIT_OR: {
			if (in_ret_type >= TYPE_INT && in_ret_type <= TYPE_IVEC4) {
				scalar.sint = in_a_arg.sint | in_b_arg.sint;
			} else { // uint types
				scalar.uint = in_a_arg.uint | in_b_arg.uint;
			}
		} break;
		case OP_BIT_XOR: {
			if (in_ret_type >= TYPE_INT && in_ret_type <= TYPE_IVEC4) {
				scalar.sint = in_a_arg.sint ^ in_b_arg.sint;
			} else { // uint types
				scalar.uint = in_a_arg.uint ^ in_b_arg.uint;
			}
		} break;
		default: {
		} break;
	}

	return scalar;
}

// A constant can only be folded when each operand holds exactly the components its type declares.
template <typename Values>
static bool operands_complete(const Values &in_left, uint32_t in_left_count, const Values &in_right, uint32_t in_right_count) {
	return in_left.size() == in_left_count && in_right.size() == in_right_count;
}

Vector<ShaderLanguage::Scalar> ShaderLanguage::_eval_unary_vector(const Vector<Scalar> &in_va, DataType in_ret_type, Operator in_op) {
	if (in_va.size() != in_ret_type) {
		return Vector<Scalar>();
	}
	const uint32_t count = get_datatype_component_count(in_ret_type);
	Vector<Scalar> folded;
	folded.resize(count);
	Scalar *dest = folded.ptrw();
	for (uint32_t i = 0U; i < count; i++) {
		dest[i] = _eval_unary_scalar(in_va[i], in_op, in_ret_type);
	}
	return folded;
}

Vector<ShaderLanguage::Scalar> ShaderLanguage::_eval_vector(const Vector<Scalar> &in_va, const Vector<Scalar> &in_vb, DataType in_left_type, DataType in_right_type, DataType in_ret_type, Operator in_op, bool &out_is_valid) {
	const uint32_t left_count = get_datatype_component_count(in_left_type);
	const uint32_t right_count = get_datatype_component_count(in_right_type);
	if (!operands_complete(in_va, left_count, in_vb, right_count)) {
		return Vector<Scalar>();
	}

	// A scalar operand is repeated across every component of the other one.
	const uint32_t count = get_datatype_component_count(in_ret_type);
	Vector<Scalar> folded;
	folded.resize(count);
	Scalar *dest = folded.ptrw();
	for (uint32_t i = 0U; i < count; i++) {
		dest[i] = _eval_scalar(in_va[MIN(i, left_count - 1)], in_vb[MIN(i, right_count - 1)], in_op, in_ret_type, out_is_valid);
		if (!out_is_valid) {
			break;
		}
	}
	return folded;
}

Vector<ShaderLanguage::Scalar> ShaderLanguage::_eval_vector_transform(const Vector<Scalar> &in_va, const Vector<Scalar> &in_vb, DataType in_left_type, DataType in_right_type, DataType in_ret_type) {
	const uint32_t left_size = get_datatype_component_count(in_left_type);
	const uint32_t right_size = get_datatype_component_count(in_right_type);
	if (!operands_complete(in_va, left_size, in_vb, right_size)) {
		return Vector<Scalar>();
	}

	const uint32_t ret_size = get_datatype_component_count(in_ret_type);
	Vector<Scalar> value;
	value.resize_initialized(ret_size);

	Scalar *w = value.ptrw();
	switch (in_ret_type) {
		case TYPE_VEC2: {
			if (left_size == 2) { // v * m
				Vector2 v = Vector2(in_va[0].real, in_va[1].real);

				w[0].real = (in_vb[0].real * v.x + in_vb[1].real * v.y);
				w[1].real = (in_vb[2].real * v.x + in_vb[3].real * v.y);
			} else { // m * v
				Vector2 v = Vector2(in_vb[0].real, in_vb[1].real);

				w[0].real = (in_va[0].real * v.x + in_va[2].real * v.y);
				w[1].real = (in_va[1].real * v.x + in_va[3].real * v.y);
			}
		} break;
		case TYPE_VEC3: {
			if (left_size == 3) { // v * m
				Vector3 v = Vector3(in_va[0].real, in_va[1].real, in_va[2].real);

				w[0].real = (in_vb[0].real * v.x + in_vb[1].real * v.y + in_vb[2].real * v.z);
				w[1].real = (in_vb[3].real * v.x + in_vb[4].real * v.y + in_vb[5].real * v.z);
				w[2].real = (in_vb[6].real * v.x + in_vb[7].real * v.y + in_vb[8].real * v.z);
			} else { // m * v
				Vector3 v = Vector3(in_vb[0].real, in_vb[1].real, in_vb[2].real);

				w[0].real = (in_va[0].real * v.x + in_va[3].real * v.y + in_va[6].real * v.z);
				w[1].real = (in_va[1].real * v.x + in_va[4].real * v.y + in_va[7].real * v.z);
				w[2].real = (in_va[2].real * v.x + in_va[5].real * v.y + in_va[8].real * v.z);
			}
		} break;
		case TYPE_VEC4: {
			if (left_size == 4) { // v * m
				Vector4 v = Vector4(in_va[0].real, in_va[1].real, in_va[2].real, in_va[3].real);

				w[0].real = (in_vb[0].real * v.x + in_vb[1].real * v.y + in_vb[2].real * v.z + in_vb[3].real * v.w);
				w[1].real = (in_vb[4].real * v.x + in_vb[5].real * v.y + in_vb[6].real * v.z + in_vb[7].real * v.w);
				w[2].real = (in_vb[8].real * v.x + in_vb[9].real * v.y + in_vb[10].real * v.z + in_vb[11].real * v.w);
				w[3].real = (in_vb[12].real * v.x + in_vb[13].real * v.y + in_vb[14].real * v.z + in_vb[15].real * v.w);
			} else { // m * v
				Vector4 v = Vector4(in_vb[0].real, in_vb[1].real, in_vb[2].real, in_vb[3].real);

				w[0].real = (in_va[0].real * v.x + in_va[4].real * v.y + in_va[8].real * v.z + in_va[12].real * v.w);
				w[1].real = (in_va[1].real * v.x + in_va[5].real * v.y + in_va[9].real * v.z + in_va[13].real * v.w);
				w[2].real = (in_va[2].real * v.x + in_va[6].real * v.y + in_va[10].real * v.z + in_va[14].real * v.w);
				w[3].real = (in_va[3].real * v.x + in_va[7].real * v.y + in_va[11].real * v.z + in_va[15].real * v.w);
			}
		} break;
		default: {
		} break;
	}

	return value;
}

// Rows of the built-in function table. Argument lists are written without a terminator: the unlisted
// slots stay TYPE_VOID and nullptr. High end functions are hidden when the renderer is low end.
#define LIST_ITEMS(...) __VA_ARGS__
#define GLOBAL_FN(m_name, m_ret, m_args, m_names) { m_name, m_ret, { LIST_ITEMS m_args }, { LIST_ITEMS m_names }, TAG_GLOBAL, false }
#define GLOBAL_FN_HIGH_END(m_name, m_ret, m_args, m_names) { m_name, m_ret, { LIST_ITEMS m_args }, { LIST_ITEMS m_names }, TAG_GLOBAL, true }

const ShaderLanguage::BuiltinFuncDef ShaderLanguage::builtin_func_defs[] = {
	// Constructors.

	GLOBAL_FN("bvec2", TYPE_BVEC2, (TYPE_BOOL), ("")),
	GLOBAL_FN("bvec2", TYPE_BVEC2, (TYPE_BOOL, TYPE_BOOL), ("")),
	GLOBAL_FN("bvec3", TYPE_BVEC3, (TYPE_BOOL), ("")),
	GLOBAL_FN("bvec3", TYPE_BVEC3, (TYPE_BOOL, TYPE_BOOL, TYPE_BOOL), ("")),
	GLOBAL_FN("bvec3", TYPE_BVEC3, (TYPE_BVEC2, TYPE_BOOL), ("")),
	GLOBAL_FN("bvec3", TYPE_BVEC3, (TYPE_BOOL, TYPE_BVEC2), ("")),
	GLOBAL_FN("bvec4", TYPE_BVEC4, (TYPE_BOOL), ("")),
	GLOBAL_FN("bvec4", TYPE_BVEC4, (TYPE_BOOL, TYPE_BOOL, TYPE_BOOL, TYPE_BOOL), ("")),
	GLOBAL_FN("bvec4", TYPE_BVEC4, (TYPE_BOOL, TYPE_BVEC2, TYPE_BOOL), ("")),
	GLOBAL_FN("bvec4", TYPE_BVEC4, (TYPE_BVEC2, TYPE_BOOL, TYPE_BOOL), ("")),
	GLOBAL_FN("bvec4", TYPE_BVEC4, (TYPE_BOOL, TYPE_BOOL, TYPE_BVEC2), ("")),
	GLOBAL_FN("bvec4", TYPE_BVEC4, (TYPE_BOOL, TYPE_BVEC3), ("")),
	GLOBAL_FN("bvec4", TYPE_BVEC4, (TYPE_BVEC3, TYPE_BOOL), ("")),
	GLOBAL_FN("bvec4", TYPE_BVEC4, (TYPE_BVEC2, TYPE_BVEC2), ("")),

	GLOBAL_FN("vec2", TYPE_VEC2, (TYPE_FLOAT), ("")),
	GLOBAL_FN("vec2", TYPE_VEC2, (TYPE_FLOAT, TYPE_FLOAT), ("")),
	GLOBAL_FN("vec3", TYPE_VEC3, (TYPE_FLOAT), ("")),
	GLOBAL_FN("vec3", TYPE_VEC3, (TYPE_FLOAT, TYPE_FLOAT, TYPE_FLOAT), ("")),
	GLOBAL_FN("vec3", TYPE_VEC3, (TYPE_VEC2, TYPE_FLOAT), ("")),
	GLOBAL_FN("vec3", TYPE_VEC3, (TYPE_FLOAT, TYPE_VEC2), ("")),
	GLOBAL_FN("vec4", TYPE_VEC4, (TYPE_FLOAT), ("")),
	GLOBAL_FN("vec4", TYPE_VEC4, (TYPE_FLOAT, TYPE_FLOAT, TYPE_FLOAT, TYPE_FLOAT), ("")),
	GLOBAL_FN("vec4", TYPE_VEC4, (TYPE_FLOAT, TYPE_VEC2, TYPE_FLOAT), ("")),
	GLOBAL_FN("vec4", TYPE_VEC4, (TYPE_VEC2, TYPE_FLOAT, TYPE_FLOAT), ("")),
	GLOBAL_FN("vec4", TYPE_VEC4, (TYPE_FLOAT, TYPE_FLOAT, TYPE_VEC2), ("")),
	GLOBAL_FN("vec4", TYPE_VEC4, (TYPE_FLOAT, TYPE_VEC3), ("")),
	GLOBAL_FN("vec4", TYPE_VEC4, (TYPE_VEC3, TYPE_FLOAT), ("")),
	GLOBAL_FN("vec4", TYPE_VEC4, (TYPE_VEC2, TYPE_VEC2), ("")),

	GLOBAL_FN("ivec2", TYPE_IVEC2, (TYPE_INT), ("")),
	GLOBAL_FN("ivec2", TYPE_IVEC2, (TYPE_INT, TYPE_INT), ("")),
	GLOBAL_FN("ivec3", TYPE_IVEC3, (TYPE_INT), ("")),
	GLOBAL_FN("ivec3", TYPE_IVEC3, (TYPE_INT, TYPE_INT, TYPE_INT), ("")),
	GLOBAL_FN("ivec3", TYPE_IVEC3, (TYPE_IVEC2, TYPE_INT), ("")),
	GLOBAL_FN("ivec3", TYPE_IVEC3, (TYPE_INT, TYPE_IVEC2), ("")),
	GLOBAL_FN("ivec4", TYPE_IVEC4, (TYPE_INT), ("")),
	GLOBAL_FN("ivec4", TYPE_IVEC4, (TYPE_INT, TYPE_INT, TYPE_INT, TYPE_INT), ("")),
	GLOBAL_FN("ivec4", TYPE_IVEC4, (TYPE_INT, TYPE_IVEC2, TYPE_INT), ("")),
	GLOBAL_FN("ivec4", TYPE_IVEC4, (TYPE_IVEC2, TYPE_INT, TYPE_INT), ("")),
	GLOBAL_FN("ivec4", TYPE_IVEC4, (TYPE_INT, TYPE_INT, TYPE_IVEC2), ("")),
	GLOBAL_FN("ivec4", TYPE_IVEC4, (TYPE_INT, TYPE_IVEC3), ("")),
	GLOBAL_FN("ivec4", TYPE_IVEC4, (TYPE_IVEC3, TYPE_INT), ("")),
	GLOBAL_FN("ivec4", TYPE_IVEC4, (TYPE_IVEC2, TYPE_IVEC2), ("")),

	GLOBAL_FN("uvec2", TYPE_UVEC2, (TYPE_UINT), ("")),
	GLOBAL_FN("uvec2", TYPE_UVEC2, (TYPE_UINT, TYPE_UINT), ("")),
	GLOBAL_FN("uvec3", TYPE_UVEC3, (TYPE_UINT), ("")),
	GLOBAL_FN("uvec3", TYPE_UVEC3, (TYPE_UINT, TYPE_UINT, TYPE_UINT), ("")),
	GLOBAL_FN("uvec3", TYPE_UVEC3, (TYPE_UVEC2, TYPE_UINT), ("")),
	GLOBAL_FN("uvec3", TYPE_UVEC3, (TYPE_UINT, TYPE_UVEC2), ("")),
	GLOBAL_FN("uvec4", TYPE_UVEC4, (TYPE_UINT), ("")),
	GLOBAL_FN("uvec4", TYPE_UVEC4, (TYPE_UINT, TYPE_UINT, TYPE_UINT, TYPE_UINT), ("")),
	GLOBAL_FN("uvec4", TYPE_UVEC4, (TYPE_UINT, TYPE_UVEC2, TYPE_UINT), ("")),
	GLOBAL_FN("uvec4", TYPE_UVEC4, (TYPE_UVEC2, TYPE_UINT, TYPE_UINT), ("")),
	GLOBAL_FN("uvec4", TYPE_UVEC4, (TYPE_UINT, TYPE_UINT, TYPE_UVEC2), ("")),
	GLOBAL_FN("uvec4", TYPE_UVEC4, (TYPE_UINT, TYPE_UVEC3), ("")),
	GLOBAL_FN("uvec4", TYPE_UVEC4, (TYPE_UVEC3, TYPE_UINT), ("")),
	GLOBAL_FN("uvec4", TYPE_UVEC4, (TYPE_UVEC2, TYPE_UVEC2), ("")),

	GLOBAL_FN("mat2", TYPE_MAT2, (TYPE_VEC2, TYPE_VEC2), ("")),
	GLOBAL_FN("mat3", TYPE_MAT3, (TYPE_VEC3, TYPE_VEC3, TYPE_VEC3), ("")),
	GLOBAL_FN("mat4", TYPE_MAT4, (TYPE_VEC4, TYPE_VEC4, TYPE_VEC4, TYPE_VEC4), ("")),

	GLOBAL_FN("mat2", TYPE_MAT2, (TYPE_FLOAT), ("")),
	GLOBAL_FN("mat3", TYPE_MAT3, (TYPE_FLOAT), ("")),
	GLOBAL_FN("mat4", TYPE_MAT4, (TYPE_FLOAT), ("")),

	// Conversion scalars.

	GLOBAL_FN("int", TYPE_INT, (TYPE_BOOL), ("")),
	GLOBAL_FN("int", TYPE_INT, (TYPE_INT), ("")),
	GLOBAL_FN("int", TYPE_INT, (TYPE_UINT), ("")),
	GLOBAL_FN("int", TYPE_INT, (TYPE_FLOAT), ("")),

	GLOBAL_FN("float", TYPE_FLOAT, (TYPE_BOOL), ("")),
	GLOBAL_FN("float", TYPE_FLOAT, (TYPE_INT), ("")),
	GLOBAL_FN("float", TYPE_FLOAT, (TYPE_UINT), ("")),
	GLOBAL_FN("float", TYPE_FLOAT, (TYPE_FLOAT), ("")),

	GLOBAL_FN("uint", TYPE_UINT, (TYPE_BOOL), ("")),
	GLOBAL_FN("uint", TYPE_UINT, (TYPE_INT), ("")),
	GLOBAL_FN("uint", TYPE_UINT, (TYPE_UINT), ("")),
	GLOBAL_FN("uint", TYPE_UINT, (TYPE_FLOAT), ("")),

	GLOBAL_FN("bool", TYPE_BOOL, (TYPE_BOOL), ("")),
	GLOBAL_FN("bool", TYPE_BOOL, (TYPE_INT), ("")),
	GLOBAL_FN("bool", TYPE_BOOL, (TYPE_UINT), ("")),
	GLOBAL_FN("bool", TYPE_BOOL, (TYPE_FLOAT), ("")),

	// Conversion vectors.

	GLOBAL_FN("ivec2", TYPE_IVEC2, (TYPE_BVEC2), ("")),
	GLOBAL_FN("ivec2", TYPE_IVEC2, (TYPE_IVEC2), ("")),
	GLOBAL_FN("ivec2", TYPE_IVEC2, (TYPE_UVEC2), ("")),
	GLOBAL_FN("ivec2", TYPE_IVEC2, (TYPE_VEC2), ("")),

	GLOBAL_FN("vec2", TYPE_VEC2, (TYPE_BVEC2), ("")),
	GLOBAL_FN("vec2", TYPE_VEC2, (TYPE_IVEC2), ("")),
	GLOBAL_FN("vec2", TYPE_VEC2, (TYPE_UVEC2), ("")),
	GLOBAL_FN("vec2", TYPE_VEC2, (TYPE_VEC2), ("")),

	GLOBAL_FN("uvec2", TYPE_UVEC2, (TYPE_BVEC2), ("")),
	GLOBAL_FN("uvec2", TYPE_UVEC2, (TYPE_IVEC2), ("")),
	GLOBAL_FN("uvec2", TYPE_UVEC2, (TYPE_UVEC2), ("")),
	GLOBAL_FN("uvec2", TYPE_UVEC2, (TYPE_VEC2), ("")),

	GLOBAL_FN("bvec2", TYPE_BVEC2, (TYPE_BVEC2), ("")),
	GLOBAL_FN("bvec2", TYPE_BVEC2, (TYPE_IVEC2), ("")),
	GLOBAL_FN("bvec2", TYPE_BVEC2, (TYPE_UVEC2), ("")),
	GLOBAL_FN("bvec2", TYPE_BVEC2, (TYPE_VEC2), ("")),

	GLOBAL_FN("ivec3", TYPE_IVEC3, (TYPE_BVEC3), ("")),
	GLOBAL_FN("ivec3", TYPE_IVEC3, (TYPE_IVEC3), ("")),
	GLOBAL_FN("ivec3", TYPE_IVEC3, (TYPE_UVEC3), ("")),
	GLOBAL_FN("ivec3", TYPE_IVEC3, (TYPE_VEC3), ("")),

	GLOBAL_FN("vec3", TYPE_VEC3, (TYPE_BVEC3), ("")),
	GLOBAL_FN("vec3", TYPE_VEC3, (TYPE_IVEC3), ("")),
	GLOBAL_FN("vec3", TYPE_VEC3, (TYPE_UVEC3), ("")),
	GLOBAL_FN("vec3", TYPE_VEC3, (TYPE_VEC3), ("")),

	GLOBAL_FN("uvec3", TYPE_UVEC3, (TYPE_BVEC3), ("")),
	GLOBAL_FN("uvec3", TYPE_UVEC3, (TYPE_IVEC3), ("")),
	GLOBAL_FN("uvec3", TYPE_UVEC3, (TYPE_UVEC3), ("")),
	GLOBAL_FN("uvec3", TYPE_UVEC3, (TYPE_VEC3), ("")),

	GLOBAL_FN("bvec3", TYPE_BVEC3, (TYPE_BVEC3), ("")),
	GLOBAL_FN("bvec3", TYPE_BVEC3, (TYPE_IVEC3), ("")),
	GLOBAL_FN("bvec3", TYPE_BVEC3, (TYPE_UVEC3), ("")),
	GLOBAL_FN("bvec3", TYPE_BVEC3, (TYPE_VEC3), ("")),

	GLOBAL_FN("ivec4", TYPE_IVEC4, (TYPE_BVEC4), ("")),
	GLOBAL_FN("ivec4", TYPE_IVEC4, (TYPE_IVEC4), ("")),
	GLOBAL_FN("ivec4", TYPE_IVEC4, (TYPE_UVEC4), ("")),
	GLOBAL_FN("ivec4", TYPE_IVEC4, (TYPE_VEC4), ("")),

	GLOBAL_FN("vec4", TYPE_VEC4, (TYPE_BVEC4), ("")),
	GLOBAL_FN("vec4", TYPE_VEC4, (TYPE_IVEC4), ("")),
	GLOBAL_FN("vec4", TYPE_VEC4, (TYPE_UVEC4), ("")),
	GLOBAL_FN("vec4", TYPE_VEC4, (TYPE_VEC4), ("")),

	GLOBAL_FN("uvec4", TYPE_UVEC4, (TYPE_BVEC4), ("")),
	GLOBAL_FN("uvec4", TYPE_UVEC4, (TYPE_IVEC4), ("")),
	GLOBAL_FN("uvec4", TYPE_UVEC4, (TYPE_UVEC4), ("")),
	GLOBAL_FN("uvec4", TYPE_UVEC4, (TYPE_VEC4), ("")),

	GLOBAL_FN("bvec4", TYPE_BVEC4, (TYPE_BVEC4), ("")),
	GLOBAL_FN("bvec4", TYPE_BVEC4, (TYPE_IVEC4), ("")),
	GLOBAL_FN("bvec4", TYPE_BVEC4, (TYPE_UVEC4), ("")),
	GLOBAL_FN("bvec4", TYPE_BVEC4, (TYPE_VEC4), ("")),

	// Conversion between matrixes.

	GLOBAL_FN("mat2", TYPE_MAT2, (TYPE_MAT3), ("")),
	GLOBAL_FN("mat2", TYPE_MAT2, (TYPE_MAT4), ("")),
	GLOBAL_FN("mat3", TYPE_MAT3, (TYPE_MAT2), ("")),
	GLOBAL_FN("mat3", TYPE_MAT3, (TYPE_MAT4), ("")),
	GLOBAL_FN("mat4", TYPE_MAT4, (TYPE_MAT2), ("")),
	GLOBAL_FN("mat4", TYPE_MAT4, (TYPE_MAT3), ("")),

	// Built-ins - trigonometric functions.
	// radians

	GLOBAL_FN("radians", TYPE_FLOAT, (TYPE_FLOAT), ("degrees")),
	GLOBAL_FN("radians", TYPE_VEC2, (TYPE_VEC2), ("degrees")),
	GLOBAL_FN("radians", TYPE_VEC3, (TYPE_VEC3), ("degrees")),
	GLOBAL_FN("radians", TYPE_VEC4, (TYPE_VEC4), ("degrees")),

	// degrees

	GLOBAL_FN("degrees", TYPE_FLOAT, (TYPE_FLOAT), ("radians")),
	GLOBAL_FN("degrees", TYPE_VEC2, (TYPE_VEC2), ("radians")),
	GLOBAL_FN("degrees", TYPE_VEC3, (TYPE_VEC3), ("radians")),
	GLOBAL_FN("degrees", TYPE_VEC4, (TYPE_VEC4), ("radians")),

	// sin

	GLOBAL_FN("sin", TYPE_FLOAT, (TYPE_FLOAT), ("angle")),
	GLOBAL_FN("sin", TYPE_VEC2, (TYPE_VEC2), ("angle")),
	GLOBAL_FN("sin", TYPE_VEC3, (TYPE_VEC3), ("angle")),
	GLOBAL_FN("sin", TYPE_VEC4, (TYPE_VEC4), ("angle")),

	// cos

	GLOBAL_FN("cos", TYPE_FLOAT, (TYPE_FLOAT), ("angle")),
	GLOBAL_FN("cos", TYPE_VEC2, (TYPE_VEC2), ("angle")),
	GLOBAL_FN("cos", TYPE_VEC3, (TYPE_VEC3), ("angle")),
	GLOBAL_FN("cos", TYPE_VEC4, (TYPE_VEC4), ("angle")),

	// tan

	GLOBAL_FN("tan", TYPE_FLOAT, (TYPE_FLOAT), ("angle")),
	GLOBAL_FN("tan", TYPE_VEC2, (TYPE_VEC2), ("angle")),
	GLOBAL_FN("tan", TYPE_VEC3, (TYPE_VEC3), ("angle")),
	GLOBAL_FN("tan", TYPE_VEC4, (TYPE_VEC4), ("angle")),

	// asin

	GLOBAL_FN("asin", TYPE_FLOAT, (TYPE_FLOAT), ("x")),
	GLOBAL_FN("asin", TYPE_VEC2, (TYPE_VEC2), ("x")),
	GLOBAL_FN("asin", TYPE_VEC3, (TYPE_VEC3), ("x")),
	GLOBAL_FN("asin", TYPE_VEC4, (TYPE_VEC4), ("x")),

	// acos

	GLOBAL_FN("acos", TYPE_FLOAT, (TYPE_FLOAT), ("x")),
	GLOBAL_FN("acos", TYPE_VEC2, (TYPE_VEC2), ("x")),
	GLOBAL_FN("acos", TYPE_VEC3, (TYPE_VEC3), ("x")),
	GLOBAL_FN("acos", TYPE_VEC4, (TYPE_VEC4), ("x")),

	// atan

	GLOBAL_FN("atan", TYPE_FLOAT, (TYPE_FLOAT), ("y_over_x")),
	GLOBAL_FN("atan", TYPE_VEC2, (TYPE_VEC2), ("y_over_x")),
	GLOBAL_FN("atan", TYPE_VEC3, (TYPE_VEC3), ("y_over_x")),
	GLOBAL_FN("atan", TYPE_VEC4, (TYPE_VEC4), ("y_over_x")),
	GLOBAL_FN("atan", TYPE_FLOAT, (TYPE_FLOAT, TYPE_FLOAT), ("y", "x")),
	GLOBAL_FN("atan", TYPE_VEC2, (TYPE_VEC2, TYPE_VEC2), ("y", "x")),
	GLOBAL_FN("atan", TYPE_VEC3, (TYPE_VEC3, TYPE_VEC3), ("y", "x")),
	GLOBAL_FN("atan", TYPE_VEC4, (TYPE_VEC4, TYPE_VEC4), ("y", "x")),

	// sinh

	GLOBAL_FN("sinh", TYPE_FLOAT, (TYPE_FLOAT), ("x")),
	GLOBAL_FN("sinh", TYPE_VEC2, (TYPE_VEC2), ("x")),
	GLOBAL_FN("sinh", TYPE_VEC3, (TYPE_VEC3), ("x")),
	GLOBAL_FN("sinh", TYPE_VEC4, (TYPE_VEC4), ("x")),

	// cosh

	GLOBAL_FN("cosh", TYPE_FLOAT, (TYPE_FLOAT), ("x")),
	GLOBAL_FN("cosh", TYPE_VEC2, (TYPE_VEC2), ("x")),
	GLOBAL_FN("cosh", TYPE_VEC3, (TYPE_VEC3), ("x")),
	GLOBAL_FN("cosh", TYPE_VEC4, (TYPE_VEC4), ("x")),

	// tanh

	GLOBAL_FN("tanh", TYPE_FLOAT, (TYPE_FLOAT), ("x")),
	GLOBAL_FN("tanh", TYPE_VEC2, (TYPE_VEC2), ("x")),
	GLOBAL_FN("tanh", TYPE_VEC3, (TYPE_VEC3), ("x")),
	GLOBAL_FN("tanh", TYPE_VEC4, (TYPE_VEC4), ("x")),

	// asinh

	GLOBAL_FN("asinh", TYPE_FLOAT, (TYPE_FLOAT), ("x")),
	GLOBAL_FN("asinh", TYPE_VEC2, (TYPE_VEC2), ("x")),
	GLOBAL_FN("asinh", TYPE_VEC3, (TYPE_VEC3), ("x")),
	GLOBAL_FN("asinh", TYPE_VEC4, (TYPE_VEC4), ("x")),

	// acosh

	GLOBAL_FN("acosh", TYPE_FLOAT, (TYPE_FLOAT), ("x")),
	GLOBAL_FN("acosh", TYPE_VEC2, (TYPE_VEC2), ("x")),
	GLOBAL_FN("acosh", TYPE_VEC3, (TYPE_VEC3), ("x")),
	GLOBAL_FN("acosh", TYPE_VEC4, (TYPE_VEC4), ("x")),

	// atanh

	GLOBAL_FN("atanh", TYPE_FLOAT, (TYPE_FLOAT), ("x")),
	GLOBAL_FN("atanh", TYPE_VEC2, (TYPE_VEC2), ("x")),
	GLOBAL_FN("atanh", TYPE_VEC3, (TYPE_VEC3), ("x")),
	GLOBAL_FN("atanh", TYPE_VEC4, (TYPE_VEC4), ("x")),

	// Builtins - exponential functions.
	// pow

	GLOBAL_FN("pow", TYPE_FLOAT, (TYPE_FLOAT, TYPE_FLOAT), ("x", "y")),
	GLOBAL_FN("pow", TYPE_VEC2, (TYPE_VEC2, TYPE_VEC2), ("x", "y")),
	GLOBAL_FN("pow", TYPE_VEC3, (TYPE_VEC3, TYPE_VEC3), ("x", "y")),
	GLOBAL_FN("pow", TYPE_VEC4, (TYPE_VEC4, TYPE_VEC4), ("x", "y")),

	// exp

	GLOBAL_FN("exp", TYPE_FLOAT, (TYPE_FLOAT), ("x")),
	GLOBAL_FN("exp", TYPE_VEC2, (TYPE_VEC2), ("x")),
	GLOBAL_FN("exp", TYPE_VEC3, (TYPE_VEC3), ("x")),
	GLOBAL_FN("exp", TYPE_VEC4, (TYPE_VEC4), ("x")),

	// log

	GLOBAL_FN("log", TYPE_FLOAT, (TYPE_FLOAT), ("x")),
	GLOBAL_FN("log", TYPE_VEC2, (TYPE_VEC2), ("x")),
	GLOBAL_FN("log", TYPE_VEC3, (TYPE_VEC3), ("x")),
	GLOBAL_FN("log", TYPE_VEC4, (TYPE_VEC4), ("x")),

	// exp2

	GLOBAL_FN("exp2", TYPE_FLOAT, (TYPE_FLOAT), ("x")),
	GLOBAL_FN("exp2", TYPE_VEC2, (TYPE_VEC2), ("x")),
	GLOBAL_FN("exp2", TYPE_VEC3, (TYPE_VEC3), ("x")),
	GLOBAL_FN("exp2", TYPE_VEC4, (TYPE_VEC4), ("x")),

	// log2

	GLOBAL_FN("log2", TYPE_FLOAT, (TYPE_FLOAT), ("x")),
	GLOBAL_FN("log2", TYPE_VEC2, (TYPE_VEC2), ("x")),
	GLOBAL_FN("log2", TYPE_VEC3, (TYPE_VEC3), ("x")),
	GLOBAL_FN("log2", TYPE_VEC4, (TYPE_VEC4), ("x")),

	// sqrt

	GLOBAL_FN("sqrt", TYPE_FLOAT, (TYPE_FLOAT), ("x")),
	GLOBAL_FN("sqrt", TYPE_VEC2, (TYPE_VEC2), ("x")),
	GLOBAL_FN("sqrt", TYPE_VEC3, (TYPE_VEC3), ("x")),
	GLOBAL_FN("sqrt", TYPE_VEC4, (TYPE_VEC4), ("x")),

	// inversesqrt

	GLOBAL_FN("inversesqrt", TYPE_FLOAT, (TYPE_FLOAT), ("x")),
	GLOBAL_FN("inversesqrt", TYPE_VEC2, (TYPE_VEC2), ("x")),
	GLOBAL_FN("inversesqrt", TYPE_VEC3, (TYPE_VEC3), ("x")),
	GLOBAL_FN("inversesqrt", TYPE_VEC4, (TYPE_VEC4), ("x")),

	// Built-ins - common functions.
	// abs

	GLOBAL_FN("abs", TYPE_FLOAT, (TYPE_FLOAT), ("x")),
	GLOBAL_FN("abs", TYPE_VEC2, (TYPE_VEC2), ("x")),
	GLOBAL_FN("abs", TYPE_VEC3, (TYPE_VEC3), ("x")),
	GLOBAL_FN("abs", TYPE_VEC4, (TYPE_VEC4), ("x")),

	GLOBAL_FN("abs", TYPE_INT, (TYPE_INT), ("x")),
	GLOBAL_FN("abs", TYPE_IVEC2, (TYPE_IVEC2), ("x")),
	GLOBAL_FN("abs", TYPE_IVEC3, (TYPE_IVEC3), ("x")),
	GLOBAL_FN("abs", TYPE_IVEC4, (TYPE_IVEC4), ("x")),

	// sign

	GLOBAL_FN("sign", TYPE_FLOAT, (TYPE_FLOAT), ("x")),
	GLOBAL_FN("sign", TYPE_VEC2, (TYPE_VEC2), ("x")),
	GLOBAL_FN("sign", TYPE_VEC3, (TYPE_VEC3), ("x")),
	GLOBAL_FN("sign", TYPE_VEC4, (TYPE_VEC4), ("x")),

	GLOBAL_FN("sign", TYPE_INT, (TYPE_INT), ("x")),
	GLOBAL_FN("sign", TYPE_IVEC2, (TYPE_IVEC2), ("x")),
	GLOBAL_FN("sign", TYPE_IVEC3, (TYPE_IVEC3), ("x")),
	GLOBAL_FN("sign", TYPE_IVEC4, (TYPE_IVEC4), ("x")),

	// floor

	GLOBAL_FN("floor", TYPE_FLOAT, (TYPE_FLOAT), ("x")),
	GLOBAL_FN("floor", TYPE_VEC2, (TYPE_VEC2), ("x")),
	GLOBAL_FN("floor", TYPE_VEC3, (TYPE_VEC3), ("x")),
	GLOBAL_FN("floor", TYPE_VEC4, (TYPE_VEC4), ("x")),

	// trunc

	GLOBAL_FN("trunc", TYPE_FLOAT, (TYPE_FLOAT), ("x")),
	GLOBAL_FN("trunc", TYPE_VEC2, (TYPE_VEC2), ("x")),
	GLOBAL_FN("trunc", TYPE_VEC3, (TYPE_VEC3), ("x")),
	GLOBAL_FN("trunc", TYPE_VEC4, (TYPE_VEC4), ("x")),

	// round

	GLOBAL_FN("round", TYPE_FLOAT, (TYPE_FLOAT), ("x")),
	GLOBAL_FN("round", TYPE_VEC2, (TYPE_VEC2), ("x")),
	GLOBAL_FN("round", TYPE_VEC3, (TYPE_VEC3), ("x")),
	GLOBAL_FN("round", TYPE_VEC4, (TYPE_VEC4), ("x")),

	// roundEven

	GLOBAL_FN("roundEven", TYPE_FLOAT, (TYPE_FLOAT), ("x")),
	GLOBAL_FN("roundEven", TYPE_VEC2, (TYPE_VEC2), ("x")),
	GLOBAL_FN("roundEven", TYPE_VEC3, (TYPE_VEC3), ("x")),
	GLOBAL_FN("roundEven", TYPE_VEC4, (TYPE_VEC4), ("x")),

	// ceil

	GLOBAL_FN("ceil", TYPE_FLOAT, (TYPE_FLOAT), ("x")),
	GLOBAL_FN("ceil", TYPE_VEC2, (TYPE_VEC2), ("x")),
	GLOBAL_FN("ceil", TYPE_VEC3, (TYPE_VEC3), ("x")),
	GLOBAL_FN("ceil", TYPE_VEC4, (TYPE_VEC4), ("x")),

	// fract

	GLOBAL_FN("fract", TYPE_FLOAT, (TYPE_FLOAT), ("x")),
	GLOBAL_FN("fract", TYPE_VEC2, (TYPE_VEC2), ("x")),
	GLOBAL_FN("fract", TYPE_VEC3, (TYPE_VEC3), ("x")),
	GLOBAL_FN("fract", TYPE_VEC4, (TYPE_VEC4), ("x")),

	// mod

	GLOBAL_FN("mod", TYPE_FLOAT, (TYPE_FLOAT, TYPE_FLOAT), ("x", "y")),
	GLOBAL_FN("mod", TYPE_VEC2, (TYPE_VEC2, TYPE_VEC2), ("x", "y")),
	GLOBAL_FN("mod", TYPE_VEC2, (TYPE_VEC2, TYPE_FLOAT), ("x", "y")),
	GLOBAL_FN("mod", TYPE_VEC3, (TYPE_VEC3, TYPE_VEC3), ("x", "y")),
	GLOBAL_FN("mod", TYPE_VEC3, (TYPE_VEC3, TYPE_FLOAT), ("x", "y")),
	GLOBAL_FN("mod", TYPE_VEC4, (TYPE_VEC4, TYPE_VEC4), ("x", "y")),
	GLOBAL_FN("mod", TYPE_VEC4, (TYPE_VEC4, TYPE_FLOAT), ("x", "y")),

	// modf

	GLOBAL_FN("modf", TYPE_FLOAT, (TYPE_FLOAT, TYPE_FLOAT), ("x", "i")),
	GLOBAL_FN("modf", TYPE_VEC2, (TYPE_VEC2, TYPE_VEC2), ("x", "i")),
	GLOBAL_FN("modf", TYPE_VEC3, (TYPE_VEC3, TYPE_VEC3), ("x", "i")),
	GLOBAL_FN("modf", TYPE_VEC4, (TYPE_VEC4, TYPE_VEC4), ("x", "i")),

	// min

	GLOBAL_FN("min", TYPE_FLOAT, (TYPE_FLOAT, TYPE_FLOAT), ("a", "b")),
	GLOBAL_FN("min", TYPE_VEC2, (TYPE_VEC2, TYPE_VEC2), ("a", "b")),
	GLOBAL_FN("min", TYPE_VEC2, (TYPE_VEC2, TYPE_FLOAT), ("a", "b")),
	GLOBAL_FN("min", TYPE_VEC3, (TYPE_VEC3, TYPE_VEC3), ("a", "b")),
	GLOBAL_FN("min", TYPE_VEC3, (TYPE_VEC3, TYPE_FLOAT), ("a", "b")),
	GLOBAL_FN("min", TYPE_VEC4, (TYPE_VEC4, TYPE_VEC4), ("a", "b")),
	GLOBAL_FN("min", TYPE_VEC4, (TYPE_VEC4, TYPE_FLOAT), ("a", "b")),

	GLOBAL_FN("min", TYPE_INT, (TYPE_INT, TYPE_INT), ("a", "b")),
	GLOBAL_FN("min", TYPE_IVEC2, (TYPE_IVEC2, TYPE_IVEC2), ("a", "b")),
	GLOBAL_FN("min", TYPE_IVEC2, (TYPE_IVEC2, TYPE_INT), ("a", "b")),
	GLOBAL_FN("min", TYPE_IVEC3, (TYPE_IVEC3, TYPE_IVEC3), ("a", "b")),
	GLOBAL_FN("min", TYPE_IVEC3, (TYPE_IVEC3, TYPE_INT), ("a", "b")),
	GLOBAL_FN("min", TYPE_IVEC4, (TYPE_IVEC4, TYPE_IVEC4), ("a", "b")),
	GLOBAL_FN("min", TYPE_IVEC4, (TYPE_IVEC4, TYPE_INT), ("a", "b")),

	GLOBAL_FN("min", TYPE_UINT, (TYPE_UINT, TYPE_UINT), ("a", "b")),
	GLOBAL_FN("min", TYPE_UVEC2, (TYPE_UVEC2, TYPE_UVEC2), ("a", "b")),
	GLOBAL_FN("min", TYPE_UVEC2, (TYPE_UVEC2, TYPE_UINT), ("a", "b")),
	GLOBAL_FN("min", TYPE_UVEC3, (TYPE_UVEC3, TYPE_UVEC3), ("a", "b")),
	GLOBAL_FN("min", TYPE_UVEC3, (TYPE_UVEC3, TYPE_UINT), ("a", "b")),
	GLOBAL_FN("min", TYPE_UVEC4, (TYPE_UVEC4, TYPE_UVEC4), ("a", "b")),
	GLOBAL_FN("min", TYPE_UVEC4, (TYPE_UVEC4, TYPE_UINT), ("a", "b")),

	// max

	GLOBAL_FN("max", TYPE_FLOAT, (TYPE_FLOAT, TYPE_FLOAT), ("a", "b")),
	GLOBAL_FN("max", TYPE_VEC2, (TYPE_VEC2, TYPE_VEC2), ("a", "b")),
	GLOBAL_FN("max", TYPE_VEC2, (TYPE_VEC2, TYPE_FLOAT), ("a", "b")),
	GLOBAL_FN("max", TYPE_VEC3, (TYPE_VEC3, TYPE_VEC3), ("a", "b")),
	GLOBAL_FN("max", TYPE_VEC3, (TYPE_VEC3, TYPE_FLOAT), ("a", "b")),
	GLOBAL_FN("max", TYPE_VEC4, (TYPE_VEC4, TYPE_VEC4), ("a", "b")),
	GLOBAL_FN("max", TYPE_VEC4, (TYPE_VEC4, TYPE_FLOAT), ("a", "b")),

	GLOBAL_FN("max", TYPE_INT, (TYPE_INT, TYPE_INT), ("a", "b")),
	GLOBAL_FN("max", TYPE_IVEC2, (TYPE_IVEC2, TYPE_IVEC2), ("a", "b")),
	GLOBAL_FN("max", TYPE_IVEC2, (TYPE_IVEC2, TYPE_INT), ("a", "b")),
	GLOBAL_FN("max", TYPE_IVEC3, (TYPE_IVEC3, TYPE_IVEC3), ("a", "b")),
	GLOBAL_FN("max", TYPE_IVEC3, (TYPE_IVEC3, TYPE_INT), ("a", "b")),
	GLOBAL_FN("max", TYPE_IVEC4, (TYPE_IVEC4, TYPE_IVEC4), ("a", "b")),
	GLOBAL_FN("max", TYPE_IVEC4, (TYPE_IVEC4, TYPE_INT), ("a", "b")),

	GLOBAL_FN("max", TYPE_UINT, (TYPE_UINT, TYPE_UINT), ("a", "b")),
	GLOBAL_FN("max", TYPE_UVEC2, (TYPE_UVEC2, TYPE_UVEC2), ("a", "b")),
	GLOBAL_FN("max", TYPE_UVEC2, (TYPE_UVEC2, TYPE_UINT), ("a", "b")),
	GLOBAL_FN("max", TYPE_UVEC3, (TYPE_UVEC3, TYPE_UVEC3), ("a", "b")),
	GLOBAL_FN("max", TYPE_UVEC3, (TYPE_UVEC3, TYPE_UINT), ("a", "b")),
	GLOBAL_FN("max", TYPE_UVEC4, (TYPE_UVEC4, TYPE_UVEC4), ("a", "b")),
	GLOBAL_FN("max", TYPE_UVEC4, (TYPE_UVEC4, TYPE_UINT), ("a", "b")),

	// clamp

	GLOBAL_FN("clamp", TYPE_FLOAT, (TYPE_FLOAT, TYPE_FLOAT, TYPE_FLOAT), ("x", "minVal", "maxVal")),
	GLOBAL_FN("clamp", TYPE_VEC2, (TYPE_VEC2, TYPE_VEC2, TYPE_VEC2), ("x", "minVal", "maxVal")),
	GLOBAL_FN("clamp", TYPE_VEC3, (TYPE_VEC3, TYPE_VEC3, TYPE_VEC3), ("x", "minVal", "maxVal")),
	GLOBAL_FN("clamp", TYPE_VEC4, (TYPE_VEC4, TYPE_VEC4, TYPE_VEC4), ("x", "minVal", "maxVal")),
	GLOBAL_FN("clamp", TYPE_VEC2, (TYPE_VEC2, TYPE_FLOAT, TYPE_FLOAT), ("x", "minVal", "maxVal")),
	GLOBAL_FN("clamp", TYPE_VEC3, (TYPE_VEC3, TYPE_FLOAT, TYPE_FLOAT), ("x", "minVal", "maxVal")),
	GLOBAL_FN("clamp", TYPE_VEC4, (TYPE_VEC4, TYPE_FLOAT, TYPE_FLOAT), ("x", "minVal", "maxVal")),

	GLOBAL_FN("clamp", TYPE_INT, (TYPE_INT, TYPE_INT, TYPE_INT), ("x", "minVal", "maxVal")),
	GLOBAL_FN("clamp", TYPE_IVEC2, (TYPE_IVEC2, TYPE_IVEC2, TYPE_IVEC2), ("x", "minVal", "maxVal")),
	GLOBAL_FN("clamp", TYPE_IVEC3, (TYPE_IVEC3, TYPE_IVEC3, TYPE_IVEC3), ("x", "minVal", "maxVal")),
	GLOBAL_FN("clamp", TYPE_IVEC4, (TYPE_IVEC4, TYPE_IVEC4, TYPE_IVEC4), ("x", "minVal", "maxVal")),
	GLOBAL_FN("clamp", TYPE_IVEC2, (TYPE_IVEC2, TYPE_INT, TYPE_INT), ("x", "minVal", "maxVal")),
	GLOBAL_FN("clamp", TYPE_IVEC3, (TYPE_IVEC3, TYPE_INT, TYPE_INT), ("x", "minVal", "maxVal")),
	GLOBAL_FN("clamp", TYPE_IVEC4, (TYPE_IVEC4, TYPE_INT, TYPE_INT), ("x", "minVal", "maxVal")),

	GLOBAL_FN("clamp", TYPE_UINT, (TYPE_UINT, TYPE_UINT, TYPE_UINT), ("x", "minVal", "maxVal")),
	GLOBAL_FN("clamp", TYPE_UVEC2, (TYPE_UVEC2, TYPE_UVEC2, TYPE_UVEC2), ("x", "minVal", "maxVal")),
	GLOBAL_FN("clamp", TYPE_UVEC3, (TYPE_UVEC3, TYPE_UVEC3, TYPE_UVEC3), ("x", "minVal", "maxVal")),
	GLOBAL_FN("clamp", TYPE_UVEC4, (TYPE_UVEC4, TYPE_UVEC4, TYPE_UVEC4), ("x", "minVal", "maxVal")),
	GLOBAL_FN("clamp", TYPE_UVEC2, (TYPE_UVEC2, TYPE_UINT, TYPE_UINT), ("x", "minVal", "maxVal")),
	GLOBAL_FN("clamp", TYPE_UVEC3, (TYPE_UVEC3, TYPE_UINT, TYPE_UINT), ("x", "minVal", "maxVal")),
	GLOBAL_FN("clamp", TYPE_UVEC4, (TYPE_UVEC4, TYPE_UINT, TYPE_UINT), ("x", "minVal", "maxVal")),

	// mix

	GLOBAL_FN("mix", TYPE_FLOAT, (TYPE_FLOAT, TYPE_FLOAT, TYPE_FLOAT), ("a", "b", "value")),
	GLOBAL_FN("mix", TYPE_VEC2, (TYPE_VEC2, TYPE_VEC2, TYPE_FLOAT), ("a", "b", "value")),
	GLOBAL_FN("mix", TYPE_VEC2, (TYPE_VEC2, TYPE_VEC2, TYPE_BVEC2), ("a", "b", "value")),
	GLOBAL_FN("mix", TYPE_VEC2, (TYPE_VEC2, TYPE_VEC2, TYPE_VEC2), ("a", "b", "value")),
	GLOBAL_FN("mix", TYPE_VEC3, (TYPE_VEC3, TYPE_VEC3, TYPE_FLOAT), ("a", "b", "value")),
	GLOBAL_FN("mix", TYPE_VEC3, (TYPE_VEC3, TYPE_VEC3, TYPE_BVEC3), ("a", "b", "value")),
	GLOBAL_FN("mix", TYPE_VEC3, (TYPE_VEC3, TYPE_VEC3, TYPE_VEC3), ("a", "b", "value")),
	GLOBAL_FN("mix", TYPE_VEC4, (TYPE_VEC4, TYPE_VEC4, TYPE_FLOAT), ("a", "b", "value")),
	GLOBAL_FN("mix", TYPE_VEC4, (TYPE_VEC4, TYPE_VEC4, TYPE_BVEC4), ("a", "b", "value")),
	GLOBAL_FN("mix", TYPE_VEC4, (TYPE_VEC4, TYPE_VEC4, TYPE_VEC4), ("a", "b", "value")),

	// step

	GLOBAL_FN("step", TYPE_FLOAT, (TYPE_FLOAT, TYPE_FLOAT), ("edge", "x")),
	GLOBAL_FN("step", TYPE_VEC2, (TYPE_VEC2, TYPE_VEC2), ("edge", "x")),
	GLOBAL_FN("step", TYPE_VEC3, (TYPE_VEC3, TYPE_VEC3), ("edge", "x")),
	GLOBAL_FN("step", TYPE_VEC4, (TYPE_VEC4, TYPE_VEC4), ("edge", "x")),
	GLOBAL_FN("step", TYPE_VEC2, (TYPE_FLOAT, TYPE_VEC2), ("edge", "x")),
	GLOBAL_FN("step", TYPE_VEC3, (TYPE_FLOAT, TYPE_VEC3), ("edge", "x")),
	GLOBAL_FN("step", TYPE_VEC4, (TYPE_FLOAT, TYPE_VEC4), ("edge", "x")),

	// smoothstep

	GLOBAL_FN("smoothstep", TYPE_FLOAT, (TYPE_FLOAT, TYPE_FLOAT, TYPE_FLOAT), ("edge0", "edge1", "value")),
	GLOBAL_FN("smoothstep", TYPE_VEC2, (TYPE_VEC2, TYPE_VEC2, TYPE_VEC2), ("edge0", "edge1", "value")),
	GLOBAL_FN("smoothstep", TYPE_VEC3, (TYPE_VEC3, TYPE_VEC3, TYPE_VEC3), ("edge0", "edge1", "value")),
	GLOBAL_FN("smoothstep", TYPE_VEC4, (TYPE_VEC4, TYPE_VEC4, TYPE_VEC4), ("edge0", "edge1", "value")),
	GLOBAL_FN("smoothstep", TYPE_VEC2, (TYPE_FLOAT, TYPE_FLOAT, TYPE_VEC2), ("edge0", "edge1", "value")),
	GLOBAL_FN("smoothstep", TYPE_VEC3, (TYPE_FLOAT, TYPE_FLOAT, TYPE_VEC3), ("edge0", "edge1", "value")),
	GLOBAL_FN("smoothstep", TYPE_VEC4, (TYPE_FLOAT, TYPE_FLOAT, TYPE_VEC4), ("edge0", "edge1", "value")),

	// isnan

	GLOBAL_FN("isnan", TYPE_BOOL, (TYPE_FLOAT), ("x")),
	GLOBAL_FN("isnan", TYPE_BVEC2, (TYPE_VEC2), ("x")),
	GLOBAL_FN("isnan", TYPE_BVEC3, (TYPE_VEC3), ("x")),
	GLOBAL_FN("isnan", TYPE_BVEC4, (TYPE_VEC4), ("x")),

	// isinf

	GLOBAL_FN("isinf", TYPE_BOOL, (TYPE_FLOAT), ("x")),
	GLOBAL_FN("isinf", TYPE_BVEC2, (TYPE_VEC2), ("x")),
	GLOBAL_FN("isinf", TYPE_BVEC3, (TYPE_VEC3), ("x")),
	GLOBAL_FN("isinf", TYPE_BVEC4, (TYPE_VEC4), ("x")),

	// floatBitsToInt

	GLOBAL_FN("floatBitsToInt", TYPE_INT, (TYPE_FLOAT), ("x")),
	GLOBAL_FN("floatBitsToInt", TYPE_IVEC2, (TYPE_VEC2), ("x")),
	GLOBAL_FN("floatBitsToInt", TYPE_IVEC3, (TYPE_VEC3), ("x")),
	GLOBAL_FN("floatBitsToInt", TYPE_IVEC4, (TYPE_VEC4), ("x")),

	// floatBitsToUint

	GLOBAL_FN("floatBitsToUint", TYPE_UINT, (TYPE_FLOAT), ("x")),
	GLOBAL_FN("floatBitsToUint", TYPE_UVEC2, (TYPE_VEC2), ("x")),
	GLOBAL_FN("floatBitsToUint", TYPE_UVEC3, (TYPE_VEC3), ("x")),
	GLOBAL_FN("floatBitsToUint", TYPE_UVEC4, (TYPE_VEC4), ("x")),

	// intBitsToFloat

	GLOBAL_FN("intBitsToFloat", TYPE_FLOAT, (TYPE_INT), ("x")),
	GLOBAL_FN("intBitsToFloat", TYPE_VEC2, (TYPE_IVEC2), ("x")),
	GLOBAL_FN("intBitsToFloat", TYPE_VEC3, (TYPE_IVEC3), ("x")),
	GLOBAL_FN("intBitsToFloat", TYPE_VEC4, (TYPE_IVEC4), ("x")),

	// uintBitsToFloat

	GLOBAL_FN("uintBitsToFloat", TYPE_FLOAT, (TYPE_UINT), ("x")),
	GLOBAL_FN("uintBitsToFloat", TYPE_VEC2, (TYPE_UVEC2), ("x")),
	GLOBAL_FN("uintBitsToFloat", TYPE_VEC3, (TYPE_UVEC3), ("x")),
	GLOBAL_FN("uintBitsToFloat", TYPE_VEC4, (TYPE_UVEC4), ("x")),

	// Built-ins - geometric functions.
	// length

	GLOBAL_FN("length", TYPE_FLOAT, (TYPE_FLOAT), ("x")),
	GLOBAL_FN("length", TYPE_FLOAT, (TYPE_VEC2), ("x")),
	GLOBAL_FN("length", TYPE_FLOAT, (TYPE_VEC3), ("x")),
	GLOBAL_FN("length", TYPE_FLOAT, (TYPE_VEC4), ("x")),

	// distance

	GLOBAL_FN("distance", TYPE_FLOAT, (TYPE_FLOAT, TYPE_FLOAT), ("a", "b")),
	GLOBAL_FN("distance", TYPE_FLOAT, (TYPE_VEC2, TYPE_VEC2), ("a", "b")),
	GLOBAL_FN("distance", TYPE_FLOAT, (TYPE_VEC3, TYPE_VEC3), ("a", "b")),
	GLOBAL_FN("distance", TYPE_FLOAT, (TYPE_VEC4, TYPE_VEC4), ("a", "b")),

	// dot

	GLOBAL_FN("dot", TYPE_FLOAT, (TYPE_FLOAT, TYPE_FLOAT), ("a", "b")),
	GLOBAL_FN("dot", TYPE_FLOAT, (TYPE_VEC2, TYPE_VEC2), ("a", "b")),
	GLOBAL_FN("dot", TYPE_FLOAT, (TYPE_VEC3, TYPE_VEC3), ("a", "b")),
	GLOBAL_FN("dot", TYPE_FLOAT, (TYPE_VEC4, TYPE_VEC4), ("a", "b")),

	// cross

	GLOBAL_FN("cross", TYPE_VEC3, (TYPE_VEC3, TYPE_VEC3), ("a", "b")),

	// normalize

	GLOBAL_FN("normalize", TYPE_FLOAT, (TYPE_FLOAT), ("v")),
	GLOBAL_FN("normalize", TYPE_VEC2, (TYPE_VEC2), ("v")),
	GLOBAL_FN("normalize", TYPE_VEC3, (TYPE_VEC3), ("v")),
	GLOBAL_FN("normalize", TYPE_VEC4, (TYPE_VEC4), ("v")),

	// reflect

	GLOBAL_FN("reflect", TYPE_VEC2, (TYPE_VEC2, TYPE_VEC2), ("I", "N")),
	GLOBAL_FN("reflect", TYPE_VEC3, (TYPE_VEC3, TYPE_VEC3), ("I", "N")),
	GLOBAL_FN("reflect", TYPE_VEC4, (TYPE_VEC4, TYPE_VEC4), ("I", "N")),

	// refract

	GLOBAL_FN("refract", TYPE_VEC2, (TYPE_VEC2, TYPE_VEC2, TYPE_FLOAT), ("I", "N", "eta")),
	GLOBAL_FN("refract", TYPE_VEC3, (TYPE_VEC3, TYPE_VEC3, TYPE_FLOAT), ("I", "N", "eta")),
	GLOBAL_FN("refract", TYPE_VEC4, (TYPE_VEC4, TYPE_VEC4, TYPE_FLOAT), ("I", "N", "eta")),

	// faceforward

	GLOBAL_FN("faceforward", TYPE_VEC2, (TYPE_VEC2, TYPE_VEC2, TYPE_VEC2), ("N", "I", "Nref")),
	GLOBAL_FN("faceforward", TYPE_VEC3, (TYPE_VEC3, TYPE_VEC3, TYPE_VEC3), ("N", "I", "Nref")),
	GLOBAL_FN("faceforward", TYPE_VEC4, (TYPE_VEC4, TYPE_VEC4, TYPE_VEC4), ("N", "I", "Nref")),

	// matrixCompMult

	GLOBAL_FN("matrixCompMult", TYPE_MAT2, (TYPE_MAT2, TYPE_MAT2), ("a", "b")),
	GLOBAL_FN("matrixCompMult", TYPE_MAT3, (TYPE_MAT3, TYPE_MAT3), ("a", "b")),
	GLOBAL_FN("matrixCompMult", TYPE_MAT4, (TYPE_MAT4, TYPE_MAT4), ("a", "b")),

	// outerProduct

	GLOBAL_FN("outerProduct", TYPE_MAT2, (TYPE_VEC2, TYPE_VEC2), ("c", "r")),
	GLOBAL_FN("outerProduct", TYPE_MAT3, (TYPE_VEC3, TYPE_VEC3), ("c", "r")),
	GLOBAL_FN("outerProduct", TYPE_MAT4, (TYPE_VEC4, TYPE_VEC4), ("c", "r")),

	// transpose

	GLOBAL_FN("transpose", TYPE_MAT2, (TYPE_MAT2), ("m")),
	GLOBAL_FN("transpose", TYPE_MAT3, (TYPE_MAT3), ("m")),
	GLOBAL_FN("transpose", TYPE_MAT4, (TYPE_MAT4), ("m")),

	// determinant

	GLOBAL_FN("determinant", TYPE_FLOAT, (TYPE_MAT2), ("m")),
	GLOBAL_FN("determinant", TYPE_FLOAT, (TYPE_MAT3), ("m")),
	GLOBAL_FN("determinant", TYPE_FLOAT, (TYPE_MAT4), ("m")),

	// inverse

	GLOBAL_FN("inverse", TYPE_MAT2, (TYPE_MAT2), ("m")),
	GLOBAL_FN("inverse", TYPE_MAT3, (TYPE_MAT3), ("m")),
	GLOBAL_FN("inverse", TYPE_MAT4, (TYPE_MAT4), ("m")),

	// lessThan

	GLOBAL_FN("lessThan", TYPE_BVEC2, (TYPE_VEC2, TYPE_VEC2), ("a", "b")),
	GLOBAL_FN("lessThan", TYPE_BVEC3, (TYPE_VEC3, TYPE_VEC3), ("a", "b")),
	GLOBAL_FN("lessThan", TYPE_BVEC4, (TYPE_VEC4, TYPE_VEC4), ("a", "b")),

	GLOBAL_FN("lessThan", TYPE_BVEC2, (TYPE_IVEC2, TYPE_IVEC2), ("a", "b")),
	GLOBAL_FN("lessThan", TYPE_BVEC3, (TYPE_IVEC3, TYPE_IVEC3), ("a", "b")),
	GLOBAL_FN("lessThan", TYPE_BVEC4, (TYPE_IVEC4, TYPE_IVEC4), ("a", "b")),

	GLOBAL_FN("lessThan", TYPE_BVEC3, (TYPE_UVEC3, TYPE_UVEC3), ("a", "b")),
	GLOBAL_FN("lessThan", TYPE_BVEC4, (TYPE_UVEC4, TYPE_UVEC4), ("a", "b")),
	GLOBAL_FN("lessThan", TYPE_BVEC2, (TYPE_UVEC2, TYPE_UVEC2), ("a", "b")),

	// greaterThan

	GLOBAL_FN("greaterThan", TYPE_BVEC2, (TYPE_VEC2, TYPE_VEC2), ("a", "b")),
	GLOBAL_FN("greaterThan", TYPE_BVEC3, (TYPE_VEC3, TYPE_VEC3), ("a", "b")),
	GLOBAL_FN("greaterThan", TYPE_BVEC4, (TYPE_VEC4, TYPE_VEC4), ("a", "b")),

	GLOBAL_FN("greaterThan", TYPE_BVEC2, (TYPE_IVEC2, TYPE_IVEC2), ("a", "b")),
	GLOBAL_FN("greaterThan", TYPE_BVEC3, (TYPE_IVEC3, TYPE_IVEC3), ("a", "b")),
	GLOBAL_FN("greaterThan", TYPE_BVEC4, (TYPE_IVEC4, TYPE_IVEC4), ("a", "b")),

	GLOBAL_FN("greaterThan", TYPE_BVEC2, (TYPE_UVEC2, TYPE_UVEC2), ("a", "b")),
	GLOBAL_FN("greaterThan", TYPE_BVEC3, (TYPE_UVEC3, TYPE_UVEC3), ("a", "b")),
	GLOBAL_FN("greaterThan", TYPE_BVEC4, (TYPE_UVEC4, TYPE_UVEC4), ("a", "b")),

	// lessThanEqual

	GLOBAL_FN("lessThanEqual", TYPE_BVEC2, (TYPE_VEC2, TYPE_VEC2), ("a", "b")),
	GLOBAL_FN("lessThanEqual", TYPE_BVEC3, (TYPE_VEC3, TYPE_VEC3), ("a", "b")),
	GLOBAL_FN("lessThanEqual", TYPE_BVEC4, (TYPE_VEC4, TYPE_VEC4), ("a", "b")),

	GLOBAL_FN("lessThanEqual", TYPE_BVEC2, (TYPE_IVEC2, TYPE_IVEC2), ("a", "b")),
	GLOBAL_FN("lessThanEqual", TYPE_BVEC3, (TYPE_IVEC3, TYPE_IVEC3), ("a", "b")),
	GLOBAL_FN("lessThanEqual", TYPE_BVEC4, (TYPE_IVEC4, TYPE_IVEC4), ("a", "b")),

	GLOBAL_FN("lessThanEqual", TYPE_BVEC2, (TYPE_UVEC2, TYPE_UVEC2), ("a", "b")),
	GLOBAL_FN("lessThanEqual", TYPE_BVEC3, (TYPE_UVEC3, TYPE_UVEC3), ("a", "b")),
	GLOBAL_FN("lessThanEqual", TYPE_BVEC4, (TYPE_UVEC4, TYPE_UVEC4), ("a", "b")),

	// greaterThanEqual

	GLOBAL_FN("greaterThanEqual", TYPE_BVEC2, (TYPE_VEC2, TYPE_VEC2), ("a", "b")),
	GLOBAL_FN("greaterThanEqual", TYPE_BVEC3, (TYPE_VEC3, TYPE_VEC3), ("a", "b")),
	GLOBAL_FN("greaterThanEqual", TYPE_BVEC4, (TYPE_VEC4, TYPE_VEC4), ("a", "b")),

	GLOBAL_FN("greaterThanEqual", TYPE_BVEC2, (TYPE_IVEC2, TYPE_IVEC2), ("a", "b")),
	GLOBAL_FN("greaterThanEqual", TYPE_BVEC3, (TYPE_IVEC3, TYPE_IVEC3), ("a", "b")),
	GLOBAL_FN("greaterThanEqual", TYPE_BVEC4, (TYPE_IVEC4, TYPE_IVEC4), ("a", "b")),

	GLOBAL_FN("greaterThanEqual", TYPE_BVEC2, (TYPE_UVEC2, TYPE_UVEC2), ("a", "b")),
	GLOBAL_FN("greaterThanEqual", TYPE_BVEC3, (TYPE_UVEC3, TYPE_UVEC3), ("a", "b")),
	GLOBAL_FN("greaterThanEqual", TYPE_BVEC4, (TYPE_UVEC4, TYPE_UVEC4), ("a", "b")),

	// equal

	GLOBAL_FN("equal", TYPE_BVEC2, (TYPE_VEC2, TYPE_VEC2), ("a", "b")),
	GLOBAL_FN("equal", TYPE_BVEC3, (TYPE_VEC3, TYPE_VEC3), ("a", "b")),
	GLOBAL_FN("equal", TYPE_BVEC4, (TYPE_VEC4, TYPE_VEC4), ("a", "b")),

	GLOBAL_FN("equal", TYPE_BVEC2, (TYPE_IVEC2, TYPE_IVEC2), ("a", "b")),
	GLOBAL_FN("equal", TYPE_BVEC3, (TYPE_IVEC3, TYPE_IVEC3), ("a", "b")),
	GLOBAL_FN("equal", TYPE_BVEC4, (TYPE_IVEC4, TYPE_IVEC4), ("a", "b")),

	GLOBAL_FN("equal", TYPE_BVEC2, (TYPE_UVEC2, TYPE_UVEC2), ("a", "b")),
	GLOBAL_FN("equal", TYPE_BVEC3, (TYPE_UVEC3, TYPE_UVEC3), ("a", "b")),
	GLOBAL_FN("equal", TYPE_BVEC4, (TYPE_UVEC4, TYPE_UVEC4), ("a", "b")),

	GLOBAL_FN("equal", TYPE_BVEC2, (TYPE_BVEC2, TYPE_BVEC2), ("a", "b")),
	GLOBAL_FN("equal", TYPE_BVEC3, (TYPE_BVEC3, TYPE_BVEC3), ("a", "b")),
	GLOBAL_FN("equal", TYPE_BVEC4, (TYPE_BVEC4, TYPE_BVEC4), ("a", "b")),

	// notEqual

	GLOBAL_FN("notEqual", TYPE_BVEC2, (TYPE_VEC2, TYPE_VEC2), ("a", "b")),
	GLOBAL_FN("notEqual", TYPE_BVEC3, (TYPE_VEC3, TYPE_VEC3), ("a", "b")),
	GLOBAL_FN("notEqual", TYPE_BVEC4, (TYPE_VEC4, TYPE_VEC4), ("a", "b")),

	GLOBAL_FN("notEqual", TYPE_BVEC2, (TYPE_IVEC2, TYPE_IVEC2), ("a", "b")),
	GLOBAL_FN("notEqual", TYPE_BVEC3, (TYPE_IVEC3, TYPE_IVEC3), ("a", "b")),
	GLOBAL_FN("notEqual", TYPE_BVEC4, (TYPE_IVEC4, TYPE_IVEC4), ("a", "b")),

	GLOBAL_FN("notEqual", TYPE_BVEC2, (TYPE_UVEC2, TYPE_UVEC2), ("a", "b")),
	GLOBAL_FN("notEqual", TYPE_BVEC3, (TYPE_UVEC3, TYPE_UVEC3), ("a", "b")),
	GLOBAL_FN("notEqual", TYPE_BVEC4, (TYPE_UVEC4, TYPE_UVEC4), ("a", "b")),

	GLOBAL_FN("notEqual", TYPE_BVEC2, (TYPE_BVEC2, TYPE_BVEC2), ("a", "b")),
	GLOBAL_FN("notEqual", TYPE_BVEC3, (TYPE_BVEC3, TYPE_BVEC3), ("a", "b")),
	GLOBAL_FN("notEqual", TYPE_BVEC4, (TYPE_BVEC4, TYPE_BVEC4), ("a", "b")),

	// any

	GLOBAL_FN("any", TYPE_BOOL, (TYPE_BVEC2), ("x")),
	GLOBAL_FN("any", TYPE_BOOL, (TYPE_BVEC3), ("x")),
	GLOBAL_FN("any", TYPE_BOOL, (TYPE_BVEC4), ("x")),

	// all

	GLOBAL_FN("all", TYPE_BOOL, (TYPE_BVEC2), ("x")),
	GLOBAL_FN("all", TYPE_BOOL, (TYPE_BVEC3), ("x")),
	GLOBAL_FN("all", TYPE_BOOL, (TYPE_BVEC4), ("x")),

	// not

	GLOBAL_FN("not", TYPE_BVEC2, (TYPE_BVEC2), ("x")),
	GLOBAL_FN("not", TYPE_BVEC3, (TYPE_BVEC3), ("x")),
	GLOBAL_FN("not", TYPE_BVEC4, (TYPE_BVEC4), ("x")),

	// Built-ins: texture functions.
	// textureSize

	GLOBAL_FN("textureSize", TYPE_IVEC2, (TYPE_SAMPLER2D, TYPE_INT), ("sampler", "lod")),
	GLOBAL_FN("textureSize", TYPE_IVEC2, (TYPE_ISAMPLER2D, TYPE_INT), ("sampler", "lod")),
	GLOBAL_FN("textureSize", TYPE_IVEC2, (TYPE_USAMPLER2D, TYPE_INT), ("sampler", "lod")),
	GLOBAL_FN("textureSize", TYPE_IVEC3, (TYPE_SAMPLER2DARRAY, TYPE_INT), ("sampler", "lod")),
	GLOBAL_FN("textureSize", TYPE_IVEC3, (TYPE_ISAMPLER2DARRAY, TYPE_INT), ("sampler", "lod")),
	GLOBAL_FN("textureSize", TYPE_IVEC3, (TYPE_USAMPLER2DARRAY, TYPE_INT), ("sampler", "lod")),
	GLOBAL_FN("textureSize", TYPE_IVEC3, (TYPE_SAMPLER3D, TYPE_INT), ("sampler", "lod")),
	GLOBAL_FN("textureSize", TYPE_IVEC3, (TYPE_ISAMPLER3D, TYPE_INT), ("sampler", "lod")),
	GLOBAL_FN("textureSize", TYPE_IVEC3, (TYPE_USAMPLER3D, TYPE_INT), ("sampler", "lod")),
	GLOBAL_FN("textureSize", TYPE_IVEC2, (TYPE_SAMPLERCUBE, TYPE_INT), ("sampler", "lod")),
	GLOBAL_FN("textureSize", TYPE_IVEC2, (TYPE_SAMPLERCUBEARRAY, TYPE_INT), ("sampler", "lod")),

	// texture

	GLOBAL_FN("texture", TYPE_VEC4, (TYPE_SAMPLER2D, TYPE_VEC2), ("sampler", "coords")),
	GLOBAL_FN("texture", TYPE_VEC4, (TYPE_SAMPLER2D, TYPE_VEC2, TYPE_FLOAT), ("sampler", "coords", "bias")),
	GLOBAL_FN("texture", TYPE_UVEC4, (TYPE_USAMPLER2D, TYPE_VEC2), ("sampler", "coords")),
	GLOBAL_FN("texture", TYPE_UVEC4, (TYPE_USAMPLER2D, TYPE_VEC2, TYPE_FLOAT), ("sampler", "coords", "bias")),
	GLOBAL_FN("texture", TYPE_IVEC4, (TYPE_ISAMPLER2D, TYPE_VEC2), ("sampler", "coords")),
	GLOBAL_FN("texture", TYPE_IVEC4, (TYPE_ISAMPLER2D, TYPE_VEC2, TYPE_FLOAT), ("sampler", "coords", "bias")),
	GLOBAL_FN("texture", TYPE_VEC4, (TYPE_SAMPLER2DARRAY, TYPE_VEC3), ("sampler", "coords")),
	GLOBAL_FN("texture", TYPE_VEC4, (TYPE_SAMPLER2DARRAY, TYPE_VEC3, TYPE_FLOAT), ("sampler", "coords", "bias")),
	GLOBAL_FN("texture", TYPE_UVEC4, (TYPE_USAMPLER2DARRAY, TYPE_VEC3), ("sampler", "coords")),
	GLOBAL_FN("texture", TYPE_UVEC4, (TYPE_USAMPLER2DARRAY, TYPE_VEC3, TYPE_FLOAT), ("sampler", "coords", "bias")),
	GLOBAL_FN("texture", TYPE_IVEC4, (TYPE_ISAMPLER2DARRAY, TYPE_VEC3), ("sampler", "coords")),
	GLOBAL_FN("texture", TYPE_IVEC4, (TYPE_ISAMPLER2DARRAY, TYPE_VEC3, TYPE_FLOAT), ("sampler", "coords", "bias")),
	GLOBAL_FN("texture", TYPE_VEC4, (TYPE_SAMPLER3D, TYPE_VEC3), ("sampler", "coords")),
	GLOBAL_FN("texture", TYPE_VEC4, (TYPE_SAMPLER3D, TYPE_VEC3, TYPE_FLOAT), ("sampler", "coords", "bias")),
	GLOBAL_FN("texture", TYPE_UVEC4, (TYPE_USAMPLER3D, TYPE_VEC3), ("sampler", "coords")),
	GLOBAL_FN("texture", TYPE_UVEC4, (TYPE_USAMPLER3D, TYPE_VEC3, TYPE_FLOAT), ("sampler", "coords", "bias")),
	GLOBAL_FN("texture", TYPE_IVEC4, (TYPE_ISAMPLER3D, TYPE_VEC3), ("sampler", "coords")),
	GLOBAL_FN("texture", TYPE_IVEC4, (TYPE_ISAMPLER3D, TYPE_VEC3, TYPE_FLOAT), ("sampler", "coords", "bias")),
	GLOBAL_FN("texture", TYPE_VEC4, (TYPE_SAMPLERCUBE, TYPE_VEC3), ("sampler", "coords")),
	GLOBAL_FN("texture", TYPE_VEC4, (TYPE_SAMPLERCUBE, TYPE_VEC3, TYPE_FLOAT), ("sampler", "coords", "bias")),
	GLOBAL_FN("texture", TYPE_VEC4, (TYPE_SAMPLERCUBEARRAY, TYPE_VEC4), ("sampler", "coords")),
	GLOBAL_FN("texture", TYPE_VEC4, (TYPE_SAMPLERCUBEARRAY, TYPE_VEC4, TYPE_FLOAT), ("sampler", "coords", "bias")),
	GLOBAL_FN("texture", TYPE_VEC4, (TYPE_SAMPLEREXT, TYPE_VEC2), ("sampler", "coords")),
	GLOBAL_FN("texture", TYPE_VEC4, (TYPE_SAMPLEREXT, TYPE_VEC2, TYPE_FLOAT), ("sampler", "coords", "bias")),

	// textureProj

	GLOBAL_FN("textureProj", TYPE_VEC4, (TYPE_SAMPLER2D, TYPE_VEC3), ("sampler", "coords")),
	GLOBAL_FN("textureProj", TYPE_VEC4, (TYPE_SAMPLER2D, TYPE_VEC4), ("sampler", "coords")),
	GLOBAL_FN("textureProj", TYPE_VEC4, (TYPE_SAMPLER2D, TYPE_VEC3, TYPE_FLOAT), ("sampler", "coords", "bias")),
	GLOBAL_FN("textureProj", TYPE_VEC4, (TYPE_SAMPLER2D, TYPE_VEC4, TYPE_FLOAT), ("sampler", "coords", "bias")),
	GLOBAL_FN("textureProj", TYPE_IVEC4, (TYPE_ISAMPLER2D, TYPE_VEC3), ("sampler", "coords")),
	GLOBAL_FN("textureProj", TYPE_IVEC4, (TYPE_ISAMPLER2D, TYPE_VEC4), ("sampler", "coords")),
	GLOBAL_FN("textureProj", TYPE_IVEC4, (TYPE_ISAMPLER2D, TYPE_VEC3, TYPE_FLOAT), ("sampler", "coords", "bias")),
	GLOBAL_FN("textureProj", TYPE_IVEC4, (TYPE_ISAMPLER2D, TYPE_VEC4, TYPE_FLOAT), ("sampler", "coords", "bias")),
	GLOBAL_FN("textureProj", TYPE_UVEC4, (TYPE_USAMPLER2D, TYPE_VEC3), ("sampler", "coords")),
	GLOBAL_FN("textureProj", TYPE_UVEC4, (TYPE_USAMPLER2D, TYPE_VEC4), ("sampler", "coords")),
	GLOBAL_FN("textureProj", TYPE_UVEC4, (TYPE_USAMPLER2D, TYPE_VEC3, TYPE_FLOAT), ("sampler", "coords", "bias")),
	GLOBAL_FN("textureProj", TYPE_UVEC4, (TYPE_USAMPLER2D, TYPE_VEC4, TYPE_FLOAT), ("sampler", "coords", "bias")),
	GLOBAL_FN("textureProj", TYPE_VEC4, (TYPE_SAMPLER3D, TYPE_VEC4), ("sampler", "coords")),
	GLOBAL_FN("textureProj", TYPE_VEC4, (TYPE_SAMPLER3D, TYPE_VEC4, TYPE_FLOAT), ("sampler", "coords", "bias")),
	GLOBAL_FN("textureProj", TYPE_IVEC4, (TYPE_ISAMPLER3D, TYPE_VEC4), ("sampler", "coords")),
	GLOBAL_FN("textureProj", TYPE_IVEC4, (TYPE_ISAMPLER3D, TYPE_VEC4, TYPE_FLOAT), ("sampler", "coords", "bias")),
	GLOBAL_FN("textureProj", TYPE_UVEC4, (TYPE_USAMPLER3D, TYPE_VEC4), ("sampler", "coords")),
	GLOBAL_FN("textureProj", TYPE_UVEC4, (TYPE_USAMPLER3D, TYPE_VEC4, TYPE_FLOAT), ("sampler", "coords", "bias")),

	// textureLod

	GLOBAL_FN("textureLod", TYPE_VEC4, (TYPE_SAMPLER2D, TYPE_VEC2, TYPE_FLOAT), ("sampler", "coords", "lod")),
	GLOBAL_FN("textureLod", TYPE_IVEC4, (TYPE_ISAMPLER2D, TYPE_VEC2, TYPE_FLOAT), ("sampler", "coords", "lod")),
	GLOBAL_FN("textureLod", TYPE_UVEC4, (TYPE_USAMPLER2D, TYPE_VEC2, TYPE_FLOAT), ("sampler", "coords", "lod")),
	GLOBAL_FN("textureLod", TYPE_VEC4, (TYPE_SAMPLER2DARRAY, TYPE_VEC3, TYPE_FLOAT), ("sampler", "coords", "lod")),
	GLOBAL_FN("textureLod", TYPE_IVEC4, (TYPE_ISAMPLER2DARRAY, TYPE_VEC3, TYPE_FLOAT), ("sampler", "coords", "lod")),
	GLOBAL_FN("textureLod", TYPE_UVEC4, (TYPE_USAMPLER2DARRAY, TYPE_VEC3, TYPE_FLOAT), ("sampler", "coords", "lod")),
	GLOBAL_FN("textureLod", TYPE_VEC4, (TYPE_SAMPLER3D, TYPE_VEC3, TYPE_FLOAT), ("sampler", "coords", "lod")),
	GLOBAL_FN("textureLod", TYPE_IVEC4, (TYPE_ISAMPLER3D, TYPE_VEC3, TYPE_FLOAT), ("sampler", "coords", "lod")),
	GLOBAL_FN("textureLod", TYPE_UVEC4, (TYPE_USAMPLER3D, TYPE_VEC3, TYPE_FLOAT), ("sampler", "coords", "lod")),
	GLOBAL_FN("textureLod", TYPE_VEC4, (TYPE_SAMPLERCUBE, TYPE_VEC3, TYPE_FLOAT), ("sampler", "coords", "lod")),
	GLOBAL_FN("textureLod", TYPE_VEC4, (TYPE_SAMPLERCUBEARRAY, TYPE_VEC4, TYPE_FLOAT), ("sampler", "coords", "lod")),

	// texelFetch

	GLOBAL_FN("texelFetch", TYPE_VEC4, (TYPE_SAMPLER2D, TYPE_IVEC2, TYPE_INT), ("sampler", "coords", "lod")),
	GLOBAL_FN("texelFetch", TYPE_IVEC4, (TYPE_ISAMPLER2D, TYPE_IVEC2, TYPE_INT), ("sampler", "coords", "lod")),
	GLOBAL_FN("texelFetch", TYPE_UVEC4, (TYPE_USAMPLER2D, TYPE_IVEC2, TYPE_INT), ("sampler", "coords", "lod")),
	GLOBAL_FN("texelFetch", TYPE_VEC4, (TYPE_SAMPLER2DARRAY, TYPE_IVEC3, TYPE_INT), ("sampler", "coords", "lod")),
	GLOBAL_FN("texelFetch", TYPE_IVEC4, (TYPE_ISAMPLER2DARRAY, TYPE_IVEC3, TYPE_INT), ("sampler", "coords", "lod")),
	GLOBAL_FN("texelFetch", TYPE_UVEC4, (TYPE_USAMPLER2DARRAY, TYPE_IVEC3, TYPE_INT), ("sampler", "coords", "lod")),
	GLOBAL_FN("texelFetch", TYPE_VEC4, (TYPE_SAMPLER3D, TYPE_IVEC3, TYPE_INT), ("sampler", "coords", "lod")),
	GLOBAL_FN("texelFetch", TYPE_IVEC4, (TYPE_ISAMPLER3D, TYPE_IVEC3, TYPE_INT), ("sampler", "coords", "lod")),
	GLOBAL_FN("texelFetch", TYPE_UVEC4, (TYPE_USAMPLER3D, TYPE_IVEC3, TYPE_INT), ("sampler", "coords", "lod")),

	// textureProjLod

	GLOBAL_FN("textureProjLod", TYPE_VEC4, (TYPE_SAMPLER2D, TYPE_VEC3, TYPE_FLOAT), ("sampler", "coords", "lod")),
	GLOBAL_FN("textureProjLod", TYPE_VEC4, (TYPE_SAMPLER2D, TYPE_VEC4, TYPE_FLOAT), ("sampler", "coords", "lod")),
	GLOBAL_FN("textureProjLod", TYPE_IVEC4, (TYPE_ISAMPLER2D, TYPE_VEC3, TYPE_FLOAT), ("sampler", "coords", "lod")),
	GLOBAL_FN("textureProjLod", TYPE_IVEC4, (TYPE_ISAMPLER2D, TYPE_VEC4, TYPE_FLOAT), ("sampler", "coords", "lod")),
	GLOBAL_FN("textureProjLod", TYPE_UVEC4, (TYPE_USAMPLER2D, TYPE_VEC3, TYPE_FLOAT), ("sampler", "coords", "lod")),
	GLOBAL_FN("textureProjLod", TYPE_UVEC4, (TYPE_USAMPLER2D, TYPE_VEC4, TYPE_FLOAT), ("sampler", "coords", "lod")),
	GLOBAL_FN("textureProjLod", TYPE_VEC4, (TYPE_SAMPLER3D, TYPE_VEC4, TYPE_FLOAT), ("sampler", "coords", "lod")),
	GLOBAL_FN("textureProjLod", TYPE_IVEC4, (TYPE_ISAMPLER3D, TYPE_VEC4, TYPE_FLOAT), ("sampler", "coords", "lod")),
	GLOBAL_FN("textureProjLod", TYPE_UVEC4, (TYPE_USAMPLER3D, TYPE_VEC4, TYPE_FLOAT), ("sampler", "coords", "lod")),

	// textureGrad

	GLOBAL_FN("textureGrad", TYPE_VEC4, (TYPE_SAMPLER2D, TYPE_VEC2, TYPE_VEC2, TYPE_VEC2), ("sampler", "coords", "dPdx", "dPdy")),
	GLOBAL_FN("textureGrad", TYPE_IVEC4, (TYPE_ISAMPLER2D, TYPE_VEC2, TYPE_VEC2, TYPE_VEC2), ("sampler", "coords", "dPdx", "dPdy")),
	GLOBAL_FN("textureGrad", TYPE_UVEC4, (TYPE_USAMPLER2D, TYPE_VEC2, TYPE_VEC2, TYPE_VEC2), ("sampler", "coords", "dPdx", "dPdy")),
	GLOBAL_FN("textureGrad", TYPE_VEC4, (TYPE_SAMPLER2DARRAY, TYPE_VEC3, TYPE_VEC2, TYPE_VEC2), ("sampler", "coords", "dPdx", "dPdy")),
	GLOBAL_FN("textureGrad", TYPE_IVEC4, (TYPE_ISAMPLER2DARRAY, TYPE_VEC3, TYPE_VEC2, TYPE_VEC2), ("sampler", "coords", "dPdx", "dPdy")),
	GLOBAL_FN("textureGrad", TYPE_UVEC4, (TYPE_USAMPLER2DARRAY, TYPE_VEC3, TYPE_VEC2, TYPE_VEC2), ("sampler", "coords", "dPdx", "dPdy")),
	GLOBAL_FN("textureGrad", TYPE_VEC4, (TYPE_SAMPLER3D, TYPE_VEC3, TYPE_VEC3, TYPE_VEC3), ("sampler", "coords", "dPdx", "dPdy")),
	GLOBAL_FN("textureGrad", TYPE_IVEC4, (TYPE_ISAMPLER3D, TYPE_VEC3, TYPE_VEC3, TYPE_VEC3), ("sampler", "coords", "dPdx", "dPdy")),
	GLOBAL_FN("textureGrad", TYPE_UVEC4, (TYPE_USAMPLER3D, TYPE_VEC3, TYPE_VEC3, TYPE_VEC3), ("sampler", "coords", "dPdx", "dPdy")),
	GLOBAL_FN("textureGrad", TYPE_VEC4, (TYPE_SAMPLERCUBE, TYPE_VEC3, TYPE_VEC3, TYPE_VEC3), ("sampler", "coords", "dPdx", "dPdy")),
	GLOBAL_FN("textureGrad", TYPE_VEC4, (TYPE_SAMPLERCUBEARRAY, TYPE_VEC4, TYPE_VEC3, TYPE_VEC3), ("sampler", "coords", "dPdx", "dPdy")),

	// textureProjGrad

	GLOBAL_FN("textureProjGrad", TYPE_VEC4, (TYPE_SAMPLER2D, TYPE_VEC3, TYPE_VEC2, TYPE_VEC2), ("sampler", "coords", "dPdx", "dPdy")),
	GLOBAL_FN("textureProjGrad", TYPE_VEC4, (TYPE_SAMPLER2D, TYPE_VEC4, TYPE_VEC2, TYPE_VEC2), ("sampler", "coords", "dPdx", "dPdy")),
	GLOBAL_FN("textureProjGrad", TYPE_IVEC4, (TYPE_ISAMPLER2D, TYPE_VEC3, TYPE_VEC2, TYPE_VEC2), ("sampler", "coords", "dPdx", "dPdy")),
	GLOBAL_FN("textureProjGrad", TYPE_IVEC4, (TYPE_ISAMPLER2D, TYPE_VEC4, TYPE_VEC2, TYPE_VEC2), ("sampler", "coords", "dPdx", "dPdy")),
	GLOBAL_FN("textureProjGrad", TYPE_UVEC4, (TYPE_USAMPLER2D, TYPE_VEC3, TYPE_VEC2, TYPE_VEC2), ("sampler", "coords", "dPdx", "dPdy")),
	GLOBAL_FN("textureProjGrad", TYPE_UVEC4, (TYPE_USAMPLER2D, TYPE_VEC4, TYPE_VEC2, TYPE_VEC2), ("sampler", "coords", "dPdx", "dPdy")),
	GLOBAL_FN("textureProjGrad", TYPE_VEC4, (TYPE_SAMPLER3D, TYPE_VEC4, TYPE_VEC3, TYPE_VEC3), ("sampler", "coords", "dPdx", "dPdy")),
	GLOBAL_FN("textureProjGrad", TYPE_IVEC4, (TYPE_ISAMPLER3D, TYPE_VEC4, TYPE_VEC3, TYPE_VEC3), ("sampler", "coords", "dPdx", "dPdy")),
	GLOBAL_FN("textureProjGrad", TYPE_UVEC4, (TYPE_USAMPLER3D, TYPE_VEC4, TYPE_VEC3, TYPE_VEC3), ("sampler", "coords", "dPdx", "dPdy")),

	// textureGather

	GLOBAL_FN_HIGH_END("textureGather", TYPE_VEC4, (TYPE_SAMPLER2D, TYPE_VEC2), ("sampler", "coords")),
	GLOBAL_FN_HIGH_END("textureGather", TYPE_IVEC4, (TYPE_ISAMPLER2D, TYPE_VEC2), ("sampler", "coords")),
	GLOBAL_FN_HIGH_END("textureGather", TYPE_UVEC4, (TYPE_USAMPLER2D, TYPE_VEC2), ("sampler", "coords")),
	GLOBAL_FN_HIGH_END("textureGather", TYPE_VEC4, (TYPE_SAMPLER2D, TYPE_VEC2, TYPE_INT), ("sampler", "coords", "comp")),
	GLOBAL_FN_HIGH_END("textureGather", TYPE_IVEC4, (TYPE_ISAMPLER2D, TYPE_VEC2, TYPE_INT), ("sampler", "coords", "comp")),
	GLOBAL_FN_HIGH_END("textureGather", TYPE_UVEC4, (TYPE_USAMPLER2D, TYPE_VEC2, TYPE_INT), ("sampler", "coords", "comp")),
	GLOBAL_FN_HIGH_END("textureGather", TYPE_VEC4, (TYPE_SAMPLER2DARRAY, TYPE_VEC3), ("sampler", "coords")),
	GLOBAL_FN_HIGH_END("textureGather", TYPE_IVEC4, (TYPE_ISAMPLER2DARRAY, TYPE_VEC3), ("sampler", "coords")),
	GLOBAL_FN_HIGH_END("textureGather", TYPE_UVEC4, (TYPE_USAMPLER2DARRAY, TYPE_VEC3), ("sampler", "coords")),
	GLOBAL_FN_HIGH_END("textureGather", TYPE_VEC4, (TYPE_SAMPLER2DARRAY, TYPE_VEC3, TYPE_INT), ("sampler", "coords", "comp")),
	GLOBAL_FN_HIGH_END("textureGather", TYPE_IVEC4, (TYPE_ISAMPLER2DARRAY, TYPE_VEC3, TYPE_INT), ("sampler", "coords", "comp")),
	GLOBAL_FN_HIGH_END("textureGather", TYPE_UVEC4, (TYPE_USAMPLER2DARRAY, TYPE_VEC3, TYPE_INT), ("sampler", "coords", "comp")),
	GLOBAL_FN_HIGH_END("textureGather", TYPE_VEC4, (TYPE_SAMPLERCUBE, TYPE_VEC3), ("sampler", "coords")),
	GLOBAL_FN_HIGH_END("textureGather", TYPE_VEC4, (TYPE_SAMPLERCUBE, TYPE_VEC3, TYPE_INT), ("sampler", "coords", "comp")),

	// textureQueryLod

	GLOBAL_FN_HIGH_END("textureQueryLod", TYPE_VEC2, (TYPE_SAMPLER2D, TYPE_VEC2), ("sampler", "coords")),
	GLOBAL_FN_HIGH_END("textureQueryLod", TYPE_VEC2, (TYPE_ISAMPLER2D, TYPE_VEC2), ("sampler", "coords")),
	GLOBAL_FN_HIGH_END("textureQueryLod", TYPE_VEC2, (TYPE_USAMPLER2D, TYPE_VEC2), ("sampler", "coords")),
	GLOBAL_FN_HIGH_END("textureQueryLod", TYPE_VEC2, (TYPE_SAMPLER2DARRAY, TYPE_VEC2), ("sampler", "coords")),
	GLOBAL_FN_HIGH_END("textureQueryLod", TYPE_VEC2, (TYPE_ISAMPLER2DARRAY, TYPE_VEC2), ("sampler", "coords")),
	GLOBAL_FN_HIGH_END("textureQueryLod", TYPE_VEC2, (TYPE_USAMPLER2DARRAY, TYPE_VEC2), ("sampler", "coords")),
	GLOBAL_FN_HIGH_END("textureQueryLod", TYPE_VEC2, (TYPE_SAMPLER3D, TYPE_VEC3), ("sampler", "coords")),
	GLOBAL_FN_HIGH_END("textureQueryLod", TYPE_VEC2, (TYPE_ISAMPLER3D, TYPE_VEC3), ("sampler", "coords")),
	GLOBAL_FN_HIGH_END("textureQueryLod", TYPE_VEC2, (TYPE_USAMPLER3D, TYPE_VEC3), ("sampler", "coords")),
	GLOBAL_FN_HIGH_END("textureQueryLod", TYPE_VEC2, (TYPE_SAMPLERCUBE, TYPE_VEC3), ("sampler", "coords")),

	// textureQueryLevels

	GLOBAL_FN_HIGH_END("textureQueryLevels", TYPE_INT, (TYPE_SAMPLER2D), ("sampler")),
	GLOBAL_FN_HIGH_END("textureQueryLevels", TYPE_INT, (TYPE_ISAMPLER2D), ("sampler")),
	GLOBAL_FN_HIGH_END("textureQueryLevels", TYPE_INT, (TYPE_USAMPLER2D), ("sampler")),
	GLOBAL_FN_HIGH_END("textureQueryLevels", TYPE_INT, (TYPE_SAMPLER2DARRAY), ("sampler")),
	GLOBAL_FN_HIGH_END("textureQueryLevels", TYPE_INT, (TYPE_ISAMPLER2DARRAY), ("sampler")),
	GLOBAL_FN_HIGH_END("textureQueryLevels", TYPE_INT, (TYPE_USAMPLER2DARRAY), ("sampler")),
	GLOBAL_FN_HIGH_END("textureQueryLevels", TYPE_INT, (TYPE_SAMPLER3D), ("sampler")),
	GLOBAL_FN_HIGH_END("textureQueryLevels", TYPE_INT, (TYPE_ISAMPLER3D), ("sampler")),
	GLOBAL_FN_HIGH_END("textureQueryLevels", TYPE_INT, (TYPE_USAMPLER3D), ("sampler")),
	GLOBAL_FN_HIGH_END("textureQueryLevels", TYPE_INT, (TYPE_SAMPLERCUBE), ("sampler")),

	// dFdx

	GLOBAL_FN("dFdx", TYPE_FLOAT, (TYPE_FLOAT), ("p")),
	GLOBAL_FN("dFdx", TYPE_VEC2, (TYPE_VEC2), ("p")),
	GLOBAL_FN("dFdx", TYPE_VEC3, (TYPE_VEC3), ("p")),
	GLOBAL_FN("dFdx", TYPE_VEC4, (TYPE_VEC4), ("p")),

	// dFdxCoarse

	GLOBAL_FN_HIGH_END("dFdxCoarse", TYPE_FLOAT, (TYPE_FLOAT), ("p")),
	GLOBAL_FN_HIGH_END("dFdxCoarse", TYPE_VEC2, (TYPE_VEC2), ("p")),
	GLOBAL_FN_HIGH_END("dFdxCoarse", TYPE_VEC3, (TYPE_VEC3), ("p")),
	GLOBAL_FN_HIGH_END("dFdxCoarse", TYPE_VEC4, (TYPE_VEC4), ("p")),

	// dFdxFine

	GLOBAL_FN_HIGH_END("dFdxFine", TYPE_FLOAT, (TYPE_FLOAT), ("p")),
	GLOBAL_FN_HIGH_END("dFdxFine", TYPE_VEC2, (TYPE_VEC2), ("p")),
	GLOBAL_FN_HIGH_END("dFdxFine", TYPE_VEC3, (TYPE_VEC3), ("p")),
	GLOBAL_FN_HIGH_END("dFdxFine", TYPE_VEC4, (TYPE_VEC4), ("p")),

	// dFdy

	GLOBAL_FN("dFdy", TYPE_FLOAT, (TYPE_FLOAT), ("p")),
	GLOBAL_FN("dFdy", TYPE_VEC2, (TYPE_VEC2), ("p")),
	GLOBAL_FN("dFdy", TYPE_VEC3, (TYPE_VEC3), ("p")),
	GLOBAL_FN("dFdy", TYPE_VEC4, (TYPE_VEC4), ("p")),

	// dFdyCoarse

	GLOBAL_FN_HIGH_END("dFdyCoarse", TYPE_FLOAT, (TYPE_FLOAT), ("p")),
	GLOBAL_FN_HIGH_END("dFdyCoarse", TYPE_VEC2, (TYPE_VEC2), ("p")),
	GLOBAL_FN_HIGH_END("dFdyCoarse", TYPE_VEC3, (TYPE_VEC3), ("p")),
	GLOBAL_FN_HIGH_END("dFdyCoarse", TYPE_VEC4, (TYPE_VEC4), ("p")),

	// dFdyFine

	GLOBAL_FN_HIGH_END("dFdyFine", TYPE_FLOAT, (TYPE_FLOAT), ("p")),
	GLOBAL_FN_HIGH_END("dFdyFine", TYPE_VEC2, (TYPE_VEC2), ("p")),
	GLOBAL_FN_HIGH_END("dFdyFine", TYPE_VEC3, (TYPE_VEC3), ("p")),
	GLOBAL_FN_HIGH_END("dFdyFine", TYPE_VEC4, (TYPE_VEC4), ("p")),

	// fwidth

	GLOBAL_FN("fwidth", TYPE_FLOAT, (TYPE_FLOAT), ("p")),
	GLOBAL_FN("fwidth", TYPE_VEC2, (TYPE_VEC2), ("p")),
	GLOBAL_FN("fwidth", TYPE_VEC3, (TYPE_VEC3), ("p")),
	GLOBAL_FN("fwidth", TYPE_VEC4, (TYPE_VEC4), ("p")),

	// fwidthCoarse

	GLOBAL_FN_HIGH_END("fwidthCoarse", TYPE_FLOAT, (TYPE_FLOAT), ("p")),
	GLOBAL_FN_HIGH_END("fwidthCoarse", TYPE_VEC2, (TYPE_VEC2), ("p")),
	GLOBAL_FN_HIGH_END("fwidthCoarse", TYPE_VEC3, (TYPE_VEC3), ("p")),
	GLOBAL_FN_HIGH_END("fwidthCoarse", TYPE_VEC4, (TYPE_VEC4), ("p")),

	// fwidthFine

	GLOBAL_FN_HIGH_END("fwidthFine", TYPE_FLOAT, (TYPE_FLOAT), ("p")),
	GLOBAL_FN_HIGH_END("fwidthFine", TYPE_VEC2, (TYPE_VEC2), ("p")),
	GLOBAL_FN_HIGH_END("fwidthFine", TYPE_VEC3, (TYPE_VEC3), ("p")),
	GLOBAL_FN_HIGH_END("fwidthFine", TYPE_VEC4, (TYPE_VEC4), ("p")),

	// Sub-functions.
	// array

	{ "length", TYPE_INT, {}, { "" }, TAG_ARRAY, false },

	// Modern functions.
	// fma

	GLOBAL_FN_HIGH_END("fma", TYPE_FLOAT, (TYPE_FLOAT, TYPE_FLOAT, TYPE_FLOAT), ("a", "b", "c")),
	GLOBAL_FN_HIGH_END("fma", TYPE_VEC2, (TYPE_VEC2, TYPE_VEC2, TYPE_VEC2), ("a", "b", "c")),
	GLOBAL_FN_HIGH_END("fma", TYPE_VEC3, (TYPE_VEC3, TYPE_VEC3, TYPE_VEC3), ("a", "b", "c")),
	GLOBAL_FN_HIGH_END("fma", TYPE_VEC4, (TYPE_VEC4, TYPE_VEC4, TYPE_VEC4), ("a", "b", "c")),

	// Packing/Unpacking functions.

	GLOBAL_FN("packHalf2x16", TYPE_UINT, (TYPE_VEC2), ("v")),
	GLOBAL_FN("packUnorm2x16", TYPE_UINT, (TYPE_VEC2), ("v")),
	GLOBAL_FN("packSnorm2x16", TYPE_UINT, (TYPE_VEC2), ("v")),
	GLOBAL_FN("packUnorm4x8", TYPE_UINT, (TYPE_VEC4), ("v")),
	GLOBAL_FN("packSnorm4x8", TYPE_UINT, (TYPE_VEC4), ("v")),

	GLOBAL_FN("unpackHalf2x16", TYPE_VEC2, (TYPE_UINT), ("v")),
	GLOBAL_FN("unpackUnorm2x16", TYPE_VEC2, (TYPE_UINT), ("v")),
	GLOBAL_FN("unpackSnorm2x16", TYPE_VEC2, (TYPE_UINT), ("v")),
	GLOBAL_FN("unpackUnorm4x8", TYPE_VEC4, (TYPE_UINT), ("v")),
	GLOBAL_FN("unpackSnorm4x8", TYPE_VEC4, (TYPE_UINT), ("v")),

	// bitfieldExtract

	GLOBAL_FN_HIGH_END("bitfieldExtract", TYPE_INT, (TYPE_INT, TYPE_INT, TYPE_INT), ("value", "offset", "bits")),
	GLOBAL_FN_HIGH_END("bitfieldExtract", TYPE_IVEC2, (TYPE_IVEC2, TYPE_INT, TYPE_INT), ("value", "offset", "bits")),
	GLOBAL_FN_HIGH_END("bitfieldExtract", TYPE_IVEC3, (TYPE_IVEC3, TYPE_INT, TYPE_INT), ("value", "offset", "bits")),
	GLOBAL_FN_HIGH_END("bitfieldExtract", TYPE_IVEC4, (TYPE_IVEC4, TYPE_INT, TYPE_INT), ("value", "offset", "bits")),

	GLOBAL_FN_HIGH_END("bitfieldExtract", TYPE_UINT, (TYPE_UINT, TYPE_INT, TYPE_INT), ("value", "offset", "bits")),
	GLOBAL_FN_HIGH_END("bitfieldExtract", TYPE_UVEC2, (TYPE_UVEC2, TYPE_INT, TYPE_INT), ("value", "offset", "bits")),
	GLOBAL_FN_HIGH_END("bitfieldExtract", TYPE_UVEC3, (TYPE_UVEC3, TYPE_INT, TYPE_INT), ("value", "offset", "bits")),
	GLOBAL_FN_HIGH_END("bitfieldExtract", TYPE_UVEC4, (TYPE_UVEC4, TYPE_INT, TYPE_INT), ("value", "offset", "bits")),

	// bitfieldInsert

	GLOBAL_FN_HIGH_END("bitfieldInsert", TYPE_INT, (TYPE_INT, TYPE_INT, TYPE_INT, TYPE_INT), ("base", "insert", "offset", "bits")),
	GLOBAL_FN_HIGH_END("bitfieldInsert", TYPE_IVEC2, (TYPE_IVEC2, TYPE_IVEC2, TYPE_INT, TYPE_INT), ("base", "insert", "offset", "bits")),
	GLOBAL_FN_HIGH_END("bitfieldInsert", TYPE_IVEC3, (TYPE_IVEC3, TYPE_IVEC3, TYPE_INT, TYPE_INT), ("base", "insert", "offset", "bits")),
	GLOBAL_FN_HIGH_END("bitfieldInsert", TYPE_IVEC4, (TYPE_IVEC4, TYPE_IVEC4, TYPE_INT, TYPE_INT), ("base", "insert", "offset", "bits")),

	GLOBAL_FN_HIGH_END("bitfieldInsert", TYPE_UINT, (TYPE_UINT, TYPE_UINT, TYPE_INT, TYPE_INT), ("base", "insert", "offset", "bits")),
	GLOBAL_FN_HIGH_END("bitfieldInsert", TYPE_UVEC2, (TYPE_UVEC2, TYPE_UVEC2, TYPE_INT, TYPE_INT), ("base", "insert", "offset", "bits")),
	GLOBAL_FN_HIGH_END("bitfieldInsert", TYPE_UVEC3, (TYPE_UVEC3, TYPE_UVEC3, TYPE_INT, TYPE_INT), ("base", "insert", "offset", "bits")),
	GLOBAL_FN_HIGH_END("bitfieldInsert", TYPE_UVEC4, (TYPE_UVEC4, TYPE_UVEC4, TYPE_INT, TYPE_INT), ("base", "insert", "offset", "bits")),

	// bitfieldReverse

	GLOBAL_FN_HIGH_END("bitfieldReverse", TYPE_INT, (TYPE_INT), ("value")),
	GLOBAL_FN_HIGH_END("bitfieldReverse", TYPE_IVEC2, (TYPE_IVEC2), ("value")),
	GLOBAL_FN_HIGH_END("bitfieldReverse", TYPE_IVEC3, (TYPE_IVEC3), ("value")),
	GLOBAL_FN_HIGH_END("bitfieldReverse", TYPE_IVEC4, (TYPE_IVEC4), ("value")),

	GLOBAL_FN_HIGH_END("bitfieldReverse", TYPE_UINT, (TYPE_UINT), ("value")),
	GLOBAL_FN_HIGH_END("bitfieldReverse", TYPE_UVEC2, (TYPE_UVEC2), ("value")),
	GLOBAL_FN_HIGH_END("bitfieldReverse", TYPE_UVEC3, (TYPE_UVEC3), ("value")),
	GLOBAL_FN_HIGH_END("bitfieldReverse", TYPE_UVEC4, (TYPE_UVEC4), ("value")),

	// bitCount

	GLOBAL_FN_HIGH_END("bitCount", TYPE_INT, (TYPE_INT), ("value")),
	GLOBAL_FN_HIGH_END("bitCount", TYPE_IVEC2, (TYPE_IVEC2), ("value")),
	GLOBAL_FN_HIGH_END("bitCount", TYPE_IVEC3, (TYPE_IVEC3), ("value")),
	GLOBAL_FN_HIGH_END("bitCount", TYPE_IVEC4, (TYPE_IVEC4), ("value")),

	GLOBAL_FN_HIGH_END("bitCount", TYPE_UINT, (TYPE_UINT), ("value")),
	GLOBAL_FN_HIGH_END("bitCount", TYPE_UVEC2, (TYPE_UVEC2), ("value")),
	GLOBAL_FN_HIGH_END("bitCount", TYPE_UVEC3, (TYPE_UVEC3), ("value")),
	GLOBAL_FN_HIGH_END("bitCount", TYPE_UVEC4, (TYPE_UVEC4), ("value")),

	// findLSB

	GLOBAL_FN_HIGH_END("findLSB", TYPE_INT, (TYPE_INT), ("value")),
	GLOBAL_FN_HIGH_END("findLSB", TYPE_IVEC2, (TYPE_IVEC2), ("value")),
	GLOBAL_FN_HIGH_END("findLSB", TYPE_IVEC3, (TYPE_IVEC3), ("value")),
	GLOBAL_FN_HIGH_END("findLSB", TYPE_IVEC4, (TYPE_IVEC4), ("value")),

	GLOBAL_FN_HIGH_END("findLSB", TYPE_UINT, (TYPE_UINT), ("value")),
	GLOBAL_FN_HIGH_END("findLSB", TYPE_UVEC2, (TYPE_UVEC2), ("value")),
	GLOBAL_FN_HIGH_END("findLSB", TYPE_UVEC3, (TYPE_UVEC3), ("value")),
	GLOBAL_FN_HIGH_END("findLSB", TYPE_UVEC4, (TYPE_UVEC4), ("value")),

	// findMSB

	GLOBAL_FN_HIGH_END("findMSB", TYPE_INT, (TYPE_INT), ("value")),
	GLOBAL_FN_HIGH_END("findMSB", TYPE_IVEC2, (TYPE_IVEC2), ("value")),
	GLOBAL_FN_HIGH_END("findMSB", TYPE_IVEC3, (TYPE_IVEC3), ("value")),
	GLOBAL_FN_HIGH_END("findMSB", TYPE_IVEC4, (TYPE_IVEC4), ("value")),

	GLOBAL_FN_HIGH_END("findMSB", TYPE_UINT, (TYPE_UINT), ("value")),
	GLOBAL_FN_HIGH_END("findMSB", TYPE_UVEC2, (TYPE_UVEC2), ("value")),
	GLOBAL_FN_HIGH_END("findMSB", TYPE_UVEC3, (TYPE_UVEC3), ("value")),
	GLOBAL_FN_HIGH_END("findMSB", TYPE_UVEC4, (TYPE_UVEC4), ("value")),

	// umulExtended

	GLOBAL_FN_HIGH_END("umulExtended", TYPE_VOID, (TYPE_UINT, TYPE_UINT, TYPE_UINT, TYPE_UINT), ("x", "y", "msb", "lsb")),
	GLOBAL_FN_HIGH_END("umulExtended", TYPE_VOID, (TYPE_UVEC2, TYPE_UVEC2, TYPE_UVEC2, TYPE_UVEC2), ("x", "y", "msb", "lsb")),
	GLOBAL_FN_HIGH_END("umulExtended", TYPE_VOID, (TYPE_UVEC3, TYPE_UVEC3, TYPE_UVEC3, TYPE_UVEC3), ("x", "y", "msb", "lsb")),
	GLOBAL_FN_HIGH_END("umulExtended", TYPE_VOID, (TYPE_UVEC4, TYPE_UVEC4, TYPE_UVEC4, TYPE_UVEC4), ("x", "y", "msb", "lsb")),

	// imulExtended

	GLOBAL_FN_HIGH_END("imulExtended", TYPE_VOID, (TYPE_INT, TYPE_INT, TYPE_INT, TYPE_INT), ("x", "y", "msb", "lsb")),
	GLOBAL_FN_HIGH_END("imulExtended", TYPE_VOID, (TYPE_IVEC2, TYPE_IVEC2, TYPE_IVEC2, TYPE_IVEC2), ("x", "y", "msb", "lsb")),
	GLOBAL_FN_HIGH_END("imulExtended", TYPE_VOID, (TYPE_IVEC3, TYPE_IVEC3, TYPE_IVEC3, TYPE_IVEC3), ("x", "y", "msb", "lsb")),
	GLOBAL_FN_HIGH_END("imulExtended", TYPE_VOID, (TYPE_IVEC4, TYPE_IVEC4, TYPE_IVEC4, TYPE_IVEC4), ("x", "y", "msb", "lsb")),

	// uaddCarry

	GLOBAL_FN_HIGH_END("uaddCarry", TYPE_UINT, (TYPE_UINT, TYPE_UINT, TYPE_UINT), ("x", "y", "carry")),
	GLOBAL_FN_HIGH_END("uaddCarry", TYPE_UVEC2, (TYPE_UVEC2, TYPE_UVEC2, TYPE_UVEC2), ("x", "y", "carry")),
	GLOBAL_FN_HIGH_END("uaddCarry", TYPE_UVEC3, (TYPE_UVEC3, TYPE_UVEC3, TYPE_UVEC3), ("x", "y", "carry")),
	GLOBAL_FN_HIGH_END("uaddCarry", TYPE_UVEC4, (TYPE_UVEC4, TYPE_UVEC4, TYPE_UVEC4), ("x", "y", "carry")),

	// usubBorrow

	GLOBAL_FN_HIGH_END("usubBorrow", TYPE_UINT, (TYPE_UINT, TYPE_UINT, TYPE_UINT), ("x", "y", "borrow")),
	GLOBAL_FN_HIGH_END("usubBorrow", TYPE_UVEC2, (TYPE_UVEC2, TYPE_UVEC2, TYPE_UVEC2), ("x", "y", "borrow")),
	GLOBAL_FN_HIGH_END("usubBorrow", TYPE_UVEC3, (TYPE_UVEC3, TYPE_UVEC3, TYPE_UVEC3), ("x", "y", "borrow")),
	GLOBAL_FN_HIGH_END("usubBorrow", TYPE_UVEC4, (TYPE_UVEC4, TYPE_UVEC4, TYPE_UVEC4), ("x", "y", "borrow")),

	// ldexp

	GLOBAL_FN_HIGH_END("ldexp", TYPE_FLOAT, (TYPE_FLOAT, TYPE_INT), ("x", "exp")),
	GLOBAL_FN_HIGH_END("ldexp", TYPE_VEC2, (TYPE_VEC2, TYPE_IVEC2), ("x", "exp")),
	GLOBAL_FN_HIGH_END("ldexp", TYPE_VEC3, (TYPE_VEC3, TYPE_IVEC3), ("x", "exp")),
	GLOBAL_FN_HIGH_END("ldexp", TYPE_VEC4, (TYPE_VEC4, TYPE_IVEC4), ("x", "exp")),

	// frexp

	GLOBAL_FN_HIGH_END("frexp", TYPE_FLOAT, (TYPE_FLOAT, TYPE_INT), ("x", "exp")),
	GLOBAL_FN_HIGH_END("frexp", TYPE_VEC2, (TYPE_VEC2, TYPE_IVEC2), ("x", "exp")),
	GLOBAL_FN_HIGH_END("frexp", TYPE_VEC3, (TYPE_VEC3, TYPE_IVEC3), ("x", "exp")),
	GLOBAL_FN_HIGH_END("frexp", TYPE_VEC4, (TYPE_VEC4, TYPE_IVEC4), ("x", "exp")),

	{ nullptr, TYPE_VOID, {}, { "" }, TAG_GLOBAL, false }
};

#undef GLOBAL_FN_HIGH_END
#undef GLOBAL_FN
#undef LIST_ITEMS

// The global built-in function names. The first parser fills it and the last one empties it.
HashSet<StringName> global_func_set;

// Parameters a call writes to. A list ends at -1.
const ShaderLanguage::BuiltinFuncOutArgs ShaderLanguage::builtin_func_out_args[] = {
	{ "modf", { 1, -1 } }, { "umulExtended", { 2, 3 } }, { "imulExtended", { 2, 3 } },
	{ "uaddCarry", { 2, -1 } }, { "usubBorrow", { 2, -1 } }, { "ldexp", { 1, -1 } },
	{ "frexp", { 1, -1 } }, { nullptr, { 0, -1 } }
};

const ShaderLanguage::BuiltinFuncConstArgs ShaderLanguage::builtin_func_const_args[] = {
	{ "textureGather", 2, 0, 3 }, { nullptr, 0, 0, 0 }
};

// Derivatives only exist in the fragment stage.
const ShaderLanguage::BuiltinEntry ShaderLanguage::frag_only_func_defs[] = {
	{ "dFdx" }, { "dFdxCoarse" }, { "dFdxFine" }, { "dFdy" }, { "dFdyCoarse" }, { "dFdyFine" },
	{ "fwidth" }, { "fwidthCoarse" }, { "fwidthFine" }, { "textureQueryLod" }, { nullptr }
};

// Constructors that take scalars and vectors alike.
const ShaderLanguage::BuiltinEntry ShaderLanguage::builtin_vectorized_constructors[] = {
	{ "vec2" }, { "vec3" }, { "vec4" }, { "ivec2" }, { "ivec3" }, { "ivec4" },
	{ "uvec2" }, { "uvec3" }, { "uvec4" }, { "bvec2" }, { "bvec3" }, { "bvec4" },
	{ "mat2" }, { "mat3" }, { "mat4" }, { nullptr }
};

// How a type reads in an error message: its name, plus the array size when it is an array.
static String type_label(ShaderLanguage::DataType in_type, const String &in_struct_name, int in_array_size) {
	const String label = in_type == ShaderLanguage::TYPE_STRUCT ? in_struct_name : ShaderLanguage::get_datatype_name(in_type);
	return in_array_size > 0 ? label + "[" + itos(in_array_size) + "]" : label;
}

bool ShaderLanguage::_compare_datatypes(DataType in_datatype_a, String in_datatype_name_a, int in_array_size_a, DataType in_datatype_b, String in_datatype_name_b, int in_array_size_b) {
	// Structs match by name, every other type by its enum value.
	const bool involves_struct = in_datatype_a == TYPE_STRUCT || in_datatype_b == TYPE_STRUCT;
	const bool same_type = involves_struct ? in_datatype_name_a == in_datatype_name_b : in_datatype_a == in_datatype_b;
	if (same_type && in_array_size_a == in_array_size_b) {
		return true;
	}

	const String target = type_label(in_datatype_a, in_datatype_name_a, in_array_size_a);
	const String source = type_label(in_datatype_b, in_datatype_name_b, in_array_size_b);
	_set_error(vformat(RTR("Invalid assignment of '%s' to '%s'."), source, target));
	return false;
}

bool ShaderLanguage::_compare_datatypes_in_nodes(Node *a, Node *b) {
	return _compare_datatypes(a->get_datatype(), a->get_datatype_name(), a->get_array_size(), b->get_datatype(), b->get_datatype_name(), b->get_array_size());
}

bool ShaderLanguage::_parse_function_arguments(BlockNode *in_block_arg, const FunctionInfo &in_function_info, OperatorNode *in_func_arg, int *out_complete_arg) {
	TkPos resume = _get_tkpos();
	if (_get_token().type == TK_PARENTHESIS_CLOSE) {
		return true;
	}
	_set_tkpos(resume);

	while (true) {
		if (out_complete_arg) {
			resume = _get_tkpos();
			if (_get_token().type == TK_CURSOR) {
				*out_complete_arg = in_func_arg->arguments.size() - 1;
			} else {
				_set_tkpos(resume);
			}
		}

		Node *argument = _parse_and_reduce_expression(in_block_arg, in_function_info);
		if (!argument) {
			return false;
		}
		if (is_const_decl && argument->type == Node::NODE_TYPE_VARIABLE && !static_cast<const VariableNode *>(argument)->is_const) {
			_set_error(RTR("Expected constant expression."));
			return false;
		}
		in_func_arg->arguments.push_back(argument);

		const TokenType separator = _get_token().type;
		if (separator == TK_PARENTHESIS_CLOSE) {
			return true;
		}
		if (separator != TK_COMMA) {
			_set_error(RTR("Expected ',' or ')' after argument."));
			return false;
		}
	}
}

bool ShaderLanguage::is_token_operator(TokenType in_type_arg) {
	return (in_type_arg == TK_OP_EQUAL ||
			in_type_arg == TK_OP_NOT_EQUAL ||
			in_type_arg == TK_OP_LESS ||
			in_type_arg == TK_OP_LESS_EQUAL ||
			in_type_arg == TK_OP_GREATER ||
			in_type_arg == TK_OP_GREATER_EQUAL ||
			in_type_arg == TK_OP_AND ||
			in_type_arg == TK_OP_OR ||
			in_type_arg == TK_OP_NOT ||
			in_type_arg == TK_OP_ADD ||
			in_type_arg == TK_OP_SUB ||
			in_type_arg == TK_OP_MUL ||
			in_type_arg == TK_OP_DIV ||
			in_type_arg == TK_OP_MOD ||
			in_type_arg == TK_OP_SHIFT_LEFT ||
			in_type_arg == TK_OP_SHIFT_RIGHT ||
			in_type_arg == TK_OP_ASSIGN ||
			in_type_arg == TK_OP_ASSIGN_ADD ||
			in_type_arg == TK_OP_ASSIGN_SUB ||
			in_type_arg == TK_OP_ASSIGN_MUL ||
			in_type_arg == TK_OP_ASSIGN_DIV ||
			in_type_arg == TK_OP_ASSIGN_MOD ||
			in_type_arg == TK_OP_ASSIGN_SHIFT_LEFT ||
			in_type_arg == TK_OP_ASSIGN_SHIFT_RIGHT ||
			in_type_arg == TK_OP_ASSIGN_BIT_AND ||
			in_type_arg == TK_OP_ASSIGN_BIT_OR ||
			in_type_arg == TK_OP_ASSIGN_BIT_XOR ||
			in_type_arg == TK_OP_BIT_AND ||
			in_type_arg == TK_OP_BIT_OR ||
			in_type_arg == TK_OP_BIT_XOR ||
			in_type_arg == TK_OP_BIT_INVERT ||
			in_type_arg == TK_OP_INCREMENT ||
			in_type_arg == TK_OP_DECREMENT ||
			in_type_arg == TK_QUESTION ||
			in_type_arg == TK_COLON);
}

bool ShaderLanguage::is_token_operator_assign(TokenType in_type_arg) {
	return (in_type_arg == TK_OP_ASSIGN ||
			in_type_arg == TK_OP_ASSIGN_ADD ||
			in_type_arg == TK_OP_ASSIGN_SUB ||
			in_type_arg == TK_OP_ASSIGN_MUL ||
			in_type_arg == TK_OP_ASSIGN_DIV ||
			in_type_arg == TK_OP_ASSIGN_MOD ||
			in_type_arg == TK_OP_ASSIGN_SHIFT_LEFT ||
			in_type_arg == TK_OP_ASSIGN_SHIFT_RIGHT ||
			in_type_arg == TK_OP_ASSIGN_BIT_AND ||
			in_type_arg == TK_OP_ASSIGN_BIT_OR ||
			in_type_arg == TK_OP_ASSIGN_BIT_XOR);
}

bool ShaderLanguage::is_token_hint(TokenType in_type_arg) {
	return int(in_type_arg) > int(TK_STENCIL_MODE) && int(in_type_arg) < int(TK_SHADER_TYPE);
}

bool ShaderLanguage::convert_operator(const OperatorNode *in_operator, DataType in_to_type, Scalar *in_value, bool in_in_constructor) {
	const DataType from = in_operator->get_datatype();
	const Vector<Scalar> &values = in_operator->values;

	// Without values only the pair of types can be checked.
	if (values.is_empty()) {
		return convert_scalar(from, in_to_type) || (in_in_constructor && convert_boolean_scalar(from, in_to_type));
	}
	if (from == in_to_type) {
		for (int i = 0; in_value && i < values.size(); i++) {
			in_value[i] = values[i];
		}
		return true;
	}
	return convert_scalar(from, in_to_type, &values[0], in_value) || (in_in_constructor && convert_boolean_scalar(from, in_to_type, &values[0], in_value));
}

bool ShaderLanguage::convert_constant(const ConstantNode *in_constant, DataType in_to_type, Scalar *in_value, bool in_in_constructor) {
	const DataType from = in_constant->get_datatype();
	const Vector<Scalar> &values = in_constant->values;

	if (values.is_empty()) {
		return convert_scalar(from, in_to_type) || (in_in_constructor && convert_boolean_scalar(from, in_to_type));
	}
	if (from == in_to_type) {
		for (int i = 0; in_value && i < values.size(); i++) {
			in_value[i] = values[i];
		}
		return true;
	}
	return convert_scalar(from, in_to_type, &values[0], in_value) || (in_in_constructor && convert_boolean_scalar(from, in_to_type, &values[0], in_value));
}

bool ShaderLanguage::convert_scalar(DataType in_from_type, DataType in_to_type, const Scalar *in_scalar, Scalar *in_value) {
	// Callers that only ask whether a conversion exists pass no value.
	const bool can_write = in_scalar && in_value;

	if (in_to_type == TYPE_FLOAT && in_from_type == TYPE_INT) {
		if (can_write) {
			in_value->real = in_scalar->sint;
		}
		return true;
	}
	if (in_to_type == TYPE_FLOAT && in_from_type == TYPE_UINT) {
		if (can_write) {
			in_value->real = in_scalar->uint;
		}
		return true;
	}
	if (in_from_type == TYPE_INT && in_to_type == TYPE_UINT) {
		if (in_scalar && in_scalar->sint < 0) {
			return false;
		}
		if (can_write) {
			in_value->uint = in_scalar->sint;
		}
		return true;
	}
	if (in_from_type == TYPE_UINT && in_to_type == TYPE_INT) {
		if (in_scalar && in_scalar->uint > 0x7FFFFFFF) {
			return false;
		}
		if (can_write) {
			in_value->sint = in_scalar->uint;
		}
		return true;
	}
	return false;
}

bool ShaderLanguage::convert_boolean_scalar(DataType in_from_type, DataType in_to_type, const Scalar *in_scalar, Scalar *in_value) {
	const bool numeric_target = in_to_type == TYPE_FLOAT || in_to_type == TYPE_UINT || in_to_type == TYPE_INT;
	if (in_from_type != TYPE_BOOL || !numeric_target) {
		return false;
	}
	if (in_scalar && in_value) {
		const bool flag = in_scalar->boolean;
		if (in_to_type == TYPE_FLOAT) {
			in_value->real = flag ? 1.0f : 0.0f;
		} else if (in_to_type == TYPE_UINT) {
			in_value->uint = flag ? 1U : 0U;
		} else {
			in_value->sint = flag ? 1 : 0;
		}
	}
	return true;
}

bool ShaderLanguage::is_scalar_type(DataType in_type_arg) {
	return in_type_arg == TYPE_BOOL || in_type_arg == TYPE_INT || in_type_arg == TYPE_UINT || in_type_arg == TYPE_FLOAT;
}

bool ShaderLanguage::is_float_type(DataType in_type_arg) {
	// The float scalar, vectors and matrices are one run of the enum. Only the float samplers count after them.
	if (in_type_arg >= TYPE_FLOAT && in_type_arg <= TYPE_MAT4) {
		return true;
	}
	return in_type_arg == TYPE_SAMPLER2D || in_type_arg == TYPE_SAMPLER2DARRAY || in_type_arg == TYPE_SAMPLER3D || in_type_arg == TYPE_SAMPLERCUBE || in_type_arg == TYPE_SAMPLERCUBEARRAY;
}

bool ShaderLanguage::is_sampler_type(DataType in_type_arg) {
	return in_type_arg > TYPE_MAT4 && in_type_arg < TYPE_STRUCT;
}

bool ShaderLanguage::ShaderLanguage::is_hint_color(ShaderLanguage::ShaderNode::Uniform::Hint in_hint) {
	return in_hint == ShaderLanguage::ShaderNode::Uniform::HINT_SOURCE_COLOR || in_hint == ShaderLanguage::ShaderNode::Uniform::HINT_COLOR_CONVERSION_DISABLED;
}

void ShaderLanguage::get_keyword_list(List<String> *out_keywords) {
	HashSet<String> unique;
	for (const KeyWord *keyword = keyword_list; keyword->text; keyword++) {
		unique.insert(keyword->text);
	}
	for (const BuiltinFuncDef *func = builtin_func_defs; func->name; func++) {
		unique.insert(func->name);
	}
	for (const String &word : unique) {
		out_keywords->push_back(word);
	}
}

bool ShaderLanguage::is_control_flow_keyword(String in_keyword_arg) {
	static const char *const flow_keywords[] = { "break", "case", "continue", "default", "do", "else", "for", "if", "return", "switch", "while" };
	for (const char *flow : flow_keywords) {
		if (in_keyword_arg == flow) {
			return true;
		}
	}
	return false;
}

void ShaderLanguage::get_builtin_funcs(List<String> *out_keywords) {
	HashSet<String> unique;
	for (const BuiltinFuncDef *func = builtin_func_defs; func->name; func++) {
		unique.insert(func->name);
	}
	for (const String &name : unique) {
		out_keywords->push_back(name);
	}
}

ShaderLanguage::DataType ShaderLanguage::get_scalar_type(DataType in_type_arg) {
	static const DataType scalar_types[] = {
		TYPE_VOID,
		TYPE_BOOL,
		TYPE_BOOL,
		TYPE_BOOL,
		TYPE_BOOL,
		TYPE_INT,
		TYPE_INT,
		TYPE_INT,
		TYPE_INT,
		TYPE_UINT,
		TYPE_UINT,
		TYPE_UINT,
		TYPE_UINT,
		TYPE_FLOAT,
		TYPE_FLOAT,
		TYPE_FLOAT,
		TYPE_FLOAT,
		TYPE_FLOAT,
		TYPE_FLOAT,
		TYPE_FLOAT,
		TYPE_FLOAT,
		TYPE_INT,
		TYPE_UINT,
		TYPE_FLOAT,
		TYPE_INT,
		TYPE_UINT,
		TYPE_FLOAT,
		TYPE_INT,
		TYPE_UINT,
		TYPE_FLOAT,
		TYPE_FLOAT,
		TYPE_FLOAT,
		TYPE_VOID,
	};

	static_assert(std_size(scalar_types) == TYPE_MAX);

	return scalar_types[in_type_arg];
}

int ShaderLanguage::get_cardinality(DataType in_type_arg) {
	static const int cardinality_table[] = {
		0,
		1,
		2,
		3,
		4,
		1,
		2,
		3,
		4,
		1,
		2,
		3,
		4,
		1,
		2,
		3,
		4,
		4,
		9,
		16,
		1,
		1,
		1,
		1,
		1,
		1,
		1,
		1,
		1,
		1,
		1,
		1,
		1,
	};

	static_assert(std_size(cardinality_table) == TYPE_MAX);

	return cardinality_table[in_type_arg];
}

bool ShaderLanguage::_get_completable_identifier(BlockNode *in_block_arg, CompletionType in_type_arg, StringName &identifier) {
	identifier = StringName();
	TkPos resume = { 0, 0 };

	Token head = _get_token();
	if (head.type == TK_IDENTIFIER) {
		identifier = head.text;
		resume = _get_tkpos();
		head = _get_token();
	}
	if (head.type != TK_CURSOR) {
		// Not at the cursor: give back the identifier token that was read ahead.
		if (identifier != StringName()) {
			_set_tkpos(resume);
		}
		return false;
	}

	completion_type = in_type_arg;
	completion_line = tk_line;
	completion_block = in_block_arg;

	// Text right after the cursor continues the word being completed.
	const TkPos before_tail = _get_tkpos();
	const Token tail = _get_token();
	if (tail.type != TK_IDENTIFIER) {
		_set_tkpos(before_tail);
		return true;
	}
	identifier = identifier.string() + tail.text.string();
	return true;
}

bool ShaderLanguage::_is_operator_assign(Operator in_op) const {
	return in_op >= OP_ASSIGN && in_op <= OP_ASSIGN_BIT_XOR;
}

bool ShaderLanguage::_validate_varying_assign(ShaderNode::Varying &in_varying, String *out_message) {
	if (current_function != "vertex" && current_function != "fragment") {
		*out_message = vformat(RTR("Varying may not be assigned in the '%s' function."), current_function);
		return false;
	}
	const bool in_vertex_function = current_function == varying_function_names.vertex;
	const bool in_fragment_function = current_function == varying_function_names.fragment;

	if (in_varying.stage == ShaderNode::Varying::STAGE_UNKNOWN) {
		if (in_vertex_function) {
			if (in_varying.type < TYPE_INT) {
				*out_message = vformat(RTR("Varying with '%s' data type may only be assigned in the '%s' function."), get_datatype_name(in_varying.type), "fragment");
				return false;
			}
			in_varying.stage = ShaderNode::Varying::STAGE_VERTEX;
		} else if (in_fragment_function) {
			in_varying.stage = ShaderNode::Varying::STAGE_FRAGMENT;
		}
		return true;
	}

	const bool owned_by_vertex = in_varying.stage == ShaderNode::Varying::STAGE_VERTEX;
	const bool owned_by_fragment = in_varying.stage == ShaderNode::Varying::STAGE_FRAGMENT;
	if ((owned_by_vertex && in_fragment_function) || (owned_by_fragment && in_vertex_function)) {
		*out_message = vformat(RTR("Varyings which assigned in '%s' function may not be reassigned in '%s' or '%s'."), owned_by_vertex ? "vertex" : "fragment", owned_by_vertex ? "fragment" : "vertex", "light");
		return false;
	}
	return true;
}

bool ShaderLanguage::_check_node_constness(const Node *in_node_arg) const {
	switch (in_node_arg->type) {
		case Node::NODE_TYPE_CONSTANT:
			return true;
		case Node::NODE_TYPE_VARIABLE:
			return static_cast<const VariableNode *>(in_node_arg)->is_const;
		case Node::NODE_TYPE_ARRAY:
			return static_cast<const ArrayNode *>(in_node_arg)->is_const;
		case Node::NODE_TYPE_OPERATOR: {
			// A call's first argument is the function name, which is not a value.
			const OperatorNode *op_node = static_cast<const OperatorNode *>(in_node_arg);
			const int count = op_node->arguments.size();
			int next = op_node->op == OP_CALL ? 1 : 0;
			while (next < count && _check_node_constness(op_node->arguments[next])) {
				next++;
			}
			return next >= count;
		}
		default:
			return false;
	}
}

bool ShaderLanguage::_check_restricted_func(const StringName &in_name_arg, const StringName &in_current_function) const {
	for (const BuiltinEntry *entry = frag_only_func_defs; entry->name; entry++) {
		if (StringName(entry->name) != in_name_arg) {
			continue;
		}
		// Without derivative support the function is never allowed. With it, only the vertex stage is off limits.
		if (!is_supported_frag_only_funcs) {
			return true;
		}
		return in_current_function == "vertex" && stages->has(in_current_function);
	}
	return false;
}

bool ShaderLanguage::_validate_restricted_func(const StringName &in_name_arg, const CallInfo *in_func_info, bool in_is_builtin_hint) {
	const bool is_in_restricted_function = in_func_info->name == "vertex";

	// No need to check up the hierarchy if it's a built-in.
	if (!in_is_builtin_hint) {
		for (const CallInfo *func_info : in_func_info->calls) {
			if (is_in_restricted_function && func_info->name != in_name_arg) {
				// Skips check for non-called method.
				continue;
			}

			if (!_validate_restricted_func(in_name_arg, func_info)) {
				return false;
			}
		}
	}

	if (in_func_info->uses_restricted_items.is_empty()) {
		return true;
	}

	const Pair<StringName, CallInfo::Item> &first_element = in_func_info->uses_restricted_items.get(0);
	const bool is_vertex_varying = first_element.second.type == CallInfo::Item::ITEM_TYPE_VARYING && shader->varyings[first_element.first].stage == ShaderNode::Varying::STAGE_VERTEX;
	if (is_vertex_varying) {
		return true;
	}

	_set_tkpos(first_element.second.pos);
	_set_error(is_in_restricted_function ? vformat(RTR("'%s' cannot be used within the '%s' processor function."), first_element.first, "vertex") : vformat(RTR("'%s' cannot be used here, because '%s' is called by the '%s' processor function (which is not allowed)."), first_element.first, in_func_info->name, "vertex"));
	return false;
}

bool ShaderLanguage::_validate_assign(Node *in_node_arg, const FunctionInfo &in_function_info, String *out_message) {
	if (in_node_arg->type == Node::NODE_TYPE_OPERATOR) {
		OperatorNode *op = static_cast<OperatorNode *>(in_node_arg);

		if (op->op == OP_INDEX) {
			return _validate_assign(op->arguments[0], in_function_info, out_message);

		} else if (_is_operator_assign(op->op)) {
			//chained assignment
			return _validate_assign(op->arguments[1], in_function_info, out_message);

		} else if (op->op == OP_CALL) {
			if (out_message) {
				*out_message = RTR("Assignment to function.");
			}
			return false;
		}

	} else if (in_node_arg->type == Node::NODE_TYPE_MEMBER) {
		MemberNode *member = static_cast<MemberNode *>(in_node_arg);

		if (member->has_swizzling_duplicates) {
			if (out_message) {
				*out_message = RTR("Swizzling assignment contains duplicates.");
			}
			return false;
		}

		return _validate_assign(member->owner, in_function_info, out_message);

	} else if (in_node_arg->type == Node::NODE_TYPE_VARIABLE) {
		VariableNode *var = static_cast<VariableNode *>(in_node_arg);

		if (shader->uniforms.has(var->name)) {
			if (out_message) {
				*out_message = RTR("Assignment to uniform.");
			}
			return false;
		}

		if (shader->constants.has(var->name) || var->is_const) {
			if (out_message) {
				*out_message = RTR("Constants cannot be modified.");
			}
			return false;
		}

		if (shader->varyings.has(var->name)) {
			return _validate_varying_assign(shader->varyings[var->name], out_message);
		}

		if (!(in_function_info.built_ins.has(var->name) && in_function_info.built_ins[var->name].constant)) {
			return true;
		}
	} else if (in_node_arg->type == Node::NODE_TYPE_ARRAY) {
		ArrayNode *arr = static_cast<ArrayNode *>(in_node_arg);

		if (shader->constants.has(arr->name) || arr->is_const) {
			if (out_message) {
				*out_message = RTR("Constants cannot be modified.");
			}
			return false;
		}

		return !shader->varyings.has(arr->name) || _validate_varying_assign(shader->varyings[arr->name], out_message);
	}

	if (out_message) {
		*out_message = "Assignment to constant expression.";
	}
	return false;
}

ShaderLanguage::ShaderNode::Uniform::Hint ShaderLanguage::_sanitize_hint(ShaderNode::Uniform::Hint in_hint) {
	if (in_hint == ShaderNode::Uniform::HINT_SCREEN_TEXTURE ||
			in_hint == ShaderNode::Uniform::HINT_NORMAL_ROUGHNESS_TEXTURE ||
			in_hint == ShaderNode::Uniform::HINT_DEPTH_TEXTURE) {
		return in_hint;
	}
	return ShaderNode::Uniform::HINT_NONE;
}

bool ShaderLanguage::_propagate_function_call_sampler_uniform_settings(const StringName &in_name_arg, int in_argument, TextureFilter in_filter, TextureRepeat in_repeat, ShaderNode::Uniform::Hint in_hint) {
	for (const ShaderNode::Function &candidate : shader->vfunctions) {
		if (candidate.name != in_name_arg) {
			continue;
		}
		RETURN_VALUE_IF_BAD_INDEX(in_argument, candidate.function->arguments.size(), false);
		FunctionNode::Argument &arg = candidate.function->arguments.write[in_argument];
		const ShaderNode::Uniform::Hint hint = _sanitize_hint(in_hint);

		if (arg.tex_builtin_check) {
			_set_error(vformat(RTR("Sampler argument %d of function '%s' called more than once using both built-ins and uniform textures, this is not supported (use either one or the other)."), in_argument, String(in_name_arg)));
			return false;
		}
		if (arg.tex_argument_check) {
			// Seen before: filter, repeat and hint must all agree.
			const bool same = arg.tex_argument_filter == in_filter && arg.tex_argument_repeat == in_repeat && arg.tex_hint == hint;
			if (!same) {
				_set_error(vformat(RTR("Sampler argument %d of function '%s' called more than once using textures that differ in either filter, repeat, or texture hint setting."), in_argument, String(in_name_arg)));
			}
			return same;
		}

		arg.tex_argument_check = true;
		arg.tex_argument_filter = in_filter;
		arg.tex_argument_repeat = in_repeat;
		arg.tex_hint = hint;
		for (KeyValue<StringName, HashSet<int>> &E : arg.tex_argument_connect) {
			for (const int &F : E.value) {
				if (!_propagate_function_call_sampler_uniform_settings(E.key, F, in_filter, in_repeat, in_hint)) {
					return false;
				}
			}
		}
		return true;
	}
	RETURN_VALUE_AFTER_ERROR(false); // The function is declared before use, so a miss means the parser state is inconsistent.
}

bool ShaderLanguage::_propagate_function_call_sampler_builtin_reference(const StringName &in_name_arg, int in_argument, const StringName &in_builtin) {
	for (const ShaderNode::Function &candidate : shader->vfunctions) {
		if (candidate.name != in_name_arg) {
			continue;
		}
		RETURN_VALUE_IF_BAD_INDEX(in_argument, candidate.function->arguments.size(), false);
		FunctionNode::Argument &arg = candidate.function->arguments.write[in_argument];

		if (arg.tex_argument_check) {
			_set_error(vformat(RTR("Sampler argument %d of function '%s' called more than once using both built-ins and uniform textures, this is not supported (use either one or the other)."), in_argument, String(in_name_arg)));
			return false;
		}
		if (arg.tex_builtin_check) {
			const bool same = arg.tex_builtin == in_builtin;
			if (!same) {
				_set_error(vformat(RTR("Sampler argument %d of function '%s' called more than once using different built-ins. Only calling with the same built-in is supported."), in_argument, String(in_name_arg)));
			}
			return same;
		}

		arg.tex_builtin_check = true;
		arg.tex_builtin = in_builtin;
		for (KeyValue<StringName, HashSet<int>> &E : arg.tex_argument_connect) {
			for (const int &F : E.value) {
				if (!_propagate_function_call_sampler_builtin_reference(E.key, F, in_builtin)) {
					return false;
				}
			}
		}
		return true;
	}
	RETURN_VALUE_AFTER_ERROR(false); // The function is declared before use, so a miss means the parser state is inconsistent.
}

ShaderLanguage::Node *ShaderLanguage::_parse_and_reduce_expression(BlockNode *in_block_arg, const FunctionInfo &in_function_info, const ExpressionInfo *in_previous_expression_info) {
	ShaderLanguage::Node *expr = _parse_expression(in_block_arg, in_function_info, in_previous_expression_info);
	if (!expr) { //errored
		return nullptr;
	}

	expr = _reduce_expression(in_block_arg, expr);

	return expr;
}

#ifdef DEBUG_ENABLED
void ShaderLanguage::_mark_struct_used(const StringName &in_name) {
	if (check_warnings && HAS_WARNING(ShaderWarning::UNUSED_STRUCT_FLAG) && used_structs.has(in_name)) {
		used_structs[in_name].used = true;
	}
}

/* Notes a new local variable so the unused variable warning can report it, per function. */
void ShaderLanguage::_track_local_variable(BlockNode *in_block, const StringName &in_name) {
	if (!check_warnings || !HAS_WARNING(ShaderWarning::UNUSED_LOCAL_VARIABLE_FLAG) || !in_block) {
		return;
	}
	BlockNode *block = in_block;
	while (block && !block->parent_function) {
		block = block->parent_block;
	}
	const FunctionNode *function = block ? block->parent_function : nullptr;
	if (function) {
		used_local_vars[function->name].insert(in_name, Usage(tk_line));
	}
}
#endif // DEBUG_ENABLED

String ShaderLanguage::_get_shader_type_list(const HashSet<String> &in_shader_types) const {
	// Return a list of shader types as an human-readable string
	Vector<String> quoted;
	for (const String &type_name : in_shader_types) {
		quoted.push_back("'" + type_name + "'");
	}
	return String(", ").join(quoted);
}

String ShaderLanguage::_get_qualifier_str(ArgumentQualifier in_qualifier) const {
	static const char *const names[] = { "in", "out", "inout" };
	const bool known = in_qualifier >= ArgumentQualifier::ARGUMENT_QUALIFIER_IN && in_qualifier <= ArgumentQualifier::ARGUMENT_QUALIFIER_INOUT;
	return known ? names[in_qualifier] : "";
}

Error ShaderLanguage::_validate_precision(DataType in_type_arg, DataPrecision in_precision) {
	if (in_type_arg == TYPE_STRUCT) {
		_set_error(RTR("The precision modifier cannot be used on structs."));
		return FAILED;
	}
	if (in_type_arg >= TYPE_BOOL && in_type_arg <= TYPE_BVEC4) {
		_set_error(RTR("The precision modifier cannot be used on boolean types."));
		return FAILED;
	}
	return OK;
}

bool ShaderLanguage::_parse_numeric_constant_expression(const FunctionInfo &in_function_info, float &out_constant) {
	Node *expr = _parse_and_reduce_expression(nullptr, in_function_info);
	if (!expr) {
		return false;
	}

	Vector<Scalar> values;
	if (expr->type == Node::NODE_TYPE_VARIABLE) {
		_find_identifier(nullptr, false, in_function_info, static_cast<VariableNode *>(expr)->name, nullptr, nullptr, nullptr, nullptr, nullptr, &values);
	} else {
		values = expr->get_values();
	}
	if (values.is_empty()) {
		return false; // To prevent possible crash.
	}

	const Scalar &first = values[0];
	switch (expr->get_datatype()) {
		case TYPE_FLOAT:
			out_constant = first.real;
			return true;
		case TYPE_INT:
			out_constant = static_cast<float>(first.sint);
			return true;
		case TYPE_UINT:
			out_constant = static_cast<float>(first.uint);
			return true;
		default:
			return false;
	}
}

bool ShaderLanguage::has_builtin(const HashMap<StringName, ShaderLanguage::FunctionInfo> &in_functions, const StringName &in_name_arg, bool in_check_global_funcs) {
	if (in_check_global_funcs && global_func_set.has(in_name_arg)) {
		return true;
	}

	for (const KeyValue<StringName, ShaderLanguage::FunctionInfo> &E : in_functions) {
		if (E.value.built_ins.has(in_name_arg)) {
			return true;
		}
	}

	return false;
}

Error ShaderLanguage::_find_last_flow_op_in_op(ControlFlowNode *in_flow, FlowOperation in_op) {
	bool found = false;

	for (int i = in_flow->blocks.size() - 1; i >= 0; i--) {
		if (in_flow->blocks[i]->type == Node::NODE_TYPE_BLOCK) {
			BlockNode *last_block = static_cast<BlockNode *>(in_flow->blocks[i]);
			if (_find_last_flow_op_in_block(last_block, in_op) == OK) {
				found = true;
				break;
			}
		}
	}
	if (found) {
		return OK;
	}
	return FAILED;
}

Error ShaderLanguage::_find_last_flow_op_in_block(BlockNode *in_block_arg, FlowOperation in_op) {
	bool found = false;

	for (List<ShaderLanguage::Node *>::Element *E = in_block_arg->statements.back(); E; E = E->prev()) {
		if (E->get()->type == Node::NODE_TYPE_CONTROL_FLOW) {
			ControlFlowNode *flow = static_cast<ControlFlowNode *>(E->get());
			if (flow->flow_op == in_op) {
				found = true;
				break;
			} else {
				if (_find_last_flow_op_in_op(flow, in_op) == OK) {
					found = true;
					break;
				}
			}
		} else if (E->get()->type == Node::NODE_TYPE_BLOCK) {
			BlockNode *block = static_cast<BlockNode *>(E->get());
			if (_find_last_flow_op_in_block(block, in_op) == OK) {
				found = true;
				break;
			}
		}
	}

	if (found) {
		return OK;
	}
	return FAILED;
}

Error ShaderLanguage::_parse_shader_mode(bool in_is_stencil, const Vector<ModeInfo> &in_modes, HashMap<String, String> &out_defined_modes) {
	StringName mode;
	_get_completable_identifier(nullptr, in_is_stencil ? COMPLETION_STENCIL_MODE : COMPLETION_RENDER_MODE, mode);

	if (mode == StringName()) {
		_set_error(in_is_stencil ? RTR("Expected an identifier for stencil mode.") : RTR("Expected an identifier for render mode."));
		return ERR_PARSE_ERROR;
	}

	const String smode = String(mode);
	Vector<StringName> &accepted_modes = in_is_stencil ? shader->stencil_modes : shader->render_modes;
	if (accepted_modes.has(mode)) {
		_set_error(vformat(in_is_stencil ? RTR("Duplicated stencil mode: '%s'.") : RTR("Duplicated render mode: '%s'."), smode));
		return ERR_PARSE_ERROR;
	}

	enum class Scan {
		MISS,
		HIT,
		CLASH,
	};
	String clashing_name;
	// Looks the mode up in one list. A mode with options is recorded as defined, so naming it twice clashes.
	const auto scan = [&](const Vector<ModeInfo> &modes) {
		for (const ModeInfo &info : modes) {
			const String name = String(info.name);
			if (!smode.begins_with(name)) {
				continue;
			}
			if (info.options.is_empty()) {
				return Scan::HIT;
			}
			if (!info.options.has(smode.substr(name.length() + 1))) {
				continue;
			}
			if (out_defined_modes.has(name)) {
				clashing_name = name;
				return Scan::CLASH;
			}
			out_defined_modes.insert(name, smode);
			return Scan::HIT;
		}
		return Scan::MISS;
	};

	// An include may be used by any shader type, so every type's list is searched.
	const int list_count = is_shader_inc ? RenderingSystemEnums::SHADER_MAX : 1;
	bool found = false;
	for (int i = 0; i < list_count; i++) {
		Vector<ModeInfo> modes = in_modes;
		if (is_shader_inc) {
			const RenderingSystemEnums::ShaderMode shader_mode = RenderingSystemEnums::ShaderMode(i);
			modes = in_is_stencil ? ShaderTypes::get_singleton()->get_stencil_modes(shader_mode) : ShaderTypes::get_singleton()->get_modes(shader_mode);
		}

		const Scan result = scan(modes);
		if (result == Scan::CLASH) {
			_set_error(vformat(in_is_stencil ? RTR("Redefinition of stencil mode: '%s'. The '%s' mode has already been set to '%s'.") : RTR("Redefinition of render mode: '%s'. The '%s' mode has already been set to '%s'."), smode, clashing_name, out_defined_modes[clashing_name]));
			return ERR_PARSE_ERROR;
		}
		found = found || result == Scan::HIT;
	}

	if (!found) {
		_set_error(vformat(in_is_stencil ? RTR("Invalid stencil mode: '%s'.") : RTR("Invalid render mode: '%s'."), smode));
		return ERR_PARSE_ERROR;
	}

	accepted_modes.push_back(mode);
	return OK;
}

// Index of the first character that is not whitespace or part of a leading comment.
static int _get_first_ident_pos(const String &in_code_arg) {
	const int length = in_code_arg.length();
	int idx = 0;
	while (idx < length) {
		const char32_t current = in_code_arg[idx];
		const char32_t following = idx + 1 < length ? in_code_arg[idx + 1] : char32_t(0);

		if (current == '/' && following == '/') {
			const int line_end = in_code_arg.find_char('\n', idx + 2);
			if (line_end < 0) {
				return 0;
			}
			idx = line_end + 1;
		} else if (current == '/' && following == '*') {
			const int comment_end = in_code_arg.find("*/", idx + 2);
			if (comment_end < 0) {
				return 0;
			}
			idx = comment_end + 2;
		} else if (current == ' ' || current == '\t' || current == '\r' || current == '\n') {
			idx++;
		} else {
			return idx;
		}
	}
	return idx;
}

// Reads the next word, which ends at whitespace or ';'. Reports whether whitespace ended it.
static String _read_word(const String &in_code_arg, int &io_pos, bool &out_ended_by_space) {
	const int length = in_code_arg.length();
	while (io_pos < length && in_code_arg[io_pos] <= 32) {
		io_pos++;
	}
	const int start = io_pos;
	while (io_pos < length && in_code_arg[io_pos] > 32 && in_code_arg[io_pos] != ';') {
		io_pos++;
	}
	out_ended_by_space = io_pos < length && in_code_arg[io_pos] <= 32;
	return in_code_arg.substr(start, io_pos - start);
}

String ShaderLanguage::get_shader_type(const String &in_code_arg) {
	int pos = _get_first_ident_pos(in_code_arg);
	bool ended_by_space = false;

	const String keyword = _read_word(in_code_arg, pos, ended_by_space);
	if (!ended_by_space || keyword != "shader_type") {
		return String();
	}
	return _read_word(in_code_arg, pos, ended_by_space);
}

bool ShaderLanguage::is_builtin_vec_constructor(const String &in_name_arg) {
	for (const BuiltinEntry *entry = builtin_vectorized_constructors; entry->name; entry++) {
		if (in_name_arg == entry->name) {
			return true;
		}
	}
	return false;
}

bool ShaderLanguage::is_builtin_func_out_parameter(const String &in_name_arg, int in_param) {
	for (const BuiltinFuncOutArgs *entry = builtin_func_out_args; entry->name; entry++) {
		if (in_name_arg != entry->name) {
			continue;
		}
		// Slots fill from the front, and a negative one marks the end of the list.
		for (const int slot : entry->arguments) {
			if (slot == in_param) {
				return true;
			}
			if (slot < 0) {
				return false;
			}
		}
	}
	return false;
}

#ifdef DEBUG_ENABLED
void ShaderLanguage::_check_warning_accums() {
	const auto report_unused = [this](ShaderWarning::Code in_code, const HashMap<StringName, Usage> &in_usages) {
		for (const KeyValue<StringName, Usage> &U : in_usages) {
			if (!U.value.used) {
				_add_warning(in_code, U.value.decl_line, U.key);
			}
		}
	};
	for (const KeyValue<ShaderWarning::Code, HashMap<StringName, HashMap<StringName, Usage>> *> &E : warnings_check_map2) {
		for (const KeyValue<StringName, HashMap<StringName, Usage>> &T : *E.value) {
			report_unused(E.key, T.value);
		}
	}
	for (const KeyValue<ShaderWarning::Code, HashMap<StringName, Usage> *> &E : warnings_check_map) {
		report_unused(E.key, *E.value);
	}
}

List<ShaderWarning>::Element *ShaderLanguage::get_warnings_ptr() {
	return warnings.front();
}
void ShaderLanguage::enable_warning_checking(bool in_enabled) {
	check_warnings = in_enabled;
}
bool ShaderLanguage::is_warning_checking_enabled() const {
	return check_warnings;
}
void ShaderLanguage::set_warning_flags(uint32_t in_flags_arg) {
	warning_flags = in_flags_arg;
}
uint32_t ShaderLanguage::get_warning_flags() const {
	return warning_flags;
}
#endif // DEBUG_ENABLED

Error ShaderLanguage::compile(const String &in_code_arg, const ShaderCompileInfo &in_info) {
	clear();
	is_shader_inc = in_info.is_include;

	code = in_code_arg;
	global_shader_uniform_get_type_func = in_info.global_shader_uniform_type_func;

	varying_function_names = in_info.varying_function_names;
	base_varying_index = in_info.base_varying_index;

	nodes = nullptr;

	shader = alloc_node<ShaderNode>();
	const Error err = _parse_shader(in_info.functions, in_info.render_modes, in_info.stencil_modes, in_info.shader_types);

#ifdef DEBUG_ENABLED
	if (check_warnings) {
		_check_warning_accums();
	}
#endif // DEBUG_ENABLED

	return err;
}

String ShaderLanguage::get_error_text() {
	return error_str;
}

Vector<ShaderLanguage::FilePosition> ShaderLanguage::get_include_positions() {
	return include_positions;
}

int ShaderLanguage::get_error_line() {
	return error_line;
}

ShaderLanguage::ShaderNode *ShaderLanguage::get_shader() {
	return shader;
}

ShaderLanguage::ShaderLanguage() {
	nodes = nullptr;
	completion_class = TAG_GLOBAL;

	if (instance_counter.get() == 0) {
		for (const BuiltinFuncDef *def = builtin_func_defs; def->name; def++) {
			if (def->tag == SubClassTag::TAG_GLOBAL) {
				global_func_set.insert(def->name);
			}
		}
	}
	instance_counter.increment();

#ifdef DEBUG_ENABLED
	warnings_check_map.insert(ShaderWarning::UNUSED_CONSTANT, &used_constants);
	warnings_check_map.insert(ShaderWarning::UNUSED_FUNCTION, &used_functions);
	warnings_check_map.insert(ShaderWarning::UNUSED_STRUCT, &used_structs);
	warnings_check_map.insert(ShaderWarning::UNUSED_UNIFORM, &used_uniforms);
	warnings_check_map.insert(ShaderWarning::UNUSED_VARYING, &used_varyings);

	warnings_check_map2.insert(ShaderWarning::UNUSED_LOCAL_VARIABLE, &used_local_vars);
#endif // DEBUG_ENABLED
}

ShaderLanguage::~ShaderLanguage() {
	clear();
	instance_counter.decrement();
	if (instance_counter.get() == 0) {
		global_func_set.clear();
	}
}
