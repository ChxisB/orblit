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
void store_value(uint8_t *p_destination, const T &p_value) {
	memcpy(p_destination, &p_value, sizeof(T));
}

// The buffer starts zeroed, so only the types with a non-zero default write one.
void write_default(SwarmFieldType p_type, uint8_t *p_destination) {
	switch (p_type) {
		case FIELD_COLOR:
			store_value(p_destination, Color());
			break;
		case FIELD_QUATERNION:
			store_value(p_destination, Quaternion());
			break;
		case FIELD_TRANSFORM3D:
			store_value(p_destination, Transform3D());
			break;
		default:
			break;
	}
}

uint32_t round_up(uint32_t p_value, uint32_t p_align) {
	return (p_value + p_align - 1) & ~(p_align - 1);
}

} // namespace

uint32_t ComponentRegistry::get_field_size(SwarmFieldType p_type) {
	return FIELD_TRAITS[p_type].size;
}

uint32_t ComponentRegistry::get_field_align(SwarmFieldType p_type) {
	return FIELD_TRAITS[p_type].align;
}

bool ComponentRegistry::_has_valid_fields(const LocalVector<SwarmField> &p_fields) {
	ERR_FAIL_COND_V_MSG(p_fields.size() > MAX_FIELDS, false, vformat("A component has at most %d fields.", MAX_FIELDS));
	for (uint32_t i = 0; i < p_fields.size(); i++) {
		ERR_FAIL_COND_V_MSG(p_fields[i].name == StringName(), false, "A component field needs a name.");
		ERR_FAIL_COND_V_MSG(p_fields[i].type >= FIELD_TYPE_COUNT, false, vformat("The field \"%s\" has an unknown type.", p_fields[i].name));
		for (uint32_t j = 0; j < i; j++) {
			ERR_FAIL_COND_V_MSG(p_fields[j].name == p_fields[i].name, false, vformat("The field \"%s\" is listed twice.", p_fields[i].name));
		}
	}
	return true;
}

bool ComponentRegistry::_has_valid_offsets(const LocalVector<SwarmField> &p_fields, uint32_t p_size) {
	for (uint32_t i = 0; i < p_fields.size(); i++) {
		const SwarmField &field = p_fields[i];
		const uint64_t end = uint64_t(field.offset) + get_field_size(field.type);
		ERR_FAIL_COND_V_MSG(end > p_size, false, vformat("The field \"%s\" does not fit inside the struct.", field.name));
		ERR_FAIL_COND_V_MSG(field.offset % get_field_align(field.type) != 0, false, vformat("The field \"%s\" is not aligned for its type.", field.name));
		for (uint32_t j = 0; j < i; j++) {
			const SwarmField &other = p_fields[j];
			const bool apart = end <= other.offset || uint64_t(other.offset) + get_field_size(other.type) <= field.offset;
			ERR_FAIL_COND_V_MSG(!apart, false, vformat("The fields \"%s\" and \"%s\" overlap.", other.name, field.name));
		}
	}
	return true;
}

bool ComponentRegistry::_has_same_layout(const SwarmComponent &p_a, const SwarmComponent &p_b) {
	if (p_a.size != p_b.size || p_a.align != p_b.align || p_a.fields.size() != p_b.fields.size()) {
		return false;
	}
	for (uint32_t i = 0; i < p_a.fields.size(); i++) {
		const SwarmField &a = p_a.fields[i];
		const SwarmField &b = p_b.fields[i];
		if (a.name != b.name || a.type != b.type || a.offset != b.offset) {
			return false;
		}
	}
	return true;
}

ComponentId ComponentRegistry::_add(SwarmComponent &&p_component) {
	ERR_FAIL_COND_V_MSG(p_component.name == StringName(), INVALID_COMPONENT, "A component needs a name.");
	const HashMap<StringName, ComponentId>::Iterator existing = by_name.find(p_component.name);
	if (existing != by_name.end()) {
		ERR_FAIL_COND_V_MSG(!_has_same_layout(components[existing->value], p_component), INVALID_COMPONENT, vformat("The component \"%s\" is already registered with another layout.", p_component.name));
		return existing->value;
	}
	ERR_FAIL_COND_V_MSG(components.size() >= MAX_COMPONENTS, INVALID_COMPONENT, vformat("A world has at most %d components.", MAX_COMPONENTS));
	const ComponentId id = components.size();
	by_name.insert(p_component.name, id);
	components.push_back(std::move(p_component));
	return id;
}

ComponentId ComponentRegistry::_add_native(SwarmComponent &&p_component) {
	ERR_FAIL_COND_V(!_has_valid_fields(p_component.fields), INVALID_COMPONENT);
	ERR_FAIL_COND_V(!_has_valid_offsets(p_component.fields, p_component.size), INVALID_COMPONENT);
	return _add(std::move(p_component));
}

ComponentId ComponentRegistry::add_schema(const StringName &p_name, const LocalVector<SwarmField> &p_fields) {
	ERR_FAIL_COND_V(!_has_valid_fields(p_fields), INVALID_COMPONENT);
	SwarmComponent component;
	component.name = p_name;
	component.fields = p_fields;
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

ComponentId ComponentRegistry::find(const StringName &p_name) const {
	const HashMap<StringName, ComponentId>::ConstIterator found = by_name.find(p_name);
	return found == by_name.end() ? INVALID_COMPONENT : found->value;
}
