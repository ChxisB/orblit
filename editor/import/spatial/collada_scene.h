/**************************************************************************/
/*  collada_scene.h                                                       */

#pragma once

#include "core/containers/hash_map.h"
#include "core/containers/vector.h"
#include "core/math/color.h"
#include "core/math/plane.h"
#include "core/math/transform_spatial.h"
#include "core/math/vector2.h"
#include "core/math/vector3.h"
#include "core/string/ustring.h"

class Collada;

// The node tree, the mesh corners and the animation tracks a file turns into.

struct ColladaVertex {
	struct Weight {
		int bone_idx = 0;
		float weight = 0;

		// Sorting puts the heaviest first.
		bool operator<(const Weight &in_other) const { return weight > in_other.weight; }
	};

	int idx = 0;
	Vector3 vertex;
	Vector3 normal;
	Vector3 uv;
	Vector3 uv2;
	Plane tangent;
	Color color;
	int uid = 0;
	Vector<Weight> weights;

	void fix_unit_scale(const Collada &in_state_arg);

	// Orders by every attribute, so that equal corners collapse into one.
	[[nodiscard]] bool operator<(const ColladaVertex &in_other) const;
};

struct ColladaNode {
	enum Type {
		TYPE_NODE,
		TYPE_JOINT,
		// Not part of the format. Added above the first joint of each chain.
		TYPE_SKELETON,
		TYPE_LIGHT,
		TYPE_CAMERA,
		TYPE_GEOMETRY
	};

	struct XForm {
		enum Op {
			OP_ROTATE,
			OP_SCALE,
			OP_TRANSLATE,
			OP_MATRIX,
			OP_VISIBILITY
		};

		String id;
		Op op = OP_ROTATE;
		Vector<float> data;
	};

	Type type = TYPE_NODE;
	String name;
	String id;
	String empty_draw_type;
	bool noname = false;
	bool ignore_anim = false;
	Vector<XForm> xform_list;
	Transform3D default_transform;
	Transform3D post_transform;
	Vector<ColladaNode *> children;
	ColladaNode *parent = nullptr;

	// The local transform the file's transform elements add up to.
	[[nodiscard]] Transform3D compute_transform(const Collada &in_state_arg) const;
	[[nodiscard]] Transform3D get_global_transform() const;

	ColladaNode() = default;
	// A node owns its children, so a copy would free them twice.
	ColladaNode(const ColladaNode &) = delete;
	ColladaNode &operator=(const ColladaNode &) = delete;
	virtual ~ColladaNode();
};

struct ColladaSkeletonNode final : public ColladaNode {
	ColladaSkeletonNode() { type = TYPE_SKELETON; }
};

struct ColladaJointNode final : public ColladaNode {
	ColladaSkeletonNode *owner = nullptr;
	String sid;

	ColladaJointNode() { type = TYPE_JOINT; }
};

struct ColladaGeometryNode final : public ColladaNode {
	struct Material {
		String target;
	};

	bool controller = false;
	String source;
	HashMap<String, Material> material_map;
	Vector<String> skeletons;

	ColladaGeometryNode() { type = TYPE_GEOMETRY; }
};

struct ColladaCameraNode final : public ColladaNode {
	String camera;

	ColladaCameraNode() { type = TYPE_CAMERA; }
};

struct ColladaLightNode final : public ColladaNode {
	String light;

	ColladaLightNode() { type = TYPE_LIGHT; }
};

struct ColladaVisualScene {
	String name;
	Vector<ColladaNode *> root_nodes;

	// Copies stay allowed, because a scene is reset by assigning an empty one.
	~ColladaVisualScene() {
		for (ColladaNode *root : root_nodes) {
			heap_delete(root);
		}
	}
};

struct ColladaAnimationClip {
	String name;
	float begin = 0;
	float end = 1;
	Vector<String> tracks;
};

struct ColladaAnimationTrack {
	enum InterpolationType {
		INTERP_LINEAR,
		INTERP_BEZIER
	};

	struct Key {
		float time = 0;
		Vector<float> data;
		Point2 in_tangent;
		Point2 out_tangent;
		InterpolationType interp_type = INTERP_LINEAR;
	};

	String id;
	String target;
	String param;
	String component;
	bool property = false;
	Vector<Key> keys;

	// Blends the two keys around a time. Bezier keys blend as linear ones do.
	[[nodiscard]] Vector<float> get_value_at_time(float in_time) const;
};
