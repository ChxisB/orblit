/**************************************************************************/
/*  swarm_bulk.cpp                                                        */

#include "swarm_bulk.h"

#include "core/math/color.h"
#include "core/math/quaternion.h"
#include "core/math/transform_spatial.h"
#include "core/math/vector2.h"
#include "core/math/vector3.h"
#include "core/math/vector4.h"

#include <type_traits>

namespace {

// The rows of a Transform3D are its basis, then its origin, and each is a Vector3.
static_assert(sizeof(Transform3D) == 4 * sizeof(Vector3), "A Transform3D must pack as four Vector3.");
static_assert(sizeof(Quaternion) == sizeof(Vector4), "A Quaternion must pack as a Vector4.");

// Where one field sits in a column: `count` values, each `stride` bytes apart, with the field `offset`
// bytes into each and `size` bytes long.
struct FieldRegion {
	uint8_t *column;
	uint32_t stride;
	uint32_t offset;
	uint32_t size;
	uint32_t count;
};

template <class A>
using ElementOf = std::remove_cv_t<std::remove_pointer_t<decltype(std::declval<const A &>().ptr())>>;

template <class Stored, class Held>
Variant field_to_variant(const uint8_t *in_value) {
	Stored stored;
	memcpy(&stored, in_value, sizeof(Stored));
	return Variant(Held(stored));
}

template <class Stored, class Held>
void variant_to_field(const Variant &in_from, uint8_t *in_value) {
	const Stored stored = Stored(Held(in_from));
	memcpy(in_value, &stored, sizeof(Stored));
}

template <class A>
Variant gather_array(const FieldRegion &in_region_arg) {
	A array;
	array.resize(int64_t(in_region_arg.count) * in_region_arg.size / sizeof(ElementOf<A>));
	uint8_t *out = reinterpret_cast<uint8_t *>(array.ptrw());
	for (uint32_t i = 0; i < in_region_arg.count; i++) {
		memcpy(out + size_t(i) * in_region_arg.size, in_region_arg.column + size_t(i) * in_region_arg.stride + in_region_arg.offset, in_region_arg.size);
	}
	return Variant(array);
}

template <class A>
bool scatter_array(const Variant &in_from, const FieldRegion &in_region_arg) {
	const A array = in_from;
	if (size_t(array.size()) * sizeof(ElementOf<A>) != size_t(in_region_arg.count) * in_region_arg.size) {
		return false;
	}
	const uint8_t *in = reinterpret_cast<const uint8_t *>(array.ptr());
	for (uint32_t i = 0; i < in_region_arg.count; i++) {
		memcpy(in_region_arg.column + size_t(i) * in_region_arg.stride + in_region_arg.offset, in + size_t(i) * in_region_arg.size, in_region_arg.size);
	}
	return true;
}

// How one field type crosses to a script. `held` is the Variant type a script passes to set a field, and
// `array` is the type of the column it gets back.
struct Codec {
	Variant::Type held;
	Variant::Type array;
	Variant (*load)(const uint8_t *);
	void (*store)(const Variant &, uint8_t *);
	Variant (*gather)(const FieldRegion &);
	bool (*scatter)(const Variant &, const FieldRegion &);
};

// The order matches SwarmFieldType. A mote handle is an int, and a bool is a byte in a column.
const Codec CODECS[FIELD_TYPE_COUNT] = {
	{ Variant::BOOL, Variant::PACKED_BYTE_ARRAY, field_to_variant<uint8_t, bool>, variant_to_field<uint8_t, bool>, gather_array<PackedByteArray>, scatter_array<PackedByteArray> },
	{ Variant::INT, Variant::PACKED_INT64_ARRAY, field_to_variant<int64_t, int64_t>, variant_to_field<int64_t, int64_t>, gather_array<PackedInt64Array>, scatter_array<PackedInt64Array> },
	{ Variant::FLOAT, Variant::PACKED_FLOAT32_ARRAY, field_to_variant<float, float>, variant_to_field<float, float>, gather_array<PackedFloat32Array>, scatter_array<PackedFloat32Array> },
	{ Variant::VECTOR2, Variant::PACKED_VECTOR2_ARRAY, field_to_variant<Vector2, Vector2>, variant_to_field<Vector2, Vector2>, gather_array<PackedVector2Array>, scatter_array<PackedVector2Array> },
	{ Variant::VECTOR3, Variant::PACKED_VECTOR3_ARRAY, field_to_variant<Vector3, Vector3>, variant_to_field<Vector3, Vector3>, gather_array<PackedVector3Array>, scatter_array<PackedVector3Array> },
	{ Variant::COLOR, Variant::PACKED_COLOR_ARRAY, field_to_variant<Color, Color>, variant_to_field<Color, Color>, gather_array<PackedColorArray>, scatter_array<PackedColorArray> },
	{ Variant::QUATERNION, Variant::PACKED_VECTOR4_ARRAY, field_to_variant<Quaternion, Quaternion>, variant_to_field<Quaternion, Quaternion>, gather_array<PackedVector4Array>, scatter_array<PackedVector4Array> },
	{ Variant::TRANSFORM3D, Variant::PACKED_VECTOR3_ARRAY, field_to_variant<Transform3D, Transform3D>, variant_to_field<Transform3D, Transform3D>, gather_array<PackedVector3Array>, scatter_array<PackedVector3Array> },
	{ Variant::INT, Variant::PACKED_INT64_ARRAY, field_to_variant<uint64_t, int64_t>, variant_to_field<uint64_t, int64_t>, gather_array<PackedInt64Array>, scatter_array<PackedInt64Array> },
};

ComponentId column_component(const SwarmQueryTerms &in_terms, uint32_t in_column) {
	const uint32_t with_count = in_terms.with.size();
	return in_column < with_count ? in_terms.with[in_column] : in_terms.optional[in_column - with_count];
}

FieldRegion region_of(const SwarmComponent &in_component, const SwarmField &in_field, uint8_t *in_column, uint32_t in_count) {
	return { in_column, in_component.size, in_field.offset, ComponentRegistry::get_field_size(in_field.type), in_count };
}

// Calls `in_fn(component, column)` for each column of the span that has values.
template <class F>
void for_each_column(const SwarmSpan &in_span, F &&in_fn) {
	const SwarmQuery &query = *in_span.query;
	for (uint32_t i = 0; i < query.get_column_count(); i++) {
		if (in_span.columns[i]) {
			in_fn(query.get_world()->get_component_info(column_component(query.get_terms(), i)), in_span.columns[i]);
		}
	}
}

PackedInt64Array pack_motes(const SwarmSpan &in_span) {
	PackedInt64Array motes;
	motes.resize(in_span.count);
	int64_t *out = motes.ptrw();
	for (uint32_t i = 0; i < in_span.count; i++) {
		out[i] = int64_t(in_span.motes[i].get_bits());
	}
	return motes;
}

void unpack_field(const SwarmComponent &in_component, const SwarmField &in_field, const Variant &in_array, const FieldRegion &in_region_arg) {
	const Codec &codec = CODECS[in_field.type];
	if (in_array.get_type() != codec.array) {
		PRINT_ERROR(vformat("The field \"%s.%s\" was not written back, because it is no longer a %s.", in_component.name, in_field.name, Variant::get_type_name(codec.array)));
	} else if (!codec.scatter(in_array, in_region_arg)) {
		PRINT_ERROR(vformat("The field \"%s.%s\" was not written back, because its length changed.", in_component.name, in_field.name));
	}
}

void unpack_column(const SwarmComponent &in_component, uint8_t *in_column, uint32_t in_count, const Dictionary &in_fields) {
	for (const SwarmField &field : in_component.fields) {
		if (in_fields.has(field.name)) {
			unpack_field(in_component, field, in_fields[field.name], region_of(in_component, field, in_column, in_count));
		}
	}
}

} // namespace

namespace SwarmBulk {

Variant::Type get_held_type(SwarmFieldType in_type_arg) {
	return CODECS[in_type_arg].held;
}

Variant read_field(SwarmFieldType in_type_arg, const uint8_t *in_value) {
	return CODECS[in_type_arg].load(in_value);
}

bool write_field(SwarmFieldType in_type_arg, const Variant &in_from, uint8_t *in_value) {
	const Codec &codec = CODECS[in_type_arg];
	RETURN_VALUE_IF_MSG(!Variant::can_convert_strict(in_from.get_type(), codec.held), false, vformat("A %s cannot be stored in a %s field.", Variant::get_type_name(in_from.get_type()), Variant::get_type_name(codec.held)));
	codec.store(in_from, in_value);
	return true;
}

Dictionary pack(const SwarmSpan &in_span) {
	Dictionary result;
	RETURN_VALUE_IF_NULL(in_span.query, result);
	Dictionary columns;
	for_each_column(in_span, [&](const SwarmComponent &in_component, uint8_t *in_column) {
		Dictionary fields;
		for (const SwarmField &field : in_component.fields) {
			fields[field.name] = CODECS[field.type].gather(region_of(in_component, field, in_column, in_span.count));
		}
		columns[in_component.name] = fields;
	});
	result["count"] = in_span.count;
	result["motes"] = pack_motes(in_span);
	result["columns"] = columns;
	return result;
}

void unpack(const SwarmSpan &in_span, const Dictionary &in_columns) {
	RETURN_IF_NULL(in_span.query);
	const Variant columns = in_columns.get("columns", Variant());
	if (columns.get_type() != Variant::DICTIONARY) {
		return;
	}
	const Dictionary by_component = columns;
	for_each_column(in_span, [&](const SwarmComponent &in_component, uint8_t *in_column) {
		const Variant fields = by_component.get(in_component.name, Variant());
		if (fields.get_type() == Variant::DICTIONARY) {
			unpack_column(in_component, in_column, in_span.count, fields);
		}
	});
}

} // namespace SwarmBulk
