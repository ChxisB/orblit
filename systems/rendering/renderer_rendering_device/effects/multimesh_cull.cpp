/**************************************************************************/
/*  multimesh_cull.cpp                                                    */

#include "multimesh_cull.h"

#include "core/config/project_settings.h"
#include "systems/rendering/renderer_rendering_device/storage_rendering_device/mesh_storage.h"

namespace RendererRD {

static constexpr uint32_t BLOCK_SIZE = 64;
static constexpr uint32_t THREADS = 64;

MultiMeshCull::MultiMeshCull() {
	Vector<String> modes;
	modes.push_back("");
	shader.initialize(modes);
	shader_version = shader.version_create();
	pipeline = RenderingDevice::get_singleton()->compute_pipeline_create(shader.version_get_shader(shader_version, 0));
}

MultiMeshCull::~MultiMeshCull() {
	shader.version_free(shader_version);
}

MultiMeshCull *MultiMeshCull::create_if_enabled() {
#ifndef REAL_T_IS_DOUBLE
	// The shader works in single precision, so it cannot cull a double build.
	if (GET_PROJECT_SETTING("rendering/culling/gpu_multimesh_culling")) {
		return heap_new(MultiMeshCull);
	}
#endif
	return nullptr;
}

MultiMeshCull::Request MultiMeshCull::request_for(RID p_multimesh) {
	MeshStorage *mesh_storage = MeshStorage::get_singleton();
	const RID mesh = mesh_storage->_multimesh_get_mesh(p_multimesh);
	uint32_t previous_offset = 0;

	Request request;
	mesh_storage->_multimesh_get_motion_vectors_offsets(p_multimesh, request.first_instance, previous_offset);
	request.source = mesh_storage->_multimesh_get_buffer_rd_rid(p_multimesh);
	// One draw for the surface and one for its shadow surface.
	request.command_count = mesh_storage->mesh_get_surface_count(mesh) * 2;
	request.stride = 3 + uint32_t(mesh_storage->multimesh_uses_colors(p_multimesh)) + uint32_t(mesh_storage->multimesh_uses_custom_data(p_multimesh));
	request.mesh_aabb = mesh_storage->mesh_get_aabb(mesh);
	return request;
}

void MultiMeshCull::free_views(Views *p_views) {
	if (!p_views) {
		return;
	}
	for (View &view : p_views->views) {
		_free_view(view);
	}
	heap_delete(p_views);
}

void MultiMeshCull::_free_view(View &p_view) {
	// Freeing a buffer frees the uniform sets that read it.
	for (RID buffer : { p_view.params, p_view.blocks, p_view.visible, p_view.commands }) {
		if (buffer.is_valid()) {
			RenderingDevice::get_singleton()->free_rid(buffer);
		}
	}
	p_view = View();
}

static RID _storage_buffer_set(const RID *p_buffers, uint32_t p_count, RID p_shader, uint32_t p_set) {
	Vector<RenderingDevice::Uniform> uniforms;
	for (uint32_t i = 0; i < p_count; i++) {
		uniforms.push_back(RenderingDevice::Uniform(RenderingDevice::UNIFORM_TYPE_STORAGE_BUFFER, i, p_buffers[i]));
	}
	return RenderingDevice::get_singleton()->uniform_set_create(uniforms, p_shader, p_set);
}

void MultiMeshCull::_fit_view(View &p_view, const Request &p_request) {
	if (p_view.source == p_request.source && p_view.capacity >= p_request.instance_count && p_view.command_data.size() == p_request.command_count * COMMAND_WORDS) {
		return;
	}

	_free_view(p_view);
	RenderingDevice *rd = RenderingDevice::get_singleton();
	p_view.source = p_request.source;
	p_view.capacity = p_request.instance_count;
	p_view.command_data.resize(p_request.command_count * COMMAND_WORDS);

	p_view.params = rd->storage_buffer_create(sizeof(Params));
	p_view.blocks = rd->storage_buffer_create((p_view.capacity + BLOCK_SIZE - 1) / BLOCK_SIZE * sizeof(uint32_t) * 4);
	p_view.visible = rd->storage_buffer_create(p_view.capacity * sizeof(uint32_t));
	p_view.commands = rd->storage_buffer_create(p_view.command_data.size() * sizeof(uint32_t), Vector<uint8_t>(), RenderingDevice::STORAGE_BUFFER_USAGE_DISPATCH_INDIRECT);

	const RID cull_buffers[] = { p_view.source, p_view.params, p_view.blocks, p_view.visible, p_view.commands };
	p_view.cull_set = _storage_buffer_set(cull_buffers, 5, shader.version_get_shader(shader_version, 0), 0);
	const RID draw_buffers[] = { p_view.source, p_view.visible };
	p_view.draw_set = _storage_buffer_set(draw_buffers, 2, p_request.draw_shader, p_request.draw_set_index);
}

MultiMeshCull::Params MultiMeshCull::_pack_params(const Request &p_request) {
	Params params = {};
	for (uint32_t i = 0; i < p_request.plane_count; i++) {
		const Plane &plane = p_request.planes[i];
		params.planes[i][0] = plane.normal.x;
		params.planes[i][1] = plane.normal.y;
		params.planes[i][2] = plane.normal.z;
		params.planes[i][3] = plane.d;
	}
	for (int row = 0; row < 3; row++) {
		params.model[row][0] = p_request.transform.basis.rows[row].x;
		params.model[row][1] = p_request.transform.basis.rows[row].y;
		params.model[row][2] = p_request.transform.basis.rows[row].z;
		params.model[row][3] = p_request.transform.origin[row];
	}

	const Vector3 center = p_request.mesh_aabb.get_center();
	params.sphere[0] = center.x;
	params.sphere[1] = center.y;
	params.sphere[2] = center.z;
	params.sphere[3] = p_request.mesh_aabb.size.length() * 0.5f;

	params.margin = p_request.margin;
	params.plane_count = p_request.plane_count;
	params.instance_count = p_request.instance_count;
	params.stride = p_request.stride;
	params.first_instance = p_request.first_instance;
	params.command_count = p_request.command_count;
	return params;
}

void MultiMeshCull::queue(View &p_view, const Request &p_request) {
	_fit_view(p_view, p_request);
	p_view.run = next_run;
	memset(p_view.command_data.ptr(), 0, p_view.command_data.size() * sizeof(uint32_t));
	jobs.push_back({ &p_view, _pack_params(p_request) });
}

void MultiMeshCull::_dispatch_pass(RenderingDevice::ComputeListID p_list, Pass p_pass) const {
	RenderingDevice *rd = RenderingDevice::get_singleton();
	for (const Job &job : jobs) {
		const uint32_t push_constant[4] = { uint32_t(p_pass), 0, 0, 0 };
		const uint32_t blocks = (job.params.instance_count + BLOCK_SIZE - 1) / BLOCK_SIZE;
		rd->compute_list_bind_uniform_set(p_list, job.view->cull_set, 0);
		rd->compute_list_set_push_constant(p_list, push_constant, sizeof(push_constant));
		rd->compute_list_dispatch(p_list, p_pass == PASS_SCAN ? 1 : (blocks + THREADS - 1) / THREADS, 1, 1);
	}
}

uint64_t MultiMeshCull::dispatch() {
	if (jobs.is_empty()) {
		return 0;
	}

	RenderingDevice *rd = RenderingDevice::get_singleton();
	for (const Job &job : jobs) {
		rd->buffer_update(job.view->params, 0, sizeof(Params), &job.params);
		rd->buffer_update(job.view->commands, 0, job.view->command_data.size() * sizeof(uint32_t), job.view->command_data.ptr());
	}

	RenderingDevice::ComputeListID list = rd->compute_list_begin();
	rd->compute_list_bind_compute_pipeline(list, pipeline);
	_dispatch_pass(list, PASS_COUNT);
	rd->compute_list_add_barrier(list);
	_dispatch_pass(list, PASS_SCAN);
	rd->compute_list_add_barrier(list);
	_dispatch_pass(list, PASS_WRITE);
	rd->compute_list_end();

	if (next_run == 1) {
		print_verbose("Culling multimeshes on the GPU.");
	}
	jobs.clear();
	return next_run++;
}

} // namespace RendererRD
