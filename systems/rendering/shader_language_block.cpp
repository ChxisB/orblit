/**************************************************************************/
/*  shader_language_block.cpp                                             */

#include "systems/rendering/shader_completion_context.h"
#include "systems/rendering/shader_language.h"

/* Statements inside a function body: control flow, declarations and plain expressions. */

namespace shader_block {

using SL = ShaderLanguage;

/* The body of a case or default label. The next label and the closing brace belong to the switch around it. */
static bool is_switch_label(const SL::BlockNode *in_block) {
	return in_block && (in_block->block_type == SL::BlockNode::BLOCK_TYPE_CASE || in_block->block_type == SL::BlockNode::BLOCK_TYPE_DEFAULT);
}

static bool starts_declaration(const SL::Token &in_token, bool in_is_struct) {
	return in_token.type == SL::TK_CONST || SL::is_token_precision(in_token.type) || SL::is_token_nonvoid_datatype(in_token.type) || in_is_struct;
}

static String return_type_text(const SL::FunctionNode &in_function) {
	const String struct_name = String(in_function.return_struct_name);
	String text = struct_name.is_empty() ? SL::get_datatype_name(in_function.return_type) : struct_name;
	if (in_function.return_array_size > 0) {
		text += "[" + itos(in_function.return_array_size) + "]";
	}
	return text;
}

} // namespace shader_block

Error ShaderLanguage::_expect_token(TokenType in_type, const String &in_what) {
	if (_get_token().type != in_type) {
		_set_expected_error(in_what);
		return ERR_PARSE_ERROR;
	}
	return OK;
}

Error ShaderLanguage::_expect_token_after(TokenType in_type, const String &in_what, const String &in_after) {
	if (_get_token().type != in_type) {
		_set_expected_after_error(in_what, in_after);
		return ERR_PARSE_ERROR;
	}
	return OK;
}

/* A comma inside a for clause promises one more expression, so the clause cannot close right after it. */
Error ShaderLanguage::_require_expression_after_comma(TokenType in_closing_type) {
	const Token next = _peek();
	if (next.type == in_closing_type) {
		_set_error(vformat(RTR("Expected expression, found: '%s'."), get_token_text(next)));
		return ERR_PARSE_ERROR;
	}
	return OK;
}

Error ShaderLanguage::_parse_block(BlockNode *in_block_arg, const FunctionInfo &in_function_info, bool in_just_one, bool in_can_break, bool in_can_continue) {
	const BlockScope scope = { in_block_arg, in_function_info, in_can_break, in_can_continue };
	const bool inside_switch = in_block_arg && in_block_arg->block_type == BlockNode::BLOCK_TYPE_SWITCH;

	while (true) {
		const TkPos pos = _get_tkpos();
		const Token tk = _get_token();

		if (inside_switch && tk.type != TK_CF_CASE && tk.type != TK_CF_DEFAULT && tk.type != TK_CURLY_BRACKET_CLOSE) {
			_set_error(vformat(RTR("A switch may only contain '%s' and '%s' blocks."), "case", "default"));
			return ERR_PARSE_ERROR;
		}

		if (tk.type == TK_CURLY_BRACKET_CLOSE) {
			if (in_just_one) {
				_set_expected_error("}");
				return ERR_PARSE_ERROR;
			}
			if (shader_block::is_switch_label(in_block_arg)) {
				_set_tkpos(pos);
			}
			return OK;
		}

		StatementState state;
		RETURN_IF_ERROR(_parse_statement(scope, pos, tk, state));
		if (state.block_done) {
			return OK;
		}
		if (state.same_clause) {
			continue;
		}
		RETURN_IF_ERROR(_check_for_clause(in_block_arg, state));
		if (in_just_one) {
			break;
		}
	}

	return OK;
}

Error ShaderLanguage::_parse_statement(const BlockScope &in_scope, const TkPos &in_pos, const Token &in_token, StatementState &io_state) {
	const bool is_struct = shader->structs.has(in_token.text) && !(in_scope.block && _find_identifier(in_scope.block, false, in_scope.function_info, in_token.text));
	if (shader_block::starts_declaration(in_token, is_struct)) {
		io_state.is_var_init = true;
		return _parse_declaration(in_scope, in_token, is_struct);
	}

	switch (in_token.type) {
		case TK_CURLY_BRACKET_OPEN:
			return _parse_nested_block(in_scope);
		case TK_CF_IF:
			return _parse_if(in_scope);
		case TK_CF_SWITCH:
			return _parse_switch(in_scope);
		case TK_CF_CASE:
			return _parse_case(in_scope, in_pos, io_state);
		case TK_CF_DEFAULT:
			return _parse_default(in_scope, in_pos, io_state);
		case TK_CF_DO:
		case TK_CF_WHILE:
			return _parse_while(in_scope, in_token.type == TK_CF_DO);
		case TK_CF_FOR:
			return _parse_for(in_scope);
		case TK_CF_RETURN:
			return _parse_return(in_scope);
		case TK_CF_DISCARD:
			return _parse_discard(in_scope);
		case TK_CF_BREAK:
			return _parse_break(in_scope);
		case TK_CF_CONTINUE:
			return _parse_continue(in_scope);
		default:
			return _parse_expression_statement(in_scope, in_pos, io_state);
	}
}

/* The first clause of a for loop must declare, and the middle one must be boolean. */
Error ShaderLanguage::_check_for_clause(const BlockNode *in_block, const StatementState &in_state) {
	if (!in_block) {
		return OK;
	}
	if (in_block->block_type == BlockNode::BLOCK_TYPE_FOR_INIT && !in_state.is_var_init) {
		_set_error(RTR("The left expression is expected to be a variable declaration."));
		return ERR_PARSE_ERROR;
	}
	if (in_block->block_type == BlockNode::BLOCK_TYPE_FOR_CONDITION && !in_state.is_condition) {
		_set_error(RTR("The middle expression is expected to have a boolean data type."));
		return ERR_PARSE_ERROR;
	}
	return OK;
}

Error ShaderLanguage::_parse_nested_block(const BlockScope &in_scope) {
	BlockNode *block = alloc_node<BlockNode>();
	block->parent_block = in_scope.block;
	if (_parse_block(block, in_scope.function_info, false, in_scope.can_break, in_scope.can_continue) != OK) {
		return ERR_PARSE_ERROR;
	}
	in_scope.block->statements.push_back(block);
	return OK;
}

/* Anything that is not a keyword statement is an expression, such as `a = b;` or a call. */
Error ShaderLanguage::_parse_expression_statement(const BlockScope &in_scope, const TkPos &in_pos, StatementState &io_state) {
	_set_tkpos(in_pos);
	Node *expression = _parse_and_reduce_expression(in_scope.block, in_scope.function_info);
	if (!expression) {
		return ERR_PARSE_ERROR;
	}
	io_state.is_condition = expression->get_datatype() == TYPE_BOOL;

	if (expression->type == Node::NODE_TYPE_OPERATOR && static_cast<OperatorNode *>(expression)->op == OP_EMPTY) {
		io_state.is_var_init = true;
		io_state.is_condition = true;
	}

	in_scope.block->statements.push_back(expression);
	const Token tk = _get_token();

	switch (in_scope.block->block_type) {
		case BlockNode::BLOCK_TYPE_FOR_CONDITION:
			return _end_for_condition_clause(tk, io_state);
		case BlockNode::BLOCK_TYPE_FOR_EXPRESSION:
			return _end_for_expression_clause(tk, io_state);
		default:
			if (tk.type != TK_SEMICOLON) {
				_set_expected_error(";");
				return ERR_PARSE_ERROR;
			}
			return OK;
	}
}

/* The middle clause of a for loop is `cond;` or `cond, cond;`. */
Error ShaderLanguage::_end_for_condition_clause(const Token &in_token, StatementState &io_state) {
	if (in_token.type == TK_COMMA) {
		if (!io_state.is_condition) {
			_set_error(RTR("The middle expression is expected to have a boolean data type."));
			return ERR_PARSE_ERROR;
		}
		RETURN_IF_ERROR(_require_expression_after_comma(TK_SEMICOLON));
		io_state.same_clause = true;
		return OK;
	}
	if (in_token.type != TK_SEMICOLON) {
		_set_expected_error(",", ";");
		return ERR_PARSE_ERROR;
	}
	return OK;
}

/* The last clause of a for loop is `expr)` or `expr, expr)`. */
Error ShaderLanguage::_end_for_expression_clause(const Token &in_token, StatementState &io_state) {
	if (in_token.type == TK_COMMA) {
		RETURN_IF_ERROR(_require_expression_after_comma(TK_PARENTHESIS_CLOSE));
		io_state.same_clause = true;
		return OK;
	}
	if (in_token.type != TK_PARENTHESIS_CLOSE) {
		_set_expected_error(",", ")");
		return ERR_PARSE_ERROR;
	}
	return OK;
}

Error ShaderLanguage::_parse_if(const BlockScope &in_scope) {
	RETURN_IF_ERROR(_expect_token_after(TK_PARENTHESIS_OPEN, "(", "if"));

	ControlFlowNode *flow = alloc_node<ControlFlowNode>();
	flow->flow_op = FLOW_OP_IF;
#ifdef DEBUG_ENABLED
	keyword_completion_context = CF_IF_DECL;
#endif // DEBUG_ENABLED
	Node *condition = _parse_and_reduce_expression(in_scope.block, in_scope.function_info);
	if (!condition) {
		return ERR_PARSE_ERROR;
	}
#ifdef DEBUG_ENABLED
	keyword_completion_context = CF_BLOCK;
#endif // DEBUG_ENABLED

	if (condition->get_datatype() != TYPE_BOOL) {
		_set_error(RTR("Expected a boolean expression."));
		return ERR_PARSE_ERROR;
	}
	RETURN_IF_ERROR(_expect_token(TK_PARENTHESIS_CLOSE, ")"));

	BlockNode *then_block = alloc_node<BlockNode>();
	then_block->parent_block = in_scope.block;
	flow->expressions.push_back(condition);
	flow->blocks.push_back(then_block);
	in_scope.block->statements.push_back(flow);
	RETURN_IF_ERROR(_parse_block(then_block, in_scope.function_info, true, in_scope.can_break, in_scope.can_continue));

	const TkPos after_then = _get_tkpos();
	if (_get_token().type != TK_CF_ELSE) {
		_set_tkpos(after_then);
		return OK;
	}
	BlockNode *else_block = alloc_node<BlockNode>();
	else_block->parent_block = in_scope.block;
	flow->blocks.push_back(else_block);
	return _parse_block(else_block, in_scope.function_info, true, in_scope.can_break, in_scope.can_continue);
}

/* Reads `while (cond) body` and `do body while (cond);`. The do form has already seen `do`. */
Error ShaderLanguage::_parse_while(const BlockScope &in_scope, bool in_is_do) {
	BlockNode *do_body = nullptr;
	if (in_is_do) {
		do_body = alloc_node<BlockNode>();
		do_body->parent_block = in_scope.block;
		RETURN_IF_ERROR(_parse_block(do_body, in_scope.function_info, true, true, true));
		RETURN_IF_ERROR(_expect_token_after(TK_CF_WHILE, "while", "do"));
	}
	RETURN_IF_ERROR(_expect_token_after(TK_PARENTHESIS_OPEN, "(", "while"));

	ControlFlowNode *flow = alloc_node<ControlFlowNode>();
	flow->flow_op = in_is_do ? FLOW_OP_DO : FLOW_OP_WHILE;
	Node *condition = _parse_and_reduce_expression(in_scope.block, in_scope.function_info);
	if (!condition) {
		return ERR_PARSE_ERROR;
	}
	RETURN_IF_ERROR(_expect_token(TK_PARENTHESIS_CLOSE, ")"));
	flow->expressions.push_back(condition);

	if (in_is_do) {
		flow->blocks.push_back(do_body);
		in_scope.block->statements.push_back(flow);
		return _expect_token(TK_SEMICOLON, ";");
	}

	BlockNode *body = alloc_node<BlockNode>();
	body->parent_block = in_scope.block;
	flow->blocks.push_back(body);
	in_scope.block->statements.push_back(flow);
	return _parse_block(body, in_scope.function_info, true, true, true);
}

/* A for loop keeps its init, condition, expression and body as four blocks. The init block is the parent of the other three. */
ShaderLanguage::BlockNode *ShaderLanguage::_new_for_clause(int in_block_type, BlockNode *in_parent) {
	BlockNode *clause = alloc_node<BlockNode>();
	clause->block_type = in_block_type;
	clause->parent_block = in_parent;
	clause->single_statement = true;
	return clause;
}

Error ShaderLanguage::_parse_for(const BlockScope &in_scope) {
	RETURN_IF_ERROR(_expect_token_after(TK_PARENTHESIS_OPEN, "(", "for"));

	ControlFlowNode *flow = alloc_node<ControlFlowNode>();
	flow->flow_op = FLOW_OP_FOR;

	BlockNode *init_clause = _new_for_clause(BlockNode::BLOCK_TYPE_FOR_INIT, in_scope.block);
	flow->blocks.push_back(init_clause);
#ifdef DEBUG_ENABLED
	keyword_completion_context = CF_DATATYPE;
#endif // DEBUG_ENABLED
	RETURN_IF_ERROR(_parse_block(init_clause, in_scope.function_info, true, false, false));
#ifdef DEBUG_ENABLED
	keyword_completion_context = CF_UNSPECIFIED;
#endif // DEBUG_ENABLED

	BlockNode *condition_clause = _new_for_clause(BlockNode::BLOCK_TYPE_FOR_CONDITION, init_clause);
	condition_clause->use_comma_between_statements = true;
	flow->blocks.push_back(condition_clause);
	RETURN_IF_ERROR(_parse_block(condition_clause, in_scope.function_info, true, false, false));

	BlockNode *expression_clause = _new_for_clause(BlockNode::BLOCK_TYPE_FOR_EXPRESSION, init_clause);
	expression_clause->use_comma_between_statements = true;
	flow->blocks.push_back(expression_clause);
	RETURN_IF_ERROR(_parse_block(expression_clause, in_scope.function_info, true, false, false));

	BlockNode *body = alloc_node<BlockNode>();
	body->parent_block = init_clause;
	flow->blocks.push_back(body);
	in_scope.block->statements.push_back(flow);
#ifdef DEBUG_ENABLED
	keyword_completion_context = CF_BLOCK;
#endif // DEBUG_ENABLED
	return _parse_block(body, in_scope.function_info, true, true, true);
}

Error ShaderLanguage::_parse_return(const BlockScope &in_scope) {
	const FunctionNode *function = _get_enclosing_function(in_scope.block);
	if (!function) {
		_set_parsing_error();
		return ERR_BUG;
	}
	if (in_scope.function_info.main_function) {
		_set_error(vformat(RTR("Using '%s' in the '%s' processor function is incorrect."), "return", function->name));
		return ERR_PARSE_ERROR;
	}

	ControlFlowNode *flow = alloc_node<ControlFlowNode>();
	flow->flow_op = FLOW_OP_RETURN;

	const TkPos pos = _get_tkpos();
	if (_get_token().type == TK_SEMICOLON) {
		if (function->return_type != TYPE_VOID) {
			_set_error(vformat(RTR("Expected '%s' with an expression of type '%s'."), "return", shader_block::return_type_text(*function)));
			return ERR_PARSE_ERROR;
		}
	} else {
		if (function->return_type == TYPE_VOID) {
			_set_error(vformat(RTR("'%s' function cannot return a value."), "void"));
			return ERR_PARSE_ERROR;
		}
		_set_tkpos(pos);
		RETURN_IF_ERROR(_parse_return_value(in_scope, *function, flow));
	}

	in_scope.block->statements.push_back(flow);
	return OK;
}

/* Reads the expression of `return expr;` and checks it against the declared return type. */
Error ShaderLanguage::_parse_return_value(const BlockScope &in_scope, const FunctionNode &in_function, ControlFlowNode *in_flow) {
#ifdef DEBUG_ENABLED
	if (in_function.return_type == DataType::TYPE_BOOL) {
		keyword_completion_context = CF_BOOLEAN;
	}
#endif // DEBUG_ENABLED

	Node *value = _parse_and_reduce_expression(in_scope.block, in_scope.function_info);
	if (!value) {
		return ERR_PARSE_ERROR;
	}

	if (in_function.return_type != value->get_datatype() || in_function.return_array_size != value->get_array_size() || String(in_function.return_struct_name) != value->get_datatype_name()) {
		_set_error(vformat(RTR("Expected return with an expression of type '%s'."), shader_block::return_type_text(in_function)));
		return ERR_PARSE_ERROR;
	}
	RETURN_IF_ERROR(_expect_token_after(TK_SEMICOLON, ";", "return"));

#ifdef DEBUG_ENABLED
	if (in_function.return_type == DataType::TYPE_BOOL) {
		keyword_completion_context = CF_BLOCK;
	}
#endif // DEBUG_ENABLED

	in_flow->expressions.push_back(value);
	return OK;
}

Error ShaderLanguage::_parse_discard(const BlockScope &in_scope) {
	if (!is_discard_supported) {
		_set_error(vformat(RTR("Use of '%s' is not supported for the '%s' shader type."), "discard", shader_type_identifier));
		return ERR_PARSE_ERROR;
	}

	const FunctionNode *function = _get_enclosing_function(in_scope.block);
	if (!function) {
		_set_parsing_error();
		return ERR_BUG;
	}
	if (!function->can_discard) {
		_set_error(vformat(RTR("'%s' cannot be used within the '%s' processor function."), "discard", function->name));
		return ERR_PARSE_ERROR;
	}

	ControlFlowNode *flow = alloc_node<ControlFlowNode>();
	flow->flow_op = FLOW_OP_DISCARD;

	const TkPos pos = _get_tkpos();
	const Token tk = _get_token();
	_record_restricted_item(function->name, "discard", CallInfo::Item::ITEM_TYPE_BUILTIN, pos);
	if (tk.type != TK_SEMICOLON) {
		_set_expected_after_error(";", "discard");
		return ERR_PARSE_ERROR;
	}

	in_scope.block->statements.push_back(flow);
	return OK;
}

Error ShaderLanguage::_parse_break(const BlockScope &in_scope) {
	if (!in_scope.can_break) {
		_set_error(vformat(RTR("'%s' is not allowed outside of a loop or '%s' statement."), "break", "switch"));
		return ERR_PARSE_ERROR;
	}

	ControlFlowNode *flow = alloc_node<ControlFlowNode>();
	flow->flow_op = FLOW_OP_BREAK;
	RETURN_IF_ERROR(_expect_token_after(TK_SEMICOLON, ";", "break"));

	in_scope.block->statements.push_back(flow);
	return OK;
}

Error ShaderLanguage::_parse_continue(const BlockScope &in_scope) {
	if (!in_scope.can_continue) {
		_set_error(vformat(RTR("'%s' is not allowed outside of a loop."), "continue"));
		return ERR_PARSE_ERROR;
	}

	ControlFlowNode *flow = alloc_node<ControlFlowNode>();
	flow->flow_op = FLOW_OP_CONTINUE;
	RETURN_IF_ERROR(_expect_token_after(TK_SEMICOLON, ";", "continue"));

	in_scope.block->statements.push_back(flow);
	return OK;
}

Error ShaderLanguage::_parse_switch(const BlockScope &in_scope) {
	RETURN_IF_ERROR(_expect_token_after(TK_PARENTHESIS_OPEN, "(", "switch"));

	ControlFlowNode *flow = alloc_node<ControlFlowNode>();
	flow->flow_op = FLOW_OP_SWITCH;
	Node *selector = _parse_and_reduce_expression(in_scope.block, in_scope.function_info);
	if (!selector) {
		return ERR_PARSE_ERROR;
	}
	const DataType selector_type = selector->get_datatype();
	if (selector_type != TYPE_INT && selector_type != TYPE_UINT) {
		_set_error(RTR("Expected an integer or unsigned integer expression."));
		return ERR_PARSE_ERROR;
	}
	RETURN_IF_ERROR(_expect_token(TK_PARENTHESIS_CLOSE, ")"));
	RETURN_IF_ERROR(_expect_token_after(TK_CURLY_BRACKET_OPEN, "{", "switch"));

	BlockNode *switch_block = alloc_node<BlockNode>();
	switch_block->block_type = BlockNode::BLOCK_TYPE_SWITCH;
	switch_block->parent_block = in_scope.block;
	switch_block->expected_type = selector_type;
	flow->expressions.push_back(selector);
	flow->blocks.push_back(switch_block);
	in_scope.block->statements.push_back(flow);

	return _parse_switch_cases(in_scope, switch_block);
}

/* Reads every `case` and `default` label up to the closing brace of the switch. */
Error ShaderLanguage::_parse_switch_cases(const BlockScope &in_scope, BlockNode *in_switch_block) {
	TkPos pos = _get_tkpos();
	Token tk = _get_token();
	if (tk.type != TK_CF_CASE && tk.type != TK_CF_DEFAULT) {
		_set_expected_error("case", "default");
		return ERR_PARSE_ERROR;
	}
	bool has_default = tk.type == TK_CF_DEFAULT;
	_set_tkpos(pos);

	while (true) {
		if (_parse_block(in_switch_block, in_scope.function_info, true, true, false) != OK) {
			return ERR_PARSE_ERROR;
		}
		pos = _get_tkpos();
		tk = _get_token();
		if (tk.type == TK_CF_DEFAULT) {
			if (has_default) {
				_set_error(RTR("Default case must be defined only once."));
				return ERR_PARSE_ERROR;
			}
			has_default = true;
		} else if (tk.type != TK_CF_CASE) {
			return OK;
		}
		_set_tkpos(pos);
	}
}

/* A label inside a case or default block belongs to the switch around it, so the block ends and hands the token back. */
Error ShaderLanguage::_begin_switch_label(const BlockScope &in_scope, const TkPos &in_pos, const char *in_keyword, StatementState &io_state) {
	if (shader_block::is_switch_label(in_scope.block)) {
		_set_tkpos(in_pos);
		io_state.block_done = true;
		return OK;
	}
	if (!in_scope.block || in_scope.block->block_type != BlockNode::BLOCK_TYPE_SWITCH) {
		_set_error(vformat(RTR("'%s' must be placed within a '%s' block."), in_keyword, "switch"));
		return ERR_PARSE_ERROR;
	}
	return OK;
}

Error ShaderLanguage::_parse_case(const BlockScope &in_scope, const TkPos &in_pos, StatementState &io_state) {
	RETURN_IF_ERROR(_begin_switch_label(in_scope, in_pos, "case", io_state));
	if (io_state.block_done) {
		return OK;
	}

	Node *label = nullptr;
	RETURN_IF_ERROR(_parse_case_label(in_scope, label));
	RETURN_IF_ERROR(_expect_token(TK_COLON, ":"));

	ControlFlowNode *flow = alloc_node<ControlFlowNode>();
	flow->flow_op = FLOW_OP_CASE;
	BlockNode *case_block = alloc_node<BlockNode>();
	case_block->block_type = BlockNode::BLOCK_TYPE_CASE;
	case_block->parent_block = in_scope.block;
	flow->expressions.push_back(label);
	flow->blocks.push_back(case_block);
	in_scope.block->statements.push_back(flow);

	RETURN_IF_ERROR(_parse_block(case_block, in_scope.function_info, false, true, false));
	io_state.block_done = true;
	return OK;
}

Error ShaderLanguage::_parse_default(const BlockScope &in_scope, const TkPos &in_pos, StatementState &io_state) {
	RETURN_IF_ERROR(_begin_switch_label(in_scope, in_pos, "default", io_state));
	if (io_state.block_done) {
		return OK;
	}
	RETURN_IF_ERROR(_expect_token(TK_COLON, ":"));

	ControlFlowNode *flow = alloc_node<ControlFlowNode>();
	flow->flow_op = FLOW_OP_DEFAULT;
	BlockNode *default_block = alloc_node<BlockNode>();
	default_block->block_type = BlockNode::BLOCK_TYPE_DEFAULT;
	default_block->parent_block = in_scope.block;
	flow->blocks.push_back(default_block);
	in_scope.block->statements.push_back(flow);

	RETURN_IF_ERROR(_parse_block(default_block, in_scope.function_info, false, true, false));
	io_state.block_done = true;
	return OK;
}

/* A case label is an integer literal or the name of a constant of the switch type. A minus sign applies to literals only. */
Error ShaderLanguage::_parse_case_label(const BlockScope &in_scope, Node *&out_label) {
	Token tk = _get_token();
	int sign = 1;
	if (tk.type == TK_OP_SUB) {
		sign = -1;
		tk = _get_token();
	}
	if (tk.is_integer_constant()) {
		return _parse_case_label_literal(in_scope, tk, sign, out_label);
	}
	return _parse_case_label_constant_name(in_scope, tk, out_label);
}

Error ShaderLanguage::_parse_case_label_literal(const BlockScope &in_scope, const Token &in_token, int in_sign, Node *&out_label) {
	ConstantNode *constant = alloc_node<ConstantNode>();
	Scalar value;
	if (in_scope.block->expected_type == TYPE_UINT) {
		if (in_token.type != TK_UINT_CONSTANT) {
			_set_error(RTR("Expected an unsigned integer constant."));
			return ERR_PARSE_ERROR;
		}
		value.uint = (uint32_t)in_token.constant;
		constant->datatype = TYPE_UINT;
	} else {
		if (in_token.type != TK_INT_CONSTANT) {
			_set_error(RTR("Expected an integer constant."));
			return ERR_PARSE_ERROR;
		}
		value.sint = (int32_t)in_token.constant * in_sign;
		constant->datatype = TYPE_INT;
	}
	RETURN_IF_ERROR(_claim_case_label(in_scope.block, constant->datatype, value));
	constant->values.push_back(value);
	out_label = constant;
	return OK;
}

Error ShaderLanguage::_parse_case_label_constant_name(const BlockScope &in_scope, const Token &in_token, Node *&out_label) {
	bool usable = false;
	if (in_token.type == TK_IDENTIFIER) {
		DataType found_type;
		bool is_const;
		if (!_find_identifier(in_scope.block, false, in_scope.function_info, in_token.text, &found_type, nullptr, &is_const)) {
			_set_error(vformat(RTR("Undefined identifier '%s' in a case label."), String(in_token.text)));
			return ERR_PARSE_ERROR;
		}
		usable = is_const && found_type == in_scope.block->expected_type;
	}
	if (!usable) {
		_set_error(in_scope.block->expected_type == TYPE_UINT ? RTR("Expected an unsigned integer constant.") : RTR("Expected an integer constant."));
		return ERR_PARSE_ERROR;
	}

	VariableNode *variable = alloc_node<VariableNode>();
	variable->name = in_token.text;
	Vector<Scalar> values;
	DataType value_type;
	_find_identifier(in_scope.block, false, in_scope.function_info, variable->name, &value_type, nullptr, nullptr, nullptr, nullptr, &values);
	RETURN_IF_ERROR(_claim_case_label(in_scope.block, value_type, values[0]));
	out_label = variable;
	return OK;
}

/* Records a case value in the switch block and rejects a value used before. */
Error ShaderLanguage::_claim_case_label(BlockNode *in_switch_block, DataType in_type, Scalar in_value) {
	const bool is_signed = in_type == TYPE_INT;
	const int key = is_signed ? in_value.sint : static_cast<int>(in_value.uint);
	if (in_switch_block->constants.has(key)) {
		const int64_t shown = is_signed ? int64_t(in_value.sint) : int64_t(in_value.uint);
		_set_error(vformat(RTR("Duplicated case label: %d."), shown));
		return ERR_PARSE_ERROR;
	}
	in_switch_block->constants.insert(key);
	return OK;
}

/* Reads a declaration after its first token: `const highp vec3 a = ..., b[2];`. */
Error ShaderLanguage::_parse_declaration(const BlockScope &in_scope, const Token &in_token, bool in_is_struct) {
	DeclarationRun run;
	RETURN_IF_ERROR(_parse_declaration_type(in_token, in_is_struct, run.type));

	run.node = alloc_node<VariableDeclarationNode>();
	run.node->precision = run.type.precision;
	run.node->datatype = run.type.type;
	if (run.type.is_struct) {
		run.node->struct_name = run.type.struct_name;
	}
	run.node->is_const = run.type.is_const;

	bool more_names = false;
	do {
		RETURN_IF_ERROR(_parse_declarator(in_scope, run, more_names));
	} while (more_names);

#ifdef DEBUG_ENABLED
	keyword_completion_context = CF_BLOCK;
#endif // DEBUG_ENABLED
	in_scope.block->statements.push_back(static_cast<Node *>(run.node));
	return OK;
}

Error ShaderLanguage::_parse_declaration_type(const Token &in_token, bool in_is_struct, DeclarationType &out_type) {
	out_type = DeclarationType();
	out_type.is_struct = in_is_struct;
	if (in_is_struct) {
		out_type.struct_name = in_token.text;
#ifdef DEBUG_ENABLED
		_mark_struct_used(out_type.struct_name);
#endif // DEBUG_ENABLED
	}
#ifdef DEBUG_ENABLED
	_begin_declaration_completion(in_token, in_is_struct);
#endif // DEBUG_ENABLED

	Token tk = in_token;
	_read_declaration_qualifiers(tk, out_type);
	return _resolve_declaration_type(tk, out_type);
}

/* Reads an optional `const` and an optional precision, and leaves the token that names the type in the first argument. */
void ShaderLanguage::_read_declaration_qualifiers(Token &io_token, DeclarationType &io_type) {
	if (io_token.type == TK_CONST) {
		io_type.is_const = true;
		io_token = _get_token();
		if (!io_type.is_struct) {
			io_type.is_struct = shader->structs.has(io_token.text);
			io_type.struct_name = io_token.text;
		}
	}

	if (is_token_precision(io_token.type)) {
		io_type.precision = get_token_precision(io_token.type);
		io_token = _get_token();
		if (!io_type.is_struct) {
			io_type.is_struct = shader->structs.has(io_token.text);
		}
#ifdef DEBUG_ENABLED
		keyword_completion_context &= ~static_cast<uint32_t>(CF_PRECISION_MODIFIER);
#endif // DEBUG_ENABLED
	}

#ifdef DEBUG_ENABLED
	if (io_type.is_const) {
		_narrow_declaration_completion();
	}
#endif // DEBUG_ENABLED
}

Error ShaderLanguage::_resolve_declaration_type(const Token &in_token, DeclarationType &io_type) {
	if (io_type.precision != PRECISION_DEFAULT && !is_token_nonvoid_datatype(in_token.type)) {
		_set_error(RTR("Expected variable type after precision modifier."));
		return ERR_PARSE_ERROR;
	}
	if (!io_type.is_struct && !is_token_variable_datatype(in_token.type)) {
		_set_error(RTR("Invalid variable type (samplers are not allowed)."));
		return ERR_PARSE_ERROR;
	}

	io_type.type = io_type.is_struct ? TYPE_STRUCT : get_token_datatype(in_token.type);
	if (io_type.precision != PRECISION_DEFAULT && _validate_precision(io_type.type, io_type.precision) != OK) {
		return ERR_PARSE_ERROR;
	}
#ifdef DEBUG_ENABLED
	keyword_completion_context = CF_UNSPECIFIED;
#endif // DEBUG_ENABLED
	return OK;
}

/* Reads one name of a declaration with its array size and value. Ends on the `,` or `;` that follows. */
Error ShaderLanguage::_parse_declarator(const BlockScope &in_scope, DeclarationRun &io_run, bool &out_more_names) {
	Declarator declarator;
	declarator.tk = _get_token();
	RETURN_IF_ERROR(_parse_declarator_name(in_scope, io_run, declarator));
	_begin_local_variable(in_scope, io_run, declarator);

	declarator.tk = _get_token();
	RETURN_IF_ERROR(_parse_declarator_array_size(in_scope, io_run, declarator));
	RETURN_IF_ERROR(_parse_declarator_initializer(in_scope, io_run, declarator));

	io_run.node->declarations.push_back(declarator.decl);
	in_scope.block->variables[declarator.decl.name] = declarator.var;
	is_const_decl = false;
	if (!io_run.fixed_array_size) {
		io_run.array_size = 0;
	}

	out_more_names = declarator.tk.type == TK_COMMA;
	if (!out_more_names && declarator.tk.type != TK_SEMICOLON) {
		_set_expected_error(",", ";");
		return ERR_PARSE_ERROR;
	}
	return OK;
}

/* Reads the name. The first name may be preceded by an array size that applies to every name, as in `float[2] a, b;`. */
Error ShaderLanguage::_parse_declarator_name(const BlockScope &in_scope, DeclarationRun &io_run, Declarator &io_declarator) {
	Token &tk = io_declarator.tk;
	if (io_run.first_name) {
		io_run.first_name = false;

		if (tk.type != TK_IDENTIFIER && tk.type != TK_BRACKET_OPEN) {
			_set_error(RTR("Expected an identifier or '[' after type."));
			return ERR_PARSE_ERROR;
		}
		if (tk.type == TK_BRACKET_OPEN) {
			RETURN_IF_ERROR(_parse_array_size(in_scope.block, in_scope.function_info, false, &io_declarator.decl.size_expression, &io_run.array_size, &io_declarator.unknown_size));
			io_declarator.decl.size = io_run.array_size;
			io_run.fixed_array_size = true;
			tk = _get_token();
		}
	}

	if (tk.type != TK_IDENTIFIER) {
		_set_error(RTR("Expected an identifier."));
		return ERR_PARSE_ERROR;
	}

	IdentifierType existing_kind;
	if (_find_identifier(in_scope.block, true, in_scope.function_info, tk.text, (DataType *)nullptr, &existing_kind) && existing_kind != IDENTIFIER_FUNCTION) {
		_set_redefinition_error(String(tk.text));
		return ERR_PARSE_ERROR;
	}
	io_declarator.decl.name = tk.text;
	return OK;
}

/* Starts the record of a local variable. The line is the line of the name just read. */
void ShaderLanguage::_begin_local_variable(const BlockScope &in_scope, const DeclarationRun &in_run, Declarator &io_declarator) {
#ifdef DEBUG_ENABLED
	_track_local_variable(in_scope.block, io_declarator.decl.name);
#endif // DEBUG_ENABLED
	is_const_decl = in_run.type.is_const;

	BlockNode::Variable &variable = io_declarator.var;
	variable.type = in_run.type.type;
	variable.precision = in_run.type.precision;
	variable.line = tk_line;
	variable.array_size = in_run.array_size;
	variable.is_const = in_run.type.is_const;
	variable.struct_name = in_run.type.struct_name;
}

/* Reads an array size written after the name, as in `float a[2];`. */
Error ShaderLanguage::_parse_declarator_array_size(const BlockScope &in_scope, DeclarationRun &io_run, Declarator &io_declarator) {
	if (io_declarator.tk.type == TK_BRACKET_OPEN) {
		RETURN_IF_ERROR(_parse_array_size(in_scope.block, in_scope.function_info, false, &io_declarator.decl.size_expression, &io_declarator.var.array_size, &io_declarator.unknown_size));
		io_declarator.decl.size = io_declarator.var.array_size;
		io_run.array_size = io_declarator.var.array_size;
		io_declarator.tk = _get_token();
	}
#ifdef DEBUG_ENABLED
	if (io_declarator.var.type == DataType::TYPE_BOOL) {
		keyword_completion_context = CF_BOOLEAN;
	}
#endif // DEBUG_ENABLED
	return OK;
}

Error ShaderLanguage::_parse_declarator_initializer(const BlockScope &in_scope, DeclarationRun &io_run, Declarator &io_declarator) {
	if (io_declarator.var.array_size > 0 || io_declarator.unknown_size) {
		RETURN_IF_ERROR(_parse_array_initializer(in_scope, io_run, io_declarator));
		io_run.array_size = io_declarator.var.array_size;
		return OK;
	}
	if (io_declarator.tk.type == TK_OP_ASSIGN) {
		return _parse_scalar_initializer(in_scope, io_run, io_declarator);
	}
	if (io_run.type.is_const) {
		_set_error(RTR("Expected initialization of constant."));
		return ERR_PARSE_ERROR;
	}
	return OK;
}

/* Reads `= value` for a name that is not an array. */
Error ShaderLanguage::_parse_scalar_initializer(const BlockScope &in_scope, const DeclarationRun &in_run, Declarator &io_declarator) {
	in_scope.block->use_op_eval = in_run.type.is_const;

	Node *value = _parse_and_reduce_expression(in_scope.block, in_scope.function_info);
	if (!value) {
		return ERR_PARSE_ERROR;
	}
	if (in_run.type.is_const && value->type == Node::NODE_TYPE_OPERATOR && static_cast<OperatorNode *>(value)->op == OP_CALL) {
		RETURN_IF_ERROR(_require_constant_call_arguments(static_cast<OperatorNode *>(value)));
	}
	if (in_run.type.is_const) {
		io_declarator.var.values = value->get_values();
	}

	const BlockNode::Variable &variable = io_declarator.var;
	if (!_compare_datatypes(variable.type, variable.struct_name, variable.array_size, value->get_datatype(), value->get_datatype_name(), value->get_array_size())) {
		return ERR_PARSE_ERROR;
	}

	io_declarator.decl.initializer.push_back(value);
	io_declarator.tk = _get_token();
	return OK;
}

/* A constant may be set from a call only when every argument is constant too. */
Error ShaderLanguage::_require_constant_call_arguments(const OperatorNode *in_call) {
	for (int i = 1; i < in_call->arguments.size(); i++) {
		if (!_check_node_constness(in_call->arguments[i])) {
			_set_error(vformat(RTR("Expected constant expression for argument %d of function call after '='."), i - 1));
			return ERR_PARSE_ERROR;
		}
	}
	return OK;
}

/* Reads the part of an array declaration after the name, or rejects its absence where a value is required. */
Error ShaderLanguage::_parse_array_initializer(const BlockScope &in_scope, const DeclarationRun &in_run, Declarator &io_declarator) {
	if (io_declarator.tk.type != TK_OP_ASSIGN) {
		if (io_declarator.unknown_size) {
			_set_error(RTR("Expected array initialization."));
			return ERR_PARSE_ERROR;
		}
		if (in_run.type.is_const) {
			_set_error(RTR("Expected initialization of constant."));
			return ERR_PARSE_ERROR;
		}
		return OK;
	}

	const TkPos after_assign = _get_tkpos();
	io_declarator.tk = _get_token();
	if (io_declarator.tk.type == TK_IDENTIFIER) {
		// A name starts an expression, such as a function call or another array.
		_set_tkpos(after_assign);
		return _parse_array_from_expression(in_scope, io_declarator);
	}
	return _parse_array_from_elements(in_scope, in_run, io_declarator);
}

Error ShaderLanguage::_parse_array_from_expression(const BlockScope &in_scope, Declarator &io_declarator) {
	Node *value = _parse_and_reduce_expression(in_scope.block, in_scope.function_info);
	if (!value) {
		_set_error(RTR("Expected array initializer."));
		return ERR_PARSE_ERROR;
	}

	if (io_declarator.unknown_size) {
		io_declarator.decl.size = value->get_array_size();
		io_declarator.var.array_size = value->get_array_size();
	}
	const BlockNode::Variable &variable = io_declarator.var;
	if (!_compare_datatypes(variable.type, variable.struct_name, variable.array_size, value->get_datatype(), value->get_datatype_name(), value->get_array_size())) {
		return ERR_PARSE_ERROR;
	}

	io_declarator.decl.single_expression = true;
	io_declarator.decl.initializer.push_back(value);
	io_declarator.tk = _get_token();
	return OK;
}

/* Reads `{ a, b }`, or `type[size](a, b)` when the size is known. */
Error ShaderLanguage::_parse_array_from_elements(const BlockScope &in_scope, const DeclarationRun &in_run, Declarator &io_declarator) {
	bool has_type_prefix = false;
	if (io_declarator.tk.type != TK_CURLY_BRACKET_OPEN) {
		if (io_declarator.unknown_size) {
			_set_expected_error("{");
			return ERR_PARSE_ERROR;
		}
		has_type_prefix = true;
		RETURN_IF_ERROR(_parse_array_type_prefix(in_scope, in_run, io_declarator));
	}

	const bool is_curly = io_declarator.tk.type == TK_CURLY_BRACKET_OPEN;
	if ((has_type_prefix && is_curly) || (!is_curly && io_declarator.tk.type != TK_PARENTHESIS_OPEN)) {
		_set_expected_error("(");
		return ERR_PARSE_ERROR;
	}

	RETURN_IF_ERROR(_parse_array_elements(in_scope, in_run, io_declarator, is_curly));
	io_declarator.tk = _get_token();
	return OK;
}

/* Reads the `highp float[3]` in front of the parenthesised elements and checks that it names the declared type. */
Error ShaderLanguage::_parse_array_type_prefix(const BlockScope &in_scope, const DeclarationRun &in_run, Declarator &io_declarator) {
	Token &tk = io_declarator.tk;
	ArrayTypeSpec written;

	if (is_token_precision(tk.type)) {
		written.precision = get_token_precision(tk.type);
		tk = _get_token();
		if (!is_token_nonvoid_datatype(tk.type)) {
			_set_error(RTR("Expected data type after precision modifier."));
			return ERR_PARSE_ERROR;
		}
	}

	if (shader->structs.has(tk.text)) {
		written.type = TYPE_STRUCT;
		written.struct_name = tk.text;
	} else {
		if (!is_token_variable_datatype(tk.type)) {
			_set_error(RTR("Invalid data type for the array."));
			return ERR_PARSE_ERROR;
		}
		written.type = get_token_datatype(tk.type);
	}

	if (written.precision != PRECISION_DEFAULT && _validate_precision(written.type, written.precision) != OK) {
		return ERR_PARSE_ERROR;
	}

	tk = _get_token();
	if (tk.type != TK_BRACKET_OPEN) {
		_set_expected_error("[");
		return ERR_PARSE_ERROR;
	}
	bool is_unknown_size = false;
	RETURN_IF_ERROR(_parse_array_size(in_scope.block, in_scope.function_info, false, nullptr, &written.array_size, &is_unknown_size));
	if (is_unknown_size) {
		written.array_size = io_declarator.var.array_size;
	}
	tk = _get_token();

	ArrayTypeSpec declared;
	declared.precision = in_run.type.precision;
	declared.type = in_run.type.type;
	declared.struct_name = in_run.type.struct_name;
	declared.array_size = io_declarator.var.array_size;
	return _check_array_type_agrees(declared, written);
}

Error ShaderLanguage::_check_array_type_agrees(const ArrayTypeSpec &in_declared, const ArrayTypeSpec &in_written) {
	if (in_declared.precision == in_written.precision && in_declared.type == in_written.type && in_declared.struct_name == in_written.struct_name && in_declared.array_size == in_written.array_size) {
		return OK;
	}

	// Each name carries a second closing quote, which is part of the message text.
	_set_error(vformat(RTR("Cannot convert from '%s' to '%s'."), _array_type_text(in_written) + "'", _array_type_text(in_declared) + "'"));
	return ERR_PARSE_ERROR;
}

/* Writes an array type as the user would, such as `highp float[3]`. A struct has no precision. */
String ShaderLanguage::_array_type_text(const ArrayTypeSpec &in_spec) {
	String text;
	if (in_spec.type == TYPE_STRUCT) {
		text += in_spec.struct_name;
	} else {
		if (in_spec.precision != PRECISION_DEFAULT) {
			text += get_precision_name(in_spec.precision) + " ";
		}
		text += get_datatype_name(in_spec.type);
	}
	return text + "[" + itos(in_spec.array_size) + "]";
}

/* Reads the comma separated elements up to the closing `)` or `}`, then settles the array size. */
Error ShaderLanguage::_parse_array_elements(const BlockScope &in_scope, const DeclarationRun &in_run, Declarator &io_declarator, bool in_is_curly) {
	const TokenType closing_type = in_is_curly ? TK_CURLY_BRACKET_CLOSE : TK_PARENTHESIS_CLOSE;
	bool at_end = false;
	while (!at_end) {
		Node *element = _parse_and_reduce_expression(in_scope.block, in_scope.function_info);
		if (!element) {
			return ERR_PARSE_ERROR;
		}
		if (in_run.type.is_const && element->type == Node::NODE_TYPE_OPERATOR && static_cast<OperatorNode *>(element)->op == OP_CALL) {
			_set_error(RTR("Expected a constant expression."));
			return ERR_PARSE_ERROR;
		}
		if (!_compare_datatypes(io_declarator.var.type, in_run.type.struct_name, 0, element->get_datatype(), element->get_datatype_name(), 0)) {
			return ERR_PARSE_ERROR;
		}

		io_declarator.tk = _get_token();
		at_end = io_declarator.tk.type == closing_type;
		if (!at_end && io_declarator.tk.type != TK_COMMA) {
			_set_expected_error(in_is_curly ? "}" : ")", ",");
			return ERR_PARSE_ERROR;
		}
		io_declarator.decl.initializer.push_back(element);
	}

	if (io_declarator.unknown_size) {
		io_declarator.decl.size = io_declarator.decl.initializer.size();
		io_declarator.var.array_size = io_declarator.decl.initializer.size();
	} else if (io_declarator.decl.initializer.size() != io_declarator.var.array_size) {
		_set_error(vformat(RTR("Array size mismatch. Expected %d elements (found %d)."), io_declarator.var.array_size, io_declarator.decl.initializer.size()));
		return ERR_PARSE_ERROR;
	}
	return OK;
}

#ifdef DEBUG_ENABLED
/* At the start of a declaration, completion offers data types, and precision words too unless one was typed. */
void ShaderLanguage::_begin_declaration_completion(const Token &in_token, bool in_is_struct) {
	keyword_completion_context = CF_DATATYPE;
	if (!is_token_precision(in_token.type) && !in_is_struct) {
		keyword_completion_context |= CF_PRECISION_MODIFIER;
	}
}

/* After `const`, a precision word or a data type in the next token has been typed already, so completion stops offering it. */
void ShaderLanguage::_narrow_declaration_completion() {
	Token next;
	if (!_lookup_next(next)) {
		return;
	}
	if (is_token_precision(next.type)) {
		keyword_completion_context = CF_UNSPECIFIED;
	}
	if (is_token_datatype(next.type)) {
		keyword_completion_context ^= CF_DATATYPE;
	}
}
#endif // DEBUG_ENABLED
