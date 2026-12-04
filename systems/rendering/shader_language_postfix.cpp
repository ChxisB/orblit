/**************************************************************************/
/*  shader_language_postfix.cpp                                           */

#include "systems/rendering/shader_completion_context.h"
#include "systems/rendering/shader_language.h"

/* What follows an operand: member access with a dot, indexing with brackets and the increment operators. */

namespace shader_postfix {

using SL = ShaderLanguage;

/* A type that brackets can index, the type of one element and the number of elements. */
struct IndexedType {
	SL::DataType type;
	SL::DataType element;
	int length;
};

static const IndexedType indexed_types[] = {
	{ SL::TYPE_BVEC2, SL::TYPE_BOOL, 2 },
	{ SL::TYPE_VEC2, SL::TYPE_FLOAT, 2 },
	{ SL::TYPE_IVEC2, SL::TYPE_INT, 2 },
	{ SL::TYPE_UVEC2, SL::TYPE_UINT, 2 },
	{ SL::TYPE_MAT2, SL::TYPE_VEC2, 2 },
	{ SL::TYPE_BVEC3, SL::TYPE_BOOL, 3 },
	{ SL::TYPE_VEC3, SL::TYPE_FLOAT, 3 },
	{ SL::TYPE_IVEC3, SL::TYPE_INT, 3 },
	{ SL::TYPE_UVEC3, SL::TYPE_UINT, 3 },
	{ SL::TYPE_MAT3, SL::TYPE_VEC3, 3 },
	{ SL::TYPE_BVEC4, SL::TYPE_BOOL, 4 },
	{ SL::TYPE_VEC4, SL::TYPE_FLOAT, 4 },
	{ SL::TYPE_IVEC4, SL::TYPE_INT, 4 },
	{ SL::TYPE_UVEC4, SL::TYPE_UINT, 4 },
	{ SL::TYPE_MAT4, SL::TYPE_VEC4, 4 },
};

static const IndexedType *find_indexed_type(SL::DataType in_type) {
	for (const IndexedType &entry : indexed_types) {
		if (entry.type == in_type) {
			return &entry;
		}
	}
	return nullptr;
}

} // namespace shader_postfix

/* A swizzle takes its letters from one of three sets: color, position or texture. The first letters of a set name the first components. */
const char *const ShaderLanguage::swizzle_sets[ShaderLanguage::swizzle_set_count] = { "rgba", "xyzw", "stpq" };

/* The number of components of a vector type, or zero for any other type. */
int ShaderLanguage::_get_vector_size(DataType in_type) {
	switch (in_type) {
		case TYPE_BVEC2:
		case TYPE_IVEC2:
		case TYPE_UVEC2:
		case TYPE_VEC2:
			return 2;
		case TYPE_BVEC3:
		case TYPE_IVEC3:
		case TYPE_UVEC3:
		case TYPE_VEC3:
			return 3;
		case TYPE_BVEC4:
		case TYPE_IVEC4:
		case TYPE_UVEC4:
		case TYPE_VEC4:
			return 4;
		default:
			return 0;
	}
}

/* Finds the set and the component that a letter names in a vector of the given size. */
bool ShaderLanguage::_find_swizzle_letter(char32_t in_letter, int in_components, int &out_set, int &out_component) {
	for (int set = 0; set < swizzle_set_count; set++) {
		for (int component = 0; component < in_components; component++) {
			if (char32_t(swizzle_sets[set][component]) == in_letter) {
				out_set = set;
				out_component = component;
				return true;
			}
		}
	}
	return false;
}

ShaderLanguage::Node *ShaderLanguage::_parse_postfix_chain(BlockNode *in_block_arg, const FunctionInfo &in_function_info, Node *in_operand, bool in_is_const) {
	Node *expr = in_operand;
	while (true) {
		const TkPos position = _get_tkpos();
		const Token token = _get_token();
		if (token.type == TK_CURSOR) {
			continue; // The completion cursor sits between the operand and what follows.
		}

		switch (token.type) {
			case TK_PERIOD:
				if (!expr->is_indexed() && expr->get_array_size() > 0) {
					// An array method such as length() ends the chain.
#ifdef DEBUG_ENABLED
					keyword_completion_context = CF_UNSPECIFIED;
#endif
					return _parse_array_method_call(in_block_arg, in_function_info);
				}
				expr = _parse_member_access(in_block_arg, in_function_info, expr, in_is_const);
				break;
			case TK_BRACKET_OPEN:
				expr = _parse_index_operator(in_block_arg, in_function_info, expr);
				break;
			case TK_OP_INCREMENT:
			case TK_OP_DECREMENT:
				expr = _parse_post_increment(in_block_arg, in_function_info, expr, token.type);
				break;
			default:
				_set_tkpos(position);
				return expr;
		}
		if (!expr) {
			return nullptr;
		}
	}
}

/* The member after a dot: a field of a struct or a swizzle of a vector. A member that is an array may be followed by an index, a method call or an assignment. */
ShaderLanguage::Node *ShaderLanguage::_parse_member_access(BlockNode *in_block_arg, const FunctionInfo &in_function_info, Node *in_base, bool in_base_is_const) {
#ifdef DEBUG_ENABLED
	const uint32_t previous_keyword_context = keyword_completion_context;
	keyword_completion_context = CF_UNSPECIFIED;
#endif
	const DataType base_type = in_base->get_datatype();
	const String base_struct = in_base->get_datatype_name();

	StringName identifier;
	if (_get_completable_identifier(in_block_arg, base_type == TYPE_STRUCT ? COMPLETION_STRUCT : COMPLETION_INDEX, identifier)) {
		if (base_type == TYPE_STRUCT) {
			completion_struct = base_struct;
		} else {
			completion_base = base_type;
		}
	}
	if (identifier == StringName()) {
		_set_error(RTR("Expected an identifier as a member."));
		return nullptr;
	}
	const String member_name = identifier;

	MemberLookup member;
	if (base_type == TYPE_STRUCT) {
		_lookup_struct_member(base_struct, member_name, member);
	} else {
		_lookup_swizzle(base_type, member_name, member);
	}
	if (member.mixed_sets) {
		_set_error(vformat(RTR("Cannot combine symbols from different sets in expression '.%s'."), member_name));
		return nullptr;
	}
	if (!member.valid) {
		_set_error(vformat(RTR("Invalid member for '%s' expression: '.%s'."), (base_type == TYPE_STRUCT ? base_struct : get_datatype_name(base_type)), member_name));
		return nullptr;
	}

	MemberNode *node = alloc_node<MemberNode>();
	node->basetype = base_type;
	node->basetype_const = in_base_is_const;
	node->datatype = member.type;
	node->base_struct_name = base_struct;
	node->struct_name = member.struct_name;
	node->array_size = member.array_size;
	node->name = member_name;
	node->owner = in_base;
	node->has_swizzling_duplicates = member.repeated;

	if (member.array_size > 0) {
		const ArrayTarget target = { member.type, member.struct_name, member.array_size, last_type == IDENTIFIER_CONSTANT };
		ArrayAccess access;
		if (_parse_array_access(in_block_arg, in_function_info, target, access) != OK) {
			return nullptr;
		}
		node->assign_expression = access.assign;
		node->call_expression = access.call;
		node->index_expression = access.index;
	}
#ifdef DEBUG_ENABLED
	keyword_completion_context = previous_keyword_context;
#endif
	return node;
}

/* Looks a field up in the struct declaration. */
void ShaderLanguage::_lookup_struct_member(const String &in_struct, const String &in_member, MemberLookup &out_member) {
	out_member.valid = false;
	if (!shader->structs.has(in_struct)) {
		return;
	}
	for (const MemberNode *field : shader->structs[in_struct].shader_struct->members) {
		if (String(field->name) == in_member) {
			out_member.type = field->datatype;
			out_member.array_size = field->array_size;
			if (field->datatype == TYPE_STRUCT) {
				out_member.struct_name = field->struct_name;
			}
			out_member.valid = true;
			return;
		}
	}
}

/* Checks a swizzle such as xyz or rg on a vector type. The result has the same scalar type and the length of the swizzle. All letters must come from one set, and a repeated letter is flagged because it cannot be written to. */
void ShaderLanguage::_lookup_swizzle(DataType in_type, const String &in_name, MemberLookup &out_member) {
	const int components = _get_vector_size(in_type);
	const int length = in_name.length();
	if (components == 0 || length < 1 || length > 4) {
		out_member.valid = false;
		return;
	}
	out_member.type = DataType(in_type + length - components);

	uint32_t used[swizzle_set_count] = {};
	for (int i = 0; i < length; i++) {
		int set;
		int component;
		if (!_find_swizzle_letter(in_name[i], components, set, component)) {
			out_member.valid = false;
			continue;
		}
		const uint32_t other_sets = used[(set + 1) % swizzle_set_count] | used[(set + 2) % swizzle_set_count];
		if (other_sets != 0) {
			out_member.mixed_sets = true;
		} else if (used[set] & (1u << component)) {
			out_member.repeated = true;
		} else {
			used[set] |= 1u << component;
		}
	}
}

/* The bracket index of an array name or an array member, after the opening bracket. The index must be an integer, and a constant index must lie inside the array. */
ShaderLanguage::Node *ShaderLanguage::_parse_array_subscript(BlockNode *in_block_arg, const FunctionInfo &in_function_info, int in_array_size) {
	Node *index = _parse_and_reduce_expression(in_block_arg, in_function_info);
	if (!index || _check_integer_index(index) != OK || _check_constant_array_index(index, in_array_size) != OK) {
		return nullptr;
	}
	if (_get_token().type != TK_BRACKET_CLOSE) {
		_set_expected_error("]");
		return nullptr;
	}
	return index;
}

/* The bracket index after any other operand: an array, a vector or a matrix. */
ShaderLanguage::Node *ShaderLanguage::_parse_index_operator(BlockNode *in_block_arg, const FunctionInfo &in_function_info, Node *in_base) {
	Node *index = _parse_and_reduce_expression(in_block_arg, in_function_info);
	if (!index || _check_integer_index(index) != OK) {
		return nullptr;
	}

	DataType element_type = TYPE_VOID;
	String element_struct;
	if (in_base->get_array_size() > 0) {
		if (_check_constant_index_below(index, in_base->get_array_size()) != OK) {
			return nullptr;
		}
		element_type = in_base->get_datatype();
		if (element_type == TYPE_STRUCT) {
			element_struct = in_base->get_datatype_name();
		}
	} else {
		const shader_postfix::IndexedType *indexed = shader_postfix::find_indexed_type(in_base->get_datatype());
		if (!indexed) {
			_set_error(vformat(RTR("An object of type '%s' can't be indexed."), (in_base->get_datatype() == TYPE_STRUCT ? in_base->get_datatype_name() : get_datatype_name(in_base->get_datatype()))));
			return nullptr;
		}
		if (_check_constant_index_below(index, indexed->length) != OK) {
			return nullptr;
		}
		element_type = indexed->element;
	}

	OperatorNode *op = alloc_node<OperatorNode>();
	op->op = OP_INDEX;
	op->return_cache = element_type;
	op->struct_name = element_struct;
	op->arguments.push_back(in_base);
	op->arguments.push_back(index);

	if (_get_token().type != TK_BRACKET_CLOSE) {
		_set_expected_error("]");
		return nullptr;
	}
	return op;
}

Error ShaderLanguage::_check_integer_index(const Node *in_index) {
	if (in_index->get_array_size() != 0 || (in_index->get_datatype() != TYPE_INT && in_index->get_datatype() != TYPE_UINT)) {
		_set_error(RTR("Only integer expressions are allowed for indexing."));
		return ERR_PARSE_ERROR;
	}
	return OK;
}

/* A constant index into a named array may not be negative. The check skips a constant that holds no value. */
Error ShaderLanguage::_check_constant_array_index(const Node *in_index, int in_array_size) {
	if (in_index->type != Node::NODE_TYPE_CONSTANT) {
		return OK;
	}
	const ConstantNode *constant = static_cast<const ConstantNode *>(in_index);
	if (constant->values.is_empty()) {
		return OK;
	}
	const int value = constant->values[0].sint;
	if (value < 0 || value >= in_array_size) {
		_set_index_range_error(value, in_array_size);
		return ERR_PARSE_ERROR;
	}
	return OK;
}

/* A constant index is read as unsigned, so a negative one is also out of range. */
Error ShaderLanguage::_check_constant_index_below(const Node *in_index, int in_count) {
	if (in_index->type != Node::NODE_TYPE_CONSTANT) {
		return OK;
	}
	const uint32_t value = static_cast<const ConstantNode *>(in_index)->values[0].uint;
	if (value >= uint32_t(in_count)) {
		_set_index_range_error(value, in_count);
		return ERR_PARSE_ERROR;
	}
	return OK;
}

void ShaderLanguage::_set_index_range_error(int64_t in_value, int in_count) {
	_set_error(vformat(RTR("Index [%d] out of range [%d..%d]."), in_value, 0, in_count - 1));
}

/* The increment or decrement that follows an operand. The operand must be something that can be written. */
ShaderLanguage::Node *ShaderLanguage::_parse_post_increment(BlockNode *in_block_arg, const FunctionInfo &in_function_info, Node *in_operand, TokenType in_token) {
	OperatorNode *op = alloc_node<OperatorNode>();
	op->op = in_token == TK_OP_DECREMENT ? OP_POST_DECREMENT : OP_POST_INCREMENT;
	op->arguments.push_back(in_operand);

	if (!_validate_operator(in_block_arg, in_function_info, op, &op->return_cache, &op->return_array_size)) {
		_set_error(RTR("Invalid base type for increment/decrement operator."));
		return nullptr;
	}
	String error;
	if (!_validate_assign(in_operand, in_function_info, &error)) {
		_set_error(error);
		return nullptr;
	}
	return op;
}
