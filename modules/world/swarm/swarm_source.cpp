/**************************************************************************/
/*  swarm_source.cpp                                                      */

#include "swarm_source.h"

namespace {

// "Component.field" as its two names. False when either half is missing.
bool split_source(const String &in_source, StringName &out_component, StringName &out_field) {
	const int dot = in_source.find_char('.');
	if (dot <= 0 || dot == in_source.length() - 1) {
		return false;
	}
	out_component = in_source.substr(0, dot);
	out_field = in_source.substr(dot + 1);
	return true;
}

// The names a script sees, in the order of SwarmFieldType.
constexpr const char *FIELD_TYPE_NAMES[] = { "bool", "int", "float", "Vector2", "Vector3", "Color", "Quaternion", "Transform3D", "Mote" };
static_assert(sizeof(FIELD_TYPE_NAMES) / sizeof(FIELD_TYPE_NAMES[0]) == FIELD_TYPE_COUNT, "Name every field type.");

// "Vector2, Vector3 or Transform3D" for the types in `in_types`, a mask of SwarmSource::type_bit.
String list_types(uint32_t in_types) {
	String list;
	String last;
	for (uint32_t i = 0; i < FIELD_TYPE_COUNT; i++) {
		if (!(in_types & SwarmSource::type_bit(SwarmFieldType(i)))) {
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

String SwarmSource::find(const SwarmWorld &in_world, const String &in_text, uint32_t in_accepted, SwarmSource &out_source) {
	StringName component_name;
	StringName field_name;
	if (!split_source(in_text, component_name, field_name)) {
		return vformat("\"%s\" is not a source. Write it as \"Component.field\".", in_text);
	}
	const ComponentId id = in_world.find_component(component_name);
	if (id == INVALID_COMPONENT) {
		return vformat("The component \"%s\" does not exist in the world yet.", component_name);
	}
	const SwarmComponent &info = in_world.get_component_info(id);
	const SwarmField *field = info.find_field(field_name);
	if (field == nullptr) {
		return vformat("The component \"%s\" has no field \"%s\".", component_name, field_name);
	}
	if (!(in_accepted & type_bit(field->type))) {
		return vformat("The field \"%s\" has the type %s. It must be %s.", in_text, FIELD_TYPE_NAMES[field->type], list_types(in_accepted));
	}
	out_source.component = id;
	out_source.type = field->type;
	out_source.component_size = info.size;
	out_source.field_offset = field->offset;
	return String();
}

void SwarmSource::bind(SwarmQueryTerms &out_terms) {
	int64_t found = out_terms.with.find(component);
	if (found < 0) {
		found = out_terms.with.size();
		out_terms.with.push_back(component);
	}
	column = uint32_t(found);
}
