/**************************************************************************/
/*  immediate_mesh.h                                                      */

#pragma once

#include "core/containers/local_vector.h"
#include "scene/resources/mesh.h"

class ImmediateMesh : public Mesh {
	ORBLIT_CLASS(ImmediateMesh, Mesh)

	RID mesh;

	bool uses_colors = false;
	bool uses_normals = false;
	bool uses_tangents = false;
	bool uses_uvs = false;
	bool uses_uv2s = false;

	Color current_color;
	Vector3 current_normal;
	Plane current_tangent;
	Vector2 current_uv;
	Vector2 current_uv2;

	LocalVector<Color> colors;
	LocalVector<Vector3> normals;
	LocalVector<Plane> tangents;
	LocalVector<Vector2> uvs;
	LocalVector<Vector2> uv2s;
	LocalVector<Vector3> vertices;

	struct Surface {
		PrimitiveType primitive;
		Ref<Material> material;
		bool vertex_2d = false;
		int array_len = 0;
		uint64_t format = 0;
		AABB aabb;
	};

	LocalVector<Surface> surfaces;

	bool surface_active = false;
	Surface active_surface_data;

	Vector<uint8_t> surface_vertex_create_cache;
	Vector<uint8_t> surface_attribute_create_cache;

	const Vector3 SMALL_VEC3 = Vector3(CMP_EPSILON, CMP_EPSILON, CMP_EPSILON);

protected:
	static void register_members();

public:
	void surface_begin(PrimitiveType in_primitive, const Ref<Material> &in_material = Ref<Material>());
	void surface_set_color(const Color &in_color);
	void surface_set_normal(const Vector3 &in_normal);
	void surface_set_tangent(const Plane &in_tangent_arg);
	void surface_set_uv(const Vector2 &in_uv);
	void surface_set_uv2(const Vector2 &in_uv2);
	void surface_add_vertex(const Vector3 &in_vertex);
	void surface_add_vertex_2d(const Vector2 &in_vertex);
	void surface_end();

	void clear_surfaces();

	virtual int get_surface_count() const override;
	virtual int surface_get_array_len(int in_idx_arg) const override;
	virtual int surface_get_array_index_len(int in_idx_arg) const override;
	virtual Array surface_get_arrays(int in_surface) const override;
	virtual TypedArray<Array> surface_get_blend_shape_arrays(int in_surface) const override;
	virtual Dictionary surface_get_lods(int in_surface) const override;
	virtual BitField<ArrayFormat> surface_get_format(int in_idx_arg) const override;
	virtual PrimitiveType surface_get_primitive_type(int in_idx_arg) const override;
	virtual void surface_set_material(int in_idx_arg, const Ref<Material> &in_material) override;
	virtual Ref<Material> surface_get_material(int in_idx_arg) const override;
	virtual int get_blend_shape_count() const override;
	virtual StringName get_blend_shape_name(int in_index) const override;
	virtual void set_blend_shape_name(int in_index, const StringName &in_name_arg) override;

	virtual AABB get_aabb() const override;

	virtual RID get_rid() const override;

	ImmediateMesh();
	~ImmediateMesh();
};
