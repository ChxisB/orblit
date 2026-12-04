/**************************************************************************/
/*  gltf_accessor.cpp                                                     */

#include "gltf_accessor.h"

#include "../gltf_state.h"

#include "core/object/class_registry.h"

void GLTFAccessor::register_members() {
	BIND_ENUM_VALUE(TYPE_SCALAR);
	BIND_ENUM_VALUE(TYPE_VEC2);
	BIND_ENUM_VALUE(TYPE_VEC3);
	BIND_ENUM_VALUE(TYPE_VEC4);
	BIND_ENUM_VALUE(TYPE_MAT2);
	BIND_ENUM_VALUE(TYPE_MAT3);
	BIND_ENUM_VALUE(TYPE_MAT4);

	BIND_ENUM_VALUE(COMPONENT_TYPE_NONE);
	BIND_ENUM_VALUE(COMPONENT_TYPE_SIGNED_BYTE);
	BIND_ENUM_VALUE(COMPONENT_TYPE_UNSIGNED_BYTE);
	BIND_ENUM_VALUE(COMPONENT_TYPE_SIGNED_SHORT);
	BIND_ENUM_VALUE(COMPONENT_TYPE_UNSIGNED_SHORT);
	BIND_ENUM_VALUE(COMPONENT_TYPE_SIGNED_INT);
	BIND_ENUM_VALUE(COMPONENT_TYPE_UNSIGNED_INT);
	BIND_ENUM_VALUE(COMPONENT_TYPE_SINGLE_FLOAT);
	BIND_ENUM_VALUE(COMPONENT_TYPE_DOUBLE_FLOAT);
	BIND_ENUM_VALUE(COMPONENT_TYPE_HALF_FLOAT);
	BIND_ENUM_VALUE(COMPONENT_TYPE_SIGNED_LONG);
	BIND_ENUM_VALUE(COMPONENT_TYPE_UNSIGNED_LONG);

	ClassRegistry::bind_static_method("GLTFAccessor", D_METHOD("from_dictionary", "dictionary"), &GLTFAccessor::from_dictionary);
	ClassRegistry::bind_method(D_METHOD("to_dictionary"), &GLTFAccessor::to_dictionary);

	ClassRegistry::bind_method(D_METHOD("get_buffer_view"), &GLTFAccessor::get_buffer_view);
	ClassRegistry::bind_method(D_METHOD("set_buffer_view", "buffer_view"), &GLTFAccessor::set_buffer_view);
	ClassRegistry::bind_method(D_METHOD("get_byte_offset"), &GLTFAccessor::get_byte_offset);
	ClassRegistry::bind_method(D_METHOD("set_byte_offset", "byte_offset"), &GLTFAccessor::set_byte_offset);
	ClassRegistry::bind_method(D_METHOD("get_component_type"), &GLTFAccessor::get_component_type);
	ClassRegistry::bind_method(D_METHOD("set_component_type", "component_type"), &GLTFAccessor::set_component_type);
	ClassRegistry::bind_method(D_METHOD("get_normalized"), &GLTFAccessor::get_normalized);
	ClassRegistry::bind_method(D_METHOD("set_normalized", "normalized"), &GLTFAccessor::set_normalized);
	ClassRegistry::bind_method(D_METHOD("get_count"), &GLTFAccessor::get_count);
	ClassRegistry::bind_method(D_METHOD("set_count", "count"), &GLTFAccessor::set_count);
	ClassRegistry::bind_method(D_METHOD("get_accessor_type"), &GLTFAccessor::get_accessor_type);
	ClassRegistry::bind_method(D_METHOD("set_accessor_type", "accessor_type"), &GLTFAccessor::set_accessor_type);
	ClassRegistry::bind_method(D_METHOD("get_min"), &GLTFAccessor::get_min);
	ClassRegistry::bind_method(D_METHOD("set_min", "min"), &GLTFAccessor::set_min);
	ClassRegistry::bind_method(D_METHOD("get_max"), &GLTFAccessor::get_max);
	ClassRegistry::bind_method(D_METHOD("set_max", "max"), &GLTFAccessor::set_max);
	ClassRegistry::bind_method(D_METHOD("get_sparse_count"), &GLTFAccessor::get_sparse_count);
	ClassRegistry::bind_method(D_METHOD("set_sparse_count", "sparse_count"), &GLTFAccessor::set_sparse_count);
	ClassRegistry::bind_method(D_METHOD("get_sparse_indices_buffer_view"), &GLTFAccessor::get_sparse_indices_buffer_view);
	ClassRegistry::bind_method(D_METHOD("set_sparse_indices_buffer_view", "sparse_indices_buffer_view"), &GLTFAccessor::set_sparse_indices_buffer_view);
	ClassRegistry::bind_method(D_METHOD("get_sparse_indices_byte_offset"), &GLTFAccessor::get_sparse_indices_byte_offset);
	ClassRegistry::bind_method(D_METHOD("set_sparse_indices_byte_offset", "sparse_indices_byte_offset"), &GLTFAccessor::set_sparse_indices_byte_offset);
	ClassRegistry::bind_method(D_METHOD("get_sparse_indices_component_type"), &GLTFAccessor::get_sparse_indices_component_type);
	ClassRegistry::bind_method(D_METHOD("set_sparse_indices_component_type", "sparse_indices_component_type"), &GLTFAccessor::set_sparse_indices_component_type);
	ClassRegistry::bind_method(D_METHOD("get_sparse_values_buffer_view"), &GLTFAccessor::get_sparse_values_buffer_view);
	ClassRegistry::bind_method(D_METHOD("set_sparse_values_buffer_view", "sparse_values_buffer_view"), &GLTFAccessor::set_sparse_values_buffer_view);
	ClassRegistry::bind_method(D_METHOD("get_sparse_values_byte_offset"), &GLTFAccessor::get_sparse_values_byte_offset);
	ClassRegistry::bind_method(D_METHOD("set_sparse_values_byte_offset", "sparse_values_byte_offset"), &GLTFAccessor::set_sparse_values_byte_offset);

	ADD_PROPERTY(PropertyInfo(Variant::INT, "buffer_view"), "set_buffer_view", "get_buffer_view"); // GLTFBufferViewIndex
	ADD_PROPERTY(PropertyInfo(Variant::INT, "byte_offset"), "set_byte_offset", "get_byte_offset"); // int
	ADD_PROPERTY(PropertyInfo(Variant::INT, "component_type"), "set_component_type", "get_component_type"); // int
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "normalized"), "set_normalized", "get_normalized"); // bool
	ADD_PROPERTY(PropertyInfo(Variant::INT, "count"), "set_count", "get_count"); // int
	ADD_PROPERTY(PropertyInfo(Variant::INT, "accessor_type"), "set_accessor_type", "get_accessor_type"); // GLTFAccessor::GLTFAccessorType
	ADD_PROPERTY(PropertyInfo(Variant::PACKED_FLOAT64_ARRAY, "min"), "set_min", "get_min"); // Vector<real_t>
	ADD_PROPERTY(PropertyInfo(Variant::PACKED_FLOAT64_ARRAY, "max"), "set_max", "get_max"); // Vector<real_t>
	ADD_PROPERTY(PropertyInfo(Variant::INT, "sparse_count"), "set_sparse_count", "get_sparse_count"); // int
	ADD_PROPERTY(PropertyInfo(Variant::INT, "sparse_indices_buffer_view"), "set_sparse_indices_buffer_view", "get_sparse_indices_buffer_view"); // int
	ADD_PROPERTY(PropertyInfo(Variant::INT, "sparse_indices_byte_offset"), "set_sparse_indices_byte_offset", "get_sparse_indices_byte_offset"); // int
	ADD_PROPERTY(PropertyInfo(Variant::INT, "sparse_indices_component_type"), "set_sparse_indices_component_type", "get_sparse_indices_component_type"); // int
	ADD_PROPERTY(PropertyInfo(Variant::INT, "sparse_values_buffer_view"), "set_sparse_values_buffer_view", "get_sparse_values_buffer_view"); // int
	ADD_PROPERTY(PropertyInfo(Variant::INT, "sparse_values_byte_offset"), "set_sparse_values_byte_offset", "get_sparse_values_byte_offset"); // int
}

// Property getters and setters.

GLTFBufferViewIndex GLTFAccessor::get_buffer_view() const {
	return buffer_view;
}

void GLTFAccessor::set_buffer_view(GLTFBufferViewIndex in_buffer_view) {
	buffer_view = in_buffer_view;
}

int64_t GLTFAccessor::get_byte_offset() const {
	return byte_offset;
}

void GLTFAccessor::set_byte_offset(int64_t in_byte_offset) {
	byte_offset = in_byte_offset;
}

GLTFAccessor::GLTFComponentType GLTFAccessor::get_component_type() const {
	return component_type;
}

void GLTFAccessor::set_component_type(GLTFComponentType in_component_type) {
	component_type = in_component_type;
}

bool GLTFAccessor::get_normalized() const {
	return normalized;
}

void GLTFAccessor::set_normalized(bool in_normalized) {
	normalized = in_normalized;
}

int64_t GLTFAccessor::get_count() const {
	return count;
}

void GLTFAccessor::set_count(int64_t in_count) {
	count = in_count;
}

GLTFAccessor::GLTFAccessorType GLTFAccessor::get_accessor_type() const {
	return accessor_type;
}

void GLTFAccessor::set_accessor_type(GLTFAccessorType in_accessor_type) {
	accessor_type = in_accessor_type;
}

Vector<double> GLTFAccessor::get_min() const {
	return min;
}

void GLTFAccessor::set_min(const Vector<double> &in_min) {
	min = in_min;
}

Vector<double> GLTFAccessor::get_max() const {
	return max;
}

void GLTFAccessor::set_max(const Vector<double> &in_max) {
	max = in_max;
}

int64_t GLTFAccessor::get_sparse_count() const {
	return sparse_count;
}

void GLTFAccessor::set_sparse_count(int64_t in_sparse_count) {
	sparse_count = in_sparse_count;
}

GLTFBufferViewIndex GLTFAccessor::get_sparse_indices_buffer_view() const {
	return sparse_indices_buffer_view;
}

void GLTFAccessor::set_sparse_indices_buffer_view(GLTFBufferViewIndex in_sparse_indices_buffer_view) {
	sparse_indices_buffer_view = in_sparse_indices_buffer_view;
}

int64_t GLTFAccessor::get_sparse_indices_byte_offset() const {
	return sparse_indices_byte_offset;
}

void GLTFAccessor::set_sparse_indices_byte_offset(int64_t in_sparse_indices_byte_offset) {
	sparse_indices_byte_offset = in_sparse_indices_byte_offset;
}

GLTFAccessor::GLTFComponentType GLTFAccessor::get_sparse_indices_component_type() const {
	return sparse_indices_component_type;
}

void GLTFAccessor::set_sparse_indices_component_type(GLTFComponentType in_sparse_indices_component_type) {
	sparse_indices_component_type = in_sparse_indices_component_type;
}

GLTFBufferViewIndex GLTFAccessor::get_sparse_values_buffer_view() const {
	return sparse_values_buffer_view;
}

void GLTFAccessor::set_sparse_values_buffer_view(GLTFBufferViewIndex in_sparse_values_buffer_view) {
	sparse_values_buffer_view = in_sparse_values_buffer_view;
}

int64_t GLTFAccessor::get_sparse_values_byte_offset() const {
	return sparse_values_byte_offset;
}

void GLTFAccessor::set_sparse_values_byte_offset(int64_t in_sparse_values_byte_offset) {
	sparse_values_byte_offset = in_sparse_values_byte_offset;
}

namespace {

struct ComponentKind {
	GLTFAccessor::GLTFComponentType type;
	const char *name; // For messages only. Files hold the number.
	int64_t bytes;
	bool is_float;
};

constexpr ComponentKind COMPONENT_KINDS[] = {
	{ GLTFAccessor::COMPONENT_TYPE_NONE, "None", 0, false },
	{ GLTFAccessor::COMPONENT_TYPE_SIGNED_BYTE, "Byte", 1, false },
	{ GLTFAccessor::COMPONENT_TYPE_UNSIGNED_BYTE, "UByte", 1, false },
	{ GLTFAccessor::COMPONENT_TYPE_SIGNED_SHORT, "Short", 2, false },
	{ GLTFAccessor::COMPONENT_TYPE_UNSIGNED_SHORT, "UShort", 2, false },
	{ GLTFAccessor::COMPONENT_TYPE_SIGNED_INT, "Int", 4, false },
	{ GLTFAccessor::COMPONENT_TYPE_UNSIGNED_INT, "UInt", 4, false },
	{ GLTFAccessor::COMPONENT_TYPE_SINGLE_FLOAT, "Float", 4, true },
	{ GLTFAccessor::COMPONENT_TYPE_DOUBLE_FLOAT, "Double", 8, true },
	{ GLTFAccessor::COMPONENT_TYPE_HALF_FLOAT, "Half", 2, true },
	{ GLTFAccessor::COMPONENT_TYPE_SIGNED_LONG, "Long", 8, false },
	{ GLTFAccessor::COMPONENT_TYPE_UNSIGNED_LONG, "ULong", 8, false },
};

const ComponentKind *find_component_kind(GLTFAccessor::GLTFComponentType in_type) {
	for (const ComponentKind &kind : COMPONENT_KINDS) {
		if (kind.type == in_type) {
			return &kind;
		}
	}
	return nullptr;
}

struct AccessorKind {
	const char *name;
	int64_t vector_size;
};

// In the order of GLTFAccessorType.
constexpr AccessorKind ACCESSOR_KINDS[] = {
	{ "SCALAR", 1 },
	{ "VEC2", 2 },
	{ "VEC3", 3 },
	{ "VEC4", 4 },
	{ "MAT2", 4 },
	{ "MAT3", 9 },
	{ "MAT4", 16 },
};

constexpr int ACCESSOR_KIND_COUNT = std_size(ACCESSOR_KINDS);

const AccessorKind *find_accessor_kind(int in_type) {
	return in_type >= 0 && in_type < ACCESSOR_KIND_COUNT ? &ACCESSOR_KINDS[in_type] : nullptr;
}

} // namespace

String GLTFAccessor::_get_component_type_name(const GLTFComponentType in_component_type) {
	const ComponentKind *kind = find_component_kind(in_component_type);
	return kind ? kind->name : "<Error>";
}

int64_t GLTFAccessor::_get_bytes_per_component(const GLTFComponentType in_component_type) {
	const ComponentKind *kind = find_component_kind(in_component_type);
	RETURN_VALUE_IF(!kind || kind->bytes == 0, 0);
	return kind->bytes;
}

GLTFAccessor::GLTFAccessorType GLTFAccessor::_get_accessor_type_from_str(const String &in_name) {
	for (int type = 0; type < ACCESSOR_KIND_COUNT; type++) {
		if (in_name == ACCESSOR_KINDS[type].name) {
			return GLTFAccessorType(type);
		}
	}
	RETURN_VALUE_AFTER_ERROR(TYPE_SCALAR);
}

String GLTFAccessor::_get_accessor_type_name() const {
	const AccessorKind *kind = find_accessor_kind(accessor_type);
	RETURN_VALUE_IF(!kind, "SCALAR");
	return kind->name;
}

int64_t GLTFAccessor::_get_vector_size() const {
	const AccessorKind *kind = find_accessor_kind(accessor_type);
	RETURN_VALUE_IF(!kind, 0);
	return kind->vector_size;
}

GLTFAccessor::Padding GLTFAccessor::_get_padding() const {
	const ComponentKind *kind = find_component_kind(component_type);
	// Only the small integer types leave a matrix column short of 4 bytes.
	if (!kind || kind->is_float) {
		return {};
	}
	if (kind->bytes == 1 && accessor_type == TYPE_MAT2) {
		return { 2, 2, 2 };
	}
	if (kind->bytes == 1 && accessor_type == TYPE_MAT3) {
		return { 3, 3, 1 };
	}
	if (kind->bytes == 2 && accessor_type == TYPE_MAT3) {
		return { 6, 3, 2 };
	}
	return {};
}

int64_t GLTFAccessor::_get_padded_byte_count(int64_t in_byte_count) const {
	const Padding padding = _get_padding();
	if (padding.column_bytes == 0) {
		return in_byte_count;
	}
	const int64_t padded_column = (padding.column_bytes + 3) / 4 * 4;
	return in_byte_count * padded_column / padding.column_bytes;
}

int64_t GLTFAccessor::_get_bytes_per_vector() const {
	return _get_padded_byte_count(_get_bytes_per_component(component_type) * _get_vector_size());
}

bool GLTFAccessor::is_equal_exact(const Ref<GLTFAccessor> &in_other) const {
	if (in_other.is_null()) {
		return false;
	}
	const GLTFAccessor &other = **in_other;
	const bool same_layout = buffer_view == other.buffer_view && byte_offset == other.byte_offset && component_type == other.component_type && accessor_type == other.accessor_type;
	const bool same_values = normalized == other.normalized && count == other.count && min == other.min && max == other.max;
	const bool same_indices = sparse_count == other.sparse_count && sparse_indices_buffer_view == other.sparse_indices_buffer_view && sparse_indices_byte_offset == other.sparse_indices_byte_offset && sparse_indices_component_type == other.sparse_indices_component_type;
	const bool same_replacements = sparse_values_buffer_view == other.sparse_values_buffer_view && sparse_values_byte_offset == other.sparse_values_byte_offset;
	return same_layout && same_values && same_indices && same_replacements;
}

// Dictionary conversion, to the accessor schema of glTF 2.0:
// https://github.com/KhronosGroup/glTF/blob/main/specification/2.0/schema/accessor.schema.json

Ref<GLTFAccessor> GLTFAccessor::from_dictionary(const Dictionary &in_dictionary) {
	Ref<GLTFAccessor> accessor;
	accessor.instantiate();
	// An absent bufferView means the accessor holds zeros.
	accessor->buffer_view = in_dictionary.get("bufferView", accessor->buffer_view);
	accessor->byte_offset = in_dictionary.get("byteOffset", accessor->byte_offset);
	accessor->component_type = GLTFComponentType((int32_t)in_dictionary.get("componentType", accessor->component_type));
	accessor->count = in_dictionary.get("count", accessor->count);
	if (accessor->count <= 0) {
		PRINT_ERROR("glTF import: Invalid accessor count " + itos(accessor->count) + " for accessor. Accessor count must be greater than 0.");
	}
	accessor->max = in_dictionary.get("max", accessor->max);
	accessor->min = in_dictionary.get("min", accessor->min);
	accessor->normalized = in_dictionary.get("normalized", accessor->normalized);
	if (in_dictionary.has("sparse") && !accessor->_try_read_sparse(in_dictionary["sparse"])) {
		return accessor;
	}
	accessor->accessor_type = _get_accessor_type_from_str(in_dictionary["type"]);
	return accessor;
}

// Stops at the first missing required key and keeps what it read.
bool GLTFAccessor::_try_read_sparse(const Dictionary &in_sparse) {
	RETURN_VALUE_IF(!in_sparse.has("count"), false);
	sparse_count = in_sparse["count"];

	RETURN_VALUE_IF(!in_sparse.has("indices"), false);
	const Dictionary indices = in_sparse["indices"];
	RETURN_VALUE_IF(!indices.has("bufferView"), false);
	sparse_indices_buffer_view = indices["bufferView"];
	RETURN_VALUE_IF(!indices.has("componentType"), false);
	sparse_indices_component_type = GLTFComponentType((int32_t)indices["componentType"]);
	sparse_indices_byte_offset = indices.get("byteOffset", sparse_indices_byte_offset);

	RETURN_VALUE_IF(!in_sparse.has("values"), false);
	const Dictionary values = in_sparse["values"];
	RETURN_VALUE_IF(!values.has("bufferView"), false);
	sparse_values_buffer_view = values["bufferView"];
	sparse_values_byte_offset = values.get("byteOffset", sparse_values_byte_offset);
	return true;
}

// The key order is the order written to the file.
Dictionary GLTFAccessor::to_dictionary() const {
	Dictionary dictionary;
	if (buffer_view != -1) {
		// byteOffset must be left out along with bufferView.
		if (byte_offset > 0) {
			dictionary["byteOffset"] = byte_offset;
		}
		dictionary["bufferView"] = buffer_view;
	}
	dictionary["componentType"] = component_type;
	dictionary["count"] = count;

	const ComponentKind *kind = find_component_kind(component_type);
	if (component_type == COMPONENT_TYPE_NONE) {
		PRINT_ERROR("glTF export: Invalid component type 'NONE' for glTF accessor.");
	} else if (kind && kind->is_float) {
		dictionary["max"] = max;
		dictionary["min"] = min;
	} else if (kind) {
		dictionary["max"] = PackedInt64Array(Variant(max));
		dictionary["min"] = PackedInt64Array(Variant(min));
	}

	dictionary["normalized"] = normalized;
	dictionary["type"] = _get_accessor_type_name();
	if (sparse_count > 0) {
		dictionary["sparse"] = _sparse_to_dictionary();
	}
	return dictionary;
}

Dictionary GLTFAccessor::_sparse_to_dictionary() const {
	Dictionary indices;
	indices["bufferView"] = sparse_indices_buffer_view;
	indices["componentType"] = sparse_indices_component_type;
	if (sparse_indices_byte_offset > 0) {
		indices["byteOffset"] = sparse_indices_byte_offset;
	}
	Dictionary values;
	values["bufferView"] = sparse_values_buffer_view;
	if (sparse_values_byte_offset > 0) {
		values["byteOffset"] = sparse_values_byte_offset;
	}
	Dictionary sparse;
	sparse["count"] = sparse_count;
	sparse["indices"] = indices;
	sparse["values"] = values;
	return sparse;
}
