/**************************************************************************/
/*  soft_body_spatial.h                                                        */

#pragma once

#include "area_spatial.h"
#include "collision_object_spatial.h"

#include "core/containers/hash_set.h"
#include "core/containers/local_vector.h"
#include "core/containers/vset.h"
#include "core/math/aabb.h"
#include "core/math/dynamic_bvh.h"
#include "core/math/vector3.h"

class OrblitConstraint3D;
class PhysicsSystem3DRenderingSystemHandler;

class OrblitSoftBody3D : public OrblitCollisionObject3D {
	RID soft_mesh;

	struct Node {
		Vector3 s; // Source position
		Vector3 x; // Position
		Vector3 q; // Previous step position/Test position
		Vector3 f; // Force accumulator
		Vector3 v; // Velocity
		Vector3 bv; // Biased Velocity
		Vector3 n; // Normal
		real_t area = 0.0; // Area
		real_t im = 0.0; // 1/mass
		uint32_t index = 0;
	};

	struct Link {
		Node *n[2] = { nullptr, nullptr }; // Node pointers
		real_t rl = 0.0; // Rest length
		real_t c0 = 0.0; // (ima+imb)*kLST
		real_t c1 = 0.0; // rl^2
	};

	struct Face {
		Vector3 centroid;
		Node *n[3] = { nullptr, nullptr, nullptr }; // Node pointers
		Vector3 normal; // Normal
		real_t ra = 0.0; // Rest area
		DynamicBVH::ID leaf; // Leaf data
		uint32_t index = 0;
	};

	// A surface a node must stay above. The pair of a static or kinematic body and this soft body makes one for
	// each contact, and the substeps push the node out of it.
	// shortcut: the plane is fixed for the step and a kinematic body moves on after it is made, so a fast platform is
	// one step ahead of its planes, move the plane with the body when that shows.
	struct NodePlane {
		uint32_t node = 0;
		Vector3 normal;
		real_t offset = 0.0; // The node's position along the normal must not drop below this.
		real_t friction = 0.0;
	};

	LocalVector<Node> nodes;
	LocalVector<Link> links;
	LocalVector<Face> faces;
	LocalVector<NodePlane> planes;

	DynamicBVH face_tree;

	LocalVector<uint32_t> map_visual_to_physics;

	AABB bounds;
	// The node bounds the broadphase box was last built from. A node outside it needs a new box, however
	// slowly it got there, so a slow fall cannot leave the box behind.
	AABB shape_bounds;
	real_t step_delta = 0.0; // The last step, which sets how far a node reaches.

	// Every node collides as a sphere of this radius, so a node rests this far from a surface.
	const real_t point_radius;

	real_t total_mass = 1.0;
	real_t inv_total_mass = 1.0;

	int iteration_count = 5;
	real_t linear_stiffness = 0.5; // [0,1]
	real_t shrinking_factor = 0.0; // [-1,1]
	real_t pressure_coefficient = 0.0; // [-inf,+inf]
	real_t damping_coefficient = 0.01; // [0,1]
	real_t drag_coefficient = 0.0; // [0,1]
	LocalVector<int> pinned_vertices;

	SelfList<OrblitSoftBody3D> active_list;

	HashSet<OrblitConstraint3D *> constraints;

	Vector<AreaCMP> areas;

	VSet<RID> exceptions;

	uint64_t island_step = 0;
	uint32_t island_node = 0;

	_FORCE_INLINE_ Vector3 _compute_area_windforce(const OrblitArea3D *in_area, const Face *in_face);

public:
	OrblitSoftBody3D();

	const AABB &get_bounds() const { return bounds; }

	void set_state(PS3DE::BodyState in_state_arg, const Variant &in_variant);
	Variant get_state(PS3DE::BodyState in_state_arg) const;

	_FORCE_INLINE_ void add_constraint(OrblitConstraint3D *in_constraint) { constraints.insert(in_constraint); }
	_FORCE_INLINE_ void remove_constraint(OrblitConstraint3D *in_constraint) { constraints.erase(in_constraint); }
	_FORCE_INLINE_ const HashSet<OrblitConstraint3D *> &get_constraints() const { return constraints; }
	_FORCE_INLINE_ void clear_constraints() { constraints.clear(); }

	_FORCE_INLINE_ void add_exception(const RID &in_exception) { exceptions.insert(in_exception); }
	_FORCE_INLINE_ void remove_exception(const RID &in_exception) { exceptions.erase(in_exception); }
	_FORCE_INLINE_ bool has_exception(const RID &in_exception) const { return exceptions.has(in_exception); }
	_FORCE_INLINE_ const VSet<RID> &get_exceptions() const { return exceptions; }

	_FORCE_INLINE_ uint64_t get_island_step() const { return island_step; }
	_FORCE_INLINE_ void set_island_step(uint64_t in_step_arg) { island_step = in_step_arg; }
	_FORCE_INLINE_ uint32_t get_island_node() const { return island_node; }
	_FORCE_INLINE_ void set_island_node(uint32_t in_node_arg) { island_node = in_node_arg; }

	_FORCE_INLINE_ void add_area(OrblitArea3D *in_area) {
		int index = areas.find(AreaCMP(in_area));
		if (index > -1) {
			areas.write[index].refCount += 1;
		} else {
			areas.ordered_insert(AreaCMP(in_area));
		}
	}

	_FORCE_INLINE_ void remove_area(OrblitArea3D *in_area) {
		int index = areas.find(AreaCMP(in_area));
		if (index > -1) {
			areas.write[index].refCount -= 1;
			if (areas[index].refCount < 1) {
				areas.remove_at(index);
			}
		}
	}

	virtual void set_space(OrblitSpace3D *in_space) override;

	void set_mesh(RID in_mesh);
	// Builds the body from triangles with no render mesh. Tests and tools use it.
	void set_trimesh(const Vector<int> &in_indices_arg, const Vector<Vector3> &in_vertices);

	void update_rendering_system(PhysicsSystem3DRenderingSystemHandler *in_rendering_system_handler);

	Vector3 get_vertex_position(int in_index) const;
	void set_vertex_position(int in_index, const Vector3 &in_position);

	void pin_vertex(int in_index);
	void unpin_vertex(int in_index);
	void unpin_all_vertices();
	bool is_vertex_pinned(int in_index) const;

	uint32_t get_node_count() const;
	real_t get_node_inv_mass(uint32_t in_node_index) const;
	Vector3 get_node_position(uint32_t in_node_index) const;
	Vector3 get_node_velocity(uint32_t in_node_index) const;
	Vector3 get_node_biased_velocity(uint32_t in_node_index) const;
	void apply_node_impulse(uint32_t in_node_index, const Vector3 &in_impulse);
	void apply_node_force(uint32_t in_node_index, const Vector3 &in_force);
	void apply_central_impulse(const Vector3 &in_impulse);
	void apply_central_force(const Vector3 &in_force);
	void apply_node_bias_impulse(uint32_t in_node_index, const Vector3 &in_impulse);

	uint32_t get_face_count() const;
	void get_face_points(uint32_t in_face_index, Vector3 &out_point_1, Vector3 &out_point_2, Vector3 &out_point_3) const;
	Vector3 get_face_normal(uint32_t in_face_index) const;

	void set_iteration_count(int in_val);
	_FORCE_INLINE_ real_t get_iteration_count() const { return iteration_count; }

	void set_total_mass(real_t in_val);
	_FORCE_INLINE_ real_t get_total_mass() const { return total_mass; }
	_FORCE_INLINE_ real_t get_total_inv_mass() const { return inv_total_mass; }

	_FORCE_INLINE_ real_t get_point_radius() const { return point_radius; }

	void set_linear_stiffness(real_t in_val);
	_FORCE_INLINE_ real_t get_linear_stiffness() const { return linear_stiffness; }

	void set_shrinking_factor(real_t in_val);
	_FORCE_INLINE_ real_t get_shrinking_factor() const { return shrinking_factor; }

	void set_pressure_coefficient(real_t in_val);
	_FORCE_INLINE_ real_t get_pressure_coefficient() const { return pressure_coefficient; }

	void set_damping_coefficient(real_t in_val);
	_FORCE_INLINE_ real_t get_damping_coefficient() const { return damping_coefficient; }

	void set_drag_coefficient(real_t in_val);
	_FORCE_INLINE_ real_t get_drag_coefficient() const { return drag_coefficient; }

	void add_node_plane(uint32_t in_node_arg, const Vector3 &in_normal, real_t in_offset_arg, real_t in_friction);

	void predict_motion(real_t in_delta_arg);
	void solve_constraints(real_t in_delta_arg);

	_FORCE_INLINE_ uint32_t get_face_index(void *in_face) const { return static_cast<Face *>(in_face)->index; }

	// Return true to stop the query.
	// in_index is the node index for AABB query, face index for Ray query.
	typedef bool (*QueryResultCallback)(uint32_t in_index, void *in_userdata);

	void query_aabb(const AABB &in_aabb_arg, QueryResultCallback in_result_callback, void *in_userdata);
	void query_ray(const Vector3 &in_from, const Vector3 &in_to, QueryResultCallback in_result_callback, void *in_userdata);

protected:
	virtual void _shapes_changed() override;

private:
	void update_normals_and_centroids();
	void update_bounds();
	void update_constants();
	void update_area();
	void reset_link_rest_lengths();
	void update_link_constants();

	void apply_nodes_transform(const Transform3D &in_transform);

	void add_velocity(const Vector3 &in_velocity);

	void apply_forces(const LocalVector<OrblitArea3D *> &in_wind_areas);

	bool create_from_trimesh(const Vector<int> &in_indices_arg, const Vector<Vector3> &in_vertices);
	void generate_bending_constraints();
	void reoptimize_link_order();
	void append_link(uint32_t in_node1, uint32_t in_node2);
	void append_face(uint32_t in_node1, uint32_t in_node2, uint32_t in_node3);

	void solve_links();
	void project_planes();

	void initialize_face_tree();

	void initialize_shape(bool in_force_move = true);
	void deinitialize_shape();

	void destroy();
};

class OrblitSoftBodyShape3D : public OrblitShape3D {
	OrblitSoftBody3D *soft_body = nullptr;

public:
	OrblitSoftBody3D *get_soft_body() const { return soft_body; }

	virtual PS3DE::ShapeType get_type() const override { return PS3DE::SHAPE_SOFT_BODY; }
	virtual void project_range(const Vector3 &in_normal, const Transform3D &in_transform, real_t &out_min, real_t &out_max_arg) const override { out_min = out_max_arg = 0.0; }
	virtual Vector3 get_support(const Vector3 &in_normal) const override { return Vector3(); }
	virtual void get_supports(const Vector3 &in_normal, int in_max, Vector3 *out_supports, int &out_amount, FeatureType &out_type_arg) const override { out_amount = 0; }

	virtual bool intersect_segment(const Vector3 &in_begin, const Vector3 &in_end_arg, Vector3 &out_result, Vector3 &out_normal, int &out_face_index, bool in_hit_back_faces) const override;
	virtual bool intersect_point(const Vector3 &in_point) const override;
	virtual Vector3 get_closest_point_to(const Vector3 &in_point) const override;
	virtual Vector3 get_moment_of_inertia(real_t in_mass) const override { return Vector3(); }

	virtual void set_data(const Variant &in_data_arg) override {}
	virtual Variant get_data() const override { return Variant(); }

	void update_bounds();

	OrblitSoftBodyShape3D(OrblitSoftBody3D *in_soft_body);
	~OrblitSoftBodyShape3D() {}
};
