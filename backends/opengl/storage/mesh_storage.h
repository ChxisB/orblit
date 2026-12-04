/**************************************************************************/
/*  mesh_storage.h                                                        */

#pragma once

#ifdef GLES3_ENABLED

#include "backends/opengl/shaders/skeleton.glsl.gen.h"
#include "core/containers/local_vector.h"
#include "core/containers/rid_owner.h"
#include "core/containers/self_list.h"
#include "systems/rendering/renderer_compositor.h"
#include "systems/rendering/rendering_system_enums.h"
#include "systems/rendering/rendering_system_globals.h"
#include "systems/rendering/storage/mesh_storage.h"
#include "systems/rendering/storage/utilities.h"

#include <platform_gl.h>

namespace GLES3 {

struct MeshInstance;

struct Mesh {
	struct Surface {
		struct Attrib {
			bool enabled;
			bool integer;
			GLint size;
			GLenum type;
			GLboolean normalized;
			GLsizei stride;
			uint32_t offset;
		};
		RenderingSystemEnums::PrimitiveType primitive = RenderingSystemEnums::PRIMITIVE_POINTS;
		uint64_t format = 0;

		GLuint vertex_buffer = 0;
		GLuint attribute_buffer = 0;
		GLuint skin_buffer = 0;
		uint32_t vertex_count = 0;
		uint32_t vertex_buffer_size = 0;
		uint32_t attribute_buffer_size = 0;
		uint32_t skin_buffer_size = 0;

		// Cache vertex arrays so they can be created
		struct Version {
			uint32_t input_mask = 0;
			bool uses_motion_vectors = false;
			uint32_t current_vertex_buffer = 0;
			uint32_t prev_vertex_buffer = 0;
			GLuint vertex_array = 0;

			Attrib attribs[RenderingSystemEnums::ARRAY_MAX];
		};

		SpinLock version_lock; //needed to access versions
		Version *versions = nullptr; //allocated on demand
		uint32_t version_count = 0;

		GLuint index_buffer = 0;
		uint32_t index_count = 0;
		uint32_t index_buffer_size = 0;

		struct Wireframe {
			GLuint index_buffer = 0;
			uint32_t index_count = 0;
			uint32_t index_buffer_size = 0;
		};

		Wireframe *wireframe = nullptr;

		struct LOD {
			float edge_length = 0.0;
			uint32_t index_count = 0;
			uint32_t index_buffer_size = 0;
			GLuint index_buffer = 0;
		};

		LOD *lods = nullptr;
		uint32_t lod_count = 0;

		AABB aabb;

		Vector<AABB> bone_aabbs;

		// Transform used in runtime bone AABBs compute.
		// As bone AABBs are saved in Mesh space, but bones animation is in Skeleton space.
		Transform3D mesh_to_skeleton_xform;

		Vector4 uv_scale;

		struct BlendShape {
			GLuint vertex_buffer = 0;
			GLuint vertex_array = 0;
		};

		BlendShape *blend_shapes = nullptr;
		GLuint skeleton_vertex_array = 0;

		RID material;
	};

	uint32_t blend_shape_count = 0;
	RenderingSystemEnums::BlendShapeMode blend_shape_mode = RenderingSystemEnums::BLEND_SHAPE_MODE_NORMALIZED;

	Surface **surfaces = nullptr;
	uint32_t surface_count = 0;

	bool has_bone_weights = false;

	AABB aabb;
	AABB custom_aabb;
	uint64_t skeleton_aabb_version = 0;

	Vector<RID> material_cache;

	List<MeshInstance *> instances;

	RID shadow_mesh;
	HashSet<Mesh *> shadow_owners;

	String path;

	Dependency dependency;
};

/* Mesh Instance */

struct MeshInstance {
	Mesh *mesh = nullptr;
	RID skeleton;
	struct Surface {
		GLuint blend_shape_vertex_buffers[2] = { 0, 0 };
		GLuint vertex_arrays[2] = { 0, 0 };
		GLuint vertex_buffers[2] = { 0, 0 };
		int vertex_stride_cache = 0;
		int vertex_size_cache = 0;
		int vertex_normal_offset_cache = 0;
		int vertex_tangent_offset_cache = 0;
		uint64_t format_cache = 0;

		Mesh::Surface::Version *versions = nullptr; //allocated on demand
		uint32_t version_count = 0;

		bool uses_motion_vectors = false;
		int current_vertex_buffer = 0;
		int prev_vertex_buffer = 0;
		uint64_t last_change = 0;
	};
	LocalVector<Surface> surfaces;
	LocalVector<float> blend_weights;

	List<MeshInstance *>::Element *I = nullptr; //used to erase itself
	uint64_t skeleton_version = 0;
	bool dirty = false;
	bool weights_dirty = false;
	SelfList<MeshInstance> weight_update_list;
	SelfList<MeshInstance> array_update_list;
	Transform2D canvas_item_transform_2d;
	MeshInstance() :
			weight_update_list(this), array_update_list(this) {}
};

/* MultiMesh */

struct MultiMesh {
	RID mesh;
	int instances = 0;
	RenderingSystemEnums::MultimeshTransformFormat xform_format = RenderingSystemEnums::MULTIMESH_TRANSFORM_3D;
	bool uses_colors = false;
	bool uses_custom_data = false;
	int visible_instances = -1;
	AABB aabb;
	AABB custom_aabb;
	bool aabb_dirty = false;
	bool buffer_set = false;
	uint32_t stride_cache = 0;
	uint32_t color_offset_cache = 0;
	uint32_t custom_data_offset_cache = 0;

	Vector<float> data_cache; //used if individual setting is used
	bool *data_cache_dirty_regions = nullptr;
	uint32_t data_cache_used_dirty_regions = 0;

	GLuint buffer[2] = { 0, 0 };
	int current_buffer = 0;
	int prev_buffer = 0;
	uint64_t last_change = 0;

	bool dirty = false;
	MultiMesh *dirty_list = nullptr;

	RendererMeshStorage::MultiMeshInterpolator interpolator;

	Dependency dependency;
};

struct Skeleton {
	bool use_2d = false;
	int size = 0;
	int height = 0;
	LocalVector<float> data;

	bool dirty = false;
	Skeleton *dirty_list = nullptr;
	Transform2D base_transform_2d;

	GLuint transforms_texture = 0;

	uint64_t version = 1;

	Dependency dependency;
};

class MeshStorage : public RendererMeshStorage {
private:
	static MeshStorage *singleton;

	struct {
		SkeletonShaderGLES3 shader;
		RID shader_version;
	} skeleton_shader;

	/* Mesh */

	mutable RID_Owner<Mesh, true> mesh_owner;

	void _mesh_surface_generate_version_for_input_mask(Mesh::Surface::Version &v, Mesh::Surface *s, uint64_t in_input_mask, bool in_uses_motion_vectors, MeshInstance::Surface *mis = nullptr, int in_current_vertex_buffer = 0, int in_prev_vertex_buffer = 0);
	void _mesh_surface_clear(Mesh *mesh, int in_surface);

	/* Mesh Instance API */

	mutable RID_Owner<MeshInstance> mesh_instance_owner;

	void _mesh_instance_clear(MeshInstance *mi);
	void _mesh_instance_add_surface(MeshInstance *mi, Mesh *mesh, uint32_t in_surface);
	void _mesh_instance_remove_surface(MeshInstance *mi, int in_surface);
	void _blend_shape_bind_mesh_instance_buffer(MeshInstance *in_mi, uint32_t in_surface);
	SelfList<MeshInstance>::List dirty_mesh_instance_weights;
	SelfList<MeshInstance>::List dirty_mesh_instance_arrays;

	/* MultiMesh */

	mutable RID_Owner<MultiMesh, true> multimesh_owner;

	MultiMesh *multimesh_dirty_list = nullptr;

	_FORCE_INLINE_ void _multimesh_make_local(MultiMesh *multimesh) const;
	_FORCE_INLINE_ void _multimesh_mark_dirty(MultiMesh *multimesh, int in_index, bool in_aabb_arg);
	_FORCE_INLINE_ void _multimesh_mark_all_dirty(MultiMesh *multimesh, bool in_data_arg, bool in_aabb_arg);
	_FORCE_INLINE_ void _multimesh_re_create_aabb(MultiMesh *multimesh, const float *in_data_arg, int in_instances);

	/* Skeleton */

	mutable RID_Owner<Skeleton, true> skeleton_owner;

	_FORCE_INLINE_ void _skeleton_make_dirty(Skeleton *skeleton);
	void _compute_skeleton(MeshInstance *in_mi, Skeleton *in_sk, uint32_t in_surface);

	Skeleton *skeleton_dirty_list = nullptr;

public:
	static MeshStorage *get_singleton();

	MeshStorage();
	virtual ~MeshStorage();

	/* MESH API */

	Mesh *get_mesh(RID in_rid) { return mesh_owner.get_or_null(in_rid); }
	bool owns_mesh(RID in_rid) { return mesh_owner.owns(in_rid); }

	virtual RID mesh_allocate() override;
	virtual void mesh_initialize(RID in_rid) override;
	virtual void mesh_free(RID in_rid) override;

	virtual void mesh_set_blend_shape_count(RID in_mesh, int in_blend_shape_count) override;
	virtual bool mesh_needs_instance(RID in_mesh, bool in_has_skeleton) override;

	virtual void mesh_add_surface(RID in_mesh, const RenderingSystemTypes::SurfaceData &in_surface) override;

	virtual int mesh_get_blend_shape_count(RID in_mesh) const override;

	virtual void mesh_set_blend_shape_mode(RID in_mesh, RenderingSystemEnums::BlendShapeMode in_mode) override;
	virtual RenderingSystemEnums::BlendShapeMode mesh_get_blend_shape_mode(RID in_mesh) const override;

	virtual void mesh_surface_update_vertex_region(RID in_mesh, int in_surface, int in_offset_arg, const Vector<uint8_t> &in_data_arg) override;
	virtual void mesh_surface_update_attribute_region(RID in_mesh, int in_surface, int in_offset_arg, const Vector<uint8_t> &in_data_arg) override;
	virtual void mesh_surface_update_skin_region(RID in_mesh, int in_surface, int in_offset_arg, const Vector<uint8_t> &in_data_arg) override;
	virtual void mesh_surface_update_index_region(RID in_mesh, int in_surface, int in_offset_arg, const Vector<uint8_t> &in_data_arg) override;

	virtual void mesh_surface_set_material(RID in_mesh, int in_surface, RID in_material) override;
	virtual RID mesh_surface_get_material(RID in_mesh, int in_surface) const override;

	virtual RenderingSystemTypes::SurfaceData mesh_get_surface(RID in_mesh, int in_surface) const override;

	virtual RID mesh_surface_get_vertex_buffer_rd_rid(RID in_mesh, int in_surface) const override { return RID(); }
	virtual RID mesh_surface_get_attribute_buffer_rd_rid(RID in_mesh, int in_surface) const override { return RID(); }
	virtual RID mesh_surface_get_skin_buffer_rd_rid(RID in_mesh, int in_surface) const override { return RID(); }
	virtual RID mesh_surface_get_index_buffer_rd_rid(RID in_mesh, int in_surface) const override { return RID(); }

	virtual int mesh_get_surface_count(RID in_mesh) const override;

	virtual void mesh_set_custom_aabb(RID in_mesh, const AABB &in_aabb_arg) override;
	virtual AABB mesh_get_custom_aabb(RID in_mesh) const override;
	virtual AABB mesh_get_aabb(RID in_mesh, RID in_skeleton = RID()) override;

	virtual void mesh_set_path(RID in_mesh, const String &in_path) override;
	virtual String mesh_get_path(RID in_mesh) const override;

	virtual void mesh_set_shadow_mesh(RID in_mesh, RID in_shadow_mesh) override;

	virtual void mesh_clear(RID in_mesh) override;
	virtual void mesh_surface_remove(RID in_mesh, int in_surface) override;
	virtual void mesh_debug_usage(List<RenderingSystemTypes::MeshInfo> *out_info_arg) override {}

	_FORCE_INLINE_ const RID *mesh_get_surface_count_and_materials(RID in_mesh, uint32_t &out_surface_count) {
		Mesh *mesh = mesh_owner.get_or_null(in_mesh);
		RETURN_VALUE_IF_NULL(mesh, nullptr);
		out_surface_count = mesh->surface_count;
		if (out_surface_count == 0) {
			return nullptr;
		}
		if (mesh->material_cache.is_empty()) {
			mesh->material_cache.resize(mesh->surface_count);
			for (uint32_t i = 0; i < out_surface_count; i++) {
				mesh->material_cache.write[i] = mesh->surfaces[i]->material;
			}
		}

		return mesh->material_cache.ptr();
	}

	_FORCE_INLINE_ void *mesh_get_surface(RID in_mesh, uint32_t in_surface_index) {
		Mesh *mesh = mesh_owner.get_or_null(in_mesh);
		RETURN_VALUE_IF_NULL(mesh, nullptr);
		RETURN_VALUE_IF_BAD_UNSIGNED_INDEX(in_surface_index, mesh->surface_count, nullptr);

		return mesh->surfaces[in_surface_index];
	}

	_FORCE_INLINE_ RID mesh_get_shadow_mesh(RID in_mesh) {
		Mesh *mesh = mesh_owner.get_or_null(in_mesh);
		RETURN_VALUE_IF_NULL(mesh, RID());

		return mesh->shadow_mesh;
	}

	_FORCE_INLINE_ RenderingSystemEnums::PrimitiveType mesh_surface_get_primitive(void *in_surface) {
		Mesh::Surface *surface = reinterpret_cast<Mesh::Surface *>(in_surface);
		return surface->primitive;
	}

	_FORCE_INLINE_ bool mesh_surface_has_lod(void *in_surface) const {
		Mesh::Surface *s = reinterpret_cast<Mesh::Surface *>(in_surface);
		return s->lod_count > 0;
	}

	_FORCE_INLINE_ uint32_t mesh_surface_get_vertices_drawn_count(void *in_surface) const {
		Mesh::Surface *s = reinterpret_cast<Mesh::Surface *>(in_surface);
		return s->index_count ? s->index_count : s->vertex_count;
	}

	_FORCE_INLINE_ uint32_t mesh_surface_get_lod(void *in_surface, float in_model_scale, float in_distance_threshold, float in_mesh_lod_threshold, uint32_t &out_index_count) const {
		Mesh::Surface *s = reinterpret_cast<Mesh::Surface *>(in_surface);
		RETURN_VALUE_IF_NULL(s, 0);

		int32_t current_lod = -1;
		out_index_count = s->index_count;

		for (uint32_t i = 0; i < s->lod_count; i++) {
			float screen_size = s->lods[i].edge_length * in_model_scale / in_distance_threshold;
			if (screen_size > in_mesh_lod_threshold) {
				break;
			}
			current_lod = i;
		}
		if (current_lod == -1) {
			return 0;
		} else {
			out_index_count = s->lods[current_lod].index_count;
			return current_lod + 1;
		}
	}

	_FORCE_INLINE_ GLuint mesh_surface_get_index_buffer(void *in_surface, uint32_t in_lod) const {
		Mesh::Surface *s = reinterpret_cast<Mesh::Surface *>(in_surface);

		if (in_lod == 0) {
			return s->index_buffer;
		} else {
			return s->lods[in_lod - 1].index_buffer;
		}
	}

	_FORCE_INLINE_ GLuint mesh_surface_get_index_buffer_wireframe(void *in_surface) const {
		Mesh::Surface *s = reinterpret_cast<Mesh::Surface *>(in_surface);

		if (s->wireframe) {
			return s->wireframe->index_buffer;
		}

		return 0;
	}

	_FORCE_INLINE_ GLenum mesh_surface_get_index_type(void *in_surface) const {
		Mesh::Surface *s = reinterpret_cast<Mesh::Surface *>(in_surface);

		return (s->vertex_count <= 65536 && s->vertex_count > 0) ? GL_UNSIGNED_SHORT : GL_UNSIGNED_INT;
	}

	// Use this to cache Vertex Array Objects so they are only generated once
	_FORCE_INLINE_ void mesh_surface_get_vertex_arrays_and_format(void *in_surface, uint64_t in_input_mask, bool in_uses_motion_vectors, GLuint &out_vertex_array_gl) {
		Mesh::Surface *s = reinterpret_cast<Mesh::Surface *>(in_surface);

		s->version_lock.lock();

		// There will never be more than 3 or 4 versions, so iterating is the fastest way.

		for (uint32_t i = 0; i < s->version_count; i++) {
			if (s->versions[i].input_mask != in_input_mask || s->versions[i].uses_motion_vectors != in_uses_motion_vectors) {
				continue;
			}
			// We have this version, hooray.
			out_vertex_array_gl = s->versions[i].vertex_array;
			s->version_lock.unlock();
			return;
		}

		uint32_t version = s->version_count;
		s->version_count++;
		s->versions = (Mesh::Surface::Version *)heap_realloc(s->versions, sizeof(Mesh::Surface::Version) * s->version_count);

		_mesh_surface_generate_version_for_input_mask(s->versions[version], s, in_input_mask, in_uses_motion_vectors);

		out_vertex_array_gl = s->versions[version].vertex_array;

		s->version_lock.unlock();
	}

	/* MESH INSTANCE API */

	MeshInstance *get_mesh_instance(RID in_rid) { return mesh_instance_owner.get_or_null(in_rid); }
	bool owns_mesh_instance(RID in_rid) { return mesh_instance_owner.owns(in_rid); }

	virtual RID mesh_instance_create(RID in_base) override;
	virtual void mesh_instance_free(RID in_rid) override;
	virtual void mesh_instance_set_skeleton(RID in_mesh_instance, RID in_skeleton) override;
	virtual void mesh_instance_set_blend_shape_weight(RID in_mesh_instance, int in_shape, float in_weight) override;
	virtual void mesh_instance_check_for_update(RID in_mesh_instance) override;
	virtual void mesh_instance_set_canvas_item_transform(RID in_mesh_instance, const Transform2D &in_transform) override;
	virtual void update_mesh_instances() override;

	// TODO: considering hashing versions with multimesh buffer RID.
	// Doing so would allow us to avoid specifying multimesh buffer pointers every frame and may improve performance.
	_FORCE_INLINE_ void mesh_instance_surface_get_vertex_arrays_and_format(RID in_mesh_instance, uint32_t in_surface_index, uint64_t in_input_mask, bool in_uses_motion_vectors, GLuint &out_vertex_array_gl) {
		MeshInstance *mi = mesh_instance_owner.get_or_null(in_mesh_instance);
		RETURN_IF_NULL(mi);
		Mesh *mesh = mi->mesh;
		RETURN_IF_BAD_UNSIGNED_INDEX(in_surface_index, mesh->surface_count);

		MeshInstance::Surface *mis = &mi->surfaces[in_surface_index];
		Mesh::Surface *s = mesh->surfaces[in_surface_index];

		uint32_t current_buffer = mis->current_vertex_buffer;

		// Using the previous buffer is only allowed if the surface was updated this frame and motion vectors are required.
		uint32_t previous_buffer = in_uses_motion_vectors && (RSG::rasterizer->get_frame_number() == mis->last_change) ? mis->prev_vertex_buffer : current_buffer;

		s->version_lock.lock();

		//there will never be more than, at much, 3 or 4 versions, so iterating is the fastest way

		for (uint32_t i = 0; i < mis->version_count; i++) {
			if (mis->versions[i].input_mask != in_input_mask || mis->versions[i].uses_motion_vectors != in_uses_motion_vectors) {
				continue;
			}

			if (mis->versions[i].current_vertex_buffer != current_buffer || mis->versions[i].prev_vertex_buffer != previous_buffer) {
				continue;
			}

			//we have this version, hooray
			out_vertex_array_gl = mis->versions[i].vertex_array;
			s->version_lock.unlock();
			return;
		}

		uint32_t version = mis->version_count;
		mis->version_count++;
		mis->versions = (Mesh::Surface::Version *)heap_realloc(mis->versions, sizeof(Mesh::Surface::Version) * mis->version_count);

		_mesh_surface_generate_version_for_input_mask(mis->versions[version], s, in_input_mask, in_uses_motion_vectors, mis, current_buffer, previous_buffer);

		out_vertex_array_gl = mis->versions[version].vertex_array;

		s->version_lock.unlock();
	}

	/* MULTIMESH API */

	MultiMesh *get_multimesh(RID in_rid) { return multimesh_owner.get_or_null(in_rid); }
	bool owns_multimesh(RID in_rid) { return multimesh_owner.owns(in_rid); }

	virtual RID _multimesh_allocate() override;
	virtual void _multimesh_initialize(RID in_rid) override;
	virtual void _multimesh_free(RID in_rid) override;
	virtual void _multimesh_allocate_data(RID in_multimesh, int in_instances, RenderingSystemEnums::MultimeshTransformFormat in_transform_format, bool in_use_colors = false, bool in_use_custom_data = false, bool in_use_indirect = false) override;
	virtual int _multimesh_get_instance_count(RID in_multimesh) const override;

	virtual void _multimesh_set_mesh(RID in_multimesh, RID in_mesh) override;
	virtual void _multimesh_instance_set_transform(RID in_multimesh, int in_index, const Transform3D &in_transform) override;
	virtual void _multimesh_instance_set_transform_2d(RID in_multimesh, int in_index, const Transform2D &in_transform) override;
	virtual void _multimesh_instance_set_color(RID in_multimesh, int in_index, const Color &in_color) override;
	virtual void _multimesh_instance_set_custom_data(RID in_multimesh, int in_index, const Color &in_color) override;

	virtual RID _multimesh_get_mesh(RID in_multimesh) const override;
	virtual void _multimesh_set_custom_aabb(RID in_multimesh, const AABB &in_aabb_arg) override;
	virtual AABB _multimesh_get_custom_aabb(RID in_multimesh) const override;
	virtual AABB _multimesh_get_aabb(RID in_multimesh) override;

	virtual Transform3D _multimesh_instance_get_transform(RID in_multimesh, int in_index) const override;
	virtual Transform2D _multimesh_instance_get_transform_2d(RID in_multimesh, int in_index) const override;
	virtual Color _multimesh_instance_get_color(RID in_multimesh, int in_index) const override;
	virtual Color _multimesh_instance_get_custom_data(RID in_multimesh, int in_index) const override;
	virtual void _multimesh_set_buffer(RID in_multimesh, const Vector<float> &in_buffer_arg) override;
	virtual RID _multimesh_get_command_buffer_rd_rid(RID in_multimesh) const override;
	virtual RID _multimesh_get_buffer_rd_rid(RID in_multimesh) const override;
	virtual Vector<float> _multimesh_get_buffer(RID in_multimesh) const override;

	virtual void _multimesh_set_visible_instances(RID in_multimesh, int in_visible) override;
	virtual int _multimesh_get_visible_instances(RID in_multimesh) const override;

	virtual MultiMeshInterpolator *_multimesh_get_interpolator(RID in_multimesh) const override;

	void _update_dirty_multimeshes();
	void _update_dirty_multimesh(MultiMesh *in_multimesh, bool in_uses_motion_vectors);

	void multimesh_vertex_attrib_setup(GLuint in_instance_buffer, uint32_t in_stride_arg, bool in_uses_format_2d, bool in_has_color_or_custom_data, int in_attrib_base_index);

	_FORCE_INLINE_ RenderingSystemEnums::MultimeshTransformFormat multimesh_get_transform_format(RID in_multimesh) const {
		MultiMesh *multimesh = multimesh_owner.get_or_null(in_multimesh);
		RETURN_VALUE_IF_NULL(multimesh, RenderingSystemEnums::MULTIMESH_TRANSFORM_3D);
		return multimesh->xform_format;
	}

	_FORCE_INLINE_ bool multimesh_uses_colors(RID in_multimesh) const {
		MultiMesh *multimesh = multimesh_owner.get_or_null(in_multimesh);
		RETURN_VALUE_IF_NULL(multimesh, false);
		return multimesh->uses_colors;
	}

	_FORCE_INLINE_ bool multimesh_uses_custom_data(RID in_multimesh) const {
		MultiMesh *multimesh = multimesh_owner.get_or_null(in_multimesh);
		RETURN_VALUE_IF_NULL(multimesh, false);
		return multimesh->uses_custom_data;
	}

	_FORCE_INLINE_ uint32_t multimesh_get_instances_to_draw(RID in_multimesh) const {
		MultiMesh *multimesh = multimesh_owner.get_or_null(in_multimesh);
		RETURN_VALUE_IF_NULL(multimesh, 0);
		if (multimesh->visible_instances >= 0) {
			return multimesh->visible_instances;
		}
		return multimesh->instances;
	}

	_FORCE_INLINE_ GLuint multimesh_get_gl_buffer(RID in_multimesh) const {
		MultiMesh *multimesh = multimesh_owner.get_or_null(in_multimesh);
		RETURN_VALUE_IF_NULL(multimesh, 0);
		return multimesh->buffer[multimesh->current_buffer];
	}

	_FORCE_INLINE_ GLuint multimesh_get_prev_gl_buffer(RID in_multimesh) const {
		MultiMesh *multimesh = multimesh_owner.get_or_null(in_multimesh);
		return multimesh->buffer[multimesh->prev_buffer];
	}

	_FORCE_INLINE_ uint64_t multimesh_get_last_change(RID in_multimesh) const {
		MultiMesh *multimesh = multimesh_owner.get_or_null(in_multimesh);
		return multimesh->last_change;
	}

	_FORCE_INLINE_ uint32_t multimesh_get_stride(RID in_multimesh) const {
		MultiMesh *multimesh = multimesh_owner.get_or_null(in_multimesh);
		RETURN_VALUE_IF_NULL(multimesh, 0);
		return multimesh->stride_cache;
	}

	_FORCE_INLINE_ uint32_t multimesh_get_color_offset(RID in_multimesh) const {
		MultiMesh *multimesh = multimesh_owner.get_or_null(in_multimesh);
		RETURN_VALUE_IF_NULL(multimesh, 0);
		return multimesh->color_offset_cache;
	}

	_FORCE_INLINE_ uint32_t multimesh_get_custom_data_offset(RID in_multimesh) const {
		MultiMesh *multimesh = multimesh_owner.get_or_null(in_multimesh);
		RETURN_VALUE_IF_NULL(multimesh, 0);
		return multimesh->custom_data_offset_cache;
	}

	/* SKELETON API */

	Skeleton *get_skeleton(RID in_rid) { return skeleton_owner.get_or_null(in_rid); }
	bool owns_skeleton(RID in_rid) { return skeleton_owner.owns(in_rid); }

	virtual RID skeleton_allocate() override;
	virtual void skeleton_initialize(RID in_rid) override;
	virtual void skeleton_free(RID in_rid) override;

	virtual void skeleton_allocate_data(RID in_skeleton, int in_bones, bool in_2d_skeleton = false) override;
	virtual void skeleton_set_base_transform_2d(RID in_skeleton, const Transform2D &in_base_transform) override;
	virtual int skeleton_get_bone_count(RID in_skeleton) const override;
	virtual void skeleton_bone_set_transform(RID in_skeleton, int in_bone, const Transform3D &in_transform) override;
	virtual Transform3D skeleton_bone_get_transform(RID in_skeleton, int in_bone) const override;
	virtual void skeleton_bone_set_transform_2d(RID in_skeleton, int in_bone, const Transform2D &in_transform) override;
	virtual Transform2D skeleton_bone_get_transform_2d(RID in_skeleton, int in_bone) const override;

	virtual void skeleton_update_dependency(RID in_base, DependencyTracker *in_instance) override;

	void _update_dirty_skeletons();

	_FORCE_INLINE_ bool skeleton_is_valid(RID in_skeleton) {
		return skeleton_owner.get_or_null(in_skeleton) != nullptr;
	}
};

} // namespace GLES3

#endif // GLES3_ENABLED
