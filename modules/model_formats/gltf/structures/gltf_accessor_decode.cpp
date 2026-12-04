/**************************************************************************/
/*  gltf_accessor_decode.cpp                                              */

// Turns the bytes of an accessor into engine values.

#include "../gltf_state.h"
#include "gltf_accessor.h"

namespace {

// Where the numbers of a block sit, and how far apart.
struct Spacing {
	int64_t start;
	int64_t component_bytes;
	// Gaps inside a matrix, to align its columns.
	int64_t padding_every;
	int64_t padding_bytes;
	// Gaps between vectors, when the buffer view has a wide stride.
	int64_t stride_every;
	int64_t stride_bytes;
};

// How the stored numbers are to be read.
struct Encoding {
	GLTFAccessor::GLTFComponentType type;
	bool normalized;
};

template <typename Stored>
Stored load(const uint8_t *in_at) {
	Stored value;
	memcpy(&value, in_at, sizeof(Stored));
	return value;
}

template <typename Stored, typename T, typename Convert>
void read_spaced(const uint8_t *in_bytes, const Spacing &in_spacing, Vector<T> &out_numbers, Convert in_convert) {
	T *write = out_numbers.ptrw();
	int64_t at = in_spacing.start;
	for (int64_t i = 0; i < out_numbers.size(); i++) {
		write[i] = in_convert(load<Stored>(in_bytes + at));
		at += in_spacing.component_bytes;
		// Padding and stride gaps both apply. Two interleaved MAT3 byte
		// accessors look like AAA0 AAA0 AAA0 BBB0 BBB0 BBB0.
		if (unlikely(in_spacing.padding_every > 0) && (i + 1) % in_spacing.padding_every == 0) {
			at += in_spacing.padding_bytes;
		}
		if (unlikely(in_spacing.stride_every > 0) && (i + 1) % in_spacing.stride_every == 0) {
			at += in_spacing.stride_bytes;
		}
	}
}

// Reads integers and floats. A full scale above zero maps a normalized integer
// to -1..1, as glTF 3.11 defines.
template <typename Stored, typename T>
void read_scaled(const uint8_t *in_bytes, const Spacing &in_spacing, Vector<T> &out_numbers, double in_full_scale) {
	read_spaced<Stored>(in_bytes, in_spacing, out_numbers, [in_full_scale](Stored in_value) {
		return in_full_scale > 0 ? T(MAX(double(in_value) / in_full_scale, -1.0)) : T(in_value);
	});
}

// A list of cases, one a component type.
template <typename T>
void read_components(const uint8_t *in_bytes, const Spacing &in_spacing, const Encoding &in_encoding, Vector<T> &out_numbers) {
	const bool normalized = in_encoding.normalized;
	switch (in_encoding.type) {
		case GLTFAccessor::COMPONENT_TYPE_SIGNED_BYTE:
			read_scaled<int8_t>(in_bytes, in_spacing, out_numbers, normalized ? 127.0 : 0.0);
			break;
		case GLTFAccessor::COMPONENT_TYPE_UNSIGNED_BYTE:
			read_scaled<uint8_t>(in_bytes, in_spacing, out_numbers, normalized ? 255.0 : 0.0);
			break;
		case GLTFAccessor::COMPONENT_TYPE_SIGNED_SHORT:
			read_scaled<int16_t>(in_bytes, in_spacing, out_numbers, normalized ? 32767.0 : 0.0);
			break;
		case GLTFAccessor::COMPONENT_TYPE_UNSIGNED_SHORT:
			read_scaled<uint16_t>(in_bytes, in_spacing, out_numbers, normalized ? 65535.0 : 0.0);
			break;
		case GLTFAccessor::COMPONENT_TYPE_SIGNED_INT:
			read_scaled<int32_t>(in_bytes, in_spacing, out_numbers, 0.0);
			break;
		case GLTFAccessor::COMPONENT_TYPE_UNSIGNED_INT:
			read_scaled<uint32_t>(in_bytes, in_spacing, out_numbers, 0.0);
			break;
		case GLTFAccessor::COMPONENT_TYPE_SINGLE_FLOAT:
			read_scaled<float>(in_bytes, in_spacing, out_numbers, 0.0);
			break;
		case GLTFAccessor::COMPONENT_TYPE_DOUBLE_FLOAT:
			read_scaled<double>(in_bytes, in_spacing, out_numbers, 0.0);
			break;
		case GLTFAccessor::COMPONENT_TYPE_HALF_FLOAT:
			read_spaced<uint16_t>(in_bytes, in_spacing, out_numbers, [](uint16_t in_value) {
				return T(Math::half_to_float(in_value));
			});
			break;
		case GLTFAccessor::COMPONENT_TYPE_SIGNED_LONG:
			read_scaled<int64_t>(in_bytes, in_spacing, out_numbers, 0.0);
			break;
		case GLTFAccessor::COMPONENT_TYPE_UNSIGNED_LONG:
			read_scaled<uint64_t>(in_bytes, in_spacing, out_numbers, 0.0);
			break;
		default:
			// An unknown type has no size, so there is nothing to read.
			out_numbers.fill(T(0));
			break;
	}
}

// How many numbers one value of the type takes. Zero means it cannot be read,
// and INT64_MAX means as many as the accessor's vectors hold. A list of cases.
int64_t numbers_per_variant(Variant::Type in_type) {
	switch (in_type) {
		case Variant::BOOL:
		case Variant::INT:
		case Variant::FLOAT:
			return 1;
		case Variant::VECTOR2:
		case Variant::VECTOR2I:
			return 2;
		case Variant::VECTOR3:
		case Variant::VECTOR3I:
			return 3;
		case Variant::RECT2:
		case Variant::RECT2I:
		case Variant::VECTOR4:
		case Variant::VECTOR4I:
		case Variant::PLANE:
		case Variant::QUATERNION:
		case Variant::COLOR:
			return 4;
		case Variant::TRANSFORM2D:
		case Variant::AABB:
		case Variant::BASIS:
			return 9;
		case Variant::TRANSFORM3D:
		case Variant::PROJECTION:
			return 16;
		case Variant::PACKED_BYTE_ARRAY:
		case Variant::PACKED_INT32_ARRAY:
		case Variant::PACKED_INT64_ARRAY:
		case Variant::PACKED_FLOAT32_ARRAY:
		case Variant::PACKED_FLOAT64_ARRAY:
			return INT64_MAX;
		default:
			return 0;
	}
}

// A value of up to four real components. Missing ones are zero.
Variant to_real_vector(const double *in_numbers, int64_t in_count, Variant::Type in_type) {
	Vector4 v;
	for (int i = 0; i < MIN(in_count, 4); i++) {
		v[i] = in_numbers[i];
	}
	switch (in_type) {
		case Variant::VECTOR2:
			return Vector2(v.x, v.y);
		case Variant::VECTOR3:
			return Vector3(v.x, v.y, v.z);
		case Variant::RECT2:
			return Rect2(v.x, v.y, v.z, v.w);
		case Variant::PLANE:
			return Plane(v.x, v.y, v.z, v.w);
		case Variant::QUATERNION:
			v.normalize();
			return Quaternion(v.x, v.y, v.z, v.w);
		default:
			return v;
	}
}

// Casting a number out of range is undefined, and the result then depends on the
// CPU and on how a loop was compiled. So clamp first. NaN gives zero.
int64_t to_int64(double in_number) {
	// 2 to the power of 63, the first double past the largest int64.
	constexpr double LIMIT = 9223372036854775808.0;
	if (Math::is_nan(in_number)) {
		return 0;
	}
	if (in_number >= LIMIT) {
		return INT64_MAX;
	}
	return in_number <= -LIMIT ? INT64_MIN : int64_t(in_number);
}

int32_t to_int32(double in_number) {
	return int32_t(CLAMP(to_int64(in_number), int64_t(INT32_MIN), int64_t(INT32_MAX)));
}

Variant to_int_vector(const double *in_numbers, int64_t in_count, Variant::Type in_type) {
	Vector4i v;
	for (int i = 0; i < MIN(in_count, 4); i++) {
		v[i] = to_int32(in_numbers[i]);
	}
	switch (in_type) {
		case Variant::VECTOR2I:
			return Vector2i(v.x, v.y);
		case Variant::VECTOR3I:
			return Vector3i(v.x, v.y, v.z);
		case Variant::RECT2I:
			return Rect2i(v.x, v.y, v.z, v.w);
		default:
			return v;
	}
}

Color to_color(const double *in_numbers, int64_t in_count) {
	Color color(0, 0, 0, 1);
	for (int i = 0; i < MIN(in_count, 4); i++) {
		color[i] = in_numbers[i];
	}
	return color;
}

// Only 4, 9 and 16 numbers make a matrix. Others give zero.
int matrix_side(int64_t in_count) {
	switch (in_count) {
		case 4:
			return 2;
		case 9:
			return 3;
		case 16:
			return 4;
		default:
			return 0;
	}
}

// The numbers as a square matrix in column order, inside an identity matrix.
Projection to_square_matrix(const double *in_numbers, int64_t in_count) {
	const int side = matrix_side(in_count);
	Projection matrix;
	for (int column = 0; column < side; column++) {
		for (int row = 0; row < side; row++) {
			matrix.columns[column][row] = in_numbers[column * side + row];
		}
	}
	return matrix;
}

Basis to_basis(const Projection &in_matrix) {
	Basis basis;
	for (int column = 0; column < 3; column++) {
		const Vector4 &from = in_matrix.columns[column];
		basis.set_column(column, Vector3(from.x, from.y, from.z));
	}
	return basis;
}

Variant to_transform(const double *in_numbers, int64_t in_count, Variant::Type in_type) {
	const Projection matrix = to_square_matrix(in_numbers, in_count);
	if (in_type == Variant::PROJECTION) {
		return matrix;
	}
	if (in_type == Variant::BASIS) {
		return to_basis(matrix);
	}
	const int side = matrix_side(in_count);
	if (in_type == Variant::TRANSFORM2D) {
		Transform2D transform;
		for (int column = 0; column < MIN(side, 3); column++) {
			transform.columns[column] = Vector2(matrix.columns[column].x, matrix.columns[column].y);
		}
		return transform;
	}
	Transform3D transform;
	transform.basis = to_basis(matrix);
	if (side == 4) {
		transform.origin = Vector3(matrix.columns[3].x, matrix.columns[3].y, matrix.columns[3].z);
	}
	return transform;
}

// Four numbers are two Vector2 and nine are two Vector3, position then size.
AABB to_aabb(const double *in_numbers, int64_t in_count) {
	AABB box;
	if (in_count == 4) {
		box.position = Vector3(in_numbers[0], in_numbers[1], 0.0f);
		box.size = Vector3(in_numbers[2], in_numbers[3], 0.0f);
	} else if (in_count == 9) {
		box.position = Vector3(in_numbers[0], in_numbers[1], in_numbers[2]);
		box.size = Vector3(in_numbers[3], in_numbers[4], in_numbers[5]);
	}
	return box;
}

// Converts one number to the element type of a packed array.
template <typename Element>
Element to_element(double in_number) {
	return Element(in_number);
}

template <>
int32_t to_element<int32_t>(double in_number) {
	return to_int32(in_number);
}

template <>
int64_t to_element<int64_t>(double in_number) {
	return to_int64(in_number);
}

// Bytes keep the low 8 bits, so -1 gives 255.
template <>
uint8_t to_element<uint8_t>(double in_number) {
	return uint8_t(to_int32(in_number));
}

template <typename Packed, typename Element>
Packed to_packed(const double *in_numbers, int64_t in_count) {
	Packed packed;
	packed.resize(in_count);
	for (int64_t i = 0; i < in_count; i++) {
		packed.set(i, to_element<Element>(in_numbers[i]));
	}
	return packed;
}

// Builds one value from the numbers of one vector. A list of cases, one a type.
Variant to_variant(const double *in_numbers, int64_t in_count, Variant::Type in_type) {
	switch (in_type) {
		case Variant::BOOL:
			return in_numbers[0] != 0.0;
		case Variant::INT:
			return to_int64(in_numbers[0]);
		case Variant::FLOAT:
			return in_numbers[0];
		case Variant::VECTOR2:
		case Variant::RECT2:
		case Variant::VECTOR3:
		case Variant::VECTOR4:
		case Variant::PLANE:
		case Variant::QUATERNION:
			return to_real_vector(in_numbers, in_count, in_type);
		case Variant::VECTOR2I:
		case Variant::RECT2I:
		case Variant::VECTOR3I:
		case Variant::VECTOR4I:
			return to_int_vector(in_numbers, in_count, in_type);
		case Variant::COLOR:
			return to_color(in_numbers, in_count);
		case Variant::TRANSFORM2D:
		case Variant::BASIS:
		case Variant::TRANSFORM3D:
		case Variant::PROJECTION:
			return to_transform(in_numbers, in_count, in_type);
		case Variant::AABB:
			return to_aabb(in_numbers, in_count);
		case Variant::PACKED_BYTE_ARRAY:
			return to_packed<PackedByteArray, uint8_t>(in_numbers, in_count);
		case Variant::PACKED_INT32_ARRAY:
			return to_packed<PackedInt32Array, int32_t>(in_numbers, in_count);
		case Variant::PACKED_INT64_ARRAY:
			return to_packed<PackedInt64Array, int64_t>(in_numbers, in_count);
		case Variant::PACKED_FLOAT32_ARRAY:
			return to_packed<PackedFloat32Array, float>(in_numbers, in_count);
		case Variant::PACKED_FLOAT64_ARRAY:
			return to_packed<PackedFloat64Array, double>(in_numbers, in_count);
		default:
			return Variant();
	}
}

// Splits a flat list into elements of in_size numbers each.
template <typename Element>
Vector<Element> gather(const PackedRealArray &in_numbers, int in_size) {
	Vector<Element> elements;
	elements.resize(in_numbers.size() / in_size);
	Element *write = elements.ptrw();
	for (int64_t i = 0; i < elements.size(); i++) {
		for (int component = 0; component < in_size; component++) {
			write[i][component] = in_numbers[i * in_size + component];
		}
	}
	return elements;
}

} // namespace

PackedInt64Array GLTFAccessor::_decode_sparse_indices(const Ref<GLTFState> &in_gltf_state) const {
	const int64_t component_bytes = _get_bytes_per_component(sparse_indices_component_type);
	const Vector<Ref<GLTFBufferView>> &views = in_gltf_state->get_buffer_views();
	PackedInt64Array indices;
	RETURN_VALUE_IF_BAD_INDEX(sparse_indices_buffer_view, views.size(), indices);
	const PackedByteArray bytes = views[sparse_indices_buffer_view]->load_buffer_view_data(in_gltf_state);
	RETURN_VALUE_IF_MSG(sparse_indices_byte_offset < 0, indices, "glTF import: Byte offsets must not be negative. Returning an empty array.");
	const int64_t end = component_bytes * sparse_count + sparse_indices_byte_offset;
	RETURN_VALUE_IF_MSG(bytes.size() < end, indices, "glTF import: Sparse indices buffer view did not have enough bytes to read the expected number of indices. Returning an empty array.");

	indices.resize(sparse_count);
	for (int64_t i = 0; i < sparse_count; i++) {
		const uint8_t *at = bytes.ptr() + sparse_indices_byte_offset + i * component_bytes;
		switch (sparse_indices_component_type) {
			case COMPONENT_TYPE_UNSIGNED_BYTE:
				indices.set(i, load<uint8_t>(at));
				break;
			case COMPONENT_TYPE_UNSIGNED_SHORT:
				indices.set(i, load<uint16_t>(at));
				break;
			case COMPONENT_TYPE_UNSIGNED_INT:
				indices.set(i, load<uint32_t>(at));
				break;
			case COMPONENT_TYPE_UNSIGNED_LONG:
				indices.set(i, load<uint64_t>(at));
				break;
			default:
				RETURN_VALUE_AFTER_ERROR_MSG(PackedInt64Array(), "glTF import: Sparse indices must have an unsigned integer component type. Failed to decode, returning an empty array.");
		}
	}
	RETURN_VALUE_IF_MSG(end != bytes.size(), indices, "glTF import: Sparse indices buffer view size did not exactly match the expected size.");
	return indices;
}

template <typename T>
Vector<T> GLTFAccessor::_decode_block(const Ref<GLTFState> &in_gltf_state, const Block &in_block) const {
	const int64_t component_bytes = _get_bytes_per_component(component_type);
	const int64_t vector_bytes = _get_bytes_per_vector();
	const int64_t vector_size = _get_vector_size();
	Vector<T> numbers;
	if (in_block.view == -1) {
		numbers.resize_initialized(in_block.vector_count * vector_size);
		return numbers;
	}
	const Vector<Ref<GLTFBufferView>> &views = in_gltf_state->get_buffer_views();
	RETURN_VALUE_IF_BAD_INDEX(in_block.view, views.size(), numbers);
	const Ref<GLTFBufferView> view = views[in_block.view];

	// An unknown component type has no size to be a multiple of.
	if (component_bytes > 0 && view->get_byte_offset() % component_bytes != 0) {
		PRINT_WARNING("glTF import: Buffer view byte offset is not a multiple of accessor component size. This file is invalid per the glTF specification and will not load correctly in some glTF viewers, but Orblit will try to load it anyway.");
	}
	if (component_bytes > 0 && byte_offset % component_bytes != 0) {
		PRINT_WARNING("glTF import: Accessor byte offset is not a multiple of accessor component size. This file is invalid per the glTF specification and will not load correctly in some glTF viewers, but Orblit will try to load it anyway.");
	}

	const int64_t declared_stride = view->get_byte_stride();
	int64_t stride = vector_bytes;
	if (declared_stride != -1) {
		RETURN_VALUE_IF_MSG(declared_stride % 4 != 0, numbers, "glTF import: The declared buffer view byte stride " + itos(declared_stride) + " was not a multiple of 4 as required by glTF. Returning an empty array.");
		stride = MAX(declared_stride, vector_bytes);
	} else if (view->get_vertex_attributes()) {
		print_verbose("WARNING: glTF import: Buffer view byte stride should be declared for vertex attributes. Assuming packed data and reading anyway.");
	}

	const PackedByteArray bytes = view->load_buffer_view_data(in_gltf_state);
	RETURN_VALUE_IF_MSG(in_block.byte_offset < 0, numbers, "glTF import: Byte offsets must not be negative. Returning an empty array.");
	const int64_t end = stride * (in_block.vector_count - 1) + vector_bytes + in_block.byte_offset;
	RETURN_VALUE_IF_MSG(bytes.size() < end, numbers, "glTF import: The buffer view size was smaller than the minimum required size for the accessor. Returning an empty array.");

	numbers.resize(in_block.vector_count * vector_size);
	if (component_type == COMPONENT_TYPE_NONE && !numbers.is_empty()) {
		RETURN_VALUE_AFTER_ERROR_MSG(Vector<T>(), "glTF import: Failed to decode buffer view, component type not set. Returning an empty array.");
	}
	const Padding padding = _get_padding();
	const Spacing spacing = { in_block.byte_offset, component_bytes, padding.every, padding.skip, vector_size, stride - vector_bytes };
	read_components(bytes.ptr(), spacing, { component_type, normalized }, numbers);
	return numbers;
}

// The accessor's numbers, with the sparse replacements applied.
template <typename T>
Vector<T> GLTFAccessor::_decode_as_numbers(const Ref<GLTFState> &in_gltf_state) const {
	Vector<T> numbers = _decode_block<T>(in_gltf_state, { buffer_view, byte_offset, count });
	if (sparse_count == 0) {
		return numbers;
	}
	const PackedInt64Array indices = _decode_sparse_indices(in_gltf_state);
	RETURN_VALUE_IF_MSG(indices.size() != sparse_count, numbers, "glTF import: Sparse indices size does not match the sparse count.");
	const int64_t vector_size = _get_vector_size();
	const Vector<T> values = _decode_block<T>(in_gltf_state, { sparse_values_buffer_view, sparse_values_byte_offset, sparse_count });
	RETURN_VALUE_IF_MSG(values.size() != sparse_count * vector_size, numbers, "glTF import: Sparse values size does not match the sparse count.");
	for (int64_t i = 0; i < sparse_count; i++) {
		const int64_t array_offset = indices[i] * vector_size;
		RETURN_VALUE_IF_BAD_INDEX_MSG(array_offset, numbers.size(), numbers, "glTF import: Sparse indices were out of bounds for the accessor.");
		for (int64_t component = 0; component < vector_size; component++) {
			numbers.set(array_offset + component, values[i * vector_size + component]);
		}
	}
	return numbers;
}

PackedFloat32Array GLTFAccessor::decode_as_float32s(const Ref<GLTFState> &in_gltf_state) const {
	return _decode_as_numbers<float>(in_gltf_state);
}

PackedFloat64Array GLTFAccessor::decode_as_float64s(const Ref<GLTFState> &in_gltf_state) const {
	return _decode_as_numbers<double>(in_gltf_state);
}

PackedInt32Array GLTFAccessor::decode_as_int32s(const Ref<GLTFState> &in_gltf_state) const {
	return _decode_as_numbers<int32_t>(in_gltf_state);
}

PackedInt64Array GLTFAccessor::decode_as_int64s(const Ref<GLTFState> &in_gltf_state) const {
	return _decode_as_numbers<int64_t>(in_gltf_state);
}

PackedColorArray GLTFAccessor::decode_as_colors(const Ref<GLTFState> &in_gltf_state) const {
	PackedColorArray colors;
	const PackedFloat32Array numbers = _decode_as_numbers<float>(in_gltf_state);
	RETURN_VALUE_IF_MSG(accessor_type != TYPE_VEC3 && accessor_type != TYPE_VEC4, colors, "glTF import: The `decode_as_colors` function is designed to be fast and can only be used with accessors of type \"VEC3\" or \"VEC4\", but was called with type \"" + _get_accessor_type_name() + "\". Consider using `decode_as_variants` if you need more flexible behavior with support for any accessor type.");
	const int64_t size = accessor_type == TYPE_VEC3 ? 3 : 4;
	RETURN_VALUE_IF_MSG(numbers.size() != count * size, colors, "glTF import: The accessor does not have the expected amount of numbers for the given count and vector size.");
	colors.resize(count);
	for (int64_t i = 0; i < count; i++) {
		const float *rgb = numbers.ptr() + i * size;
		colors.set(i, Color(rgb[0], rgb[1], rgb[2], size == 4 ? rgb[3] : 1.0f));
	}
	return colors;
}

// The fast decoders take one accessor type only, and report misuse by name.
bool GLTFAccessor::_try_decode_exactly(const Ref<GLTFState> &in_gltf_state, GLTFAccessorType in_required_type, const char *in_function_name, PackedRealArray &out_numbers) const {
	const int64_t size = in_required_type == TYPE_VEC2 ? 2 : (in_required_type == TYPE_VEC3 ? 3 : 4);
	RETURN_VALUE_IF_MSG(accessor_type != in_required_type, false, "glTF import: The `" + String(in_function_name) + "` function is designed to be fast and can only be used with accessors of type \"VEC" + itos(size) + "\", but was called with type \"" + _get_accessor_type_name() + "\". Consider using `decode_as_variants` if you need more flexible behavior with support for any accessor type.");
	out_numbers = _decode_as_numbers<real_t>(in_gltf_state);
	RETURN_VALUE_IF_MSG(out_numbers.size() != count * size, false, "glTF import: The accessor does not have the expected amount of numbers for the given count and vector size.");
	return true;
}

Vector<Quaternion> GLTFAccessor::decode_as_quaternions(const Ref<GLTFState> &in_gltf_state) const {
	PackedRealArray numbers;
	if (!_try_decode_exactly(in_gltf_state, TYPE_VEC4, "decode_as_quaternions", numbers)) {
		return Vector<Quaternion>();
	}
	Vector<Quaternion> quaternions = gather<Quaternion>(numbers, 4);
	Quaternion *write = quaternions.ptrw();
	for (int64_t i = 0; i < quaternions.size(); i++) {
		write[i] = write[i].normalized();
	}
	return quaternions;
}

PackedVector2Array GLTFAccessor::decode_as_vector2s(const Ref<GLTFState> &in_gltf_state) const {
	PackedRealArray numbers;
	const bool decoded = _try_decode_exactly(in_gltf_state, TYPE_VEC2, "decode_as_vector2s", numbers);
	return decoded ? gather<Vector2>(numbers, 2) : PackedVector2Array();
}

PackedVector3Array GLTFAccessor::decode_as_vector3s(const Ref<GLTFState> &in_gltf_state) const {
	PackedRealArray numbers;
	const bool decoded = _try_decode_exactly(in_gltf_state, TYPE_VEC3, "decode_as_vector3s", numbers);
	return decoded ? gather<Vector3>(numbers, 3) : PackedVector3Array();
}

PackedVector4Array GLTFAccessor::decode_as_vector4s(const Ref<GLTFState> &in_gltf_state) const {
	PackedRealArray numbers;
	const bool decoded = _try_decode_exactly(in_gltf_state, TYPE_VEC4, "decode_as_vector4s", numbers);
	return decoded ? gather<Vector4>(numbers, 4) : PackedVector4Array();
}

Array GLTFAccessor::decode_as_variants(const Ref<GLTFState> &in_gltf_state, Variant::Type in_variant_type) const {
	const int64_t wanted = numbers_per_variant(in_variant_type);
	Array values;
	RETURN_VALUE_IF_MSG(wanted < 1, values, "glTF import: The Variant type '" + Variant::get_type_name(in_variant_type) + "' is not supported. Returning an empty array.");
	const PackedFloat64Array numbers = _decode_as_numbers<double>(in_gltf_state);
	const int64_t vector_size = _get_vector_size();
	RETURN_VALUE_IF_MSG(vector_size < 1, values, "glTF import: The accessor type '" + _get_accessor_type_name() + "' is not supported. Returning an empty array.");
	RETURN_VALUE_IF_MSG(numbers.size() != count * vector_size, values, "glTF import: The accessor does not have the expected amount of numbers for the given count and vector size.");
	values.resize(count);
	for (int64_t i = 0; i < count; i++) {
		values[i] = to_variant(numbers.ptr() + i * vector_size, MIN(vector_size, wanted), in_variant_type);
	}
	return values;
}
