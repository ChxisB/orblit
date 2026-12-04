/**************************************************************************/
/*  navigation_mesh_source_geometry_data_spatial.h                             */

#pragma once

#include "core/os/rw_lock.h"
#include "scene/resources/mesh.h"

class NavigationMeshSourceGeometryData3D : public Resource {
	ORBLIT_CLASS(NavigationMeshSourceGeometryData3D, Resource);
	RWLock geometry_rwlock;

	Vector<float> vertices;
	Vector<int> indices;

	AABB bounds;
	bool bounds_dirty = true;

public:
	struct ProjectedObstruction;

private:
	Vector<ProjectedObstruction> _projected_obstructions;

protected:
	bool _set(const StringName &in_name_arg, const Variant &in_value);
	bool _get(const StringName &in_name_arg, Variant &out_ret) const;
	static void register_members();

private:
	void _add_vertex(const Vector3 &in_vec3);
	void _add_mesh(const Ref<Mesh> &in_mesh, const Transform3D &in_xform);
	void _add_mesh_array(const Array &in_array, const Transform3D &in_xform);
	void _add_faces(const PackedVector3Array &in_faces, const Transform3D &in_xform);

public:
	struct ProjectedObstruction {
		static inline uint32_t VERSION = 1; // Increase when format changes so we can detect outdated formats and provide compatibility.

		Vector<float> vertices;
		float elevation = 0.0;
		float height = 0.0;
		bool carve = false;
	};

	// kept root node transform here on the geometry data
	// if we add this transform to all exposed functions we need to break comp on all functions later
	// when navmesh changes from global transform to relative to navregion
	// but if it stays here we can just remove it and change the internal functions only
	Transform3D root_node_transform;

	void set_vertices(const Vector<float> &in_vertices);
	const Vector<float> &get_vertices() const;

	void set_indices(const Vector<int> &in_indices_arg);
	const Vector<int> &get_indices() const;

	void append_arrays(const Vector<float> &in_vertices, const Vector<int> &in_indices_arg);

	bool has_data();
	void clear();
	void clear_projected_obstructions();

	void add_mesh(const Ref<Mesh> &in_mesh, const Transform3D &in_xform);
	void add_mesh_array(const Array &in_mesh_array, const Transform3D &in_xform);
	void add_faces(const PackedVector3Array &in_faces, const Transform3D &in_xform);

	void merge(const Ref<NavigationMeshSourceGeometryData3D> &in_other_geometry);

	void add_projected_obstruction(const Vector<Vector3> &in_vertices, float in_elevation, float in_height_arg, bool in_carve);
	Vector<ProjectedObstruction> _get_projected_obstructions() const;

	void set_projected_obstructions(const Array &in_array);
	Array get_projected_obstructions() const;

	void set_data(const Vector<float> &in_vertices, const Vector<int> &in_indices_arg, Vector<ProjectedObstruction> &in_projected_obstructions);
	void get_data(Vector<float> &out_vertices, Vector<int> &out_indices, Vector<ProjectedObstruction> &out_projected_obstructions);

	AABB get_bounds();

	~NavigationMeshSourceGeometryData3D() { clear(); }
};
