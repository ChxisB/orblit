/**************************************************************************/
/*  json_native.cpp                                                       */

// Conversion between any value and a tree that JSON can hold. A number or a
// string is written as text with a prefix that names its type. Other values
// become a dictionary of "type" and "args", or "props" for an object.

#include "core/io/json.h"
#include "core/io/resource_loader.h"
#include "core/object/class_registry.h"
#include "core/object/script_language.h"
#include "core/variant/container_type_validate.h"

namespace {

constexpr const char *JSON_NATIVE_TYPE = "type";
constexpr const char *JSON_NATIVE_ELEMENT_TYPE = "elem_type";
constexpr const char *JSON_NATIVE_KEY_TYPE = "key_type";
constexpr const char *JSON_NATIVE_VALUE_TYPE = "value_type";
constexpr const char *JSON_NATIVE_ARGS = "args";
constexpr const char *JSON_NATIVE_PROPS = "props";
constexpr const char *JSON_NATIVE_TOO_DEEP = "Variant is too deep. Bailing.";

// Each overload visits the numbers of a value in the order they are written.
// Reading and writing both go through them, so the two cannot disagree.
template <typename T, typename F>
void _json_numbers(T &io_value, const F &in_visit) {
	for (int i = 0; i < T::AXIS_COUNT; i++) {
		in_visit(io_value[i]);
	}
}

template <typename F>
void _json_numbers(Quaternion &io_value, const F &in_visit) {
	for (int i = 0; i < 4; i++) {
		in_visit(io_value[i]);
	}
}

template <typename F>
void _json_numbers(Color &io_value, const F &in_visit) {
	for (int i = 0; i < 4; i++) {
		in_visit(io_value[i]);
	}
}

template <typename F>
void _json_numbers(Rect2 &io_value, const F &in_visit) {
	_json_numbers(io_value.position, in_visit);
	_json_numbers(io_value.size, in_visit);
}

template <typename F>
void _json_numbers(Rect2i &io_value, const F &in_visit) {
	_json_numbers(io_value.position, in_visit);
	_json_numbers(io_value.size, in_visit);
}

template <typename F>
void _json_numbers(::AABB &io_value, const F &in_visit) {
	_json_numbers(io_value.position, in_visit);
	_json_numbers(io_value.size, in_visit);
}

template <typename F>
void _json_numbers(Plane &io_value, const F &in_visit) {
	_json_numbers(io_value.normal, in_visit);
	in_visit(io_value.d);
}

template <typename F>
void _json_numbers(Transform2D &io_value, const F &in_visit) {
	for (int i = 0; i < 3; i++) {
		_json_numbers(io_value[i], in_visit);
	}
}

template <typename F>
void _json_numbers(Basis &io_value, const F &in_visit) {
	for (int i = 0; i < 3; i++) {
		Vector3 column = io_value.get_column(i);
		_json_numbers(column, in_visit);
		io_value.set_column(i, column);
	}
}

template <typename F>
void _json_numbers(Transform3D &io_value, const F &in_visit) {
	_json_numbers(io_value.basis, in_visit);
	_json_numbers(io_value.origin, in_visit);
}

template <typename F>
void _json_numbers(Projection &io_value, const F &in_visit) {
	for (int i = 0; i < 4; i++) {
		_json_numbers(io_value[i], in_visit);
	}
}

template <typename T>
int _json_number_count() {
	T value;
	int count = 0;
	_json_numbers(value, [&count](auto &) { count++; });
	return count;
}

template <typename T>
void _json_append_numbers(Array &io_args, T in_value) {
	_json_numbers(in_value, [&io_args](auto &in_number) { io_args.push_back(in_number); });
}

template <typename T>
T _json_take_numbers(const Array &in_args, int &io_at) {
	T value;
	_json_numbers(value, [&in_args, &io_at](auto &out_number) { out_number = in_args[io_at++]; });
	return value;
}

template <typename T>
Array _json_number_list(const T &in_value) {
	Array args;
	_json_append_numbers(args, in_value);
	return args;
}

template <typename T>
Array _json_packed_number_list(const Vector<T> &in_values) {
	Array args;
	for (const T &value : in_values) {
		_json_append_numbers(args, value);
	}
	return args;
}

template <typename T>
Variant _json_from_numbers(const Array &in_args) {
	const int width = _json_number_count<T>();
	RETURN_VALUE_IF(in_args.size() != width, Variant());
	int at = 0;
	return _json_take_numbers<T>(in_args, at);
}

template <typename T>
Variant _json_packed_from_numbers(const Array &in_args) {
	const int width = _json_number_count<T>();
	RETURN_VALUE_IF(in_args.size() % width != 0, Variant());

	Vector<T> values;
	values.resize(in_args.size() / width);
	int at = 0;
	for (int i = 0; i < values.size(); i++) {
		values.write[i] = _json_take_numbers<T>(in_args, at);
	}
	return values;
}

template <typename T>
Variant _json_packed(const Array &in_args) {
	const T values = Variant(in_args);
	return values;
}

Dictionary _json_tagged(const Variant &in_value, const Array &in_args) {
	Dictionary tagged;
	tagged[JSON_NATIVE_TYPE] = Variant::get_type_name(in_value.get_type());
	tagged[JSON_NATIVE_ARGS] = in_args;
	return tagged;
}

// The values that hold no other values.
Variant _json_write_value(const Variant &in_value) {
	switch (in_value.get_type()) {
		case Variant::VECTOR2:
			return _json_tagged(in_value, _json_number_list<Vector2>(in_value));
		case Variant::VECTOR2I:
			return _json_tagged(in_value, _json_number_list<Vector2i>(in_value));
		case Variant::RECT2:
			return _json_tagged(in_value, _json_number_list<Rect2>(in_value));
		case Variant::RECT2I:
			return _json_tagged(in_value, _json_number_list<Rect2i>(in_value));
		case Variant::VECTOR3:
			return _json_tagged(in_value, _json_number_list<Vector3>(in_value));
		case Variant::VECTOR3I:
			return _json_tagged(in_value, _json_number_list<Vector3i>(in_value));
		case Variant::TRANSFORM2D:
			return _json_tagged(in_value, _json_number_list<Transform2D>(in_value));
		case Variant::VECTOR4:
			return _json_tagged(in_value, _json_number_list<Vector4>(in_value));
		case Variant::VECTOR4I:
			return _json_tagged(in_value, _json_number_list<Vector4i>(in_value));
		case Variant::PLANE:
			return _json_tagged(in_value, _json_number_list<Plane>(in_value));
		case Variant::QUATERNION:
			return _json_tagged(in_value, _json_number_list<Quaternion>(in_value));
		case Variant::AABB:
			return _json_tagged(in_value, _json_number_list<::AABB>(in_value));
		case Variant::BASIS:
			return _json_tagged(in_value, _json_number_list<Basis>(in_value));
		case Variant::TRANSFORM3D:
			return _json_tagged(in_value, _json_number_list<Transform3D>(in_value));
		case Variant::PROJECTION:
			return _json_tagged(in_value, _json_number_list<Projection>(in_value));
		case Variant::COLOR:
			return _json_tagged(in_value, _json_number_list<Color>(in_value));
		case Variant::PACKED_BYTE_ARRAY:
		case Variant::PACKED_INT32_ARRAY:
		case Variant::PACKED_INT64_ARRAY:
		case Variant::PACKED_FLOAT32_ARRAY:
		case Variant::PACKED_FLOAT64_ARRAY:
		case Variant::PACKED_STRING_ARRAY:
			return _json_tagged(in_value, in_value.operator Array());
		case Variant::PACKED_VECTOR2_ARRAY:
			return _json_tagged(in_value, _json_packed_number_list<Vector2>(in_value));
		case Variant::PACKED_VECTOR3_ARRAY:
			return _json_tagged(in_value, _json_packed_number_list<Vector3>(in_value));
		case Variant::PACKED_COLOR_ARRAY:
			return _json_tagged(in_value, _json_packed_number_list<Color>(in_value));
		case Variant::PACKED_VECTOR4_ARRAY:
			return _json_tagged(in_value, _json_packed_number_list<Vector4>(in_value));
		default:
			break;
	}
	RETURN_VALUE_AFTER_ERROR_MSG(Variant(), vformat(R"(Unhandled Variant type "%s".)", Variant::get_type_name(in_value.get_type())));
}

Variant _json_read_value(Variant::Type in_type, const Array &in_args) {
	switch (in_type) {
		case Variant::VECTOR2:
			return _json_from_numbers<Vector2>(in_args);
		case Variant::VECTOR2I:
			return _json_from_numbers<Vector2i>(in_args);
		case Variant::RECT2:
			return _json_from_numbers<Rect2>(in_args);
		case Variant::RECT2I:
			return _json_from_numbers<Rect2i>(in_args);
		case Variant::VECTOR3:
			return _json_from_numbers<Vector3>(in_args);
		case Variant::VECTOR3I:
			return _json_from_numbers<Vector3i>(in_args);
		case Variant::TRANSFORM2D:
			return _json_from_numbers<Transform2D>(in_args);
		case Variant::VECTOR4:
			return _json_from_numbers<Vector4>(in_args);
		case Variant::VECTOR4I:
			return _json_from_numbers<Vector4i>(in_args);
		case Variant::PLANE:
			return _json_from_numbers<Plane>(in_args);
		case Variant::QUATERNION:
			return _json_from_numbers<Quaternion>(in_args);
		case Variant::AABB:
			return _json_from_numbers<::AABB>(in_args);
		case Variant::BASIS:
			return _json_from_numbers<Basis>(in_args);
		case Variant::TRANSFORM3D:
			return _json_from_numbers<Transform3D>(in_args);
		case Variant::PROJECTION:
			return _json_from_numbers<Projection>(in_args);
		case Variant::COLOR:
			return _json_from_numbers<Color>(in_args);
		case Variant::PACKED_BYTE_ARRAY:
			return _json_packed<PackedByteArray>(in_args);
		case Variant::PACKED_INT32_ARRAY:
			return _json_packed<PackedInt32Array>(in_args);
		case Variant::PACKED_INT64_ARRAY:
			return _json_packed<PackedInt64Array>(in_args);
		case Variant::PACKED_FLOAT32_ARRAY:
			return _json_packed<PackedFloat32Array>(in_args);
		case Variant::PACKED_FLOAT64_ARRAY:
			return _json_packed<PackedFloat64Array>(in_args);
		case Variant::PACKED_STRING_ARRAY:
			return _json_packed<PackedStringArray>(in_args);
		case Variant::PACKED_VECTOR2_ARRAY:
			return _json_packed_from_numbers<Vector2>(in_args);
		case Variant::PACKED_VECTOR3_ARRAY:
			return _json_packed_from_numbers<Vector3>(in_args);
		case Variant::PACKED_COLOR_ARRAY:
			return _json_packed_from_numbers<Color>(in_args);
		case Variant::PACKED_VECTOR4_ARRAY:
			return _json_packed_from_numbers<Vector4>(in_args);
		default:
			return Variant();
	}
}

Variant _json_read_float(const String &in_text) {
	if (in_text == "inf") {
		return Math::INF;
	}
	if (in_text == "-inf") {
		return -Math::INF;
	}
	if (in_text == "nan") {
		return Math::NaN;
	}
	return in_text.to_float();
}

Variant _json_read_string(const String &in_text) {
	if (in_text.begins_with("i:")) {
		return in_text.substr(2).to_int();
	}
	if (in_text.begins_with("f:")) {
		return _json_read_float(in_text.substr(2));
	}
	if (in_text.begins_with("s:")) {
		return in_text.substr(2);
	}
	if (in_text.begins_with("sn:")) {
		return StringName(in_text.substr(3));
	}
	if (in_text.begins_with("np:")) {
		return EntityPath(in_text.substr(3));
	}
	RETURN_VALUE_AFTER_ERROR_MSG(Variant(), "Invalid string, the type prefix is not recognized.");
}

// Data may only name a script that belongs to the project.
Ref<Script> _json_load_script(const String &in_path) {
	RETURN_VALUE_IF_MSG(!in_path.begins_with("res://") || !ResourceLoader::exists(in_path, "Script"), Ref<Script>(), vformat(R"(Invalid script path "%s".)", in_path));
	const Ref<Script> script = ResourceLoader::load(in_path, "Script");
	RETURN_VALUE_IF_MSG(script.is_null(), Ref<Script>(), vformat(R"(Can't load script at path "%s".)", in_path));
	return script;
}

class JSONNativeWriter final {
	const bool full_objects;

	[[nodiscard]] bool _write_container_type(Dictionary &io_tagged, const char *in_key, const ContainerType &in_type) const;
	[[nodiscard]] bool _read_property(const Object *in_object, const StringName &in_name, Variant &r_value) const;
	Variant _write_object(const Variant &in_value, int in_depth) const;
	Variant _write_dictionary(const Dictionary &in_dictionary, int in_depth) const;
	Variant _write_array(const Array &in_array, int in_depth) const;

public:
	explicit JSONNativeWriter(bool in_full_objects) :
			full_objects(in_full_objects) {}

	Variant write(const Variant &in_value, int in_depth) const;
};

bool JSONNativeWriter::_write_container_type(Dictionary &io_tagged, const char *in_key, const ContainerType &in_type) const {
	if (in_type.variant_type == Variant::NIL) {
		return true;
	}
	if (in_type.script.is_valid()) {
		RETURN_VALUE_IF(!full_objects, false);
		const String path = in_type.script->get_path();
		RETURN_VALUE_IF_MSG(!path.begins_with("res://"), false, "Failed to encode a path to a custom script for a container type.");
		io_tagged[in_key] = path;
	} else if (in_type.class_name != StringName()) {
		RETURN_VALUE_IF(!full_objects, false);
		io_tagged[in_key] = String(in_type.class_name);
	} else {
		io_tagged[in_key] = Variant::get_type_name(in_type.variant_type);
	}
	return true;
}

// A script is written as its path, so only a project file can be written.
bool JSONNativeWriter::_read_property(const Object *in_object, const StringName &in_name, Variant &r_value) const {
	if (in_name != CoreStringName(script)) {
		r_value = in_object->get(in_name);
		return true;
	}
	const Ref<Script> script = in_object->get_script();
	if (script.is_null()) {
		r_value = Variant();
		return true;
	}
	const String path = script->get_path();
	RETURN_VALUE_IF_MSG(!path.begins_with("res://"), false, "Failed to encode a path to a custom script.");
	r_value = path;
	return true;
}

Variant JSONNativeWriter::_write_object(const Variant &in_value, int in_depth) const {
	RETURN_VALUE_IF(!full_objects, Variant());
	RETURN_VALUE_IF_MSG(in_depth > Variant::MAX_RECURSION_DEPTH, Variant(), JSON_NATIVE_TOO_DEEP);

	const Object *object = in_value.get_validated_object();
	if (object == nullptr) {
		return Variant();
	}
	RETURN_VALUE_IF(!ClassRegistry::can_instantiate(object->get_class()), Variant());

	List<PropertyInfo> properties;
	object->get_property_list(&properties);

	Array props;
	for (const PropertyInfo &property : properties) {
		if (!(property.usage & PROPERTY_USAGE_STORAGE)) {
			continue;
		}
		Variant value;
		if (!_read_property(object, property.name, value)) {
			return Variant();
		}
		props.push_back(property.name);
		props.push_back(write(value, in_depth + 1));
	}

	Dictionary tagged;
	tagged[JSON_NATIVE_TYPE] = object->get_class();
	tagged[JSON_NATIVE_PROPS] = props;
	return tagged;
}

Variant JSONNativeWriter::_write_dictionary(const Dictionary &in_dictionary, int in_depth) const {
	Dictionary tagged;
	tagged[JSON_NATIVE_TYPE] = Variant::get_type_name(Variant::DICTIONARY);
	if (!_write_container_type(tagged, JSON_NATIVE_KEY_TYPE, in_dictionary.get_key_type()) ||
			!_write_container_type(tagged, JSON_NATIVE_VALUE_TYPE, in_dictionary.get_value_type())) {
		return Variant();
	}
	Array args;
	tagged[JSON_NATIVE_ARGS] = args;

	RETURN_VALUE_IF_MSG(in_depth > Variant::MAX_RECURSION_DEPTH, tagged, JSON_NATIVE_TOO_DEEP);
	for (const KeyValue<Variant, Variant> &entry : in_dictionary) {
		args.push_back(write(entry.key, in_depth + 1));
		args.push_back(write(entry.value, in_depth + 1));
	}
	return tagged;
}

// A typed array carries its element type. An untyped one stays a JSON array.
Variant JSONNativeWriter::_write_array(const Array &in_array, int in_depth) const {
	Array args;
	Variant result = args;
	if (in_array.is_typed()) {
		Dictionary tagged;
		tagged[JSON_NATIVE_TYPE] = Variant::get_type_name(Variant::ARRAY);
		if (!_write_container_type(tagged, JSON_NATIVE_ELEMENT_TYPE, in_array.get_element_type())) {
			return Variant();
		}
		tagged[JSON_NATIVE_ARGS] = args;
		result = tagged;
	}

	RETURN_VALUE_IF_MSG(in_depth > Variant::MAX_RECURSION_DEPTH, result, JSON_NATIVE_TOO_DEEP);
	for (const Variant &element : in_array) {
		args.push_back(write(element, in_depth + 1));
	}
	return result;
}

Variant JSONNativeWriter::write(const Variant &in_value, int in_depth) const {
	switch (in_value.get_type()) {
		case Variant::NIL:
		case Variant::BOOL:
			return in_value;
		case Variant::INT:
			return "i:" + String(in_value);
		case Variant::FLOAT:
			return "f:" + String(in_value);
		case Variant::STRING:
			return "s:" + String(in_value);
		case Variant::STRING_NAME:
			return "sn:" + String(in_value);
		case Variant::ENTITY_PATH:
			return "np:" + String(in_value);
		case Variant::RID:
		case Variant::CALLABLE:
		case Variant::SIGNAL: {
			// Only the type survives. The value means nothing outside this run.
			Dictionary tagged;
			tagged[JSON_NATIVE_TYPE] = Variant::get_type_name(in_value.get_type());
			return tagged;
		}
		case Variant::OBJECT:
			return _write_object(in_value, in_depth);
		case Variant::DICTIONARY:
			return _write_dictionary(in_value, in_depth);
		case Variant::ARRAY:
			return _write_array(in_value, in_depth);
		default:
			return _json_write_value(in_value);
	}
}

class JSONNativeReader final {
	const bool allow_objects;

	[[nodiscard]] bool _read_container_type(const Dictionary &in_tagged, const char *in_key, ContainerType &r_type) const;
	[[nodiscard]] bool _set_properties(Object *io_object, const Array &in_props, int in_depth) const;
	void _read_elements(Array &r_array, const Array &in_json, int in_depth) const;
	Variant _read_dictionary(const Dictionary &in_tagged, int in_depth) const;
	Variant _read_typed_array(const Dictionary &in_tagged, int in_depth) const;
	Variant _read_object(const Dictionary &in_tagged, int in_depth) const;
	Variant _read_tagged(const Dictionary &in_tagged, int in_depth) const;

public:
	explicit JSONNativeReader(bool in_allow_objects) :
			allow_objects(in_allow_objects) {}

	Variant read(const Variant &in_json, int in_depth) const;
};

bool JSONNativeReader::_read_container_type(const Dictionary &in_tagged, const char *in_key, ContainerType &r_type) const {
	if (!in_tagged.has(in_key)) {
		return true;
	}
	const String type_name = in_tagged[in_key];

	const Variant::Type builtin_type = Variant::get_type_by_name(type_name);
	if (builtin_type < Variant::VARIANT_MAX && builtin_type != Variant::OBJECT) {
		r_type.variant_type = builtin_type;
		return true;
	}
	if (ClassRegistry::class_exists(type_name)) {
		RETURN_VALUE_IF(!allow_objects, false);
		r_type.variant_type = Variant::OBJECT;
		r_type.class_name = type_name;
		return true;
	}
	RETURN_VALUE_IF_MSG(!type_name.begins_with("res://"), false, vformat(R"(Invalid type "%s".)", type_name));
	RETURN_VALUE_IF(!allow_objects, false);

	const Ref<Script> script = _json_load_script(type_name);
	if (script.is_null()) {
		return false;
	}
	r_type.variant_type = Variant::OBJECT;
	r_type.class_name = script->get_instance_base_type();
	r_type.script = script;
	return true;
}

void JSONNativeReader::_read_elements(Array &r_array, const Array &in_json, int in_depth) const {
	r_array.resize(in_json.size());
	for (int i = 0; i < in_json.size(); i++) {
		r_array[i] = read(in_json[i], in_depth + 1);
	}
}

Variant JSONNativeReader::_read_dictionary(const Dictionary &in_tagged, int in_depth) const {
	RETURN_VALUE_IF(!in_tagged.has(JSON_NATIVE_ARGS), Variant());
	const Array args = in_tagged[JSON_NATIVE_ARGS];
	RETURN_VALUE_IF(args.size() % 2 != 0, Variant());

	ContainerType key_type;
	ContainerType value_type;
	if (!_read_container_type(in_tagged, JSON_NATIVE_KEY_TYPE, key_type) ||
			!_read_container_type(in_tagged, JSON_NATIVE_VALUE_TYPE, value_type)) {
		return Variant();
	}

	Dictionary result;
	if (key_type.variant_type != Variant::NIL || value_type.variant_type != Variant::NIL) {
		result.set_typed(key_type, value_type);
	}

	RETURN_VALUE_IF_MSG(in_depth > Variant::MAX_RECURSION_DEPTH, result, JSON_NATIVE_TOO_DEEP);
	for (int i = 0; i < args.size(); i += 2) {
		const Variant value = read(args[i + 1], in_depth + 1);
		result[read(args[i], in_depth + 1)] = value;
	}
	return result;
}

Variant JSONNativeReader::_read_typed_array(const Dictionary &in_tagged, int in_depth) const {
	RETURN_VALUE_IF(!in_tagged.has(JSON_NATIVE_ARGS), Variant());
	const Array args = in_tagged[JSON_NATIVE_ARGS];

	ContainerType element_type;
	if (!_read_container_type(in_tagged, JSON_NATIVE_ELEMENT_TYPE, element_type)) {
		return Variant();
	}

	Array result;
	if (element_type.variant_type != Variant::NIL) {
		result.set_typed(element_type);
	}

	RETURN_VALUE_IF_MSG(in_depth > Variant::MAX_RECURSION_DEPTH, result, JSON_NATIVE_TOO_DEEP);
	_read_elements(result, args, in_depth);
	return result;
}

bool JSONNativeReader::_set_properties(Object *io_object, const Array &in_props, int in_depth) const {
	for (int i = 0; i < in_props.size(); i += 2) {
		const StringName name = in_props[i];
		const Variant value = read(in_props[i + 1], in_depth + 1);
		if (name != CoreStringName(script) || value.get_type() == Variant::NIL) {
			io_object->set(name, value);
			continue;
		}
		const Ref<Script> script = _json_load_script(value);
		if (script.is_null()) {
			return false;
		}
		io_object->set_script(script);
	}
	return true;
}

Variant JSONNativeReader::_read_object(const Dictionary &in_tagged, int in_depth) const {
	const String class_name = in_tagged[JSON_NATIVE_TYPE];
	RETURN_VALUE_IF_MSG(!ClassRegistry::class_exists(class_name), Variant(), vformat(R"(Invalid type "%s".)", class_name));
	RETURN_VALUE_IF(!allow_objects, Variant());
	RETURN_VALUE_IF_MSG(in_depth > Variant::MAX_RECURSION_DEPTH, Variant(), JSON_NATIVE_TOO_DEEP);

	RETURN_VALUE_IF(!in_tagged.has(JSON_NATIVE_PROPS), Variant());
	const Array props = in_tagged[JSON_NATIVE_PROPS];
	RETURN_VALUE_IF(props.size() % 2 != 0, Variant());

	RETURN_VALUE_IF(!ClassRegistry::can_instantiate(class_name), Variant());
	Object *object = ClassRegistry::instantiate(class_name);
	RETURN_VALUE_IF_NULL(object, Variant());

	// The result takes its reference before any property is set, because a
	// setter can run a script that takes and drops a reference of its own.
	const Variant result = object;
	if (_set_properties(object, props, in_depth)) {
		return result;
	}
	// A counted object goes with the result. Any other has no owner yet.
	if (!object->is_ref_counted()) {
		heap_delete(object);
	}
	return Variant();
}

Variant JSONNativeReader::_read_tagged(const Dictionary &in_tagged, int in_depth) const {
	RETURN_VALUE_IF(!in_tagged.has(JSON_NATIVE_TYPE), Variant());

	const Variant::Type type = Variant::get_type_by_name(in_tagged[JSON_NATIVE_TYPE]);
	switch (type) {
		case Variant::NIL:
		case Variant::BOOL:
			RETURN_VALUE_AFTER_ERROR_MSG(Variant(), vformat(R"(Unexpected "%s": Variant type "%s" is JSON-compliant.)", JSON_NATIVE_TYPE, in_tagged[JSON_NATIVE_TYPE]));
			break;
		case Variant::INT:
		case Variant::FLOAT:
		case Variant::STRING:
		case Variant::STRING_NAME:
		case Variant::ENTITY_PATH:
			RETURN_VALUE_AFTER_ERROR_MSG(Variant(), vformat(R"(Unexpected "%s": Variant type "%s" must be represented as a string.)", JSON_NATIVE_TYPE, in_tagged[JSON_NATIVE_TYPE]));
			break;
		case Variant::RID:
			return RID();
		case Variant::CALLABLE:
			return Callable();
		case Variant::SIGNAL:
			return Signal();
		case Variant::DICTIONARY:
			return _read_dictionary(in_tagged, in_depth);
		case Variant::ARRAY:
			return _read_typed_array(in_tagged, in_depth);
		// A class is named by its own name. "Object" is one of them.
		case Variant::OBJECT:
		case Variant::VARIANT_MAX:
			return _read_object(in_tagged, in_depth);
		default:
			break;
	}

	RETURN_VALUE_IF(!in_tagged.has(JSON_NATIVE_ARGS), Variant());
	return _json_read_value(type, in_tagged[JSON_NATIVE_ARGS]);
}

Variant JSONNativeReader::read(const Variant &in_json, int in_depth) const {
	switch (in_json.get_type()) {
		case Variant::NIL:
		case Variant::BOOL:
			return in_json;
		case Variant::STRING:
			return _json_read_string(in_json);
		case Variant::DICTIONARY:
			return _read_tagged(in_json, in_depth);
		case Variant::ARRAY: {
			RETURN_VALUE_IF_MSG(in_depth > Variant::MAX_RECURSION_DEPTH, Array(), JSON_NATIVE_TOO_DEEP);
			Array result;
			_read_elements(result, in_json, in_depth);
			return result;
		}
		default:
			break;
	}
	RETURN_VALUE_AFTER_ERROR_MSG(Variant(), vformat(R"(Variant type "%s" is not JSON-compliant.)", Variant::get_type_name(in_json.get_type())));
}

} // namespace

Variant JSON::_from_native(const Variant &in_variant, bool in_full_objects, int in_depth) {
	return JSONNativeWriter(in_full_objects).write(in_variant, in_depth);
}

Variant JSON::_to_native(const Variant &in_json, bool in_allow_objects, int in_depth) {
	return JSONNativeReader(in_allow_objects).read(in_json, in_depth);
}
