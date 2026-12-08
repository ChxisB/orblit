/**************************************************************************/
/*  swarm_template.cpp                                                    */

#include "swarm_template.h"

#include "swarm_bulk.h"

#include "core/object/class_registry.h"

namespace {

// The values of a template after they were checked against the world's schemas.
struct Encoded {
	LocalVector<ComponentId> ids;
	// The bytes of each component in `ids`, in the same order. Empty for a tag.
	LocalVector<LocalVector<uint8_t>> values;
};

bool is_name(const Variant &p_value) {
	return p_value.get_type() == Variant::STRING || p_value.get_type() == Variant::STRING_NAME;
}

// The defaults of the component with the template's fields written over them.
bool encode_component(const SwarmComponent &p_info, const Dictionary &p_fields, LocalVector<uint8_t> &r_bytes) {
	r_bytes = LocalVector<uint8_t>(p_info.defaults.span());
	const Array names = p_fields.keys();
	for (int i = 0; i < names.size(); i++) {
		ERR_FAIL_COND_V_MSG(!is_name(names[i]), false, vformat("A field of \"%s\" is named with something that is not text.", p_info.name));
		const SwarmField *field = p_info.find_field(names[i]);
		ERR_FAIL_NULL_V_MSG(field, false, vformat("The component \"%s\" has no field \"%s\".", p_info.name, names[i]));
		if (!SwarmBulk::write_field(field->type, p_fields[names[i]], r_bytes.ptr() + field->offset)) {
			return false;
		}
	}
	return true;
}

bool encode_template(const SwarmWorld &p_world, const Dictionary &p_components, Encoded &r_encoded) {
	const Array names = p_components.keys();
	for (int i = 0; i < names.size(); i++) {
		ERR_FAIL_COND_V_MSG(!is_name(names[i]), false, "A component of a template is named with something that is not text.");
		const ComponentId id = p_world.find_component(names[i]);
		ERR_FAIL_COND_V_MSG(id == INVALID_COMPONENT, false, vformat("The component \"%s\" does not exist.", names[i]));
		const Variant &fields = p_components[names[i]];
		ERR_FAIL_COND_V_MSG(fields.get_type() != Variant::DICTIONARY, false, vformat("The values of \"%s\" need a Dictionary of field names and values.", names[i]));
		LocalVector<uint8_t> bytes;
		if (!encode_component(p_world.get_component_info(id), fields, bytes)) {
			return false;
		}
		r_encoded.ids.push_back(id);
		r_encoded.values.push_back(std::move(bytes));
	}
	return true;
}

} // namespace

void SwarmTemplate::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_components", "components"), &SwarmTemplate::set_components);
	ClassRegistry::bind_method(D_METHOD("get_components"), &SwarmTemplate::get_components);
	ClassRegistry::bind_method(D_METHOD("spawn", "world", "count"), &SwarmTemplate::script_spawn, DEFVAL(1));

	ADD_PROPERTY(PropertyInfo(Variant::DICTIONARY, "components"), "set_components", "get_components");
}

void SwarmTemplate::set_components(const Dictionary &p_components) {
	components = p_components;
	emit_changed();
}

bool SwarmTemplate::spawn(SwarmWorld &p_world, uint32_t p_count, LocalVector<MoteId> &r_motes) const {
	ERR_FAIL_COND_V_MSG(p_world.is_locked(), false, "Motes cannot be made while the world is locked. Spawn after the system has run.");
	ERR_FAIL_COND_V_MSG(p_count > MAX_SPAWN, false, vformat("A template makes at most %d motes in one call.", MAX_SPAWN));
	Encoded encoded;
	if (!encode_template(p_world, components, encoded)) {
		return false;
	}
	const ComponentSet set(encoded.ids);
	r_motes.reserve(r_motes.size() + p_count);
	for (uint32_t i = 0; i < p_count; i++) {
		const MoteId mote = p_world.create_mote(set);
		r_motes.push_back(mote);
		for (uint32_t c = 0; c < encoded.ids.size(); c++) {
			const LocalVector<uint8_t> &bytes = encoded.values[c];
			if (!bytes.is_empty()) {
				(void)p_world.set_component_data(mote, encoded.ids[c], bytes.ptr(), bytes.size());
			}
		}
	}
	return true;
}

PackedInt64Array SwarmTemplate::script_spawn(const Ref<SwarmWorld> &p_world, int64_t p_count) const {
	PackedInt64Array result;
	ERR_FAIL_COND_V_MSG(p_world.is_null(), result, "A template needs a world to spawn in.");
	ERR_FAIL_COND_V_MSG(p_count < 0 || p_count > MAX_SPAWN, result, vformat("The count must be from 0 to %d.", MAX_SPAWN));
	LocalVector<MoteId> motes;
	if (!spawn(*p_world.ptr(), uint32_t(p_count), motes)) {
		return result;
	}
	result.resize(motes.size());
	for (uint32_t i = 0; i < motes.size(); i++) {
		result.set(i, int64_t(motes[i].get_bits()));
	}
	return result;
}
