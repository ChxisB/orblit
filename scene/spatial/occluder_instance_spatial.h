/**************************************************************************/
/*  occluder_instance_spatial.h                                                */

#pragma once

#include "scene/spatial/visual_instance_spatial.h"

class ArrayMesh;

class Occluder3D : public Resource {
	ORBLIT_CLASS(Occluder3D, Resource);
	RES_BASE_EXTENSION("occ");

	RID occluder;
	PackedVector3Array vertices;
	PackedInt32Array indices;
	AABB aabb;

	mutable Ref<ArrayMesh> debug_mesh;
	mutable Vector<Vector3> debug_lines;

protected:
	static void register_members();

	void _update();
	virtual void _update_arrays(PackedVector3Array &out_vertices, PackedInt32Array &out_indices) = 0;

	void _notification(int in_what);

public:
	PackedVector3Array get_vertices() const;
	PackedInt32Array get_indices() const;

	Vector<Vector3> get_debug_lines() const;
	Ref<ArrayMesh> get_debug_mesh() const;
	AABB get_aabb() const;

	virtual RID get_rid() const override;
	Occluder3D();
	virtual ~Occluder3D();
};

class ArrayOccluder3D : public Occluder3D {
	ORBLIT_CLASS(ArrayOccluder3D, Occluder3D);

	PackedVector3Array vertices;
	PackedInt32Array indices;

protected:
	virtual void _update_arrays(PackedVector3Array &out_vertices, PackedInt32Array &out_indices) override;
	static void register_members();

public:
	void set_arrays(PackedVector3Array in_vertices, PackedInt32Array in_indices_arg);
	void set_vertices(PackedVector3Array in_vertices);
	void set_indices(PackedInt32Array in_indices_arg);

	ArrayOccluder3D();
	~ArrayOccluder3D();
};

class QuadOccluder3D : public Occluder3D {
	ORBLIT_CLASS(QuadOccluder3D, Occluder3D);

private:
	Size2 size = Vector2(1.0f, 1.0f);

protected:
	virtual void _update_arrays(PackedVector3Array &out_vertices, PackedInt32Array &out_indices) override;
	static void register_members();

public:
	Size2 get_size() const;
	void set_size(const Size2 &in_size_arg);

	QuadOccluder3D();
	~QuadOccluder3D();
};

class BoxOccluder3D : public Occluder3D {
	ORBLIT_CLASS(BoxOccluder3D, Occluder3D);

private:
	Vector3 size = Vector3(1.0f, 1.0f, 1.0f);

protected:
	virtual void _update_arrays(PackedVector3Array &out_vertices, PackedInt32Array &out_indices) override;
	static void register_members();

public:
	Vector3 get_size() const;
	void set_size(const Vector3 &in_size_arg);

	BoxOccluder3D();
	~BoxOccluder3D();
};

class SphereOccluder3D : public Occluder3D {
	ORBLIT_CLASS(SphereOccluder3D, Occluder3D);

private:
	static constexpr int RINGS = 7;
	static constexpr int RADIAL_SEGMENTS = 7;
	float radius = 1.0f;

protected:
	virtual void _update_arrays(PackedVector3Array &out_vertices, PackedInt32Array &out_indices) override;
	static void register_members();

public:
	float get_radius() const;
	void set_radius(float in_radius);

	SphereOccluder3D();
	~SphereOccluder3D();
};

class PolygonOccluder3D : public Occluder3D {
	ORBLIT_CLASS(PolygonOccluder3D, Occluder3D);

private:
	Vector<Vector2> polygon;

	bool _has_editable_3d_polygon_no_depth() const;

protected:
	virtual void _update_arrays(PackedVector3Array &out_vertices, PackedInt32Array &out_indices) override;
	static void register_members();

public:
	void set_polygon(const Vector<Vector2> &in_polygon);
	Vector<Vector2> get_polygon() const;

	PolygonOccluder3D();
	~PolygonOccluder3D();
};

class OccluderInstance3D : public VisualInstance3D {
	ORBLIT_CLASS(OccluderInstance3D, VisualInstance3D);

private:
	Ref<Occluder3D> occluder;
	uint32_t bake_mask = 0xFFFFFFFF;
	float bake_simplification_dist = 0.1f;

	void _occluder_changed();

	static bool _bake_material_check(Ref<Material> in_material);
	static void _bake_surface(const Transform3D &in_transform, Array in_surface_arrays, Ref<Material> in_material, float in_simplification_dist, PackedVector3Array &out_vertices, PackedInt32Array &out_indices);
	void _bake_node(Entity *in_node_arg, PackedVector3Array &out_vertices, PackedInt32Array &out_indices);

	bool _is_editable_3d_polygon() const;
	Ref<Resource> _get_editable_3d_polygon_resource() const;

protected:
	static void register_members();

public:
	virtual PackedStringArray get_configuration_warnings() const override;

	enum BakeError {
		BAKE_ERROR_OK,
		BAKE_ERROR_NO_SAVE_PATH,
		BAKE_ERROR_NO_MESHES,
		BAKE_ERROR_CANT_SAVE,
	};

	void set_occluder(const Ref<Occluder3D> &in_occluder);
	Ref<Occluder3D> get_occluder() const;

	virtual AABB get_aabb() const override;

	void set_bake_mask(uint32_t in_mask_arg);
	uint32_t get_bake_mask() const;

	void set_bake_simplification_distance(float in_dist);
	float get_bake_simplification_distance() const;

	void set_bake_mask_value(int in_layer_number, bool in_enable);
	bool get_bake_mask_value(int in_layer_number) const;

	BakeError bake_scene(Entity *in_from_node, String in_occluder_path = "");
	static void bake_single_node(const Entity3D *in_node_arg, float in_simplification_distance, PackedVector3Array &out_vertices, PackedInt32Array &out_indices);

	OccluderInstance3D();
	~OccluderInstance3D();
};
