/**************************************************************************/
/*  test_class_registry.cpp                                               */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_class_registry)

#include "core/config/engine.h"
#include "core/core_constants.h"
#include "core/object/class_descriptor.h"
#include "core/object/class_registry.h"
#include "core/object/method_bind_common.h"
#include "core/object/ref_counted.h"

namespace TestClassRegistry {

using Violations = Vector<String>;

// A type as the bindings spell it. Enums are marked because the rules treat
// an enum without bound constants as an int.
struct TypeName {
	StringName name;
	bool is_enum = false;
};

struct ParameterEntry {
	String name;
	TypeName type;
	int position = 0;
	bool has_default = false;
	Variant default_value;
};

struct PropertyEntry {
	StringName name;
	// A read-only property has no setter name and a write-only one has no
	// getter name.
	StringName getter;
	StringName setter;
	int index = -1;
};

struct MethodEntry {
	StringName name;
	TypeName return_type;
	Vector<ParameterEntry> parameters;
};

struct SignalEntry {
	StringName name;
	Vector<ParameterEntry> parameters;
};

struct ClassEntry {
	StringName name;
	StringName base;
	ClassRegistry::APIType api = ClassRegistry::API_NONE;
	bool is_singleton = false;
	bool is_instantiable = false;
	Vector<PropertyEntry> properties;
	Vector<MethodEntry> methods;
	Vector<SignalEntry> signal_entries;

	const PropertyEntry *find_property(const StringName &in_name) const {
		for (const PropertyEntry &property : properties) {
			if (property.name == in_name) {
				return &property;
			}
		}
		return nullptr;
	}

	const MethodEntry *find_method(const StringName &in_name) const {
		for (const MethodEntry &method : methods) {
			if (method.name == in_name) {
				return &method;
			}
		}
		return nullptr;
	}
};

// Type names the rules compare against. They are built once because the
// checks compare them for every parameter of every method.
struct KnownTypes {
	StringName variant = StringName("Variant");
	StringName object = StringName("Object");
	StringName ref_counted = StringName("RefCounted");
	StringName integer = StringName("int");
	StringName none = StringName("void");
	StringName vararg_stub = StringName("@VarArg@");
};

// Object is left out because a null default for it is checked against the
// exposed classes.
bool accepts_null_default(const StringName &in_type_name) {
	static const char *const NULLABLE_TYPES[] = {
		"String", "StringName", "EntityPath",
		"Array", "Dictionary", "Callable", "Signal",
		"PackedByteArray", "PackedInt32Array", "PackedInt64Array",
		"PackedFloat32Array", "PackedFloat64Array", "PackedStringArray",
		"PackedVector2Array", "PackedVector3Array", "PackedVector4Array",
		"PackedColorArray"
	};
	for (const char *candidate : NULLABLE_TYPES) {
		if (in_type_name == candidate) {
			return true;
		}
	}
	return false;
}

// Everything the rules need to know about the exposed API.
struct Catalog {
	KnownTypes known;
	HashMap<StringName, ClassEntry> classes;
	HashSet<StringName> builtin_types;
	HashSet<StringName> enum_types;
	Vector<String> build_problems;
	int constant_count = 0;

	const ClassEntry *find_class(const StringName &in_name) const {
		HashMap<StringName, ClassEntry>::ConstIterator found = classes.find(in_name);
		return found ? &found->value : nullptr;
	}

	bool is_singleton_type(const TypeName &in_type) const {
		const ClassEntry *used = find_class(in_type.name);
		return used && used->is_singleton;
	}

	bool knows_type(const TypeName &in_type) const {
		if (builtin_types.has(in_type.name)) {
			return true;
		}
		// An enum whose constants were never bound has no entry in
		// enum_types. It is accepted as an int.
		return in_type.is_enum && builtin_types.has(known.integer);
	}

	// Looks in the class and then in each of its bases.
	const MethodEntry *find_inherited_method(const ClassEntry &in_start, const StringName &in_name) const {
		if (in_name == StringName()) {
			return nullptr;
		}
		for (const ClassEntry *entry = &in_start; entry; entry = find_class(entry->base)) {
			const MethodEntry *method = entry->find_method(in_name);
			if (method) {
				return method;
			}
		}
		return nullptr;
	}
};

// Where a rule applies, for the text of a violation. The text is built
// only when a rule is broken.
struct Site {
	const ClassEntry &owner;
	const char *role;
	const StringName &member;
	const ParameterEntry *parameter = nullptr;

	String describe() const {
		const String base = vformat("%s '%s.%s'", role, owner.name, member);
		if (!parameter) {
			return base;
		}
		return vformat("parameter %d '%s' of %s", parameter->position, parameter->name, base);
	}
};

// Describing the registered API

bool is_enum_info(const PropertyInfo &in_info) {
	return in_info.type == Variant::INT && (in_info.usage & (PROPERTY_USAGE_CLASS_IS_ENUM | PROPERTY_USAGE_CLASS_IS_BITFIELD));
}

// Enums keep their qualified name, a class or a resource hint names a class,
// and a bare NIL stands for Variant. The size and sign of ints and floats
// are not told apart.
TypeName type_of(const KnownTypes &in_known, const PropertyInfo &in_info) {
	TypeName type;
	if (is_enum_info(in_info)) {
		type.name = in_info.class_name;
		type.is_enum = true;
	} else if (in_info.class_name != StringName()) {
		type.name = in_info.class_name;
	} else if (in_info.hint == PROPERTY_HINT_RESOURCE_TYPE) {
		type.name = in_info.hint_string;
	} else if (in_info.type == Variant::NIL) {
		type.name = in_known.variant;
	} else {
		type.name = Variant::get_type_name(in_info.type);
	}
	return type;
}

// A return value that is NIL without the variant flag returns nothing.
TypeName return_type_of(const KnownTypes &in_known, const PropertyInfo &in_info) {
	const bool is_bare_nil = in_info.type == Variant::NIL && in_info.class_name == StringName() && in_info.hint != PROPERTY_HINT_RESOURCE_TYPE;
	if (is_bare_nil && !(in_info.usage & PROPERTY_USAGE_NIL_IS_VARIANT)) {
		TypeName nothing;
		nothing.name = in_known.none;
		return nothing;
	}
	return type_of(in_known, in_info);
}

// Reference types have to say so with the resource hint. Without it the
// binding hands out a raw pointer.
bool returns_reference_without_hint(const KnownTypes &in_known, const PropertyInfo &in_info) {
	if (is_enum_info(in_info) || in_info.class_name == StringName()) {
		return false;
	}
	return in_info.hint != PROPERTY_HINT_RESOURCE_TYPE && ClassRegistry::is_parent_class(in_info.class_name, in_known.ref_counted);
}

// Defaults only exist for methods. A signal passes a null bind.
Vector<ParameterEntry> describe_parameters(const KnownTypes &in_known, const MethodInfo &in_info, const MethodBind *in_bind) {
	Vector<ParameterEntry> parameters;
	for (int64_t i = 0; i < in_info.arguments.size(); ++i) {
		const PropertyInfo &argument = in_info.arguments[i];
		ParameterEntry parameter;
		parameter.name = argument.name;
		parameter.position = i;
		parameter.type = type_of(in_known, argument);
		if (in_bind && in_bind->has_default_argument(i)) {
			parameter.has_default = true;
			parameter.default_value = in_bind->get_default_argument(i);
		}
		parameters.push_back(parameter);
	}
	return parameters;
}

// Object.free is registered in the virtual method list without the virtual
// flag, because it is called and never overridden. Its return type is taken
// to be void. Any other method like it only raises a warning.
TypeName describe_unflagged_virtual(Catalog &io_catalog, const ClassEntry &in_owner, const MethodInfo &in_info, const List<MethodInfo> &in_virtual_methods) {
	if (!in_virtual_methods.find(in_info)) {
		io_catalog.build_problems.push_back(vformat("Missing MethodBind for the non-virtual method '%s.%s'.", in_owner.name, in_info.name));
	}
	const bool is_object_free = in_owner.name == io_catalog.known.object && in_info.name == "free";
	WARN_MESSAGE(is_object_free, vformat("Unexpected virtual method without the virtual flag: '%s.%s'. Only Object.free was expected.", in_owner.name, in_info.name));

	TypeName nothing;
	nothing.name = io_catalog.known.none;
	return nothing;
}

ParameterEntry make_vararg_stub(const KnownTypes &in_known, int in_position) {
	ParameterEntry stub;
	stub.name = "@varargs@";
	stub.type.name = in_known.vararg_stub;
	stub.position = in_position;
	return stub;
}

MethodEntry describe_method(Catalog &io_catalog, const ClassEntry &in_owner, const MethodInfo &in_info, const List<MethodInfo> &in_virtual_methods) {
	MethodEntry method;
	method.name = in_info.name;
	if (!String(method.name).is_valid_ascii_identifier()) {
		io_catalog.build_problems.push_back(vformat("Method name is not a valid identifier: '%s.%s'.", in_owner.name, method.name));
	}

	const bool is_virtual = in_info.flags & METHOD_FLAG_VIRTUAL;
	const MethodBind *bind = is_virtual ? nullptr : ClassRegistry::get_method(in_owner.name, in_info.name);
	if (!bind && !is_virtual) {
		method.return_type = describe_unflagged_virtual(io_catalog, in_owner, in_info, in_virtual_methods);
	} else {
		method.return_type = return_type_of(io_catalog.known, in_info.return_val);
		if (!is_virtual && returns_reference_without_hint(io_catalog.known, in_info.return_val)) {
			io_catalog.build_problems.push_back(vformat("Method '%s.%s' returns a reference type but its hint is not PROPERTY_HINT_RESOURCE_TYPE.", in_owner.name, method.name));
		}
	}

	method.parameters = describe_parameters(io_catalog.known, in_info, bind);
	if (bind && bind->is_vararg()) {
		method.parameters.push_back(make_vararg_stub(io_catalog.known, method.parameters.size()));
	}
	if (in_owner.find_property(method.name)) {
		io_catalog.build_problems.push_back(vformat("Method name conflicts with a property: '%s.%s'.", in_owner.name, method.name));
	}
	if (is_virtual && String(method.name)[0] != '_') {
		io_catalog.build_problems.push_back(vformat("Virtual method '%s.%s' does not start with an underscore.", in_owner.name, method.name));
	}
	return method;
}

// Methods that start with an underscore are private to the bindings. Only
// virtual methods and property accessors stay part of the API.
bool belongs_to_api(const ClassEntry &in_owner, const MethodEntry &in_method, bool in_is_virtual) {
	if (in_is_virtual || String(in_method.name)[0] != '_') {
		return true;
	}
	for (const PropertyEntry &property : in_owner.properties) {
		if (property.getter == in_method.name || property.setter == in_method.name) {
			return true;
		}
	}
	return false;
}

void collect_methods(Catalog &io_catalog, ClassEntry &io_entry) {
	List<MethodInfo> virtual_methods;
	ClassRegistry::get_virtual_methods(io_entry.name, &virtual_methods, true);
	List<MethodInfo> registered;
	ClassRegistry::get_method_list(io_entry.name, &registered, true);
	registered.sort();

	for (const MethodInfo &info : registered) {
		if (info.name.is_empty()) {
			continue;
		}
		const MethodEntry method = describe_method(io_catalog, io_entry, info, virtual_methods);
		if (belongs_to_api(io_entry, method, info.flags & METHOD_FLAG_VIRTUAL)) {
			io_entry.methods.push_back(method);
		}
	}
}

// Group headers, category headers and array counters are layout hints for
// the inspector. They are not properties.
bool is_layout_entry(const PropertyInfo &in_info) {
	if (in_info.usage & (PROPERTY_USAGE_GROUP | PROPERTY_USAGE_SUBGROUP | PROPERTY_USAGE_CATEGORY)) {
		return true;
	}
	return in_info.type == Variant::NIL && (in_info.usage & PROPERTY_USAGE_ARRAY);
}

void collect_properties(Catalog &io_catalog, ClassEntry &io_entry) {
	List<PropertyInfo> registered;
	ClassRegistry::get_property_list(io_entry.name, &registered, true);

	for (const PropertyInfo &info : registered) {
		if (is_layout_entry(info)) {
			continue;
		}
		PropertyEntry property;
		property.name = info.name;
		property.setter = ClassRegistry::get_property_setter(io_entry.name, info.name);
		property.getter = ClassRegistry::get_property_getter(io_entry.name, info.name);

		bool is_valid = false;
		property.index = ClassRegistry::get_property_index(io_entry.name, info.name, &is_valid);
		if (!is_valid) {
			io_catalog.build_problems.push_back(vformat("Invalid property: '%s.%s'.", io_entry.name, info.name));
			continue;
		}
		io_entry.properties.push_back(property);
	}
}

void collect_signals(Catalog &io_catalog, ClassEntry &io_entry, const AHashMap<StringName, ClassDescriptor::Member> &in_members) {
	for (const KeyValue<StringName, ClassDescriptor::Member> &member : in_members) {
		if (member.value.type != ClassDescriptor::Member::Type::SIGNAL) {
			continue;
		}
		const MethodInfo &info = *member.value.payload.signal;
		SignalEntry entry;
		entry.name = info.name;
		entry.parameters = describe_parameters(io_catalog.known, info, nullptr);

		if (!String(entry.name).is_valid_ascii_identifier()) {
			io_catalog.build_problems.push_back(vformat("Signal name is not a valid identifier: '%s.%s'.", io_entry.name, entry.name));
		}
		if (io_entry.find_property(entry.name) || io_entry.find_method(entry.name)) {
			io_catalog.build_problems.push_back(vformat("Signal name conflicts with a property or method: '%s.%s'.", io_entry.name, entry.name));
		}
		io_entry.signal_entries.push_back(entry);
	}
}

// A constant has to be spelled without its scope and needs a value entry.
void check_constant_binding(Catalog &io_catalog, const AHashMap<StringName, ClassDescriptor::Member> &in_members, const String &in_scope, const String &in_name) {
	io_catalog.constant_count++;
	if (in_name.contains("::")) {
		io_catalog.build_problems.push_back(vformat("Constant name contains '::': '%s.%s'. The scope should be removed in the bindings.", in_scope, in_name));
	}
	if (!in_members.getptr(StringName(in_name))) {
		io_catalog.build_problems.push_back(vformat("Missing value for the constant '%s.%s'.", in_scope, in_name));
	}
}

void collect_enums_and_constants(Catalog &io_catalog, const ClassEntry &in_entry, const AHashMap<StringName, ClassDescriptor::Member> &in_members) {
	List<String> loose_constants;
	ClassRegistry::get_integer_constant_list(in_entry.name, &loose_constants, true);

	for (const KeyValue<StringName, ClassDescriptor::Member> &member : in_members) {
		if (member.value.type != ClassDescriptor::Member::Type::ENUM) {
			continue;
		}
		const String qualified = String(in_entry.name) + "." + String(member.key);
		for (const KeyValue<StringName, int64_t> &enum_case : member.value.payload.enum_info->values) {
			check_constant_binding(io_catalog, in_members, qualified, String(enum_case.key));
			loose_constants.erase(String(enum_case.key));
		}
		io_catalog.enum_types.insert(StringName(qualified));
	}

	for (const String &name : loose_constants) {
		check_constant_binding(io_catalog, in_members, String(in_entry.name), name);
	}
}

ClassEntry describe_class(Catalog &io_catalog, const StringName &in_name) {
	const ClassRegistry::ClassInfo *info = ClassRegistry::classes.getptr(in_name);

	ClassEntry entry;
	entry.name = in_name;
	entry.base = ClassRegistry::get_parent_class(in_name);
	entry.api = ClassRegistry::get_api_type(in_name);
	entry.is_singleton = Engine::get_singleton()->has_singleton(in_name);
	entry.is_instantiable = info->creation_func && !entry.is_singleton;

	collect_properties(io_catalog, entry);
	collect_methods(io_catalog, entry);
	const AHashMap<StringName, ClassDescriptor::Member> &members = info->class_descriptor->members(true);
	collect_signals(io_catalog, entry, members);
	collect_enums_and_constants(io_catalog, entry, members);
	return entry;
}

void add_exposed_classes(Catalog &io_catalog) {
	LocalVector<StringName> names;
	ClassRegistry::get_class_list(names);

	for (const StringName &name : names) {
		const bool is_part_of_api = ClassRegistry::get_api_type(name) != ClassRegistry::API_NONE;
		if (is_part_of_api && ClassRegistry::is_class_exposed(name) && ClassRegistry::is_class_enabled(name)) {
			io_catalog.classes.insert(name, describe_class(io_catalog, name));
		}
	}
}

void add_builtin_types(Catalog &io_catalog) {
	for (int i = 0; i < Variant::VARIANT_MAX; i++) {
		io_catalog.builtin_types.insert(StringName(Variant::get_type_name(Variant::Type(i))));
	}
	io_catalog.builtin_types.insert(io_catalog.known.variant);
	io_catalog.builtin_types.insert(io_catalog.known.vararg_stub);
	io_catalog.builtin_types.insert(io_catalog.known.none);
}

void add_global_enums(Catalog &io_catalog) {
	for (int i = 0; i < CoreConstants::get_global_constant_count(); i++) {
		const StringName enum_name = CoreConstants::get_global_constant_enum(i);
		if (enum_name != StringName()) {
			io_catalog.enum_types.insert(enum_name);
		}
	}

	for (int i = 0; i < Variant::VARIANT_MAX; i++) {
		const Variant::Type type = Variant::Type(i);
		if (type == Variant::OBJECT) {
			continue;
		}
		List<StringName> names;
		Variant::get_enums_for_type(type, &names);
		for (const StringName &name : names) {
			io_catalog.enum_types.insert(StringName(Variant::get_type_name(type) + "." + name));
		}
	}
}

Catalog build_catalog() {
	Catalog catalog;
	add_builtin_types(catalog);
	add_global_enums(catalog);
	add_exposed_classes(catalog);
	return catalog;
}

// Rules for default values

struct DefaultRule {
	Variant::Type kind;
	const char *accepted_types[3];
};

// Type names that may carry a default of each kind. A kind that is not
// listed only fits the type with its own name.
const DefaultRule DEFAULT_RULES[] = {
	{ Variant::BOOL, { "bool" } },
	{ Variant::INT, { "int", "float" } },
	{ Variant::FLOAT, { "float" } },
	{ Variant::STRING, { "String", "StringName", "EntityPath" } },
	{ Variant::STRING_NAME, { "String", "StringName", "EntityPath" } },
	{ Variant::VECTOR2I, { "Vector2", "Vector2i" } },
	{ Variant::RECT2I, { "Rect2", "Rect2i" } },
	{ Variant::VECTOR3I, { "Vector3", "Vector3i" } },
	{ Variant::VECTOR4I, { "Vector4", "Vector4i" } },
};

bool default_fits_type(const Catalog &in_catalog, const Variant &in_value, const TypeName &in_type) {
	if (in_type.name == in_catalog.known.variant) {
		return true;
	}
	const Variant::Type kind = in_value.get_type();
	if (kind == Variant::NIL) {
		return in_catalog.find_class(in_type.name) || accepts_null_default(in_type.name);
	}
	if (kind == Variant::OBJECT) {
		return in_catalog.find_class(in_type.name) != nullptr;
	}
	if (kind == Variant::INT && in_type.is_enum) {
		return true;
	}
	for (const DefaultRule &rule : DEFAULT_RULES) {
		if (rule.kind != kind) {
			continue;
		}
		for (const char *accepted : rule.accepted_types) {
			if (accepted && in_type.name == accepted) {
				return true;
			}
		}
		return false;
	}
	return in_type.name == Variant::get_type_name(kind);
}

// Containers, handles and objects can only default to an empty or null value.
bool needs_empty_default(Variant::Type in_kind) {
	static const Variant::Type EMPTY_ONLY[] = {
		Variant::OBJECT, Variant::CALLABLE, Variant::SIGNAL, Variant::RID,
		Variant::ARRAY, Variant::DICTIONARY,
		Variant::PACKED_BYTE_ARRAY, Variant::PACKED_INT32_ARRAY,
		Variant::PACKED_INT64_ARRAY, Variant::PACKED_FLOAT32_ARRAY,
		Variant::PACKED_FLOAT64_ARRAY, Variant::PACKED_STRING_ARRAY,
		Variant::PACKED_VECTOR2_ARRAY, Variant::PACKED_VECTOR3_ARRAY,
		Variant::PACKED_VECTOR4_ARRAY, Variant::PACKED_COLOR_ARRAY
	};
	for (Variant::Type kind : EMPTY_ONLY) {
		if (kind == in_kind) {
			return true;
		}
	}
	return false;
}

// Gives the reason a default is not allowed, or an empty string.
String find_default_problem(const Catalog &in_catalog, const Variant &in_value, const TypeName &in_type) {
	if (!default_fits_type(in_catalog, in_value, in_type)) {
		return vformat("A value of type %s cannot be a default for '%s'.", Variant::get_type_name(in_value.get_type()), in_type.name);
	}
	if (needs_empty_default(in_value.get_type()) && !in_value.is_zero()) {
		return "Defaults of this type must be empty or null.";
	}
	return String();
}

// Rules for the exposed API

void check_editor_dependency(const Site &in_site, const ClassEntry &in_used, Violations &out_violations) {
	if (in_site.owner.api == ClassRegistry::API_CORE && in_used.api == ClassRegistry::API_EDITOR) {
		out_violations.push_back(vformat("%s uses '%s' from the editor API. Core API cannot depend on the editor API.", in_site.describe(), in_used.name));
	}
}

// Return types, property types and parameter types all have to exist.
void check_type_use(const Catalog &in_catalog, const Site &in_site, const TypeName &in_type, Violations &out_violations) {
	const ClassEntry *used = in_catalog.find_class(in_type.name);
	if (used) {
		check_editor_dependency(in_site, *used, out_violations);
	} else if (!in_catalog.knows_type(in_type)) {
		out_violations.push_back(vformat("The type '%s' used by %s does not exist.", in_type.name, in_site.describe()));
	}
}

// A singleton cannot be stored in a property or passed as a parameter.
void check_value_type(const Catalog &in_catalog, const Site &in_site, const TypeName &in_type, Violations &out_violations) {
	if (in_catalog.is_singleton_type(in_type)) {
		out_violations.push_back(vformat("%s uses the singleton '%s' as a value type.", in_site.describe(), in_type.name));
	}
	check_type_use(in_catalog, in_site, in_type, out_violations);
}

#ifdef DEBUG_ENABLED
void check_parameter_name(const Site &in_site, const ParameterEntry &in_parameter, Violations &out_violations) {
	if (in_parameter.name.is_empty() || in_parameter.name.begins_with("_unnamed_arg")) {
		out_violations.push_back(vformat("%s has no name.", in_site.describe()));
	}
	if (in_parameter.name != "@varargs@" && !in_parameter.name.is_valid_ascii_identifier()) {
		out_violations.push_back(vformat("%s is not named with a valid identifier.", in_site.describe()));
	}
}
#endif // DEBUG_ENABLED

void check_parameter(const Catalog &in_catalog, const Site &in_site, const ParameterEntry &in_parameter, Violations &out_violations) {
#ifdef DEBUG_ENABLED
	check_parameter_name(in_site, in_parameter, out_violations);
#endif // DEBUG_ENABLED
	check_value_type(in_catalog, in_site, in_parameter.type, out_violations);

	if (!in_parameter.has_default) {
		return;
	}
	const String problem = find_default_problem(in_catalog, in_parameter.default_value, in_parameter.type);
	if (!problem.is_empty()) {
		out_violations.push_back(vformat("Invalid default value for %s. %s", in_site.describe(), problem));
	}
}

void check_parameters(const Catalog &in_catalog, const Site &in_owner_site, const Vector<ParameterEntry> &in_parameters, Violations &out_violations) {
	for (const ParameterEntry &parameter : in_parameters) {
		Site site = in_owner_site;
		site.parameter = &parameter;
		check_parameter(in_catalog, site, parameter, out_violations);
	}
}

void check_method(const Catalog &in_catalog, const ClassEntry &in_owner, const MethodEntry &in_method, Violations &out_violations) {
	const Site site{ in_owner, "method", in_method.name };
	if (in_method.return_type.name != StringName()) {
		check_type_use(in_catalog, site, in_method.return_type, out_violations);
	}
	check_parameters(in_catalog, site, in_method.parameters, out_violations);
}

void check_signal(const Catalog &in_catalog, const ClassEntry &in_owner, const SignalEntry &in_signal, Violations &out_violations) {
	const Site site{ in_owner, "signal", in_signal.name };
	check_parameters(in_catalog, site, in_signal.parameters, out_violations);
}

const ParameterEntry &last_parameter(const MethodEntry &in_method) {
	return in_method.parameters[in_method.parameters.size() - 1];
}

// The methods that read and write one property. Either may be missing.
struct Accessors {
	const MethodEntry *getter = nullptr;
	const MethodEntry *setter = nullptr;
};

bool check_accessor_arity(const Site &in_site, const MethodEntry &in_accessor, int in_expected, Violations &out_violations) {
	const int actual = in_accessor.parameters.size();
	if (actual == in_expected) {
		return true;
	}
	out_violations.push_back(vformat("The accessor '%s' of %s takes %d parameters. It must take %d.", in_accessor.name, in_site.describe(), actual, in_expected));
	return false;
}

// A getter takes the index if there is one. A setter takes it before the value.
bool check_accessor_arities(const Site &in_site, const Accessors &in_accessors, int in_index_count, Violations &out_violations) {
	const bool getter_fits = !in_accessors.getter || check_accessor_arity(in_site, *in_accessors.getter, in_index_count, out_violations);
	const bool setter_fits = !in_accessors.setter || check_accessor_arity(in_site, *in_accessors.setter, in_index_count + 1, out_violations);
	return getter_fits && setter_fits;
}

void check_property_type(const Catalog &in_catalog, const Site &in_site, const Accessors &in_accessors, Violations &out_violations) {
	if (in_accessors.getter && in_accessors.setter && in_accessors.getter->return_type.name != last_parameter(*in_accessors.setter).type.name) {
		out_violations.push_back(vformat("The getter of %s returns a different type than its setter takes.", in_site.describe()));
	}
	const TypeName &type = in_accessors.getter ? in_accessors.getter->return_type : last_parameter(*in_accessors.setter).type;
	check_value_type(in_catalog, in_site, type, out_violations);
}

// The index is an int or an enum.
void check_index_type(const Catalog &in_catalog, const Site &in_site, const MethodEntry &in_accessor, Violations &out_violations) {
	const StringName &index_type = in_accessor.parameters[0].type.name;
	if (index_type != in_catalog.known.integer && !in_catalog.enum_types.has(index_type)) {
		out_violations.push_back(vformat("The index parameter of '%s' for %s has type '%s'. It must be an int or an enum.", in_accessor.name, in_site.describe(), index_type));
	}
}

void check_property(const Catalog &in_catalog, const ClassEntry &in_owner, const PropertyEntry &in_property, Violations &out_violations) {
	const Site site{ in_owner, "property", in_property.name };
	const Accessors accessors{ in_catalog.find_inherited_method(in_owner, in_property.getter), in_catalog.find_inherited_method(in_owner, in_property.setter) };
	if (!accessors.getter && !accessors.setter) {
		out_violations.push_back(vformat("Neither the getter nor the setter of %s exists.", site.describe()));
		return;
	}

	const bool is_indexed = in_property.index != -1;
	if (!check_accessor_arities(site, accessors, is_indexed ? 1 : 0, out_violations)) {
		return;
	}
	check_property_type(in_catalog, site, accessors, out_violations);

	if (!is_indexed) {
		return;
	}
	for (const MethodEntry *accessor : { accessors.getter, accessors.setter }) {
		if (accessor) {
			check_index_type(in_catalog, site, *accessor, out_violations);
		}
	}
}

// Object is the one class without a base, and it is never a singleton.
void check_root_class(const KnownTypes &in_known, const ClassEntry &in_entry, Violations &out_violations) {
	if (in_entry.name != in_known.object) {
		out_violations.push_back(vformat("Class '%s' has no base class. Only Object may have none.", in_entry.name));
	}
	if (!in_entry.is_instantiable) {
		out_violations.push_back(vformat("The root class '%s' is not instantiable.", in_entry.name));
	}
	if (in_entry.api != ClassRegistry::API_CORE) {
		out_violations.push_back(vformat("The root class '%s' is not part of the core API.", in_entry.name));
	}
	if (in_entry.is_singleton) {
		out_violations.push_back(vformat("The root class '%s' is registered as a singleton.", in_entry.name));
	}
}

Violations check_class(const Catalog &in_catalog, const ClassEntry &in_entry) {
	Violations violations;
	if (in_entry.base == StringName()) {
		check_root_class(in_catalog.known, in_entry, violations);
	} else if (!in_catalog.classes.has(in_entry.base)) {
		violations.push_back(vformat("The base class '%s' of '%s' does not exist.", in_entry.base, in_entry.name));
	}

	for (const PropertyEntry &property : in_entry.properties) {
		check_property(in_catalog, in_entry, property, violations);
	}
	for (const MethodEntry &method : in_entry.methods) {
		check_method(in_catalog, in_entry, method, violations);
	}
	for (const SignalEntry &signal_entry : in_entry.signal_entries) {
		check_signal(in_catalog, in_entry, signal_entry, violations);
	}
	return violations;
}

Violations check_all_classes(const Catalog &in_catalog) {
	Violations violations;
	for (const KeyValue<StringName, ClassEntry> &item : in_catalog.classes) {
		violations.append_array(check_class(in_catalog, item.value));
	}
	return violations;
}

// A small hand written API for testing the rules themselves

ParameterEntry make_parameter(const char *in_name, const char *in_type, int in_position = 0) {
	ParameterEntry parameter;
	parameter.name = in_name;
	parameter.type.name = StringName(in_type);
	parameter.position = in_position;
	return parameter;
}

ParameterEntry with_default(ParameterEntry in_parameter, const Variant &in_value) {
	in_parameter.has_default = true;
	in_parameter.default_value = in_value;
	return in_parameter;
}

MethodEntry make_method(const char *in_name, const char *in_return_type, std::initializer_list<ParameterEntry> in_parameters = {}) {
	MethodEntry method;
	method.name = in_name;
	method.return_type.name = StringName(in_return_type);
	method.parameters = Vector<ParameterEntry>(in_parameters);
	return method;
}

PropertyEntry make_property(const char *in_name, const char *in_getter, const char *in_setter, int in_index) {
	PropertyEntry property;
	property.name = in_name;
	property.getter = in_getter;
	property.setter = in_setter;
	property.index = in_index;
	return property;
}

ClassEntry make_class(const char *in_name, const char *in_base, ClassRegistry::APIType in_api) {
	ClassEntry entry;
	entry.name = in_name;
	entry.base = in_base;
	entry.api = in_api;
	entry.is_instantiable = true;
	return entry;
}

ClassEntry make_widget_class() {
	ClassEntry widget = make_class("Widget", "Object", ClassRegistry::API_CORE);
	widget.properties.push_back(make_property("id", "get_id", "", -1));
	widget.properties.push_back(make_property("size", "get_size", "set_size", -1));
	widget.properties.push_back(make_property("slot", "get_slot", "set_slot", 0));

	ParameterEntry mode_index = make_parameter("index", "Widget.Mode");
	mode_index.type.is_enum = true;
	widget.methods.push_back(make_method("get_size", "int"));
	widget.methods.push_back(make_method("set_size", "void", { make_parameter("amount", "int") }));
	widget.methods.push_back(make_method("get_slot", "String", { mode_index }));
	widget.methods.push_back(make_method("set_slot", "void", { make_parameter("index", "int"), make_parameter("value", "String", 1) }));
	widget.methods.push_back(make_method("grow", "int", { with_default(make_parameter("amount", "int"), 1) }));
	widget.methods.push_back(make_method("fill", "void", { with_default(make_parameter("items", "Array"), Array()) }));

	SignalEntry resized;
	resized.name = "resized";
	resized.parameters.push_back(make_parameter("new_size", "Vector2i"));
	widget.signal_entries.push_back(resized);
	return widget;
}

Catalog make_sample_catalog() {
	Catalog catalog;
	add_builtin_types(catalog);
	catalog.enum_types.insert(StringName("Widget.Mode"));

	ClassEntry clock = make_class("Clock", "Object", ClassRegistry::API_CORE);
	clock.is_singleton = true;
	clock.is_instantiable = false;

	ClassEntry root = make_class("Object", "", ClassRegistry::API_CORE);
	root.methods.push_back(make_method("get_id", "int"));

	const ClassEntry classes[] = {
		root,
		make_widget_class(),
		make_class("EditorTool", "Object", ClassRegistry::API_EDITOR),
		clock,
	};
	for (const ClassEntry &entry : classes) {
		catalog.classes.insert(entry.name, entry);
	}
	return catalog;
}

ClassEntry &class_named(Catalog &io_catalog, const char *in_name) {
	return io_catalog.classes[StringName(in_name)];
}

MethodEntry &method_named(Catalog &io_catalog, const char *in_class, const char *in_method) {
	ClassEntry &entry = class_named(io_catalog, in_class);
	for (int64_t i = 0; i < entry.methods.size(); i++) {
		if (entry.methods[i].name == in_method) {
			return entry.methods.write[i];
		}
	}
	FAIL_CHECK("The sample catalog has no such method.");
	return entry.methods.write[0];
}

PropertyEntry &property_named(Catalog &io_catalog, const char *in_class, const char *in_property) {
	ClassEntry &entry = class_named(io_catalog, in_class);
	for (int64_t i = 0; i < entry.properties.size(); i++) {
		if (entry.properties[i].name == in_property) {
			return entry.properties.write[i];
		}
	}
	FAIL_CHECK("The sample catalog has no such property.");
	return entry.properties.write[0];
}

// Counts of what the collection found, to show that the checks did not run
// over an empty catalog.
struct ApiTotals {
	int methods = 0;
	int signals = 0;
	int properties = 0;
	int indexed_properties = 0;
	int defaults = 0;
};

ApiTotals count_api(const Catalog &in_catalog) {
	ApiTotals totals;
	for (const KeyValue<StringName, ClassEntry> &item : in_catalog.classes) {
		const ClassEntry &entry = item.value;
		totals.methods += entry.methods.size();
		totals.signals += entry.signal_entries.size();
		totals.properties += entry.properties.size();
		for (const PropertyEntry &property : entry.properties) {
			totals.indexed_properties += property.index != -1;
		}
		for (const MethodEntry &method : entry.methods) {
			for (const ParameterEntry &parameter : method.parameters) {
				totals.defaults += parameter.has_default;
			}
		}
	}
	return totals;
}

bool mentions(const Violations &in_violations, const char *in_text) {
	return String("\n").join(in_violations).contains(in_text);
}

// A new Variant that is not empty, for the defaults that must be empty.
Variant array_with_one_item() {
	Array items;
	items.push_back(1);
	return items;
}

Variant dictionary_with_one_item() {
	Dictionary items;
	items["key"] = 1;
	return items;
}

Variant bytes_with_one_item() {
	PackedByteArray bytes;
	bytes.push_back(7);
	return bytes;
}

} // namespace TestClassRegistry

using namespace TestClassRegistry;

TEST_SUITE("[ClassRegistry]") {
	TEST_CASE("[ClassRegistry] Every exposed class follows the binding rules") {
		const Catalog catalog = build_catalog();
		CHECK_MESSAGE(catalog.build_problems.is_empty(), String("\n").join(catalog.build_problems));

		for (const KeyValue<StringName, ClassEntry> &item : catalog.classes) {
			const Violations violations = check_class(catalog, item.value);
			CHECK_MESSAGE(violations.is_empty(), vformat("%s:\n%s", item.key, String("\n").join(violations)));
		}
	}

	TEST_CASE("[ClassRegistry] The collected catalog covers the registered API") {
		const Catalog catalog = build_catalog();

		const ClassEntry *object = catalog.find_class(catalog.known.object);
		REQUIRE_MESSAGE(object, "Object is not in the catalog.");
		CHECK(object->base == StringName());
		CHECK(object->is_instantiable);
		CHECK_FALSE(object->signal_entries.is_empty());

#ifdef DEBUG_ENABLED
		// Object.free is registered as virtual without the virtual flag. It
		// is read as a method that returns nothing. Only debug builds record it.
		const MethodEntry *free_method = object->find_method(StringName("free"));
		REQUIRE_MESSAGE(free_method, "Object.free is missing.");
		CHECK(free_method->return_type.name == catalog.known.none);
#endif // DEBUG_ENABLED

		// A method with a variable argument list ends in the stub parameter.
		const MethodEntry *emit = object->find_method(StringName("emit_signal"));
		REQUIRE_MESSAGE(emit, "Object.emit_signal is missing.");
		CHECK(last_parameter(*emit).name == "@varargs@");
		CHECK(last_parameter(*emit).type.name == catalog.known.vararg_stub);

		// The floors are about half of what the engine registers. They only
		// catch a collection that silently found almost nothing. A template can
		// be built with most of the engine left out, so only the editor checks them.
#ifdef TOOLS_ENABLED
		const ApiTotals totals = count_api(catalog);
		CHECK(catalog.classes.size() > 500);
		CHECK(totals.methods > 8000);
		CHECK(totals.signals > 300);
		CHECK(totals.properties > 2500);
		CHECK(totals.indexed_properties > 400);
		CHECK(totals.defaults > 800);
		CHECK(catalog.constant_count > 2500);
#endif // TOOLS_ENABLED
		CHECK(catalog.enum_types.has(StringName("Variant.Type")));
	}

	TEST_CASE("[ClassRegistry] Default values are checked against their type") {
		const Catalog catalog = make_sample_catalog();
		Object stand_in;
		const Variant filled_array = array_with_one_item();

		struct DefaultRow {
			const char *label;
			Variant value;
			const char *type_name;
			bool is_enum;
			bool is_allowed;
		};
		const DefaultRow rows[] = {
			{ "null for an exposed class", Variant(), "Widget", false, true },
			{ "null for the root class", Variant(), "Object", false, true },
			{ "null for a String", Variant(), "String", false, true },
			{ "null for PackedInt64Array", Variant(), "PackedInt64Array", false, true },
			{ "null for an int", Variant(), "int", false, false },
			{ "null for a Vector2", Variant(), "Vector2", false, false },
			{ "null for Variant", Variant(), "Variant", false, true },
			{ "bool for bool", true, "bool", false, true },
			{ "bool for int", true, "int", false, false },
			{ "int for int", 3, "int", false, true },
			{ "int for float", 3, "float", false, true },
			{ "int for bool", 3, "bool", false, false },
			{ "int for an enum", 3, "Widget.Mode", true, true },
			{ "int for a String", 3, "String", false, false },
			{ "float for float", 1.5, "float", false, true },
			{ "float for int", 1.5, "int", false, false },
			{ "String for String", String("text"), "String", false, true },
			{ "String for StringName", String("text"), "StringName", false, true },
			{ "String for EntityPath", String("text"), "EntityPath", false, true },
			{ "String for int", String("text"), "int", false, false },
			{ "StringName for String", StringName("name"), "String", false, true },
			{ "Vector2i for Vector2", Vector2i(1, 2), "Vector2", false, true },
			{ "Vector2i for Vector2i", Vector2i(1, 2), "Vector2i", false, true },
			{ "Vector2i for Vector3i", Vector2i(1, 2), "Vector3i", false, false },
			{ "Rect2i for Rect2", Rect2i(1, 2, 3, 4), "Rect2", false, true },
			{ "Vector3i for Vector3", Vector3i(1, 2, 3), "Vector3", false, true },
			{ "Vector4i for Vector4", Vector4i(1, 2, 3, 4), "Vector4", false, true },
			{ "Vector2 for Vector2", Vector2(1, 2), "Vector2", false, true },
			{ "Vector2 for Vector2i", Vector2(1, 2), "Vector2i", false, false },
			{ "empty Array", Array(), "Array", false, true },
			{ "filled Array", filled_array, "Array", false, false },
			{ "filled Array for Variant", filled_array, "Variant", false, false },
			{ "empty Dictionary", Dictionary(), "Dictionary", false, true },
			{ "filled Dictionary", dictionary_with_one_item(), "Dictionary", false, false },
			{ "empty bytes", PackedByteArray(), "PackedByteArray", false, true },
			{ "filled bytes", bytes_with_one_item(), "PackedByteArray", false, false },
			{ "empty bytes for another packed type", PackedByteArray(), "PackedInt32Array", false, false },
			{ "empty Callable", Callable(), "Callable", false, true },
			{ "empty RID", RID(), "RID", false, true },
			{ "null Object for an exposed class", (Object *)nullptr, "Widget", false, true },
			{ "null Object for an int", (Object *)nullptr, "int", false, false },
			{ "set Object", &stand_in, "Widget", false, false },
		};

		for (const DefaultRow &row : rows) {
			TypeName type;
			type.name = StringName(row.type_name);
			type.is_enum = row.is_enum;
			const String problem = find_default_problem(catalog, row.value, type);
			CHECK_MESSAGE(problem.is_empty() == row.is_allowed, vformat("%s. %s", row.label, problem));
		}
	}

	TEST_CASE("[ClassRegistry] A description without violations passes the checks") {
		Catalog catalog = make_sample_catalog();
		CHECK(check_all_classes(catalog).is_empty());

		// Editor classes may use each other. Only core may not use editor.
		class_named(catalog, "EditorTool").methods.push_back(make_method("pick", "void", { make_parameter("tool", "EditorTool") }));
		CHECK(check_all_classes(catalog).is_empty());

		// An enum with no bound constants is read as an int.
		MethodEntry &grow = method_named(catalog, "Widget", "grow");
		grow.parameters.write[0].type.name = StringName("Unbound.Mode");
		grow.parameters.write[0].type.is_enum = true;
		CHECK(check_all_classes(catalog).is_empty());
	}

	TEST_CASE("[ClassRegistry] Broken descriptions are reported") {
		struct Mutation {
			const char *label;
			void (*apply)(Catalog &);
			const char *expected_text;
		};
		const Mutation mutations[] = {
			{ "getter and setter disagree",
					[](Catalog &c) { method_named(c, "Widget", "set_size").parameters.write[0].type.name = StringName("String"); },
					"different type than its setter" },
			{ "no accessor exists",
					[](Catalog &c) {
						property_named(c, "Widget", "size").getter = StringName("gone");
						property_named(c, "Widget", "size").setter = StringName("gone");
					},
					"Neither the getter nor the setter of property 'Widget.size'" },
			{ "accessor missing from the base class",
					[](Catalog &c) { class_named(c, "Object").methods.clear(); },
					"Neither the getter nor the setter of property 'Widget.id'" },
			{ "setter takes an extra parameter",
					[](Catalog &c) { method_named(c, "Widget", "set_size").parameters.push_back(make_parameter("extra", "int", 1)); },
					"takes 2 parameters" },
			{ "index is a float",
					[](Catalog &c) { method_named(c, "Widget", "get_slot").parameters.write[0].type.name = StringName("float"); },
					"must be an int or an enum" },
			{ "unknown return type",
					[](Catalog &c) { method_named(c, "Widget", "grow").return_type.name = StringName("Missing"); },
					"'Missing' used by method 'Widget.grow'" },
			{ "unknown parameter type",
					[](Catalog &c) { method_named(c, "Widget", "fill").parameters.write[0].type.name = StringName("Missing"); },
					"'Missing' used by parameter 0 'items' of method 'Widget.fill'" },
			{ "default of the wrong type",
					[](Catalog &c) { method_named(c, "Widget", "grow").parameters.write[0].default_value = String("one"); },
					"cannot be a default for 'int'" },
			{ "default that is not empty",
					[](Catalog &c) { method_named(c, "Widget", "fill").parameters.write[0].default_value = array_with_one_item(); },
					"must be empty or null" },
			{ "core method returns an editor class",
					[](Catalog &c) { method_named(c, "Widget", "grow").return_type.name = StringName("EditorTool"); },
					"cannot depend on the editor API" },
			{ "core method takes an editor class",
					[](Catalog &c) { method_named(c, "Widget", "fill").parameters.write[0].type.name = StringName("EditorTool"); },
					"cannot depend on the editor API" },
			{ "singleton as a parameter",
					[](Catalog &c) { method_named(c, "Widget", "fill").parameters.write[0].type.name = StringName("Clock"); },
					"uses the singleton 'Clock'" },
			{ "singleton as a property type",
					[](Catalog &c) {
						method_named(c, "Widget", "get_size").return_type.name = StringName("Clock");
						method_named(c, "Widget", "set_size").parameters.write[0].type.name = StringName("Clock");
					},
					"property 'Widget.size' uses the singleton 'Clock'" },
			{ "unknown signal parameter type",
					[](Catalog &c) { class_named(c, "Widget").signal_entries.write[0].parameters.write[0].type.name = StringName("Missing"); },
					"signal 'Widget.resized'" },
			{ "base class does not exist",
					[](Catalog &c) { class_named(c, "Widget").base = StringName("Nowhere"); },
					"The base class 'Nowhere'" },
			{ "root class is not instantiable",
					[](Catalog &c) { class_named(c, "Object").is_instantiable = false; },
					"is not instantiable" },
			{ "root class is in the editor API",
					[](Catalog &c) { class_named(c, "Object").api = ClassRegistry::API_EDITOR; },
					"not part of the core API" },
			{ "root class is a singleton",
					[](Catalog &c) { class_named(c, "Object").is_singleton = true; },
					"registered as a singleton" },
			{ "a second class has no base",
					[](Catalog &c) { class_named(c, "EditorTool").base = StringName(); },
					"Only Object may have none" },
		};

		for (const Mutation &mutation : mutations) {
			Catalog catalog = make_sample_catalog();
			mutation.apply(catalog);
			const Violations violations = check_all_classes(catalog);
			CHECK_MESSAGE(mentions(violations, mutation.expected_text), vformat("%s. Found:\n%s", mutation.label, String("\n").join(violations)));
		}
	}

#ifdef DEBUG_ENABLED
	TEST_CASE("[ClassRegistry] Parameter names are checked") {
		Catalog catalog = make_sample_catalog();
		ParameterEntry &parameter = method_named(catalog, "Widget", "grow").parameters.write[0];

		parameter.name = "";
		CHECK(mentions(check_all_classes(catalog), "has no name"));

		parameter.name = "_unnamed_arg0";
		CHECK(mentions(check_all_classes(catalog), "has no name"));

		parameter.name = "two words";
		CHECK(mentions(check_all_classes(catalog), "valid identifier"));

		parameter.name = "@varargs@";
		CHECK(check_all_classes(catalog).is_empty());
	}
#endif // DEBUG_ENABLED

	TEST_CASE("[ClassDescriptor] Releasing default arguments lets go of their objects") {
		Ref<RefCounted> probe;
		probe.instantiate();
		CHECK(probe->get_reference_count() == 1);

		ClassDescriptor descriptor(nullptr, StringName("DefaultArgumentProbe"));
		descriptor.initialize();

		MethodInfo signal_info("probed");
		signal_info.default_arguments.push_back(probe);
		descriptor.add_signal(std::move(signal_info));

		MethodBind *bind = create_method_bind(&Object::set_meta);
		bind->set_name(StringName("probe"));
		bind->set_default_arguments(Vector<Variant>{ probe });
		descriptor.bind_method(bind);
		CHECK(probe->get_reference_count() == 3);

		descriptor.release_default_arguments();
		CHECK(probe->get_reference_count() == 1);
		CHECK(bind->get_default_argument_count() == 0);
	}
}
