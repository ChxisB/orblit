/**************************************************************************/
/*  mesh_storage.h                                                        */

#pragma once

#include "core/containers/local_vector.h"
#include "core/math/color.h"
#include "core/math/transform_planar.h"
#include "systems/rendering/rendering_system_enums.h"
#include "systems/rendering/rendering_system_types.h"
#include "systems/rendering/storage/utilities.h"

class RendererMeshStorage {
public:
	virtual ~RendererMeshStorage() {}

	/* MESH API */

	virtual RID mesh_allocate() = 0;
	virtual void mesh_initialize(RID in_rid) = 0;
	virtual void mesh_free(RID in_rid) = 0;

	virtual void mesh_set_blend_shape_count(RID in_mesh, int in_blend_shape_count) = 0;

	/// Returns stride
	virtual void mesh_add_surface(RID in_mesh, const RenderingSystemTypes::SurfaceData &in_surface) = 0;

	virtual int mesh_get_blend_shape_count(RID in_mesh) const = 0;

	virtual void mesh_set_blend_shape_mode(RID in_mesh, RenderingSystemEnums::BlendShapeMode in_mode) = 0;
	virtual RenderingSystemEnums::BlendShapeMode mesh_get_blend_shape_mode(RID in_mesh) const = 0;

	virtual void mesh_surface_update_vertex_region(RID in_mesh, int in_surface, int in_offset_arg, const Vector<uint8_t> &in_data_arg) = 0;
	virtual void mesh_surface_update_attribute_region(RID in_mesh, int in_surface, int in_offset_arg, const Vector<uint8_t> &in_data_arg) = 0;
	virtual void mesh_surface_update_skin_region(RID in_mesh, int in_surface, int in_offset_arg, const Vector<uint8_t> &in_data_arg) = 0;
	virtual void mesh_surface_update_index_region(RID in_mesh, int in_surface, int in_offset_arg, const Vector<uint8_t> &in_data_arg) = 0;

	virtual void mesh_surface_set_material(RID in_mesh, int in_surface, RID in_material) = 0;
	virtual RID mesh_surface_get_material(RID in_mesh, int in_surface) const = 0;

	virtual RenderingSystemTypes::SurfaceData mesh_get_surface(RID in_mesh, int in_surface) const = 0;

	virtual RID mesh_surface_get_vertex_buffer_rd_rid(RID in_mesh, int in_surface) const = 0;
	virtual RID mesh_surface_get_attribute_buffer_rd_rid(RID in_mesh, int in_surface) const = 0;
	virtual RID mesh_surface_get_skin_buffer_rd_rid(RID in_mesh, int in_surface) const = 0;
	virtual RID mesh_surface_get_index_buffer_rd_rid(RID in_mesh, int in_surface) const = 0;

	virtual int mesh_get_surface_count(RID in_mesh) const = 0;

	virtual void mesh_set_custom_aabb(RID in_mesh, const AABB &in_aabb_arg) = 0;
	virtual AABB mesh_get_custom_aabb(RID in_mesh) const = 0;
	virtual AABB mesh_get_aabb(RID in_mesh, RID in_skeleton = RID()) = 0;

	virtual void mesh_set_path(RID in_mesh, const String &in_path) = 0;
	virtual String mesh_get_path(RID in_mesh) const = 0;

	virtual void mesh_set_shadow_mesh(RID in_mesh, RID in_shadow_mesh) = 0;

	virtual void mesh_surface_remove(RID in_mesh, int in_surface) = 0;
	virtual void mesh_clear(RID in_mesh) = 0;

	virtual void mesh_debug_usage(List<RenderingSystemTypes::MeshInfo> *out_info_arg) = 0;

	virtual bool mesh_needs_instance(RID in_mesh, bool in_has_skeleton) = 0;

	/* MESH INSTANCE */

	virtual RID mesh_instance_create(RID in_base) = 0;
	virtual void mesh_instance_free(RID in_rid) = 0;
	virtual void mesh_instance_set_skeleton(RID in_mesh_instance, RID in_skeleton) = 0;
	virtual void mesh_instance_set_blend_shape_weight(RID in_mesh_instance, int in_shape, float in_weight) = 0;
	virtual void mesh_instance_check_for_update(RID in_mesh_instance) = 0;
	virtual void mesh_instance_set_canvas_item_transform(RID in_mesh_instance, const Transform2D &in_transform) = 0;
	virtual void update_mesh_instances() = 0;

	/* MULTIMESH API */
	struct MultiMeshInterpolator {
		RenderingSystemEnums::MultimeshTransformFormat _transform_format = RenderingSystemEnums::MULTIMESH_TRANSFORM_3D;
		bool _use_colors = false;
		bool _use_custom_data = false;

		// The stride of the buffer in floats.
		int _stride = 0;

		// Vertex format sizes in floats.
		int _vf_size_xform = 0;
		int _vf_size_color = 0;
		int _vf_size_data = 0;

		// Set by allocate, can be used to prevent indexing out of range.
		int _num_instances = 0;

		// Quality determines whether to use lerp or slerp etc.
		int quality = 0;
		bool interpolated = false;
		bool on_interpolate_update_list = false;
		bool on_transform_update_list = false;

		Vector<float> _data_prev;
		Vector<float> _data_curr;
		Vector<float> _data_interpolated;
	};

	virtual RID multimesh_allocate();
	virtual void multimesh_initialize(RID in_rid);
	virtual void multimesh_free(RID in_rid);

	virtual void multimesh_allocate_data(RID in_multimesh, int in_instances, RenderingSystemEnums::MultimeshTransformFormat in_transform_format, bool in_use_colors = false, bool in_use_custom_data = false, bool in_use_indirect = false);

	virtual int multimesh_get_instance_count(RID in_multimesh) const;

	virtual void multimesh_set_mesh(RID in_multimesh, RID in_mesh);
	virtual void multimesh_instance_set_transform(RID in_multimesh, int in_index, const Transform3D &in_transform);
	virtual void multimesh_instance_set_transform_2d(RID in_multimesh, int in_index, const Transform2D &in_transform);
	virtual void multimesh_instance_set_color(RID in_multimesh, int in_index, const Color &in_color);
	virtual void multimesh_instance_set_custom_data(RID in_multimesh, int in_index, const Color &in_color);

	virtual void multimesh_set_custom_aabb(RID in_multimesh, const AABB &in_aabb_arg);
	virtual AABB multimesh_get_custom_aabb(RID in_multimesh) const;

	virtual RID multimesh_get_mesh(RID in_multimesh) const;

	virtual Transform3D multimesh_instance_get_transform(RID in_multimesh, int in_index) const;
	virtual Transform2D multimesh_instance_get_transform_2d(RID in_multimesh, int in_index) const;
	virtual Color multimesh_instance_get_color(RID in_multimesh, int in_index) const;
	virtual Color multimesh_instance_get_custom_data(RID in_multimesh, int in_index) const;

	virtual void multimesh_set_buffer(RID in_multimesh, const Vector<float> &in_buffer_arg);
	virtual RID multimesh_get_command_buffer_rd_rid(RID in_multimesh) const;
	virtual RID multimesh_get_buffer_rd_rid(RID in_multimesh) const;
	virtual Vector<float> multimesh_get_buffer(RID in_multimesh) const;

	virtual void multimesh_set_buffer_interpolated(RID in_multimesh, const Vector<float> &in_buffer_arg, const Vector<float> &in_buffer_prev);
	virtual void multimesh_set_physics_interpolated(RID in_multimesh, bool in_interpolated);
	virtual void multimesh_set_physics_interpolation_quality(RID in_multimesh, RenderingSystemEnums::MultimeshPhysicsInterpolationQuality in_quality);
	virtual void multimesh_instance_reset_physics_interpolation(RID in_multimesh, int in_index);
	virtual void multimesh_instances_reset_physics_interpolation(RID in_multimesh);

	virtual void multimesh_set_visible_instances(RID in_multimesh, int in_visible);
	virtual int multimesh_get_visible_instances(RID in_multimesh) const;

	virtual AABB multimesh_get_aabb(RID in_multimesh);

	virtual RID _multimesh_allocate() = 0;
	virtual void _multimesh_initialize(RID in_rid) = 0;
	virtual void _multimesh_free(RID in_rid) = 0;

	virtual void _multimesh_allocate_data(RID in_multimesh, int in_instances, RenderingSystemEnums::MultimeshTransformFormat in_transform_format, bool in_use_colors = false, bool in_use_custom_data = false, bool in_use_indirect = false) = 0;

	virtual int _multimesh_get_instance_count(RID in_multimesh) const = 0;

	virtual void _multimesh_set_mesh(RID in_multimesh, RID in_mesh) = 0;
	virtual void _multimesh_instance_set_transform(RID in_multimesh, int in_index, const Transform3D &in_transform) = 0;
	virtual void _multimesh_instance_set_transform_2d(RID in_multimesh, int in_index, const Transform2D &in_transform) = 0;
	virtual void _multimesh_instance_set_color(RID in_multimesh, int in_index, const Color &in_color) = 0;
	virtual void _multimesh_instance_set_custom_data(RID in_multimesh, int in_index, const Color &in_color) = 0;

	virtual void _multimesh_set_custom_aabb(RID in_multimesh, const AABB &in_aabb_arg) = 0;
	virtual AABB _multimesh_get_custom_aabb(RID in_multimesh) const = 0;

	virtual RID _multimesh_get_mesh(RID in_multimesh) const = 0;

	virtual Transform3D _multimesh_instance_get_transform(RID in_multimesh, int in_index) const = 0;
	virtual Transform2D _multimesh_instance_get_transform_2d(RID in_multimesh, int in_index) const = 0;
	virtual Color _multimesh_instance_get_color(RID in_multimesh, int in_index) const = 0;
	virtual Color _multimesh_instance_get_custom_data(RID in_multimesh, int in_index) const = 0;

	virtual void _multimesh_set_buffer(RID in_multimesh, const Vector<float> &in_buffer_arg) = 0;
	virtual RID _multimesh_get_command_buffer_rd_rid(RID in_multimesh) const = 0;
	virtual RID _multimesh_get_buffer_rd_rid(RID in_multimesh) const = 0;
	virtual Vector<float> _multimesh_get_buffer(RID in_multimesh) const = 0;

	virtual void _multimesh_set_visible_instances(RID in_multimesh, int in_visible) = 0;
	virtual int _multimesh_get_visible_instances(RID in_multimesh) const = 0;

	virtual AABB _multimesh_get_aabb(RID in_multimesh) = 0;

	// Multimesh is responsible for allocating / destroying a MultiMeshInterpolator object.
	// This allows shared functionality for interpolation across backends.
	virtual MultiMeshInterpolator *_multimesh_get_interpolator(RID in_multimesh) const = 0;

private:
	void _multimesh_add_to_interpolation_lists(RID in_multimesh, MultiMeshInterpolator &out_mmi);

public:
	/* SKELETON API */

	virtual RID skeleton_allocate() = 0;
	virtual void skeleton_initialize(RID in_rid) = 0;
	virtual void skeleton_free(RID in_rid) = 0;

	virtual void skeleton_allocate_data(RID in_skeleton, int in_bones, bool in_2d_skeleton = false) = 0;
	virtual int skeleton_get_bone_count(RID in_skeleton) const = 0;
	virtual void skeleton_bone_set_transform(RID in_skeleton, int in_bone, const Transform3D &in_transform) = 0;
	virtual Transform3D skeleton_bone_get_transform(RID in_skeleton, int in_bone) const = 0;
	virtual void skeleton_bone_set_transform_2d(RID in_skeleton, int in_bone, const Transform2D &in_transform) = 0;
	virtual Transform2D skeleton_bone_get_transform_2d(RID in_skeleton, int in_bone) const = 0;
	virtual void skeleton_set_base_transform_2d(RID in_skeleton, const Transform2D &in_base_transform) = 0;

	virtual void skeleton_update_dependency(RID in_base, DependencyTracker *in_instance) = 0;

	/* INTERPOLATION */

	struct InterpolationData {
		void notify_free_multimesh(RID in_rid);
		LocalVector<RID> multimesh_interpolate_update_list;
		LocalVector<RID> multimesh_transform_update_lists[2];
		LocalVector<RID> *multimesh_transform_update_list_curr = &multimesh_transform_update_lists[0];
		LocalVector<RID> *multimesh_transform_update_list_prev = &multimesh_transform_update_lists[1];
	} _interpolation_data;

	void update_interpolation_tick(bool in_process = true);
	void update_interpolation_frame(bool in_process = true);
};
