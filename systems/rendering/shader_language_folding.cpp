/**************************************************************************/
/*  shader_language_folding.cpp                                           */

#include "systems/rendering/shader_language.h"

/* Constant folding. A constructor of constants becomes one constant, a negated constant is negated in place, and an operator on constants is computed while the shader is parsed. */

namespace shader_folding {

using SL = ShaderLanguage;

/* A vector times a matrix of the same width is a transform. It is folded by its own routine, in either operand order. */
bool is_transform_product(SL::DataType in_left, SL::DataType in_right) {
	static const SL::DataType transforms[][2] = {
		{ SL::TYPE_VEC2, SL::TYPE_MAT2 },
		{ SL::TYPE_VEC3, SL::TYPE_MAT3 },
		{ SL::TYPE_VEC4, SL::TYPE_MAT4 },
	};
	for (const SL::DataType(&pair)[2] : transforms) {
		if ((in_left == pair[0] && in_right == pair[1]) || (in_left == pair[1] && in_right == pair[0])) {
			return true;
		}
	}
	return false;
}

bool is_unary_operator(SL::Operator in_op) {
	return in_op == SL::OP_NOT || in_op == SL::OP_NEGATE || in_op == SL::OP_BIT_INVERT;
}

/* The operators that take two operands and can be computed from constants. Assignments, calls and indexing cannot. */
bool is_foldable_binary_operator(SL::Operator in_op) {
	switch (in_op) {
		case SL::OP_EQUAL:
		case SL::OP_NOT_EQUAL:
		case SL::OP_LESS:
		case SL::OP_LESS_EQUAL:
		case SL::OP_GREATER:
		case SL::OP_GREATER_EQUAL:
		case SL::OP_AND:
		case SL::OP_OR:
		case SL::OP_ADD:
		case SL::OP_SUB:
		case SL::OP_MUL:
		case SL::OP_DIV:
		case SL::OP_MOD:
		case SL::OP_SHIFT_LEFT:
		case SL::OP_SHIFT_RIGHT:
		case SL::OP_BIT_AND:
		case SL::OP_BIT_OR:
		case SL::OP_BIT_XOR:
			return true;
		default:
			return false;
	}
}

/* A constructor with one value fills the whole result. A matrix gets the value on its diagonal and zero elsewhere. Any other type repeats the value. */
void expand_single_value(SL::DataType in_type, Vector<SL::Scalar> &io_values) {
	const SL::Scalar value = io_values[0];
	if (in_type < SL::TYPE_MAT2 || in_type > SL::TYPE_MAT4) {
		for (int i = 1; i < SL::get_cardinality(in_type); i++) {
			io_values.push_back(value);
		}
		return;
	}
	SL::Scalar zero;
	zero.real = 0.0f;
	const int width = 2 + (in_type - SL::TYPE_MAT2);
	io_values.clear();
	for (int row = 0; row < width; row++) {
		for (int column = 0; column < width; column++) {
			io_values.push_back(row == column ? value : zero);
		}
	}
}

/* The opposite of a constant. An unsigned value wraps around, as it does in GLSL. */
SL::Scalar negate_scalar(SL::DataType in_base, const SL::Scalar &in_value) {
	SL::Scalar negated;
	switch (in_base) {
		case SL::TYPE_BOOL:
			negated.boolean = !in_value.boolean;
			break;
		case SL::TYPE_INT:
			negated.sint = -in_value.sint;
			break;
		case SL::TYPE_UINT:
			negated.uint = 0 - in_value.uint;
			break;
		case SL::TYPE_FLOAT:
			negated.real = -in_value.real;
			break;
		default:
			break;
	}
	return negated;
}

} // namespace shader_folding

ShaderLanguage::Node *ShaderLanguage::_reduce_expression(BlockNode *in_block_arg, Node *in_node_arg) {
	if (in_node_arg->type != Node::NODE_TYPE_OPERATOR) {
		return in_node_arg;
	}
	OperatorNode *op = static_cast<OperatorNode *>(in_node_arg);
	switch (op->op) {
		case OP_CONSTRUCT:
			return _reduce_constructor(in_block_arg, op);
		case OP_NEGATE:
			return _reduce_negation(in_block_arg, op);
		default:
			return in_node_arg;
	}
}

/* Gathers the components of a constructor's arguments, which must all be constants. A scalar of another base type is converted. A vector of another base type cannot be folded. */
bool ShaderLanguage::_collect_constructor_values(BlockNode *in_block_arg, OperatorNode *io_constructor, Vector<Scalar> &out_values) {
	const DataType base = get_scalar_type(io_constructor->get_datatype());
	for (int i = 1; i < io_constructor->arguments.size(); i++) {
		io_constructor->arguments.write[i] = _reduce_expression(in_block_arg, io_constructor->arguments[i]);
		if (io_constructor->arguments[i]->type != Node::NODE_TYPE_CONSTANT) {
			return false;
		}
		const ConstantNode *constant = static_cast<const ConstantNode *>(io_constructor->arguments[i]);
		const DataType constant_base = get_scalar_type(constant->datatype);
		if (constant_base == base) {
			out_values.append_array(constant->values);
			continue;
		}
		Scalar converted;
		if (constant_base != constant->datatype || !convert_constant(constant, base, &converted)) {
			return false;
		}
		out_values.push_back(converted);
	}
	return true;
}

ShaderLanguage::Node *ShaderLanguage::_reduce_constructor(BlockNode *in_block_arg, OperatorNode *io_constructor) {
	RETURN_VALUE_IF(io_constructor->arguments[0]->type != Node::NODE_TYPE_VARIABLE, io_constructor);

	Vector<Scalar> values;
	if (!_collect_constructor_values(in_block_arg, io_constructor, values)) {
		return io_constructor;
	}

	const DataType type = io_constructor->get_datatype();
	if (values.size() == 1) {
		shader_folding::expand_single_value(type, values);
	} else if (values.size() != get_cardinality(type)) {
		PRINT_ERROR("Failed to reduce expression, values and cardinality mismatch.");
		return io_constructor;
	}

	ConstantNode *constant = alloc_node<ConstantNode>();
	constant->datatype = type;
	constant->values = values;
	return constant;
}

/* A negated constant is the constant itself with its values negated. */
ShaderLanguage::Node *ShaderLanguage::_reduce_negation(BlockNode *in_block_arg, OperatorNode *io_negation) {
	io_negation->arguments.write[0] = _reduce_expression(in_block_arg, io_negation->arguments[0]);
	if (io_negation->arguments[0]->type != Node::NODE_TYPE_CONSTANT) {
		return io_negation;
	}
	ConstantNode *constant = static_cast<ConstantNode *>(io_negation->arguments[0]);
	const DataType base = get_scalar_type(constant->datatype);
	Vector<Scalar> negated;
	for (const Scalar &value : constant->values) {
		negated.push_back(shader_folding::negate_scalar(base, value));
	}
	constant->values = negated;
	return constant;
}

bool ShaderLanguage::_eval_operator(const BlockNode *in_block_arg, const FunctionInfo &in_function_info, OperatorNode *in_op) {
	if (shader_folding::is_unary_operator(in_op->op)) {
		in_op->values = _eval_unary_vector(_get_node_values(in_block_arg, in_function_info, in_op->arguments[0]), in_op->get_datatype(), in_op->op);
		return true;
	}
	if (!shader_folding::is_foldable_binary_operator(in_op->op)) {
		return true;
	}

	const DataType left_type = in_op->arguments[0]->get_datatype();
	const DataType right_type = in_op->arguments[1]->get_datatype();
	const Vector<Scalar> left = _get_node_values(in_block_arg, in_function_info, in_op->arguments[0]);
	const Vector<Scalar> right = _get_node_values(in_block_arg, in_function_info, in_op->arguments[1]);
	if (in_op->op == OP_MUL && shader_folding::is_transform_product(left_type, right_type)) {
		in_op->values = _eval_vector_transform(left, right, left_type, right_type, in_op->get_datatype());
		return true;
	}
	bool is_valid = true;
	in_op->values = _eval_vector(left, right, left_type, right_type, in_op->get_datatype(), in_op->op, is_valid);
	return is_valid;
}
