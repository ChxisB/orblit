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
Variant field_to_variant(const uint8_t *p_value) {
	Stored stored;
	memcpy(&stored, p_value, sizeof(Stored));
	return Variant(Held(stored));
}

template <class Stored, class Held>
void variant_to_field(const Variant &p_from, uint8_t *p_value) {
	const Stored stored = Stored(Held(p_from));
	memcpy(p_value, &stored, sizeof(Stored));
}

template <class A>
Variant gather_array(const FieldRegion &p_region) {
	A array;
	array.resize(int64_t(p_region.count) * p_region.size / sizeof(ElementOf<A>));
	uint8_t *out = reinterpret_cast<uint8_t *>(array.ptrw());
	for (uint32_t i = 0; i < p_region.count; i++) {
		memcpy(out + size_t(i) * p_region.size, p_region.column + size_t(i) * p_region.stride + p_region.offset, p_region.size);
	}
	return Variant(array);
}

template <class A>
bool scatter_array(const Variant &p_from, const FieldRegion &p_region) {
	const A array = p_from;
	if (size_t(array.size()) * sizeof(ElementOf<A>) != size_t(p_region.count) * p_region.size) {
		return false;
	}
	const uint8_t *in = reinterpret_cast<const uint8_t *>(array.ptr());
	for (uint32_t i = 0; i < p_region.count; i++) {
		memcpy(p_region.column + size_t(i) * p_region.stride + p_region.offset, in + size_t(i) * p_region.size, p_region.size);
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

ComponentId column_component(const SwarmQueryTerms &p_terms, uint32_t p_column) {
	const uint32_t with_count = p_terms.with.size();
	return p_column < with_count ? p_terms.with[p_column] : p_terms.optional[p_column - with_count];
}

FieldRegion region_of(const SwarmComponent &p_component, const SwarmField &p_field, uint8_t *p_column, uint32_t p_count) {
	return { p_column, p_component.size, p_field.offset, ComponentRegistry::get_field_size(p_field.type), p_count };
}

// Calls `p_fn(component, column)` for each column of the span that has values.
template <class F>
void for_each_column(const SwarmSpan &p_span, F &&p_fn) {
	const SwarmQuery &query = *p_span.query;
	for (uint32_t i = 0; i < query.get_column_count(); i++) {
		if (p_span.columns[i]) {
			p_fn(query.get_world()->get_component_info(column_component(query.get_terms(), i)), p_span.columns[i]);
		}
	}
}

PackedInt64Array pack_motes(const SwarmSpan &p_span) {
	PackedInt64Array motes;
	motes.resize(p_span.count);
	int64_t *out = motes.ptrw();
	for (uint32_t i = 0; i < p_span.count; i++) {
		out[i] = int64_t(p_span.motes[i].get_bits());
	}
	return motes;
}

void unpack_field(const SwarmComponent &p_component, const SwarmField &p_field, const Variant &p_array, const FieldRegion &p_region) {
	const Codec &codec = CODECS[p_field.type];
	if (p_array.get_type() != codec.array) {
		ERR_PRINT(vformat("The field \"%s.%s\" was not written back, because it is no longer a %s.", p_component.name, p_field.name, Variant::get_type_name(codec.array)));
	} else if (!codec.scatter(p_array, p_region)) {
		ERR_PRINT(vformat("The field \"%s.%s\" was not written back, because its length changed.", p_component.name, p_field.name));
	}
}

void unpack_column(const SwarmComponent &p_component, uint8_t *p_column, uint32_t p_count, const Dictionary &p_fields) {
	for (const SwarmField &field : p_component.fields) {
		if (p_fields.has(field.name)) {
			unpack_field(p_component, field, p_fields[field.name], region_of(p_component, field, p_column, p_count));
		}
	}
}

} // namespace

namespace SwarmBulk {

Variant::Type get_held_type(SwarmFieldType p_type) {
	return CODECS[p_type].held;
}

Variant read_field(SwarmFieldType p_type, const uint8_t *p_value) {
	return CODECS[p_type].load(p_value);
}

bool write_field(SwarmFieldType p_type, const Variant &p_from, uint8_t *p_value) {
	const Codec &codec = CODECS[p_type];
	ERR_FAIL_COND_V_MSG(!Variant::can_convert_strict(p_from.get_type(), codec.held), false, vformat("A %s cannot be stored in a %s field.", Variant::get_type_name(p_from.get_type()), Variant::get_type_name(codec.held)));
	codec.store(p_from, p_value);
	return true;
}

Dictionary pack(const SwarmSpan &p_span) {
	Dictionary result;
	ERR_FAIL_NULL_V(p_span.query, result);
	Dictionary columns;
	for_each_column(p_span, [&](const SwarmComponent &p_component, uint8_t *p_column) {
		Dictionary fields;
		for (const SwarmField &field : p_component.fields) {
			fields[field.name] = CODECS[field.type].gather(region_of(p_component, field, p_column, p_span.count));
		}
		columns[p_component.name] = fields;
	});
	result["count"] = p_span.count;
	result["motes"] = pack_motes(p_span);
	result["columns"] = columns;
	return result;
}

void unpack(const SwarmSpan &p_span, const Dictionary &p_columns) {
	ERR_FAIL_NULL(p_span.query);
	const Variant columns = p_columns.get("columns", Variant());
	if (columns.get_type() != Variant::DICTIONARY) {
		return;
	}
	const Dictionary by_component = columns;
	for_each_column(p_span, [&](const SwarmComponent &p_component, uint8_t *p_column) {
		const Variant fields = by_component.get(p_component.name, Variant());
		if (fields.get_type() == Variant::DICTIONARY) {
			unpack_column(p_component, p_column, p_span.count, fields);
		}
	});
}

} // namespace SwarmBulk
