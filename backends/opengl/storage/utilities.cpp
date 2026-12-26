/**************************************************************************/
/*  utilities.cpp                                                         */

#include "utilities.h"

#ifdef GLES3_ENABLED

#include "backends/opengl/storage/config.h"
#include "backends/opengl/storage/light_storage.h"
#include "backends/opengl/storage/material_storage.h"
#include "backends/opengl/storage/mesh_storage.h"
#include "backends/opengl/storage/particles_storage.h"
#include "backends/opengl/storage/texture_storage.h"
#include "core/config/engine.h"
#include "core/os/os.h"

#ifdef GL_API_ENABLED
#include "backends/opengl/rasterizer_util_opengl.h"
#endif

using namespace GLES3;

Utilities *Utilities::singleton = nullptr;

Utilities::Utilities() {
	singleton = this;
	frame = 0;
	for (int i = 0; i < FRAME_COUNT; i++) {
		frames[i].index = 0;
		glGenQueries(max_timestamp_query_elements, frames[i].queries);

		frames[i].timestamp_names.resize(max_timestamp_query_elements);
		frames[i].timestamp_cpu_values.resize(max_timestamp_query_elements);
		frames[i].timestamp_count = 0;

		frames[i].timestamp_result_names.resize(max_timestamp_query_elements);
		frames[i].timestamp_cpu_result_values.resize(max_timestamp_query_elements);
		frames[i].timestamp_result_values.resize_initialized(max_timestamp_query_elements);
		frames[i].timestamp_result_count = 0;
	}
}

Utilities::~Utilities() {
	singleton = nullptr;
	for (int i = 0; i < FRAME_COUNT; i++) {
		glDeleteQueries(max_timestamp_query_elements, frames[i].queries);
	}

	if (texture_mem_cache) {
		uint32_t leaked_data_size = 0;
		for (const KeyValue<GLuint, ResourceAllocation> &E : texture_allocs_cache) {
#ifdef DEV_ENABLED
			PRINT_ERROR(E.value.name + ": leaked " + itos(E.value.size) + " bytes.");
#else
			PRINT_ERROR("Texture with GL ID of " + itos(E.key) + ": leaked " + itos(E.value.size) + " bytes.");
#endif
			leaked_data_size += E.value.size;
		}
		if (leaked_data_size < texture_mem_cache) {
			PRINT_ERROR("Texture cache is not empty. There may be an additional texture leak of " + itos(texture_mem_cache - leaked_data_size) + " bytes.");
		}
	}

	if (render_buffer_mem_cache) {
		uint32_t leaked_data_size = 0;
		for (const KeyValue<GLuint, ResourceAllocation> &E : render_buffer_allocs_cache) {
#ifdef DEV_ENABLED
			PRINT_ERROR(E.value.name + ": leaked " + itos(E.value.size) + " bytes.");
#else
			PRINT_ERROR("Render buffer with GL ID of " + itos(E.key) + ": leaked " + itos(E.value.size) + " bytes.");
#endif
			leaked_data_size += E.value.size;
		}
		if (leaked_data_size < render_buffer_mem_cache) {
			PRINT_ERROR("Render buffer cache is not empty. There may be an additional render buffer leak of " + itos(render_buffer_mem_cache - leaked_data_size) + " bytes.");
		}
	}

	if (buffer_mem_cache) {
		uint32_t leaked_data_size = 0;

		for (const KeyValue<GLuint, ResourceAllocation> &E : buffer_allocs_cache) {
#ifdef DEV_ENABLED
			PRINT_ERROR(E.value.name + ": leaked " + itos(E.value.size) + " bytes.");
#else
			PRINT_ERROR("Buffer with GL ID of " + itos(E.key) + ": leaked " + itos(E.value.size) + " bytes.");
#endif
			leaked_data_size += E.value.size;
		}
		if (leaked_data_size < buffer_mem_cache) {
			PRINT_ERROR("Buffer cache is not empty. There may be an additional buffer leak of " + itos(buffer_mem_cache - leaked_data_size) + " bytes.");
		}
	}
}

Vector<uint8_t> Utilities::buffer_get_data(GLenum in_target, GLuint in_buffer_arg, uint32_t in_buffer_size) {
	Vector<uint8_t> ret;

	if (in_buffer_size == 0) {
		return ret;
	}

	ret.resize(in_buffer_size);
	glBindBuffer(in_target, in_buffer_arg);

#if defined(__EMSCRIPTEN__)
	{
		uint8_t *w = ret.ptrw();
		orblit_webgl2_glGetBufferSubData(in_target, 0, in_buffer_size, w);
	}
#else
	void *data = glMapBufferRange(in_target, 0, in_buffer_size, GL_MAP_READ_BIT);
	RETURN_VALUE_IF_NULL(data, Vector<uint8_t>());
	{
		uint8_t *w = ret.ptrw();
		memcpy(w, data, in_buffer_size);
	}
	glUnmapBuffer(in_target);
#endif
	glBindBuffer(in_target, 0);
	return ret;
}

/* INSTANCES */

RenderingSystemEnums::InstanceType Utilities::get_base_type(RID in_rid) const {
	if (GLES3::MeshStorage::get_singleton()->owns_mesh(in_rid)) {
		return RenderingSystemEnums::INSTANCE_MESH;
	} else if (GLES3::MeshStorage::get_singleton()->owns_multimesh(in_rid)) {
		return RenderingSystemEnums::INSTANCE_MULTIMESH;
	} else if (GLES3::LightStorage::get_singleton()->owns_light(in_rid)) {
		return RenderingSystemEnums::INSTANCE_LIGHT;
	} else if (GLES3::LightStorage::get_singleton()->owns_lightmap(in_rid)) {
		return RenderingSystemEnums::INSTANCE_LIGHTMAP;
	} else if (GLES3::ParticlesStorage::get_singleton()->owns_particles(in_rid)) {
		return RenderingSystemEnums::INSTANCE_PARTICLES;
	} else if (GLES3::LightStorage::get_singleton()->owns_reflection_probe(in_rid)) {
		return RenderingSystemEnums::INSTANCE_REFLECTION_PROBE;
	} else if (GLES3::ParticlesStorage::get_singleton()->owns_particles_collision(in_rid)) {
		return RenderingSystemEnums::INSTANCE_PARTICLES_COLLISION;
	} else if (GLES3::TextureStorage::get_singleton()->owns_decal(in_rid)) {
		return RenderingSystemEnums::INSTANCE_DECAL;
	} else if (owns_visibility_notifier(in_rid)) {
		return RenderingSystemEnums::INSTANCE_VISIBLITY_NOTIFIER;
	}
	return RenderingSystemEnums::INSTANCE_NONE;
}

bool Utilities::free(RID in_rid) {
	if (GLES3::TextureStorage::get_singleton()->owns_render_target(in_rid)) {
		GLES3::TextureStorage::get_singleton()->render_target_free(in_rid);
		return true;
	} else if (GLES3::TextureStorage::get_singleton()->owns_texture(in_rid)) {
		GLES3::TextureStorage::get_singleton()->texture_free(in_rid);
		return true;
	} else if (GLES3::TextureStorage::get_singleton()->owns_canvas_texture(in_rid)) {
		GLES3::TextureStorage::get_singleton()->canvas_texture_free(in_rid);
		return true;
	} else if (GLES3::MaterialStorage::get_singleton()->owns_shader(in_rid)) {
		GLES3::MaterialStorage::get_singleton()->shader_free(in_rid);
		return true;
	} else if (GLES3::MaterialStorage::get_singleton()->owns_material(in_rid)) {
		GLES3::MaterialStorage::get_singleton()->material_free(in_rid);
		return true;
	} else if (GLES3::MeshStorage::get_singleton()->owns_mesh(in_rid)) {
		GLES3::MeshStorage::get_singleton()->mesh_free(in_rid);
		return true;
	} else if (GLES3::MeshStorage::get_singleton()->owns_multimesh(in_rid)) {
		GLES3::MeshStorage::get_singleton()->multimesh_free(in_rid);
		return true;
	} else if (GLES3::MeshStorage::get_singleton()->owns_mesh_instance(in_rid)) {
		GLES3::MeshStorage::get_singleton()->mesh_instance_free(in_rid);
		return true;
	} else if (GLES3::LightStorage::get_singleton()->owns_light(in_rid)) {
		GLES3::LightStorage::get_singleton()->light_free(in_rid);
		return true;
	} else if (GLES3::LightStorage::get_singleton()->owns_lightmap(in_rid)) {
		GLES3::LightStorage::get_singleton()->lightmap_free(in_rid);
		return true;
	} else if (GLES3::LightStorage::get_singleton()->owns_reflection_probe(in_rid)) {
		GLES3::LightStorage::get_singleton()->reflection_probe_free(in_rid);
		return true;
	} else if (GLES3::LightStorage::get_singleton()->owns_reflection_atlas(in_rid)) {
		GLES3::LightStorage::get_singleton()->reflection_atlas_free(in_rid);
		return true;
	} else if (GLES3::LightStorage::get_singleton()->owns_reflection_probe_instance(in_rid)) {
		GLES3::LightStorage::get_singleton()->reflection_probe_instance_free(in_rid);
		return true;
	} else if (GLES3::ParticlesStorage::get_singleton()->owns_particles(in_rid)) {
		GLES3::ParticlesStorage::get_singleton()->particles_free(in_rid);
		return true;
	} else if (GLES3::ParticlesStorage::get_singleton()->owns_particles_collision(in_rid)) {
		GLES3::ParticlesStorage::get_singleton()->particles_collision_free(in_rid);
		return true;
	} else if (GLES3::ParticlesStorage::get_singleton()->owns_particles_collision_instance(in_rid)) {
		GLES3::ParticlesStorage::get_singleton()->particles_collision_instance_free(in_rid);
		return true;
	} else if (GLES3::MeshStorage::get_singleton()->owns_skeleton(in_rid)) {
		GLES3::MeshStorage::get_singleton()->skeleton_free(in_rid);
		return true;
	} else if (GLES3::TextureStorage::get_singleton()->owns_decal(in_rid)) {
		GLES3::TextureStorage::get_singleton()->decal_free(in_rid);
		return true;
	} else if (owns_visibility_notifier(in_rid)) {
		visibility_notifier_free(in_rid);
		return true;
	} else {
		return false;
	}
}

/* DEPENDENCIES */

void Utilities::base_update_dependency(RID in_base, DependencyTracker *in_instance) {
	if (MeshStorage::get_singleton()->owns_mesh(in_base)) {
		Mesh *mesh = MeshStorage::get_singleton()->get_mesh(in_base);
		in_instance->update_dependency(&mesh->dependency);
	} else if (MeshStorage::get_singleton()->owns_multimesh(in_base)) {
		MultiMesh *multimesh = MeshStorage::get_singleton()->get_multimesh(in_base);
		in_instance->update_dependency(&multimesh->dependency);
		if (multimesh->mesh.is_valid()) {
			base_update_dependency(multimesh->mesh, in_instance);
		}
	} else if (LightStorage::get_singleton()->owns_reflection_probe(in_base)) {
		Dependency *dependency = LightStorage::get_singleton()->reflection_probe_get_dependency(in_base);
		in_instance->update_dependency(dependency);
	} else if (LightStorage::get_singleton()->owns_light(in_base)) {
		Light *l = LightStorage::get_singleton()->get_light(in_base);
		in_instance->update_dependency(&l->dependency);
	} else if (ParticlesStorage::get_singleton()->owns_particles(in_base)) {
		Dependency *dependency = ParticlesStorage::get_singleton()->particles_get_dependency(in_base);
		in_instance->update_dependency(dependency);
	} else if (ParticlesStorage::get_singleton()->owns_particles_collision(in_base)) {
		Dependency *dependency = ParticlesStorage::get_singleton()->particles_collision_get_dependency(in_base);
		in_instance->update_dependency(dependency);
	} else if (TextureStorage::get_singleton()->owns_decal(in_base)) {
		Dependency *dependency = TextureStorage::get_singleton()->decal_get_dependency(in_base);
		in_instance->update_dependency(dependency);
	} else if (owns_visibility_notifier(in_base)) {
		VisibilityNotifier *vn = get_visibility_notifier(in_base);
		in_instance->update_dependency(&vn->dependency);
	}
}

/* VISIBILITY NOTIFIER */

RID Utilities::visibility_notifier_allocate() {
	return visibility_notifier_owner.allocate_rid();
}

void Utilities::visibility_notifier_initialize(RID in_notifier) {
	visibility_notifier_owner.initialize_rid(in_notifier, VisibilityNotifier());
}

void Utilities::visibility_notifier_free(RID in_notifier) {
	VisibilityNotifier *vn = visibility_notifier_owner.get_or_null(in_notifier);
	vn->dependency.deleted_notify(in_notifier);
	visibility_notifier_owner.free(in_notifier);
}

void Utilities::visibility_notifier_set_aabb(RID in_notifier, const AABB &in_aabb_arg) {
	VisibilityNotifier *vn = visibility_notifier_owner.get_or_null(in_notifier);
	RETURN_IF_NULL(vn);
	vn->aabb = in_aabb_arg;
	vn->dependency.changed_notify(Dependency::DEPENDENCY_CHANGED_AABB);
}

void Utilities::visibility_notifier_set_callbacks(RID in_notifier, const Callable &in_enter_callbable, const Callable &in_exit_callable) {
	VisibilityNotifier *vn = visibility_notifier_owner.get_or_null(in_notifier);
	RETURN_IF_NULL(vn);
	vn->enter_callback = in_enter_callbable;
	vn->exit_callback = in_exit_callable;
}

AABB Utilities::visibility_notifier_get_aabb(RID in_notifier) const {
	const VisibilityNotifier *vn = visibility_notifier_owner.get_or_null(in_notifier);
	RETURN_VALUE_IF_NULL(vn, AABB());
	return vn->aabb;
}

void Utilities::visibility_notifier_call(RID in_notifier, bool in_enter, bool in_deferred) {
	VisibilityNotifier *vn = visibility_notifier_owner.get_or_null(in_notifier);
	RETURN_IF_NULL(vn);

	if (in_enter) {
		if (vn->enter_callback.is_valid()) {
			if (in_deferred) {
				vn->enter_callback.call_deferred();
			} else {
				vn->enter_callback.call();
			}
		}
	} else {
		if (vn->exit_callback.is_valid()) {
			if (in_deferred) {
				vn->exit_callback.call_deferred();
			} else {
				vn->exit_callback.call();
			}
		}
	}
}

/* TIMING */

void Utilities::capture_timestamps_begin() {
	capture_timestamp("Frame Begin");
}

void Utilities::capture_timestamp(const String &in_name_arg) {
	RETURN_IF(frames[frame].timestamp_count >= max_timestamp_query_elements);

#ifdef GL_API_ENABLED
	if (RasterizerUtilGLES3::is_gles_over_gl()) {
		glQueryCounter(frames[frame].queries[frames[frame].timestamp_count], GL_TIMESTAMP);
	}
#endif // GL_API_ENABLED

	frames[frame].timestamp_names[frames[frame].timestamp_count] = in_name_arg;
	frames[frame].timestamp_cpu_values[frames[frame].timestamp_count] = OS::get_singleton()->get_ticks_usec();
	frames[frame].timestamp_count++;
}

void Utilities::_capture_timestamps_begin() {
	// frame is incremented at the end of the frame so this gives us the queries for frame - 2. By then they should be ready.
	if (frames[frame].timestamp_count) {
#ifdef GL_API_ENABLED
		if (RasterizerUtilGLES3::is_gles_over_gl()) {
			for (uint32_t i = 0; i < frames[frame].timestamp_count; i++) {
				uint64_t temp = 0;
				glGetQueryObjectui64v(frames[frame].queries[i], GL_QUERY_RESULT, &temp);
				frames[frame].timestamp_result_values[i] = temp;
			}
		}
#endif // GL_API_ENABLED
		SWAP(frames[frame].timestamp_names, frames[frame].timestamp_result_names);
		SWAP(frames[frame].timestamp_cpu_values, frames[frame].timestamp_cpu_result_values);
	}

	frames[frame].timestamp_result_count = frames[frame].timestamp_count;
	frames[frame].timestamp_count = 0;
	frames[frame].index = Engine::get_singleton()->get_frames_drawn();
	capture_timestamp("Internal Begin");
}

void Utilities::capture_timestamps_end() {
	capture_timestamp("Internal End");
	frame = (frame + 1) % FRAME_COUNT;
}

uint32_t Utilities::get_captured_timestamps_count() const {
	return frames[frame].timestamp_result_count;
}

uint64_t Utilities::get_captured_timestamps_frame() const {
	return frames[frame].index;
}

uint64_t Utilities::get_captured_timestamp_gpu_time(uint32_t in_index) const {
	RETURN_VALUE_IF_BAD_UNSIGNED_INDEX(in_index, frames[frame].timestamp_result_count, 0);
	return frames[frame].timestamp_result_values[in_index];
}

uint64_t Utilities::get_captured_timestamp_cpu_time(uint32_t in_index) const {
	RETURN_VALUE_IF_BAD_UNSIGNED_INDEX(in_index, frames[frame].timestamp_result_count, 0);
	return frames[frame].timestamp_cpu_result_values[in_index];
}

String Utilities::get_captured_timestamp_name(uint32_t in_index) const {
	RETURN_VALUE_IF_BAD_UNSIGNED_INDEX(in_index, frames[frame].timestamp_result_count, String());
	return frames[frame].timestamp_result_names[in_index];
}

/* MISC */

void Utilities::update_dirty_resources() {
	MaterialStorage::get_singleton()->_update_global_shader_uniforms();
	MaterialStorage::get_singleton()->_update_queued_materials();
	MeshStorage::get_singleton()->_update_dirty_skeletons();
	MeshStorage::get_singleton()->_update_dirty_multimeshes();
	TextureStorage::get_singleton()->texture_atlas_redraw_textures();
	TextureStorage::get_singleton()->update_texture_atlas();
	TextureStorage::get_singleton()->update_decal_atlas();
}

void Utilities::set_debug_generate_wireframes(bool in_generate) {
	Config *config = Config::get_singleton();
	config->generate_wireframes = in_generate;
}

bool Utilities::has_os_feature(const String &in_feature) const {
	Config *config = Config::get_singleton();
	if (!config) {
		return false;
	}

	if (in_feature == "rgtc") {
		return config->rgtc_supported;
	}
	if (in_feature == "s3tc") {
		return config->s3tc_supported;
	}
	if (in_feature == "bptc") {
		return config->bptc_supported;
	}
	if (in_feature == "astc") {
		return config->astc_supported;
	}
	if (in_feature == "etc2") {
		return config->etc2_supported;
	}
	if (in_feature == "astc_hdr") {
		return config->astc_hdr_supported;
	}

	return false;
}

void Utilities::update_memory_info() {
}

uint64_t Utilities::get_rendering_info(RenderingSystemEnums::RenderingInfo in_info) {
	if (in_info == RenderingSystemEnums::RENDERING_INFO_TEXTURE_MEM_USED) {
		return texture_mem_cache + render_buffer_mem_cache; // Add render buffer memory to our texture mem.
	} else if (in_info == RenderingSystemEnums::RENDERING_INFO_BUFFER_MEM_USED) {
		return buffer_mem_cache;
	} else if (in_info == RenderingSystemEnums::RENDERING_INFO_VIDEO_MEM_USED) {
		return texture_mem_cache + buffer_mem_cache + render_buffer_mem_cache;
	}
	return 0;
}

String Utilities::get_video_adapter_name() const {
	const String rendering_device_name = String::utf8((const char *)glGetString(GL_RENDERER));
	// NVIDIA suffixes all GPU model names with "/PCIe/SSE2" in OpenGL (but not Vulkan). This isn't necessary to display nowadays, so it can be trimmed.
	return rendering_device_name.trim_suffix("/PCIe/SSE2");
}

String Utilities::get_video_adapter_vendor() const {
	const String rendering_device_vendor = String::utf8((const char *)glGetString(GL_VENDOR));
	// NVIDIA suffixes its vendor name with " Corporation". This is neither necessary to process nor display.
	return rendering_device_vendor.trim_suffix(" Corporation");
}

String Utilities::get_video_adapter_api_version() const {
	return String::utf8((const char *)glGetString(GL_VERSION));
}

Size2i Utilities::get_maximum_viewport_size() const {
	Config *config = Config::get_singleton();
	RETURN_VALUE_IF_NULL(config, Size2i());
	return Size2i(config->max_viewport_size[0], config->max_viewport_size[1]);
}

uint32_t Utilities::get_maximum_shader_varyings() const {
	Config *config = Config::get_singleton();
	RETURN_VALUE_IF_NULL(config, 31);
	return config->max_shader_varyings;
}

uint64_t Utilities::get_maximum_uniform_buffer_size() const {
	Config *config = Config::get_singleton();
	RETURN_VALUE_IF_NULL(config, 65536);
	return uint64_t(config->max_uniform_buffer_size);
}

#endif // GLES3_ENABLED
