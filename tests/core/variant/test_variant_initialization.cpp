/**************************************************************************/
/*  test_variant_initialization.cpp                                       */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_variant_initialization)

#include "core/variant/variant_internal.h"

namespace TestVariantInitialization {

// The bytes of a variant nobody constructed: every bit set. It is tagged NIL so that
// the changer has no payload it could try to destroy.
void make_garbage(Variant &out_variant) {
	std::memset((void *)&out_variant, 0xFF, sizeof(Variant));
	VariantInternal::set_type(out_variant, Variant::NIL);
}

// change_and_reset must leave a default T whatever the variant held before: garbage,
// a filled T, or a value of another type.
template <class T>
void check_reset_from_every_start(const char *in_name, Variant::Type in_type, const Variant &in_filled, const Variant &in_foreign) {
	CAPTURE(in_name);
	const Variant default_value = Variant(T());
	Variant variant;

	const auto reset_and_check = [&]() {
		VariantTypeChanger<T>::change_and_reset(&variant);
		CHECK(variant.get_type() == in_type);
		CHECK(variant == default_value);
	};

	make_garbage(variant);
	reset_and_check();
	variant = in_filled;
	reset_and_check();
	variant = in_foreign;
	reset_and_check();
}

TEST_CASE("[VariantInitialization] change_and_reset on scalars and strings") {
	check_reset_from_every_start<bool>("bool", Variant::BOOL, Variant(true), Variant(1));
	check_reset_from_every_start<int64_t>("int", Variant::INT, Variant(7), Variant(true));
	check_reset_from_every_start<double>("float", Variant::FLOAT, Variant(2.5), Variant(true));
	check_reset_from_every_start<String>("String", Variant::STRING, Variant("text"), Variant(true));
}

TEST_CASE("[VariantInitialization] change_and_reset on vectors and rectangles") {
	check_reset_from_every_start<Vector2>("Vector2", Variant::VECTOR2, Variant(Vector2(1, 2)), Variant(true));
	check_reset_from_every_start<Vector2i>("Vector2i", Variant::VECTOR2I, Variant(Vector2i(1, 2)), Variant(true));
	check_reset_from_every_start<Vector3>("Vector3", Variant::VECTOR3, Variant(Vector3(1, 2, 3)), Variant(true));
	check_reset_from_every_start<Vector3i>("Vector3i", Variant::VECTOR3I, Variant(Vector3i(1, 2, 3)), Variant(true));
	check_reset_from_every_start<Vector4>("Vector4", Variant::VECTOR4, Variant(Vector4(1, 2, 3, 4)), Variant(true));
	check_reset_from_every_start<Vector4i>("Vector4i", Variant::VECTOR4I, Variant(Vector4i(1, 2, 3, 4)), Variant(true));
	check_reset_from_every_start<Rect2>("Rect2", Variant::RECT2, Variant(Rect2(1, 2, 3, 4)), Variant(true));
	check_reset_from_every_start<Rect2i>("Rect2i", Variant::RECT2I, Variant(Rect2i(1, 2, 3, 4)), Variant(true));
}

TEST_CASE("[VariantInitialization] change_and_reset on transforms and shapes") {
	Transform3D moved_transform;
	moved_transform.origin = Vector3(1, 2, 3);
	Projection stretched_projection;
	stretched_projection.columns[0].x = 2;
	Transform2D scaled_transform;
	scaled_transform *= 3;

	check_reset_from_every_start<Transform3D>("Transform3D", Variant::TRANSFORM3D, Variant(moved_transform), Variant(true));
	check_reset_from_every_start<Projection>("Projection", Variant::PROJECTION, Variant(stretched_projection), Variant(true));
	check_reset_from_every_start<Transform2D>("Transform2D", Variant::TRANSFORM2D, Variant(scaled_transform), Variant(true));
	check_reset_from_every_start<Quaternion>("Quaternion", Variant::QUATERNION, Variant(Quaternion(1, 2, 3, 4)), Variant(true));
	check_reset_from_every_start<Plane>("Plane", Variant::PLANE, Variant(Plane(Vector3(), 1)), Variant(true));
	check_reset_from_every_start<Basis>("Basis", Variant::BASIS, Variant(Basis::from_scale(Vector3(2, 2, 2))), Variant(true));
	check_reset_from_every_start<AABB>("AABB", Variant::AABB, Variant(AABB(Vector3::UP, Vector3::RIGHT)), Variant(true));
	check_reset_from_every_start<Color>("Color", Variant::COLOR, Variant(Color::from_hsv(0.25, 0.5, 0.75)), Variant(true));
}

TEST_CASE("[VariantInitialization] change_and_reset on names and handles") {
	// A callable and a signal need a live object to point at.
	Object target;

	check_reset_from_every_start<StringName>("StringName", Variant::STRING_NAME, Variant(StringName("name")), Variant(true));
	check_reset_from_every_start<EntityPath>("EntityPath", Variant::ENTITY_PATH, Variant(EntityPath("a/b")), Variant(true));
	check_reset_from_every_start<RID>("RID", Variant::RID, Variant(RID::from_uint64(321ull)), Variant(true));
	check_reset_from_every_start<Callable>("Callable", Variant::CALLABLE, Variant(Callable(&target, "method")), Variant(true));
	check_reset_from_every_start<Signal>("Signal", Variant::SIGNAL, Variant(Signal(&target, "signal")), Variant(true));
}

TEST_CASE("[VariantInitialization] change_and_reset on containers") {
	check_reset_from_every_start<Dictionary>("Dictionary", Variant::DICTIONARY, Variant(Dictionary{ KeyValue{ Variant(3), Variant(4) } }), Variant(true));
	check_reset_from_every_start<Array>("Array", Variant::ARRAY, Variant(Array{ Variant(5) }), Variant(true));
}

TEST_CASE("[VariantInitialization] change_and_reset on packed arrays") {
	check_reset_from_every_start<PackedByteArray>("PackedByteArray", Variant::PACKED_BYTE_ARRAY, Variant(PackedByteArray{ 3, 4 }), Variant(true));
	check_reset_from_every_start<PackedInt32Array>("PackedInt32Array", Variant::PACKED_INT32_ARRAY, Variant(PackedInt32Array{ 3, 4 }), Variant(true));
	check_reset_from_every_start<PackedInt64Array>("PackedInt64Array", Variant::PACKED_INT64_ARRAY, Variant(PackedInt64Array{ 3, 4 }), Variant(true));
	check_reset_from_every_start<PackedFloat32Array>("PackedFloat32Array", Variant::PACKED_FLOAT32_ARRAY, Variant(PackedFloat32Array{ 3, 4 }), Variant(true));
	check_reset_from_every_start<PackedFloat64Array>("PackedFloat64Array", Variant::PACKED_FLOAT64_ARRAY, Variant(PackedFloat64Array{ 3, 4 }), Variant(true));
	check_reset_from_every_start<PackedStringArray>("PackedStringArray", Variant::PACKED_STRING_ARRAY, Variant(PackedStringArray{ "x", "y" }), Variant(true));
	check_reset_from_every_start<PackedVector2Array>("PackedVector2Array", Variant::PACKED_VECTOR2_ARRAY, Variant(PackedVector2Array{ Vector2::DOWN, Vector2::LEFT }), Variant(true));
	check_reset_from_every_start<PackedVector3Array>("PackedVector3Array", Variant::PACKED_VECTOR3_ARRAY, Variant(PackedVector3Array{ Vector3::DOWN, Vector3::LEFT }), Variant(true));
	check_reset_from_every_start<PackedColorArray>("PackedColorArray", Variant::PACKED_COLOR_ARRAY, Variant(PackedColorArray{ Color::from_hsv(0.3, 0.2, 0.1) }), Variant(true));
	check_reset_from_every_start<PackedVector4Array>("PackedVector4Array", Variant::PACKED_VECTOR4_ARRAY, Variant(PackedVector4Array{ Vector4(4, 3, 2, 1) }), Variant(true));
}

} // namespace TestVariantInitialization
