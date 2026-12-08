/**************************************************************************/
/*  graph_step_catalogue.cpp                                              */

#include "graph_step_catalogue.h"

#include "graph_compiled.h"
#include "graph_signature.h"
#include "graph_step_reflect.h"

#include "core/containers/local_vector.h"
#include "core/object/class_registry.h"

namespace {

// How many engine entries one search returns. A palette shows a screenful at most.
constexpr int MAX_ENGINE_ENTRIES = 300;

// Smaller comes first.
enum Rank {
	EXACT,
	PREFIX,
	CONTAINS,
};

struct BuiltinLabel {
	const char *type;
	const char *method;
	const char *label;
};

// shortcut: a few plain names for the builtin methods people look for most. Add a row when
// someone cannot find one, or make the names from the method list.
constexpr BuiltinLabel BUILTIN_LABELS[] = {
	{ "Array", "append", "Add to array" },
	{ "Array", "erase", "Remove from array" },
	{ "Array", "size", "Array size" },
	{ "Array", "clear", "Clear array" },
	{ "Dictionary", "erase", "Remove from dictionary" },
	{ "Dictionary", "has", "Dictionary has key" },
};

struct OperatorLabel {
	Variant::Operator op;
	const char *label;
};

// A label holds its symbol, so typing "*" finds Multiply.
constexpr OperatorLabel OPERATOR_LABELS[] = {
	{ Variant::OP_EQUAL, "Equal ==" },
	{ Variant::OP_NOT_EQUAL, "Not equal !=" },
	{ Variant::OP_LESS, "Less <" },
	{ Variant::OP_LESS_EQUAL, "Less or equal <=" },
	{ Variant::OP_GREATER, "Greater >" },
	{ Variant::OP_GREATER_EQUAL, "Greater or equal >=" },
	{ Variant::OP_ADD, "Add +" },
	{ Variant::OP_SUBTRACT, "Subtract -" },
	{ Variant::OP_MULTIPLY, "Multiply *" },
	{ Variant::OP_DIVIDE, "Divide /" },
	{ Variant::OP_MODULE, "Remainder %" },
	{ Variant::OP_POWER, "Power **" },
	{ Variant::OP_SHIFT_LEFT, "Shift left <<" },
	{ Variant::OP_SHIFT_RIGHT, "Shift right >>" },
	{ Variant::OP_BIT_AND, "Bit and &" },
	{ Variant::OP_BIT_OR, "Bit or |" },
	{ Variant::OP_BIT_XOR, "Bit xor ^" },
	{ Variant::OP_AND, "And" },
	{ Variant::OP_OR, "Or" },
	{ Variant::OP_XOR, "Xor" },
	{ Variant::OP_IN, "Is in" },
};

// The Set steps the palette also offers with a symbol, as "Set +=".
constexpr const char *COMBINING_KINDS[] = { "set", "set_local" };
constexpr const char *COMBINING_SYMBOLS[] = { "+", "-", "*", "/" };

// "count_loop" reads "Count loop".
String title(const String &in_text) {
	const String spaced = in_text.replace("_", " ");
	return spaced.left(1).to_upper() + spaced.substr(1);
}

String builtin_label(const String &in_type_arg, const StringName &in_method) {
	for (const BuiltinLabel &row : BUILTIN_LABELS) {
		if (in_type_arg == row.type && in_method == row.method) {
			return row.label;
		}
	}
	return title(in_method);
}

// Says whether an entry matches what was typed and what the dragged wire needs. It only answers.
class Matcher {
	String text;
	Vector<String> words;
	GraphWireFilter filter;

	bool _port_fits(const GraphPort &in_port_arg) const {
		if (in_port_arg.sort != filter.sort) {
			return false;
		}
		if (in_port_arg.sort == GraphPortSort::FLOW) {
			return true;
		}
		const bool from_output = filter.dragged_from == GraphPinSide::OUTPUT;
		const Variant::Type source = from_output ? filter.type : in_port_arg.type;
		const Variant::Type target = from_output ? in_port_arg.type : filter.type;
		return source == Variant::NIL || target == Variant::NIL || Variant::can_convert_strict(source, target);
	}

public:
	Matcher(const String &in_text, const GraphWireFilter &in_filter) :
			text(in_text.strip_edges().to_lower().replace("_", " ")), words(text.split(" ", false)), filter(in_filter) {}

	bool has_text() const { return !text.is_empty(); }

	// Smaller is better, and -1 means no match. Every word must be in the group or the label.
	int get_rank(const String &in_group_arg, const String &in_label) const {
		const String label = in_label.to_lower();
		if (label == text) {
			return EXACT;
		}
		if (words.is_empty() || label.begins_with(text)) {
			return PREFIX;
		}
		const String haystack = in_group_arg.to_lower() + " " + label;
		for (const String &word : words) {
			if (!haystack.contains(word)) {
				return -1;
			}
		}
		return CONTAINS;
	}

	// A wire dragged from an output goes into an input of the new step, and the other way round.
	bool fits(const GraphStepEntry &in_entry) const {
		if (filter.dragged_from == GraphPinSide::NONE) {
			return true;
		}
		const GraphStepKind *kind = GraphStepKinds::find(in_entry.kind);
		RETURN_VALUE_IF_NULL(kind, false);
		const GraphPinSide side = filter.dragged_from == GraphPinSide::OUTPUT ? GraphPinSide::INPUT : GraphPinSide::OUTPUT;
		const int count = GraphStepKinds::get_port_count(*kind, in_entry.parameters, side);
		for (int i = 0; i < count; i++) {
			if (_port_fits(GraphStepKinds::get_port(*kind, in_entry.parameters, side, i))) {
				return true;
			}
		}
		return false;
	}
};

// Only what compiles is offered. A method a query step must not call is left out.
bool is_usable(const GraphStepEntry &in_entry) {
	const GraphStepKind *kind = GraphStepKinds::find(in_entry.kind);
	RETURN_VALUE_IF_NULL(kind, false);
	if (!GraphStepKinds::get_ports_problem(*kind, in_entry.parameters).is_empty()) {
		return false;
	}
	GraphCompiledStep step;
	step.kind = kind;
	step.parameters = in_entry.parameters;
	return !kind->resolve || kind->resolve(step, Vector<StringName>()).is_empty();
}

struct Hit {
	int rank = 0;
	GraphStepEntry entry;
};

struct HitOrder {
	bool operator()(const Hit &in_a_arg, const Hit &in_b_arg) const {
		if (in_a_arg.rank != in_b_arg.rank) {
			return in_a_arg.rank < in_b_arg.rank;
		}
		if (in_a_arg.entry.group != in_b_arg.entry.group) {
			return in_a_arg.entry.group < in_b_arg.entry.group;
		}
		return in_a_arg.entry.label < in_b_arg.entry.label;
	}
};

const char *method_kind(const MethodInfo &in_info) {
	if (in_info.flags & METHOD_FLAG_STATIC) {
		return "call_static";
	}
	return (in_info.flags & METHOD_FLAG_CONST) && GraphStepReflect::returns_value(in_info) ? "query_method" : "call_method";
}

// Walks what the engine registers and keeps the entries that match.
class Scan {
	const Matcher &matcher;
	Vector<Hit> hits;

	// The parameters are built only for an entry whose name matches, because most do not.
	template <typename Fill>
	void _offer(const char *in_kind, const String &in_group_arg, const String &in_label, Fill in_fill) {
		const int rank = matcher.get_rank(in_group_arg, in_label);
		if (rank < 0) {
			return;
		}
		GraphStepEntry entry = { in_kind, in_group_arg, in_label, Dictionary() };
		in_fill(entry.parameters);
		if (is_usable(entry) && matcher.fits(entry)) {
			hits.push_back({ rank, entry });
		}
	}

	void _offer_methods(const StringName &in_class) {
		List<MethodInfo> methods;
		ClassRegistry::get_method_list(in_class, &methods, true);
		for (const MethodInfo &info : methods) {
			if (info.name.begins_with("_") || (info.flags & METHOD_FLAG_VIRTUAL)) {
				continue;
			}
			_offer(method_kind(info), in_class, title(info.name), [&](Dictionary &out_parameters) {
				out_parameters["class"] = in_class;
				out_parameters["method"] = info.name;
			});
		}
	}

	void _offer_property(const StringName &in_class, const char *in_kind, const String &in_verb, const String &in_name_arg) {
		_offer(in_kind, in_class, title(in_verb + " " + in_name_arg), [&](Dictionary &out_parameters) {
			out_parameters["class"] = in_class;
			out_parameters["property"] = in_name_arg;
		});
	}

	void _offer_properties(const StringName &in_class) {
		List<PropertyInfo> properties;
		ClassRegistry::get_property_list(in_class, &properties, true);
		for (const PropertyInfo &property : properties) {
			if (!(property.usage & PROPERTY_USAGE_EDITOR) || property.type == Variant::NIL || property.name.contains("/")) {
				continue;
			}
			_offer_property(in_class, "get_property", "get", property.name);
			if (!ClassRegistry::get_property_setter(in_class, property.name).is_empty()) {
				_offer_property(in_class, "set_property", "set", property.name);
			}
		}
	}

	void _offer_signals(const StringName &in_class) {
		List<MethodInfo> signals;
		ClassRegistry::get_signal_list(in_class, &signals, true);
		for (const MethodInfo &info : signals) {
			_offer("emit_on", in_class, title("emit " + info.name), [&](Dictionary &out_parameters) {
				out_parameters["class"] = in_class;
				out_parameters["signal"] = info.name;
			});
		}
	}

	void _offer_new(const StringName &in_class) {
		_offer("new", "Objects", title("new " + String(in_class)), [&](Dictionary &out_parameters) {
			out_parameters["class"] = in_class;
		});
	}

	void _offer_builtin(Variant::Type in_type_arg, const StringName &in_method) {
		const String group = Variant::get_type_name(in_type_arg);
		const MethodInfo info = Variant::get_builtin_method_info(in_type_arg, in_method);
		const bool is_query = (info.flags & (METHOD_FLAG_CONST | METHOD_FLAG_STATIC)) && GraphStepReflect::returns_value(info);
		_offer(is_query ? "query_builtin" : "call_builtin", group, builtin_label(group, in_method), [&](Dictionary &out_parameters) {
			out_parameters["type"] = group;
			out_parameters["method"] = in_method;
		});
	}

	void _offer_builtins() {
		for (int i = Variant::NIL + 1; i < Variant::VARIANT_MAX; i++) {
			// The methods of an object come from its class.
			if (i == Variant::OBJECT) {
				continue;
			}
			List<StringName> methods;
			Variant::get_builtin_method_list(Variant::Type(i), &methods);
			for (const StringName &method : methods) {
				_offer_builtin(Variant::Type(i), method);
			}
		}
	}

	void _offer_utilities() {
		List<StringName> functions;
		Variant::get_utility_function_list(&functions);
		for (const StringName &function : functions) {
			const bool is_query = GraphStepReflect::returns_value(Variant::get_utility_function_info(function));
			_offer(is_query ? "query_utility" : "call_utility", "Utility", title(function), [&](Dictionary &out_parameters) {
				out_parameters["function"] = function;
			});
		}
	}

public:
	explicit Scan(const Matcher &in_matcher) :
			matcher(in_matcher) {}

	// Returns the entries that match, best first.
	// shortcut: every call walks every registered class. Build an index once when the palette lags.
	Vector<GraphStepEntry> run() {
		LocalVector<StringName> classes;
		ClassRegistry::get_class_list(classes);
		for (const StringName &name : classes) {
			_offer_methods(name);
			_offer_properties(name);
			_offer_signals(name);
			_offer_new(name);
		}
		_offer_builtins();
		_offer_utilities();
		hits.sort_custom<HitOrder>();
		Vector<GraphStepEntry> entries;
		for (int i = 0; i < MIN(hits.size(), MAX_ENGINE_ENTRIES); i++) {
			entries.push_back(hits[i].entry);
		}
		return entries;
	}
};

// The engine does not always name the arguments of a virtual method.
Vector<GraphTyped> override_arguments(const MethodInfo &in_info) {
	Vector<GraphTyped> arguments;
	for (const PropertyInfo &argument : in_info.arguments) {
		const String name = argument.name;
		arguments.push_back({ name.is_valid_unicode_identifier() ? name : vformat("argument%d", arguments.size()), argument.type });
	}
	return arguments;
}

// An Operator step with no symbol does not compile, so the kind is offered once per symbol.
Vector<GraphStepEntry> operator_entries(const GraphStepKind &in_kind) {
	Vector<GraphStepEntry> entries;
	for (const OperatorLabel &row : OPERATOR_LABELS) {
		Dictionary parameters;
		parameters["operator"] = Variant::get_operator_name(row.op);
		entries.push_back({ in_kind.name, in_kind.category, row.label, parameters });
	}
	return entries;
}

bool is_combining(const GraphStepKind &in_kind) {
	for (const char *name : COMBINING_KINDS) {
		if (StringName(in_kind.name) == StringName(name)) {
			return true;
		}
	}
	return false;
}

// The inspector shows only the parameters a step holds, so a step starts with an empty name in
// each parameter that holds one.
Dictionary named_parameters(const GraphStepKind &in_kind) {
	Dictionary named;
	for (int i = 0; i < in_kind.names.count; i++) {
		named[in_kind.names.items[i].key] = String();
	}
	return named;
}

Vector<GraphStepEntry> variable_entries(const GraphStepKind &in_kind) {
	const Dictionary named = named_parameters(in_kind);
	Vector<GraphStepEntry> entries = { { in_kind.name, in_kind.category, title(in_kind.name), named } };
	if (!is_combining(in_kind)) {
		return entries;
	}
	for (const char *symbol : COMBINING_SYMBOLS) {
		Dictionary parameters = named.duplicate();
		parameters["operator"] = symbol;
		entries.push_back({ in_kind.name, in_kind.category, vformat("%s %s=", title(in_kind.name), symbol), parameters });
	}
	return entries;
}

Vector<GraphStepEntry> kind_entries(const GraphStepKind &in_kind) {
	if (StringName(in_kind.name) == StringName("operator")) {
		return operator_entries(in_kind);
	}
	// Every step of this category names a variable or a local.
	if (String(in_kind.category) == "Variables") {
		return variable_entries(in_kind);
	}
	return { { in_kind.name, in_kind.category, title(in_kind.name), named_parameters(in_kind) } };
}

Vector<GraphStepEntry> table_entries(const Matcher &in_matcher) {
	Vector<GraphStepEntry> found;
	for (int i = 0; i < GraphStepKinds::get_kind_count(); i++) {
		const GraphStepKind &kind = GraphStepKinds::get_kind(i);
		// A start step comes with its function or signal. A derived kind comes from the engine scan,
		// unless it has its ports with no parameters at all.
		if (kind.is_start() || !GraphStepKinds::get_ports_problem(kind, Dictionary()).is_empty()) {
			continue;
		}
		for (const GraphStepEntry &entry : kind_entries(kind)) {
			if (in_matcher.get_rank(entry.group, entry.label) >= 0 && in_matcher.fits(entry)) {
				found.push_back(entry);
			}
		}
	}
	return found;
}

} // namespace

Vector<GraphStepEntry> GraphStepCatalogue::find(const String &in_text, const GraphWireFilter &in_filter) {
	const Matcher matcher(in_text, in_filter);
	Vector<GraphStepEntry> found = table_entries(matcher);
	if (matcher.has_text()) {
		found.append_array(Scan(matcher).run());
	}
	return found;
}

Vector<GraphStepEntry> GraphStepCatalogue::find_overrides(const StringName &in_class) {
	Vector<GraphStepEntry> found;
	for (StringName name = in_class; name != StringName(); name = ClassRegistry::get_parent_class(name)) {
		List<MethodInfo> methods;
		ClassRegistry::get_method_list(name, &methods, true);
		for (const MethodInfo &info : methods) {
			if (!(info.flags & METHOD_FLAG_VIRTUAL) || !info.name.begins_with("_")) {
				continue;
			}
			Dictionary parameters;
			parameters["arguments"] = GraphSignatures::typed_list_to_array(override_arguments(info));
			if (info.return_val.type != Variant::NIL) {
				parameters["returns"] = int(info.return_val.type);
			}
			found.push_back({ "event", name, String(info.name), parameters });
		}
	}
	return found;
}
