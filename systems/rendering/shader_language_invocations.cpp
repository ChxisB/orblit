/**************************************************************************/
/*  shader_language_invocations.cpp                                       */

#include "systems/rendering/renderer_compositor.h"
#include "systems/rendering/shader_language.h"

/* Calls of functions: reading the call, finding the overload it names and checking each argument against its parameter. */

namespace shader_invocations {

using SL = ShaderLanguage;

/* The name a plain variable or an array refers to, or an empty name for any other node. */
static StringName variable_name(const SL::Node *in_node) {
	if (in_node->type == SL::Node::NODE_TYPE_VARIABLE) {
		return static_cast<const SL::VariableNode *>(in_node)->name;
	}
	if (in_node->type == SL::Node::NODE_TYPE_ARRAY) {
		return static_cast<const SL::ArrayNode *>(in_node)->name;
	}
	return StringName();
}

} // namespace shader_invocations

ShaderLanguage::FunctionNode *ShaderLanguage::_get_enclosing_function(const BlockNode *in_block) {
	while (in_block && !in_block->parent_function) {
		in_block = in_block->parent_block;
	}
	return in_block ? in_block->parent_function : nullptr;
}

/* The call of a function by name, after its opening parenthesis. */
ShaderLanguage::Node *ShaderLanguage::_parse_function_call(BlockNode *in_block_arg, const FunctionInfo &in_function_info, const StringName &in_name) {
	// Only built-in functions can appear in a constant declaration.
	if (is_const_decl && shader->functions.has(in_name)) {
		_set_error(RTR("Expected constant expression."));
		return nullptr;
	}

	OperatorNode *call = alloc_node<OperatorNode>();
	call->op = OP_CALL;
	VariableNode *callee_name = alloc_node<VariableNode>();
	callee_name->name = in_name;
	callee_name->rname = in_name;
	call->arguments.push_back(callee_name);

	int completing_argument = -1;
	const bool arguments_ok = _parse_function_arguments(in_block_arg, in_function_info, call, &completing_argument);

	if (_is_variable_in_scope(in_block_arg, in_name)) {
		// The variable hides the function, and the generated code could not tell them apart.
		_set_error(RTR("Expected a function name."));
		return nullptr;
	}

	CallTarget target;
	target.call = call;
	int overload_index = -1;
	_resolve_called_function(call, callee_name, overload_index);
	if (overload_index >= 0) {
		target.function = shader->vfunctions[overload_index].function;
	}
	if (completing_argument >= 0) {
		_mark_call_completion(in_block_arg, callee_name->name, completing_argument);
	}
	if (!arguments_ok) {
		return nullptr;
	}

	target.name = callee_name->name;
	// A call to the function itself is not registered, because recursion is not allowed.
	if (target.name != current_function && _register_call(target.name) != OK) {
		return nullptr;
	}

	if (!_validate_function_call(in_block_arg, in_function_info, call, &call->return_cache, &call->struct_name, &target.is_custom)) {
		_set_error(vformat(RTR("No matching function found for: '%s'."), String(callee_name->rname)));
		return nullptr;
	}
	completion_class = TAG_GLOBAL;
	if (_connect_call(in_block_arg, in_function_info, target) != OK) {
		return nullptr;
	}
#ifdef DEBUG_ENABLED
	if (check_warnings && target.is_custom) {
		StringName caller;
		if (in_block_arg && in_block_arg->parent_function) {
			caller = in_block_arg->parent_function->name;
		}
		_parse_used_identifier(target.name, IdentifierType::IDENTIFIER_FUNCTION, caller);
	}
#endif // DEBUG_ENABLED
	return call;
}

/* True when a variable of the name is declared in the block or in a block around it. */
bool ShaderLanguage::_is_variable_in_scope(const BlockNode *in_block, const StringName &in_name) const {
	for (; in_block; in_block = in_block->parent_block) {
		if (in_block->variables.has(in_name)) {
			return true;
		}
	}
	return false;
}

/* Finds the function that the call names among the functions parsed so far. An overload is told apart by its parameter types. The call's name is changed to the name of the overload that fits, or to the closest one when none fits, so completion can show its signature. */
void ShaderLanguage::_resolve_called_function(OperatorNode *in_call, VariableNode *io_name, int &out_index) {
	out_index = -1;
	const StringName called = io_name->rname;
	int best_matched = 0;

	for (int i = 0; i < shader->vfunctions.size(); i++) {
		const ShaderNode::Function &candidate = shader->vfunctions[i];
		if (!candidate.callable || candidate.rname != called || in_call->arguments.size() - 1 != candidate.function->arguments.size()) {
			continue;
		}

		int matched = 0;
		const bool fits = _try_match_call_arguments(candidate.function, in_call, called, matched);
		if (matched > best_matched) {
			io_name->name = candidate.name;
			best_matched = matched;
		}
		if (!fits) {
			continue;
		}

		// The use is recorded under the best name found so far, then the call takes the name of the overload that fits.
		_record_function_use(io_name->name);
		io_name->name = candidate.name;
		out_index = i;
		return;
	}
}

/* Checks the arguments of a call against the parameters of one function. Counts the arguments that match exactly. */
bool ShaderLanguage::_try_match_call_arguments(const FunctionNode *in_function, OperatorNode *in_call, const StringName &in_name, int &out_matched) {
	out_matched = 0;
	for (int i = 1; i < in_call->arguments.size(); i++) {
		const FunctionNode::Argument &parameter = in_function->arguments[i - 1];
		Node *argument = in_call->arguments[i];

		if (parameter.type == argument->get_datatype() && parameter.array_size == argument->get_array_size()) {
			if (parameter.type == TYPE_STRUCT && parameter.struct_name != argument->get_datatype_name()) {
				return false;
			}
			out_matched++;
		} else if (!_can_convert_constant_argument(parameter, argument, in_name)) {
			return false;
		}
	}
	return true;
}

/* Converts a constant argument to the scalar type of its parameter. Only functions without overloads allow it. */
bool ShaderLanguage::_can_convert_constant_argument(const FunctionNode::Argument &in_parameter, Node *io_argument, const StringName &in_name) {
	return function_overload_count[in_name] == 0 && get_scalar_type(in_parameter.type) == in_parameter.type && io_argument->type == Node::NODE_TYPE_CONSTANT && in_parameter.array_size == 0 && convert_constant(static_cast<ConstantNode *>(io_argument), in_parameter.type);
}

/* Notes that the function being parsed calls the named function, so the functions can be ordered by use. */
void ShaderLanguage::_record_function_use(const StringName &in_called) {
	for (int i = 0; i < shader->vfunctions.size(); i++) {
		if (shader->vfunctions[i].name == current_function) {
			shader->vfunctions.write[i].uses_function.insert(in_called);
			return;
		}
	}
}

/* Links the call into the call graph and records the uses of functions that only some stages allow. */
Error ShaderLanguage::_register_call(const StringName &in_name) {
	if (calls_info.has(in_name)) {
		calls_info[current_function].calls.push_back(&calls_info[in_name]);
	}

	bool is_builtin = false;
	RETURN_IF_ERROR(_note_restricted_builtin_call(in_name, is_builtin));

	// Calls reached from the vertex function are checked for restricted functions too.
	if (is_supported_frag_only_funcs && current_function == "vertex" && stages->has(current_function) && !_validate_restricted_func(in_name, &calls_info[current_function], is_builtin)) {
		return ERR_PARSE_ERROR;
	}
	return OK;
}

/* A built-in that the fragment stage only can run is recorded for the stage check. Such a built-in in a shader type without a fragment stage is an error. */
Error ShaderLanguage::_note_restricted_builtin_call(const StringName &in_name, bool &out_is_builtin) {
	out_is_builtin = false;
	if (is_supported_frag_only_funcs && stages) {
		for (const KeyValue<StringName, FunctionInfo> &stage : *stages) {
			if (stage.value.stage_functions.has(in_name)) {
				_record_restricted_item(current_function, in_name, CallInfo::Item::ITEM_TYPE_BUILTIN, _get_tkpos());
				out_is_builtin = true;
				return OK;
			}
		}
	}

	for (int i = 0; frag_only_func_defs[i].name; i++) {
		if (frag_only_func_defs[i].name == in_name) {
			if (!is_supported_frag_only_funcs) {
				_set_error(vformat(RTR("Built-in function '%s' is not supported for the '%s' shader type."), in_name, shader_type_identifier));
				return ERR_PARSE_ERROR;
			}
			_record_restricted_item(current_function, in_name, CallInfo::Item::ITEM_TYPE_BUILTIN, _get_tkpos());
			out_is_builtin = true;
			return OK;
		}
	}
	return OK;
}

void ShaderLanguage::_record_restricted_item(const StringName &in_function, const StringName &in_item, CallInfo::Item::ItemType in_type, const TkPos &in_pos) {
	calls_info[in_function].uses_restricted_items.push_back(Pair<StringName, CallInfo::Item>(in_item, CallInfo::Item(in_type, in_pos)));
}

/* Gives the call the type that the called function returns, then checks each argument against its parameter. */
Error ShaderLanguage::_connect_call(BlockNode *in_block_arg, const FunctionInfo &in_function_info, CallTarget &io_target) {
	FunctionNode *callee = io_target.function;
	if (!callee) {
		return OK;
	}
	OperatorNode *call = io_target.call;
	call->return_cache = callee->get_datatype();
	call->struct_name = callee->get_datatype_name();
	call->return_array_size = callee->get_array_size();

	io_target.base_function = _get_enclosing_function(in_block_arg);
	RETURN_VALUE_IF_NULL(io_target.base_function, ERR_BUG); // A call is always parsed inside a function body.

	const int checked = int(MIN(callee->arguments.size(), call->arguments.size() - 1));
	for (int i = 0; i < checked; i++) {
		RETURN_IF_ERROR(_check_call_argument(in_function_info, io_target, i));
	}
	return OK;
}

Error ShaderLanguage::_check_call_argument(const FunctionInfo &in_function_info, const CallTarget &in_target, int in_index) {
	const FunctionNode::Argument &parameter = in_target.function->arguments[in_index];
	const Node *argument = in_target.call->arguments[in_index + 1];

	RETURN_IF_ERROR(_check_varying_argument(argument, parameter.qualifier));
	if (parameter.is_const || parameter.qualifier != ArgumentQualifier::ARGUMENT_QUALIFIER_IN) {
		RETURN_IF_ERROR(_check_constant_argument(argument, parameter, in_function_info));
	}
	if (is_sampler_type(parameter.type)) {
		return _connect_sampler_argument(in_function_info, in_target, in_index);
	}
	return OK;
}

/* A varying can be passed only where its stage allows the access that the parameter makes. */
Error ShaderLanguage::_check_varying_argument(const Node *in_argument, ArgumentQualifier in_qualifier) {
	const StringName name = shader_invocations::variable_name(in_argument);
	if (!shader->varyings.has(name)) {
		return OK;
	}
	if (!_is_varying_argument_misplaced(shader->varyings[name], in_qualifier != ArgumentQualifier::ARGUMENT_QUALIFIER_IN)) {
		return OK;
	}
	_set_error(vformat(RTR("Varying '%s' cannot be passed for the '%s' parameter in that context."), name, _get_qualifier_str(in_qualifier)));
	return ERR_PARSE_ERROR;
}

/* A varying that is read must come from the fragment or light function, one that is written must be written in its own stage. */
bool ShaderLanguage::_is_varying_argument_misplaced(const ShaderNode::Varying &in_varying, bool in_is_written) const {
	switch (in_varying.stage) {
		case ShaderNode::Varying::STAGE_UNKNOWN:
			return in_is_written;
		case ShaderNode::Varying::STAGE_VERTEX:
			return in_is_written && current_function != varying_function_names.vertex;
		case ShaderNode::Varying::STAGE_FRAGMENT:
			if (in_is_written) {
				return current_function != varying_function_names.fragment;
			}
			return current_function != varying_function_names.fragment && current_function != varying_function_names.light;
		default:
			return false;
	}
}

/* A parameter that is const or written cannot take a value that is constant or read-only. */
Error ShaderLanguage::_check_constant_argument(const Node *in_argument, const FunctionNode::Argument &in_parameter, const FunctionInfo &in_function_info) {
	const bool is_written = in_parameter.qualifier != ArgumentQualifier::ARGUMENT_QUALIFIER_IN;
	if (!_is_constant_argument(in_argument, in_parameter.is_const, is_written, in_function_info)) {
		return OK;
	}
	_set_error(vformat(RTR("A constant value cannot be passed for the '%s' parameter."), _get_qualifier_str(in_parameter.qualifier)));
	return ERR_PARSE_ERROR;
}

/* True when the argument cannot go to the parameter: a constant argument for a written parameter, or a read-only name for a written or const parameter. */
bool ShaderLanguage::_is_constant_argument(const Node *in_argument, bool in_parameter_is_const, bool in_is_written, const FunctionInfo &in_function_info) const {
	bool rejected = false;
	StringName name;
	switch (in_argument->type) {
		case Node::NODE_TYPE_CONSTANT:
		case Node::NODE_TYPE_OPERATOR:
		case Node::NODE_TYPE_ARRAY_CONSTRUCT:
			rejected = !in_parameter_is_const;
			break;
		case Node::NODE_TYPE_ARRAY: {
			const ArrayNode *array = static_cast<const ArrayNode *>(in_argument);
			rejected = !in_parameter_is_const && (array->call_expression != nullptr || array->is_const);
			name = array->name;
		} break;
		case Node::NODE_TYPE_VARIABLE: {
			const VariableNode *variable = static_cast<const VariableNode *>(in_argument);
			rejected = variable->is_const && !in_parameter_is_const;
			name = variable->name;
		} break;
		case Node::NODE_TYPE_MEMBER:
			rejected = static_cast<const MemberNode *>(in_argument)->basetype_const && in_is_written;
			break;
		default:
			break;
	}
	if (rejected) {
		return true;
	}
	if (name == StringName()) {
		return false;
	}
	return shader->constants.has(name) || shader->uniforms.has(name) || (in_function_info.built_ins.has(name) && in_function_info.built_ins[name].constant);
}

/* A sampler argument must carry its filter, repeat and hint into the called function. The sampler comes from a uniform, a built-in or a parameter of the calling function. */
Error ShaderLanguage::_connect_sampler_argument(const FunctionInfo &in_function_info, const CallTarget &in_target, int in_index) {
	const StringName variable = shader_invocations::variable_name(in_target.call->arguments[in_index + 1]);

	if (shader->uniforms.has(variable)) {
		return _connect_uniform_sampler(in_target, in_index, shader->uniforms[variable]);
	}
	if (in_function_info.built_ins.has(variable)) {
		return _connect_builtin_sampler(in_target, in_index, variable);
	}
	const bool is_parameter = _try_connect_texture_argument(in_target.base_function, variable, in_target.function->name, in_index);
	RETURN_VALUE_IF(!is_parameter, OK);
	return OK;
}

Error ShaderLanguage::_connect_uniform_sampler(const CallTarget &in_target, int in_index, const ShaderNode::Uniform &in_uniform) {
	// The call was matched on types before, so a uniform of another type cannot get here.
	RETURN_VALUE_IF(in_uniform.type != in_target.function->arguments[in_index].type, OK);

	if (RendererCompositor::get_singleton()->is_xr_enabled() && in_target.is_custom) {
		const ShaderNode::Uniform::Hint hint = in_uniform.hint;
		if (hint == ShaderNode::Uniform::HINT_DEPTH_TEXTURE || hint == ShaderNode::Uniform::HINT_SCREEN_TEXTURE || hint == ShaderNode::Uniform::HINT_NORMAL_ROUGHNESS_TEXTURE) {
			_set_error(vformat(RTR("Unable to pass a multiview texture sampler as a parameter to a custom function. Consider sampling it in the main function and then passing the vector result to the custom function."), get_uniform_hint_name(hint)));
			return ERR_PARSE_ERROR;
		}
	}
	if (!_propagate_function_call_sampler_uniform_settings(in_target.name, in_index, in_uniform.filter, in_uniform.repeat, in_uniform.hint)) {
		return ERR_PARSE_ERROR;
	}
	return OK;
}

Error ShaderLanguage::_connect_builtin_sampler(const CallTarget &in_target, int in_index, const StringName &in_builtin) {
	if (in_target.is_custom && in_builtin == CACHED_NAME("RADIANCE")) {
		_set_error(RTR("Unable to pass RADIANCE texture sampler as a parameter to a custom function. Consider sampling it in the main function and then passing the vector result to the custom function."));
		return ERR_PARSE_ERROR;
	}
	if (!_propagate_function_call_sampler_builtin_reference(in_target.name, in_index, in_builtin)) {
		return ERR_PARSE_ERROR;
	}
	return OK;
}

/* When the variable is a parameter of the calling function, remembers that the parameter feeds the given parameter of the called one. Returns false when the calling function has no such parameter. */
bool ShaderLanguage::_try_connect_texture_argument(FunctionNode *io_base, const StringName &in_variable, const StringName &in_callee, int in_parameter) {
	for (int i = 0; i < io_base->arguments.size(); i++) {
		if (io_base->arguments[i].name != in_variable) {
			continue;
		}
		HashMap<StringName, HashSet<int>> &connections = io_base->arguments.write[i].tex_argument_connect;
		if (!connections.has(in_callee)) {
			connections[in_callee] = HashSet<int>();
		}
		connections[in_callee].insert(in_parameter);
		return true;
	}
	return false;
}
