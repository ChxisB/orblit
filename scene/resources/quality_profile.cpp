/**************************************************************************/
/*  quality_profile.cpp                                                   */
/**************************************************************************/

#include "quality_profile.h"

#include "core/config/project_settings.h"
#include "core/object/class_registry.h"
#include "core/os/os.h"
#include "scene/resources/world_clouds.h"
#include "scene/stage/viewport.h"
#include "systems/rendering/rendering_system.h"

namespace {

struct SettingInfo {
	const char *name;
	Variant::Type type;
	PropertyHint hint;
	const char *hint_string;
	// Potato, low, medium, high, ultra.
	double tiers[QualityProfile::TIER_MAX];
};

// In the order of QualityProfile::Setting.
const SettingInfo SETTINGS[] = {
	{ "render_scale", Variant::FLOAT, PROPERTY_HINT_RANGE, "0.25,2,0.01", { 0.67, 0.75, 1, 1, 1 } },
	{ "upscaler", Variant::INT, PROPERTY_HINT_ENUM, "Bilinear,FSR 1,FSR 2,MetalFX Spatial,MetalFX Temporal,Nearest", { 0, 0, 1, 1, 1 } },
	{ "target_fps", Variant::INT, PROPERTY_HINT_RANGE, "0,240,1,or_greater", { 30, 60, 60, 60, 60 } },
	{ "min_render_scale", Variant::FLOAT, PROPERTY_HINT_RANGE, "0.1,1,0.01", { 0.4, 0.5, 0.6, 0.7, 0.75 } },
	{ "msaa_3d", Variant::INT, PROPERTY_HINT_ENUM, "Disabled,2x,4x,8x", { 0, 0, 0, 1, 2 } },
	{ "screen_space_aa", Variant::INT, PROPERTY_HINT_ENUM, "Disabled,FXAA,SMAA", { 0, 1, 2, 2, 2 } },
	{ "mesh_lod_pixels", Variant::FLOAT, PROPERTY_HINT_RANGE, "0,16,0.1", { 4, 2, 1, 1, 0.5 } },
	{ "anisotropic_filtering", Variant::INT, PROPERTY_HINT_ENUM, "Disabled,2x,4x,8x,16x", { 1, 2, 2, 3, 4 } },
	{ "shadow_atlas_size", Variant::INT, PROPERTY_HINT_RANGE, "256,16384", { 1024, 2048, 2048, 4096, 8192 } },
	{ "sun_shadow_size", Variant::INT, PROPERTY_HINT_RANGE, "256,16384", { 1024, 2048, 4096, 4096, 8192 } },
	{ "shadow_filter", Variant::INT, PROPERTY_HINT_ENUM, "Hard,Very Low,Low,Medium,High,Ultra", { 0, 1, 2, 3, 4 } },
	{ "ssao_quality", Variant::INT, PROPERTY_HINT_ENUM, "Very Low,Low,Medium,High,Ultra", { 0, 0, 1, 2, 3 } },
	{ "ssil_quality", Variant::INT, PROPERTY_HINT_ENUM, "Very Low,Low,Medium,High,Ultra", { 0, 0, 1, 2, 3 } },
	{ "ssr_half_size", Variant::BOOL, PROPERTY_HINT_NONE, "", { 1, 1, 1, 1, 0 } },
	{ "sdfgi_rays", Variant::INT, PROPERTY_HINT_ENUM, "4,8,16,32,64,96,128", { 0, 0, 1, 2, 3 } },
	{ "voxel_gi_quality", Variant::INT, PROPERTY_HINT_ENUM, "Low,High", { 0, 0, 0, 1, 1 } },
	{ "fog_volume_size", Variant::INT, PROPERTY_HINT_RANGE, "16,512", { 32, 48, 64, 64, 128 } },
	{ "fog_volume_depth", Variant::INT, PROPERTY_HINT_RANGE, "16,512", { 32, 48, 64, 64, 96 } },
	{ "fog_filter", Variant::BOOL, PROPERTY_HINT_NONE, "", { 0, 0, 1, 1, 1 } },
	{ "sss_quality", Variant::INT, PROPERTY_HINT_ENUM, "Disabled,Low,Medium,High", { 0, 1, 1, 2, 3 } },
	{ "dof_quality", Variant::INT, PROPERTY_HINT_ENUM, "Very Low,Low,Medium,High", { 0, 0, 1, 2, 3 } },
	{ "glow_bicubic", Variant::BOOL, PROPERTY_HINT_NONE, "", { 0, 0, 0, 1, 1 } },
	{ "lightmap_bicubic", Variant::BOOL, PROPERTY_HINT_NONE, "", { 0, 0, 0, 1, 1 } },
	{ "cloud_quality", Variant::INT, PROPERTY_HINT_ENUM, "Very Low,Low,Medium,High,Ultra", { 0, 1, 2, 3, 4 } },
};

static_assert(std_size(SETTINGS) == QualityProfile::SETTING_MAX);

Variant as_type(Variant::Type in_type, double in_value) {
	switch (in_type) {
		case Variant::BOOL:
			return in_value != 0;
		case Variant::INT:
			return int64_t(in_value);
		default:
			return in_value;
	}
}

// The hint is "min,max,step" for a range and the list of names for an enum.
bool fits(const SettingInfo &in_info, const Variant &in_value) {
	if (!Variant::can_convert_strict(in_value.get_type(), in_info.type)) {
		return false;
	}
	if (in_info.hint == PROPERTY_HINT_NONE) {
		return true;
	}
	const double value = in_value;
	const Vector<String> parts = String(in_info.hint_string).split(",");
	if (in_info.hint == PROPERTY_HINT_ENUM) {
		return value >= 0 && value < parts.size();
	}
	return value >= parts[0].to_float() && (parts.has("or_greater") || value <= parts[1].to_float());
}

bool is_software_renderer(const String &in_adapter) {
	return in_adapter.containsn("llvmpipe") || in_adapter.containsn("swiftshader") || in_adapter.containsn("basic render");
}

bool is_old_integrated(const String &in_adapter) {
	return in_adapter.contains("Intel") && (in_adapter.contains("UHD") || in_adapter.contains("HD Graphics"));
}

bool is_integrated(const QualityProfile::Machine &in_machine) {
	const String &name = in_machine.adapter_name;
	return in_machine.device_type == RenderingDeviceEnums::DEVICE_TYPE_INTEGRATED_GPU || name.contains("Iris") || name.contains("Radeon Graphics") || name.contains("Radeon(TM) Graphics");
}

// The tier the graphics chip allows. Its memory can still lower it.
QualityProfile::Tier tier_for_chip(const QualityProfile::Machine &in_machine) {
	const String &name = in_machine.adapter_name;
	if (name.begins_with("Apple")) {
		const bool large = name.contains(" Pro") || name.contains(" Max") || name.contains(" Ultra");
		return large ? QualityProfile::TIER_HIGH : QualityProfile::TIER_MEDIUM;
	}
	if (is_old_integrated(name)) {
		return QualityProfile::TIER_POTATO;
	}
	// A virtual card shares a host it cannot see.
	if (is_integrated(in_machine) || in_machine.device_type == RenderingDeviceEnums::DEVICE_TYPE_VIRTUAL_GPU) {
		return QualityProfile::TIER_LOW;
	}
	// The Compatibility renderer reports no type, so the name has to do.
	const bool discrete = in_machine.device_type == RenderingDeviceEnums::DEVICE_TYPE_DISCRETE_GPU || name.contains("GeForce") || name.contains("Radeon RX");
	return discrete ? QualityProfile::TIER_HIGH : QualityProfile::TIER_MEDIUM;
}

} // namespace

QualityProfile::Tier QualityProfile::pick_tier(const Machine &in_machine) {
	constexpr uint64_t GIB = 1024 * 1024 * 1024;
	if (in_machine.device_type == RenderingDeviceEnums::DEVICE_TYPE_CPU || is_software_renderer(in_machine.adapter_name)) {
		return TIER_POTATO;
	}
	if (in_machine.web) {
		return TIER_LOW;
	}
	// Zero means the platform does not say.
	const bool known = in_machine.memory_bytes > 0;
	if (in_machine.mobile) {
		return known && in_machine.memory_bytes < 4 * GIB + GIB / 2 ? TIER_POTATO : TIER_LOW;
	}
	const Tier tier = tier_for_chip(in_machine);
	return known && in_machine.memory_bytes < 6 * GIB ? MIN(tier, TIER_LOW) : tier;
}

QualityProfile::Tier QualityProfile::detect_tier() {
	OS *os = OS::get_singleton();
	Machine machine;
	machine.web = os->has_feature("web");
	machine.mobile = os->has_feature("mobile");
#ifdef RD_ENABLED
	machine.device_type = RenderingSystem::get_singleton()->get_video_adapter_type();
#endif // RD_ENABLED
	machine.adapter_name = RenderingSystem::get_singleton()->get_video_adapter_name();
	machine.memory_bytes = MAX(int64_t(os->get_memory_info()["physical"]), int64_t(0));
	return pick_tier(machine);
}

Ref<QualityProfile> QualityProfile::for_tier(Tier in_tier) {
	RETURN_VALUE_IF_BAD_INDEX(in_tier, TIER_MAX, Ref<QualityProfile>());
	Ref<QualityProfile> profile;
	profile.instantiate();
	for (int i = 0; i < SETTING_MAX; i++) {
		profile->values[i] = as_type(SETTINGS[i].type, SETTINGS[i].tiers[in_tier]);
	}
	return profile;
}

Ref<QualityProfile> QualityProfile::from_project_setting(int in_value) {
	if (in_value == 0) {
		return Ref<QualityProfile>();
	}
	return for_tier(in_value == 1 ? detect_tier() : Tier(in_value - 2));
}

void QualityProfile::set_value(Setting in_setting, const Variant &in_value) {
	RETURN_IF_BAD_INDEX(in_setting, SETTING_MAX);
	const SettingInfo &info = SETTINGS[in_setting];
	RETURN_IF_MSG(!fits(info, in_value), vformat("%s cannot be %s.", info.name, in_value));
	values[in_setting] = as_type(info.type, in_value);
	emit_changed();
}

Variant QualityProfile::get_value(Setting in_setting) const {
	RETURN_VALUE_IF_BAD_INDEX(in_setting, SETTING_MAX, Variant());
	return values[in_setting];
}

void QualityProfile::_apply_to_viewport(Viewport *out_viewport) const {
// A build without 3D has none of these to set.
#ifndef SPATIAL_DISABLED
	out_viewport->set_scaling_3d_mode(Viewport::Scaling3DMode(int(values[UPSCALER])));
	out_viewport->set_scaling_3d_scale(values[RENDER_SCALE]);
	out_viewport->set_scaling_3d_min_scale(values[MIN_RENDER_SCALE]);
	out_viewport->set_scaling_3d_target_fps(values[TARGET_FPS]);
	out_viewport->set_anisotropic_filtering_level(Viewport::AnisotropicFiltering(int(values[ANISOTROPY])));
#endif // SPATIAL_DISABLED
	out_viewport->set_msaa_3d(Viewport::MSAA(int(values[MSAA_3D])));
	out_viewport->set_screen_space_aa(Viewport::ScreenSpaceAA(int(values[SCREEN_SPACE_AA])));
	out_viewport->set_mesh_lod_threshold(values[MESH_LOD_PIXELS]);
	out_viewport->set_positional_shadow_atlas_size(values[SHADOW_ATLAS_SIZE]);
}

// The settings every viewport shares. The rest of each call stays as the
// project set it.
void QualityProfile::_apply_to_renderer() const {
	RenderingSystem *rendering = RenderingSystem::get_singleton();
	rendering->directional_shadow_atlas_set_size(values[SUN_SHADOW_SIZE], GET_PROJECT_SETTING("rendering/lights_and_shadows/directional_shadow/16_bits"));
	const RenderingSystemEnums::ShadowQuality filter = RenderingSystemEnums::ShadowQuality(int(values[SHADOW_FILTER]));
	rendering->positional_soft_shadow_filter_set_quality(filter);
	rendering->directional_soft_shadow_filter_set_quality(filter);
	rendering->environment_set_ssao_quality(RenderingSystemEnums::EnvironmentSSAOQuality(int(values[SSAO_QUALITY])), GET_PROJECT_SETTING("rendering/environment/ssao/half_size"), GET_PROJECT_SETTING("rendering/environment/ssao/adaptive_target"), GET_PROJECT_SETTING("rendering/environment/ssao/blur_passes"), GET_PROJECT_SETTING("rendering/environment/ssao/fadeout_from"), GET_PROJECT_SETTING("rendering/environment/ssao/fadeout_to"));
	rendering->environment_set_ssil_quality(RenderingSystemEnums::EnvironmentSSILQuality(int(values[SSIL_QUALITY])), GET_PROJECT_SETTING("rendering/environment/ssil/half_size"), GET_PROJECT_SETTING("rendering/environment/ssil/adaptive_target"), GET_PROJECT_SETTING("rendering/environment/ssil/blur_passes"), GET_PROJECT_SETTING("rendering/environment/ssil/fadeout_from"), GET_PROJECT_SETTING("rendering/environment/ssil/fadeout_to"));
	rendering->environment_set_ssr_half_size(values[SSR_HALF_SIZE]);
	rendering->environment_set_sdfgi_ray_count(RenderingSystemEnums::EnvironmentSDFGIRayCount(int(values[SDFGI_RAYS])));
	rendering->voxel_gi_set_quality(RenderingSystemEnums::VoxelGIQuality(int(values[VOXEL_GI_QUALITY])));
	rendering->environment_set_volumetric_fog_volume_size(values[FOG_VOLUME_SIZE], values[FOG_VOLUME_DEPTH]);
	rendering->environment_set_volumetric_fog_filter_active(values[FOG_FILTER]);
	rendering->sub_surface_scattering_set_quality(RenderingSystemEnums::SubSurfaceScatteringQuality(int(values[SSS_QUALITY])));
	rendering->camera_attributes_set_dof_blur_quality(RenderingSystemEnums::DOFBlurQuality(int(values[DOF_QUALITY])), GET_PROJECT_SETTING("rendering/camera/depth_of_field/depth_of_field_use_jitter"));
	rendering->environment_glow_set_use_bicubic_upscale(values[GLOW_BICUBIC]);
	rendering->lightmaps_set_bicubic_filter(values[LIGHTMAP_BICUBIC]);
	WorldClouds::set_sample_level(values[CLOUD_QUALITY]);
}

void QualityProfile::apply(Viewport *out_viewport) const {
	RETURN_IF_NULL(out_viewport);
	_apply_to_viewport(out_viewport);
	_apply_to_renderer();
}

void QualityProfile::register_members() {
	ClassRegistry::bind_static_method("QualityProfile", D_METHOD("detect_tier"), &QualityProfile::detect_tier);
	ClassRegistry::bind_static_method("QualityProfile", D_METHOD("for_tier", "tier"), &QualityProfile::for_tier);
	ClassRegistry::bind_method(D_METHOD("set_value", "setting", "value"), &QualityProfile::set_value);
	ClassRegistry::bind_method(D_METHOD("get_value", "setting"), &QualityProfile::get_value);
	ClassRegistry::bind_method(D_METHOD("apply", "viewport"), &QualityProfile::apply);

	for (int i = 0; i < SETTING_MAX; i++) {
		ADD_PROPERTYI(PropertyInfo(SETTINGS[i].type, SETTINGS[i].name, SETTINGS[i].hint, SETTINGS[i].hint_string), "set_value", "get_value", i);
	}

	BIND_ENUM_VALUE(TIER_POTATO);
	BIND_ENUM_VALUE(TIER_LOW);
	BIND_ENUM_VALUE(TIER_MEDIUM);
	BIND_ENUM_VALUE(TIER_HIGH);
	BIND_ENUM_VALUE(TIER_ULTRA);
	BIND_ENUM_VALUE(TIER_MAX);

	BIND_ENUM_VALUE(RENDER_SCALE);
	BIND_ENUM_VALUE(UPSCALER);
	BIND_ENUM_VALUE(TARGET_FPS);
	BIND_ENUM_VALUE(MIN_RENDER_SCALE);
	BIND_ENUM_VALUE(MSAA_3D);
	BIND_ENUM_VALUE(SCREEN_SPACE_AA);
	BIND_ENUM_VALUE(MESH_LOD_PIXELS);
	BIND_ENUM_VALUE(ANISOTROPY);
	BIND_ENUM_VALUE(SHADOW_ATLAS_SIZE);
	BIND_ENUM_VALUE(SUN_SHADOW_SIZE);
	BIND_ENUM_VALUE(SHADOW_FILTER);
	BIND_ENUM_VALUE(SSAO_QUALITY);
	BIND_ENUM_VALUE(SSIL_QUALITY);
	BIND_ENUM_VALUE(SSR_HALF_SIZE);
	BIND_ENUM_VALUE(SDFGI_RAYS);
	BIND_ENUM_VALUE(VOXEL_GI_QUALITY);
	BIND_ENUM_VALUE(FOG_VOLUME_SIZE);
	BIND_ENUM_VALUE(FOG_VOLUME_DEPTH);
	BIND_ENUM_VALUE(FOG_FILTER);
	BIND_ENUM_VALUE(SSS_QUALITY);
	BIND_ENUM_VALUE(DOF_QUALITY);
	BIND_ENUM_VALUE(GLOW_BICUBIC);
	BIND_ENUM_VALUE(LIGHTMAP_BICUBIC);
	BIND_ENUM_VALUE(CLOUD_QUALITY);
	BIND_ENUM_VALUE(SETTING_MAX);
}

// A new profile starts as the medium tier.
QualityProfile::QualityProfile() {
	for (int i = 0; i < SETTING_MAX; i++) {
		values[i] = as_type(SETTINGS[i].type, SETTINGS[i].tiers[TIER_MEDIUM]);
	}
}
