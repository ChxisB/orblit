/**************************************************************************/
/*  raycast_occlusion_cull.h                                              */

#pragma once

#include "core/containers/hash_set.h"
#include "core/containers/local_vector.h"
#include "core/containers/rid_owner.h"
#include "systems/rendering/renderer_scene_occlusion_cull.h"

#include <embree4/rtcore.h>

struct Projection;

class RaycastOcclusionCull : public RendererSceneOcclusionCull {
	typedef RTCRayHit16 CameraRayTile;

public:
	class RaycastHZBuffer : public HZBuffer {
	private:
		Size2i tile_grid_size;

		struct CameraRayThreadData {
			int thread_count;
			float z_near;
			float z_far;
			Vector3 camera_dir;
			Vector3 camera_pos;
			Vector3 pixel_corner;
			Vector3 pixel_u_interp;
			Vector3 pixel_v_interp;
			bool camera_orthogonal;
			Size2i buffer_size;
		};

		void _camera_rays_threaded(uint32_t in_thread, const CameraRayThreadData *in_data_arg);
		void _generate_camera_rays(const CameraRayThreadData *in_data_arg, int in_from, int in_to);

	public:
		unsigned int camera_rays_tile_count = 0;
		uint8_t *camera_rays_unaligned_buffer = nullptr;
		CameraRayTile *camera_rays = nullptr;
		LocalVector<uint32_t> camera_ray_masks;
		RID scenario_rid;

		virtual void clear() override;
		virtual void resize(const Size2i &in_size_arg) override;
		void sort_rays(const Vector3 &in_camera_dir, bool in_orthogonal);
		void update_camera_rays(const Transform3D &in_cam_transform, const Vector3 &in_near_bottom_left, const Vector2 &in_near_extents, real_t in_z_far, bool in_cam_orthogonal);

		~RaycastHZBuffer();
	};

private:
	struct InstanceID {
		RID scenario;
		RID instance;

		static uint32_t hash(const InstanceID &in_ins) {
			uint32_t h = hash_murmur3_one_64(in_ins.scenario.get_id());
			return hash_fmix32(hash_murmur3_one_64(in_ins.instance.get_id(), h));
		}
		bool operator==(const InstanceID &rhs) const {
			return instance == rhs.instance && rhs.scenario == scenario;
			;
		}

		InstanceID() {}
		InstanceID(RID s, RID i) :
				scenario(s), instance(i) {}
	};

	struct Occluder {
		PackedVector3Array vertices;
		PackedInt32Array indices;
		HashSet<InstanceID, InstanceID> users;
	};

	struct OccluderInstance {
		RID occluder;
		LocalVector<uint32_t> indices;
		LocalVector<float> xformed_vertices;
		Transform3D xform;
		bool enabled = true;
		bool removed = false;
	};

	struct Scenario {
		struct RaycastThreadData {
			CameraRayTile *rays = nullptr;
			const uint32_t *masks;
		};

		struct TransformThreadData {
			uint32_t thread_count;
			uint32_t vertex_count;
			Transform3D xform;
			const Vector3 *read;
			float *write = nullptr;
		};

		Thread *commit_thread = nullptr;
		bool commit_done = true;
		bool dirty = false;

		RTCScene ebr_scene[2] = { nullptr, nullptr };
		int current_scene_idx = 0;

		HashMap<RID, OccluderInstance> instances;
		HashSet<RID> dirty_instances; // To avoid duplicates
		LocalVector<RID> dirty_instances_array; // To iterate and split into threads
		LocalVector<RID> removed_instances;

		void _update_dirty_instance_thread(int in_idx_arg, RID *in_instances);
		void _update_dirty_instance(int in_idx_arg, RID *in_instances);
		void _transform_vertices_thread(uint32_t in_thread, TransformThreadData *in_data_arg);
		void _transform_vertices_range(const Vector3 *in_read, float *in_write, const Transform3D &in_xform, int in_from, int in_to);
		static void _commit_scene(void *in_ud);
		void free();
		void update();

		void _raycast(uint32_t in_thread, const RaycastThreadData *in_raycast_data) const;
		void raycast(CameraRayTile *out_rays, const uint32_t *in_valid_masks, uint32_t in_tile_count) const;
	};

	static RaycastOcclusionCull *raycast_singleton;

	static const int TILE_SIZE = 4;
	static const int TILE_RAYS = TILE_SIZE * TILE_SIZE;

	RTCDevice ebr_device = nullptr;
	RID_PtrOwner<Occluder> occluder_owner;
	HashMap<RID, Scenario> scenarios;
	HashMap<RID, RaycastHZBuffer> buffers;
	RenderingSystemEnums::ViewportOcclusionCullingBuildQuality build_quality;
	bool _jitter_enabled = false;

	void _init_embree();
	Vector2 _get_jitter(const Rect2 &in_viewport_rect, const Size2i &in_buffer_size);

public:
	virtual bool is_occluder(RID in_rid) override;
	virtual RID occluder_allocate() override;
	virtual void occluder_initialize(RID in_occluder) override;
	virtual void occluder_set_mesh(RID in_occluder, const PackedVector3Array &in_vertices, const PackedInt32Array &in_indices_arg) override;
	virtual void free_occluder(RID in_occluder) override;

	virtual void add_scenario(RID in_scenario) override;
	virtual void remove_scenario(RID in_scenario) override;
	virtual void scenario_set_instance(RID in_scenario, RID in_instance, RID in_occluder, const Transform3D &in_xform, bool in_enabled) override;
	virtual void scenario_remove_instance(RID in_scenario, RID in_instance) override;

	virtual void add_buffer(RID in_buffer_arg) override;
	virtual void remove_buffer(RID in_buffer_arg) override;
	virtual HZBuffer *buffer_get_ptr(RID in_buffer_arg) override;
	virtual void buffer_set_scenario(RID in_buffer_arg, RID in_scenario) override;
	virtual void buffer_set_size(RID in_buffer_arg, const Vector2i &in_size_arg) override;
	virtual void buffer_update(RID in_buffer_arg, const Transform3D &in_cam_transform, const Projection &in_cam_projection, bool in_cam_orthogonal) override;

	virtual RID buffer_get_debug_texture(RID in_buffer_arg) override;

	virtual void set_build_quality(RenderingSystemEnums::ViewportOcclusionCullingBuildQuality in_quality) override;

	RaycastOcclusionCull();
	~RaycastOcclusionCull();
};
