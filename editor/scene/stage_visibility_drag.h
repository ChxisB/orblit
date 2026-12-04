/**************************************************************************/
/*  stage_visibility_drag.h                                               */

#pragma once

#include "core/containers/local_vector.h"
#include "core/math/vector2.h"
#include "core/object/object_id.h"

class Entity;

// A drag down the eye buttons of the scene tree. Every entity it crosses takes the visibility that
// the first one was about to get, and the whole drag undoes in one step.
class StageVisibilityDrag final {
public:
	void arm(Entity *in_node_arg, const Vector2 &in_pos_arg);
	// Gives the entity the dragged visibility, unless it has it already.
	void paint(Entity *in_node_arg);
	// The first entity is only painted once the pointer moves, so a plain click still toggles it.
	void paint_origin();
	// Records what the drag changed.
	void commit() const;
	void reset();

	[[nodiscard]] bool is_armed() const { return origin.is_valid(); }
	[[nodiscard]] bool has_painted() const { return !painted.is_empty(); }
	[[nodiscard]] bool is_past(const Vector2 &in_pos_arg, int in_threshold) const { return start.distance_to(in_pos_arg) > in_threshold; }

private:
	bool value = false;
	Vector2 start;
	ObjectID origin;
	LocalVector<ObjectID> painted;
};
