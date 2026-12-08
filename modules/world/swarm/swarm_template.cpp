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

bool is_name(const Variant &in_value) {
	return in_value.get_type() == Variant::STRING || in_value.get_type() == Variant::STRING_NAME;
}

// The defaults of the component with the template's fields written over them.
bool encode_component(const SwarmComponent &in_info, const Dictionary &in_fields, LocalVector<uint8_t> &out_bytes_arg) {
	out_bytes_arg = LocalVector<uint8_t>(in_info.defaults.span());
	const Array names = in_fields.keys();
	for (int i = 0; i < names.size(); i++) {
		RETURN_VALUE_IF_MSG(!is_name(names[i]), false, vformat("A field of \"%s\" is named with something that is not text.", in_info.name));
		const SwarmField *field = in_info.find_field(names[i]);
		RETURN_VALUE_IF_NULL_MSG(field, false, vformat("The component \"%s\" has no field \"%s\".", in_info.name, names[i]));
		if (!SwarmBulk::write_field(field->type, in_fields[names[i]], out_bytes_arg.ptr() + field->offset)) {
			return false;
		}
	}
	return true;
}

bool encode_template(const SwarmWorld &in_world, const Dictionary &in_components, Encoded &out_encoded) {
	const Array names = in_components.keys();
	for (int i = 0; i < names.size(); i++) {
		RETURN_VALUE_IF_MSG(!is_name(names[i]), false, "A component of a template is named with something that is not text.");
		const ComponentId id = in_world.find_component(names[i]);
		RETURN_VALUE_IF_MSG(id == INVALID_COMPONENT, false, vformat("The component \"%s\" does not exist.", names[i]));
		const Variant &fields = in_components[names[i]];
		RETURN_VALUE_IF_MSG(fields.get_type() != Variant::DICTIONARY, false, vformat("The values of \"%s\" need a Dictionary of field names and values.", names[i]));
		LocalVector<uint8_t> bytes;
		if (!encode_component(in_world.get_component_info(id), fields, bytes)) {
			return false;
		}
		out_encoded.ids.push_back(id);
		out_encoded.values.push_back(std::move(bytes));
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

void SwarmTemplate::set_components(const Dictionary &in_components) {
	components = in_components;
	emit_changed();
}

bool SwarmTemplate::spawn(SwarmWorld &in_world, uint32_t in_count, LocalVector<MoteId> &out_motes) const {
	RETURN_VALUE_IF_MSG(in_world.is_locked(), false, "Motes cannot be made while the world is locked. Spawn after the system has run.");
	RETURN_VALUE_IF_MSG(in_count > MAX_SPAWN, false, vformat("A template makes at most %d motes in one call.", MAX_SPAWN));
	Encoded encoded;
	if (!encode_template(in_world, components, encoded)) {
		return false;
	}
	const ComponentSet set(encoded.ids);
	out_motes.reserve(out_motes.size() + in_count);
	for (uint32_t i = 0; i < in_count; i++) {
		const MoteId mote = in_world.create_mote(set);
		out_motes.push_back(mote);
		for (uint32_t c = 0; c < encoded.ids.size(); c++) {
			const LocalVector<uint8_t> &bytes = encoded.values[c];
			if (!bytes.is_empty()) {
				(void)in_world.set_component_data(mote, encoded.ids[c], bytes.ptr(), bytes.size());
			}
		}
	}
	return true;
}

PackedInt64Array SwarmTemplate::script_spawn(const Ref<SwarmWorld> &in_world, int64_t in_count) const {
	PackedInt64Array result;
	RETURN_VALUE_IF_MSG(in_world.is_null(), result, "A template needs a world to spawn in.");
	RETURN_VALUE_IF_MSG(in_count < 0 || in_count > MAX_SPAWN, result, vformat("The count must be from 0 to %d.", MAX_SPAWN));
	LocalVector<MoteId> motes;
	if (!spawn(*in_world.ptr(), uint32_t(in_count), motes)) {
		return result;
	}
	result.resize(motes.size());
	for (uint32_t i = 0; i < motes.size(); i++) {
		result.set(i, int64_t(motes[i].get_bits()));
	}
	return result;
}
