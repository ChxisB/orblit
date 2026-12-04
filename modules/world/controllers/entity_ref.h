/**************************************************************************/
/*  entity_ref.h                                                          */

#pragma once

#include "core/object/object.h"
#include "core/string/entity_path.h"
#include "scene/stage/entity.h"

// Holds an object id, so a freed target reads as null and never dangles.
template <class T>
class EntityRef {
	ObjectID id;

public:
	void resolve(const Entity *in_from, const EntityPath &in_path) {
		set(in_path.is_empty() ? nullptr : Object::cast_to<T>(in_from->get_entity_or_null(in_path)));
	}

	void set(const T *in_target) { id = in_target == nullptr ? ObjectID() : in_target->get_instance_id(); }

	[[nodiscard]] T *get() const { return ObjectRegistry::get_instance<T>(id); }
};
