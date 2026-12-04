/**************************************************************************/
/*  entity_spatial_ruler_layout.h                                         */

#pragma once

#include "core/math/vector3.h"

// Where the ruler of the 3D viewport draws its elbow and where the labels of the length per axis sit.
// Nothing here reads the scene.
namespace EntityRulerLayout {

enum class Axis {
	X,
	Y,
	Z,
};

// Lengths under this many units count as zero. A ruler dragged along one axis then reads as straight.
constexpr real_t COMPONENT_THRESHOLD = 0.001;

// The length of the ruler along each axis, cleaned of tiny values.
Vector3 get_component_delta(const Vector3 &in_start, const Vector3 &in_end);
int count_active_axes(const Vector3 &in_delta);

// The two legs of the right angle path from the start to the end, and the axis that each leg follows.
struct Elbow {
	Vector3 corner;
	Axis first = Axis::X;
	Axis second = Axis::X;
};
Elbow get_elbow(const Vector3 &in_delta, const Vector3 &in_start, const Vector3 &in_end);

struct LabelSlot {
	bool visible = false;
	Axis axis = Axis::X;
	Vector3 anchor;
};

// The viewport has three label controls. A slot says what its control shows, or that it hides.
struct LabelPlan {
	LabelSlot slots[3];
};
LabelPlan get_label_plan(const Vector3 &in_delta, const Vector3 &in_start, const Vector3 &in_end);

} //namespace EntityRulerLayout
