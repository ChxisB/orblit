/**************************************************************************/
/*  swarm_source.cpp                                                      */

#include "swarm_source.h"

namespace {

// "Component.field" as its two names. False when either half is missing.
bool split_source(const String &p_source, StringName &r_component, StringName &r_field) {
	const int dot = p_source.find_char('.');
	if (dot <= 0 || dot == p_source.length() - 1) {
		return false;
	}
	r_component = p_source.substr(0, dot);
	r_field = p_source.substr(dot + 1);
	return true;
}

// The names a script sees, in the order of SwarmFieldType.
constexpr const char *FIELD_TYPE_NAMES[] = { "bool", "int", "float", "Vector2", "Vector3", "Color", "Quaternion", "Transform3D", "Mote" };
static_assert(sizeof(FIELD_TYPE_NAMES) / sizeof(FIELD_TYPE_NAMES[0]) == FIELD_TYPE_COUNT, "Name every field type.");

// "Vector2, Vector3 or Transform3D" for the types in `p_types`, a mask of SwarmSource::type_bit.
String list_types(uint32_t p_types) {
	String list;
	String last;
	for (uint32_t i = 0; i < FIELD_TYPE_COUNT; i++) {
		if (!(p_types & SwarmSource::type_bit(SwarmFieldType(i)))) {
			continue;
		}
		if (!last.is_empty()) {
			list += list.is_empty() ? last : ", " + last;
		}
		last = FIELD_TYPE_NAMES[i];
	}
	return list.is_empty() ? last : list + " or " + last;
}

} // namespace

String SwarmSource::find(const SwarmWorld &p_world, const String &p_text, uint32_t p_accepted, SwarmSource &r_source) {
	StringName component_name;
	StringName field_name;
	if (!split_source(p_text, component_name, field_name)) {
		return vformat("\"%s\" is not a source. Write it as \"Component.field\".", p_text);
	}
	const ComponentId id = p_world.find_component(component_name);
	if (id == INVALID_COMPONENT) {
		return vformat("The component \"%s\" does not exist in the world yet.", component_name);
	}
	const SwarmComponent &info = p_world.get_component_info(id);
	const SwarmField *field = info.find_field(field_name);
	if (field == nullptr) {
		return vformat("The component \"%s\" has no field \"%s\".", component_name, field_name);
	}
	if (!(p_accepted & type_bit(field->type))) {
		return vformat("The field \"%s\" has the type %s. It must be %s.", p_text, FIELD_TYPE_NAMES[field->type], list_types(p_accepted));
	}
	r_source.component = id;
	r_source.type = field->type;
	r_source.component_size = info.size;
	r_source.field_offset = field->offset;
	return String();
}

void SwarmSource::bind(SwarmQueryTerms &r_terms) {
	int64_t found = r_terms.with.find(component);
	if (found < 0) {
		found = r_terms.with.size();
		r_terms.with.push_back(component);
	}
	column = uint32_t(found);
}
