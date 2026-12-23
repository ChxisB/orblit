/**************************************************************************/
/*  connection_rules.cpp                                                  */

#include "connection_rules.h"

#include "core/object/class_registry.h"
#include "core/object/script_language.h"
#include "core/string/char_utils.h"
#include "scene/stage/entity.h"

namespace connection_rules {

// Keeps what may appear inside an identifier. Spaces separate words, so they stay as underscores.
static String _identifier_characters(const String &in_text) {
	String kept;
	for (int i = 0; i < in_text.length(); i++) {
		const char32_t character = in_text[i];
		if (is_unicode_identifier_continue(character)) {
			kept += character;
		} else if (character == ' ') {
			kept += '_';
		}
	}
	return kept;
}

static void _add_casings(Dictionary &out_substitutions, const char *const (&in_keys)[4], const String &in_value) {
	out_substitutions[in_keys[0]] = in_value.to_pascal_case();
	out_substitutions[in_keys[1]] = in_value.to_camel_case();
	out_substitutions[in_keys[2]] = in_value.to_snake_case();
	out_substitutions[in_keys[3]] = in_value.to_kebab_case();
}

String callback_name(const String &in_node_name, const String &in_signal_name, const String &in_pattern) {
	static constexpr const char *NODE_KEYS[4] = { "NodeName", "nodeName", "node_name", "node-name" };
	static constexpr const char *SIGNAL_KEYS[4] = { "SignalName", "signalName", "signal_name", "signal-name" };

	Dictionary substitutions;
	// A digit may open the node name because the pattern usually puts text before it.
	_add_casings(substitutions, NODE_KEYS, _identifier_characters(in_node_name));
	_add_casings(substitutions, SIGNAL_KEYS, in_signal_name);
	const String filled = in_pattern.format(substitutions);

	// A pattern that opens with the node name can still begin with that digit.
	int start = 0;
	while (start < filled.length() && !is_unicode_identifier_start(filled[start])) {
		start++;
	}
	return filled.substr(start);
}

String method_name_in(const String &in_field_text) {
	const int parenthesis = in_field_text.find_char('(');
	return parenthesis < 0 ? in_field_text : in_field_text.left(parenthesis).strip_edges();
}

// Script paths are not type names a reader can use.
static bool _names_a_type(const String &in_hint) {
	return !in_hint.is_empty() && !in_hint.begins_with("res://");
}

static String _int_type_name(const PropertyInfo &in_argument) {
	const bool is_enum = (in_argument.usage & PROPERTY_USAGE_CLASS_IS_ENUM) && in_argument.class_name != StringName();
	return is_enum && !String(in_argument.class_name).begins_with("res://") ? String(in_argument.class_name) : String("int");
}

static String _array_type_name(const PropertyInfo &in_argument) {
	const bool typed = in_argument.hint == PROPERTY_HINT_ARRAY_TYPE && _names_a_type(in_argument.hint_string);
	return typed ? "Array[" + in_argument.hint_string + "]" : String("Array");
}

static String _dictionary_type_name(const PropertyInfo &in_argument) {
	const String plain = "Dictionary";
	if (in_argument.hint != PROPERTY_HINT_DICTIONARY_TYPE || in_argument.hint_string.is_empty()) {
		return plain;
	}
	const String key = in_argument.hint_string.get_slicec(';', 0);
	const String value = in_argument.hint_string.get_slicec(';', 1);
	const String key_type = _names_a_type(key) ? key : String("Variant");
	const String value_type = _names_a_type(value) ? value : String("Variant");
	if (key_type == "Variant" && value_type == "Variant") {
		return plain;
	}
	return plain + "[" + key_type + ", " + value_type + "]";
}

static String _argument_type_name(const PropertyInfo &in_argument) {
	switch (in_argument.type) {
		case Variant::NIL:
			return "Variant";
		case Variant::INT:
			return _int_type_name(in_argument);
		case Variant::ARRAY:
			return _array_type_name(in_argument);
		case Variant::DICTIONARY:
			return _dictionary_type_name(in_argument);
		case Variant::OBJECT:
			return in_argument.class_name != StringName() ? String(in_argument.class_name) : String("Object");
		default:
			return Variant::get_type_name(in_argument.type);
	}
}

String signature(const MethodInfo &in_method, PackedStringArray *out_arguments) {
	PackedStringArray arguments;
	for (int i = 0; i < in_method.arguments.size(); i++) {
		const PropertyInfo &argument = in_method.arguments[i];
		const String name = argument.name.is_empty() ? "arg" + itos(i) : argument.name;
		arguments.push_back(name + ": " + _argument_type_name(argument));
	}
	if (out_arguments) {
		out_arguments->append_array(arguments);
	}
	if (in_method.flags & METHOD_FLAG_VARARG) {
		arguments.push_back("...");
	}
	return in_method.name + "(" + String(", ").join(arguments) + ")";
}

Vector<DeliveredArgument> delivered_arguments(const MethodInfo &in_signal, int in_unbinds, const Vector<Variant> &in_binds) {
	Vector<DeliveredArgument> delivered;
	for (int i = 0; i < in_signal.arguments.size() - in_unbinds; i++) {
		const PropertyInfo &argument = in_signal.arguments[i];
		delivered.push_back({ argument.type, argument.class_name });
	}
	for (const Variant &bound : in_binds) {
		delivered.push_back({ bound.get_type(), StringName() });
	}
	return delivered;
}

static bool _takes_count(const MethodInfo &in_method, int in_count) {
	const int required = in_method.arguments.size() - in_method.default_arguments.size();
	const bool unlimited = in_method.flags & METHOD_FLAG_VARARG;
	return in_count >= required && (unlimited || in_count <= in_method.arguments.size());
}

static bool _takes_value(const PropertyInfo &in_parameter, const DeliveredArgument &in_value) {
	const Variant::Type wanted = in_parameter.type;
	if (in_value.type == Variant::NIL || wanted == Variant::NIL) {
		return true;
	}
	if (in_value.type != wanted) {
		return false;
	}
	return wanted != Variant::OBJECT || ClassRegistry::is_parent_class(in_value.class_name, in_parameter.class_name);
}

bool MethodFilter::accepts(const MethodInfo &in_method) const {
	// Inline setters and getters are listed as "@name". Those names are internal and not valid identifiers.
	if (in_method.name.begins_with("@")) {
		return false;
	}
	if (!search.is_empty() && !in_method.name.containsn(search)) {
		return false;
	}
	if (!match_arguments) {
		return true;
	}
	if (!_takes_count(in_method, delivered.size())) {
		return false;
	}
	for (int i = 0; i < delivered.size() && i < in_method.arguments.size(); i++) {
		if (!_takes_value(in_method.arguments[i], delivered[i])) {
			return false;
		}
	}
	return true;
}

List<MethodInfo> MethodFilter::apply(const List<MethodInfo> &in_methods) const {
	List<MethodInfo> accepted;
	for (const MethodInfo &method : in_methods) {
		if (accepts(method)) {
			accepted.push_back(method);
		}
	}
	return accepted;
}

static String _bind_list(const Vector<Variant> &in_binds) {
	PackedStringArray values;
	for (const Variant &bound : in_binds) {
		values.push_back(bound.operator String());
	}
	return " binds(" + String(", ").join(values) + ")";
}

String connection_label(const String &in_target_path, const SignalConnectionData &in_connection) {
	String label = in_target_path + " :: " + String(in_connection.method) + "()";
	if (in_connection.flags & Object::CONNECT_DEFERRED) {
		label += " (deferred)";
	}
	if (in_connection.flags & Object::CONNECT_ONE_SHOT) {
		label += " (one-shot)";
	}
	if (in_connection.unbinds > 0) {
		label += " unbinds(" + itos(in_connection.unbinds) + ")";
	}
	// Unbinding does not drop the appended source, so it reads between unbinds and binds, in call order.
	if (in_connection.flags & Object::CONNECT_APPEND_SOURCE_OBJECT) {
		label += " (source)";
	}
	if (!in_connection.binds.is_empty()) {
		label += _bind_list(in_connection.binds);
	}
	return label;
}

// The furthest base script that still declares the signal, without a gap on the way.
static String _declaring_script_name(Ref<Script> in_script, const StringName &in_signal) {
	for (Ref<Script> base = in_script->get_base_script(); base.is_valid() && base->has_script_signal(in_signal); base = base->get_base_script()) {
		in_script = base;
	}
	return in_script->get_global_name();
}

String declaring_class_name(const Object &in_source, const StringName &in_signal) {
	const Ref<Script> script = in_source.get_script();
	if (script.is_valid() && script->has_script_signal(in_signal)) {
		return _declaring_script_name(script, in_signal);
	}
	String class_name = in_source.get_class();
	while (!class_name.is_empty() && !ClassRegistry::has_signal(class_name, in_signal, true)) {
		class_name = ClassRegistry::get_parent_class(class_name);
	}
	return class_name;
}

static Entity *_search_scripted(const Entity *in_scene_root, Entity *in_node) {
	// Nodes inside instanced scenes belong to those scenes and are skipped with their children.
	if (in_node != in_scene_root && in_node->get_owner() != in_scene_root) {
		return nullptr;
	}
	if (!in_node->get_script().is_null()) {
		return in_node;
	}
	for (int i = 0; i < in_node->get_child_count(); i++) {
		if (Entity *found = _search_scripted(in_scene_root, in_node->get_child(i))) {
			return found;
		}
	}
	return nullptr;
}

Entity *first_scripted_node(Entity *in_scene_root) {
	return in_scene_root ? _search_scripted(in_scene_root, in_scene_root) : nullptr;
}

} // namespace connection_rules
