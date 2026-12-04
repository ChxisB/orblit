/**************************************************************************/
/*  shader_language_arrays.cpp                                            */

#include "systems/rendering/shader_language.h"

/* Array sizes and array constructors. A constructor is either `type[size](a, b)` or the braced form `{a, b}`, whose element type comes from the first element. */

int ShaderLanguage::_evaluate_array_size(BlockNode *in_block_arg, const FunctionInfo &in_function_info, Node *in_expression) {
	if (in_expression == nullptr) {
		return 0;
	}
	const Vector<Scalar> values = _get_node_values(in_block_arg, in_function_info, in_expression);
	if (values.is_empty()) {
		return 0;
	}
	switch (in_expression->get_datatype()) {
		case TYPE_INT:
			return values[0].sint;
		case TYPE_UINT:
			return int(values[0].uint);
		default:
			return 0;
	}
}

/* Reads a size expression and the closing bracket. The size must be a positive integer constant. */
Error ShaderLanguage::_read_array_length(BlockNode *in_block_arg, const FunctionInfo &in_function_info, Node **out_size_expression, int &out_size) {
	Node *expression = _parse_and_reduce_expression(in_block_arg, in_function_info);
	const int size = _evaluate_array_size(in_block_arg, in_function_info, expression);
	if (expression != nullptr && out_size_expression != nullptr) {
		*out_size_expression = expression;
	}
	if (size <= 0) {
		_set_error(RTR("Expected a positive integer constant."));
		return ERR_PARSE_ERROR;
	}
	if (_get_token().type != TK_BRACKET_CLOSE) {
		_set_expected_error("]");
		return ERR_PARSE_ERROR;
	}
	out_size = size;
	return OK;
}

Error ShaderLanguage::_parse_array_size(BlockNode *in_block_arg, const FunctionInfo &in_function_info, bool in_forbid_unknown_size, Node **out_size_expression, int *out_array_size, bool *out_unknown_size) {
	const bool has_size = out_array_size != nullptr && *out_array_size > 0;
	const bool has_unknown_size = out_unknown_size != nullptr && *out_unknown_size;
	if (has_size || has_unknown_size) {
		_set_error(RTR("Array size is already defined."));
		return ERR_PARSE_ERROR;
	}

	const TkPos position = _get_tkpos();
	if (_get_token().type == TK_BRACKET_CLOSE) {
		if (in_forbid_unknown_size) {
			_set_error(RTR("Unknown array size is forbidden in that context."));
			return ERR_PARSE_ERROR;
		}
		if (out_unknown_size != nullptr) {
			*out_unknown_size = true;
		}
		return OK;
	}

	_set_tkpos(position);
	int size = 0;
	RETURN_IF_ERROR(_read_array_length(in_block_arg, in_function_info, out_size_expression, size));
	if (out_array_size != nullptr) {
		*out_array_size = size;
	}
	return OK;
}

ShaderLanguage::ArrayHeaderResult ShaderLanguage::_read_array_header(ArrayParse &io_parse) {
	ArrayHeader &header = io_parse.header;
	const Token first = _get_token();
	if (first.type == TK_CURLY_BRACKET_OPEN) {
		header.braced = true;
		return ARRAY_HEADER_READ;
	}

	if (shader->structs.has(first.text)) {
		header.type = TYPE_STRUCT;
		header.struct_name = first.text;
	} else if (is_token_variable_datatype(first.type)) {
		header.type = get_token_datatype(first.type);
	} else {
		return ARRAY_HEADER_NOT_A_TYPE;
	}

	if (_get_token().type != TK_BRACKET_OPEN) {
		_set_expected_error("[");
		return ARRAY_HEADER_FAILED;
	}
	if (_parse_array_size(io_parse.block, io_parse.function_info, false, nullptr, &header.size, &header.size_unknown) != OK) {
		return ARRAY_HEADER_FAILED;
	}
	header.next = _get_token();
	return ARRAY_HEADER_READ;
}

/* After an element: a comma means more elements follow, and the matching closing bracket ends the list. */
ShaderLanguage::ListStep ShaderLanguage::_read_list_step(bool in_braced) {
	const TokenType type = _get_token().type;
	if (type == TK_COMMA) {
		return LIST_STEP_MORE;
	}
	if (type == (in_braced ? TK_CURLY_BRACKET_CLOSE : TK_PARENTHESIS_CLOSE)) {
		return LIST_STEP_END;
	}
	if (in_braced) {
		_set_expected_error("}", ",");
	} else {
		_set_expected_error(")", ",");
	}
	return LIST_STEP_FAILED;
}

/* Parses the elements up to the closing bracket. The check runs on each element before the next one is read, so the first mismatch is the one that is reported. */
template <typename ElementCheck>
bool ShaderLanguage::_parse_array_elements(const ArrayParse &in_parse, ArrayConstructNode &io_array, ElementCheck in_check) {
	for (int index = 0;; index++) {
		Node *element = _parse_and_reduce_expression(in_parse.block, in_parse.function_info);
		if (element == nullptr || !in_check(element, index)) {
			return false;
		}
		io_array.initializer.push_back(element);

		const ListStep step = _read_list_step(in_parse.header.braced);
		if (step != LIST_STEP_MORE) {
			return step == LIST_STEP_END;
		}
	}
}

/* The text of an array type in a conversion error. It ends in a quote on purpose: the message format closes the quote a second time, as the messages always have. */
String ShaderLanguage::_get_array_type_text(DataType in_type, const String &in_struct_name, bool in_named_by_struct, int in_size) {
	const String name = in_named_by_struct ? in_struct_name : get_datatype_name(in_type);
	return name + "[" + itos(in_size) + "]'";
}

/* A constructor that names its own type and size must agree with the target. An unknown size takes the target's. Both texts follow the written type when they choose between a struct name and a type name. */
bool ShaderLanguage::_check_array_conversion(const ArrayHeader &in_header, const ArrayTarget &in_target) {
	const int size = in_header.size_unknown ? in_target.size : in_header.size;
	if (in_header.type == in_target.type && in_header.struct_name == in_target.struct_name && size == in_target.size) {
		return true;
	}
	const bool named_by_struct = in_header.type == TYPE_STRUCT;
	const String from = _get_array_type_text(in_header.type, in_header.struct_name, named_by_struct, size);
	const String to = _get_array_type_text(in_target.type, in_target.struct_name, named_by_struct, in_target.size);
	_set_error(vformat(RTR("Cannot convert from '%s' to '%s'."), from, to));
	return false;
}

ShaderLanguage::Node *ShaderLanguage::_parse_array_constructor(BlockNode *in_block_arg, const FunctionInfo &in_function_info) {
	ArrayParse parse = { in_block_arg, in_function_info, {} };
	ArrayHeader &header = parse.header;
	const ArrayHeaderResult head = _read_array_header(parse);
	if (head == ARRAY_HEADER_NOT_A_TYPE) {
		_set_error(RTR("Invalid data type for the array."));
		return nullptr;
	}
	if (head == ARRAY_HEADER_FAILED) {
		return nullptr;
	}

	ArrayConstructNode *array = alloc_node<ArrayConstructNode>();
	if (!header.has_initializer()) {
		_set_error(RTR("Expected array initialization."));
		return nullptr;
	}

	const bool elements_ok = _parse_array_elements(parse, *array, [&](Node *in_element, int in_index) {
		if (header.braced && in_index == 0) {
			header.type = in_element->get_datatype();
			if (header.type == TYPE_STRUCT) {
				header.struct_name = in_element->get_datatype_name();
			}
			return true;
		}
		return _compare_datatypes(header.type, header.struct_name, 0, in_element->get_datatype(), in_element->get_datatype_name(), 0);
	});
	if (!elements_ok) {
		return nullptr;
	}
	if (header.has_known_length() && array->initializer.size() != header.size) {
		_set_error(vformat(RTR("Array size mismatch. Expected %d elements (found %d)."), header.size, array->initializer.size()));
		return nullptr;
	}
	array->datatype = header.type;
	array->struct_name = header.struct_name;
	return array;
}

/* An array that is not written as a constructor, such as a variable or a function call. It must have the target's type and size. */
ShaderLanguage::Node *ShaderLanguage::_parse_array_value(const ArrayParse &in_parse, const TkPos &in_start, const ArrayTarget &in_target) {
	_set_tkpos(in_start);
	Node *value = _parse_and_reduce_expression(in_parse.block, in_parse.function_info);
	if (value == nullptr) {
		_set_error(RTR("Invalid data type for the array."));
		return nullptr;
	}
	if (!_compare_datatypes(in_target.type, in_target.struct_name, in_target.size, value->get_datatype(), value->get_datatype_name(), value->get_array_size())) {
		return nullptr;
	}
	return value;
}

ShaderLanguage::Node *ShaderLanguage::_parse_array_constructor(BlockNode *in_block_arg, const FunctionInfo &in_function_info, const ArrayTarget &in_target) {
	const TkPos start = _get_tkpos();
	ArrayParse parse = { in_block_arg, in_function_info, {} };
	const ArrayHeader &header = parse.header;
	const ArrayHeaderResult head = _read_array_header(parse);
	if (head == ARRAY_HEADER_NOT_A_TYPE) {
		return _parse_array_value(parse, start, in_target);
	}
	if (head == ARRAY_HEADER_FAILED || (!header.braced && !_check_array_conversion(header, in_target))) {
		return nullptr;
	}

	ArrayConstructNode *array = alloc_node<ArrayConstructNode>();
	array->datatype = in_target.type;
	array->struct_name = in_target.struct_name;
	if (!header.has_initializer()) {
		_set_error(RTR("Expected array initialization."));
		return nullptr;
	}

	const bool elements_ok = _parse_array_elements(parse, *array, [&](Node *in_element, int) {
		return _compare_datatypes(in_target.type, in_target.struct_name, 0, in_element->get_datatype(), in_element->get_datatype_name(), in_element->get_array_size());
	});
	if (!elements_ok) {
		return nullptr;
	}
	if (array->initializer.size() != in_target.size) {
		_set_error(vformat(RTR("Array size mismatch. Expected %d elements (found %d)."), in_target.size, array->initializer.size()));
		return nullptr;
	}
	return array;
}
