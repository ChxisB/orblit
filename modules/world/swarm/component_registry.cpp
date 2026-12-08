/**************************************************************************/
/*  component_registry.cpp                                                */

#include "component_registry.h"

#include "core/math/color.h"
#include "core/math/quaternion.h"
#include "core/math/transform_spatial.h"
#include "core/math/vector2.h"
#include "core/math/vector3.h"
#include "core/string/ustring.h"
#include "core/variant/variant.h"

namespace {

struct FieldTraits {
	uint32_t size;
	uint32_t align;
};

// The order matches SwarmFieldType. Sizes come from the types so a double precision build is right.
constexpr FieldTraits FIELD_TRAITS[FIELD_TYPE_COUNT] = {
	{ sizeof(uint8_t), alignof(uint8_t) },
	{ sizeof(int64_t), alignof(int64_t) },
	{ sizeof(float), alignof(float) },
	{ sizeof(Vector2), alignof(Vector2) },
	{ sizeof(Vector3), alignof(Vector3) },
	{ sizeof(Color), alignof(Color) },
	{ sizeof(Quaternion), alignof(Quaternion) },
	{ sizeof(Transform3D), alignof(Transform3D) },
	{ sizeof(uint64_t), alignof(uint64_t) },
};

constexpr bool fits_a_column() {
	for (const FieldTraits &traits : FIELD_TRAITS) {
		if (traits.align > ComponentRegistry::MAX_ALIGN || traits.size % traits.align != 0) {
			return false;
		}
	}
	return true;
}

static_assert(fits_a_column(), "Every field type must fit the alignment of a column.");
static_assert(std::is_trivially_copyable_v<Vector2> && std::is_trivially_copyable_v<Vector3> && std::is_trivially_copyable_v<Color> && std::is_trivially_copyable_v<Quaternion> && std::is_trivially_copyable_v<Transform3D>, "Field values are moved as bytes.");

template <class T>
void store_value(uint8_t *in_destination, const T &in_value) {
	memcpy(in_destination, &in_value, sizeof(T));
}

// The buffer starts zeroed, so only the types with a non-zero default write one.
void write_default(SwarmFieldType in_type_arg, uint8_t *in_destination) {
	switch (in_type_arg) {
		case FIELD_COLOR:
			store_value(in_destination, Color());
			break;
		case FIELD_QUATERNION:
			store_value(in_destination, Quaternion());
			break;
		case FIELD_TRANSFORM3D:
			store_value(in_destination, Transform3D());
			break;
		default:
			break;
	}
}

uint32_t round_up(uint32_t in_value, uint32_t in_align) {
	return (in_value + in_align - 1) & ~(in_align - 1);
}

} // namespace

uint32_t ComponentRegistry::get_field_size(SwarmFieldType in_type_arg) {
	return FIELD_TRAITS[in_type_arg].size;
}

uint32_t ComponentRegistry::get_field_align(SwarmFieldType in_type_arg) {
	return FIELD_TRAITS[in_type_arg].align;
}

bool ComponentRegistry::_has_valid_fields(const LocalVector<SwarmField> &in_fields) {
	RETURN_VALUE_IF_MSG(in_fields.size() > MAX_FIELDS, false, vformat("A component has at most %d fields.", MAX_FIELDS));
	for (uint32_t i = 0; i < in_fields.size(); i++) {
		RETURN_VALUE_IF_MSG(in_fields[i].name == StringName(), false, "A component field needs a name.");
		RETURN_VALUE_IF_MSG(in_fields[i].type >= FIELD_TYPE_COUNT, false, vformat("The field \"%s\" has an unknown type.", in_fields[i].name));
		for (uint32_t j = 0; j < i; j++) {
			RETURN_VALUE_IF_MSG(in_fields[j].name == in_fields[i].name, false, vformat("The field \"%s\" is listed twice.", in_fields[i].name));
		}
	}
	return true;
}

bool ComponentRegistry::_has_valid_offsets(const LocalVector<SwarmField> &in_fields, uint32_t in_size_arg) {
	for (uint32_t i = 0; i < in_fields.size(); i++) {
		const SwarmField &field = in_fields[i];
		const uint64_t end = uint64_t(field.offset) + get_field_size(field.type);
		RETURN_VALUE_IF_MSG(end > in_size_arg, false, vformat("The field \"%s\" does not fit inside the struct.", field.name));
		RETURN_VALUE_IF_MSG(field.offset % get_field_align(field.type) != 0, false, vformat("The field \"%s\" is not aligned for its type.", field.name));
		for (uint32_t j = 0; j < i; j++) {
			const SwarmField &other = in_fields[j];
			const bool apart = end <= other.offset || uint64_t(other.offset) + get_field_size(other.type) <= field.offset;
			RETURN_VALUE_IF_MSG(!apart, false, vformat("The fields \"%s\" and \"%s\" overlap.", other.name, field.name));
		}
	}
	return true;
}

bool ComponentRegistry::_has_same_layout(const SwarmComponent &in_a_arg, const SwarmComponent &in_b_arg) {
	if (in_a_arg.size != in_b_arg.size || in_a_arg.align != in_b_arg.align || in_a_arg.fields.size() != in_b_arg.fields.size()) {
		return false;
	}
	for (uint32_t i = 0; i < in_a_arg.fields.size(); i++) {
		const SwarmField &a = in_a_arg.fields[i];
		const SwarmField &b = in_b_arg.fields[i];
		if (a.name != b.name || a.type != b.type || a.offset != b.offset) {
			return false;
		}
	}
	return true;
}

ComponentId ComponentRegistry::_add(SwarmComponent &&in_component) {
	RETURN_VALUE_IF_MSG(in_component.name == StringName(), INVALID_COMPONENT, "A component needs a name.");
	const HashMap<StringName, ComponentId>::Iterator existing = by_name.find(in_component.name);
	if (existing != by_name.end()) {
		RETURN_VALUE_IF_MSG(!_has_same_layout(components[existing->value], in_component), INVALID_COMPONENT, vformat("The component \"%s\" is already registered with another layout.", in_component.name));
		return existing->value;
	}
	RETURN_VALUE_IF_MSG(components.size() >= MAX_COMPONENTS, INVALID_COMPONENT, vformat("A world has at most %d components.", MAX_COMPONENTS));
	const ComponentId id = components.size();
	by_name.insert(in_component.name, id);
	components.push_back(std::move(in_component));
	return id;
}

ComponentId ComponentRegistry::_add_native(SwarmComponent &&in_component) {
	RETURN_VALUE_IF(!_has_valid_fields(in_component.fields), INVALID_COMPONENT);
	RETURN_VALUE_IF(!_has_valid_offsets(in_component.fields, in_component.size), INVALID_COMPONENT);
	return _add(std::move(in_component));
}

ComponentId ComponentRegistry::add_schema(const StringName &in_name_arg, const LocalVector<SwarmField> &in_fields) {
	RETURN_VALUE_IF(!_has_valid_fields(in_fields), INVALID_COMPONENT);
	SwarmComponent component;
	component.name = in_name_arg;
	component.fields = in_fields;
	uint32_t offset = 0;
	for (SwarmField &field : component.fields) {
		const uint32_t align = get_field_align(field.type);
		offset = round_up(offset, align);
		field.offset = offset;
		offset += get_field_size(field.type);
		component.align = MAX(component.align, align);
	}
	component.size = round_up(offset, component.align);
	component.defaults.resize_initialized(component.size);
	for (const SwarmField &field : component.fields) {
		write_default(field.type, component.defaults.ptr() + field.offset);
	}
	return _add(std::move(component));
}

ComponentId ComponentRegistry::find(const StringName &in_name_arg) const {
	const HashMap<StringName, ComponentId>::ConstIterator found = by_name.find(in_name_arg);
	return found == by_name.end() ? INVALID_COMPONENT : found->value;
}
