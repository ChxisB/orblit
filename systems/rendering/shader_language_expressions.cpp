/**************************************************************************/
/*  shader_language_expressions.cpp                                       */

#include "systems/rendering/shader_language.h"

/* An expression is a run of operands joined by operators. The parser collects the run, then reduces it to a tree by operator priority. */

namespace shader_expressions {

using SL = ShaderLanguage;

struct TokenOperator {
	SL::TokenType token;
	SL::Operator op;
};

/* Operators that stand in front of an operand. Unary plus is left out because it changes nothing. */
static const TokenOperator prefix_operators[] = {
	{ SL::TK_OP_SUB, SL::OP_NEGATE },
	{ SL::TK_OP_NOT, SL::OP_NOT },
	{ SL::TK_OP_BIT_INVERT, SL::OP_BIT_INVERT },
	{ SL::TK_OP_INCREMENT, SL::OP_INCREMENT },
	{ SL::TK_OP_DECREMENT, SL::OP_DECREMENT },
};

/* Operators that stand between two operands. The question mark and the colon together make the select operator. */
static const TokenOperator infix_operators[] = {
	{ SL::TK_OP_EQUAL, SL::OP_EQUAL },
	{ SL::TK_OP_NOT_EQUAL, SL::OP_NOT_EQUAL },
	{ SL::TK_OP_LESS, SL::OP_LESS },
	{ SL::TK_OP_LESS_EQUAL, SL::OP_LESS_EQUAL },
	{ SL::TK_OP_GREATER, SL::OP_GREATER },
	{ SL::TK_OP_GREATER_EQUAL, SL::OP_GREATER_EQUAL },
	{ SL::TK_OP_AND, SL::OP_AND },
	{ SL::TK_OP_OR, SL::OP_OR },
	{ SL::TK_OP_ADD, SL::OP_ADD },
	{ SL::TK_OP_SUB, SL::OP_SUB },
	{ SL::TK_OP_MUL, SL::OP_MUL },
	{ SL::TK_OP_DIV, SL::OP_DIV },
	{ SL::TK_OP_MOD, SL::OP_MOD },
	{ SL::TK_OP_SHIFT_LEFT, SL::OP_SHIFT_LEFT },
	{ SL::TK_OP_SHIFT_RIGHT, SL::OP_SHIFT_RIGHT },
	{ SL::TK_OP_ASSIGN, SL::OP_ASSIGN },
	{ SL::TK_OP_ASSIGN_ADD, SL::OP_ASSIGN_ADD },
	{ SL::TK_OP_ASSIGN_SUB, SL::OP_ASSIGN_SUB },
	{ SL::TK_OP_ASSIGN_MUL, SL::OP_ASSIGN_MUL },
	{ SL::TK_OP_ASSIGN_DIV, SL::OP_ASSIGN_DIV },
	{ SL::TK_OP_ASSIGN_MOD, SL::OP_ASSIGN_MOD },
	{ SL::TK_OP_ASSIGN_SHIFT_LEFT, SL::OP_ASSIGN_SHIFT_LEFT },
	{ SL::TK_OP_ASSIGN_SHIFT_RIGHT, SL::OP_ASSIGN_SHIFT_RIGHT },
	{ SL::TK_OP_ASSIGN_BIT_AND, SL::OP_ASSIGN_BIT_AND },
	{ SL::TK_OP_ASSIGN_BIT_OR, SL::OP_ASSIGN_BIT_OR },
	{ SL::TK_OP_ASSIGN_BIT_XOR, SL::OP_ASSIGN_BIT_XOR },
	{ SL::TK_OP_BIT_AND, SL::OP_BIT_AND },
	{ SL::TK_OP_BIT_OR, SL::OP_BIT_OR },
	{ SL::TK_OP_BIT_XOR, SL::OP_BIT_XOR },
	{ SL::TK_QUESTION, SL::OP_SELECT_IF },
	{ SL::TK_COLON, SL::OP_SELECT_ELSE },
};

template <size_t N>
static bool find_operator(const TokenOperator (&in_table)[N], SL::TokenType in_token, SL::Operator &out_op) {
	for (const TokenOperator &entry : in_table) {
		if (entry.token == in_token) {
			out_op = entry.op;
			return true;
		}
	}
	return false;
}

struct OperatorRank {
	SL::Operator op;
	int priority;
	SL::OperatorArity arity;
};

/* A lower priority binds tighter and is reduced first. Rows follow the order of the Operator enum, so an operator indexes its own row. */
static constexpr OperatorRank operator_ranks[] = {
	{ SL::OP_EQUAL, 8, SL::ARITY_BINARY },
	{ SL::OP_NOT_EQUAL, 8, SL::ARITY_BINARY },
	{ SL::OP_LESS, 7, SL::ARITY_BINARY },
	{ SL::OP_LESS_EQUAL, 7, SL::ARITY_BINARY },
	{ SL::OP_GREATER, 7, SL::ARITY_BINARY },
	{ SL::OP_GREATER_EQUAL, 7, SL::ARITY_BINARY },
	{ SL::OP_AND, 12, SL::ARITY_BINARY },
	{ SL::OP_OR, 14, SL::ARITY_BINARY },
	{ SL::OP_NOT, 3, SL::ARITY_UNARY },
	{ SL::OP_NEGATE, 3, SL::ARITY_UNARY },
	{ SL::OP_ADD, 5, SL::ARITY_BINARY },
	{ SL::OP_SUB, 5, SL::ARITY_BINARY },
	{ SL::OP_MUL, 4, SL::ARITY_BINARY },
	{ SL::OP_DIV, 4, SL::ARITY_BINARY },
	{ SL::OP_MOD, 4, SL::ARITY_BINARY },
	{ SL::OP_SHIFT_LEFT, 6, SL::ARITY_BINARY },
	{ SL::OP_SHIFT_RIGHT, 6, SL::ARITY_BINARY },
	{ SL::OP_ASSIGN, 16, SL::ARITY_BINARY },
	{ SL::OP_ASSIGN_ADD, 16, SL::ARITY_BINARY },
	{ SL::OP_ASSIGN_SUB, 16, SL::ARITY_BINARY },
	{ SL::OP_ASSIGN_MUL, 16, SL::ARITY_BINARY },
	{ SL::OP_ASSIGN_DIV, 16, SL::ARITY_BINARY },
	{ SL::OP_ASSIGN_MOD, 16, SL::ARITY_BINARY },
	{ SL::OP_ASSIGN_SHIFT_LEFT, 16, SL::ARITY_BINARY },
	{ SL::OP_ASSIGN_SHIFT_RIGHT, 16, SL::ARITY_BINARY },
	{ SL::OP_ASSIGN_BIT_AND, 16, SL::ARITY_BINARY },
	{ SL::OP_ASSIGN_BIT_OR, 16, SL::ARITY_BINARY },
	{ SL::OP_ASSIGN_BIT_XOR, 16, SL::ARITY_BINARY },
	{ SL::OP_BIT_AND, 9, SL::ARITY_BINARY },
	{ SL::OP_BIT_OR, 11, SL::ARITY_BINARY },
	{ SL::OP_BIT_XOR, 10, SL::ARITY_BINARY },
	{ SL::OP_BIT_INVERT, 3, SL::ARITY_UNARY },
	{ SL::OP_INCREMENT, 3, SL::ARITY_UNARY },
	{ SL::OP_DECREMENT, 3, SL::ARITY_UNARY },
	{ SL::OP_SELECT_IF, 15, SL::ARITY_TERNARY },
	{ SL::OP_SELECT_ELSE, 15, SL::ARITY_TERNARY },
};

constexpr size_t rank_count = sizeof(operator_ranks) / sizeof(operator_ranks[0]);

constexpr bool ranks_follow_enum_order() {
	for (size_t i = 0; i < rank_count; i++) {
		if (operator_ranks[i].op != SL::Operator(i)) {
			return false;
		}
	}
	return true;
}
static_assert(ranks_follow_enum_order(), "operator_ranks must list the operators in enum order");

/* The rank of an operator, or null for one that never appears in a parsed run, such as a call. */
static const OperatorRank *find_rank(SL::Operator in_op) {
	return size_t(in_op) < rank_count ? &operator_ranks[in_op] : nullptr;
}

static SL::Expression operator_entry(SL::Operator in_op) {
	SL::Expression entry;
	entry.is_op = true;
	entry.op = in_op;
	return entry;
}

static SL::Expression operand_entry(SL::Node *in_node) {
	SL::Expression entry;
	entry.is_op = false;
	entry.node = in_node;
	return entry;
}

/* The "[n]" that follows the type of an array operand. */
static String array_suffix(const SL::Node *in_node) {
	if (in_node->is_indexed() || in_node->get_array_size() <= 0) {
		return String();
	}
	return "[" + itos(in_node->get_array_size()) + "]";
}

/* Unary operators name a struct operand by its kind, the other operators by its struct name. */
static String kind_name(const SL::Node *in_node) {
	return SL::get_datatype_name(in_node->get_datatype());
}

static String struct_aware_name(const SL::Node *in_node) {
	return in_node->get_datatype() == SL::TYPE_STRUCT ? in_node->get_datatype_name() : kind_name(in_node);
}

/* The argument types of an operator as the text of an error, such as "vec3, float[2]". */
static String argument_types(const SL::OperatorNode *in_op, String (*in_name_of)(const SL::Node *)) {
	String text;
	for (int i = 0; i < in_op->arguments.size(); i++) {
		if (i > 0) {
			text += ", ";
		}
		text += in_name_of(in_op->arguments[i]) + array_suffix(in_op->arguments[i]);
	}
	return text;
}

} // namespace shader_expressions

ShaderLanguage::OperandStart ShaderLanguage::_read_operand_start() {
	OperandStart start;
	start.before = _get_tkpos();
	start.token = _get_token();
	start.after = _get_tkpos();
	return start;
}

ShaderLanguage::Node *ShaderLanguage::_parse_expression(BlockNode *in_block_arg, const FunctionInfo &in_function_info, const ExpressionInfo *in_previous_expression_info) {
	Vector<Expression> expression;

	while (true) {
		const OperandStart start = _read_operand_start();
		if (start.token.type == TK_OP_ADD) {
			continue; // Unary plus changes nothing.
		}
		Operator prefix;
		if (shader_expressions::find_operator(shader_expressions::prefix_operators, start.token.type, prefix)) {
			expression.push_back(shader_expressions::operator_entry(prefix));
			continue;
		}

		Node *operand = _parse_operand_expression(in_block_arg, in_function_info, start);
		if (!operand) {
			return nullptr;
		}
		expression.push_back(shader_expressions::operand_entry(operand));

		const InfixResult infix = _parse_infix(in_block_arg, in_function_info, in_previous_expression_info, expression);
		if (infix == INFIX_FAILED) {
			return nullptr;
		}
		if (infix == INFIX_NONE) {
			break;
		}
	}

	Node *result = _reduce_operator_sequence(in_block_arg, in_function_info, expression);
	if (!result) {
		return nullptr;
	}
	if (in_block_arg) {
		in_block_arg->use_op_eval = true;
	}
	if (in_previous_expression_info != nullptr) {
		in_previous_expression_info->expression->push_back(expression[0]);
	}
	return result;
}

/* One operand with the member accesses, indexes and increments that follow it. */
ShaderLanguage::Node *ShaderLanguage::_parse_operand_expression(BlockNode *in_block_arg, const FunctionInfo &in_function_info, const OperandStart &in_start) {
	bool is_const = false;
	Node *operand = _parse_operand(in_block_arg, in_function_info, in_start, is_const);
	if (!operand) {
		return nullptr;
	}
	return _parse_postfix_chain(in_block_arg, in_function_info, operand, is_const);
}

/* Reads the token after an operand. A binary operator is added to the run and parsing goes on. Anything else ends the run. */
ShaderLanguage::InfixResult ShaderLanguage::_parse_infix(BlockNode *in_block_arg, const FunctionInfo &in_function_info, const ExpressionInfo *in_previous_expression_info, Vector<Expression> &io_expression) {
	const TkPos position = _get_tkpos();
	const Token token = _get_token();

	if (in_previous_expression_info != nullptr && token.type == in_previous_expression_info->tt_break && !in_previous_expression_info->is_last_expr) {
		return INFIX_NONE;
	}
	if (!is_token_operator(token.type)) {
		_set_tkpos(position);
		return INFIX_NONE;
	}

	Operator op;
	if (!shader_expressions::find_operator(shader_expressions::infix_operators, token.type, op)) {
		_set_error(vformat(RTR("Invalid token for the operator: '%s'."), get_token_text(token)));
		return INFIX_FAILED;
	}
	io_expression.push_back(shader_expressions::operator_entry(op));

	if (op != OP_SELECT_IF) {
		return INFIX_FOLLOWS;
	}
	return _parse_select_branches(in_block_arg, in_function_info, in_previous_expression_info, io_expression) ? INFIX_NONE : INFIX_FAILED;
}

/* The two branches of a select operator. Each branch parses with the same run, so its operands join the operators already collected. */
bool ShaderLanguage::_parse_select_branches(BlockNode *in_block_arg, const FunctionInfo &in_function_info, const ExpressionInfo *in_previous_expression_info, Vector<Expression> &io_expression) {
	ExpressionInfo info;
	info.expression = &io_expression;
	info.tt_break = TK_COLON;

	if (!_parse_and_reduce_expression(in_block_arg, in_function_info, &info)) {
		return false;
	}
	io_expression.push_back(shader_expressions::operator_entry(OP_SELECT_ELSE));

	info.is_last_expr = in_previous_expression_info != nullptr ? in_previous_expression_info->is_last_expr : true;
	return _parse_and_reduce_expression(in_block_arg, in_function_info, &info) != nullptr;
}

/* Turns the collected run into one node. The operator of lowest priority number is applied first, then the run is searched again. */
ShaderLanguage::Node *ShaderLanguage::_reduce_operator_sequence(BlockNode *in_block_arg, const FunctionInfo &in_function_info, Vector<Expression> &io_expression) {
	while (io_expression.size() > 1) {
#ifdef DEBUG_ENABLED
		_warn_float_comparisons(io_expression);
#endif
		NextOperator next;
		if (!_find_next_operator(io_expression, next)) {
			RETURN_VALUE_AFTER_ERROR(nullptr); // Only operators with a rank are ever collected.
		}
		RETURN_VALUE_IF(next.index == -1, nullptr);

		Error result;
		switch (next.arity) {
			case ARITY_UNARY:
				result = _reduce_unary_run(in_block_arg, in_function_info, io_expression, next.index);
				break;
			case ARITY_TERNARY:
				result = _reduce_ternary_operator(in_block_arg, in_function_info, io_expression, next.index);
				break;
			default:
				result = _reduce_binary_operator(in_block_arg, in_function_info, io_expression, next.index);
				break;
		}
		if (result != OK) {
			return nullptr;
		}
	}
	return io_expression[0].node;
}

/* Finds the leftmost operator with the lowest priority number. Returns false when the run holds an operator without a rank. */
bool ShaderLanguage::_find_next_operator(const Vector<Expression> &in_expression, NextOperator &out_next) const {
	out_next = NextOperator();
	int best_priority = 0xFFFFF;
	for (int i = 0; i < in_expression.size(); i++) {
		if (!in_expression[i].is_op) {
			continue;
		}
		const shader_expressions::OperatorRank *rank = shader_expressions::find_rank(in_expression[i].op);
		if (!rank) {
			return false;
		}
		if (rank->priority < best_priority) {
			best_priority = rank->priority;
			out_next.index = i;
			out_next.arity = rank->arity;
		}
	}
	return true;
}

#ifdef DEBUG_ENABLED
/* Warns about == and != between two float operands. The run is scanned again after each reduction, so an operator that stays in the run is checked again. */
void ShaderLanguage::_warn_float_comparisons(const Vector<Expression> &in_expression) {
	if (!_is_warning_enabled(ShaderWarning::FLOAT_COMPARISON_FLAG)) {
		return;
	}
	for (int i = 1; i + 1 < in_expression.size(); i++) {
		const Expression &entry = in_expression[i];
		if (!entry.is_op || (entry.op != OP_EQUAL && entry.op != OP_NOT_EQUAL)) {
			continue;
		}
		const Expression &left = in_expression[i - 1];
		const Expression &right = in_expression[i + 1];
		if (!left.is_op && !right.is_op && left.node->get_datatype() == TYPE_FLOAT && right.node->get_datatype() == TYPE_FLOAT) {
			_add_line_warning(ShaderWarning::FLOAT_COMPARISON);
		}
	}
}
#endif // DEBUG_ENABLED

/* Applies the run of unary operators that starts at the given index to the operand after them, innermost first. */
Error ShaderLanguage::_reduce_unary_run(BlockNode *in_block_arg, const FunctionInfo &in_function_info, Vector<Expression> &io_expression, int in_first) {
	int operand_index = in_first;
	while (io_expression[operand_index].is_op) {
		operand_index++;
		if (operand_index == io_expression.size()) {
			_set_error(RTR("Unexpected end of expression."));
			return ERR_PARSE_ERROR;
		}
	}
	for (int i = operand_index - 1; i >= in_first; i--) {
		RETURN_IF_ERROR(_reduce_unary_operator(in_block_arg, in_function_info, io_expression, i));
	}
	return OK;
}

/* Replaces the unary operator at the index and the operand after it with one node. */
Error ShaderLanguage::_reduce_unary_operator(BlockNode *in_block_arg, const FunctionInfo &in_function_info, Vector<Expression> &io_expression, int in_index) {
	OperatorNode *op = alloc_node<OperatorNode>();
	op->op = io_expression[in_index].op;
	Node *operand = io_expression[in_index + 1].node;

	String error;
	if ((op->op == OP_INCREMENT || op->op == OP_DECREMENT) && !_validate_assign(operand, in_function_info, &error)) {
		_set_error(error);
		return ERR_PARSE_ERROR;
	}
	op->arguments.push_back(operand);

	io_expression.write[in_index].is_op = false;
	io_expression.write[in_index].node = op;

	if (!_validate_operator(in_block_arg, in_function_info, op, &op->return_cache, &op->return_array_size)) {
		if (!error_set) {
			_set_error(vformat(RTR("Invalid arguments to unary operator '%s': %s."), get_operator_text(op->op), shader_expressions::argument_types(op, shader_expressions::kind_name)));
		}
		return ERR_PARSE_ERROR;
	}
	io_expression.write[in_index].node = _reduce_expression(in_block_arg, io_expression.write[in_index].node);
	io_expression.remove_at(in_index + 1);
	return OK;
}

/* Replaces "condition ? a : b" with one node. The run holds the condition, the question mark, a, the colon and b. */
Error ShaderLanguage::_reduce_ternary_operator(BlockNode *in_block_arg, const FunctionInfo &in_function_info, Vector<Expression> &io_expression, int in_index) {
	const int count = io_expression.size();
	if (in_index < 1 || in_index >= count - 1) {
		_set_parsing_error();
		RETURN_VALUE_AFTER_ERROR(ERR_PARSE_ERROR);
	}
	if (in_index + 2 >= count || !io_expression[in_index + 2].is_op || io_expression[in_index + 2].op != OP_SELECT_ELSE) {
		_set_error(RTR("Missing matching ':' for select operator."));
		return ERR_PARSE_ERROR;
	}

	OperatorNode *op = alloc_node<OperatorNode>();
	op->op = io_expression[in_index].op;
	op->arguments.push_back(io_expression[in_index - 1].node);
	op->arguments.push_back(io_expression[in_index + 1].node);
	op->arguments.push_back(io_expression[in_index + 3].node);

	io_expression.write[in_index - 1].is_op = false;
	io_expression.write[in_index - 1].node = op;
	if (!_validate_operator(in_block_arg, in_function_info, op, &op->return_cache, &op->return_array_size, &op->struct_name)) {
		if (!error_set) {
			_set_error(vformat(RTR("Invalid argument to ternary operator: '%s'."), shader_expressions::argument_types(op, shader_expressions::struct_aware_name)));
		}
		return ERR_PARSE_ERROR;
	}
	for (int i = 0; i < 4; i++) {
		io_expression.remove_at(in_index);
	}
	return OK;
}

/* Replaces "a op b" with one node. */
Error ShaderLanguage::_reduce_binary_operator(BlockNode *in_block_arg, const FunctionInfo &in_function_info, Vector<Expression> &io_expression, int in_index) {
	if (in_index < 1 || in_index >= io_expression.size() - 1) {
		_set_parsing_error();
		RETURN_VALUE_AFTER_ERROR(ERR_PARSE_ERROR);
	}

	OperatorNode *op = alloc_node<OperatorNode>();
	op->op = io_expression[in_index].op;

	if (io_expression[in_index - 1].is_op) {
		_set_parsing_error();
		RETURN_VALUE_AFTER_ERROR(ERR_PARSE_ERROR);
	}
	Node *left = io_expression[in_index - 1].node;
	if (_is_operator_assign(op->op)) {
		RETURN_IF_ERROR(_check_assignment_target(in_block_arg, in_function_info, left));
	}

	if (io_expression[in_index + 1].is_op) {
		// Unary operators have the lowest priority numbers and are reduced first, so a valid run never reaches this.
		_set_parsing_error();
	}
	op->arguments.push_back(left);
	op->arguments.push_back(io_expression[in_index + 1].node);
	io_expression.write[in_index - 1].node = op;

	if (!_validate_operator(in_block_arg, in_function_info, op, &op->return_cache, &op->return_array_size)) {
		if (!error_set) {
			_set_error(vformat(RTR("Invalid arguments to operator '%s': '%s'."), get_operator_text(op->op), shader_expressions::argument_types(op, shader_expressions::struct_aware_name)));
		}
		return ERR_PARSE_ERROR;
	}
	io_expression.remove_at(in_index);
	io_expression.remove_at(in_index);
	return OK;
}

/* An assignment needs a target that can be written. A plain variable also tells the block whether its operators are still constant. */
Error ShaderLanguage::_check_assignment_target(BlockNode *in_block_arg, const FunctionInfo &in_function_info, Node *in_target) {
	if (in_block_arg && in_target->type == Node::NODE_TYPE_VARIABLE) {
		in_block_arg->use_op_eval = static_cast<VariableNode *>(in_target)->is_const;
	}
	String message;
	if (!_validate_assign(in_target, in_function_info, &message)) {
		_set_error(message);
		return ERR_PARSE_ERROR;
	}
	return OK;
}
