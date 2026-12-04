/**************************************************************************/
/*  entity_spatial_gizmo_picking.h                                        */

#pragma once

#include "core/containers/vector.h"
#include "core/math/transform_spatial.h"

// Which handle of the transform gizmo a pointer ray touches. The tests only look at geometry, so they need
// neither the camera nor the scene. The viewport ranks the arrow and plane hits by their size on screen.
namespace EntityGizmoPicking {

struct PickRay {
	Vector3 origin;
	Vector3 direction;
};

// Where the gizmo sits. `scale` is the world size of one gizmo unit.
struct GizmoFrame {
	Transform3D transform;
	real_t scale = 1;
};

// A handle that the ray touches. `center` and `radius` describe the handle as a sphere, the `hit` is where the ray meets it.
struct GrabCandidate {
	int axis = -1;
	bool is_plane = false;
	Vector3 center;
	real_t radius = 0;
	Vector3 hit;
};

// How the arrow handles are laid out: how far from the origin they start, and how long they are.
struct ArrowLayout {
	real_t offset = 0;
	real_t size = 0;
};

// The three arrow handles that the ray touches, in axis order. A handle gets a margin of half its size around it.
void collect_arrow_candidates(const GizmoFrame &in_frame, const PickRay &in_ray, const ArrowLayout &in_layout, Vector<GrabCandidate> &out_candidates);

// The plane handles that the ray touches, in axis order. Seen in perspective, a plane flips to the side of the
// gizmo that faces the camera.
void collect_plane_candidates(const GizmoFrame &in_frame, const PickRay &in_ray, const Vector3 &in_camera_position, bool in_orthogonal, Vector<GrabCandidate> &out_candidates);

struct RotationPick {
	enum class Kind {
		NONE,
		AXIS,
		VIEW_RING,
		TRACKBALL,
	};
	Kind kind = Kind::NONE;
	int axis = -1;
};

struct RotationOptions {
	Vector3 camera_normal;
	real_t view_ring_scale = 1;
	bool trackball_enabled = false;
};

// An axis ring wins over the view ring, and the view ring wins over the trackball in the middle.
RotationPick pick_rotation_handle(const GizmoFrame &in_frame, const PickRay &in_ray, const RotationOptions &in_options);

} //namespace EntityGizmoPicking
