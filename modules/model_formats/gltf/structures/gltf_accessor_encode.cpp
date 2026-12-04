/**************************************************************************/
/*  gltf_accessor_encode.cpp                                              */

// Turns engine values into the bytes of new accessors.

#include "../gltf_state.h"
#include "gltf_accessor.h"

namespace {

typedef GLTFAccessor::GLTFComponentType ComponentType;

// A component type and the values it holds.
struct IntegerRange {
	ComponentType type;
	int64_t low;
	int64_t high;
};

constexpr IntegerRange SIGNED_RANGES[] = {
	{ GLTFAccessor::COMPONENT_TYPE_SIGNED_BYTE, INT8_MIN, INT8_MAX },
	{ GLTFAccessor::COMPONENT_TYPE_SIGNED_SHORT, INT16_MIN, INT16_MAX },
	{ GLTFAccessor::COMPONENT_TYPE_SIGNED_INT, INT32_MIN, INT32_MAX },
};

// glTF 3.7.2.1 keeps the largest value of each unsigned type out of indices.
constexpr IntegerRange UNSIGNED_RANGES[] = {
	{ GLTFAccessor::COMPONENT_TYPE_UNSIGNED_BYTE, 0, UINT8_MAX - 1 },
	{ GLTFAccessor::COMPONENT_TYPE_UNSIGNED_SHORT, 0, UINT16_MAX - 1 },
	{ GLTFAccessor::COMPONENT_TYPE_UNSIGNED_INT, 0, int64_t(UINT32_MAX) - 1 },
};

ComponentType smallest_signed_type(int64_t in_low, int64_t in_high) {
	for (const IntegerRange &range : SIGNED_RANGES) {
		if (in_low >= range.low && in_high <= range.high) {
			return range.type;
		}
	}
	return GLTFAccessor::COMPONENT_TYPE_SIGNED_LONG;
}

ComponentType smallest_unsigned_type(int64_t in_high) {
	for (const IntegerRange &range : UNSIGNED_RANGES) {
		if (in_high <= range.high) {
			return range.type;
		}
	}
	return GLTFAccessor::COMPONENT_TYPE_UNSIGNED_LONG;
}

template <typename Stored, typename Number>
void store(uint8_t *out_at, Number in_number) {
	const Stored value = in_number;
	memcpy(out_at, &value, sizeof(Stored));
}

// Returns false for a type that cannot be written. A list of cases, one a type.
template <typename Number>
bool try_store_component(uint8_t *out_at, Number in_number, ComponentType in_type) {
	switch (in_type) {
		case GLTFAccessor::COMPONENT_TYPE_SIGNED_BYTE:
			store<int8_t>(out_at, in_number);
			return true;
		case GLTFAccessor::COMPONENT_TYPE_UNSIGNED_BYTE:
			store<uint8_t>(out_at, in_number);
			return true;
		case GLTFAccessor::COMPONENT_TYPE_SIGNED_SHORT:
			store<int16_t>(out_at, in_number);
			return true;
		case GLTFAccessor::COMPONENT_TYPE_UNSIGNED_SHORT:
			store<uint16_t>(out_at, in_number);
			return true;
		case GLTFAccessor::COMPONENT_TYPE_SIGNED_INT:
			store<int32_t>(out_at, in_number);
			return true;
		case GLTFAccessor::COMPONENT_TYPE_UNSIGNED_INT:
			store<uint32_t>(out_at, in_number);
			return true;
		case GLTFAccessor::COMPONENT_TYPE_SINGLE_FLOAT:
			store<float>(out_at, in_number);
			return true;
		case GLTFAccessor::COMPONENT_TYPE_DOUBLE_FLOAT:
			store<double>(out_at, in_number);
			return true;
		case GLTFAccessor::COMPONENT_TYPE_HALF_FLOAT:
			store<uint16_t>(out_at, Math::make_half_float(in_number));
			return true;
		// A double holds fewer digits than a long, so large values round.
		case GLTFAccessor::COMPONENT_TYPE_SIGNED_LONG:
			store<int64_t>(out_at, in_number);
			return true;
		case GLTFAccessor::COMPONENT_TYPE_UNSIGNED_LONG:
			store<uint64_t>(out_at, in_number);
			return true;
		default:
			return false;
	}
}

// Plane, Quaternion and Rect2 hold four numbers but do not convert to Vector4.
Vector4 read_four(const Variant &in_value) {
	switch (in_value.get_type()) {
		case Variant::PLANE: {
			const Plane plane = in_value;
			return Vector4(plane.normal.x, plane.normal.y, plane.normal.z, plane.d);
		}
		case Variant::QUATERNION: {
			const Quaternion quaternion = in_value;
			return Vector4(quaternion.x, quaternion.y, quaternion.z, quaternion.w);
		}
		case Variant::RECT2: {
			const Rect2 rect = in_value;
			return Vector4(rect.position.x, rect.position.y, rect.size.x, rect.size.y);
		}
		default:
			return in_value;
	}
}

Vector4i read_four_integers(const Variant &in_value) {
	if (in_value.get_type() == Variant::RECT2I) {
		const Rect2i rect = in_value;
		return Vector4i(rect.position.x, rect.position.y, rect.size.x, rect.size.y);
	}
	return in_value;
}

// The numbers of one value, widened to doubles. Matrices are in column order.
struct Components {
	double values[16] = {};
	int64_t count = 0;

	template <typename Source>
	void take(const Source &in_source, int in_count) {
		for (int i = 0; i < in_count; i++) {
			values[count++] = in_source[i];
		}
	}
};

// A matrix gives the top left square that fits the accessor's vectors.
void take_matrix(Components &out_components, const Projection &in_matrix, int64_t in_vector_size) {
	const int side = in_vector_size == 16 ? 4 : (in_vector_size == 9 ? 3 : (in_vector_size == 4 ? 2 : 0));
	for (int column = 0; column < side; column++) {
		out_components.take(in_matrix.columns[column], side);
	}
}

// Returns false for a type an accessor cannot hold. A list of cases.
bool try_split_variant(const Variant &in_value, Variant::Type in_type, int64_t in_vector_size, Components &out_components) {
	switch (in_type) {
		case Variant::NIL:
		case Variant::BOOL:
		case Variant::INT:
		case Variant::FLOAT:
			out_components.values[out_components.count++] = in_value;
			return true;
		case Variant::PLANE:
		case Variant::QUATERNION:
		case Variant::RECT2:
			out_components.take(read_four(in_value), 4);
			return true;
		case Variant::VECTOR2:
		case Variant::VECTOR3:
		case Variant::VECTOR4:
			out_components.take(Vector4(in_value), 4);
			return true;
		case Variant::RECT2I:
		case Variant::VECTOR2I:
		case Variant::VECTOR3I:
		case Variant::VECTOR4I:
			out_components.take(read_four_integers(in_value), 4);
			return true;
		case Variant::COLOR:
			out_components.take(Color(in_value), 4);
			return true;
		case Variant::TRANSFORM2D:
		case Variant::BASIS:
		case Variant::TRANSFORM3D:
		case Variant::PROJECTION:
			take_matrix(out_components, in_value, in_vector_size);
			return true;
		default:
			return false;
	}
}

// Flattens typed elements into one list, in_size numbers from each.
template <typename Number, typename Element>
Vector<Number> flatten(const Vector<Element> &in_elements, int in_size) {
	Vector<Number> numbers;
	numbers.resize(in_elements.size() * in_size);
	Number *write = numbers.ptrw();
	for (int64_t i = 0; i < in_elements.size(); i++) {
		for (int component = 0; component < in_size; component++) {
			write[i * in_size + component] = in_elements[i][component];
		}
	}
	return numbers;
}

// Which vectors differ from the base, and all of them with tiny changes undone.
struct SparseSplit {
	PackedInt64Array changed_indices;
	PackedFloat64Array changed_values;
	PackedFloat64Array all_values;
	int64_t highest_index = 0;
};

// An empty base stands for all zeros.
SparseSplit split_sparse(const PackedVector3Array &in_vectors, const PackedVector3Array &in_base, double in_tolerance_multiplier) {
	SparseSplit split;
	for (int64_t i = 0; i < in_vectors.size(); i++) {
		const Vector3 base = in_base.is_empty() ? Vector3() : in_base[i];
		Vector3 vector = in_vectors[i];
		if (((vector - base) * in_tolerance_multiplier).is_zero_approx()) {
			vector = base;
		} else {
			split.highest_index = i;
			split.changed_indices.append(i);
			split.changed_values.append(vector.x);
			split.changed_values.append(vector.y);
			split.changed_values.append(vector.z);
		}
		split.all_values.append(vector.x);
		split.all_values.append(vector.y);
		split.all_values.append(vector.z);
	}
	return split;
}

} // namespace

GLTFAccessor::GLTFComponentType GLTFAccessor::get_minimal_integer_component_type_from_ints(const PackedInt64Array &in_numbers) {
	int64_t low = 0;
	int64_t high = 0;
	for (const int64_t number : in_numbers) {
		low = MIN(low, number);
		high = MAX(high, number);
	}
	return low < 0 ? smallest_signed_type(low, high) : smallest_unsigned_type(high);
}

void GLTFAccessor::_calculate_min_and_max(const PackedFloat64Array &in_numbers) {
	const int64_t vector_size = _get_vector_size();
	RETURN_IF(vector_size <= 0 || in_numbers.size() % vector_size != 0);
	min.resize_initialized(vector_size);
	max.resize_initialized(vector_size);
	for (int64_t start = 0; start < in_numbers.size(); start += vector_size) {
		for (int64_t component = 0; component < vector_size; component++) {
			const double number = in_numbers[start + component];
			min.write[component] = start == 0 ? number : MIN(number, min[component]);
			max.write[component] = start == 0 ? number : MAX(number, max[component]);
		}
	}
	// glTF 3.6.2.5: float bounds are read as single precision, so store them so.
	if (component_type == COMPONENT_TYPE_SINGLE_FLOAT) {
		for (int64_t i = 0; i < min.size(); i++) {
			min.write[i] = (float)min[i];
			max.write[i] = (float)max[i];
		}
	}
}

// glTF 3.6.2.2 forbids NaN and infinity.
PackedFloat64Array GLTFAccessor::_filter_numbers(const PackedFloat64Array &in_numbers) const {
	PackedFloat64Array filtered = in_numbers;
	for (int64_t i = 0; i < in_numbers.size(); i++) {
		const double number = in_numbers[i];
		if (!Math::is_finite(number)) {
			filtered.set(i, 0.0);
		} else if (component_type == COMPONENT_TYPE_SINGLE_FLOAT) {
			filtered.set(i, (float)number);
		}
	}
	return filtered;
}

template <typename Number>
PackedByteArray GLTFAccessor::_encode_numbers(const Vector<Number> &in_numbers) const {
	const int64_t component_bytes = _get_bytes_per_component(component_type);
	const int64_t byte_count = _get_padded_byte_count(component_bytes * in_numbers.size());
	const Padding padding = _get_padding();
	PackedByteArray bytes;
	// The gaps between matrix columns are written as zeros.
	bytes.resize_initialized(byte_count);
	uint8_t *write = bytes.ptrw();
	int64_t at = 0;
	for (int64_t i = 0; i < in_numbers.size(); i++) {
		if (!try_store_component(write + at, in_numbers[i], component_type)) {
			RETURN_VALUE_IF_MSG(component_type == COMPONENT_TYPE_NONE, bytes, "glTF export: Invalid component type 'NONE' for glTF accessor.");
			RETURN_VALUE_AFTER_ERROR_MSG(bytes, "glTF export: Orblit does not support writing glTF accessor components of type '" + itos(component_type) + "'.");
		}
		at += component_bytes;
		if (unlikely(padding.every > 0) && (i + 1) % padding.every == 0) {
			at += padding.skip;
		}
	}
	RETURN_VALUE_IF_MSG(at != byte_count, bytes, "glTF export: Accessor encoded data did not write exactly the expected number of bytes.");
	return bytes;
}

// Also sets the count and the bounds from the numbers.
PackedByteArray GLTFAccessor::encode_floats_as_bytes(const PackedFloat64Array &in_input_numbers) {
	const PackedFloat64Array filtered = _filter_numbers(in_input_numbers);
	count = filtered.size() / _get_vector_size();
	_calculate_min_and_max(filtered);
	return _encode_numbers(filtered);
}

PackedByteArray GLTFAccessor::encode_ints_as_bytes(const PackedInt64Array &in_input_numbers) {
	count = in_input_numbers.size() / _get_vector_size();
	_calculate_min_and_max(Variant(in_input_numbers));
	return _encode_numbers(in_input_numbers);
}

PackedFloat64Array GLTFAccessor::_encode_variants_as_floats(const Array &in_input_data, Variant::Type in_variant_type) const {
	const int64_t vector_size = _get_vector_size();
	PackedFloat64Array numbers;
	// Vectors wider than the value are padded with zeros.
	numbers.resize_initialized(in_input_data.size() * vector_size);
	double *write = numbers.ptrw();
	for (int64_t i = 0; i < in_input_data.size(); i++) {
		Components components;
		RETURN_VALUE_IF_MSG(!try_split_variant(in_input_data[i], in_variant_type, vector_size, components), PackedFloat64Array(), "glTF export: Cannot encode accessor from Variant of type " + Variant::get_type_name(in_variant_type) + ".");
		for (int64_t component = 0; component < MIN(vector_size, components.count); component++) {
			write[i * vector_size + component] = components.values[component];
		}
	}
	return numbers;
}

PackedByteArray GLTFAccessor::encode_variants_as_bytes(const Array &in_input_data, Variant::Type in_variant_type) {
	RETURN_VALUE_IF_MSG(_get_bytes_per_vector() == 0, PackedByteArray(), "glTF export: Cannot encode an accessor of this type.");
	const PackedFloat64Array numbers = _encode_variants_as_floats(in_input_data, in_variant_type);
	// Nothing to encode: the values were empty or of a type already reported.
	if (numbers.is_empty()) {
		return PackedByteArray();
	}
	return encode_floats_as_bytes(numbers);
}

// An identical accessor is used again rather than added twice.
GLTFAccessorIndex GLTFAccessor::_add_to_state(const Ref<GLTFState> &in_gltf_state, const Ref<GLTFAccessor> &in_accessor) {
	Vector<Ref<GLTFAccessor>> accessors = in_gltf_state->get_accessors();
	for (GLTFAccessorIndex i = 0; i < accessors.size(); i++) {
		if (in_accessor->is_equal_exact(accessors[i])) {
			return i;
		}
	}
	accessors.append(in_accessor);
	in_gltf_state->set_accessors(accessors);
	return accessors.size() - 1;
}

GLTFAccessorIndex GLTFAccessor::store_accessor_data_into_state(const Ref<GLTFState> &in_gltf_state, const PackedByteArray &in_data_bytes, const GLTFBufferView::ArrayBufferTarget in_buffer_view_target, const GLTFBufferIndex in_buffer_index, const bool in_deduplicate) {
	RETURN_VALUE_IF_MSG(in_data_bytes.is_empty(), -1, "glTF export: Cannot store nothing.");
	const int64_t vector_bytes = _get_bytes_per_vector();
	RETURN_VALUE_IF_MSG(vector_bytes == 0 || in_data_bytes.size() % vector_bytes != 0, -1, "glTF export: Tried to store an accessor with data that is not a multiple of the accessor's bytes per vector.");
	// This method is public, so the caller may not have set the count.
	count = in_data_bytes.size() / vector_bytes;

	// glTF 3.6.2.4: a view starts on a multiple of the component size, and
	// vertex attributes are spaced by a multiple of 4 bytes.
	int64_t byte_stride = -1;
	if (in_buffer_view_target == GLTFBufferView::TARGET_ARRAY_BUFFER) {
		byte_stride = vector_bytes;
		RETURN_VALUE_IF_MSG(byte_stride < 4 || byte_stride % 4 != 0, -1, "glTF export: Vertex attributes using TARGET_ARRAY_BUFFER must have a byte stride that is a multiple of 4 as required by section 3.6.2.4 of the glTF specification.");
	}
	const GLTFBufferViewIndex view = GLTFBufferView::write_new_buffer_view_into_state(in_gltf_state, in_data_bytes, _get_bytes_per_component(component_type), in_buffer_view_target, byte_stride, 0, in_deduplicate);
	RETURN_VALUE_IF_MSG(view == -1, -1, "glTF export: Accessor failed to write new buffer view into glTF state.");
	buffer_view = view;
	return _add_to_state(in_gltf_state, this);
}

GLTFAccessorIndex GLTFAccessor::_store_encoded(const Ref<GLTFState> &in_gltf_state, const PackedByteArray &in_data_bytes, const GLTFBufferView::ArrayBufferTarget in_buffer_view_target, const bool in_deduplicate) {
	RETURN_VALUE_IF_MSG(in_data_bytes.is_empty(), -1, "glTF export: Accessor failed to encode data as bytes (was the input data empty?).");
	return store_accessor_data_into_state(in_gltf_state, in_data_bytes, in_buffer_view_target, 0, in_deduplicate);
}

void GLTFAccessor::_store_sparse_indices_into_state(const Ref<GLTFState> &in_gltf_state, const PackedInt64Array &in_sparse_indices, const bool in_deduplicate) {
	const int64_t index_bytes = _get_bytes_per_component(sparse_indices_component_type);
	PackedByteArray bytes;
	bytes.resize_initialized(index_bytes * in_sparse_indices.size());
	uint8_t *write = bytes.ptrw();
	for (int64_t i = 0; i < in_sparse_indices.size(); i++) {
		RETURN_IF_MSG(!try_store_component(write + i * index_bytes, in_sparse_indices[i], sparse_indices_component_type), "glTF export: Invalid sparse indices component type '" + _get_component_type_name(sparse_indices_component_type) + "' for sparse accessor indices.");
	}
	// The view must start on a multiple of the index size.
	const GLTFBufferViewIndex view = GLTFBufferView::write_new_buffer_view_into_state(in_gltf_state, bytes, index_bytes, GLTFBufferView::TARGET_NONE, -1, 0, in_deduplicate);
	RETURN_IF_MSG(view == -1, "glTF export: Failed to write sparse indices into glTF state.");
	sparse_indices_buffer_view = view;
}

Ref<GLTFAccessor> GLTFAccessor::make_new_accessor_without_data(GLTFAccessorType in_accessor_type, GLTFComponentType in_component_type) {
	Ref<GLTFAccessor> accessor;
	accessor.instantiate();
	accessor->accessor_type = in_accessor_type;
	accessor->component_type = in_component_type;
	return accessor;
}

GLTFAccessorIndex GLTFAccessor::encode_new_accessor_from_colors(const Ref<GLTFState> &in_gltf_state, const PackedColorArray &in_input_data, const GLTFBufferView::ArrayBufferTarget in_buffer_view_target, const bool in_deduplicate) {
	RETURN_VALUE_IF_MSG(in_input_data.is_empty(), -1, "glTF export: Cannot encode an accessor from an empty array.");
	const Ref<GLTFAccessor> accessor = make_new_accessor_without_data(TYPE_VEC4, COMPONENT_TYPE_SINGLE_FLOAT);
	return accessor->_store_encoded(in_gltf_state, accessor->encode_floats_as_bytes(flatten<double>(in_input_data, 4)), in_buffer_view_target, in_deduplicate);
}

GLTFAccessorIndex GLTFAccessor::encode_new_accessor_from_float64s(const Ref<GLTFState> &in_gltf_state, const PackedFloat64Array &in_input_data, const GLTFBufferView::ArrayBufferTarget in_buffer_view_target, const bool in_deduplicate) {
	RETURN_VALUE_IF_MSG(in_input_data.is_empty(), -1, "glTF export: Cannot encode an accessor from an empty array.");
	const Ref<GLTFAccessor> accessor = make_new_accessor_without_data(TYPE_SCALAR, COMPONENT_TYPE_SINGLE_FLOAT);
	return accessor->_store_encoded(in_gltf_state, accessor->encode_floats_as_bytes(in_input_data), in_buffer_view_target, in_deduplicate);
}

GLTFAccessorIndex GLTFAccessor::encode_new_accessor_from_int32s(const Ref<GLTFState> &in_gltf_state, const PackedInt32Array &in_input_data, const GLTFBufferView::ArrayBufferTarget in_buffer_view_target, const bool in_deduplicate) {
	PackedInt64Array numbers;
	numbers.resize(in_input_data.size());
	for (int64_t i = 0; i < in_input_data.size(); i++) {
		numbers.set(i, in_input_data[i]);
	}
	return encode_new_accessor_from_int64s(in_gltf_state, numbers, in_buffer_view_target, in_deduplicate);
}

GLTFAccessorIndex GLTFAccessor::encode_new_accessor_from_int64s(const Ref<GLTFState> &in_gltf_state, const PackedInt64Array &in_input_data, const GLTFBufferView::ArrayBufferTarget in_buffer_view_target, const bool in_deduplicate) {
	RETURN_VALUE_IF_MSG(in_input_data.is_empty(), -1, "glTF export: Cannot encode an accessor from an empty array.");
	const Ref<GLTFAccessor> accessor = make_new_accessor_without_data(TYPE_SCALAR, get_minimal_integer_component_type_from_ints(in_input_data));
	return accessor->_store_encoded(in_gltf_state, accessor->encode_ints_as_bytes(in_input_data), in_buffer_view_target, in_deduplicate);
}

GLTFAccessorIndex GLTFAccessor::encode_new_accessor_from_quaternions(const Ref<GLTFState> &in_gltf_state, const Vector<Quaternion> &in_input_data, const GLTFBufferView::ArrayBufferTarget in_buffer_view_target, const bool in_deduplicate) {
	RETURN_VALUE_IF_MSG(in_input_data.is_empty(), -1, "glTF export: Cannot encode an accessor from an empty array.");
	const Ref<GLTFAccessor> accessor = make_new_accessor_without_data(TYPE_VEC4, COMPONENT_TYPE_SINGLE_FLOAT);
	return accessor->_store_encoded(in_gltf_state, accessor->encode_floats_as_bytes(flatten<double>(in_input_data, 4)), in_buffer_view_target, in_deduplicate);
}

GLTFAccessorIndex GLTFAccessor::encode_new_accessor_from_variants(const Ref<GLTFState> &in_gltf_state, const Array &in_input_data, Variant::Type in_variant_type, GLTFAccessorType in_accessor_type, GLTFComponentType in_component_type, const GLTFBufferView::ArrayBufferTarget in_buffer_view_target, const bool in_deduplicate) {
	RETURN_VALUE_IF_MSG(in_input_data.is_empty(), -1, "glTF export: Cannot encode an accessor from an empty array.");
	const Ref<GLTFAccessor> accessor = make_new_accessor_without_data(in_accessor_type, in_component_type);
	return accessor->_store_encoded(in_gltf_state, accessor->encode_variants_as_bytes(in_input_data, in_variant_type), in_buffer_view_target, in_deduplicate);
}

GLTFAccessorIndex GLTFAccessor::encode_new_accessor_from_vector2s(const Ref<GLTFState> &in_gltf_state, const PackedVector2Array &in_input_data, const GLTFBufferView::ArrayBufferTarget in_buffer_view_target, const bool in_deduplicate) {
	RETURN_VALUE_IF_MSG(in_input_data.is_empty(), -1, "glTF export: Cannot encode an accessor from an empty array.");
	const Ref<GLTFAccessor> accessor = make_new_accessor_without_data(TYPE_VEC2, COMPONENT_TYPE_SINGLE_FLOAT);
	return accessor->_store_encoded(in_gltf_state, accessor->encode_floats_as_bytes(flatten<double>(in_input_data, 2)), in_buffer_view_target, in_deduplicate);
}

GLTFAccessorIndex GLTFAccessor::encode_new_accessor_from_vector3s(const Ref<GLTFState> &in_gltf_state, const PackedVector3Array &in_input_data, const GLTFBufferView::ArrayBufferTarget in_buffer_view_target, const bool in_deduplicate) {
	RETURN_VALUE_IF_MSG(in_input_data.is_empty(), -1, "glTF export: Cannot encode an accessor from an empty array.");
	const Ref<GLTFAccessor> accessor = make_new_accessor_without_data(TYPE_VEC3, COMPONENT_TYPE_SINGLE_FLOAT);
	return accessor->_store_encoded(in_gltf_state, accessor->encode_floats_as_bytes(flatten<double>(in_input_data, 3)), in_buffer_view_target, in_deduplicate);
}

GLTFAccessorIndex GLTFAccessor::encode_new_accessor_from_vector4s(const Ref<GLTFState> &in_gltf_state, const PackedVector4Array &in_input_data, const GLTFBufferView::ArrayBufferTarget in_buffer_view_target, const bool in_deduplicate) {
	RETURN_VALUE_IF_MSG(in_input_data.is_empty(), -1, "glTF export: Cannot encode an accessor from an empty array.");
	const Ref<GLTFAccessor> accessor = make_new_accessor_without_data(TYPE_VEC4, COMPONENT_TYPE_SINGLE_FLOAT);
	return accessor->_store_encoded(in_gltf_state, accessor->encode_floats_as_bytes(flatten<double>(in_input_data, 4)), in_buffer_view_target, in_deduplicate);
}

GLTFAccessorIndex GLTFAccessor::encode_new_accessor_from_vector4is(const Ref<GLTFState> &in_gltf_state, const Vector<Vector4i> &in_input_data, const GLTFBufferView::ArrayBufferTarget in_buffer_view_target, const bool in_deduplicate) {
	RETURN_VALUE_IF_MSG(in_input_data.is_empty(), -1, "glTF export: Cannot encode an accessor from an empty array.");
	const PackedInt64Array numbers = flatten<int64_t>(in_input_data, 4);
	const Ref<GLTFAccessor> accessor = make_new_accessor_without_data(TYPE_VEC4, get_minimal_integer_component_type_from_ints(numbers));
	return accessor->_store_encoded(in_gltf_state, accessor->encode_ints_as_bytes(numbers), in_buffer_view_target, in_deduplicate);
}

// Stores only the vectors that differ from the base, when that is smaller.
GLTFAccessorIndex GLTFAccessor::encode_new_sparse_accessor_from_vec3s(const Ref<GLTFState> &in_gltf_state, const PackedVector3Array &in_input_data, const PackedVector3Array &in_base_reference_data, const double in_tolerance_multiplier, const GLTFBufferView::ArrayBufferTarget in_main_buffer_view_target, const bool in_deduplicate) {
	const int64_t size = in_input_data.size();
	RETURN_VALUE_IF_MSG(size == 0, -1, "glTF export: Cannot encode an accessor from an empty array.");
	RETURN_VALUE_IF_MSG(!in_base_reference_data.is_empty() && in_base_reference_data.size() != size, -1, "glTF export: Base reference data must either be empty, or have the same size as the main input data.");
	const SparseSplit split = split_sparse(in_input_data, in_base_reference_data, in_tolerance_multiplier);
	const Ref<GLTFAccessor> accessor = make_new_accessor_without_data(TYPE_VEC3, COMPONENT_TYPE_SINGLE_FLOAT);

	const int64_t float_bytes = _get_bytes_per_component(COMPONENT_TYPE_SINGLE_FLOAT);
	const GLTFComponentType index_type = smallest_unsigned_type(split.highest_index);
	const int64_t sparse_bytes = _get_bytes_per_component(index_type) * split.changed_indices.size() + float_bytes * split.changed_values.size();
	// The extra JSON of a sparse accessor is a little under 200 characters.
	constexpr int64_t SPARSE_JSON_BYTES = 200;
	if (sparse_bytes + SPARSE_JSON_BYTES >= float_bytes * 3 * size) {
		// The tidied values, so both forms hold the same data.
		return accessor->_store_encoded(in_gltf_state, accessor->encode_floats_as_bytes(split.all_values), in_main_buffer_view_target, in_deduplicate);
	}

	if (!split.changed_indices.is_empty()) {
		accessor->sparse_count = split.changed_indices.size();
		accessor->sparse_indices_component_type = index_type;
		accessor->_store_sparse_indices_into_state(in_gltf_state, split.changed_indices, in_deduplicate);
		const PackedByteArray value_bytes = accessor->encode_floats_as_bytes(split.changed_values);
		RETURN_VALUE_IF_MSG(value_bytes.is_empty(), -1, "glTF export: Accessor failed to encode sparse values as bytes.");
		// Sparse values are never a vertex attribute, whatever the target.
		accessor->sparse_values_buffer_view = GLTFBufferView::write_new_buffer_view_into_state(in_gltf_state, value_bytes, float_bytes, GLTFBufferView::TARGET_NONE, -1, 0, in_deduplicate);
	}

	// With no base there is no dense data, only a count and bounds.
	if (in_base_reference_data.is_empty()) {
		accessor->count = size;
		accessor->_calculate_min_and_max(accessor->_filter_numbers(split.all_values));
		return _add_to_state(in_gltf_state, accessor);
	}
	return accessor->_store_encoded(in_gltf_state, accessor->encode_floats_as_bytes(flatten<double>(in_base_reference_data, 3)), in_main_buffer_view_target, in_deduplicate);
}
