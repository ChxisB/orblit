/**************************************************************************/
/*  shader_language_operators.cpp                                         */

#include "systems/rendering/shader_language.h"

namespace shader_operators {

using SL = ShaderLanguage;

/* What the typing rules say about one operator application. */
struct Verdict {
	bool valid = false;
	SL::DataType type = SL::TYPE_VOID;
	int array_size = 0;
	String struct_name;
};

static int array_size_of(const SL::OperatorNode &in_op, int in_index) {
	const SL::Node *argument = in_op.arguments[in_index];
	return argument->is_indexed() ? 0 : argument->get_array_size();
}

static SL::DataType type_of(const SL::OperatorNode &in_op, int in_index) {
	return in_op.arguments[in_index]->get_datatype();
}

static bool has_array_operand(const SL::OperatorNode &in_op, int in_count) {
	for (int i = 0; i < in_count; i++) {
		if (array_size_of(in_op, i) > 0) {
			return true;
		}
	}
	return false;
}

static bool is_numeric(SL::DataType in_type) {
	return in_type > SL::TYPE_BVEC4 && in_type <= SL::TYPE_MAT4;
}

/* Whether in_composite is a vector of in_scalar, or for floats a matrix. */
static bool is_composite_of(SL::DataType in_scalar, SL::DataType in_composite) {
	switch (in_scalar) {
		case SL::TYPE_INT:
			return in_composite >= SL::TYPE_IVEC2 && in_composite <= SL::TYPE_IVEC4;
		case SL::TYPE_UINT:
			return in_composite >= SL::TYPE_UVEC2 && in_composite <= SL::TYPE_UVEC4;
		case SL::TYPE_FLOAT:
			return in_composite >= SL::TYPE_VEC2 && in_composite <= SL::TYPE_MAT4;
		default:
			return false;
	}
}

/* Whether in_matrix is the square matrix that a vector of this size can be multiplied with. */
static bool is_matrix_for_vector(SL::DataType in_vector, SL::DataType in_matrix) {
	return (in_vector == SL::TYPE_VEC2 && in_matrix == SL::TYPE_MAT2) || (in_vector == SL::TYPE_VEC3 && in_matrix == SL::TYPE_MAT3) || (in_vector == SL::TYPE_VEC4 && in_matrix == SL::TYPE_MAT4);
}

static Verdict judge_equality(const SL::OperatorNode &in_op) {
	Verdict verdict;
	if (has_array_operand(in_op, 2)) {
		return verdict;
	}
	verdict.valid = type_of(in_op, 0) == type_of(in_op, 1);
	verdict.type = SL::TYPE_BOOL;
	return verdict;
}

static Verdict judge_ordering(const SL::OperatorNode &in_op) {
	Verdict verdict;
	if (has_array_operand(in_op, 2)) {
		return verdict;
	}
	const SL::DataType left = type_of(in_op, 0);
	verdict.valid = left == type_of(in_op, 1) && (left == SL::TYPE_UINT || left == SL::TYPE_INT || left == SL::TYPE_FLOAT);
	verdict.type = SL::TYPE_BOOL;
	return verdict;
}

static Verdict judge_logic(const SL::OperatorNode &in_op) {
	Verdict verdict;
	if (has_array_operand(in_op, 2)) {
		return verdict;
	}
	verdict.valid = type_of(in_op, 0) == SL::TYPE_BOOL && type_of(in_op, 1) == SL::TYPE_BOOL;
	verdict.type = SL::TYPE_BOOL;
	return verdict;
}

static Verdict judge_not(const SL::OperatorNode &in_op) {
	Verdict verdict;
	if (has_array_operand(in_op, 1)) {
		return verdict;
	}
	verdict.valid = type_of(in_op, 0) == SL::TYPE_BOOL;
	verdict.type = SL::TYPE_BOOL;
	return verdict;
}

/* Negation and the increment operators take any number or numeric vector, but not a matrix. */
static Verdict judge_negate(const SL::OperatorNode &in_op) {
	Verdict verdict;
	if (has_array_operand(in_op, 1)) {
		return verdict;
	}
	const SL::DataType operand = type_of(in_op, 0);
	verdict.valid = operand > SL::TYPE_BVEC4 && operand < SL::TYPE_MAT2;
	verdict.type = operand;
	return verdict;
}

static Verdict judge_bit_invert(const SL::OperatorNode &in_op) {
	Verdict verdict;
	if (has_array_operand(in_op, 1)) {
		return verdict;
	}
	const SL::DataType operand = type_of(in_op, 0);
	verdict.valid = operand >= SL::TYPE_INT && operand < SL::TYPE_FLOAT;
	verdict.type = operand;
	return verdict;
}

/* The arithmetic operators accept two equal numeric types, or a scalar with a vector or matrix of it. */
static Verdict judge_arithmetic(const SL::OperatorNode &in_op) {
	Verdict verdict;
	if (has_array_operand(in_op, 2)) {
		return verdict;
	}
	SL::DataType first = type_of(in_op, 0);
	SL::DataType second = type_of(in_op, 1);
	if (first > second) {
		SWAP(first, second);
	}
	if (first == second) {
		verdict.valid = is_numeric(first);
		verdict.type = first;
	} else if (is_composite_of(first, second)) {
		verdict.valid = true;
		verdict.type = second;
	} else if (in_op.op == SL::OP_MUL && is_matrix_for_vector(first, second)) {
		verdict.valid = true;
		verdict.type = first;
	}
	return verdict;
}

/* The compound forms keep the left type, so the operands are never swapped. */
static Verdict judge_compound_arithmetic(const SL::OperatorNode &in_op) {
	Verdict verdict;
	if (has_array_operand(in_op, 2)) {
		return verdict;
	}
	const SL::DataType target = type_of(in_op, 0);
	const SL::DataType value = type_of(in_op, 1);
	if (target == value) {
		verdict.valid = is_numeric(target);
		verdict.type = target;
	} else if (is_composite_of(value, target) || (in_op.op == SL::OP_ASSIGN_MUL && is_matrix_for_vector(target, value))) {
		verdict.valid = true;
		verdict.type = target;
	}
	return verdict;
}

/* Modulus, shifts and bit operations: both sides share signedness and a scalar may pair with a vector. */
static Verdict judge_integer_pair(SL::DataType in_left, SL::DataType in_right) {
	Verdict verdict;
	const bool same_integer_type = in_left == in_right && ((in_left >= SL::TYPE_INT && in_left <= SL::TYPE_IVEC4) || (in_left >= SL::TYPE_UINT && in_left <= SL::TYPE_UVEC4));
	const bool vector_by_scalar = (in_right == SL::TYPE_INT && in_left >= SL::TYPE_IVEC2 && in_left <= SL::TYPE_IVEC4) || (in_right == SL::TYPE_UINT && in_left >= SL::TYPE_UVEC2 && in_left <= SL::TYPE_UVEC4);
	if (same_integer_type || vector_by_scalar) {
		verdict.valid = true;
		verdict.type = in_left;
	}
	return verdict;
}

static Verdict judge_integer_operator(const SL::OperatorNode &in_op) {
	if (has_array_operand(in_op, 2)) {
		return Verdict();
	}
	return judge_integer_pair(type_of(in_op, 0), type_of(in_op, 1));
}

static Verdict judge_bitwise(const SL::OperatorNode &in_op) {
	if (has_array_operand(in_op, 2)) {
		return Verdict();
	}
	SL::DataType left = type_of(in_op, 0);
	SL::DataType right = type_of(in_op, 1);
	if (left > right && in_op.op >= SL::OP_BIT_AND) {
		// Only the plain forms may swap, the assigning forms keep their target on the left.
		SWAP(left, right);
	}
	return judge_integer_pair(left, right);
}

static Verdict judge_assign(const SL::OperatorNode &in_op) {
	Verdict verdict;
	const int size = array_size_of(in_op, 0);
	if (size != array_size_of(in_op, 1)) {
		return verdict;
	}
	const SL::DataType target = type_of(in_op, 0);
	const SL::DataType value = type_of(in_op, 1);
	if (target == SL::TYPE_STRUCT || value == SL::TYPE_STRUCT) {
		verdict.valid = in_op.arguments[0]->get_datatype_name() == in_op.arguments[1]->get_datatype_name();
	} else {
		verdict.valid = target == value;
	}
	verdict.type = target;
	verdict.array_size = size;
	return verdict;
}

static Verdict judge_select(const SL::OperatorNode &in_op) {
	Verdict verdict;
	const int size = array_size_of(in_op, 1);
	if (size != array_size_of(in_op, 2)) {
		return verdict;
	}
	const SL::DataType condition = type_of(in_op, 0);
	const SL::DataType when_true = type_of(in_op, 1);
	const SL::DataType when_false = type_of(in_op, 2);
	String struct_name;
	if (when_true == when_false && when_true == SL::TYPE_STRUCT) {
		struct_name = in_op.arguments[1]->get_datatype_name();
		if (struct_name != in_op.arguments[2]->get_datatype_name()) {
			return verdict;
		}
	}
	verdict.valid = condition == SL::TYPE_BOOL && when_true == when_false && !SL::is_sampler_type(when_true);
	verdict.type = when_true;
	verdict.array_size = size;
	verdict.struct_name = struct_name;
	return verdict;
}

/* Returns false for an operator that has no typing rule. */
static bool judge(const SL::OperatorNode &in_op, Verdict &out_verdict) {
	switch (in_op.op) {
		case SL::OP_EQUAL:
		case SL::OP_NOT_EQUAL:
			out_verdict = judge_equality(in_op);
			return true;
		case SL::OP_LESS:
		case SL::OP_LESS_EQUAL:
		case SL::OP_GREATER:
		case SL::OP_GREATER_EQUAL:
			out_verdict = judge_ordering(in_op);
			return true;
		case SL::OP_AND:
		case SL::OP_OR:
			out_verdict = judge_logic(in_op);
			return true;
		case SL::OP_NOT:
			out_verdict = judge_not(in_op);
			return true;
		case SL::OP_INCREMENT:
		case SL::OP_DECREMENT:
		case SL::OP_POST_INCREMENT:
		case SL::OP_POST_DECREMENT:
		case SL::OP_NEGATE:
			out_verdict = judge_negate(in_op);
			return true;
		case SL::OP_ADD:
		case SL::OP_SUB:
		case SL::OP_MUL:
		case SL::OP_DIV:
			out_verdict = judge_arithmetic(in_op);
			return true;
		case SL::OP_ASSIGN_ADD:
		case SL::OP_ASSIGN_SUB:
		case SL::OP_ASSIGN_MUL:
		case SL::OP_ASSIGN_DIV:
			out_verdict = judge_compound_arithmetic(in_op);
			return true;
		case SL::OP_ASSIGN_MOD:
		case SL::OP_MOD:
		case SL::OP_ASSIGN_SHIFT_LEFT:
		case SL::OP_ASSIGN_SHIFT_RIGHT:
		case SL::OP_SHIFT_LEFT:
		case SL::OP_SHIFT_RIGHT:
			out_verdict = judge_integer_operator(in_op);
			return true;
		case SL::OP_ASSIGN_BIT_AND:
		case SL::OP_ASSIGN_BIT_OR:
		case SL::OP_ASSIGN_BIT_XOR:
		case SL::OP_BIT_AND:
		case SL::OP_BIT_OR:
		case SL::OP_BIT_XOR:
			out_verdict = judge_bitwise(in_op);
			return true;
		case SL::OP_BIT_INVERT:
			out_verdict = judge_bit_invert(in_op);
			return true;
		case SL::OP_ASSIGN:
			out_verdict = judge_assign(in_op);
			return true;
		case SL::OP_SELECT_IF:
			out_verdict = judge_select(in_op);
			return true;
		default:
			return false;
	}
}

} // namespace shader_operators

bool ShaderLanguage::_validate_operator(const BlockNode *in_block_arg, const FunctionInfo &in_function_info, OperatorNode *in_op, DataType *out_ret_type, int *out_ret_size, StringName *out_ret_struct_name) {
	shader_operators::Verdict verdict;
	if (!shader_operators::judge(*in_op, verdict)) {
		RETURN_VALUE_AFTER_ERROR(false);
	}

	if (out_ret_type) {
		*out_ret_type = verdict.type;
	}
	if (out_ret_size) {
		*out_ret_size = verdict.array_size;
	}
	if (out_ret_struct_name) {
		*out_ret_struct_name = verdict.struct_name;
	}
	if (!verdict.valid) {
		return false;
	}

	if (in_op->arguments[0]->get_datatype() == TYPE_STRUCT) {
		return true; // Only applies on ==/!= operators for structs.
	}
	if (!in_block_arg || in_block_arg->use_op_eval) {
		// Evaluating here and not in `_reduce_expression` keeps expressions like `1 + 2 / 2` correct.
		return _eval_operator(in_block_arg, in_function_info, in_op);
	}
	return true;
}
