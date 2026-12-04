/**************************************************************************/
/*  graph_signature.cpp                                                   */

#include "graph_signature.h"

namespace {

bool is_text(const Variant &in_value) {
	return in_value.get_type() == Variant::STRING || in_value.get_type() == Variant::STRING_NAME;
}

bool is_type_number(const Variant &in_value) {
	return in_value.get_type() == Variant::INT && int(in_value) >= Variant::NIL && int(in_value) < Variant::VARIANT_MAX;
}

String read_entry(const Variant &in_value, int in_index, const Vector<GraphTyped> &in_before, GraphTyped &out_entry) {
	if (in_value.get_type() != Variant::DICTIONARY) {
		return vformat("entry %d is not a dictionary.", in_index);
	}
	const Dictionary entry = in_value;
	const Variant name = entry.get("name", Variant());
	const Variant type = entry.get("type", Variant());
	if (!is_text(name) || !String(name).is_valid_unicode_identifier() || !is_type_number(type)) {
		return vformat("entry %d needs a 'name' that is an identifier and a 'type' number.", in_index);
	}
	for (const GraphTyped &other : in_before) {
		if (other.name == StringName(String(name))) {
			return vformat("'%s' is declared twice.", String(name));
		}
	}
	out_entry = { String(name), Variant::Type(int(type)) };
	return String();
}

String read_type(const Dictionary &in_parameters, const char *in_key, Variant::Type &out_type_arg) {
	const Variant value = in_parameters.get(in_key, Variant());
	if (value.get_type() == Variant::NIL) {
		return String();
	}
	if (!is_type_number(value)) {
		return vformat("'%s' needs a type number.", in_key);
	}
	out_type_arg = Variant::Type(int(value));
	return String();
}

String read_names(const Variant &in_value, Vector<StringName> &out_names) {
	if (in_value.get_type() == Variant::NIL) {
		return String();
	}
	if (in_value.get_type() != Variant::ARRAY) {
		return "needs a list of names.";
	}
	const Array list = in_value;
	for (const Variant &name : list) {
		if (!is_text(name)) {
			return "needs a list of names.";
		}
		out_names.push_back(String(name));
	}
	return String();
}

String read_listener(const Dictionary &in_parameters, GraphSignature &out_signature) {
	const Variant signal = in_parameters.get("signal", Variant());
	const Variant target = in_parameters.get("target", Variant());
	if (!is_text(signal) || String(signal).is_empty()) {
		return "the step needs a 'signal' parameter.";
	}
	if (target.get_type() != Variant::NIL && !is_text(target)) {
		return "'target' needs a path as text.";
	}
	out_signature.signal = String(signal);
	out_signature.target = target.get_type() == Variant::NIL ? String() : String(target);
	return String();
}

struct RpcKey {
	const char *name;
	Variant::Type type;
	int default_value;
	int max;
};

// The values are the multiplayer's: rpc_mode 2 is authority, transfer_mode 2 is reliable.
constexpr RpcKey RPC_KEYS[] = {
	{ "rpc_mode", Variant::INT, 2, 2 },
	{ "transfer_mode", Variant::INT, 2, 2 },
	{ "call_local", Variant::BOOL, 0, 1 },
	{ "channel", Variant::INT, 0, INT32_MAX },
};

String read_rpc(const Variant &in_value, Dictionary &out_rpc) {
	if (in_value.get_type() == Variant::NIL) {
		return String();
	}
	if (in_value.get_type() != Variant::DICTIONARY) {
		return "'rpc' needs a dictionary.";
	}
	const Dictionary settings = in_value;
	for (const Variant &key : settings.keys()) {
		bool known = false;
		for (const RpcKey &row : RPC_KEYS) {
			known = known || key == Variant(row.name);
		}
		if (!known) {
			return vformat("'rpc' has no setting '%s'.", String(key));
		}
	}
	Dictionary rpc;
	for (const RpcKey &row : RPC_KEYS) {
		const Variant fallback = row.type == Variant::BOOL ? Variant(row.default_value != 0) : Variant(row.default_value);
		const Variant value = settings.get(row.name, fallback);
		const bool fits = value.get_type() == row.type && int(value) >= 0 && int(value) <= row.max;
		if (!fits) {
			return vformat("'rpc' has a bad value for '%s'.", row.name);
		}
		rpc[row.name] = value;
	}
	out_rpc = rpc;
	return String();
}

} // namespace

const GraphTyped *GraphSignature::find_local(const StringName &in_name_arg) const {
	for (const GraphTyped &local : locals) {
		if (local.name == in_name_arg) {
			return &local;
		}
	}
	return nullptr;
}

String GraphSignatures::parse_typed_list(const Variant &in_value, Vector<GraphTyped> &out_list) {
	out_list.clear();
	if (in_value.get_type() == Variant::NIL) {
		return String();
	}
	if (in_value.get_type() != Variant::ARRAY) {
		return "needs a list of entries with a name and a type.";
	}
	const Array list = in_value;
	for (int i = 0; i < list.size(); i++) {
		GraphTyped entry;
		const String problem = read_entry(list[i], i, out_list, entry);
		if (!problem.is_empty()) {
			return problem;
		}
		out_list.push_back(entry);
	}
	return String();
}

Array GraphSignatures::typed_list_to_array(const Vector<GraphTyped> &in_list_arg) {
	Array result;
	for (const GraphTyped &entry : in_list_arg) {
		Dictionary item;
		item["name"] = String(entry.name);
		item["type"] = int(entry.type);
		result.push_back(item);
	}
	return result;
}

String GraphSignatures::read(const GraphStepKind &in_kind, const Dictionary &in_parameters, GraphSignature &out_signature) {
	GraphSignature signature;
	String problem = parse_typed_list(in_parameters.get("arguments", Variant()), signature.arguments);
	if (!problem.is_empty()) {
		return "arguments: " + problem;
	}
	problem = parse_typed_list(in_parameters.get("locals", Variant()), signature.locals);
	if (!problem.is_empty()) {
		return "locals: " + problem;
	}
	problem = read_type(in_parameters, "returns", signature.returns);
	if (problem.is_empty()) {
		problem = read_names(in_parameters.get("ignored_warnings", Variant()), signature.ignored_warnings);
	}
	if (problem.is_empty()) {
		problem = read_rpc(in_parameters.get("rpc", Variant()), signature.rpc);
	}
	if (!problem.is_empty()) {
		return problem;
	}
	signature.description = is_text(in_parameters.get("description", Variant())) ? String(in_parameters["description"]) : String();
	if (StringName("signal_received") == in_kind.name) {
		problem = read_listener(in_parameters, signature);
	}
	if (problem.is_empty()) {
		out_signature = signature;
	}
	return problem;
}

String GraphSignatures::derive_start(const Dictionary &in_parameters, GraphDerivedPorts &out_ports) {
	Vector<GraphTyped> arguments;
	const String problem = parse_typed_list(in_parameters.get("arguments", Variant()), arguments);
	if (!problem.is_empty()) {
		return "arguments: " + problem;
	}
	for (const GraphTyped &argument : arguments) {
		out_ports.outputs.push_back({ String(argument.name), GraphPortSort::DATA, argument.type });
	}
	return String();
}

bool GraphSignatures::convert(Variant::Type in_type_arg, const Variant &in_value, Variant &out_converted) {
	if (in_type_arg == Variant::NIL || in_value.get_type() == in_type_arg) {
		out_converted = in_value;
		return true;
	}
	if (!Variant::can_convert_strict(in_value.get_type(), in_type_arg)) {
		return false;
	}
	const Variant *args[1] = { &in_value };
	Callable::CallError error;
	Variant::construct(in_type_arg, out_converted, args, 1, error);
	return error.error == Callable::CallError::CALL_OK;
}

Variant GraphSignatures::make_default(Variant::Type in_type_arg) {
	Variant value;
	Callable::CallError error;
	Variant::construct(in_type_arg, value, nullptr, 0, error);
	return value;
}
