/**************************************************************************/
/*  shader_language_operands.cpp                                          */

#include "systems/rendering/shader_language.h"

/* Operands: literals, parenthesized expressions, constructors, names and the empty operand that stands for a missing expression. */

ShaderLanguage::Node *ShaderLanguage::_parse_operand(BlockNode *in_block_arg, const FunctionInfo &in_function_info, const OperandStart &in_start, bool &out_is_const) {
	switch (in_start.token.type) {
		case TK_PARENTHESIS_OPEN:
			return _parse_parenthesized_expression(in_block_arg, in_function_info);
		case TK_FLOAT_CONSTANT:
		case TK_INT_CONSTANT:
		case TK_UINT_CONSTANT:
		case TK_TRUE:
		case TK_FALSE:
			return _new_literal(in_start.token);
		case TK_TYPE_VOID:
			_set_error(RTR("Void value not allowed in expression."));
			return nullptr;
		case TK_CURLY_BRACKET_OPEN:
			return _parse_typed_operand(in_block_arg, in_function_info, in_start);
		case TK_IDENTIFIER:
			return _parse_identifier_operand(in_block_arg, in_function_info, in_start, out_is_const);
		default:
			break;
	}
	if (is_token_nonvoid_datatype(in_start.token.type)) {
		return _parse_typed_operand(in_block_arg, in_function_info, in_start);
	}
	return _parse_empty_operand(in_block_arg, in_start);
}

ShaderLanguage::Node *ShaderLanguage::_parse_parenthesized_expression(BlockNode *in_block_arg, const FunctionInfo &in_function_info) {
	Node *inner = _parse_and_reduce_expression(in_block_arg, in_function_info);
	if (!inner) {
		return nullptr;
	}
	if (_get_token().type != TK_PARENTHESIS_CLOSE) {
		_set_error(RTR("Expected ')' in expression."));
		return nullptr;
	}
	return inner;
}

ShaderLanguage::Node *ShaderLanguage::_new_literal(const Token &in_token) {
	Scalar value;
	DataType type = TYPE_BOOL;
	switch (in_token.type) {
		case TK_FLOAT_CONSTANT:
			value.real = in_token.constant;
			type = TYPE_FLOAT;
			break;
		case TK_INT_CONSTANT:
			value.sint = in_token.constant;
			type = TYPE_INT;
			break;
		case TK_UINT_CONSTANT:
			value.uint = in_token.constant;
			type = TYPE_UINT;
			break;
		default:
			value.boolean = in_token.type == TK_TRUE;
			break;
	}

	ConstantNode *constant = alloc_node<ConstantNode>();
	constant->values.push_back(value);
	constant->datatype = type;
	return constant;
}

/* A missing expression is allowed before the closing parenthesis of a for loop's last clause and before a semicolon. Both give an empty operator and leave the token for the caller. */
ShaderLanguage::Node *ShaderLanguage::_parse_empty_operand(const BlockNode *in_block_arg, const OperandStart &in_start) {
	const bool ends_for_clause = in_block_arg && in_block_arg->block_type == BlockNode::BLOCK_TYPE_FOR_EXPRESSION && in_start.token.type == TK_PARENTHESIS_CLOSE;
	if (!ends_for_clause && in_start.token.type != TK_SEMICOLON) {
		_set_error(vformat(RTR("Expected expression, found: '%s'."), get_token_text(in_start.token)));
		return nullptr;
	}
#ifdef DEBUG_ENABLED
	if (!ends_for_clause) {
		_warn_empty_statement(in_block_arg);
	}
#endif
	_set_tkpos(in_start.before);

	OperatorNode *empty = alloc_node<OperatorNode>();
	empty->op = OP_EMPTY;
	return empty;
}

#ifdef DEBUG_ENABLED
void ShaderLanguage::_warn_empty_statement(const BlockNode *in_block_arg) {
	const bool in_for_header = in_block_arg && (in_block_arg->block_type == BlockNode::BLOCK_TYPE_FOR_INIT || in_block_arg->block_type == BlockNode::BLOCK_TYPE_FOR_CONDITION);
	if (!in_for_header && _is_warning_enabled(ShaderWarning::FORMATTING_ERROR_FLAG)) {
		_add_line_warning(ShaderWarning::FORMATTING_ERROR, RTR("Empty statement. Remove ';' to fix this warning."));
	}
}
#endif // DEBUG_ENABLED

/* A type name starts a constructor such as vec3(...) or an array such as float[2](...). A curly bracket starts an array literal. */
ShaderLanguage::Node *ShaderLanguage::_parse_typed_operand(BlockNode *in_block_arg, const FunctionInfo &in_function_info, const OperandStart &in_start) {
	if (in_start.token.type == TK_CURLY_BRACKET_OPEN) {
		_set_tkpos(in_start.before);
		return _parse_array_constructor(in_block_arg, in_function_info);
	}

	Token token = in_start.token;
	DataPrecision precision = PRECISION_DEFAULT;
	if (is_token_precision(token.type)) {
		precision = get_token_precision(token.type);
		token = _get_token();
	}

	const DataType datatype = get_token_datatype(token.type);
	if (precision != PRECISION_DEFAULT && _validate_precision(datatype, precision) != OK) {
		return nullptr;
	}

	token = _get_token();
	if (token.type == TK_BRACKET_OPEN) {
		_set_tkpos(in_start.before);
		return _parse_array_constructor(in_block_arg, in_function_info);
	}
	if (token.type != TK_PARENTHESIS_OPEN) {
		_set_error(RTR("Expected '(' after the type name."));
		return nullptr;
	}
	return _parse_type_constructor(in_block_arg, in_function_info, datatype, precision);
}

/* The arguments of a constructor such as vec3(...), after its opening parenthesis. */
ShaderLanguage::Node *ShaderLanguage::_parse_type_constructor(BlockNode *in_block_arg, const FunctionInfo &in_function_info, DataType in_type, DataPrecision in_precision) {
	OperatorNode *constructor = alloc_node<OperatorNode>();
	constructor->op = OP_CONSTRUCT;
	if (in_precision != PRECISION_DEFAULT) {
		constructor->return_precision_cache = in_precision;
	}

	VariableNode *type_name = alloc_node<VariableNode>();
	type_name->name = get_datatype_name(in_type);
	constructor->arguments.push_back(type_name);

	int completing_argument = -1;
	const bool arguments_ok = _parse_function_arguments(in_block_arg, in_function_info, constructor, &completing_argument);
	if (completing_argument >= 0) {
		_mark_call_completion(in_block_arg, type_name->name, completing_argument);
	}
	if (!arguments_ok) {
		return nullptr;
	}

	if (!_validate_function_call(in_block_arg, in_function_info, constructor, &constructor->return_cache, &constructor->struct_name)) {
		_set_error(vformat(RTR("No matching constructor found for: '%s'."), String(type_name->name)));
		return nullptr;
	}
	return _reduce_expression(in_block_arg, constructor);
}

/* Records that the cursor sits in the argument list of a call, so completion can show the call's signature. */
void ShaderLanguage::_mark_call_completion(BlockNode *in_block_arg, const StringName &in_function, int in_argument) {
	completion_type = COMPLETION_CALL_ARGUMENTS;
	completion_line = tk_line;
	completion_block = in_block_arg;
	completion_function = in_function;
	completion_argument = in_argument;
}

/* A name: a struct constructor and a function call when a parenthesis follows, anything else is a variable or an array. */
ShaderLanguage::Node *ShaderLanguage::_parse_identifier_operand(BlockNode *in_block_arg, const FunctionInfo &in_function_info, const OperandStart &in_start, bool &out_is_const) {
	_set_tkpos(in_start.before);
	StringName identifier;
	_get_completable_identifier(in_block_arg, COMPLETION_IDENTIFIER, identifier);

	if (_get_token().type != TK_PARENTHESIS_OPEN) {
		return _parse_name_reference(in_block_arg, in_function_info, identifier, in_start.after, out_is_const);
	}
	if (shader->structs.has(identifier)) {
		return _parse_struct_constructor(in_block_arg, in_function_info, identifier, shader->structs[identifier].shader_struct);
	}
	return _parse_function_call(in_block_arg, in_function_info, identifier);
}

/* The arguments of a struct constructor, one for each member in the order of declaration. */
ShaderLanguage::Node *ShaderLanguage::_parse_struct_constructor(BlockNode *in_block_arg, const FunctionInfo &in_function_info, const StringName &in_name, const StructNode *in_struct) {
	OperatorNode *constructor = alloc_node<OperatorNode>();
	constructor->op = OP_STRUCT;
	constructor->struct_name = in_name;
	constructor->return_cache = TYPE_STRUCT;

	VariableNode *struct_name = alloc_node<VariableNode>();
	struct_name->name = in_name;
	constructor->arguments.push_back(struct_name);

	for (MemberNode *member : in_struct->members) {
		Node *argument = _parse_struct_constructor_argument(in_block_arg, in_function_info, member);
		if (!argument) {
			return nullptr;
		}
		if (member != in_struct->members.back()->get() && _get_token().type != TK_COMMA) {
			_set_expected_error(",");
			return nullptr;
		}
		constructor->arguments.push_back(argument);
	}

	if (_get_token().type != TK_PARENTHESIS_CLOSE) {
		_set_expected_error(")");
		return nullptr;
	}
	return constructor;
}

ShaderLanguage::Node *ShaderLanguage::_parse_struct_constructor_argument(BlockNode *in_block_arg, const FunctionInfo &in_function_info, MemberNode *in_member) {
	if (in_member->array_size != 0) {
		return _parse_array_constructor(in_block_arg, in_function_info, { in_member->get_datatype(), in_member->struct_name, in_member->array_size, false });
	}
	Node *value = _parse_and_reduce_expression(in_block_arg, in_function_info);
	if (!value || !_compare_datatypes_in_nodes(in_member, value)) {
		return nullptr;
	}
	return value;
}

/* A variable, a constant or an array. Inside an array method only that array's methods are names. */
ShaderLanguage::Node *ShaderLanguage::_parse_name_reference(BlockNode *in_block_arg, const FunctionInfo &in_function_info, const StringName &in_identifier, const TkPos &in_after, bool &out_is_const) {
	last_name = in_identifier;
	last_type = IDENTIFIER_MAX;
	_set_tkpos(in_after);

	NamedValue value;
	if (in_block_arg && in_block_arg->block_tag != SubClassTag::TAG_GLOBAL) {
		if (!_is_array_method(in_block_arg->block_tag, in_identifier)) {
			_set_error(vformat(RTR("Unknown identifier in expression: '%s'."), String(in_identifier)));
			return nullptr;
		}
	} else if (!_resolve_named_value(in_block_arg, in_function_info, in_identifier, value)) {
		return nullptr;
	}
	out_is_const = value.is_const;

	if (value.array_size > 0) {
		return _parse_array_reference(in_block_arg, in_function_info, in_identifier, value);
	}
	VariableNode *variable = alloc_node<VariableNode>();
	variable->name = in_identifier;
	variable->datatype_cache = value.type;
	variable->is_const = value.is_const;
	variable->struct_name = value.struct_name;
	variable->is_local = value.is_local;
	return variable;
}

bool ShaderLanguage::_is_array_method(SubClassTag in_tag, const StringName &in_name) const {
	for (int i = 0; builtin_func_defs[i].name; i++) {
		if (builtin_func_defs[i].tag == in_tag && builtin_func_defs[i].name == in_name) {
			return true;
		}
	}
	return false;
}

/* Looks the name up and checks that it may appear here. Records the use for warnings and for the stage rules on varyings. */
bool ShaderLanguage::_resolve_named_value(BlockNode *in_block_arg, const FunctionInfo &in_function_info, const StringName &in_identifier, NamedValue &out_value) {
	if (!_find_identifier(in_block_arg, false, in_function_info, in_identifier, &out_value.type, &out_value.kind, &out_value.is_const, &out_value.array_size, &out_value.struct_name)) {
		_set_unknown_identifier_error(in_identifier);
		return false;
	}
	if (is_const_decl && !out_value.is_const) {
		_set_error(RTR("Expected constant expression."));
		return false;
	}
	if (out_value.kind == IDENTIFIER_FUNCTION) {
		_set_error(vformat(RTR("Can't use function as identifier: '%s'."), String(in_identifier)));
		return false;
	}
#ifdef DEBUG_ENABLED
	if (check_warnings) {
		const FunctionNode *function = _get_enclosing_function(in_block_arg);
		_parse_used_identifier(in_identifier, out_value.kind, function ? function->name : StringName());
	}
#endif // DEBUG_ENABLED
	if (out_value.kind == IDENTIFIER_VARYING && _check_varying_use(in_identifier) != OK) {
		return false;
	}
#ifdef DEBUG_ENABLED
	if (out_value.kind == IDENTIFIER_BUILTIN_VAR && String(in_identifier) == "POSITION") {
		_warn_magic_position_write();
	}
#endif // DEBUG_ENABLED
	last_type = out_value.is_const ? IDENTIFIER_CONSTANT : out_value.kind;
	out_value.is_local = out_value.kind == IDENTIFIER_LOCAL_VAR || out_value.kind == IDENTIFIER_FUNCTION_ARGUMENT;
	return true;
}

void ShaderLanguage::_set_unknown_identifier_error(const StringName &in_identifier) {
	if (in_identifier == "SCREEN_TEXTURE" || in_identifier == "DEPTH_TEXTURE" || in_identifier == "NORMAL_ROUGHNESS_TEXTURE") {
		const String name = String(in_identifier);
		const String name_lower = name.to_lower();
		_set_error(vformat(RTR("%s has been removed in favor of using hint_%s with a uniform.\nTo continue with minimal code changes add 'uniform sampler2D %s : hint_%s, filter_linear_mipmap;' near the top of your shader."), name, name_lower, name, name_lower));
		return;
	}
	_set_error(vformat(RTR("Unknown identifier in expression: '%s'."), String(in_identifier)));
}

/* A varying written in one stage may be read in the next. Reading it before any write in the fragment stage is an error for the types the vertex stage cannot interpolate. */
Error ShaderLanguage::_check_varying_use(const StringName &in_identifier) {
	const TkPos position = _get_tkpos();
	Token next = _get_token();
	if (next.type == TK_BRACKET_OPEN) {
		// An array element: skip the index and the closing bracket.
		_get_token();
		_get_token();
		next = _get_token();
	}
	_set_tkpos(position);

	ShaderNode::Varying &varying = shader->varyings[in_identifier];
	_record_restricted_item(current_function, in_identifier, CallInfo::Item::ITEM_TYPE_VARYING, position);

	if (is_token_operator_assign(next.type)) {
		String error;
		if (!_validate_varying_assign(varying, &error)) {
			_set_error(error);
			return ERR_PARSE_ERROR;
		}
		return OK;
	}
	if (varying.stage != ShaderNode::Varying::STAGE_UNKNOWN || varying.type >= TYPE_INT) {
		return OK;
	}
	if (current_function == varying_function_names.vertex) {
		_set_error(vformat(RTR("Varying with '%s' data type may only be used in the '%s' function."), get_datatype_name(varying.type), "fragment"));
	} else {
		_set_error(vformat(RTR("Varying '%s' must be assigned in the '%s' function first."), in_identifier, "fragment"));
	}
	return ERR_PARSE_ERROR;
}

#ifdef DEBUG_ENABLED
/* Warns when a vertex function writes POSITION as vec4(VERTEX, ...). That form skips the projection that the vertex stage normally applies. */
void ShaderLanguage::_warn_magic_position_write() {
	if (!_is_warning_enabled(ShaderWarning::MAGIC_POSITION_WRITE_FLAG) || String(shader_type_identifier) != "spatial" || current_function != "vertex") {
		return;
	}
	const TkPos position = _get_tkpos();
	if (_get_token().type == TK_OP_ASSIGN &&
			_get_token().type == TK_TYPE_VEC4 &&
			_get_token().type == TK_PARENTHESIS_OPEN &&
			_get_token().text == "VERTEX" &&
			_get_token().type == TK_COMMA) {
		_add_line_warning(ShaderWarning::MAGIC_POSITION_WRITE);
	}
	_set_tkpos(position);
}
#endif // DEBUG_ENABLED

/* An array name with what may follow it: an index, a method call or an assignment of a whole array. */
ShaderLanguage::Node *ShaderLanguage::_parse_array_reference(BlockNode *in_block_arg, const FunctionInfo &in_function_info, const StringName &in_identifier, const NamedValue &in_value) {
	const ArrayTarget target = { in_value.type, in_value.struct_name, in_value.array_size, in_value.is_const };
	ArrayAccess access;
	if (_parse_array_access(in_block_arg, in_function_info, target, access) != OK) {
		return nullptr;
	}

	ArrayNode *array = alloc_node<ArrayNode>();
	array->name = in_identifier;
	array->datatype_cache = in_value.type;
	array->struct_name = in_value.struct_name;
	array->index_expression = access.index;
	array->call_expression = access.call;
	array->assign_expression = access.assign;
	array->is_const = in_value.is_const;
	array->array_size = in_value.array_size;
	array->is_local = in_value.is_local;
	return array;
}

/* Reads what follows an array name or an array member. With none of the three forms the position is left unchanged. */
Error ShaderLanguage::_parse_array_access(BlockNode *in_block_arg, const FunctionInfo &in_function_info, const ArrayTarget &in_target, ArrayAccess &out_access) {
	const TkPos position = _get_tkpos();
	switch (_get_token().type) {
		case TK_OP_ASSIGN:
			if (in_target.is_const) {
				_set_error(RTR("Constants cannot be modified."));
				return ERR_PARSE_ERROR;
			}
			out_access.assign = _parse_array_constructor(in_block_arg, in_function_info, in_target);
			return out_access.assign ? OK : ERR_PARSE_ERROR;
		case TK_PERIOD:
			out_access.call = _parse_array_method_call(in_block_arg, in_function_info);
			return out_access.call ? OK : ERR_PARSE_ERROR;
		case TK_BRACKET_OPEN:
			out_access.index = _parse_array_subscript(in_block_arg, in_function_info, in_target.size);
			return out_access.index ? OK : ERR_PARSE_ERROR;
		default:
			_set_tkpos(position);
			return OK;
	}
}

/* The call after the dot of an array, such as length(). Only array methods are names there, so parsing stops after the one operand. */
ShaderLanguage::Node *ShaderLanguage::_parse_array_method_call(BlockNode *in_block_arg, const FunctionInfo &in_function_info) {
	completion_class = TAG_ARRAY;
	if (in_block_arg != nullptr) {
		in_block_arg->block_tag = SubClassTag::TAG_ARRAY;
	}
	Node *call = _parse_operand_expression(in_block_arg, in_function_info, _read_operand_start());
	if (in_block_arg != nullptr) {
		in_block_arg->block_tag = SubClassTag::TAG_GLOBAL;
	}
	return call;
}
