/**************************************************************************/
/*  shader_language_calls.cpp                                             */

#include "systems/rendering/rendering_system.h"
#include "systems/rendering/shader_language.h"

namespace shader_calls {

using SL = ShaderLanguage;

static String describe_type(SL::DataType in_type, const String &in_struct_name, int in_array_size) {
	String text = in_type == SL::TYPE_STRUCT ? in_struct_name : SL::get_datatype_name(in_type);
	if (in_array_size > 0) {
		text += "[" + itos(in_array_size) + "]";
	}
	return text;
}

static String describe_parameter(const SL::FunctionNode::Argument &in_parameter) {
	return describe_type(in_parameter.type, String(in_parameter.struct_name), in_parameter.array_size);
}

static String describe_parameters(const SL::FunctionNode *in_function) {
	String list;
	for (int i = 0; i < in_function->arguments.size(); i++) {
		list += String(i > 0 ? ", " : "") + describe_parameter(in_function->arguments[i]);
	}
	return list;
}

} // namespace shader_calls

/* One rejected argument of one overload, kept so that the error can list every candidate. */
struct ShaderLanguage::OverloadMismatch {
	String arg_list;
	int index = 0;
	String func_arg_name;
	String arg_name;
};

struct ShaderLanguage::OverloadScan {
	bool exists = false;
	bool mismatch = false;
	int last_arg_count = 0;
	String arg_list;
	Vector<OverloadMismatch> mismatches;
};

ShaderLanguage::CallSite ShaderLanguage::_make_call_site(OperatorNode *in_call) const {
	const VariableNode *callee = static_cast<const VariableNode *>(in_call->arguments[0]);
	CallSite site;
	site.call = in_call;
	site.name = callee->name.string();
	site.rname = callee->rname.string();
	for (int i = 1; i < in_call->arguments.size(); i++) {
		site.types.push_back(in_call->arguments[i]->get_datatype());
		site.struct_names.push_back(in_call->arguments[i]->get_datatype_name());
		site.array_sizes.push_back(in_call->arguments[i]->get_array_size());
	}
	return site;
}

const ShaderLanguage::StageFunctionInfo *ShaderLanguage::_find_stage_function(const StringName &in_name_arg) const {
	if (!stages) {
		return nullptr;
	}
	// Stage functions can be used in custom functions as well, so every stage is searched.
	for (const KeyValue<StringName, FunctionInfo> &stage : *stages) {
		if (const StageFunctionInfo *found = stage.value.stage_functions.getptr(in_name_arg)) {
			return found;
		}
	}
	return nullptr;
}

bool ShaderLanguage::_validate_stage_function_call(const StageFunctionInfo &in_stage_function, const CallSite &in_site) {
	const int argcount = in_site.types.size();
	if (argcount != in_stage_function.arguments.size()) {
		_set_error(vformat(RTR("Invalid number of arguments when calling stage function '%s', which expects %d argument(s)."), String(in_site.name), in_stage_function.arguments.size()));
		return false;
	}
	for (int i = 0; i < argcount; i++) {
		if (in_site.types[i] != in_stage_function.arguments[i].type) {
			_set_error(vformat(RTR("Invalid argument type when calling stage function '%s', type expected is '%s'."), String(in_site.name), get_datatype_name(in_stage_function.arguments[i].type)));
			return false;
		}
	}

	if (in_site.ret_type) {
		*in_site.ret_type = in_stage_function.return_type;
	}
	if (in_site.ret_type_str) {
		*in_site.ret_type_str = "";
	}
	return true;
}

int ShaderLanguage::_find_exact_builtin(const CallSite &in_site) const {
	for (int idx = 0; builtin_func_defs[idx].name; idx++) {
		const BuiltinFuncDef &def = builtin_func_defs[idx];
		if (completion_class != def.tag || in_site.name != def.name) {
			continue;
		}
		bool exact = true;
		for (int i = 0; i < in_site.types.size() && exact; i++) {
			exact = in_site.types[i] == def.args[i];
		}
		if (exact) {
			return idx;
		}
	}
	return 0;
}

bool ShaderLanguage::_builtin_takes_arguments(const BuiltinFuncDef &in_def, const CallSite &in_site) const {
	for (int i = 0; i < in_site.types.size(); i++) {
		const Node *argument = in_site.call->arguments[i + 1];
		if (argument->type == Node::NODE_TYPE_ARRAY) {
			const ArrayNode *array = static_cast<const ArrayNode *>(argument);
			if (array->call_expression == nullptr && !array->is_indexed()) {
				return false;
			}
		}

		// A constant or constant expression may be converted to the parameter type.
		bool converted = false;
		if (get_scalar_type(in_site.types[i]) == in_site.types[i]) {
			if (argument->type == Node::NODE_TYPE_CONSTANT) {
				converted = convert_constant(static_cast<const ConstantNode *>(argument), in_def.args[i], nullptr, is_builtin_vec_constructor(in_site.name));
			} else if (argument->type == Node::NODE_TYPE_OPERATOR) {
				converted = convert_operator(static_cast<const OperatorNode *>(argument), in_def.args[i], nullptr, is_builtin_vec_constructor(in_site.name));
			}
		}
		if (!converted && in_site.types[i] != in_def.args[i]) {
			return false;
		}
	}
	return true;
}

bool ShaderLanguage::_check_constant_arguments(BlockNode *in_block_arg, const FunctionInfo &in_function_info, const CallSite &in_site) {
	for (const BuiltinFuncConstArgs *entry = builtin_func_const_args; entry->name; entry++) {
		if (String(in_site.name) != entry->name) {
			continue;
		}
		const int position = entry->arg + 1;
		if (in_site.call->arguments.size() <= position) {
			break;
		}

		Node *argument = in_site.call->arguments[position];
		const Vector<Scalar> values = _get_node_values(in_block_arg, in_function_info, argument);
		const bool in_range = argument->get_datatype() == TYPE_INT && !values.is_empty() && values[0].sint >= entry->min && values[0].sint <= entry->max;
		if (!in_range) {
			_set_error(vformat(RTR("Expected integer constant within [%d..%d] range."), entry->min, entry->max));
			return false;
		}
	}
	return true;
}

ShaderLanguage::OutTarget ShaderLanguage::_classify_out_target(const Node *in_argument, const FunctionInfo &in_function_info) const {
	if (in_argument->type == Node::NODE_TYPE_ARRAY) {
		return static_cast<const ArrayNode *>(in_argument)->is_const ? OUT_TARGET_CONSTANT : OUT_TARGET_WRITABLE;
	}
	if (in_argument->type == Node::NODE_TYPE_MEMBER) {
		return static_cast<const MemberNode *>(in_argument)->basetype_const ? OUT_TARGET_CONSTANT : OUT_TARGET_WRITABLE;
	}

	const VariableNode *variable = static_cast<const VariableNode *>(in_argument);
	if (variable->is_const || shader->uniforms.has(variable->name)) {
		return OUT_TARGET_CONSTANT;
	}
	if (shader->varyings.has(variable->name)) {
		return OUT_TARGET_VARYING;
	}
	const BuiltInInfo *built_in = in_function_info.built_ins.getptr(variable->name);
	return built_in && built_in->constant ? OUT_TARGET_CONSTANT : OUT_TARGET_WRITABLE;
}

bool ShaderLanguage::_find_out_variable_name(const Node *in_argument, StringName &out_name) const {
	const Node *owner = in_argument;
	while (owner->type == Node::NODE_TYPE_MEMBER) {
		owner = static_cast<const MemberNode *>(owner)->owner;
	}
	if (owner->type == Node::NODE_TYPE_VARIABLE) {
		out_name = static_cast<const VariableNode *>(owner)->name;
		return true;
	}
	if (owner->type == Node::NODE_TYPE_ARRAY) {
		out_name = static_cast<const ArrayNode *>(owner)->name;
		return true;
	}
	return false;
}

bool ShaderLanguage::_is_local_or_built_in(const BlockNode *in_block_arg, const FunctionInfo &in_function_info, const StringName &in_name_arg) const {
	for (const BlockNode *block = in_block_arg; block; block = block->parent_block) {
		if (block->variables.has(in_name_arg) || in_function_info.built_ins.has(in_name_arg)) {
			return true;
		}
		if (!block->parent_function) {
			continue;
		}
		for (const FunctionNode::Argument &parameter : block->parent_function->arguments) {
			if (parameter.name == in_name_arg) {
				return true;
			}
		}
	}
	return false;
}

bool ShaderLanguage::_check_out_argument(BlockNode *in_block_arg, const FunctionInfo &in_function_info, const CallSite &in_site, int in_index) {
	const Node *argument = in_site.call->arguments[in_index + 1];
	const String not_a_variable = vformat(RTR("Argument %d of function '%s' is not a variable, array, or member."), in_index + 1, String(in_site.name));
	if (argument->type != Node::NODE_TYPE_VARIABLE && argument->type != Node::NODE_TYPE_MEMBER && argument->type != Node::NODE_TYPE_ARRAY) {
		_set_error(not_a_variable);
		return false;
	}

	const OutTarget target = _classify_out_target(argument, in_function_info);
	if (target == OUT_TARGET_VARYING) {
		_set_error(vformat(RTR("Varyings cannot be passed for the '%s' parameter."), "out"));
		return false;
	}
	if (target == OUT_TARGET_CONSTANT) {
		_set_error(vformat(RTR("A constant value cannot be passed for the '%s' parameter."), "out"));
		return false;
	}

	StringName variable_name;
	if (!_find_out_variable_name(argument, variable_name)) {
		_set_error(not_a_variable);
		return false;
	}
	if (!_is_local_or_built_in(in_block_arg, in_function_info, variable_name)) {
		_set_error(vformat(RTR("Argument %d of function '%s' can only take a local variable, array, or member."), in_index + 1, String(in_site.name)));
		return false;
	}
	return true;
}

bool ShaderLanguage::_check_out_arguments(BlockNode *in_block_arg, const FunctionInfo &in_function_info, const CallSite &in_site) {
	for (const BuiltinFuncOutArgs *entry = builtin_func_out_args; entry->name; entry++) {
		if (String(in_site.name) != entry->name) {
			continue;
		}
		for (int slot = 0; slot < BuiltinFuncOutArgs::MAX_ARGS && entry->arguments[slot] != -1; slot++) {
			const int index = entry->arguments[slot];
			if (index < in_site.types.size() && !_check_out_argument(in_block_arg, in_function_info, in_site, index)) {
				return false;
			}
		}
	}
	return true;
}

void ShaderLanguage::_convert_argument_constant(OperatorNode *io_call, int in_index, DataType in_target_type) {
	Node *argument = io_call->arguments[in_index];
	const DataType current = argument->get_datatype();
	if (get_scalar_type(current) != current || current == in_target_type || argument->type != Node::NODE_TYPE_CONSTANT) {
		return;
	}

	ConstantNode *conversion = alloc_node<ConstantNode>();
	conversion->datatype = in_target_type;
	conversion->values.resize(1);
	convert_constant(static_cast<ConstantNode *>(argument), in_target_type, conversion->values.ptrw());
	io_call->arguments.write[in_index] = conversion;
}

ShaderLanguage::CallCheck ShaderLanguage::_check_builtin_call(BlockNode *in_block_arg, const FunctionInfo &in_function_info, const CallSite &in_site, BuiltinSearch &io_search) {
	const int argcount = in_site.types.size();
	for (int idx = _find_exact_builtin(in_site); builtin_func_defs[idx].name; idx++) {
		const BuiltinFuncDef &def = builtin_func_defs[idx];
		if (completion_class != def.tag || in_site.name != def.name) {
			continue;
		}
		io_search.failed = true;

		if (!_builtin_takes_arguments(def, in_site)) {
			continue;
		}
		if (RenderingSystem::get_singleton()->is_low_end() && def.high_end) {
			io_search.unsupported = true;
			io_search.unsupported_index = idx;
			continue;
		}
		if (argcount < 4 && def.args[argcount] != TYPE_VOID) {
			continue; // Make sure the number of arguments matches.
		}

		if (!_check_constant_arguments(in_block_arg, in_function_info, in_site) || !_check_out_arguments(in_block_arg, in_function_info, in_site)) {
			return CALL_INVALID;
		}
		for (int i = 0; i < argcount; i++) {
			_convert_argument_constant(in_site.call, i + 1, def.args[i]);
		}
		if (in_site.ret_type) {
			*in_site.ret_type = def.rettype;
		}
		return CALL_VALID;
	}
	return CALL_NO_MATCH;
}

bool ShaderLanguage::_report_builtin_failure(const CallSite &in_site, const BuiltinSearch &in_search) {
	const String name = String(in_site.name);
	const int argcount = in_site.types.size();
	if (in_search.unsupported) {
		String arglist;
		for (int i = 0; i < argcount; i++) {
			arglist += String(i > 0 ? ", " : "") + get_datatype_name(builtin_func_defs[in_search.unsupported_index].args[i]);
		}
		_set_error(vformat(RTR("Built-in function \"%s(%s)\" is only supported on high-end platforms."), name, arglist));
		return true;
	}
	if (!in_search.failed) {
		return false;
	}

	String arg_list;
	for (int i = 0; i < argcount; i++) {
		arg_list += String(i > 0 ? "," : "") + shader_calls::describe_type(in_site.types[i], String(in_site.struct_names[i]), in_site.array_sizes[i]);
	}
	_set_error(vformat(RTR("Invalid arguments for the built-in function: \"%s(%s)\"."), name, arg_list));
	return true;
}

StringName ShaderLanguage::_get_outermost_function_name(const BlockNode *in_block_arg) const {
	StringName outermost;
	for (const BlockNode *block = in_block_arg; block; block = block->parent_block) {
		if (block->parent_function) {
			outermost = block->parent_function->name;
		}
	}
	return outermost;
}

bool ShaderLanguage::_overload_accepts_call(const FunctionNode *in_function, const CallSite &in_site, OverloadScan &io_scan) {
	const int argcount = in_site.types.size();
	const bool use_constant_conversion = function_overload_count[in_site.rname] == 0;

	for (int j = 0; j < argcount; j++) {
		const FunctionNode::Argument &parameter = in_function->arguments[j];
		const Node *argument = in_site.call->arguments[j + 1];
		const bool converts_constant = use_constant_conversion && get_scalar_type(in_site.types[j]) == in_site.types[j] && argument->type == Node::NODE_TYPE_CONSTANT && in_site.array_sizes[j] == 0 && convert_constant(static_cast<const ConstantNode *>(argument), parameter.type);
		if (converts_constant) {
			continue;
		}

		const bool differs = in_site.types[j] != parameter.type || (in_site.types[j] == TYPE_STRUCT && in_site.struct_names[j] != parameter.struct_name) || in_site.array_sizes[j] != parameter.array_size;
		if (differs) {
			OverloadMismatch mismatch;
			mismatch.arg_list = io_scan.arg_list;
			mismatch.index = j + 1;
			mismatch.func_arg_name = shader_calls::describe_parameter(parameter);
			mismatch.arg_name = shader_calls::describe_type(in_site.types[j], String(in_site.struct_names[j]), in_site.array_sizes[j]);
			io_scan.mismatches.push_back(mismatch);
			io_scan.mismatch = true;
			return false;
		}
		io_scan.mismatch = false;
	}
	return true;
}

void ShaderLanguage::_report_overload_failure(const CallSite &in_site, const OverloadScan &in_scan) {
	const String rname = String(in_site.rname);
	if (in_scan.mismatch) {
		if (in_scan.mismatches.size() == 1) {
			const OverloadMismatch &only = in_scan.mismatches[0];
			_set_error(vformat("No matching function for \"%s(%s)\" call: argument %d should be %s but is %s.", rname, only.arg_list, only.index, only.func_arg_name, only.arg_name));
		} else {
			String text = vformat(RTR("No matching function for \"%s\" call:"), rname);
			for (const OverloadMismatch &candidate : in_scan.mismatches) {
				text += "\n\t" + vformat(RTR("candidate function \"%s(%s)\" not viable, argument %d should be %s but is %s."), rname, candidate.arg_list, candidate.index, candidate.func_arg_name, candidate.arg_name);
			}
			_set_error(text);
		}
	}

	if (!in_scan.exists) {
		return;
	}
	const int received = in_site.types.size();
	if (in_scan.last_arg_count > received) {
		_set_error(vformat(RTR("Too few arguments for \"%s(%s)\" call. Expected at least %d but received %d."), rname, in_scan.arg_list, in_scan.last_arg_count, received));
	} else if (in_scan.last_arg_count < received) {
		_set_error(vformat(RTR("Too many arguments for \"%s(%s)\" call. Expected at most %d but received %d."), rname, in_scan.arg_list, in_scan.last_arg_count, received));
	}
}

bool ShaderLanguage::_validate_custom_function_call(BlockNode *in_block_arg, const CallSite &in_site) {
	if (in_site.name == _get_outermost_function_name(in_block_arg)) {
		_set_error(RTR("Recursion is not allowed."));
		return false;
	}

	OverloadScan scan;
	for (const ShaderNode::Function &candidate : shader->vfunctions) {
		if (in_site.rname != candidate.rname) {
			continue;
		}
		scan.exists = true;
		if (!candidate.callable) {
			_set_error(vformat(RTR("Function '%s' can't be called from source code."), String(in_site.name)));
			return false;
		}

		const FunctionNode *function = candidate.function;
		scan.arg_list = shader_calls::describe_parameters(function);
		if (function->arguments.size() != in_site.types.size()) {
			scan.last_arg_count = function->arguments.size();
			continue;
		}
		if (!_overload_accepts_call(function, in_site, scan)) {
			continue;
		}

		for (int i = 0; i < in_site.types.size(); i++) {
			_convert_argument_constant(in_site.call, i + 1, function->arguments[i].type);
		}
		if (in_site.ret_type) {
			*in_site.ret_type = function->return_type;
			if (function->return_type == TYPE_STRUCT) {
				*in_site.ret_type_str = function->return_struct_name;
			}
		}
		if (in_site.is_custom_function) {
			*in_site.is_custom_function = true;
		}
		return true;
	}

	_report_overload_failure(in_site, scan);
	return false;
}

bool ShaderLanguage::_validate_function_call(BlockNode *in_block_arg, const FunctionInfo &in_function_info, OperatorNode *in_func_arg, DataType *out_ret_type, StringName *out_ret_type_str, bool *out_is_custom_function) {
	RETURN_VALUE_IF(in_func_arg->op != OP_CALL && in_func_arg->op != OP_CONSTRUCT, false);
	RETURN_VALUE_IF(in_func_arg->arguments[0]->type != Node::NODE_TYPE_VARIABLE, false);

	CallSite site = _make_call_site(in_func_arg);
	site.ret_type = out_ret_type;
	site.ret_type_str = out_ret_type_str;
	site.is_custom_function = out_is_custom_function;

	if (const StageFunctionInfo *stage_function = _find_stage_function(site.name)) {
		return _validate_stage_function_call(*stage_function, site);
	}

	BuiltinSearch search;
	if (site.types.size() <= 4) {
		const CallCheck check = _check_builtin_call(in_block_arg, in_function_info, site, search);
		if (check != CALL_NO_MATCH) {
			return check == CALL_VALID;
		}
	}
	if (_report_builtin_failure(site, search)) {
		return false;
	}
	return _validate_custom_function_call(in_block_arg, site);
}
