/**************************************************************************/
/*  mesh_storage.h                                                        */

#pragma once

#include "core/containers/rid_owner.h"
#include "systems/rendering/storage/mesh_storage.h"

namespace RendererDummy {

struct DummyMesh {
	Vector<RenderingSystemTypes::SurfaceData> surfaces;
	int blend_shape_count;
	RenderingSystemEnums::BlendShapeMode blend_shape_mode;
	PackedFloat32Array blend_shape_values;
	Dependency dependency;
};

class MeshStorage : public RendererMeshStorage {
private:
	static MeshStorage *singleton;

	mutable RID_Owner<DummyMesh, true> mesh_owner;

	struct DummyMultiMesh {
		PackedFloat32Array buffer;
	};

	mutable RID_Owner<DummyMultiMesh, true> multimesh_owner;

public:
	static MeshStorage *get_singleton() { return singleton; }

	MeshStorage();
	~MeshStorage();

	/* MESH API */
	DummyMesh *get_mesh(RID in_rid) { return mesh_owner.get_or_null(in_rid); }
	bool owns_mesh(RID in_rid) { return mesh_owner.owns(in_rid); }

	virtual RID mesh_allocate() override;
	virtual void mesh_initialize(RID in_rid) override;
	virtual void mesh_free(RID in_rid) override;

	virtual void mesh_set_blend_shape_count(RID in_mesh, int in_blend_shape_count) override {
		DummyMesh *m = mesh_owner.get_or_null(in_mesh);
		RETURN_IF_NULL(m);
		m->blend_shape_count = in_blend_shape_count;
	}
	virtual bool mesh_needs_instance(RID in_mesh, bool in_has_skeleton) override { return false; }

	virtual void mesh_add_surface(RID in_mesh, const RenderingSystemTypes::SurfaceData &in_surface) override {
		DummyMesh *m = mesh_owner.get_or_null(in_mesh);
		RETURN_IF_NULL(m);
		m->surfaces.push_back(RenderingSystemTypes::SurfaceData());
		RenderingSystemTypes::SurfaceData *s = &m->surfaces.write[m->surfaces.size() - 1];
		s->format = in_surface.format;
		s->primitive = in_surface.primitive;
		s->vertex_data = in_surface.vertex_data;
		s->attribute_data = in_surface.attribute_data;
		s->vertex_count = in_surface.vertex_count;
		s->index_data = in_surface.index_data;
		s->index_count = in_surface.index_count;
		s->aabb = in_surface.aabb;
		s->skin_data = in_surface.skin_data;
		s->lods = in_surface.lods;
		s->bone_aabbs = in_surface.bone_aabbs;
		s->mesh_to_skeleton_xform = in_surface.mesh_to_skeleton_xform;
		s->blend_shape_data = in_surface.blend_shape_data;
		s->uv_scale = in_surface.uv_scale;
		s->material = in_surface.material;
		m->dependency.changed_notify(Dependency::DEPENDENCY_CHANGED_MESH);
	}

	virtual int mesh_get_blend_shape_count(RID in_mesh) const override {
		DummyMesh *m = mesh_owner.get_or_null(in_mesh);
		RETURN_VALUE_IF_NULL(m, 0);
		return m->blend_shape_count;
	}

	virtual void mesh_set_blend_shape_mode(RID in_mesh, RenderingSystemEnums::BlendShapeMode in_mode) override {
		DummyMesh *m = mesh_owner.get_or_null(in_mesh);
		RETURN_IF_NULL(m);
		m->blend_shape_mode = in_mode;
	}

	virtual RenderingSystemEnums::BlendShapeMode mesh_get_blend_shape_mode(RID in_mesh) const override {
		DummyMesh *m = mesh_owner.get_or_null(in_mesh);
		RETURN_VALUE_IF_NULL(m, RenderingSystemEnums::BLEND_SHAPE_MODE_NORMALIZED);
		return m->blend_shape_mode;
	}

	virtual void mesh_surface_update_vertex_region(RID in_mesh, int in_surface, int in_offset_arg, const Vector<uint8_t> &in_data_arg) override {}
	virtual void mesh_surface_update_attribute_region(RID in_mesh, int in_surface, int in_offset_arg, const Vector<uint8_t> &in_data_arg) override {}
	virtual void mesh_surface_update_skin_region(RID in_mesh, int in_surface, int in_offset_arg, const Vector<uint8_t> &in_data_arg) override {}
	virtual void mesh_surface_update_index_region(RID in_mesh, int in_surface, int in_offset_arg, const Vector<uint8_t> &in_data_arg) override {}

	virtual void mesh_surface_set_material(RID in_mesh, int in_surface, RID in_material) override {
		DummyMesh *m = mesh_owner.get_or_null(in_mesh);
		RETURN_IF_NULL(m);
		RETURN_IF_BAD_UNSIGNED_INDEX((uint32_t)in_surface, m->surfaces.size());
		RenderingSystemTypes::SurfaceData s = m->surfaces.get(in_surface);
		s.material = in_material;
		m->surfaces.set(in_surface, s);
		m->dependency.changed_notify(Dependency::DEPENDENCY_CHANGED_MATERIAL);
	}
	virtual RID mesh_surface_get_material(RID in_mesh, int in_surface) const override {
		DummyMesh *m = mesh_owner.get_or_null(in_mesh);
		RETURN_VALUE_IF_NULL(m, RID());
		RETURN_VALUE_IF_BAD_UNSIGNED_INDEX((uint32_t)in_surface, m->surfaces.size(), RID());
		return m->surfaces[in_surface].material;
	}

	virtual RenderingSystemTypes::SurfaceData mesh_get_surface(RID in_mesh, int in_surface) const override {
		DummyMesh *m = mesh_owner.get_or_null(in_mesh);
		RETURN_VALUE_IF_NULL(m, RenderingSystemTypes::SurfaceData());
		RETURN_VALUE_IF_BAD_INDEX(in_surface, m->surfaces.size(), RenderingSystemTypes::SurfaceData());
		RenderingSystemTypes::SurfaceData s = m->surfaces[in_surface];
		return s;
	}

	virtual RID mesh_surface_get_vertex_buffer_rd_rid(RID in_mesh, int in_surface) const override { return RID(); }
	virtual RID mesh_surface_get_attribute_buffer_rd_rid(RID in_mesh, int in_surface) const override { return RID(); }
	virtual RID mesh_surface_get_skin_buffer_rd_rid(RID in_mesh, int in_surface) const override { return RID(); }
	virtual RID mesh_surface_get_index_buffer_rd_rid(RID in_mesh, int in_surface) const override { return RID(); }

	virtual int mesh_get_surface_count(RID in_mesh) const override {
		DummyMesh *m = mesh_owner.get_or_null(in_mesh);
		RETURN_VALUE_IF_NULL(m, 0);
		return m->surfaces.size();
	}

	virtual void mesh_set_custom_aabb(RID in_mesh, const AABB &in_aabb_arg) override {}
	virtual AABB mesh_get_custom_aabb(RID in_mesh) const override { return AABB(); }
	virtual AABB mesh_get_aabb(RID in_mesh, RID in_skeleton = RID()) override { return AABB(); }

	virtual void mesh_set_path(RID in_mesh, const String &in_path) override {}
	virtual String mesh_get_path(RID in_mesh) const override { return String(); }

	virtual void mesh_set_shadow_mesh(RID in_mesh, RID in_shadow_mesh) override {}

	virtual void mesh_surface_remove(RID in_mesh, int in_surface) override;
	virtual void mesh_clear(RID in_mesh) override;
	virtual void mesh_debug_usage(List<RenderingSystemTypes::MeshInfo> *out_info_arg) override {}

	/* MESH INSTANCE */

	virtual RID mesh_instance_create(RID in_base) override { return RID(); }
	virtual void mesh_instance_free(RID in_rid) override {}

	virtual void mesh_instance_set_skeleton(RID in_mesh_instance, RID in_skeleton) override {}
	virtual void mesh_instance_set_blend_shape_weight(RID in_mesh_instance, int in_shape, float in_weight) override {}
	virtual void mesh_instance_check_for_update(RID in_mesh_instance) override {}
	virtual void mesh_instance_set_canvas_item_transform(RID in_mesh_instance, const Transform2D &in_transform) override {}
	virtual void update_mesh_instances() override {}

	/* MULTIMESH API */

	bool owns_multimesh(RID in_rid) { return multimesh_owner.owns(in_rid); }

	virtual RID _multimesh_allocate() override;
	virtual void _multimesh_initialize(RID in_rid) override;
	virtual void _multimesh_free(RID in_rid) override;

	virtual void _multimesh_allocate_data(RID in_multimesh, int in_instances, RenderingSystemEnums::MultimeshTransformFormat in_transform_format, bool in_use_colors = false, bool in_use_custom_data = false, bool in_use_indirect = false) override {}
	virtual int _multimesh_get_instance_count(RID in_multimesh) const override { return 0; }

	virtual void _multimesh_set_mesh(RID in_multimesh, RID in_mesh) override {}
	virtual void _multimesh_instance_set_transform(RID in_multimesh, int in_index, const Transform3D &in_transform) override {}
	virtual void _multimesh_instance_set_transform_2d(RID in_multimesh, int in_index, const Transform2D &in_transform) override {}
	virtual void _multimesh_instance_set_color(RID in_multimesh, int in_index, const Color &in_color) override {}
	virtual void _multimesh_instance_set_custom_data(RID in_multimesh, int in_index, const Color &in_color) override {}

	virtual void _multimesh_set_custom_aabb(RID in_multimesh, const AABB &in_aabb_arg) override {}
	virtual AABB _multimesh_get_custom_aabb(RID in_multimesh) const override { return AABB(); }

	virtual RID _multimesh_get_mesh(RID in_multimesh) const override { return RID(); }
	virtual AABB _multimesh_get_aabb(RID in_multimesh) override { return AABB(); }

	virtual Transform3D _multimesh_instance_get_transform(RID in_multimesh, int in_index) const override { return Transform3D(); }
	virtual Transform2D _multimesh_instance_get_transform_2d(RID in_multimesh, int in_index) const override { return Transform2D(); }
	virtual Color _multimesh_instance_get_color(RID in_multimesh, int in_index) const override { return Color(); }
	virtual Color _multimesh_instance_get_custom_data(RID in_multimesh, int in_index) const override { return Color(); }
	virtual void _multimesh_set_buffer(RID in_multimesh, const Vector<float> &in_buffer_arg) override;
	virtual RID _multimesh_get_command_buffer_rd_rid(RID in_multimesh) const override { return RID(); }
	virtual RID _multimesh_get_buffer_rd_rid(RID in_multimesh) const override { return RID(); }
	virtual Vector<float> _multimesh_get_buffer(RID in_multimesh) const override;

	virtual void _multimesh_set_visible_instances(RID in_multimesh, int in_visible) override {}
	virtual int _multimesh_get_visible_instances(RID in_multimesh) const override { return 0; }

	MultiMeshInterpolator *_multimesh_get_interpolator(RID in_multimesh) const override { return nullptr; }

	/* SKELETON API */

	virtual RID skeleton_allocate() override { return RID(); }
	virtual void skeleton_initialize(RID in_rid) override {}
	virtual void skeleton_free(RID in_rid) override {}
	virtual void skeleton_allocate_data(RID in_skeleton, int in_bones, bool in_2d_skeleton = false) override {}
	virtual void skeleton_set_base_transform_2d(RID in_skeleton, const Transform2D &in_base_transform) override {}
	virtual int skeleton_get_bone_count(RID in_skeleton) const override { return 0; }
	virtual void skeleton_bone_set_transform(RID in_skeleton, int in_bone, const Transform3D &in_transform) override {}
	virtual Transform3D skeleton_bone_get_transform(RID in_skeleton, int in_bone) const override { return Transform3D(); }
	virtual void skeleton_bone_set_transform_2d(RID in_skeleton, int in_bone, const Transform2D &in_transform) override {}
	virtual Transform2D skeleton_bone_get_transform_2d(RID in_skeleton, int in_bone) const override { return Transform2D(); }

	virtual void skeleton_update_dependency(RID in_base, DependencyTracker *in_instance) override {}

	/* OCCLUDER */

	void occluder_set_mesh(RID in_occluder, const PackedVector3Array &in_vertices, const PackedInt32Array &in_indices_arg) {}
};

} // namespace RendererDummy
