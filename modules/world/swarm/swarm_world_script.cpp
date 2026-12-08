/**************************************************************************/
/*  swarm_world_script.cpp                                                */

#include "swarm_bulk.h"
#include "swarm_query.h"
#include "swarm_world.h"

#include "core/object/class_registry.h"

namespace {

// Reads a script's `{ "name": FIELD_TYPE }` into fields. Returns what is wrong, or an empty string.
String read_script_fields(const Dictionary &in_fields, LocalVector<SwarmField> &out_fields) {
	const Array names = in_fields.keys();
	for (int i = 0; i < names.size(); i++) {
		const Variant &name = names[i];
		const Variant &type = in_fields[name];
		if (name.get_type() != Variant::STRING && name.get_type() != Variant::STRING_NAME) {
			return "A field name must be a String or a StringName.";
		}
		if (type.get_type() != Variant::INT || int64_t(type) < 0 || int64_t(type) >= FIELD_TYPE_COUNT) {
			return vformat("The field \"%s\" needs one of the FIELD_ constants as its type.", name);
		}
		SwarmField field;
		field.name = name;
		field.type = SwarmFieldType(int64_t(type));
		out_fields.push_back(field);
	}
	return String();
}

constexpr MoteId mote_from_script(int64_t in_mote) {
	return MoteId::from_bits(uint64_t(in_mote));
}

const SwarmField *find_field_named(const SwarmComponent &in_component, const StringName &in_name_arg) {
	for (const SwarmField &field : in_component.fields) {
		if (field.name == in_name_arg) {
			return &field;
		}
	}
	return nullptr;
}

} // namespace

void SwarmWorld::register_members() {
	ClassRegistry::bind_method(D_METHOD("define_component", "name", "fields"), &SwarmWorld::script_define_component);
	ClassRegistry::bind_method(D_METHOD("create_mote", "components"), &SwarmWorld::script_create_mote, DEFVAL(PackedStringArray()));
	ClassRegistry::bind_method(D_METHOD("destroy_mote", "mote"), &SwarmWorld::script_destroy_mote);
	ClassRegistry::bind_method(D_METHOD("is_alive", "mote"), &SwarmWorld::script_is_alive);
	ClassRegistry::bind_method(D_METHOD("add_component", "mote", "component"), &SwarmWorld::script_add_component);
	ClassRegistry::bind_method(D_METHOD("remove_component", "mote", "component"), &SwarmWorld::script_remove_component);
	ClassRegistry::bind_method(D_METHOD("has_component", "mote", "component"), &SwarmWorld::script_has_component);
	ClassRegistry::bind_method(D_METHOD("get_value", "mote", "component", "field"), &SwarmWorld::script_get_value);
	ClassRegistry::bind_method(D_METHOD("set_value", "mote", "component", "field", "value"), &SwarmWorld::script_set_value);
	ClassRegistry::bind_method(D_METHOD("run_query", "with", "without", "optional", "callback"), &SwarmWorld::script_run_query);
	ClassRegistry::bind_method(D_METHOD("get_mote_count"), &SwarmWorld::get_mote_count);

	BIND_CONSTANT(FIELD_BOOL);
	BIND_CONSTANT(FIELD_INT);
	BIND_CONSTANT(FIELD_FLOAT);
	BIND_CONSTANT(FIELD_VECTOR2);
	BIND_CONSTANT(FIELD_VECTOR3);
	BIND_CONSTANT(FIELD_COLOR);
	BIND_CONSTANT(FIELD_QUATERNION);
	BIND_CONSTANT(FIELD_TRANSFORM3D);
	BIND_CONSTANT(FIELD_MOTE);
}

bool SwarmWorld::_find_components(const PackedStringArray &in_names, LocalVector<ComponentId> &out_ids) const {
	for (const String &name : in_names) {
		const ComponentId id = find_component(name);
		RETURN_VALUE_IF_MSG(id == INVALID_COMPONENT, false, vformat("The component \"%s\" does not exist.", name));
		out_ids.push_back(id);
	}
	return true;
}

uint8_t *SwarmWorld::_find_field_value(int64_t in_mote, const StringName &in_component, const StringName &in_field, const SwarmField *&out_field) {
	const ComponentId id = find_component(in_component);
	RETURN_VALUE_IF_MSG(id == INVALID_COMPONENT, nullptr, vformat("The component \"%s\" does not exist.", in_component));
	out_field = find_field_named(registry.get(id), in_field);
	RETURN_VALUE_IF_NULL_MSG(out_field, nullptr, vformat("The component \"%s\" has no field \"%s\".", in_component, in_field));
	uint8_t *value = get_component_data(mote_from_script(in_mote), id);
	return value ? value + out_field->offset : nullptr;
}

int64_t SwarmWorld::script_define_component(const StringName &in_name_arg, const Dictionary &in_fields) {
	LocalVector<SwarmField> fields;
	const String problem = read_script_fields(in_fields, fields);
	RETURN_VALUE_IF_MSG(!problem.is_empty(), -1, problem);
	const ComponentId id = register_schema(in_name_arg, fields);
	return id == INVALID_COMPONENT ? -1 : int64_t(id);
}

int64_t SwarmWorld::script_create_mote(const PackedStringArray &in_components) {
	LocalVector<ComponentId> ids;
	if (!_find_components(in_components, ids)) {
		return 0;
	}
	return int64_t(create_mote(ComponentSet(ids)).get_bits());
}

bool SwarmWorld::script_destroy_mote(int64_t in_mote) {
	return destroy_mote(mote_from_script(in_mote));
}

bool SwarmWorld::script_is_alive(int64_t in_mote) const {
	return is_alive(mote_from_script(in_mote));
}

bool SwarmWorld::script_add_component(int64_t in_mote, const StringName &in_component) {
	const ComponentId id = find_component(in_component);
	RETURN_VALUE_IF_MSG(id == INVALID_COMPONENT, false, vformat("The component \"%s\" does not exist.", in_component));
	return add_component(mote_from_script(in_mote), id);
}

bool SwarmWorld::script_remove_component(int64_t in_mote, const StringName &in_component) {
	const ComponentId id = find_component(in_component);
	RETURN_VALUE_IF_MSG(id == INVALID_COMPONENT, false, vformat("The component \"%s\" does not exist.", in_component));
	return remove_component(mote_from_script(in_mote), id);
}

bool SwarmWorld::script_has_component(int64_t in_mote, const StringName &in_component) const {
	const ComponentId id = find_component(in_component);
	return id != INVALID_COMPONENT && has_component(mote_from_script(in_mote), id);
}

Variant SwarmWorld::script_get_value(int64_t in_mote, const StringName &in_component, const StringName &in_field) {
	const SwarmField *field = nullptr;
	const uint8_t *value = _find_field_value(in_mote, in_component, in_field, field);
	return value ? SwarmBulk::read_field(field->type, value) : Variant();
}

bool SwarmWorld::script_set_value(int64_t in_mote, const StringName &in_component, const StringName &in_field, const Variant &in_value) {
	const SwarmField *field = nullptr;
	uint8_t *value = _find_field_value(in_mote, in_component, in_field, field);
	return value && SwarmBulk::write_field(field->type, in_value, value);
}

void SwarmWorld::script_run_query(const PackedStringArray &in_with, const PackedStringArray &in_without, const PackedStringArray &in_optional, const Callable &in_callback) {
	RETURN_IF_MSG(in_callback.is_null(), "A query needs a callback to run on each table.");
	SwarmQueryTerms terms;
	if (!_find_components(in_with, terms.with) || !_find_components(in_without, terms.without) || !_find_components(in_optional, terms.optional)) {
		return;
	}
	SwarmQuery query(Ref<SwarmWorld>(this), terms);
	if (!query.is_valid()) {
		return;
	}
	const SwarmLock lock(*this);
	query.each([&](const SwarmSpan &in_span) {
		Dictionary columns = SwarmBulk::pack(in_span);
		in_callback.call(columns);
		SwarmBulk::unpack(in_span, columns);
	});
}
