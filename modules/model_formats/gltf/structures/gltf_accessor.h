/**************************************************************************/
/*  gltf_accessor.h                                                       */

#pragma once

#include "../gltf_defines.h"
#include "gltf_buffer_view.h"

class GLTFAccessor : public Resource {
	ORBLIT_CLASS(GLTFAccessor, Resource);
	friend class GLTFDocument;

public:
	enum GLTFAccessorType {
		TYPE_SCALAR,
		TYPE_VEC2,
		TYPE_VEC3,
		TYPE_VEC4,
		TYPE_MAT2,
		TYPE_MAT3,
		TYPE_MAT4,
	};

	enum GLTFComponentType {
		COMPONENT_TYPE_NONE = 0,
		COMPONENT_TYPE_SIGNED_BYTE = 5120,
		COMPONENT_TYPE_UNSIGNED_BYTE = 5121,
		COMPONENT_TYPE_SIGNED_SHORT = 5122,
		COMPONENT_TYPE_UNSIGNED_SHORT = 5123,
		COMPONENT_TYPE_SIGNED_INT = 5124,
		COMPONENT_TYPE_UNSIGNED_INT = 5125,
		COMPONENT_TYPE_SINGLE_FLOAT = 5126,
		COMPONENT_TYPE_DOUBLE_FLOAT = 5130,
		COMPONENT_TYPE_HALF_FLOAT = 5131,
		COMPONENT_TYPE_SIGNED_LONG = 5134,
		COMPONENT_TYPE_UNSIGNED_LONG = 5135,
	};

private:
	GLTFBufferViewIndex buffer_view = -1;
	int64_t byte_offset = 0;
	GLTFComponentType component_type = COMPONENT_TYPE_NONE;
	bool normalized = false;
	int64_t count = 0;
	GLTFAccessorType accessor_type = GLTFAccessorType::TYPE_SCALAR;
	Vector<double> min;
	Vector<double> max;
	int64_t sparse_count = 0;
	GLTFBufferViewIndex sparse_indices_buffer_view = 0;
	int64_t sparse_indices_byte_offset = 0;
	GLTFComponentType sparse_indices_component_type = COMPONENT_TYPE_NONE;
	GLTFBufferViewIndex sparse_values_buffer_view = 0;
	int64_t sparse_values_byte_offset = 0;

	// The gaps that start each matrix column on a 4 byte boundary (glTF 3.6.2.4).
	struct Padding {
		int64_t column_bytes = 0; // Bytes of numbers in a column. Zero means no gaps.
		int64_t every = 0; // Numbers between two gaps.
		int64_t skip = 0; // Bytes in a gap.
	};

	// One run of vectors in a buffer view. View -1 stands for all zeros.
	struct Block {
		GLTFBufferViewIndex view;
		int64_t byte_offset;
		int64_t vector_count;
	};

	// Facts about the two types.
	static String _get_component_type_name(const GLTFComponentType in_component_type);
	static int64_t _get_bytes_per_component(const GLTFComponentType in_component_type);
	static GLTFAccessorType _get_accessor_type_from_str(const String &in_name);
	String _get_accessor_type_name() const;
	int64_t _get_vector_size() const;
	Padding _get_padding() const;
	int64_t _get_padded_byte_count(int64_t in_byte_count) const;
	int64_t _get_bytes_per_vector() const;

	// Dictionary conversion.
	bool _try_read_sparse(const Dictionary &in_sparse);
	Dictionary _sparse_to_dictionary() const;

	// Decoding.
	PackedInt64Array _decode_sparse_indices(const Ref<GLTFState> &in_gltf_state) const;
	template <typename T>
	Vector<T> _decode_block(const Ref<GLTFState> &in_gltf_state, const Block &in_block) const;
	template <typename T>
	Vector<T> _decode_as_numbers(const Ref<GLTFState> &in_gltf_state) const;
	bool _try_decode_exactly(const Ref<GLTFState> &in_gltf_state, GLTFAccessorType in_required_type, const char *in_function_name, PackedRealArray &out_numbers) const;

	// Encoding.
	void _calculate_min_and_max(const PackedFloat64Array &in_numbers);
	PackedFloat64Array _filter_numbers(const PackedFloat64Array &in_numbers) const;
	PackedFloat64Array _encode_variants_as_floats(const Array &in_input_data, Variant::Type in_variant_type) const;
	template <typename Number>
	PackedByteArray _encode_numbers(const Vector<Number> &in_numbers) const;
	GLTFAccessorIndex _store_encoded(const Ref<GLTFState> &in_gltf_state, const PackedByteArray &in_data_bytes, const GLTFBufferView::ArrayBufferTarget in_buffer_view_target, const bool in_deduplicate);
	static GLTFAccessorIndex _add_to_state(const Ref<GLTFState> &in_gltf_state, const Ref<GLTFAccessor> &in_accessor);
	void _store_sparse_indices_into_state(const Ref<GLTFState> &in_gltf_state, const PackedInt64Array &in_sparse_indices, const bool in_deduplicate);

protected:
	static void register_members();

public:
	// Property getters and setters.
	GLTFBufferViewIndex get_buffer_view() const;
	void set_buffer_view(GLTFBufferViewIndex in_buffer_view);

	int64_t get_byte_offset() const;
	void set_byte_offset(int64_t in_byte_offset);

	GLTFComponentType get_component_type() const;
	void set_component_type(GLTFComponentType in_component_type);

	bool get_normalized() const;
	void set_normalized(bool in_normalized);

	int64_t get_count() const;
	void set_count(int64_t in_count);

	GLTFAccessorType get_accessor_type() const;
	void set_accessor_type(GLTFAccessorType in_accessor_type);

	Vector<double> get_min() const;
	void set_min(const Vector<double> &in_min);

	Vector<double> get_max() const;
	void set_max(const Vector<double> &in_max);

	int64_t get_sparse_count() const;
	void set_sparse_count(int64_t in_sparse_count);

	GLTFBufferViewIndex get_sparse_indices_buffer_view() const;
	void set_sparse_indices_buffer_view(GLTFBufferViewIndex in_sparse_indices_buffer_view);

	int64_t get_sparse_indices_byte_offset() const;
	void set_sparse_indices_byte_offset(int64_t in_sparse_indices_byte_offset);

	GLTFComponentType get_sparse_indices_component_type() const;
	void set_sparse_indices_component_type(GLTFComponentType in_sparse_indices_component_type);

	GLTFBufferViewIndex get_sparse_values_buffer_view() const;
	void set_sparse_values_buffer_view(GLTFBufferViewIndex in_sparse_values_buffer_view);

	int64_t get_sparse_values_byte_offset() const;
	void set_sparse_values_byte_offset(int64_t in_sparse_values_byte_offset);

	bool is_equal_exact(const Ref<GLTFAccessor> &in_other) const;

	// High-level decode functions.
	PackedColorArray decode_as_colors(const Ref<GLTFState> &in_gltf_state) const;
	PackedFloat32Array decode_as_float32s(const Ref<GLTFState> &in_gltf_state) const;
	PackedFloat64Array decode_as_float64s(const Ref<GLTFState> &in_gltf_state) const;
	PackedInt32Array decode_as_int32s(const Ref<GLTFState> &in_gltf_state) const;
	PackedInt64Array decode_as_int64s(const Ref<GLTFState> &in_gltf_state) const;
	Vector<Quaternion> decode_as_quaternions(const Ref<GLTFState> &in_gltf_state) const;
	PackedVector2Array decode_as_vector2s(const Ref<GLTFState> &in_gltf_state) const;
	PackedVector3Array decode_as_vector3s(const Ref<GLTFState> &in_gltf_state) const;
	PackedVector4Array decode_as_vector4s(const Ref<GLTFState> &in_gltf_state) const;
	Array decode_as_variants(const Ref<GLTFState> &in_gltf_state, Variant::Type in_variant_type) const;

	// Low-level encode functions.
	static GLTFComponentType get_minimal_integer_component_type_from_ints(const PackedInt64Array &in_numbers);
	PackedByteArray encode_floats_as_bytes(const PackedFloat64Array &in_input_numbers);
	PackedByteArray encode_ints_as_bytes(const PackedInt64Array &in_input_numbers);
	PackedByteArray encode_variants_as_bytes(const Array &in_input_data, Variant::Type in_variant_type);

	GLTFAccessorIndex store_accessor_data_into_state(const Ref<GLTFState> &in_gltf_state, const PackedByteArray &in_data_bytes, const GLTFBufferView::ArrayBufferTarget in_buffer_view_target = GLTFBufferView::TARGET_NONE, const GLTFBufferIndex in_buffer_index = 0, const bool in_deduplicate = true);
	static Ref<GLTFAccessor> make_new_accessor_without_data(GLTFAccessorType in_accessor_type = TYPE_SCALAR, GLTFComponentType in_component_type = COMPONENT_TYPE_SINGLE_FLOAT);

	// High-level encode functions.
	static GLTFAccessorIndex encode_new_accessor_from_colors(const Ref<GLTFState> &in_gltf_state, const PackedColorArray &in_input_data, const GLTFBufferView::ArrayBufferTarget in_buffer_view_target = GLTFBufferView::TARGET_NONE, const bool in_deduplicate = true);
	static GLTFAccessorIndex encode_new_accessor_from_float64s(const Ref<GLTFState> &in_gltf_state, const PackedFloat64Array &in_input_data, const GLTFBufferView::ArrayBufferTarget in_buffer_view_target = GLTFBufferView::TARGET_NONE, const bool in_deduplicate = true);
	static GLTFAccessorIndex encode_new_accessor_from_int32s(const Ref<GLTFState> &in_gltf_state, const PackedInt32Array &in_input_data, const GLTFBufferView::ArrayBufferTarget in_buffer_view_target = GLTFBufferView::TARGET_NONE, const bool in_deduplicate = true);
	static GLTFAccessorIndex encode_new_accessor_from_int64s(const Ref<GLTFState> &in_gltf_state, const PackedInt64Array &in_input_data, const GLTFBufferView::ArrayBufferTarget in_buffer_view_target = GLTFBufferView::TARGET_NONE, const bool in_deduplicate = true);
	static GLTFAccessorIndex encode_new_accessor_from_quaternions(const Ref<GLTFState> &in_gltf_state, const Vector<Quaternion> &in_input_data, const GLTFBufferView::ArrayBufferTarget in_buffer_view_target = GLTFBufferView::TARGET_NONE, const bool in_deduplicate = true);
	static GLTFAccessorIndex encode_new_accessor_from_variants(const Ref<GLTFState> &in_gltf_state, const Array &in_input_data, Variant::Type in_variant_type, GLTFAccessorType in_accessor_type = TYPE_SCALAR, GLTFComponentType in_component_type = COMPONENT_TYPE_SINGLE_FLOAT, const GLTFBufferView::ArrayBufferTarget in_buffer_view_target = GLTFBufferView::TARGET_NONE, const bool in_deduplicate = true);
	static GLTFAccessorIndex encode_new_accessor_from_vector2s(const Ref<GLTFState> &in_gltf_state, const PackedVector2Array &in_input_data, const GLTFBufferView::ArrayBufferTarget in_buffer_view_target = GLTFBufferView::TARGET_NONE, const bool in_deduplicate = true);
	static GLTFAccessorIndex encode_new_accessor_from_vector3s(const Ref<GLTFState> &in_gltf_state, const PackedVector3Array &in_input_data, const GLTFBufferView::ArrayBufferTarget in_buffer_view_target = GLTFBufferView::TARGET_NONE, const bool in_deduplicate = true);
	static GLTFAccessorIndex encode_new_accessor_from_vector4s(const Ref<GLTFState> &in_gltf_state, const PackedVector4Array &in_input_data, const GLTFBufferView::ArrayBufferTarget in_buffer_view_target = GLTFBufferView::TARGET_NONE, const bool in_deduplicate = true);
	static GLTFAccessorIndex encode_new_accessor_from_vector4is(const Ref<GLTFState> &in_gltf_state, const Vector<Vector4i> &in_input_data, const GLTFBufferView::ArrayBufferTarget in_buffer_view_target = GLTFBufferView::TARGET_NONE, const bool in_deduplicate = true);
	static GLTFAccessorIndex encode_new_sparse_accessor_from_vec3s(const Ref<GLTFState> &in_gltf_state, const PackedVector3Array &in_input_data, const PackedVector3Array &in_base_reference_data, const double in_tolerance_multiplier = 1.0, const GLTFBufferView::ArrayBufferTarget in_main_buffer_view_target = GLTFBufferView::TARGET_NONE, const bool in_deduplicate = true);

	// Dictionary conversion.
	static Ref<GLTFAccessor> from_dictionary(const Dictionary &in_dict_arg);
	Dictionary to_dictionary() const;
};

DECLARE_VARIANT_ENUM(GLTFAccessor::GLTFAccessorType);
DECLARE_VARIANT_ENUM(GLTFAccessor::GLTFComponentType);
