/**************************************************************************/
/*  utilities.cpp                                                         */

#include "utilities.h"

#include "systems/rendering/renderer_rendering_device/environment/fog.h"
#include "systems/rendering/renderer_rendering_device/environment/gi.h"
#include "systems/rendering/renderer_rendering_device/storage_rendering_device/light_storage.h"
#include "systems/rendering/renderer_rendering_device/storage_rendering_device/mesh_storage.h"
#include "systems/rendering/renderer_rendering_device/storage_rendering_device/particles_storage.h"
#include "systems/rendering/renderer_rendering_device/storage_rendering_device/texture_storage.h"

using namespace RendererRD;

Utilities *Utilities::singleton = nullptr;

Utilities::Utilities() {
	singleton = this;
}

Utilities::~Utilities() {
	singleton = nullptr;
}

/* INSTANCES */

RenderingSystemEnums::InstanceType Utilities::get_base_type(RID in_rid) const {
	if (RendererRD::MeshStorage::get_singleton()->owns_mesh(in_rid)) {
		return RenderingSystemEnums::INSTANCE_MESH;
	}
	if (RendererRD::MeshStorage::get_singleton()->owns_multimesh(in_rid)) {
		return RenderingSystemEnums::INSTANCE_MULTIMESH;
	}
	if (RendererRD::LightStorage::get_singleton()->owns_reflection_probe(in_rid)) {
		return RenderingSystemEnums::INSTANCE_REFLECTION_PROBE;
	}
	if (RendererRD::TextureStorage::get_singleton()->owns_decal(in_rid)) {
		return RenderingSystemEnums::INSTANCE_DECAL;
	}
	if (RendererRD::GI::get_singleton()->owns_voxel_gi(in_rid)) {
		return RenderingSystemEnums::INSTANCE_VOXEL_GI;
	}
	if (RendererRD::LightStorage::get_singleton()->owns_light(in_rid)) {
		return RenderingSystemEnums::INSTANCE_LIGHT;
	}
	if (RendererRD::LightStorage::get_singleton()->owns_lightmap(in_rid)) {
		return RenderingSystemEnums::INSTANCE_LIGHTMAP;
	}
	if (RendererRD::ParticlesStorage::get_singleton()->owns_particles(in_rid)) {
		return RenderingSystemEnums::INSTANCE_PARTICLES;
	}
	if (RendererRD::ParticlesStorage::get_singleton()->owns_particles_collision(in_rid)) {
		return RenderingSystemEnums::INSTANCE_PARTICLES_COLLISION;
	}
	if (RendererRD::Fog::get_singleton()->owns_fog_volume(in_rid)) {
		return RenderingSystemEnums::INSTANCE_FOG_VOLUME;
	}
	if (owns_visibility_notifier(in_rid)) {
		return RenderingSystemEnums::INSTANCE_VISIBLITY_NOTIFIER;
	}

	return RenderingSystemEnums::INSTANCE_NONE;
}

bool Utilities::free(RID in_rid) {
	if (RendererRD::LightStorage::get_singleton()->free(in_rid)) {
		return true;
	} else if (RendererRD::MaterialStorage::get_singleton()->free(in_rid)) {
		return true;
	} else if (RendererRD::MeshStorage::get_singleton()->free(in_rid)) {
		return true;
	} else if (RendererRD::ParticlesStorage::get_singleton()->free(in_rid)) {
		return true;
	} else if (RendererRD::TextureStorage::get_singleton()->free(in_rid)) {
		return true;
	} else if (RendererRD::GI::get_singleton()->owns_voxel_gi(in_rid)) {
		RendererRD::GI::get_singleton()->voxel_gi_free(in_rid);
		return true;
	} else if (RendererRD::Fog::get_singleton()->owns_fog_volume(in_rid)) {
		RendererRD::Fog::get_singleton()->fog_volume_free(in_rid);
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
		Dependency *dependency = MeshStorage::get_singleton()->mesh_get_dependency(in_base);
		in_instance->update_dependency(dependency);
	} else if (MeshStorage::get_singleton()->owns_multimesh(in_base)) {
		Dependency *dependency = MeshStorage::get_singleton()->multimesh_get_dependency(in_base);
		in_instance->update_dependency(dependency);

		RID mesh = MeshStorage::get_singleton()->multimesh_get_mesh(in_base);
		if (mesh.is_valid()) {
			base_update_dependency(mesh, in_instance);
		}
	} else if (LightStorage::get_singleton()->owns_reflection_probe(in_base)) {
		Dependency *dependency = LightStorage::get_singleton()->reflection_probe_get_dependency(in_base);
		in_instance->update_dependency(dependency);
	} else if (TextureStorage::get_singleton()->owns_decal(in_base)) {
		Dependency *dependency = TextureStorage::get_singleton()->decal_get_dependency(in_base);
		in_instance->update_dependency(dependency);
	} else if (GI::get_singleton()->owns_voxel_gi(in_base)) {
		Dependency *dependency = GI::get_singleton()->voxel_gi_get_dependency(in_base);
		in_instance->update_dependency(dependency);
	} else if (LightStorage::get_singleton()->owns_lightmap(in_base)) {
		Dependency *dependency = LightStorage::get_singleton()->lightmap_get_dependency(in_base);
		in_instance->update_dependency(dependency);
	} else if (LightStorage::get_singleton()->owns_light(in_base)) {
		Dependency *dependency = LightStorage::get_singleton()->light_get_dependency(in_base);
		in_instance->update_dependency(dependency);
	} else if (ParticlesStorage::get_singleton()->owns_particles(in_base)) {
		Dependency *dependency = ParticlesStorage::get_singleton()->particles_get_dependency(in_base);
		in_instance->update_dependency(dependency);
	} else if (ParticlesStorage::get_singleton()->owns_particles_collision(in_base)) {
		Dependency *dependency = ParticlesStorage::get_singleton()->particles_collision_get_dependency(in_base);
		in_instance->update_dependency(dependency);
	} else if (Fog::get_singleton()->owns_fog_volume(in_base)) {
		Dependency *dependency = Fog::get_singleton()->fog_volume_get_dependency(in_base);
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
	RenderingDevice::get_singleton()->capture_timestamp("Frame Begin");
}

void Utilities::capture_timestamp(const String &in_name_arg) {
	RenderingDevice::get_singleton()->capture_timestamp(in_name_arg);
}

uint32_t Utilities::get_captured_timestamps_count() const {
	return RenderingDevice::get_singleton()->get_captured_timestamps_count();
}

uint64_t Utilities::get_captured_timestamps_frame() const {
	return RenderingDevice::get_singleton()->get_captured_timestamps_frame();
}

uint64_t Utilities::get_captured_timestamp_gpu_time(uint32_t in_index) const {
	return RenderingDevice::get_singleton()->get_captured_timestamp_gpu_time(in_index);
}

uint64_t Utilities::get_captured_timestamp_cpu_time(uint32_t in_index) const {
	return RenderingDevice::get_singleton()->get_captured_timestamp_cpu_time(in_index);
}

String Utilities::get_captured_timestamp_name(uint32_t in_index) const {
	return RenderingDevice::get_singleton()->get_captured_timestamp_name(in_index);
}

/* MISC */

void Utilities::update_dirty_resources() {
	MaterialStorage::get_singleton()->_update_global_shader_uniforms(); //must do before materials, so it can queue them for update
	MaterialStorage::get_singleton()->_update_queued_materials();
	MeshStorage::get_singleton()->_update_dirty_multimeshes();
	MeshStorage::get_singleton()->_update_dirty_skeletons();
	TextureStorage::get_singleton()->decal_atlas_redraw_textures();
	TextureStorage::get_singleton()->update_decal_atlas();
	TextureStorage::get_singleton()->update_area_light_atlas();
}

bool Utilities::has_os_feature(const String &in_feature) const {
	if (!RenderingDevice::get_singleton()) {
		return false;
	}

	if (in_feature == "rgtc" && RenderingDevice::get_singleton()->texture_is_format_supported_for_usage(RenderingDevice::DATA_FORMAT_BC5_UNORM_BLOCK, RenderingDevice::TEXTURE_USAGE_SAMPLING_BIT)) {
		return true;
	}

#if !defined(ANDROID_ENABLED) && !defined(APPLE_EMBEDDED_ENABLED)
	// Some Android devices report support for S3TC but we don't expect that and don't export the textures.
	// This could be fixed but so few devices support it that it doesn't seem useful (and makes bigger APKs).
	// For good measure we do the same hack for iOS, just in case.
	if (in_feature == "s3tc" && RenderingDevice::get_singleton()->texture_is_format_supported_for_usage(RenderingDevice::DATA_FORMAT_BC1_RGB_UNORM_BLOCK, RenderingDevice::TEXTURE_USAGE_SAMPLING_BIT)) {
		return true;
	}
#endif

	if (in_feature == "bptc" && RenderingDevice::get_singleton()->texture_is_format_supported_for_usage(RenderingDevice::DATA_FORMAT_BC7_UNORM_BLOCK, RenderingDevice::TEXTURE_USAGE_SAMPLING_BIT)) {
		return true;
	}

	if (in_feature == "etc2" && RenderingDevice::get_singleton()->texture_is_format_supported_for_usage(RenderingDevice::DATA_FORMAT_ETC2_R8G8B8_UNORM_BLOCK, RenderingDevice::TEXTURE_USAGE_SAMPLING_BIT)) {
		return true;
	}

	if (in_feature == "astc" && RenderingDevice::get_singleton()->texture_is_format_supported_for_usage(RenderingDevice::DATA_FORMAT_ASTC_4x4_UNORM_BLOCK, RenderingDevice::TEXTURE_USAGE_SAMPLING_BIT)) {
		return true;
	}

	if (in_feature == "astc_hdr" && RenderingDevice::get_singleton()->texture_is_format_supported_for_usage(RenderingDevice::DATA_FORMAT_ASTC_4x4_SFLOAT_BLOCK, RenderingDevice::TEXTURE_USAGE_SAMPLING_BIT)) {
		return true;
	}

	return false;
}

void Utilities::update_memory_info() {
	texture_mem_cache = RenderingDevice::get_singleton()->get_memory_usage(RenderingDevice::MEMORY_TEXTURES);
	buffer_mem_cache = RenderingDevice::get_singleton()->get_memory_usage(RenderingDevice::MEMORY_BUFFERS);
	total_mem_cache = RenderingDevice::get_singleton()->get_memory_usage(RenderingDevice::MEMORY_TOTAL);
}

uint64_t Utilities::get_rendering_info(RenderingSystemEnums::RenderingInfo in_info) {
	if (in_info == RenderingSystemEnums::RENDERING_INFO_TEXTURE_MEM_USED) {
		return texture_mem_cache;
	} else if (in_info == RenderingSystemEnums::RENDERING_INFO_BUFFER_MEM_USED) {
		return buffer_mem_cache;
	} else if (in_info == RenderingSystemEnums::RENDERING_INFO_VIDEO_MEM_USED) {
		return total_mem_cache;
	}
	return 0;
}

String Utilities::get_video_adapter_name() const {
	return RenderingDevice::get_singleton()->get_device_name();
}

String Utilities::get_video_adapter_vendor() const {
	return RenderingDevice::get_singleton()->get_device_vendor_name();
}

RenderingDeviceEnums::DeviceType Utilities::get_video_adapter_type() const {
	return RenderingDevice::get_singleton()->get_device_type();
}

String Utilities::get_video_adapter_api_version() const {
	return RenderingDevice::get_singleton()->get_device_api_version();
}

Size2i Utilities::get_maximum_viewport_size() const {
	RenderingDevice *device = RenderingDevice::get_singleton();

	int max_x = device->limit_get(RenderingDevice::LIMIT_MAX_VIEWPORT_DIMENSIONS_X);
	int max_y = device->limit_get(RenderingDevice::LIMIT_MAX_VIEWPORT_DIMENSIONS_Y);
	return Size2i(max_x, max_y);
}

uint32_t Utilities::get_maximum_shader_varyings() const {
	return RenderingDevice::get_singleton()->limit_get(RenderingDevice::LIMIT_MAX_SHADER_VARYINGS);
}

uint64_t Utilities::get_maximum_uniform_buffer_size() const {
	return RenderingDevice::get_singleton()->limit_get(RenderingDevice::LIMIT_MAX_UNIFORM_BUFFER_SIZE);
}
