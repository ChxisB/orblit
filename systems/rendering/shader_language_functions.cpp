/**************************************************************************/
/*  shader_language_functions.cpp                                         */

#include "systems/rendering/shader_completion_context.h"
#include "systems/rendering/shader_language.h"

/* Top-level constants and functions, which start the same way: an optional const, a precision, a type and a name. */

Error ShaderLanguage::_parse_constant_or_function(GlobalScope &io_scope, const Token &in_token) {
	GlobalDeclarationHead head;
	RETURN_IF_ERROR(_read_global_declaration_head(io_scope, in_token, head));

	const Token tk = _get_token();
	if (tk.type == TK_PARENTHESIS_OPEN) {
		if (head.is_constant) {
			_set_error(vformat(RTR("'%s' qualifier cannot be used with a function return type."), "const"));
			return ERR_PARSE_ERROR;
		}
		return _parse_function(io_scope, head);
	}

	if (head.type == TYPE_VOID) {
		_set_error(RTR("Expected '(' after function identifier."));
		return ERR_PARSE_ERROR;
	}
	return _parse_global_constants(io_scope, head, tk);
}

/* Reads `const highp vec3[2] name` up to the name, which both constants and functions have. */
Error ShaderLanguage::_read_global_declaration_head(const GlobalScope &in_scope, const Token &in_token, GlobalDeclarationHead &out_head) {
	Token tk = in_token;
	if (tk.type == TK_CONST) {
		out_head.is_constant = true;
		tk = _get_token();
	}
	if (is_token_precision(tk.type)) {
		out_head.precision = get_token_precision(tk.type);
		tk = _get_token();
	}
	RETURN_IF_ERROR(_read_global_type(tk, out_head));

	TkPos before_name = _get_tkpos();
	tk = _get_token();
#ifdef DEBUG_ENABLED
	keyword_completion_context = CF_UNSPECIFIED;
#endif // DEBUG_ENABLED
	if (tk.type == TK_BRACKET_OPEN) {
		RETURN_IF_ERROR(_parse_array_size(nullptr, in_scope.constants, !out_head.is_constant, nullptr, &out_head.array_size, &out_head.unknown_size));
		out_head.fixed_array_size = true;
		before_name = _get_tkpos();
	}
	_set_tkpos(before_name);

	_get_completable_identifier(nullptr, COMPLETION_MAIN_FUNCTION, out_head.name);
	if (out_head.name == StringName()) {
		_set_error(out_head.is_constant ? RTR("Expected an identifier or '[' after type.") : RTR("Expected a function name after type."));
		return ERR_PARSE_ERROR;
	}

	IdentifierType existing_kind;
	if (shader->structs.has(out_head.name) || (_find_identifier(nullptr, false, in_scope.constants, out_head.name, nullptr, &existing_kind) && existing_kind != IDENTIFIER_FUNCTION) || has_builtin(in_scope.functions, out_head.name, !out_head.is_constant)) {
		_set_redefinition_error(String(out_head.name));
		return ERR_PARSE_ERROR;
	}
	return OK;
}

/* Reads the data type of a constant or the return type of a function. A struct name counts as a type. */
Error ShaderLanguage::_read_global_type(const Token &in_token, GlobalDeclarationHead &io_head) {
	io_head.is_struct = shader->structs.has(in_token.text);
	if (io_head.is_struct) {
		io_head.struct_name = in_token.text;
	} else {
#ifdef DEBUG_ENABLED
		Token next;
		if (_lookup_next(next) && next.type == TK_UNIFORM) {
			keyword_completion_context = CF_UNIFORM_QUALIFIER;
		}
#endif // DEBUG_ENABLED
		if (!is_token_datatype(in_token.type)) {
			_set_error(RTR("Expected constant, function, uniform or varying."));
			return ERR_PARSE_ERROR;
		}
		if (!is_token_variable_datatype(in_token.type)) {
			_set_error(io_head.is_constant ? RTR("Invalid constant type (samplers are not allowed).") : RTR("Invalid function type (samplers are not allowed)."));
			return ERR_PARSE_ERROR;
		}
	}

	io_head.type = io_head.is_struct ? TYPE_STRUCT : get_token_datatype(in_token.type);
	if (io_head.precision != PRECISION_DEFAULT && _validate_precision(io_head.type, io_head.precision) != OK) {
		return ERR_PARSE_ERROR;
	}
	return OK;
}

/* Reads `name = value, name = value;`. Each name may carry its own array size. */
Error ShaderLanguage::_parse_global_constants(GlobalScope &io_scope, GlobalDeclarationHead &io_head, Token in_token) {
	Token tk = in_token;
	while (true) {
		ShaderNode::Constant constant;
		constant.name = io_head.name;
		constant.type = io_head.is_struct ? TYPE_STRUCT : io_head.type;
		constant.struct_name = io_head.struct_name;
		constant.precision = io_head.precision;
		constant.initializer = nullptr;
		constant.array_size = io_head.array_size;
		is_const_decl = true;

		if (tk.type == TK_BRACKET_OPEN) {
			RETURN_IF_ERROR(_parse_array_size(nullptr, io_scope.constants, false, nullptr, &constant.array_size, &io_head.unknown_size));
			tk = _get_token();
		}
		RETURN_IF_ERROR(_parse_global_constant_value(io_scope, io_head, constant, tk));

		shader->constants[io_head.name] = constant;
		shader->vconstants.push_back(constant);
#ifdef DEBUG_ENABLED
		if (_is_warning_enabled(ShaderWarning::UNUSED_CONSTANT_FLAG)) {
			used_constants.insert(io_head.name, Usage(tk_line));
		}
#endif // DEBUG_ENABLED

		if (tk.type == TK_SEMICOLON) {
			is_const_decl = false;
			return OK;
		}
		if (tk.type != TK_COMMA) {
			_set_expected_error(",", ";");
			return ERR_PARSE_ERROR;
		}
		RETURN_IF_ERROR(_read_next_constant_name(io_scope, io_head, tk));
	}
}

/* After a comma: reads the next name of the same declaration. The token ends on the one after the name. */
Error ShaderLanguage::_read_next_constant_name(const GlobalScope &in_scope, GlobalDeclarationHead &io_head, Token &io_token) {
	io_token = _get_token();
	if (io_token.type != TK_IDENTIFIER) {
		_set_error(RTR("Expected an identifier after type."));
		return ERR_PARSE_ERROR;
	}

	io_head.name = io_token.text;
	if (_find_identifier(nullptr, false, in_scope.constants, io_head.name) || has_builtin(in_scope.functions, io_head.name)) {
		_set_redefinition_error(String(io_head.name));
		return ERR_PARSE_ERROR;
	}

	io_token = _get_token();
	if (!io_head.fixed_array_size) {
		io_head.array_size = 0;
	}
	io_head.unknown_size = false;
	return OK;
}

/* Reads `= value` of a constant and the token after it. A constant must have a value. */
Error ShaderLanguage::_parse_global_constant_value(const GlobalScope &in_scope, GlobalDeclarationHead &io_head, ShaderNode::Constant &io_constant, Token &io_token) {
	const bool is_array = io_constant.array_size > 0 || io_head.unknown_size;
	if (io_token.type != TK_OP_ASSIGN) {
		_set_error(is_array ? RTR("Expected array initialization.") : RTR("Expected initialization of constant."));
		return ERR_PARSE_ERROR;
	}
	if (!io_head.is_constant) {
		_set_error(vformat(RTR("Global non-constant variables are not supported. Expected '%s' keyword before constant definition."), "const"));
		return ERR_PARSE_ERROR;
	}

	if (is_array) {
		RETURN_IF_ERROR(_parse_global_array_value(in_scope, io_head, io_constant));
	} else {
		RETURN_IF_ERROR(_parse_global_scalar_value(in_scope, io_head, io_constant));
	}
	io_token = _get_token();
	return OK;
}

Error ShaderLanguage::_parse_global_scalar_value(const GlobalScope &in_scope, const GlobalDeclarationHead &in_head, ShaderNode::Constant &io_constant) {
#ifdef DEBUG_ENABLED
	if (io_constant.type == DataType::TYPE_BOOL) {
		keyword_completion_context = CF_BOOLEAN;
	}
#endif // DEBUG_ENABLED
	Node *value = _parse_and_reduce_expression(nullptr, in_scope.constants);
	if (!value) {
		return ERR_PARSE_ERROR;
	}
#ifdef DEBUG_ENABLED
	if (io_constant.type == DataType::TYPE_BOOL) {
		keyword_completion_context = CF_GLOBAL_SPACE;
	}
#endif // DEBUG_ENABLED
	if (value->type == Node::NODE_TYPE_OPERATOR && static_cast<OperatorNode *>(value)->op == OP_CALL) {
		RETURN_IF_ERROR(_require_constant_call_arguments(static_cast<OperatorNode *>(value)));
	}

	io_constant.initializer = value;
	if (!_compare_datatypes(in_head.type, in_head.struct_name, 0, value->get_datatype(), value->get_datatype_name(), value->get_array_size())) {
		return ERR_PARSE_ERROR;
	}
	return OK;
}

/* Reads `{ a, b }` or `type[size](a, b)` for a constant array and builds its initializer node. */
Error ShaderLanguage::_parse_global_array_value(const GlobalScope &in_scope, GlobalDeclarationHead &io_head, ShaderNode::Constant &io_constant) {
	VariableDeclarationNode::Declaration declaration;
	declaration.name = io_head.name;
	declaration.size = io_constant.array_size;

	Token tk = _get_token();
	bool has_type_prefix = false;
	if (tk.type != TK_CURLY_BRACKET_OPEN) {
		if (io_head.unknown_size) {
			_set_expected_error("{");
			return ERR_PARSE_ERROR;
		}
		has_type_prefix = true;
		RETURN_IF_ERROR(_parse_global_array_type_prefix(in_scope, io_constant, tk));
	}

	const bool is_curly = tk.type == TK_CURLY_BRACKET_OPEN;
	if ((has_type_prefix && is_curly) || (!is_curly && tk.type != TK_PARENTHESIS_OPEN)) {
		_set_expected_error("(");
		return ERR_PARSE_ERROR;
	}
	RETURN_IF_ERROR(_parse_global_array_elements(in_scope, io_constant, declaration, is_curly));

	if (io_head.unknown_size) {
		declaration.size = declaration.initializer.size();
		io_constant.array_size = declaration.initializer.size();
	} else if (declaration.initializer.size() != io_constant.array_size) {
		_set_error(vformat(RTR("Array size mismatch. Expected %d elements (found %d)."), io_constant.array_size, declaration.initializer.size()));
		return ERR_PARSE_ERROR;
	}
	io_head.array_size = io_constant.array_size;

	ConstantNode *initializer = alloc_node<ConstantNode>();
	initializer->datatype = io_constant.type;
	initializer->struct_name = io_constant.struct_name;
	initializer->array_size = io_constant.array_size;
	initializer->array_declarations.push_back(declaration);
	io_constant.initializer = initializer;
	return OK;
}

/* Reads the `highp float[3]` in front of the parenthesised elements and checks that it names the declared type. */
Error ShaderLanguage::_parse_global_array_type_prefix(const GlobalScope &in_scope, const ShaderNode::Constant &in_constant, Token &io_token) {
	ArrayTypeSpec written;
	if (is_token_precision(io_token.type)) {
		written.precision = get_token_precision(io_token.type);
		io_token = _get_token();
		if (!is_token_nonvoid_datatype(io_token.type)) {
			_set_error(RTR("Expected data type after precision modifier."));
			return ERR_PARSE_ERROR;
		}
	}

	if (shader->structs.has(io_token.text)) {
		written.type = TYPE_STRUCT;
		written.struct_name = io_token.text;
	} else {
		if (!is_token_variable_datatype(io_token.type)) {
			_set_error(RTR("Invalid data type for the array."));
			return ERR_PARSE_ERROR;
		}
		written.type = get_token_datatype(io_token.type);
	}

	io_token = _get_token();
	if (io_token.type != TK_BRACKET_OPEN) {
		_set_expected_error("[");
		return ERR_PARSE_ERROR;
	}
	bool is_unknown_size = false;
	RETURN_IF_ERROR(_parse_array_size(nullptr, in_scope.constants, false, nullptr, &written.array_size, &is_unknown_size));
	if (is_unknown_size) {
		written.array_size = in_constant.array_size;
	}
	io_token = _get_token();

	ArrayTypeSpec declared;
	declared.precision = in_constant.precision;
	declared.type = in_constant.type;
	declared.struct_name = in_constant.struct_name;
	declared.array_size = in_constant.array_size;
	return _check_array_type_agrees(declared, written);
}

/* Reads the elements up to the closing `)` or `}`. Every element must be a constant of the element type. */
Error ShaderLanguage::_parse_global_array_elements(const GlobalScope &in_scope, const ShaderNode::Constant &in_constant, VariableDeclarationNode::Declaration &io_declaration, bool in_is_curly) {
	const TokenType closing_type = in_is_curly ? TK_CURLY_BRACKET_CLOSE : TK_PARENTHESIS_CLOSE;
	bool at_end = false;
	while (!at_end) {
		Node *element = _parse_and_reduce_expression(nullptr, in_scope.constants);
		if (!element) {
			return ERR_PARSE_ERROR;
		}
		if (element->type == Node::NODE_TYPE_OPERATOR && static_cast<OperatorNode *>(element)->op == OP_CALL) {
			_set_error(RTR("Expected constant expression."));
			return ERR_PARSE_ERROR;
		}
		if (!_compare_datatypes(in_constant.type, in_constant.struct_name, 0, element->get_datatype(), element->get_datatype_name(), 0)) {
			return ERR_PARSE_ERROR;
		}

		const Token tk = _get_token();
		at_end = tk.type == closing_type;
		if (!at_end && tk.type != TK_COMMA) {
			_set_expected_error(in_is_curly ? "}" : ")", ",");
			return ERR_PARSE_ERROR;
		}
		io_declaration.initializer.push_back(element);
	}
	return OK;
}

/* Reads a function after its name and the opening parenthesis: parameters, then the body. */
Error ShaderLanguage::_parse_function(GlobalScope &io_scope, const GlobalDeclarationHead &in_head) {
	const StringName &name = in_head.name;
	const FunctionInfo builtins = _function_builtins(io_scope, name);

	for (const ShaderNode::Function &existing : shader->vfunctions) {
		if (!existing.callable && existing.name == name) {
			_set_redefinition_error(String(name));
			return ERR_PARSE_ERROR;
		}
	}

	ShaderNode::Function function;
	function.callable = !io_scope.functions.has(name);
	function.name = name;
	function.rname = name;

	FunctionNode *node = alloc_node<FunctionNode>();
	function.function = node;
	node->name = name;
	node->rname = name;
	node->return_type = in_head.type;
	node->return_struct_name = in_head.struct_name;
	node->return_precision = in_head.precision;
	node->return_array_size = in_head.array_size;
	// Custom functions may discard where the shader type supports it.
	node->can_discard = io_scope.functions.has(name) ? io_scope.functions[name].can_discard : is_discard_supported;

	if (!function_overload_count.has(name)) {
		function_overload_count.insert(name, 0);
	} else {
		function_overload_count[name]++;
	}

	node->body = alloc_node<BlockNode>();
	node->body->parent_function = node;

	RETURN_IF_ERROR(_parse_function_parameters(io_scope, builtins, node));
	RETURN_IF_ERROR(_register_function(io_scope, function, node));
	return _parse_function_body(builtins, node);
}

/* The names a function body can use: its own stage built-ins, the global ones such as TIME, and the constants such as PI. */
ShaderLanguage::FunctionInfo ShaderLanguage::_function_builtins(const GlobalScope &in_scope, const StringName &in_name) const {
	FunctionInfo builtins;
	if (in_scope.functions.has(in_name)) {
		builtins = in_scope.functions[in_name];
	}
	for (const char *group : { "global", "constants" }) {
		if (in_scope.functions.has(group)) {
			for (const KeyValue<StringName, BuiltInInfo> &entry : in_scope.functions[group].built_ins) {
				builtins.built_ins.insert(entry.key, entry.value);
			}
		}
	}
	return builtins;
}

/* Reads the parameters up to the closing parenthesis. */
Error ShaderLanguage::_parse_function_parameters(const GlobalScope &in_scope, const FunctionInfo &in_builtins, FunctionNode *io_function) {
	Token tk = _get_token();
	while (tk.type != TK_PARENTHESIS_CLOSE) {
#ifdef DEBUG_ENABLED
		_begin_parameter_completion();
#endif // DEBUG_ENABLED
		RETURN_IF_ERROR(_parse_function_parameter(in_scope, in_builtins, io_function, tk));

		if (tk.type == TK_COMMA) {
			tk = _get_token();
		} else if (tk.type != TK_PARENTHESIS_CLOSE) {
			_set_expected_error(",", ")");
			return ERR_PARSE_ERROR;
		}
	}
	return OK;
}

/* Reads one parameter such as `const in highp float a[2]`. The token ends on the one after the parameter. */
Error ShaderLanguage::_parse_function_parameter(const GlobalScope &in_scope, const FunctionInfo &in_builtins, FunctionNode *io_function, Token &io_token) {
	FunctionNode::Argument argument;
	argument.precision = PRECISION_DEFAULT;
	argument.tex_argument_check = false;
	argument.tex_builtin_check = false;
	argument.tex_argument_filter = FILTER_DEFAULT;
	argument.tex_argument_repeat = REPEAT_DEFAULT;

	RETURN_IF_ERROR(_read_parameter_qualifiers(io_token, argument));
	RETURN_IF_ERROR(_read_parameter_type(io_token, argument));
	RETURN_IF_ERROR(_read_parameter_name(in_scope, io_token, argument));
	RETURN_IF_ERROR(_check_parameter_name(in_scope, in_builtins, io_function, argument.name));
	io_token = _get_token();
	if (io_token.type == TK_BRACKET_OPEN) {
		RETURN_IF_ERROR(_parse_array_size(nullptr, in_scope.constants, true, nullptr, &argument.array_size, nullptr));
		io_token = _get_token();
	}
	io_function->arguments.push_back(argument);
	return OK;
}

/* Reads the optional `const` and the optional `in`, `out` or `inout`. */
Error ShaderLanguage::_read_parameter_qualifiers(Token &io_token, FunctionNode::Argument &io_argument) {
	io_argument.qualifier = ARGUMENT_QUALIFIER_IN;
	io_argument.is_const = io_token.type == TK_CONST;
	if (io_argument.is_const) {
		io_token = _get_token();
#ifdef DEBUG_ENABLED
		_narrow_parameter_completion_after_const();
#endif // DEBUG_ENABLED
	}

	if (!is_token_arg_qual(io_token.type)) {
		return OK;
	}

	// The error is returned after completion is updated, so completion still works at this spot.
	bool misplaced = false;
	switch (io_token.type) {
		case TK_ARG_IN:
			break;
		case TK_ARG_OUT:
			io_argument.qualifier = ARGUMENT_QUALIFIER_OUT;
			if (io_argument.is_const) {
				_set_error(vformat(RTR("The '%s' qualifier cannot be used within a function parameter declared with '%s'."), "out", "const"));
				misplaced = true;
			}
			break;
		case TK_ARG_INOUT:
			io_argument.qualifier = ARGUMENT_QUALIFIER_INOUT;
			if (io_argument.is_const) {
				_set_error(vformat(RTR("The '%s' qualifier cannot be used within a function parameter declared with '%s'."), "inout", "const"));
				misplaced = true;
			}
			break;
		default:
			misplaced = true;
			break;
	}
	io_token = _get_token();
#ifdef DEBUG_ENABLED
	_narrow_parameter_completion_after_qualifier();
#endif // DEBUG_ENABLED
	return misplaced ? ERR_PARSE_ERROR : OK;
}

/* Reads the optional precision and the data type, which may be a struct. */
Error ShaderLanguage::_read_parameter_type(Token &io_token, FunctionNode::Argument &io_argument) {
	if (is_token_precision(io_token.type)) {
		io_argument.precision = get_token_precision(io_token.type);
		io_token = _get_token();
#ifdef DEBUG_ENABLED
		_narrow_parameter_completion_after_precision();
#endif // DEBUG_ENABLED
	}

	const bool is_struct_type = shader->structs.has(io_token.text);
	if (is_struct_type) {
		io_argument.struct_name = io_token.text;
#ifdef DEBUG_ENABLED
		_mark_struct_used(io_argument.struct_name);
#endif // DEBUG_ENABLED
	}
	if (!is_struct_type && !is_token_datatype(io_token.type)) {
		_set_error(RTR("Expected a valid data type for argument."));
		return ERR_PARSE_ERROR;
	}
	if ((io_argument.qualifier == ARGUMENT_QUALIFIER_OUT || io_argument.qualifier == ARGUMENT_QUALIFIER_INOUT) && is_sampler_type(get_token_datatype(io_token.type))) {
		_set_error(RTR("Opaque types cannot be output parameters."));
		return ERR_PARSE_ERROR;
	}

	io_argument.type = is_struct_type ? TYPE_STRUCT : get_token_datatype(io_token.type);
	if (!is_struct_type && io_argument.type == TYPE_VOID) {
		_set_error(RTR("Void type not allowed as argument."));
		return ERR_PARSE_ERROR;
	}
	if (io_argument.precision != PRECISION_DEFAULT && _validate_precision(io_argument.type, io_argument.precision) != OK) {
		return ERR_PARSE_ERROR;
	}
#ifdef DEBUG_ENABLED
	keyword_completion_context = CF_UNSPECIFIED;
#endif // DEBUG_ENABLED
	return OK;
}

/* Reads the parameter name. An array size may come before the name, as in `float[2] a`. */
Error ShaderLanguage::_read_parameter_name(const GlobalScope &in_scope, Token &io_token, FunctionNode::Argument &io_argument) {
	io_token = _get_token();
	if (io_token.type == TK_BRACKET_OPEN) {
		RETURN_IF_ERROR(_parse_array_size(nullptr, in_scope.constants, true, nullptr, &io_argument.array_size, nullptr));
		io_token = _get_token();
	}
	if (io_token.type != TK_IDENTIFIER) {
		_set_error(RTR("Expected an identifier for argument name."));
		return ERR_PARSE_ERROR;
	}
	io_argument.name = io_token.text;
	return OK;
}

/* A parameter may not reuse the name of a variable in the function or of a built-in. */
Error ShaderLanguage::_check_parameter_name(const GlobalScope &in_scope, const FunctionInfo &in_builtins, FunctionNode *io_function, const StringName &in_name) {
	IdentifierType existing_kind;
	if ((_find_identifier(io_function->body, false, in_builtins, in_name, (DataType *)nullptr, &existing_kind) && existing_kind != IDENTIFIER_FUNCTION) || has_builtin(in_scope.functions, in_name)) {
		_set_redefinition_error(String(in_name));
		return ERR_PARSE_ERROR;
	}
	return OK;
}

/* Adds the function to the shader. A second function of the same name is an overload and gets a made-up name that the compiler later replaces. */
Error ShaderLanguage::_register_function(const GlobalScope &in_scope, ShaderNode::Function &io_function, FunctionNode *io_node) {
	const StringName name = io_function.rname;
	int overload_index = 0;
	RETURN_IF_ERROR(_find_overload_index(name, io_node, overload_index));
	if (overload_index > 0) {
		const String overload_name = vformat("%s@%s", name, itos(overload_index + 1));
		io_function.name = overload_name;
		io_node->name = overload_name;
	}

	shader->functions.insert(io_node->name, io_function);
	shader->vfunctions.push_back(io_function);

	CallInfo call_info;
	call_info.name = io_node->name;
	calls_info.insert(io_node->name, call_info);

#ifdef DEBUG_ENABLED
	if (_is_warning_enabled(ShaderWarning::UNUSED_FUNCTION_FLAG) && !in_scope.functions.has(name)) {
		used_functions.insert(io_node->name, Usage(tk_line));
	}
#endif // DEBUG_ENABLED

	if (in_scope.functions.has(name)) {
		return _check_stage_function_form(name, io_node);
	}
	return OK;
}

/* Counts the earlier overloads of the name, and rejects a function whose parameter types equal those of one of them. */
Error ShaderLanguage::_find_overload_index(const StringName &in_name, const FunctionNode *in_node, int &out_index) {
	out_index = 0;
	for (const ShaderNode::Function &other : shader->vfunctions) {
		if (!other.callable || other.rname != in_name) {
			continue;
		}
		out_index++;

		if (other.function->arguments.size() == in_node->arguments.size() && _has_same_parameter_types(other.function->arguments, in_node->arguments)) {
			_set_redefinition_error(String(in_name));
			return ERR_PARSE_ERROR;
		}
	}
	return OK;
}

/* Two parameter lists match when each position has the same type, array size and, for structs, struct name. */
bool ShaderLanguage::_has_same_parameter_types(const Vector<FunctionNode::Argument> &in_first, const Vector<FunctionNode::Argument> &in_second) const {
	for (int i = 0; i < in_first.size(); i++) {
		const FunctionNode::Argument &a = in_second[i];
		const FunctionNode::Argument &b = in_first[i];
		if (a.type != b.type || a.array_size != b.array_size) {
			return false;
		}
		if (a.type == TYPE_STRUCT && a.struct_name != b.struct_name) {
			return false;
		}
	}
	return true;
}

/* Stage functions such as fragment() take no arguments and return void. */
Error ShaderLanguage::_check_stage_function_form(const StringName &in_name, const FunctionNode *in_node) {
	if (in_node->arguments.size() > 0) {
		_set_error(vformat(RTR("Function '%s' expects no arguments."), String(in_name)));
		return ERR_PARSE_ERROR;
	}
	if (in_node->return_type != TYPE_VOID) {
		_set_error(vformat(RTR("Function '%s' must be of '%s' return type."), String(in_name), "void"));
		return ERR_PARSE_ERROR;
	}
	return OK;
}

Error ShaderLanguage::_parse_function_body(const FunctionInfo &in_builtins, FunctionNode *io_node) {
	if (_get_token().type != TK_CURLY_BRACKET_OPEN) {
		_set_error(RTR("Expected a '{' to begin function."));
		return ERR_PARSE_ERROR;
	}

	current_function = io_node->name;
#ifdef DEBUG_ENABLED
	keyword_completion_context = CF_BLOCK;
#endif // DEBUG_ENABLED
	RETURN_IF_ERROR(_parse_block(io_node->body, in_builtins));
#ifdef DEBUG_ENABLED
	keyword_completion_context = CF_GLOBAL_SPACE;
#endif // DEBUG_ENABLED

	if (io_node->return_type != DataType::TYPE_VOID && _find_last_flow_op_in_block(io_node->body, FlowOperation::FLOW_OP_RETURN) != OK) {
		_set_error(vformat(RTR("Expected at least one '%s' statement in a non-void function."), "return"));
		return ERR_PARSE_ERROR;
	}
	current_function = StringName();
	return OK;
}

#ifdef DEBUG_ENABLED
/* Completion in a parameter list offers `const`, the qualifiers, precisions and types, minus what the next token already is. */
void ShaderLanguage::_begin_parameter_completion() {
	keyword_completion_context = CF_CONST_KEYWORD | CF_FUNC_DECL_PARAM_SPEC | CF_PRECISION_MODIFIER | CF_FUNC_DECL_PARAM_TYPE;
	Token next;
	if (!_lookup_next(next)) {
		return;
	}
	if (next.type == TK_CONST) {
		keyword_completion_context = CF_UNSPECIFIED;
	} else if (is_token_arg_qual(next.type)) {
		keyword_completion_context = CF_CONST_KEYWORD;
	} else if (is_token_precision(next.type)) {
		keyword_completion_context = (CF_CONST_KEYWORD | CF_FUNC_DECL_PARAM_SPEC | CF_FUNC_DECL_PARAM_TYPE);
	} else if (is_token_datatype(next.type)) {
		keyword_completion_context = (CF_CONST_KEYWORD | CF_FUNC_DECL_PARAM_SPEC | CF_PRECISION_MODIFIER);
	}
}

void ShaderLanguage::_narrow_parameter_completion_after_const() {
	if (keyword_completion_context & CF_CONST_KEYWORD) {
		keyword_completion_context ^= CF_CONST_KEYWORD;
	}
	Token next;
	if (!_lookup_next(next)) {
		return;
	}
	if (is_token_arg_qual(next.type)) {
		keyword_completion_context = CF_UNSPECIFIED;
	} else if (is_token_precision(next.type)) {
		keyword_completion_context = (CF_FUNC_DECL_PARAM_SPEC | CF_FUNC_DECL_PARAM_TYPE);
	} else if (is_token_datatype(next.type)) {
		keyword_completion_context = (CF_FUNC_DECL_PARAM_SPEC | CF_PRECISION_MODIFIER);
	}
}

void ShaderLanguage::_narrow_parameter_completion_after_qualifier() {
	if (keyword_completion_context & CF_CONST_KEYWORD) {
		keyword_completion_context ^= CF_CONST_KEYWORD;
	}
	if (keyword_completion_context & CF_FUNC_DECL_PARAM_SPEC) {
		keyword_completion_context ^= CF_FUNC_DECL_PARAM_SPEC;
	}
	Token next;
	if (!_lookup_next(next)) {
		return;
	}
	if (is_token_precision(next.type)) {
		keyword_completion_context = CF_FUNC_DECL_PARAM_TYPE;
	} else if (is_token_datatype(next.type)) {
		keyword_completion_context = CF_PRECISION_MODIFIER;
	}
}

void ShaderLanguage::_narrow_parameter_completion_after_precision() {
	if (keyword_completion_context & CF_CONST_KEYWORD) {
		keyword_completion_context ^= CF_CONST_KEYWORD;
	}
	if (keyword_completion_context & CF_FUNC_DECL_PARAM_SPEC) {
		keyword_completion_context ^= CF_FUNC_DECL_PARAM_SPEC;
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
