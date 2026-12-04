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
	void resolve(const Entity *p_from, const EntityPath &p_path) {
		set(p_path.is_empty() ? nullptr : Object::cast_to<T>(p_from->get_entity_or_null(p_path)));
	}

	void set(const T *p_target) { id = p_target == nullptr ? ObjectID() : p_target->get_instance_id(); }

	[[nodiscard]] T *get() const { return ObjectRegistry::get_instance<T>(id); }
};
