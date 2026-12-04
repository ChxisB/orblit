/**************************************************************************/
/*  marshalls.cpp                                                         */

#include "marshalls.h"

#include "core/io/resource_loader.h"
#include "core/object/class_registry.h"
#include "core/object/ref_counted.h"
#include "core/object/script_language.h"
#include "core/variant/container_type_validate.h"

#include <climits>
#include <type_traits>

void EncodedObjectAsID::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_object_id", "id"), &EncodedObjectAsID::set_object_id);
	ClassRegistry::bind_method(D_METHOD("get_object_id"), &EncodedObjectAsID::get_object_id);

	ADD_PROPERTY(PropertyInfo(Variant::INT, "object_id"), "set_object_id", "get_object_id");
}

void EncodedObjectAsID::set_object_id(ObjectID in_id_arg) {
	id = in_id_arg;
}

ObjectID EncodedObjectAsID::get_object_id() const {
	return id;
}

// A header holds the `Variant::Type` in byte 0 and flags in bytes 2 and 3.
#define HEADER_TYPE_MASK 0xFF

// Numbers and math types are stored with 64 bits.
#define HEADER_DATA_FLAG_64 (1 << 16)

// An object is stored as its ID only.
#define HEADER_DATA_FLAG_OBJECT_AS_ID (1 << 16)

// Where the two bits of each container element type start.
#define HEADER_TYPED_ARRAY_SHIFT 16
#define HEADER_TYPED_KEY_SHIFT 16
#define HEADER_TYPED_VALUE_SHIFT 18

enum ContainerTypeKind {
	CONTAINER_TYPE_KIND_NONE = 0b00,
	CONTAINER_TYPE_KIND_BUILTIN = 0b01,
	CONTAINER_TYPE_KIND_CLASS_NAME = 0b10,
	CONTAINER_TYPE_KIND_SCRIPT = 0b11,
};

// Walks the bytes of one value. Every read checks what is left.
struct MarshalReader final {
	const uint8_t *data = nullptr;
	int left = 0;
	bool allow_objects = false;
	int depth = 0;

	static void load(const uint8_t *in_at, int32_t &r_value) { r_value = int32_t(decode_uint32(in_at)); }
	static void load(const uint8_t *in_at, uint32_t &r_value) { r_value = decode_uint32(in_at); }
	static void load(const uint8_t *in_at, int64_t &r_value) { r_value = int64_t(decode_uint64(in_at)); }
	static void load(const uint8_t *in_at, uint64_t &r_value) { r_value = decode_uint64(in_at); }
	static void load(const uint8_t *in_at, float &r_value) { r_value = decode_float(in_at); }
	static void load(const uint8_t *in_at, double &r_value) { r_value = decode_double(in_at); }

	// Consumes `in_count` bytes. Returns null and consumes nothing when fewer are left.
	const uint8_t *take(int64_t in_count) {
		if (in_count > left) {
			return nullptr;
		}
		const uint8_t *at = data;
		data += in_count;
		left -= int(in_count);
		return at;
	}

	template <typename T>
	Error read(T &r_value) {
		const uint8_t *at = take(sizeof(T));
		RETURN_VALUE_IF_NULL(at, ERR_INVALID_DATA);
		load(at, r_value);
		return OK;
	}

	// Fills values made of `Field` members from numbers stored as `Stored`.
	template <typename Stored, typename Field, typename T>
	Error read_fields(T *r_values, int in_count) {
		static_assert(std::is_trivially_copyable_v<T> && sizeof(T) % sizeof(Field) == 0);
		constexpr int FIELDS = sizeof(T) / sizeof(Field);
		const uint8_t *at = take(int64_t(in_count) * FIELDS * int64_t(sizeof(Stored)));
		RETURN_VALUE_IF_NULL(at, ERR_INVALID_DATA);
		for (int i = 0; i < in_count; i++) {
			Field fields[FIELDS];
			for (Field &field : fields) {
				Stored stored;
				load(at, stored);
				field = stored;
				at += sizeof(Stored);
			}
			memcpy(&r_values[i], fields, sizeof(T));
		}
		return OK;
	}

	// A length, that many bytes of UTF-8 and padding to four bytes.
	Error string(String &r_text) {
		int32_t length = 0;
		RETURN_IF_ERROR(read(length));
		RETURN_VALUE_IF(length < 0, ERR_FILE_EOF);
		const uint8_t *at = take(int64_t(length) + (4 - length % 4) % 4);
		RETURN_VALUE_IF_NULL(at, ERR_FILE_EOF);
		String text;
		RETURN_VALUE_IF(text.append_utf8((const char *)at, length) != OK, ERR_INVALID_DATA);
		r_text = text;
		return OK;
	}

	// The top bit of a container's size once said that it was shared.
	Error container_size(int &r_count) {
		uint32_t bits = 0;
		RETURN_IF_ERROR(read(bits));
		r_count = int(bits & 0x7FFFFFFF);
		return OK;
	}

	// A whole value with its own header, one level further down.
	Error variant(Variant &r_value) {
		int used = 0;
		const Error err = decode_variant(r_value, data, left, &used, allow_objects, depth + 1);
		if (err == OK) {
			take(used);
		}
		return err;
	}
};

// Data from outside names scripts, so both places that load one check alike.
static Error _load_marshalled_script(const String &in_path, Ref<Script> &r_script) {
	RETURN_VALUE_IF_MSG(in_path.is_empty() || !in_path.begins_with("res://") || !ResourceLoader::exists(in_path, "Script"), ERR_INVALID_DATA, vformat("Invalid script path \"%s\".", in_path));
	r_script = ResourceLoader::load(in_path, "Script");
	RETURN_VALUE_IF_MSG(r_script.is_null(), ERR_INVALID_DATA, vformat("Can't load script at path \"%s\".", in_path));
	return OK;
}

// Without objects, every object type becomes the type that holds an ID.
static Error _decode_container_type(MarshalReader &io_reader, uint32_t in_header, int in_shift, ContainerType &r_type) {
	const ContainerTypeKind kind = ContainerTypeKind((in_header >> in_shift) & 0b11);
	if (kind == CONTAINER_TYPE_KIND_NONE) {
		return OK;
	}
	if (kind == CONTAINER_TYPE_KIND_BUILTIN) {
		int32_t builtin = 0;
		RETURN_IF_ERROR(io_reader.read(builtin));
		RETURN_VALUE_IF_BAD_INDEX(builtin, Variant::VARIANT_MAX, ERR_INVALID_DATA);
		r_type.variant_type = Variant::Type(builtin);
		if (!io_reader.allow_objects && r_type.variant_type == Variant::OBJECT) {
			r_type.class_name = EncodedObjectAsID::get_static_class_name();
		}
		return OK;
	}

	String name; // A class name or a script path.
	RETURN_IF_ERROR(io_reader.string(name));
	r_type.variant_type = Variant::OBJECT;
	if (!io_reader.allow_objects) {
		r_type.class_name = EncodedObjectAsID::get_static_class_name();
	} else if (kind == CONTAINER_TYPE_KIND_CLASS_NAME) {
		r_type.class_name = name;
	} else {
		Ref<Script> script;
		RETURN_IF_ERROR(_load_marshalled_script(name, script));
		r_type.script = script;
		r_type.class_name = script->get_instance_base_type();
	}
	return OK;
}

static Error _decode_element(MarshalReader &io_reader, Variant &r_value) {
	const Error err = io_reader.variant(r_value);
	RETURN_VALUE_IF_MSG(err != OK, err, "Error when trying to decode Variant.");
	return OK;
}

static Error _decode_dictionary(MarshalReader &io_reader, uint32_t in_header, Variant &r_value) {
	ContainerType key_type;
	ContainerType value_type;
	RETURN_IF_ERROR(_decode_container_type(io_reader, in_header, HEADER_TYPED_KEY_SHIFT, key_type));
	RETURN_IF_ERROR(_decode_container_type(io_reader, in_header, HEADER_TYPED_VALUE_SHIFT, value_type));
	int count = 0;
	RETURN_IF_ERROR(io_reader.container_size(count));

	Dictionary dict;
	if (key_type.variant_type != Variant::NIL || value_type.variant_type != Variant::NIL) {
		dict.set_typed(key_type, value_type);
	}
	for (int i = 0; i < count; i++) {
		Variant key;
		Variant value;
		RETURN_IF_ERROR(_decode_element(io_reader, key));
		RETURN_IF_ERROR(_decode_element(io_reader, value));
		// `set()` checks the key and the value. `operator[]` checks only the key.
		dict.set(key, value);
	}
	r_value = dict;
	return OK;
}

static Error _decode_array(MarshalReader &io_reader, uint32_t in_header, Variant &r_value) {
	ContainerType type;
	RETURN_IF_ERROR(_decode_container_type(io_reader, in_header, HEADER_TYPED_ARRAY_SHIFT, type));
	int count = 0;
	RETURN_IF_ERROR(io_reader.container_size(count));

	Array array;
	if (type.variant_type != Variant::NIL) {
		array.set_typed(type);
	}
	for (int i = 0; i < count; i++) {
		Variant element;
		RETURN_IF_ERROR(_decode_element(io_reader, element));
		array.push_back(element);
	}
	r_value = array;
	return OK;
}

// Sets each stored property on a new object. Setters may run script code.
static Error _decode_properties(MarshalReader &io_reader, Object *io_object) {
	int32_t count = 0;
	RETURN_IF_ERROR(io_reader.read(count));
	RETURN_VALUE_IF(count < 0, ERR_INVALID_DATA);
	for (int i = 0; i < count; i++) {
		String name;
		RETURN_IF_ERROR(io_reader.string(name));
		Variant value;
		RETURN_IF_ERROR(io_reader.variant(value));

		if (name != "script" || value.get_type() == Variant::NIL) {
			io_object->set(name, value);
			continue;
		}
		RETURN_VALUE_IF_MSG(value.get_type() != Variant::STRING, ERR_INVALID_DATA, "Invalid value for \"script\" property, expected script path as String.");
		Ref<Script> script;
		RETURN_IF_ERROR(_load_marshalled_script(value, script));
		io_object->set_script(script);
	}
	return OK;
}

static Error _decode_object(MarshalReader &io_reader, Variant &r_value) {
	String class_name;
	RETURN_IF_ERROR(io_reader.string(class_name));
	if (class_name.is_empty()) {
		r_value = (Object *)nullptr;
		return OK;
	}
	RETURN_VALUE_IF(!ClassRegistry::can_instantiate(class_name), ERR_INVALID_DATA);
	Object *object = ClassRegistry::instantiate(class_name);
	RETURN_VALUE_IF_NULL(object, ERR_UNAVAILABLE);

	// The reference is taken before any property is set. A setter or an
	// implicit initializer can run script code that would free it otherwise.
	RefCounted *counted = Object::cast_to<RefCounted>(object);
	Variant holder = object;
	if (counted) {
		holder = Ref<RefCounted>(counted);
	}

	const Error err = _decode_properties(io_reader, object);
	if (err == OK) {
		r_value = holder;
	} else if (!counted) {
		heap_delete(object);
	}
	return err;
}

static Error _decode_object_id(MarshalReader &io_reader, Variant &r_value) {
	uint64_t bits = 0;
	RETURN_IF_ERROR(io_reader.read(bits));
	const ObjectID id = ObjectID(bits);
	if (id.is_null()) {
		r_value = (Object *)nullptr;
		return OK;
	}
	Ref<EncodedObjectAsID> stand_in;
	stand_in.instantiate();
	stand_in->set_object_id(id);
	r_value = stand_in;
	return OK;
}

static Error _decode_entity_path(MarshalReader &io_reader, Variant &r_value) {
	uint32_t first = 0;
	RETURN_IF_ERROR(io_reader.read(first));
	// The top bit marks this format. The older one, a plain string, is refused.
	if (!(first & 0x80000000)) {
		RETURN_VALUE_AFTER_ERROR(ERR_INVALID_DATA);
	}
	uint32_t subname_count = 0;
	uint32_t flags = 0;
	RETURN_IF_ERROR(io_reader.read(subname_count));
	RETURN_IF_ERROR(io_reader.read(flags));

	const uint64_t name_count = first & 0x7FFFFFFF;
	// An obsolete writer stored the property apart from the subpath.
	const uint64_t total = name_count + subname_count + ((flags & 2) ? 1 : 0);
	Vector<StringName> names;
	Vector<StringName> subnames;
	for (uint64_t i = 0; i < total; i++) {
		String name;
		RETURN_IF_ERROR(io_reader.string(name));
		(i < name_count ? names : subnames).push_back(name);
	}
	r_value = EntityPath(names, subnames, flags & 1);
	return OK;
}

static Error _decode_signal(MarshalReader &io_reader, Variant &r_value) {
	String name;
	RETURN_IF_ERROR(io_reader.string(name));
	uint64_t id = 0;
	RETURN_IF_ERROR(io_reader.read(id));
	r_value = Signal(ObjectID(id), StringName(name));
	return OK;
}

// Reads one value whose fields have the same type in memory and in the data.
template <typename Field, typename T>
static Error _decode_fields(MarshalReader &io_reader, Variant &r_value) {
	T value;
	RETURN_IF_ERROR((io_reader.read_fields<Field, Field>(&value, 1)));
	r_value = value;
	return OK;
}

// Reals are read at the width the sender wrote, which may not be `real_t`.
template <typename T>
static Error _decode_reals(MarshalReader &io_reader, bool in_wide, Variant &r_value) {
	T value;
	RETURN_IF_ERROR((in_wide ? io_reader.read_fields<double, real_t>(&value, 1) : io_reader.read_fields<float, real_t>(&value, 1)));
	r_value = value;
	return OK;
}

static Error _decode_math(MarshalReader &io_reader, Variant::Type in_type, bool in_wide, Variant &r_value) {
	switch (in_type) {
		case Variant::VECTOR2:
			return _decode_reals<Vector2>(io_reader, in_wide, r_value);
		case Variant::VECTOR2I:
			return _decode_fields<int32_t, Vector2i>(io_reader, r_value);
		case Variant::RECT2:
			return _decode_reals<Rect2>(io_reader, in_wide, r_value);
		case Variant::RECT2I:
			return _decode_fields<int32_t, Rect2i>(io_reader, r_value);
		case Variant::VECTOR3:
			return _decode_reals<Vector3>(io_reader, in_wide, r_value);
		case Variant::VECTOR3I:
			return _decode_fields<int32_t, Vector3i>(io_reader, r_value);
		case Variant::TRANSFORM2D:
			return _decode_reals<Transform2D>(io_reader, in_wide, r_value);
		case Variant::VECTOR4:
			return _decode_reals<Vector4>(io_reader, in_wide, r_value);
		case Variant::VECTOR4I:
			return _decode_fields<int32_t, Vector4i>(io_reader, r_value);
		case Variant::PLANE:
			return _decode_reals<Plane>(io_reader, in_wide, r_value);
		case Variant::QUATERNION:
			return _decode_reals<Quaternion>(io_reader, in_wide, r_value);
		case Variant::AABB:
			return _decode_reals<AABB>(io_reader, in_wide, r_value);
		case Variant::BASIS:
			return _decode_reals<Basis>(io_reader, in_wide, r_value);
		case Variant::TRANSFORM3D:
			return _decode_reals<Transform3D>(io_reader, in_wide, r_value);
		case Variant::PROJECTION:
			return _decode_reals<Projection>(io_reader, in_wide, r_value);
		case Variant::COLOR: // Always single precision.
			return _decode_fields<float, Color>(io_reader, r_value);
		default:
			RETURN_VALUE_AFTER_ERROR(ERR_BUG);
	}
}

static Error _decode_packed_bytes(MarshalReader &io_reader, Variant &r_value) {
	int32_t count = 0;
	RETURN_IF_ERROR(io_reader.read(count));
	RETURN_VALUE_IF(count < 0 || count > io_reader.left, ERR_INVALID_DATA);
	const uint8_t *at = io_reader.take(int64_t(count) + (4 - count % 4) % 4);
	RETURN_VALUE_IF_NULL(at, ERR_INVALID_DATA);
	Vector<uint8_t> bytes;
	bytes.resize(count);
	if (count) {
		memcpy(bytes.ptrw(), at, count);
	}
	r_value = bytes;
	return OK;
}

static Error _decode_packed_strings(MarshalReader &io_reader, Variant &r_value) {
	int32_t count = 0;
	RETURN_IF_ERROR(io_reader.read(count));
	RETURN_VALUE_IF(count < 0, ERR_INVALID_DATA);
	Vector<String> strings;
	for (int i = 0; i < count; i++) {
		String text;
		RETURN_IF_ERROR(io_reader.string(text));
		strings.push_back(text);
	}
	r_value = strings;
	return OK;
}

template <typename Stored, typename Field, typename T>
static Error _decode_packed_values(MarshalReader &io_reader, Variant &r_value) {
	int32_t count = 0;
	RETURN_IF_ERROR(io_reader.read(count));
	// Checked before allocating, since the count comes from the data.
	const int stored_size = static_cast<int>(sizeof(T) / sizeof(Field) * sizeof(Stored));
	RETURN_VALUE_IF(count < 0 || count > io_reader.left / stored_size, ERR_INVALID_DATA);
	Vector<T> values;
	values.resize(count);
	RETURN_IF_ERROR((io_reader.read_fields<Stored, Field>(values.ptrw(), count)));
	r_value = values;
	return OK;
}

template <typename T>
static Error _decode_packed_reals(MarshalReader &io_reader, bool in_wide, Variant &r_value) {
	return in_wide ? _decode_packed_values<double, real_t, T>(io_reader, r_value) : _decode_packed_values<float, real_t, T>(io_reader, r_value);
}

static Error _decode_packed(MarshalReader &io_reader, Variant::Type in_type, bool in_wide, Variant &r_value) {
	switch (in_type) {
		case Variant::PACKED_BYTE_ARRAY:
			return _decode_packed_bytes(io_reader, r_value);
		case Variant::PACKED_INT32_ARRAY:
			return _decode_packed_values<int32_t, int32_t, int32_t>(io_reader, r_value);
		case Variant::PACKED_INT64_ARRAY:
			return _decode_packed_values<int64_t, int64_t, int64_t>(io_reader, r_value);
		case Variant::PACKED_FLOAT32_ARRAY:
			return _decode_packed_values<float, float, float>(io_reader, r_value);
		case Variant::PACKED_FLOAT64_ARRAY:
			return _decode_packed_values<double, double, double>(io_reader, r_value);
		case Variant::PACKED_STRING_ARRAY:
			return _decode_packed_strings(io_reader, r_value);
		case Variant::PACKED_VECTOR2_ARRAY:
			return _decode_packed_reals<Vector2>(io_reader, in_wide, r_value);
		case Variant::PACKED_VECTOR3_ARRAY:
			return _decode_packed_reals<Vector3>(io_reader, in_wide, r_value);
		case Variant::PACKED_COLOR_ARRAY: // Always single precision.
			return _decode_packed_values<float, float, Color>(io_reader, r_value);
		case Variant::PACKED_VECTOR4_ARRAY:
			return _decode_packed_reals<Vector4>(io_reader, in_wide, r_value);
		default:
			RETURN_VALUE_AFTER_ERROR(ERR_BUG);
	}
}

// Reads what follows a header. `r_value` is written only on success.
static Error _decode_body(MarshalReader &io_reader, uint32_t in_header, Variant &r_value) {
	const Variant::Type type = Variant::Type(in_header & HEADER_TYPE_MASK);
	// The width comes from the header, never from how this build stores reals.
	const bool wide = in_header & HEADER_DATA_FLAG_64;
	if (type >= Variant::PACKED_BYTE_ARRAY) {
		return _decode_packed(io_reader, type, wide, r_value);
	}
	if (type >= Variant::VECTOR2 && type <= Variant::COLOR) {
		return _decode_math(io_reader, type, wide, r_value);
	}

	switch (type) {
		case Variant::NIL:
			r_value = Variant();
			return OK;
		case Variant::CALLABLE:
			r_value = Callable();
			return OK;
		case Variant::BOOL: {
			uint32_t bits = 0;
			RETURN_IF_ERROR(io_reader.read(bits));
			r_value = bits != 0;
			return OK;
		}
		case Variant::INT:
			return wide ? _decode_fields<int64_t, int64_t>(io_reader, r_value) : _decode_fields<int32_t, int32_t>(io_reader, r_value);
		case Variant::FLOAT:
			return wide ? _decode_fields<double, double>(io_reader, r_value) : _decode_fields<float, float>(io_reader, r_value);
		case Variant::STRING:
		case Variant::STRING_NAME: {
			String text;
			RETURN_IF_ERROR(io_reader.string(text));
			r_value = type == Variant::STRING ? Variant(text) : Variant(StringName(text));
			return OK;
		}
		case Variant::ENTITY_PATH:
			return _decode_entity_path(io_reader, r_value);
		case Variant::RID: {
			uint64_t id = 0;
			RETURN_IF_ERROR(io_reader.read(id));
			r_value = RID::from_uint64(id);
			return OK;
		}
		case Variant::OBJECT:
			if (in_header & HEADER_DATA_FLAG_OBJECT_AS_ID) {
				return _decode_object_id(io_reader, r_value);
			}
			RETURN_VALUE_IF(!io_reader.allow_objects, ERR_UNAUTHORIZED);
			return _decode_object(io_reader, r_value);
		case Variant::SIGNAL:
			return _decode_signal(io_reader, r_value);
		case Variant::DICTIONARY:
			return _decode_dictionary(io_reader, in_header, r_value);
		case Variant::ARRAY:
			return _decode_array(io_reader, in_header, r_value);
		default:
			RETURN_VALUE_AFTER_ERROR(ERR_BUG);
	}
}

Error decode_variant(Variant &out_variant, const uint8_t *in_buffer_arg, int in_len_arg, int *out_len_arg, bool in_allow_objects, int in_depth) {
	RETURN_VALUE_IF_MSG(in_depth > Variant::MAX_RECURSION_DEPTH, ERR_OUT_OF_MEMORY, "Variant is too deep. Bailing.");
	MarshalReader reader{ in_buffer_arg, in_len_arg, in_allow_objects, in_depth };
	uint32_t header = 0;
	RETURN_IF_ERROR(reader.read(header));
	RETURN_VALUE_IF((header & HEADER_TYPE_MASK) >= Variant::VARIANT_MAX, ERR_INVALID_DATA);

	const Error err = _decode_body(reader, header, out_variant);
	if (err == OK && out_len_arg) {
		*out_len_arg = in_len_arg - reader.left;
	}
	return err;
}

// Writes into `data`, or only counts the bytes when `data` is null.
struct MarshalWriter final {
	uint8_t *data = nullptr;
	bool full_objects = false;
	int depth = 0;
	int size = 0;

	static void store(uint8_t *out_at, int32_t in_value) { encode_uint32(in_value, out_at); }
	static void store(uint8_t *out_at, int64_t in_value) { encode_uint64(in_value, out_at); }
	static void store(uint8_t *out_at, float in_value) { encode_float(in_value, out_at); }
	static void store(uint8_t *out_at, double in_value) { encode_double(in_value, out_at); }

	// Counts `in_count` bytes and returns where they go, or null when counting.
	uint8_t *claim(int64_t in_count) {
		uint8_t *at = data ? data + size : nullptr;
		size += int(in_count);
		return at;
	}

	void u32(uint32_t in_value) {
		if (uint8_t *at = claim(4)) {
			encode_uint32(in_value, at);
		}
	}

	void u64(uint64_t in_value) {
		if (uint8_t *at = claim(8)) {
			encode_uint64(in_value, at);
		}
	}

	void raw(const void *in_bytes, int64_t in_count) {
		uint8_t *at = claim(in_count);
		if (at && in_count) {
			memcpy(at, in_bytes, in_count);
		}
	}

	void pad() {
		while (size % 4) {
			if (uint8_t *at = claim(1)) {
				*at = 0;
			}
		}
	}

	// Writes values made of `Field` members, lowest byte first.
	template <typename Field, typename T>
	void fields(const T *in_values, int64_t in_count) {
		static_assert(std::is_trivially_copyable_v<T> && sizeof(T) % sizeof(Field) == 0);
		uint8_t *at = claim(int64_t(sizeof(T)) * in_count);
		for (int64_t i = 0; at && i < in_count; i++) {
			Field parts[sizeof(T) / sizeof(Field)];
			memcpy(parts, &in_values[i], sizeof(T));
			for (const Field part : parts) {
				store(at, part);
				at += sizeof(Field);
			}
		}
	}

	template <typename Field, typename T>
	void one(const T &in_value) {
		fields<Field>(&in_value, 1);
	}

	void string(const String &in_text) {
		const CharString utf8 = in_text.utf8();
		u32(utf8.length());
		raw(utf8.get_data(), utf8.length());
		pad();
	}

	// A whole value with its own header, one level further down.
	Error variant(const Variant &in_value) {
		int length = 0;
		const Error err = encode_variant(in_value, data ? data + size : nullptr, length, full_objects, depth + 1);
		RETURN_VALUE_IF(err, err);
		RETURN_VALUE_IF(length % 4, ERR_BUG);
		size += length;
		return OK;
	}
};

static ContainerTypeKind _container_type_kind(const ContainerType &in_type, bool in_full_objects) {
	if (in_type.variant_type == Variant::NIL) {
		return CONTAINER_TYPE_KIND_NONE;
	}
	if (in_type.script.is_valid()) {
		return in_full_objects ? CONTAINER_TYPE_KIND_SCRIPT : CONTAINER_TYPE_KIND_CLASS_NAME;
	}
	// An object type always has a class name, so this is never an object.
	return in_type.class_name == StringName() ? CONTAINER_TYPE_KIND_BUILTIN : CONTAINER_TYPE_KIND_CLASS_NAME;
}

static Error _encode_container_type(MarshalWriter &io_writer, const ContainerType &in_type) {
	switch (_container_type_kind(in_type, io_writer.full_objects)) {
		case CONTAINER_TYPE_KIND_NONE:
			break;
		case CONTAINER_TYPE_KIND_BUILTIN:
			io_writer.u32(in_type.variant_type);
			break;
		case CONTAINER_TYPE_KIND_CLASS_NAME:
			io_writer.string(io_writer.full_objects ? in_type.class_name : EncodedObjectAsID::get_static_class_name());
			break;
		case CONTAINER_TYPE_KIND_SCRIPT: {
			const String path = in_type.script->get_path();
			RETURN_VALUE_IF_MSG(path.is_empty() || !path.begins_with("res://"), ERR_UNAVAILABLE, "Failed to encode a path to a custom script for a container type.");
			io_writer.string(path);
		} break;
	}
	return OK;
}

static Error _encode_dictionary(MarshalWriter &io_writer, const Dictionary &in_dict) {
	RETURN_IF_ERROR(_encode_container_type(io_writer, in_dict.get_key_type()));
	RETURN_IF_ERROR(_encode_container_type(io_writer, in_dict.get_value_type()));
	io_writer.u32(in_dict.size());
	for (const KeyValue<Variant, Variant> &kv : in_dict) {
		RETURN_IF_ERROR(io_writer.variant(kv.key));
		RETURN_IF_ERROR(io_writer.variant(kv.value));
	}
	return OK;
}

static Error _encode_array(MarshalWriter &io_writer, const Array &in_array) {
	RETURN_IF_ERROR(_encode_container_type(io_writer, in_array.get_element_type()));
	io_writer.u32(in_array.size());
	for (const Variant &element : in_array) {
		RETURN_IF_ERROR(io_writer.variant(element));
	}
	return OK;
}

// A script is sent as its path, any other property as its value.
static Error _encode_property(MarshalWriter &io_writer, const Object *in_object, const String &in_name) {
	io_writer.string(in_name);
	if (in_name != CoreStringName(script)) {
		return io_writer.variant(in_object->get(in_name));
	}

	Variant value;
	const Ref<Script> script = in_object->get_script();
	if (script.is_valid()) {
		const String path = script->get_path();
		RETURN_VALUE_IF_MSG(path.is_empty() || !path.begins_with("res://"), ERR_UNAVAILABLE, "Failed to encode a path to a custom script.");
		value = path;
	}
	return io_writer.variant(value);
}

// The class name, then every property that would be saved.
static Error _encode_full_object(MarshalWriter &io_writer, const Object *in_object) {
	RETURN_VALUE_IF(!ClassRegistry::can_instantiate(in_object->get_class()), ERR_INVALID_PARAMETER);
	io_writer.string(in_object->get_class());

	List<PropertyInfo> properties;
	in_object->get_property_list(&properties);
	Vector<String> stored;
	for (const PropertyInfo &property : properties) {
		if (property.usage & PROPERTY_USAGE_STORAGE) {
			stored.push_back(property.name);
		}
	}

	io_writer.u32(stored.size());
	for (const String &name : stored) {
		RETURN_IF_ERROR(_encode_property(io_writer, in_object, name));
	}
	return OK;
}

// An object that stands for an ID is sent as that ID.
static ObjectID _marshalled_object_id(const Object *in_object) {
	const EncodedObjectAsID *stand_in = Object::cast_to<EncodedObjectAsID>(in_object);
	return stand_in ? stand_in->get_object_id() : in_object->get_instance_id();
}

static void _encode_entity_path(MarshalWriter &io_writer, const EntityPath &in_path) {
	const int name_count = in_path.get_name_count();
	const int subname_count = in_path.get_subname_count();
	// The top bit tells this format from the older plain string.
	io_writer.u32(uint32_t(name_count) | 0x80000000);
	io_writer.u32(subname_count);
	io_writer.u32(in_path.is_absolute() ? 1 : 0);
	for (int i = 0; i < name_count; i++) {
		io_writer.string(in_path.get_name(i));
	}
	for (int i = 0; i < subname_count; i++) {
		io_writer.string(in_path.get_subname(i));
	}
}

static void _encode_math(MarshalWriter &io_writer, const Variant &in_value) {
	switch (in_value.get_type()) {
		case Variant::VECTOR2:
			io_writer.one<real_t, Vector2>(in_value);
			break;
		case Variant::VECTOR2I:
			io_writer.one<int32_t, Vector2i>(in_value);
			break;
		case Variant::RECT2:
			io_writer.one<real_t, Rect2>(in_value);
			break;
		case Variant::RECT2I:
			io_writer.one<int32_t, Rect2i>(in_value);
			break;
		case Variant::VECTOR3:
			io_writer.one<real_t, Vector3>(in_value);
			break;
		case Variant::VECTOR3I:
			io_writer.one<int32_t, Vector3i>(in_value);
			break;
		case Variant::TRANSFORM2D:
			io_writer.one<real_t, Transform2D>(in_value);
			break;
		case Variant::VECTOR4:
			io_writer.one<real_t, Vector4>(in_value);
			break;
		case Variant::VECTOR4I:
			io_writer.one<int32_t, Vector4i>(in_value);
			break;
		case Variant::PLANE:
			io_writer.one<real_t, Plane>(in_value);
			break;
		case Variant::QUATERNION:
			io_writer.one<real_t, Quaternion>(in_value);
			break;
		case Variant::AABB:
			io_writer.one<real_t, AABB>(in_value);
			break;
		case Variant::BASIS:
			io_writer.one<real_t, Basis>(in_value);
			break;
		case Variant::TRANSFORM3D:
			io_writer.one<real_t, Transform3D>(in_value);
			break;
		case Variant::PROJECTION:
			io_writer.one<real_t, Projection>(in_value);
			break;
		default: // `COLOR`, always single precision.
			io_writer.one<float, Color>(in_value);
			break;
	}
}

template <typename Field, typename T>
static void _encode_packed_values(MarshalWriter &io_writer, const Vector<T> &in_values) {
	io_writer.u32(uint32_t(in_values.size()));
	io_writer.fields<Field>(in_values.ptr(), in_values.size());
}

static void _encode_packed_bytes(MarshalWriter &io_writer, const Vector<uint8_t> &in_bytes) {
	io_writer.u32(uint32_t(in_bytes.size()));
	io_writer.raw(in_bytes.ptr(), in_bytes.size());
	io_writer.pad();
}

// Each string is sent with its closing zero.
static void _encode_packed_strings(MarshalWriter &io_writer, const Vector<String> &in_strings) {
	io_writer.u32(uint32_t(in_strings.size()));
	for (const String &text : in_strings) {
		const CharString utf8 = text.utf8();
		io_writer.u32(utf8.length() + 1);
		io_writer.raw(utf8.get_data(), utf8.length() + 1);
		io_writer.pad();
	}
}

static void _encode_packed(MarshalWriter &io_writer, const Variant &in_value) {
	switch (in_value.get_type()) {
		case Variant::PACKED_BYTE_ARRAY:
			_encode_packed_bytes(io_writer, in_value);
			break;
		case Variant::PACKED_INT32_ARRAY:
			_encode_packed_values<int32_t, int32_t>(io_writer, in_value);
			break;
		case Variant::PACKED_INT64_ARRAY:
			_encode_packed_values<int64_t, int64_t>(io_writer, in_value);
			break;
		case Variant::PACKED_FLOAT32_ARRAY:
			_encode_packed_values<float, float>(io_writer, in_value);
			break;
		case Variant::PACKED_FLOAT64_ARRAY:
			_encode_packed_values<double, double>(io_writer, in_value);
			break;
		case Variant::PACKED_STRING_ARRAY:
			_encode_packed_strings(io_writer, in_value);
			break;
		case Variant::PACKED_VECTOR2_ARRAY:
			_encode_packed_values<real_t, Vector2>(io_writer, in_value);
			break;
		case Variant::PACKED_VECTOR3_ARRAY:
			_encode_packed_values<real_t, Vector3>(io_writer, in_value);
			break;
		case Variant::PACKED_VECTOR4_ARRAY:
			_encode_packed_values<real_t, Vector4>(io_writer, in_value);
			break;
		default: // `PACKED_COLOR_ARRAY`, always single precision.
			_encode_packed_values<float, Color>(io_writer, in_value);
			break;
	}
}

static uint32_t _encode_header(const Variant &in_value, bool in_full_objects) {
	uint32_t header = in_value.get_type();
	switch (in_value.get_type()) {
		case Variant::INT: {
			const int64_t number = in_value;
			if (number > INT_MAX || number < INT_MIN) {
				header |= HEADER_DATA_FLAG_64;
			}
		} break;
		case Variant::FLOAT: {
			const double number = in_value;
			if (double(float(number)) != number) {
				header |= HEADER_DATA_FLAG_64;
			}
		} break;
		case Variant::OBJECT:
			if (!in_full_objects) {
				header |= HEADER_DATA_FLAG_OBJECT_AS_ID;
			}
			break;
		case Variant::DICTIONARY: {
			const Dictionary dict = in_value;
			header |= _container_type_kind(dict.get_key_type(), in_full_objects) << HEADER_TYPED_KEY_SHIFT;
			header |= _container_type_kind(dict.get_value_type(), in_full_objects) << HEADER_TYPED_VALUE_SHIFT;
		} break;
		case Variant::ARRAY: {
			const Array array = in_value;
			header |= _container_type_kind(array.get_element_type(), in_full_objects) << HEADER_TYPED_ARRAY_SHIFT;
		} break;
#ifdef REAL_T_IS_DOUBLE
		case Variant::VECTOR2:
		case Variant::VECTOR3:
		case Variant::VECTOR4:
		case Variant::PACKED_VECTOR2_ARRAY:
		case Variant::PACKED_VECTOR3_ARRAY:
		case Variant::PACKED_VECTOR4_ARRAY:
		case Variant::TRANSFORM2D:
		case Variant::TRANSFORM3D:
		case Variant::PROJECTION:
		case Variant::QUATERNION:
		case Variant::PLANE:
		case Variant::BASIS:
		case Variant::RECT2:
		case Variant::AABB:
			header |= HEADER_DATA_FLAG_64;
			break;
#endif // REAL_T_IS_DOUBLE
		default:
			break;
	}
	return header;
}

static Error _encode_body(MarshalWriter &io_writer, const Variant &in_value, uint32_t in_header) {
	const Variant::Type type = in_value.get_type();
	const bool wide = in_header & HEADER_DATA_FLAG_64;
	if (type >= Variant::PACKED_BYTE_ARRAY) {
		_encode_packed(io_writer, in_value);
		return OK;
	}
	if (type >= Variant::VECTOR2 && type <= Variant::COLOR) {
		_encode_math(io_writer, in_value);
		return OK;
	}

	switch (type) {
		case Variant::NIL:
		case Variant::CALLABLE:
			return OK;
		case Variant::BOOL:
			io_writer.u32(in_value.operator bool());
			return OK;
		case Variant::INT:
			wide ? io_writer.u64(in_value.operator uint64_t()) : io_writer.u32(in_value.operator uint32_t());
			return OK;
		case Variant::FLOAT:
			wide ? io_writer.one<double, double>(in_value) : io_writer.one<float, float>(in_value);
			return OK;
		case Variant::STRING:
		case Variant::STRING_NAME:
			io_writer.string(in_value);
			return OK;
		case Variant::ENTITY_PATH:
			_encode_entity_path(io_writer, in_value);
			return OK;
		case Variant::RID:
			io_writer.u64(in_value.operator ::RID().get_id());
			return OK;
		case Variant::OBJECT:
			if (io_writer.full_objects) {
				return _encode_full_object(io_writer, in_value.get_validated_object());
			}
			io_writer.u64(_marshalled_object_id(in_value.get_validated_object()));
			return OK;
		case Variant::SIGNAL: {
			const Signal signal = in_value;
			io_writer.string(signal.get_name());
			io_writer.u64(signal.get_object_id());
			return OK;
		}
		case Variant::DICTIONARY:
			return _encode_dictionary(io_writer, in_value);
		case Variant::ARRAY:
			return _encode_array(io_writer, in_value);
		default:
			RETURN_VALUE_AFTER_ERROR(ERR_BUG);
	}
}

Error encode_variant(const Variant &in_variant, uint8_t *out_buffer_arg, int &out_len_arg, bool in_full_objects, int in_depth) {
	RETURN_VALUE_IF_MSG(in_depth > Variant::MAX_RECURSION_DEPTH, ERR_OUT_OF_MEMORY, "Potential infinite recursion detected. Bailing.");
	MarshalWriter writer{ out_buffer_arg, in_full_objects, in_depth };
	Error err = OK;
	// The debugger can hold a freed object when it breaks. It is sent as null.
	if (in_variant.get_type() == Variant::OBJECT && !in_variant.get_validated_object()) {
		writer.u32(Variant::NIL);
	} else {
		const uint32_t header = _encode_header(in_variant, in_full_objects);
		writer.u32(header);
		err = _encode_body(writer, in_variant, header);
	}
	out_len_arg = writer.size;
	return err;
}

// Copies axis by axis, so padding added to `Vector3` would not reach the floats.
Vector<float> vector3_to_float32_array(const Vector3 *in_vecs, size_t in_count) {
	Vector<float> floats;
	floats.resize(in_count * 3);
	float *out = floats.ptrw();
	for (size_t i = 0; i < in_count; i++) {
		for (int axis = 0; axis < 3; axis++) {
			*out++ = in_vecs[i][axis];
		}
	}
	return floats;
}
