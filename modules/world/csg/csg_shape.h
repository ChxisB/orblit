/**************************************************************************/
/*  csg_shape.h                                                           */

#pragma once

#include "csg.h"

#include "scene/spatial/path_spatial.h"
#include "scene/spatial/visual_instance_spatial.h"

#ifndef PHYSICS_SPATIAL_DISABLED
#include "scene/resources/spatial/concave_polygon_shape_spatial.h"
#endif // PHYSICS_SPATIAL_DISABLED

class Mesh;
class NavigationMesh;
class NavigationMeshSourceGeometryData3D;

class CSGShape3D : public GeometryInstance3D {
	ORBLIT_CLASS(CSGShape3D, GeometryInstance3D);

public:
	enum Operation {
		OPERATION_UNION,
		OPERATION_INTERSECTION,
		OPERATION_SUBTRACTION,

	};

private:
	Operation operation = OPERATION_UNION;
	CSGShape3D *parent_shape = nullptr;

	CSGBrush *brush = nullptr;

	AABB node_aabb;

	bool dirty = false;
	bool last_visible = false;
	float snap = 0.001;

	bool autosmooth = false;
	float smoothing_angle = 50.0;

#ifndef PHYSICS_SPATIAL_DISABLED
	bool use_collision = false;
	uint32_t collision_layer = 1;
	uint32_t collision_mask = 1;
	real_t collision_priority = 1.0;
	Ref<ConcavePolygonShape3D> root_collision_shape;
	RID root_collision_body;
	RID root_collision_debug_instance;
	Transform3D debug_shape_old_transform;
#endif // PHYSICS_SPATIAL_DISABLED

	bool calculate_tangents = true;

	Ref<ArrayMesh> root_mesh;

	struct ShapeUpdateSurface {
		Vector<Vector3> vertices;
		Vector<Vector3> normals;
		Vector<Vector2> uvs;
		Vector<float> tans;
		Ref<Material> material;
		int last_added = 0;

		Vector3 *verticesw = nullptr;
		Vector3 *normalsw = nullptr;
		Vector2 *uvsw = nullptr;
		float *tansw = nullptr;
	};

#ifndef PHYSICS_SPATIAL_DISABLED
	void _update_collision_faces();
	bool _is_debug_collision_shape_visible();
	void _update_debug_collision_shape();
	void _clear_debug_collision_shape();
	void _on_transform_changed();
	Vector<Vector3> _get_brush_collision_faces();
#endif // PHYSICS_SPATIAL_DISABLED

	void _build_surfaces_smoothed(CSGBrush *in_brush, Vector<ShapeUpdateSurface> &out_surfaces, Vector<int> &out_face_count);
	void _build_surfaces_default(CSGBrush *in_brush, Vector<ShapeUpdateSurface> &out_surfaces, Vector<int> &out_face_count);
	void _physics_debug_changed();

protected:
	void _notification(int in_what);
	virtual CSGBrush *_build_brush() = 0;
	void _make_dirty(bool in_parent_removing = false);
	PackedStringArray get_configuration_warnings() const override;

	static void register_members();

	friend class CSGCombiner3D;
	CSGBrush *_get_brush();

	void _validate_property(PropertyInfo &in_property) const;

public:
	Array get_meshes() const;
	void update_shape();

	void set_operation(Operation in_operation);
	Operation get_operation() const;

	virtual Vector<Vector3> get_brush_faces();

	virtual AABB get_aabb() const override;

#ifndef PHYSICS_SPATIAL_DISABLED
	void set_use_collision(bool in_enable);
	bool is_using_collision() const;

	void set_collision_layer(uint32_t in_layer);
	uint32_t get_collision_layer() const;

	void set_collision_mask(uint32_t in_mask_arg);
	uint32_t get_collision_mask() const;

	void set_collision_layer_value(int in_layer_number, bool in_value);
	bool get_collision_layer_value(int in_layer_number) const;

	void set_collision_mask_value(int in_layer_number, bool in_value);
	bool get_collision_mask_value(int in_layer_number) const;

	RID _get_root_collision_instance() const;

	void set_collision_priority(real_t in_priority);
	real_t get_collision_priority() const;
#endif // PHYSICS_SPATIAL_DISABLED

	void set_autosmooth(bool in_smooth);
	bool is_autosmooth() const;

	void set_smoothing_angle(const float in_angle);
	float get_smoothing_angle() const;

	void set_calculate_tangents(bool in_calculate_tangents);
	bool is_calculating_tangents() const;

	bool is_root_shape() const;

	Ref<ArrayMesh> bake_static_mesh();
#ifndef PHYSICS_SPATIAL_DISABLED
	Ref<ConcavePolygonShape3D> bake_collision_shape();
#endif // PHYSICS_SPATIAL_DISABLED

	virtual Ref<TriangleMesh> generate_triangle_mesh() const override;

#ifndef NAVIGATION_SPATIAL_DISABLED
private:
	static Callable _navmesh_source_geometry_parsing_callback;
	static RID _navmesh_source_geometry_parser;

public:
	static void navmesh_parse_init();
	static void navmesh_parse_source_geometry(const Ref<NavigationMesh> &in_navigation_mesh, Ref<NavigationMeshSourceGeometryData3D> in_source_geometry_data, Entity *in_node_arg);
#endif // NAVIGATION_SPATIAL_DISABLED

	CSGShape3D();
	~CSGShape3D();
};

DECLARE_VARIANT_ENUM(CSGShape3D::Operation)

class CSGCombiner3D : public CSGShape3D {
	ORBLIT_CLASS(CSGCombiner3D, CSGShape3D);

private:
	virtual CSGBrush *_build_brush() override;

public:
	CSGCombiner3D();
};

class CSGPrimitive3D : public CSGShape3D {
	ORBLIT_CLASS(CSGPrimitive3D, CSGShape3D);

protected:
	bool flip_faces;
	CSGBrush *_create_brush_from_arrays(const Vector<Vector3> &in_vertices, const Vector<Vector2> &in_uv, const Vector<bool> &in_smooth, const Vector<Ref<Material>> &in_materials);
	static void register_members();

public:
	void set_flip_faces(bool in_invert);
	bool get_flip_faces();

	CSGPrimitive3D();
};

class CSGMesh3D : public CSGPrimitive3D {
	ORBLIT_CLASS(CSGMesh3D, CSGPrimitive3D);

	virtual CSGBrush *_build_brush() override;

	Ref<Mesh> mesh;
	Ref<Material> material;

	void _mesh_changed();

protected:
	static void register_members();

public:
	void set_mesh(const Ref<Mesh> &in_mesh);
	Ref<Mesh> get_mesh();

	void set_material(const Ref<Material> &in_material);
	Ref<Material> get_material() const;
};

class CSGSphere3D : public CSGPrimitive3D {
	ORBLIT_CLASS(CSGSphere3D, CSGPrimitive3D);
	virtual CSGBrush *_build_brush() override;

	Ref<Material> material;
	bool smooth_faces;
	float radius;
	int radial_segments;
	int rings;

protected:
	static void register_members();

public:
	void set_radius(const float in_radius);
	float get_radius() const;

	void set_radial_segments(const int in_radial_segments);
	int get_radial_segments() const;

	void set_rings(const int in_rings);
	int get_rings() const;

	void set_material(const Ref<Material> &in_material);
	Ref<Material> get_material() const;

	void set_smooth_faces(bool in_smooth_faces);
	bool get_smooth_faces() const;

	CSGSphere3D();
};

class CSGBox3D : public CSGPrimitive3D {
	ORBLIT_CLASS(CSGBox3D, CSGPrimitive3D);
	virtual CSGBrush *_build_brush() override;

	Ref<Material> material;
	Vector3 size = Vector3(1, 1, 1);

protected:
	static void register_members();

public:
	void set_size(const Vector3 &in_size_arg);
	Vector3 get_size() const;

	void set_material(const Ref<Material> &in_material);
	Ref<Material> get_material() const;

	CSGBox3D() {}
};

class CSGCylinder3D : public CSGPrimitive3D {
	ORBLIT_CLASS(CSGCylinder3D, CSGPrimitive3D);
	virtual CSGBrush *_build_brush() override;

	Ref<Material> material;
	float radius;
	float height;
	int sides;
	bool cone;
	bool smooth_faces;

protected:
	static void register_members();

public:
	void set_radius(const float in_radius);
	float get_radius() const;

	void set_height(const float in_height_arg);
	float get_height() const;

	void set_sides(const int in_sides);
	int get_sides() const;

	void set_cone(const bool in_cone);
	bool is_cone() const;

	void set_smooth_faces(bool in_smooth_faces);
	bool get_smooth_faces() const;

	void set_material(const Ref<Material> &in_material);
	Ref<Material> get_material() const;

	CSGCylinder3D();
};

class CSGTorus3D : public CSGPrimitive3D {
	ORBLIT_CLASS(CSGTorus3D, CSGPrimitive3D);
	virtual CSGBrush *_build_brush() override;

	Ref<Material> material;
	float inner_radius;
	float outer_radius;
	int sides;
	int ring_sides;
	bool smooth_faces;

protected:
	static void register_members();

public:
	void set_inner_radius(const float in_inner_radius);
	float get_inner_radius() const;

	void set_outer_radius(const float in_outer_radius);
	float get_outer_radius() const;

	void set_sides(const int in_sides);
	int get_sides() const;

	void set_ring_sides(const int in_ring_sides);
	int get_ring_sides() const;

	void set_smooth_faces(bool in_smooth_faces);
	bool get_smooth_faces() const;

	void set_material(const Ref<Material> &in_material);
	Ref<Material> get_material() const;

	CSGTorus3D();
};

class CSGPolygon3D : public CSGPrimitive3D {
	ORBLIT_CLASS(CSGPolygon3D, CSGPrimitive3D);

public:
	enum Mode {
		MODE_DEPTH,
		MODE_SPIN,
		MODE_PATH
	};

	enum PathIntervalType {
		PATH_INTERVAL_DISTANCE,
		PATH_INTERVAL_SUBDIVIDE
	};

	enum PathRotation {
		PATH_ROTATION_POLYGON,
		PATH_ROTATION_PATH,
		PATH_ROTATION_PATH_FOLLOW,
	};

private:
	virtual CSGBrush *_build_brush() override;

	Vector<Vector2> polygon;
	Ref<Material> material;

	Mode mode;

	float depth;

	float spin_degrees;
	int spin_sides;

	EntityPath path_node;
	PathIntervalType path_interval_type;
	float path_interval;
	float path_simplify_angle;
	PathRotation path_rotation;
	bool path_rotation_accurate;
	bool path_local;

	Path3D *path = nullptr;

	bool smooth_faces;
	bool path_continuous_u;
	real_t path_u_distance;
	bool path_joined;

	bool _is_editable_3d_polygon() const;
	bool _has_editable_3d_polygon_no_depth() const;

	void _path_changed();
	void _path_exited();

protected:
	static void register_members();
	void _validate_property(PropertyInfo &in_property) const;
	void _notification(int in_what);

public:
	void set_polygon(const Vector<Vector2> &in_polygon);
	Vector<Vector2> get_polygon() const;

	void set_mode(Mode in_mode);
	Mode get_mode() const;

	void set_depth(float in_depth);
	float get_depth() const;

	void set_spin_degrees(float in_spin_degrees);
	float get_spin_degrees() const;

	void set_spin_sides(int in_spin_sides);
	int get_spin_sides() const;

	void set_path_node(const EntityPath &in_path);
	EntityPath get_path_node() const;

	void set_path_interval_type(PathIntervalType in_interval_type);
	PathIntervalType get_path_interval_type() const;

	void set_path_interval(float in_interval);
	float get_path_interval() const;

	void set_path_simplify_angle(float in_angle);
	float get_path_simplify_angle() const;

	void set_path_rotation(PathRotation in_rotation);
	PathRotation get_path_rotation() const;

	void set_path_rotation_accurate(bool in_enable);
	bool get_path_rotation_accurate() const;

	void set_path_local(bool in_enable);
	bool is_path_local() const;

	void set_path_continuous_u(bool in_enable);
	bool is_path_continuous_u() const;

	void set_path_u_distance(real_t in_path_u_distance);
	real_t get_path_u_distance() const;

	void set_path_joined(bool in_enable);
	bool is_path_joined() const;

	void set_smooth_faces(bool in_smooth_faces);
	bool get_smooth_faces() const;

	void set_material(const Ref<Material> &in_material);
	Ref<Material> get_material() const;

	CSGPolygon3D();
};

DECLARE_VARIANT_ENUM(CSGPolygon3D::Mode)
DECLARE_VARIANT_ENUM(CSGPolygon3D::PathRotation)
DECLARE_VARIANT_ENUM(CSGPolygon3D::PathIntervalType)
