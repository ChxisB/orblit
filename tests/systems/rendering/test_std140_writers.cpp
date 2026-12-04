/**************************************************************************/
/*  test_std140_writers.cpp                                               */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_std140_writers)

#include "systems/rendering/storage/std140_writers.h"

namespace TestStd140Writers {

// Bytes the writers must leave alone. A write past the std140 size shows up as a change.
constexpr uint8_t SENTINEL = 0xAB;
constexpr int BUFFER_SIZE = 128;
// sRGB 0.5 in linear space: ((0.5 + 0.055) / 1.055) ^ 2.4.
constexpr float LINEAR_HALF = 0.214041f;

struct Buffer {
	uint8_t bytes[BUFFER_SIZE];

	Buffer() {
		memset(bytes, SENTINEL, BUFFER_SIZE);
	}

	float real(int in_index) const {
		float value;
		memcpy(&value, bytes + in_index * 4, 4);
		return value;
	}

	uint32_t word(int in_index) const {
		uint32_t value;
		memcpy(&value, bytes + in_index * 4, 4);
		return value;
	}

	// True when every byte from in_from on is untouched.
	bool untouched_from(int in_from) const {
		for (int i = in_from; i < BUFFER_SIZE; i++) {
			if (bytes[i] != SENTINEL) {
				return false;
			}
		}
		return true;
	}
};

static ShaderLanguage::Scalar real_scalar(float in_value) {
	ShaderLanguage::Scalar scalar;
	scalar.real = in_value;
	return scalar;
}

static Vector<ShaderLanguage::Scalar> real_scalars(std::initializer_list<float> in_values_arg) {
	Vector<ShaderLanguage::Scalar> scalars;
	for (const float value : in_values_arg) {
		scalars.push_back(real_scalar(value));
	}
	return scalars;
}

TEST_CASE("[Std140Writers] A scalar float fills four bytes") {
	Buffer buffer;
	fill_std140_ubo_value(ShaderLanguage::TYPE_FLOAT, real_scalars({ 1.5f }), buffer.bytes, false);

	CHECK_EQ(buffer.real(0), 1.5f);
	CHECK(buffer.untouched_from(4));
}

TEST_CASE("[Std140Writers] A vec3 keeps its color without the linear flag") {
	Buffer buffer;
	fill_std140_ubo_value(ShaderLanguage::TYPE_VEC3, real_scalars({ 0.5f, 0.5f, 0.5f }), buffer.bytes, false);

	CHECK_EQ(buffer.real(0), 0.5f);
	CHECK_EQ(buffer.real(1), 0.5f);
	CHECK_EQ(buffer.real(2), 0.5f);
	CHECK(buffer.untouched_from(12));
}

TEST_CASE("[Std140Writers] A vec4 turns linear with the flag and keeps its alpha") {
	Buffer buffer;
	fill_std140_ubo_value(ShaderLanguage::TYPE_VEC4, real_scalars({ 0.5f, 0.5f, 0.5f, 0.25f }), buffer.bytes, true);

	CHECK_EQ(buffer.real(0), doctest::Approx(LINEAR_HALF));
	CHECK_EQ(buffer.real(1), doctest::Approx(LINEAR_HALF));
	CHECK_EQ(buffer.real(2), doctest::Approx(LINEAR_HALF));
	CHECK_EQ(buffer.real(3), 0.25f);
	CHECK(buffer.untouched_from(16));
}

TEST_CASE("[Std140Writers] A mat2 pads each column to four floats") {
	Buffer buffer;
	fill_std140_ubo_value(ShaderLanguage::TYPE_MAT2, real_scalars({ 1, 2, 3, 4 }), buffer.bytes, false);

	const float expected[8] = { 1, 2, 0, 0, 3, 4, 0, 0 };
	for (int i = 0; i < 8; i++) {
		CHECK_EQ(buffer.real(i), expected[i]);
	}
	CHECK(buffer.untouched_from(32));
}

TEST_CASE("[Std140Writers] A mat3 pads each column to four floats") {
	Buffer buffer;
	fill_std140_ubo_value(ShaderLanguage::TYPE_MAT3, real_scalars({ 1, 2, 3, 4, 5, 6, 7, 8, 9 }), buffer.bytes, false);

	const float expected[12] = { 1, 2, 3, 0, 4, 5, 6, 0, 7, 8, 9, 0 };
	for (int i = 0; i < 12; i++) {
		CHECK_EQ(buffer.real(i), expected[i]);
	}
	CHECK(buffer.untouched_from(48));
}

TEST_CASE("[Std140Writers] A bool vector writes one word per component") {
	ShaderLanguage::Scalar yes;
	yes.boolean = true;
	ShaderLanguage::Scalar no;
	no.boolean = false;
	Vector<ShaderLanguage::Scalar> values;
	values.push_back(yes);
	values.push_back(no);

	Buffer buffer;
	fill_std140_ubo_value(ShaderLanguage::TYPE_BVEC2, values, buffer.bytes, false);

	CHECK_EQ(buffer.word(0), 1u);
	CHECK_EQ(buffer.word(1), 0u);
	CHECK(buffer.untouched_from(8));
}

TEST_CASE("[Std140Writers] Empty data zeroes the size of the type") {
	Buffer buffer;
	fill_std140_ubo_empty(ShaderLanguage::TYPE_VEC3, 2, buffer.bytes);

	for (int i = 0; i < 6; i++) {
		CHECK_EQ(buffer.word(i), 0u);
	}
	CHECK(buffer.untouched_from(24));
}

TEST_CASE("[Std140Writers] Empty data treats a size of zero as one") {
	Buffer buffer;
	fill_std140_ubo_empty(ShaderLanguage::TYPE_VEC4, 0, buffer.bytes);

	for (int i = 0; i < 4; i++) {
		CHECK_EQ(buffer.word(i), 0u);
	}
	CHECK(buffer.untouched_from(16));
}

TEST_CASE("[Std140Writers] A Variant float array uses a stride of four floats") {
	PackedFloat32Array values;
	values.push_back(5);
	values.push_back(6);
	values.push_back(7);

	Buffer buffer;
	fill_std140_variant_ubo_value(ShaderLanguage::TYPE_FLOAT, 2, values, buffer.bytes, false);

	const float expected[8] = { 5, 0, 0, 0, 6, 0, 0, 0 };
	for (int i = 0; i < 8; i++) {
		CHECK_EQ(buffer.real(i), expected[i]);
	}
	CHECK(buffer.untouched_from(32));
}

TEST_CASE("[Std140Writers] A Variant bool array writes zero or one") {
	PackedInt32Array values;
	values.push_back(1);
	values.push_back(0);
	values.push_back(5);

	Buffer buffer;
	fill_std140_variant_ubo_value(ShaderLanguage::TYPE_BOOL, 3, values, buffer.bytes, false);

	CHECK_EQ(buffer.word(0), 1u);
	CHECK_EQ(buffer.word(4), 0u);
	CHECK_EQ(buffer.word(8), 1u);
	CHECK(buffer.untouched_from(48));
}

TEST_CASE("[Std140Writers] A Variant color turns linear only with the flag") {
	const Variant color = Color(0.5f, 0.5f, 0.5f);

	Buffer plain;
	fill_std140_variant_ubo_value(ShaderLanguage::TYPE_VEC3, 0, color, plain.bytes, false);
	CHECK_EQ(plain.real(0), 0.5f);

	Buffer linear;
	fill_std140_variant_ubo_value(ShaderLanguage::TYPE_VEC3, 0, color, linear.bytes, true);
	CHECK_EQ(linear.real(0), doctest::Approx(LINEAR_HALF));
	CHECK_EQ(linear.real(2), doctest::Approx(LINEAR_HALF));
	CHECK(linear.untouched_from(12));
}

TEST_CASE("[Std140Writers] A Variant mat2 pads each column to four floats") {
	const Variant transform = Transform2D(Vector2(1, 2), Vector2(3, 4), Vector2(0, 0));

	Buffer buffer;
	fill_std140_variant_ubo_value(ShaderLanguage::TYPE_MAT2, 0, transform, buffer.bytes, false);

	const float expected[8] = { 1, 2, 0, 0, 3, 4, 0, 0 };
	for (int i = 0; i < 8; i++) {
		CHECK_EQ(buffer.real(i), expected[i]);
	}
	CHECK(buffer.untouched_from(32));
}

TEST_CASE("[Std140Writers] A short Variant mat2 array falls back to the identity") {
	const Variant values = PackedFloat32Array();

	Buffer buffer;
	fill_std140_variant_ubo_value(ShaderLanguage::TYPE_MAT2, 1, values, buffer.bytes, false);

	const float expected[8] = { 1, 0, 0, 0, 0, 1, 0, 0 };
	for (int i = 0; i < 8; i++) {
		CHECK_EQ(buffer.real(i), expected[i]);
	}
	CHECK(buffer.untouched_from(32));
}

} // namespace TestStd140Writers
