/**************************************************************************/
/*  raycast_occlusion_cull.cpp                                            */

#include "raycast_occlusion_cull.h"

#include "core/config/engine.h"
#include "core/config/project_settings.h"
#include "core/math/projection.h"
#include "core/object/worker_thread_pool.h"
#include "core/os/os.h"

#ifdef __SSE2__
#include <pmmintrin.h>
#endif

RaycastOcclusionCull *RaycastOcclusionCull::raycast_singleton = nullptr;

void RaycastOcclusionCull::RaycastHZBuffer::clear() {
	HZBuffer::clear();

	if (camera_rays_unaligned_buffer) {
		heap_free(camera_rays_unaligned_buffer);
		camera_rays_unaligned_buffer = nullptr;
		camera_rays = nullptr;
	}
	camera_ray_masks.clear();
	camera_rays_tile_count = 0;
	tile_grid_size = Size2i();
}

void RaycastOcclusionCull::RaycastHZBuffer::resize(const Size2i &in_size_arg) {
	if (in_size_arg == Size2i()) {
		clear();
		return;
	}

	if (!sizes.is_empty() && in_size_arg == sizes[0]) {
		return; // Size didn't change
	}

	HZBuffer::resize(in_size_arg);

	tile_grid_size = Size2i(Math::ceil(in_size_arg.x / (float)TILE_SIZE), Math::ceil(in_size_arg.y / (float)TILE_SIZE));
	camera_rays_tile_count = tile_grid_size.x * tile_grid_size.y;

	if (camera_rays_unaligned_buffer) {
		heap_free(camera_rays_unaligned_buffer);
	}

	const int alignment = 64; // Embree requires ray packets to be 64-aligned
	camera_rays_unaligned_buffer = (uint8_t *)heap_alloc(camera_rays_tile_count * sizeof(CameraRayTile) + alignment);
	camera_rays = (CameraRayTile *)(camera_rays_unaligned_buffer + alignment - (((uint64_t)camera_rays_unaligned_buffer) % alignment));

	camera_ray_masks.resize(camera_rays_tile_count * TILE_RAYS);
	memset(camera_ray_masks.ptr(), ~0, camera_rays_tile_count * TILE_RAYS * sizeof(uint32_t));
}

void RaycastOcclusionCull::RaycastHZBuffer::update_camera_rays(const Transform3D &in_cam_transform, const Vector3 &in_near_bottom_left, const Vector2 &in_near_extents, real_t in_z_far, bool in_cam_orthogonal) {
	CameraRayThreadData td;
	td.thread_count = WorkerThreadPool::get_singleton()->get_thread_count();

	td.z_near = -in_near_bottom_left.z;
	td.z_far = in_z_far * 1.05f;
	td.camera_pos = in_cam_transform.origin;
	td.camera_dir = -in_cam_transform.basis.get_column(2);
	td.camera_orthogonal = in_cam_orthogonal;

	// Calculate the world coordinates of the viewport.
	td.pixel_corner = in_cam_transform.xform(in_near_bottom_left);
	Vector3 top_corner_world = in_cam_transform.xform(in_near_bottom_left + Vector3(0, in_near_extents.y, 0));
	Vector3 right_corner_world = in_cam_transform.xform(in_near_bottom_left + Vector3(in_near_extents.x, 0, 0));

	td.pixel_u_interp = right_corner_world - td.pixel_corner;
	td.pixel_v_interp = top_corner_world - td.pixel_corner;

	debug_tex_range = td.z_far;

	WorkerThreadPool::GroupID group_task = WorkerThreadPool::get_singleton()->add_template_group_task(this, &RaycastHZBuffer::_camera_rays_threaded, &td, td.thread_count, -1, true, CACHED_NAME("RaycastOcclusionCullUpdateCamera"));
	WorkerThreadPool::get_singleton()->wait_for_group_task_completion(group_task);
}

void RaycastOcclusionCull::RaycastHZBuffer::_camera_rays_threaded(uint32_t in_thread, const CameraRayThreadData *in_data_arg) {
	uint32_t total_tiles = camera_rays_tile_count;
	uint32_t total_threads = in_data_arg->thread_count;
	uint32_t from = in_thread * total_tiles / total_threads;
	uint32_t to = (in_thread + 1 == total_threads) ? total_tiles : ((in_thread + 1) * total_tiles / total_threads);
	_generate_camera_rays(in_data_arg, from, to);
}

void RaycastOcclusionCull::RaycastHZBuffer::_generate_camera_rays(const CameraRayThreadData *in_data_arg, int in_from, int in_to) {
	const Size2i &buffer_size = sizes[0];

	for (int i = in_from; i < in_to; i++) {
		CameraRayTile &tile = camera_rays[i];
		int tile_x = (i % tile_grid_size.x) * TILE_SIZE;
		int tile_y = (i / tile_grid_size.x) * TILE_SIZE;

		for (int j = 0; j < TILE_RAYS; j++) {
			int x = tile_x + j % TILE_SIZE;
			int y = tile_y + j / TILE_SIZE;

			float u = (float(x) + 0.5f) / buffer_size.x;
			float v = (float(y) + 0.5f) / buffer_size.y;
			Vector3 pixel_pos = in_data_arg->pixel_corner + u * in_data_arg->pixel_u_interp + v * in_data_arg->pixel_v_interp;

			tile.ray.tnear[j] = in_data_arg->z_near;

			Vector3 dir;
			if (in_data_arg->camera_orthogonal) {
				dir = in_data_arg->camera_dir;
				tile.ray.org_x[j] = pixel_pos.x - dir.x * in_data_arg->z_near;
				tile.ray.org_y[j] = pixel_pos.y - dir.y * in_data_arg->z_near;
				tile.ray.org_z[j] = pixel_pos.z - dir.z * in_data_arg->z_near;
			} else {
				dir = (pixel_pos - in_data_arg->camera_pos).normalized();
				tile.ray.org_x[j] = in_data_arg->camera_pos.x;
				tile.ray.org_y[j] = in_data_arg->camera_pos.y;
				tile.ray.org_z[j] = in_data_arg->camera_pos.z;
				tile.ray.tnear[j] /= dir.dot(in_data_arg->camera_dir);
			}

			tile.ray.dir_x[j] = dir.x;
			tile.ray.dir_y[j] = dir.y;
			tile.ray.dir_z[j] = dir.z;

			tile.ray.tfar[j] = in_data_arg->z_far;
			tile.ray.time[j] = 0.0f;

			tile.ray.flags[j] = 0;
			tile.ray.mask[j] = ~0U;
			tile.hit.geomID[j] = RTC_INVALID_GEOMETRY_ID;
		}
	}
}

void RaycastOcclusionCull::RaycastHZBuffer::sort_rays(const Vector3 &in_camera_dir, bool in_orthogonal) {
	RETURN_IF(is_empty());

	Size2i buffer_size = sizes[0];
	for (int i = 0; i < tile_grid_size.y; i++) {
		for (int j = 0; j < tile_grid_size.x; j++) {
			for (int tile_i = 0; tile_i < TILE_SIZE; tile_i++) {
				for (int tile_j = 0; tile_j < TILE_SIZE; tile_j++) {
					int x = j * TILE_SIZE + tile_j;
					int y = i * TILE_SIZE + tile_i;
					if (x >= buffer_size.x || y >= buffer_size.y) {
						continue;
					}
					int k = tile_i * TILE_SIZE + tile_j;
					int tile_index = i * tile_grid_size.x + j;

					mips[0][y * buffer_size.x + x] = camera_rays[tile_index].ray.tfar[k];
				}
			}
		}
	}
}

RaycastOcclusionCull::RaycastHZBuffer::~RaycastHZBuffer() {
	if (camera_rays_unaligned_buffer) {
		heap_free(camera_rays_unaligned_buffer);
	}
}

////////////////////////////////////////////////////////

bool RaycastOcclusionCull::is_occluder(RID in_rid) {
	return occluder_owner.owns(in_rid);
}

RID RaycastOcclusionCull::occluder_allocate() {
	return occluder_owner.allocate_rid();
}

void RaycastOcclusionCull::occluder_initialize(RID in_occluder) {
	Occluder *occluder = heap_new(Occluder);
	occluder_owner.initialize_rid(in_occluder, occluder);
}

void RaycastOcclusionCull::occluder_set_mesh(RID in_occluder, const PackedVector3Array &in_vertices, const PackedInt32Array &in_indices_arg) {
	Occluder *occluder = occluder_owner.get_or_null(in_occluder);
	RETURN_IF_NULL(occluder);

	occluder->vertices = in_vertices;
	occluder->indices = in_indices_arg;

	for (const InstanceID &E : occluder->users) {
		RID scenario_rid = E.scenario;
		RID instance_rid = E.instance;
		CONTINUE_IF(!scenarios.has(scenario_rid));
		Scenario &scenario = scenarios[scenario_rid];
		CONTINUE_IF(!scenario.instances.has(instance_rid));

		if (!scenario.dirty_instances.has(instance_rid)) {
			scenario.dirty_instances.insert(instance_rid);
			scenario.dirty_instances_array.push_back(instance_rid);
		}
	}
}

void RaycastOcclusionCull::free_occluder(RID in_occluder) {
	Occluder *occluder = occluder_owner.get_or_null(in_occluder);
	RETURN_IF_NULL(occluder);
	heap_delete(occluder);
	occluder_owner.free(in_occluder);
}

////////////////////////////////////////////////////////

void RaycastOcclusionCull::add_scenario(RID in_scenario) {
	RETURN_IF(scenarios.has(in_scenario));
	scenarios[in_scenario] = Scenario();
}

void RaycastOcclusionCull::remove_scenario(RID in_scenario) {
	Scenario *scenario = scenarios.getptr(in_scenario);
	RETURN_IF_NULL(scenario);
	scenario->free();
	scenarios.erase(in_scenario);
}

void RaycastOcclusionCull::scenario_set_instance(RID in_scenario, RID in_instance, RID in_occluder, const Transform3D &in_xform, bool in_enabled) {
	RETURN_IF(!scenarios.has(in_scenario));
	Scenario &scenario = scenarios[in_scenario];

	if (!scenario.instances.has(in_instance)) {
		scenario.instances[in_instance] = OccluderInstance();
	}

	OccluderInstance &instance = scenario.instances[in_instance];

	bool changed = false;

	if (instance.removed) {
		instance.removed = false;
		scenario.removed_instances.erase(in_instance);
		changed = true; // It was removed and re-added, we might have missed some changes
	}

	if (instance.occluder != in_occluder) {
		Occluder *old_occluder = occluder_owner.get_or_null(instance.occluder);
		if (old_occluder) {
			old_occluder->users.erase(InstanceID(in_scenario, in_instance));
		}

		instance.occluder = in_occluder;

		if (in_occluder.is_valid()) {
			Occluder *occluder = occluder_owner.get_or_null(in_occluder);
			RETURN_IF_NULL(occluder);
			occluder->users.insert(InstanceID(in_scenario, in_instance));
		}
		changed = true;
	}

	if (instance.xform != in_xform) {
		scenario.instances[in_instance].xform = in_xform;
		changed = true;
	}

	if (instance.enabled != in_enabled) {
		instance.enabled = in_enabled;
		scenario.dirty = true; // The scenario needs a scene re-build, but the instance doesn't need update
	}

	if (changed && !scenario.dirty_instances.has(in_instance)) {
		scenario.dirty_instances.insert(in_instance);
		scenario.dirty_instances_array.push_back(in_instance);
		scenario.dirty = true;
	}
}

void RaycastOcclusionCull::scenario_remove_instance(RID in_scenario, RID in_instance) {
	RETURN_IF(!scenarios.has(in_scenario));
	Scenario &scenario = scenarios[in_scenario];

	if (scenario.instances.has(in_instance)) {
		OccluderInstance &instance = scenario.instances[in_instance];

		if (!instance.removed) {
			Occluder *occluder = occluder_owner.get_or_null(instance.occluder);
			if (occluder) {
				occluder->users.erase(InstanceID(in_scenario, in_instance));
			}

			scenario.removed_instances.push_back(in_instance);
			instance.removed = true;
		}
	}
}

void RaycastOcclusionCull::Scenario::_update_dirty_instance_thread(int in_idx_arg, RID *in_instances) {
	_update_dirty_instance(in_idx_arg, in_instances);
}

void RaycastOcclusionCull::Scenario::_update_dirty_instance(int in_idx_arg, RID *in_instances) {
	OccluderInstance *occ_inst = instances.getptr(in_instances[in_idx_arg]);

	if (!occ_inst) {
		return;
	}

	Occluder *occ = raycast_singleton->occluder_owner.get_or_null(occ_inst->occluder);

	if (!occ) {
		return;
	}

	int vertices_size = occ->vertices.size();

	// Embree requires the last element to be readable by a 16-byte SSE load instruction, so we add padding to be safe.
	occ_inst->xformed_vertices.resize(3 * vertices_size + 3);

	const Vector3 *read_ptr = occ->vertices.ptr();
	float *write_ptr = occ_inst->xformed_vertices.ptr();

	if (vertices_size > 1024) {
		TransformThreadData td;
		td.xform = occ_inst->xform;
		td.read = read_ptr;
		td.write = write_ptr;
		td.vertex_count = vertices_size;
		td.thread_count = WorkerThreadPool::get_singleton()->get_thread_count();
		WorkerThreadPool::GroupID group_task = WorkerThreadPool::get_singleton()->add_template_group_task(this, &Scenario::_transform_vertices_thread, &td, td.thread_count, -1, true, CACHED_NAME("RaycastOcclusionCull"));
		WorkerThreadPool::get_singleton()->wait_for_group_task_completion(group_task);

	} else {
		_transform_vertices_range(read_ptr, write_ptr, occ_inst->xform, 0, vertices_size);
	}

	occ_inst->indices.resize(occ->indices.size());
	memcpy(occ_inst->indices.ptr(), occ->indices.ptr(), occ->indices.size() * sizeof(int32_t));
}

void RaycastOcclusionCull::Scenario::_transform_vertices_thread(uint32_t in_thread, TransformThreadData *in_data_arg) {
	uint32_t vertex_total = in_data_arg->vertex_count;
	uint32_t total_threads = in_data_arg->thread_count;
	uint32_t from = in_thread * vertex_total / total_threads;
	uint32_t to = (in_thread + 1 == total_threads) ? vertex_total : ((in_thread + 1) * vertex_total / total_threads);
	_transform_vertices_range(in_data_arg->read, in_data_arg->write, in_data_arg->xform, from, to);
}

void RaycastOcclusionCull::Scenario::_transform_vertices_range(const Vector3 *in_read, float *in_write, const Transform3D &in_xform, int in_from, int in_to) {
	float *floats_w = in_write + 3 * in_from;
	for (int i = in_from; i < in_to; i++) {
		const Vector3 p = in_xform.xform(in_read[i]);
		floats_w[0] = p.x;
		floats_w[1] = p.y;
		floats_w[2] = p.z;
		floats_w += 3;
	}
}

void RaycastOcclusionCull::Scenario::free() {
	if (commit_thread) {
		if (commit_thread->is_started()) {
			commit_thread->wait_to_finish();
		}
		heap_delete(commit_thread);
		commit_thread = nullptr;
	}

	for (int i = 0; i < 2; i++) {
		if (ebr_scene[i]) {
			rtcReleaseScene(ebr_scene[i]);
			ebr_scene[i] = nullptr;
		}
	}
}

void RaycastOcclusionCull::Scenario::_commit_scene(void *in_ud) {
	Scenario *scenario = (Scenario *)in_ud;
	int commit_idx = 1 - (scenario->current_scene_idx);
	rtcCommitScene(scenario->ebr_scene[commit_idx]);
	scenario->commit_done = true;
}

void RaycastOcclusionCull::Scenario::update() {
	RETURN_IF_NULL(singleton);

	if (commit_thread == nullptr) {
		commit_thread = heap_new(Thread);
	}

	if (commit_thread->is_started()) {
		if (commit_done) {
			commit_thread->wait_to_finish();
			current_scene_idx = 1 - current_scene_idx;
		} else {
			return;
		}
	}

	if (!dirty && removed_instances.is_empty() && dirty_instances_array.is_empty()) {
		return;
	}

	for (const RID &scenario : removed_instances) {
		instances.erase(scenario);
	}

	if (dirty_instances_array.size() / WorkerThreadPool::get_singleton()->get_thread_count() > 128) {
		// Lots of instances, use per-instance threading
		WorkerThreadPool::GroupID group_task = WorkerThreadPool::get_singleton()->add_template_group_task(this, &Scenario::_update_dirty_instance_thread, dirty_instances_array.ptr(), dirty_instances_array.size(), -1, true, CACHED_NAME("RaycastOcclusionCullUpdate"));
		WorkerThreadPool::get_singleton()->wait_for_group_task_completion(group_task);

	} else {
		// Few instances, use threading on the vertex transforms
		for (unsigned int i = 0; i < dirty_instances_array.size(); i++) {
			_update_dirty_instance(i, dirty_instances_array.ptr());
		}
	}

	dirty_instances.clear();
	dirty_instances_array.clear();
	removed_instances.clear();

	if (raycast_singleton->ebr_device == nullptr) {
		raycast_singleton->_init_embree();
	}

	int next_scene_idx = 1 - current_scene_idx;
	RTCScene &next_scene = ebr_scene[next_scene_idx];

	if (next_scene) {
		rtcReleaseScene(next_scene);
	}

	next_scene = rtcNewScene(raycast_singleton->ebr_device);
	rtcSetSceneBuildQuality(next_scene, RTCBuildQuality(raycast_singleton->build_quality));

	for (const KeyValue<RID, OccluderInstance> &E : instances) {
		const OccluderInstance *occ_inst = &E.value;
		const Occluder *occ = raycast_singleton->occluder_owner.get_or_null(occ_inst->occluder);

		if (!occ || !occ_inst->enabled) {
			continue;
		}

		RTCGeometry geom = rtcNewGeometry(raycast_singleton->ebr_device, RTC_GEOMETRY_TYPE_TRIANGLE);
		rtcSetSharedGeometryBuffer(geom, RTC_BUFFER_TYPE_VERTEX, 0, RTC_FORMAT_FLOAT3, occ_inst->xformed_vertices.ptr(), 0, sizeof(float) * 3, occ_inst->xformed_vertices.size() / 3);
		rtcSetSharedGeometryBuffer(geom, RTC_BUFFER_TYPE_INDEX, 0, RTC_FORMAT_UINT3, occ_inst->indices.ptr(), 0, sizeof(uint32_t) * 3, occ_inst->indices.size() / 3);
		rtcCommitGeometry(geom);
		rtcAttachGeometry(next_scene, geom);
		rtcReleaseGeometry(geom);
	}

	dirty = false;
	commit_done = false;
	commit_thread->start(&Scenario::_commit_scene, this);
}

void RaycastOcclusionCull::Scenario::_raycast(uint32_t in_idx_arg, const RaycastThreadData *in_raycast_data) const {
	RTCRayQueryContext context;
	rtcInitRayQueryContext(&context);
	RTCIntersectArguments args;
	rtcInitIntersectArguments(&args);
	args.flags = RTC_RAY_QUERY_FLAG_COHERENT;
	args.context = &context;
	// A 512 bit kernel loads the mask with an aligned load, and the shared mask buffer only has 4 byte alignment.
	alignas(64) int valid[TILE_RAYS];
	memcpy(valid, &in_raycast_data->masks[in_idx_arg * TILE_RAYS], sizeof(valid));
	rtcIntersect16(valid, ebr_scene[current_scene_idx], &in_raycast_data->rays[in_idx_arg], &args);
}

void RaycastOcclusionCull::Scenario::raycast(CameraRayTile *out_rays, const uint32_t *in_valid_masks, uint32_t in_tile_count) const {
	RETURN_IF_NULL(singleton);
	if (raycast_singleton->ebr_device == nullptr) {
		return; // Embree is initialized on demand when there is some scenario with occluders in it.
	}

	if (ebr_scene[current_scene_idx] == nullptr) {
		return;
	}

	RaycastThreadData td;
	td.rays = out_rays;
	td.masks = in_valid_masks;

	WorkerThreadPool::GroupID group_task = WorkerThreadPool::get_singleton()->add_template_group_task(this, &Scenario::_raycast, &td, in_tile_count, -1, true, CACHED_NAME("RaycastOcclusionCullRaycast"));
	WorkerThreadPool::get_singleton()->wait_for_group_task_completion(group_task);
}

////////////////////////////////////////////////////////

void RaycastOcclusionCull::add_buffer(RID in_buffer_arg) {
	RETURN_IF(buffers.has(in_buffer_arg));
	buffers[in_buffer_arg] = RaycastHZBuffer();
}

void RaycastOcclusionCull::remove_buffer(RID in_buffer_arg) {
	RETURN_IF(!buffers.has(in_buffer_arg));
	buffers.erase(in_buffer_arg);
}

void RaycastOcclusionCull::buffer_set_scenario(RID in_buffer_arg, RID in_scenario) {
	RETURN_IF(!buffers.has(in_buffer_arg));
	RETURN_IF(in_scenario.is_valid() && !scenarios.has(in_scenario));
	buffers[in_buffer_arg].scenario_rid = in_scenario;
}

void RaycastOcclusionCull::buffer_set_size(RID in_buffer_arg, const Vector2i &in_size_arg) {
	RETURN_IF(!buffers.has(in_buffer_arg));
	buffers[in_buffer_arg].resize(in_size_arg);
}

Vector2 RaycastOcclusionCull::_get_jitter(const Rect2 &in_viewport_rect, const Size2i &in_buffer_size) {
	if (!_jitter_enabled) {
		return Vector2();
	}

	// Prevent divide by zero when using NULL viewport.
	if ((in_buffer_size.x <= 0) || (in_buffer_size.y <= 0)) {
		return Vector2();
	}

	int32_t frame = Engine::get_singleton()->get_frames_drawn();
	frame %= 9;

	Vector2 jitter;

	switch (frame) {
		default:
			break;
		case 1: {
			jitter = Vector2(-1, -1);
		} break;
		case 2: {
			jitter = Vector2(1, -1);
		} break;
		case 3: {
			jitter = Vector2(-1, 1);
		} break;
		case 4: {
			jitter = Vector2(1, 1);
		} break;
		case 5: {
			jitter = Vector2(-0.5f, -0.5f);
		} break;
		case 6: {
			jitter = Vector2(0.5f, -0.5f);
		} break;
		case 7: {
			jitter = Vector2(-0.5f, 0.5f);
		} break;
		case 8: {
			jitter = Vector2(0.5f, 0.5f);
		} break;
	}
	Vector2 half_extents = in_viewport_rect.get_size() * 0.5;
	jitter *= Vector2(half_extents.x / (float)in_buffer_size.x, half_extents.y / (float)in_buffer_size.y);

	// The multiplier here determines the jitter magnitude in pixels.
	// It seems like a value of 0.66 matches well the above jittering pattern as it generates subpixel samples at 0, 1/3 and 2/3
	// Higher magnitude gives fewer false hidden, but more false shown.
	// False hidden is obvious to viewer, false shown is not.
	// False shown can lower percentage that are occluded, and therefore performance.
	jitter *= 0.66f;

	return jitter;
}

Rect2 _get_viewport_rect(const Projection &in_cam_projection) {
	// NOTE: This assumes a rectangular projection plane, i.e. that:
	// - the matrix is a projection across z-axis (i.e. is invertible and columns[0][1], [0][3], [1][0] and [1][3] == 0)
	// - the projection plane is rectangular (i.e. columns[0][2] and [1][2] == 0 if columns[2][3] != 0)
	Size2 half_extents = in_cam_projection.get_viewport_half_extents();
	Point2 bottom_left = -half_extents * Vector2(in_cam_projection.columns[3][0] * in_cam_projection.columns[3][3] + in_cam_projection.columns[2][0] * in_cam_projection.columns[2][3] + 1, in_cam_projection.columns[3][1] * in_cam_projection.columns[3][3] + in_cam_projection.columns[2][1] * in_cam_projection.columns[2][3] + 1);
	return Rect2(bottom_left, 2 * half_extents);
}

void RaycastOcclusionCull::buffer_update(RID in_buffer_arg, const Transform3D &in_cam_transform, const Projection &in_cam_projection, bool in_cam_orthogonal) {
	if (!buffers.has(in_buffer_arg)) {
		return;
	}

	RaycastHZBuffer &buffer = buffers[in_buffer_arg];

	if (buffer.is_empty() || !scenarios.has(buffer.scenario_rid)) {
		return;
	}

	Scenario &scenario = scenarios[buffer.scenario_rid];
	scenario.update();

	Rect2 vp_rect = _get_viewport_rect(in_cam_projection);
	Vector2 bottom_left = vp_rect.position;
	bottom_left += _get_jitter(vp_rect, buffer.get_occlusion_buffer_size());
	Vector3 near_bottom_left = Vector3(bottom_left.x, bottom_left.y, -in_cam_projection.get_z_near());

	buffer.update_camera_rays(in_cam_transform, near_bottom_left, vp_rect.get_size(), in_cam_projection.get_z_far(), in_cam_orthogonal);

	scenario.raycast(buffer.camera_rays, buffer.camera_ray_masks.ptr(), buffer.camera_rays_tile_count);
	buffer.sort_rays(-in_cam_transform.basis.get_column(2), in_cam_orthogonal);
	buffer.update_mips();
}

RaycastOcclusionCull::HZBuffer *RaycastOcclusionCull::buffer_get_ptr(RID in_buffer_arg) {
	if (!buffers.has(in_buffer_arg)) {
		return nullptr;
	}
	return &buffers[in_buffer_arg];
}

RID RaycastOcclusionCull::buffer_get_debug_texture(RID in_buffer_arg) {
	RETURN_VALUE_IF(!buffers.has(in_buffer_arg), RID());
	return buffers[in_buffer_arg].get_debug_texture();
}

////////////////////////////////////////////////////////

void RaycastOcclusionCull::set_build_quality(RenderingSystemEnums::ViewportOcclusionCullingBuildQuality in_quality) {
	if (build_quality == in_quality) {
		return;
	}

	build_quality = in_quality;

	for (KeyValue<RID, Scenario> &K : scenarios) {
		K.value.dirty = true;
	}
}

void RaycastOcclusionCull::_init_embree() {
#ifdef __SSE2__
	_MM_SET_FLUSH_ZERO_MODE(_MM_FLUSH_ZERO_ON);
	_MM_SET_DENORMALS_ZERO_MODE(_MM_DENORMALS_ZERO_ON);
#endif

	String settings = vformat("threads=%d", MAX(1, OS::get_singleton()->get_processor_count() - 2));
	ebr_device = rtcNewDevice(settings.utf8().ptr());
}

RaycastOcclusionCull::RaycastOcclusionCull() {
	raycast_singleton = this;
	int default_quality = GET_PROJECT_SETTING("rendering/occlusion_culling/bvh_build_quality");
	_jitter_enabled = GET_PROJECT_SETTING("rendering/occlusion_culling/jitter_projection");
	build_quality = RenderingSystemEnums::ViewportOcclusionCullingBuildQuality(default_quality);
}

RaycastOcclusionCull::~RaycastOcclusionCull() {
	for (KeyValue<RID, Scenario> &K : scenarios) {
		K.value.free();
	}

	if (ebr_device != nullptr) {
		rtcReleaseDevice(ebr_device);
	}

	raycast_singleton = nullptr;
}
