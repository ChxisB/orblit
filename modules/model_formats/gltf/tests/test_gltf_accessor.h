/**************************************************************************/
/*  test_gltf_accessor.h                                                  */

#pragma once

#include "../gltf_state.h"
#include "../structures/gltf_accessor.h"

#include "tests/test_macros.h"

namespace TestGltfAccessor {

TEST_CASE("[GLTF] An accessor decodes into one packed array per element") {
	Ref<GLTFState> state;
	state.instantiate();
	PackedVector3Array input;
	input.push_back(Vector3(1, 2, 3));
	input.push_back(Vector3(4, 5, 6));
	const GLTFAccessorIndex index = GLTFAccessor::encode_new_accessor_from_vector3s(state, input);
	REQUIRE(index >= 0);
	const Ref<GLTFAccessor> accessor = state->get_accessors()[index];

	SUBCASE("Float64") {
		const Array decoded = accessor->decode_as_variants(state, Variant::PACKED_FLOAT64_ARRAY);
		REQUIRE(decoded.size() == 2);
		CHECK(PackedFloat64Array(decoded[0]) == PackedFloat64Array({ 1, 2, 3 }));
		CHECK(PackedFloat64Array(decoded[1]) == PackedFloat64Array({ 4, 5, 6 }));
	}

	SUBCASE("Float32") {
		const Array decoded = accessor->decode_as_variants(state, Variant::PACKED_FLOAT32_ARRAY);
		REQUIRE(decoded.size() == 2);
		CHECK(PackedFloat32Array(decoded[1]) == PackedFloat32Array({ 4, 5, 6 }));
	}

	SUBCASE("Int32") {
		const Array decoded = accessor->decode_as_variants(state, Variant::PACKED_INT32_ARRAY);
		REQUIRE(decoded.size() == 2);
		CHECK(PackedInt32Array(decoded[1]) == PackedInt32Array({ 4, 5, 6 }));
	}

	SUBCASE("Int64") {
		const Array decoded = accessor->decode_as_variants(state, Variant::PACKED_INT64_ARRAY);
		REQUIRE(decoded.size() == 2);
		CHECK(PackedInt64Array(decoded[1]) == PackedInt64Array({ 4, 5, 6 }));
	}

	SUBCASE("Byte") {
		const Array decoded = accessor->decode_as_variants(state, Variant::PACKED_BYTE_ARRAY);
		REQUIRE(decoded.size() == 2);
		CHECK(PackedByteArray(decoded[1]) == PackedByteArray({ 4, 5, 6 }));
	}
}

TEST_CASE("[GLTF] An accessor refuses a type it cannot hold") {
	Ref<GLTFState> state;
	state.instantiate();
	Array values;
	values.push_back(AABB());
	MUTE_ERROR_PRINTING;
	const GLTFAccessorIndex index = GLTFAccessor::encode_new_accessor_from_variants(state, values, Variant::AABB, GLTFAccessor::TYPE_VEC3);
	UNMUTE_ERROR_PRINTING;
	CHECK(index == -1);
}

TEST_CASE("[GLTF] An accessor writes zeros between matrix columns") {
	const Ref<GLTFAccessor> accessor = GLTFAccessor::make_new_accessor_without_data(GLTFAccessor::TYPE_MAT2, GLTFAccessor::COMPONENT_TYPE_UNSIGNED_BYTE);
	const PackedByteArray bytes = accessor->encode_floats_as_bytes(PackedFloat64Array({ 1, 2, 3, 4 }));
	CHECK(bytes == PackedByteArray({ 1, 2, 0, 0, 3, 4, 0, 0 }));
}

TEST_CASE("[GLTF] An accessor pads each column of a 16-bit 3x3 matrix") {
	Ref<GLTFState> state;
	state.instantiate();
	const Ref<GLTFAccessor> accessor = GLTFAccessor::make_new_accessor_without_data(GLTFAccessor::TYPE_MAT3, GLTFAccessor::COMPONENT_TYPE_UNSIGNED_SHORT);
	const PackedFloat64Array numbers = { 1, 2, 3, 4, 5, 6, 7, 8, 9 };
	const PackedByteArray bytes = accessor->encode_floats_as_bytes(numbers);
	CHECK(bytes == PackedByteArray({ 1, 0, 2, 0, 3, 0, 0, 0, 4, 0, 5, 0, 6, 0, 0, 0, 7, 0, 8, 0, 9, 0, 0, 0 }));
	REQUIRE(accessor->store_accessor_data_into_state(state, bytes) == 0);
	CHECK(accessor->decode_as_float64s(state) == numbers);
}

TEST_CASE("[GLTF] An accessor counts the vectors in bytes stored by hand") {
	Ref<GLTFState> state;
	state.instantiate();
	const Ref<GLTFAccessor> accessor = GLTFAccessor::make_new_accessor_without_data(GLTFAccessor::TYPE_VEC2, GLTFAccessor::COMPONENT_TYPE_UNSIGNED_BYTE);
	REQUIRE(accessor->store_accessor_data_into_state(state, PackedByteArray({ 1, 2, 3, 4, 5, 6 })) == 0);
	CHECK(accessor->get_count() == 3);
}

TEST_CASE("[GLTF] An accessor refuses a negative byte offset") {
	Ref<GLTFState> state;
	state.instantiate();
	const GLTFAccessorIndex index = GLTFAccessor::encode_new_accessor_from_float64s(state, PackedFloat64Array({ 1, 2, 3 }));
	REQUIRE(index == 0);
	const Ref<GLTFAccessor> accessor = state->get_accessors()[index];
	accessor->set_byte_offset(-4);
	MUTE_ERROR_PRINTING;
	const PackedFloat64Array decoded = accessor->decode_as_float64s(state);
	UNMUTE_ERROR_PRINTING;
	CHECK(decoded.is_empty());
}

TEST_CASE("[GLTF] An accessor clamps numbers too large for integers") {
	Ref<GLTFState> state;
	state.instantiate();
	PackedVector4Array input;
	input.push_back(Vector4(1e20, -1e20, 7, -7));
	const GLTFAccessorIndex index = GLTFAccessor::encode_new_accessor_from_vector4s(state, input);
	REQUIRE(index >= 0);
	const Array decoded = state->get_accessors()[index]->decode_as_variants(state, Variant::VECTOR4I);
	REQUIRE(decoded.size() == 1);
	CHECK(Vector4i(decoded[0]) == Vector4i(INT32_MAX, INT32_MIN, 7, -7));
}

} // namespace TestGltfAccessor
