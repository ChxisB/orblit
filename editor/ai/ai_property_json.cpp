/**************************************************************************/
/*  ai_property_json.cpp                                                  */

#include "ai_property_json.h"

#include "core/io/resource_loader.h"
#include "core/object/class_registry.h"
#include "core/variant/variant_parser.h"
#include "editor/ai/ai_path.h"

namespace AiPropertyJson {

namespace {

bool _is_number(const Variant &in_value) {
	return in_value.get_type() == Variant::INT || in_value.get_type() == Variant::FLOAT;
}

// The parts as numbers, or an empty array when the JSON is not an array of that many numbers.
Vector<double> _get_parts(const Variant &in_json, int in_count) {
	Vector<double> parts;
	if (in_json.get_type() != Variant::ARRAY) {
		return parts;
	}
	const Array array = in_json;
	if (array.size() != in_count) {
		return parts;
	}
	for (const Variant &part : array) {
		if (!_is_number(part)) {
			return Vector<double>();
		}
		parts.push_back(part);
	}
	return parts;
}

bool _is_resource(const PropertyInfo &in_info) {
	return in_info.type == Variant::OBJECT && in_info.hint == PROPERTY_HINT_RESOURCE_TYPE;
}

bool _is_vector_type(Variant::Type in_type_arg) {
	return in_type_arg == Variant::VECTOR2 || in_type_arg == Variant::VECTOR2I || in_type_arg == Variant::VECTOR3 || in_type_arg == Variant::VECTOR3I || in_type_arg == Variant::VECTOR4 || in_type_arg == Variant::COLOR;
}

bool _is_scalar_type(Variant::Type in_type_arg) {
	return in_type_arg == Variant::BOOL || in_type_arg == Variant::INT || in_type_arg == Variant::FLOAT || in_type_arg == Variant::STRING || in_type_arg == Variant::STRING_NAME || in_type_arg == Variant::ENTITY_PATH;
}

// The kinds written in the engine's text form. The packed arrays are the last of the types.
bool _is_text_type(Variant::Type in_type_arg) {
	switch (in_type_arg) {
		case Variant::RECT2:
		case Variant::RECT2I:
		case Variant::TRANSFORM2D:
		case Variant::PLANE:
		case Variant::QUATERNION:
		case Variant::AABB:
		case Variant::BASIS:
		case Variant::TRANSFORM3D:
		case Variant::PROJECTION:
		case Variant::DICTIONARY:
		case Variant::ARRAY:
			return true;
		default:
			return in_type_arg >= Variant::PACKED_BYTE_ARRAY && in_type_arg < Variant::VARIANT_MAX;
	}
}

String _get_text_example(Variant::Type in_type_arg) {
	Variant empty;
	Callable::CallError error;
	Variant::construct(in_type_arg, empty, nullptr, 0, error);
	return vformat("a string such as \"%s\"", empty.get_construct_string());
}

String _get_takes(Variant::Type in_type_arg) {
	switch (in_type_arg) {
		case Variant::BOOL:
			return "true or false";
		case Variant::INT:
			return "a whole number";
		case Variant::FLOAT:
			return "a number";
		case Variant::VECTOR2:
		case Variant::VECTOR2I:
			return "an array [x, y]";
		case Variant::VECTOR3:
		case Variant::VECTOR3I:
			return "an array [x, y, z]";
		case Variant::VECTOR4:
			return "an array [x, y, z, w]";
		case Variant::COLOR:
			return "an array [r, g, b, a] of four numbers";
		default:
			return _is_text_type(in_type_arg) ? _get_text_example(in_type_arg) : String("a string");
	}
}

int _get_part_count(Variant::Type in_type_arg) {
	if (in_type_arg == Variant::COLOR || in_type_arg == Variant::VECTOR4) {
		return 4;
	}
	return in_type_arg == Variant::VECTOR3 || in_type_arg == Variant::VECTOR3I ? 3 : 2;
}

// Null when the JSON does not fit the type.
Variant _parse_scalar(Variant::Type in_type_arg, const Variant &in_json) {
	const Variant::Type given = in_json.get_type();
	if (in_type_arg == Variant::BOOL && given == Variant::BOOL) {
		return in_json;
	}
	if (in_type_arg == Variant::INT && _is_number(in_json) && Math::floor(double(in_json)) == double(in_json)) {
		return int64_t(in_json);
	}
	if (in_type_arg == Variant::FLOAT && _is_number(in_json)) {
		return double(in_json);
	}
	if (given != Variant::STRING) {
		return Variant();
	}
	if (in_type_arg == Variant::STRING) {
		return in_json;
	}
	if (in_type_arg == Variant::STRING_NAME) {
		return StringName(String(in_json));
	}
	return in_type_arg == Variant::ENTITY_PATH ? Variant(EntityPath(String(in_json))) : Variant();
}

Variant _parse_vector(Variant::Type in_type_arg, const Variant &in_json) {
	const Vector<double> parts = _get_parts(in_json, _get_part_count(in_type_arg));
	if (parts.is_empty()) {
		return Variant();
	}
	switch (in_type_arg) {
		case Variant::VECTOR2:
			return Vector2(parts[0], parts[1]);
		case Variant::VECTOR2I:
			return Vector2i(int(parts[0]), int(parts[1]));
		case Variant::VECTOR3:
			return Vector3(parts[0], parts[1], parts[2]);
		case Variant::VECTOR3I:
			return Vector3i(int(parts[0]), int(parts[1]), int(parts[2]));
		case Variant::VECTOR4:
			return Vector4(parts[0], parts[1], parts[2], parts[3]);
		default:
			return Color(parts[0], parts[1], parts[2], parts[3]);
	}
}

Variant _parse_text(Variant::Type in_type_arg, const Variant &in_json) {
	// A list and a map may also come as the JSON they look like.
	if (in_json.get_type() == in_type_arg) {
		return in_json;
	}
	if (in_json.get_type() != Variant::STRING) {
		return Variant();
	}
	const String text = in_json;
	// The text form can build any object and load any file, so neither word reaches the parser.
	if (text.contains("Object") || text.contains("Resource")) {
		return Variant();
	}
	VariantParser::StreamString stream;
	stream.s = text;
	Variant value;
	String error;
	int line = 0;
	if (VariantParser::parse(&stream, value, error, line) != OK || value.get_type() != in_type_arg) {
		return Variant();
	}
	return value;
}

Variant _parse_plain(Variant::Type in_type_arg, const Variant &in_json) {
	if (_is_vector_type(in_type_arg)) {
		return _parse_vector(in_type_arg, in_json);
	}
	return _is_text_type(in_type_arg) ? _parse_text(in_type_arg, in_json) : _parse_scalar(in_type_arg, in_json);
}

// A hint names classes, and a class after "-" is left out. A hint can name a class from a script, which the registry
// does not know, and then anything goes in.
bool _is_allowed(const String &in_hint, const StringName &in_class) {
	bool known = false;
	bool allowed = false;
	for (const String &word : in_hint.split(",", false)) {
		const bool excluded = word.begins_with("-");
		const String name = excluded ? word.substr(1) : word;
		if (!ClassRegistry::class_exists(name)) {
			continue;
		}
		const bool matches = ClassRegistry::is_parent_class(in_class, name);
		if (excluded && matches) {
			return false;
		}
		known = known || !excluded;
		allowed = allowed || (!excluded && matches);
	}
	return allowed || !known;
}

Variant _load_resource(const String &in_hint, const String &in_path, String &out_problem) {
	out_problem = AiPath::get_problem(in_path);
	if (!out_problem.is_empty()) {
		return Variant();
	}
	if (!ResourceLoader::exists(in_path)) {
		out_problem = vformat("There is no resource at %s.", in_path);
		return Variant();
	}
	const Ref<Resource> resource = ResourceLoader::load(in_path);
	if (resource.is_null() || !_is_allowed(in_hint, resource->get_class_name())) {
		out_problem = vformat("%s is not a %s.", in_path, in_hint);
		return Variant();
	}
	return resource;
}

Variant _make_resource(const String &in_hint, const Dictionary &in_spec, String &out_problem) {
	const StringName type = String(in_spec.get("class", String()));
	if (!ClassRegistry::class_exists(type) || !ClassRegistry::is_parent_class(type, "Resource") || !ClassRegistry::can_instantiate(type) || !_is_allowed(in_hint, type)) {
		out_problem = vformat("\"%s\" is not a class of %s that can be made.", String(type), in_hint);
		return Variant();
	}
	const Ref<Resource> resource = Object::cast_to<Resource>(ClassRegistry::instantiate(type));
	out_problem = set_values(resource.ptr(), in_spec.get("properties", Dictionary()));
	return out_problem.is_empty() ? Variant(resource) : Variant();
}

Variant _parse_resource(const String &in_hint, const Variant &in_json, String &out_problem) {
	switch (in_json.get_type()) {
		case Variant::NIL:
			return Variant();
		case Variant::STRING:
			return _load_resource(in_hint, in_json, out_problem);
		case Variant::DICTIONARY:
			return _make_resource(in_hint, in_json, out_problem);
		default:
			out_problem = vformat("It takes the path of a %s, or {\"class\": ..., \"properties\": {...}}, or null.", in_hint);
			return Variant();
	}
}

Array _make_array(std::initializer_list<double> in_parts) {
	Array array;
	for (const double part : in_parts) {
		array.push_back(part);
	}
	return array;
}

Variant _object_to_json(const Variant &in_value) {
	Object *object = in_value.get_validated_object();
	if (!object) {
		return Variant();
	}
	const Resource *resource = Object::cast_to<Resource>(object);
	if (resource && !resource->is_built_in()) {
		return resource->get_path();
	}
	Dictionary shape;
	shape["class"] = object->get_class();
	return shape;
}

} // namespace

Variant to_json(const Variant &in_value) {
	switch (in_value.get_type()) {
		case Variant::NIL:
		case Variant::BOOL:
		case Variant::INT:
		case Variant::FLOAT:
		case Variant::STRING:
			return in_value;
		case Variant::VECTOR2: {
			const Vector2 v = in_value;
			return _make_array({ v.x, v.y });
		}
		case Variant::VECTOR2I: {
			const Vector2i v = in_value;
			return _make_array({ double(v.x), double(v.y) });
		}
		case Variant::VECTOR3: {
			const Vector3 v = in_value;
			return _make_array({ v.x, v.y, v.z });
		}
		case Variant::VECTOR3I: {
			const Vector3i v = in_value;
			return _make_array({ double(v.x), double(v.y), double(v.z) });
		}
		case Variant::VECTOR4: {
			const Vector4 v = in_value;
			return _make_array({ v.x, v.y, v.z, v.w });
		}
		case Variant::COLOR: {
			const Color c = in_value;
			return _make_array({ c.r, c.g, c.b, c.a });
		}
		case Variant::OBJECT:
			return _object_to_json(in_value);
		default:
			return _is_text_type(in_value.get_type()) ? in_value.get_construct_string() : String(in_value);
	}
}

bool can_set(const PropertyInfo &in_info) {
	return _is_resource(in_info) || _is_scalar_type(in_info.type) || _is_vector_type(in_info.type) || _is_text_type(in_info.type);
}

Array describe_properties(Object *in_object) {
	List<PropertyInfo> list;
	in_object->get_property_list(&list);
	Array properties;
	for (const PropertyInfo &info : list) {
		if (!(info.usage & PROPERTY_USAGE_EDITOR) || info.name == "script" || info.name.begins_with("metadata/")) {
			continue;
		}
		Dictionary property;
		property["name"] = info.name;
		property["type"] = Variant::get_type_name(info.type);
		property["value"] = to_json(in_object->get(info.name));
		if (!info.hint_string.is_empty()) {
			property["hint"] = info.hint_string;
		}
		if (!can_set(info)) {
			property["settable"] = false;
		}
		properties.push_back(property);
	}
	return properties;
}

Variant from_json(const PropertyInfo &in_info, const Variant &in_json, String &out_problem) {
	out_problem = String();
	if (_is_resource(in_info)) {
		return _parse_resource(in_info.hint_string, in_json, out_problem);
	}
	const Variant value = _parse_plain(in_info.type, in_json);
	if (value.get_type() == Variant::NIL) {
		out_problem = can_set(in_info) ? vformat("It takes %s.", _get_takes(in_info.type)) : String("It cannot be set with this tool.");
	}
	return value;
}

String set_values(Object *in_target, const Dictionary &in_values) {
	List<PropertyInfo> list;
	in_target->get_property_list(&list);
	HashMap<StringName, PropertyInfo> editable;
	for (const PropertyInfo &info : list) {
		if (info.usage & PROPERTY_USAGE_EDITOR) {
			editable.insert(info.name, info);
		}
	}
	HashMap<StringName, Variant> values;
	for (const Variant &key : in_values.keys()) {
		const StringName name = String(key);
		if (!editable.has(name)) {
			return vformat("%s has no property %s.", in_target->get_class(), String(name));
		}
		String problem;
		values.insert(name, from_json(editable[name], in_values[key], problem));
		if (!problem.is_empty()) {
			return vformat("%s: %s", String(name), problem);
		}
	}
	for (const KeyValue<StringName, Variant> &value : values) {
		in_target->set(value.key, value.value);
	}
	return String();
}

} // namespace AiPropertyJson
