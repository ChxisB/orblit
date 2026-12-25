/**************************************************************************/
/*  lightmap_gi.cpp                                                       */

#include "lightmap_gi.h"

#include "core/config/engine.h"
#include "core/object/class_registry.h"
#include "scene/resources/camera_attributes.h"
#include "scene/resources/sky.h"
#include "scene/spatial/lightmap_binding.h"
#include "systems/rendering/rendering_system.h"

#include "modules/modules_enabled.gen.h" // IWYU pragma: keep. For lightmapper_rendering_device.

#ifdef MODULE_LIGHTMAPPER_RENDERING_DEVICE_ENABLED
#include "systems/display/display_system.h"
#endif

#if defined(ANDROID_ENABLED) || defined(APPLE_EMBEDDED_ENABLED)
#include "core/os/os.h"
#endif

// Why lightmaps can't be baked here, or an empty string if they can.
static String lightmap_bake_blocker() {
#ifdef MODULE_LIGHTMAPPER_RENDERING_DEVICE_ENABLED
	if (DisplaySystem::get_singleton()->can_create_rendering_device()) {
		return String();
	}
	return vformat(RTR("Lightmaps can only be baked from a GPU that supports the RenderingDevice backends.\nYour GPU (%s) does not support RenderingDevice, as it does not support Vulkan, Direct3D 12, or Metal.\nLightmap baking will not be available on this device, although rendering existing baked lightmaps will work."), RenderingSystem::get_singleton()->get_video_adapter_name());
#elif defined(ANDROID_ENABLED) || defined(APPLE_EMBEDDED_ENABLED)
	return vformat(RTR("Lightmaps cannot be baked on %s. Rendering existing baked lightmaps will still work."), OS::get_singleton()->get_name());
#else
	return RTR("Lightmaps cannot be baked, as the `lightmapper_rendering_device` module was disabled at compile-time. Rendering existing baked lightmaps will still work.");
#endif
}

void LightmapGI::_notification(int in_what) {
	if (in_what == NOTIFICATION_POST_ENTER_STAGE) {
		_attach_lightmaps();
	} else if (in_what == NOTIFICATION_EXIT_STAGE) {
		last_owner = get_owner();
		if (light_data.is_valid()) {
			_clear_lightmaps();
		}
	}
}

void LightmapGI::_attach_lightmaps() {
	if (light_data.is_null()) {
		return;
	}
	RETURN_IF_MSG(light_data->is_using_spherical_harmonics() && !light_data->_is_using_packed_directional(), vformat("%s (%s): The directional lightmap textures are stored in a format that isn't supported anymore. Please bake lightmaps again to make lightmaps display from this node again.", get_light_data()->get_path(), get_name()));
	// Stored node paths belong to the scene the node was baked in. Under another
	// owner they would point somewhere else.
	if (last_owner && last_owner != get_owner()) {
		light_data->clear_users();
	}
	_assign_lightmaps();
}

// Calls back with each baked node's render instance and its user index.
template <typename Apply>
void LightmapGI::_visit_users(Vector<String> *r_missing, Apply in_apply) const {
	for (int i = 0; i < light_data->get_user_count(); i++) {
		const EntityPath path = light_data->get_user_path(i);
		Entity *node = get_entity_or_null(path);
		if (!node) {
			if (r_missing) {
				r_missing->push_back(String(path));
			}
			continue;
		}
		const int32_t sub_instance = light_data->get_user_sub_instance(i);
		if (sub_instance >= 0) {
			const RID mesh_instance = node->call("get_bake_mesh_instance", sub_instance);
			if (mesh_instance.is_valid()) {
				in_apply(mesh_instance, i);
			}
		} else {
			VisualInstance3D *vi = Object::cast_to<VisualInstance3D>(node);
			CONTINUE_IF(!vi);
			in_apply(vi->get_instance(), i);
		}
	}
}

void LightmapGI::_assign_lightmaps() {
	RETURN_IF(light_data.is_null());

	Vector<String> missing;
	_visit_users(&missing, [this](const RID &in_instance, int in_user) {
		RS::get_singleton()->instance_geometry_set_lightmap(in_instance, get_instance(), light_data->get_user_lightmap_uv_scale(in_user), light_data->get_user_lightmap_slice_index(in_user));
	});
	if (missing.is_empty()) {
		return;
	}

	String shown = String(", ").join(missing.slice(0, 3));
	if (missing.size() > 3) {
		shown = vformat("%s and %d more", shown, missing.size() - 3);
	}
	PRINT_WARNING(vformat("%s couldn't find previously baked nodes and needs a rebake (missing nodes: %s).", get_name(), shown));
}

void LightmapGI::_clear_lightmaps() {
	RETURN_IF(light_data.is_null());

	_visit_users(nullptr, [](const RID &in_instance, int) {
		RS::get_singleton()->instance_geometry_set_lightmap(in_instance, RID(), Rect2(), 0);
	});
}

void LightmapGI::set_light_data(const Ref<LightmapGIData> &in_data_arg) {
	if (light_data.is_valid()) {
		_release_data();
	}
	light_data = in_data_arg;
	if (light_data.is_valid()) {
		_show_data();
	}
	update_gizmos();
}

void LightmapGI::_release_data() {
	if (is_inside_stage()) {
		_clear_lightmaps();
	}
	set_base(RID());
}

void LightmapGI::_show_data() {
	set_base(light_data->get_rid());
	if (is_inside_stage()) {
		_assign_lightmaps();
	}
	light_data->update_shadowmask_mode(shadowmask_mode);
	light_data->update_specular_intensity(specular_intensity);
}

void LightmapGI::set_use_denoiser(bool in_enable) {
	denoiser.enabled = in_enable;
	notify_property_list_changed();
}

void LightmapGI::set_directional(bool in_enable) {
	directional = in_enable;
	notify_property_list_changed();
}

void LightmapGI::set_environment_mode(EnvironmentMode in_mode) {
	environment.mode = in_mode;
	notify_property_list_changed();
}

void LightmapGI::set_supersampling_enabled(bool in_enable) {
	supersampling.enabled = in_enable;
	notify_property_list_changed();
}

void LightmapGI::set_shadowmask_mode(LightmapGIData::ShadowmaskMode in_mode) {
	shadowmask_mode = in_mode;
	if (light_data.is_valid()) {
		light_data->update_shadowmask_mode(in_mode);
	}
	update_configuration_warnings();
}

void LightmapGI::set_specular_intensity(float in_strength) {
	specular_intensity = in_strength;
	if (light_data.is_valid()) {
		light_data->update_specular_intensity(in_strength);
	}
}

void LightmapGI::set_environment_custom_sky(const Ref<Sky> &in_sky) {
	environment.sky = in_sky;
}

Ref<Sky> LightmapGI::get_environment_custom_sky() const {
	return environment.sky;
}

void LightmapGI::set_camera_attributes(const Ref<CameraAttributes> &in_camera_attributes) {
	camera_attributes = in_camera_attributes;
}

Ref<CameraAttributes> LightmapGI::get_camera_attributes() const {
	return camera_attributes;
}

void LightmapGI::set_bounces(int in_bounces) {
	RETURN_IF(in_bounces < 0 || in_bounces > 16);
	bounces = in_bounces;
}

void LightmapGI::set_bounce_indirect_energy(float in_indirect_energy) {
	RETURN_IF(in_indirect_energy < 0.0);
	bounce_indirect_energy = in_indirect_energy;
}

void LightmapGI::set_bias(float in_bias) {
	RETURN_IF(in_bias < 0.00001);
	bias = in_bias;
}

void LightmapGI::set_texel_scale(float in_multiplier) {
	RETURN_IF(in_multiplier < (0.01 - CMP_EPSILON));
	texel_scale = in_multiplier;
}

void LightmapGI::set_supersampling_factor(float in_factor) {
	RETURN_IF(in_factor < 1);
	supersampling.factor = in_factor;
}

void LightmapGI::set_max_texture_size(int in_size_arg) {
	RETURN_IF_MSG(in_size_arg < 2048, vformat("The LightmapGI maximum texture size supplied (%d) is too small. The minimum allowed value is 2048.", in_size_arg));
	RETURN_IF_MSG(in_size_arg > 16384, vformat("The LightmapGI maximum texture size supplied (%d) is too large. The maximum allowed value is 16384.", in_size_arg));
	max_texture_size = in_size_arg;
}

PackedStringArray LightmapGI::get_configuration_warnings() const {
	PackedStringArray warnings = VisualInstance3D::get_configuration_warnings();

	const String blocker = lightmap_bake_blocker();
	if (!blocker.is_empty()) {
		warnings.push_back(blocker);
		return warnings;
	}

	if (shadowmask_mode != LightmapGIData::SHADOWMASK_MODE_NONE && light_data.is_valid() && !light_data->has_shadowmask_textures()) {
		warnings.push_back(RTR("The lightmap has no baked shadowmask textures. Please rebake with the Shadowmask Mode set to anything other than None."));
	}
	return warnings;
}

// Settings that other settings switch off are kept out of the inspector.
bool LightmapGI::_is_setting_unused(const String &in_name) const {
	if (in_name == "supersampling_factor") {
		return !supersampling.enabled;
	}
	if (in_name == "environment_custom_sky") {
		return environment.mode != ENVIRONMENT_MODE_CUSTOM_SKY;
	}
	if (in_name == "environment_custom_color") {
		return environment.mode != ENVIRONMENT_MODE_CUSTOM_COLOR;
	}
	if (in_name == "environment_custom_energy") {
		return environment.mode != ENVIRONMENT_MODE_CUSTOM_COLOR && environment.mode != ENVIRONMENT_MODE_CUSTOM_SKY;
	}
	if (in_name == "denoiser_strength" || in_name == "denoiser_range") {
		return !denoiser.enabled;
	}
	return in_name == "specular_intensity" && !directional;
}

void LightmapGI::_validate_property(PropertyInfo &in_property) const {
	if (Engine::get_singleton()->is_editor_hint() && _is_setting_unused(in_property.name)) {
		in_property.usage = PROPERTY_USAGE_NO_EDITOR;
	}
}

void LightmapGI::_bind_accessors() {
	using LightmapBinding::bind_accessors;

	bind_accessors(D_METHOD("set_light_data", "data"), &LightmapGI::set_light_data, D_METHOD("get_light_data"), &LightmapGI::get_light_data);
	bind_accessors(D_METHOD("set_bake_quality", "bake_quality"), &LightmapGI::set_bake_quality, D_METHOD("get_bake_quality"), &LightmapGI::get_bake_quality);
	bind_accessors(D_METHOD("set_bounces", "bounces"), &LightmapGI::set_bounces, D_METHOD("get_bounces"), &LightmapGI::get_bounces);
	bind_accessors(D_METHOD("set_bounce_indirect_energy", "bounce_indirect_energy"), &LightmapGI::set_bounce_indirect_energy, D_METHOD("get_bounce_indirect_energy"), &LightmapGI::get_bounce_indirect_energy);
	bind_accessors(D_METHOD("set_generate_probes", "subdivision"), &LightmapGI::set_generate_probes, D_METHOD("get_generate_probes"), &LightmapGI::get_generate_probes);
	bind_accessors(D_METHOD("set_bias", "bias"), &LightmapGI::set_bias, D_METHOD("get_bias"), &LightmapGI::get_bias);
	bind_accessors(D_METHOD("set_environment_mode", "mode"), &LightmapGI::set_environment_mode, D_METHOD("get_environment_mode"), &LightmapGI::get_environment_mode);
	bind_accessors(D_METHOD("set_environment_custom_sky", "sky"), &LightmapGI::set_environment_custom_sky, D_METHOD("get_environment_custom_sky"), &LightmapGI::get_environment_custom_sky);
	bind_accessors(D_METHOD("set_environment_custom_color", "color"), &LightmapGI::set_environment_custom_color, D_METHOD("get_environment_custom_color"), &LightmapGI::get_environment_custom_color);
	bind_accessors(D_METHOD("set_environment_custom_energy", "energy"), &LightmapGI::set_environment_custom_energy, D_METHOD("get_environment_custom_energy"), &LightmapGI::get_environment_custom_energy);
	bind_accessors(D_METHOD("set_texel_scale", "texel_scale"), &LightmapGI::set_texel_scale, D_METHOD("get_texel_scale"), &LightmapGI::get_texel_scale);
	bind_accessors(D_METHOD("set_max_texture_size", "max_texture_size"), &LightmapGI::set_max_texture_size, D_METHOD("get_max_texture_size"), &LightmapGI::get_max_texture_size);
	bind_accessors(D_METHOD("set_supersampling_enabled", "enable"), &LightmapGI::set_supersampling_enabled, D_METHOD("is_supersampling_enabled"), &LightmapGI::is_supersampling_enabled);
	bind_accessors(D_METHOD("set_supersampling_factor", "factor"), &LightmapGI::set_supersampling_factor, D_METHOD("get_supersampling_factor"), &LightmapGI::get_supersampling_factor);
	bind_accessors(D_METHOD("set_use_denoiser", "use_denoiser"), &LightmapGI::set_use_denoiser, D_METHOD("is_using_denoiser"), &LightmapGI::is_using_denoiser);
	bind_accessors(D_METHOD("set_denoiser_strength", "denoiser_strength"), &LightmapGI::set_denoiser_strength, D_METHOD("get_denoiser_strength"), &LightmapGI::get_denoiser_strength);
	bind_accessors(D_METHOD("set_denoiser_range", "denoiser_range"), &LightmapGI::set_denoiser_range, D_METHOD("get_denoiser_range"), &LightmapGI::get_denoiser_range);
	bind_accessors(D_METHOD("set_interior", "enable"), &LightmapGI::set_interior, D_METHOD("is_interior"), &LightmapGI::is_interior);
	bind_accessors(D_METHOD("set_directional", "directional"), &LightmapGI::set_directional, D_METHOD("is_directional"), &LightmapGI::is_directional);
	bind_accessors(D_METHOD("set_shadowmask_mode", "mode"), &LightmapGI::set_shadowmask_mode, D_METHOD("get_shadowmask_mode"), &LightmapGI::get_shadowmask_mode);
	bind_accessors(D_METHOD("set_use_texture_for_bounces", "use_texture_for_bounces"), &LightmapGI::set_use_texture_for_bounces, D_METHOD("is_using_texture_for_bounces"), &LightmapGI::is_using_texture_for_bounces);
	bind_accessors(D_METHOD("set_camera_attributes", "camera_attributes"), &LightmapGI::set_camera_attributes, D_METHOD("get_camera_attributes"), &LightmapGI::get_camera_attributes);
	bind_accessors(D_METHOD("set_specular_intensity", "specular_intensity"), &LightmapGI::set_specular_intensity, D_METHOD("get_specular_intensity"), &LightmapGI::get_specular_intensity);
}

void LightmapGI::_bind_properties() {
	using Row = LightmapBinding::PropertyRow;

	ADD_GROUP("Tweaks", "");
	const Row tweaks[] = {
		{ PropertyInfo(Variant::INT, "quality", PROPERTY_HINT_ENUM, "Low,Medium,High,Ultra"), "set_bake_quality", "get_bake_quality" },
		{ PropertyInfo(Variant::BOOL, "supersampling"), "set_supersampling_enabled", "is_supersampling_enabled" },
		{ PropertyInfo(Variant::FLOAT, "supersampling_factor", PROPERTY_HINT_RANGE, "1,8,1"), "set_supersampling_factor", "get_supersampling_factor" },
		{ PropertyInfo(Variant::INT, "bounces", PROPERTY_HINT_RANGE, "0,6,1,or_greater"), "set_bounces", "get_bounces" },
		{ PropertyInfo(Variant::FLOAT, "bounce_indirect_energy", PROPERTY_HINT_RANGE, "0,2,0.01"), "set_bounce_indirect_energy", "get_bounce_indirect_energy" },
		{ PropertyInfo(Variant::BOOL, "directional"), "set_directional", "is_directional" },
		{ PropertyInfo(Variant::FLOAT, "specular_intensity", PROPERTY_HINT_RANGE, "0,10,0.01"), "set_specular_intensity", "get_specular_intensity" },
		{ PropertyInfo(Variant::INT, "shadowmask_mode", PROPERTY_HINT_ENUM, "None,Replace,Overlay"), "set_shadowmask_mode", "get_shadowmask_mode" },
		{ PropertyInfo(Variant::BOOL, "use_texture_for_bounces"), "set_use_texture_for_bounces", "is_using_texture_for_bounces" },
		{ PropertyInfo(Variant::BOOL, "interior"), "set_interior", "is_interior" },
		{ PropertyInfo(Variant::BOOL, "use_denoiser"), "set_use_denoiser", "is_using_denoiser" },
		{ PropertyInfo(Variant::FLOAT, "denoiser_strength", PROPERTY_HINT_RANGE, "0.001,0.2,0.001,or_greater"), "set_denoiser_strength", "get_denoiser_strength" },
		{ PropertyInfo(Variant::INT, "denoiser_range", PROPERTY_HINT_RANGE, "1,20"), "set_denoiser_range", "get_denoiser_range" },
		{ PropertyInfo(Variant::FLOAT, "bias", PROPERTY_HINT_RANGE, "0.00001,0.1,0.00001,or_greater"), "set_bias", "get_bias" },
		{ PropertyInfo(Variant::FLOAT, "texel_scale", PROPERTY_HINT_RANGE, "0.01,100.0,0.01"), "set_texel_scale", "get_texel_scale" },
		{ PropertyInfo(Variant::INT, "max_texture_size", PROPERTY_HINT_RANGE, "2048,16384,1"), "set_max_texture_size", "get_max_texture_size" },
	};
	LightmapBinding::add_properties(get_static_class_name(), tweaks);

	ADD_GROUP("Environment", "environment_");
	const Row surroundings[] = {
		{ PropertyInfo(Variant::INT, "environment_mode", PROPERTY_HINT_ENUM, "Disabled,Scene,Custom Sky,Custom Color"), "set_environment_mode", "get_environment_mode" },
		{ PropertyInfo(Variant::OBJECT, "environment_custom_sky", PROPERTY_HINT_RESOURCE_TYPE, Sky::get_static_class_name()), "set_environment_custom_sky", "get_environment_custom_sky" },
		{ PropertyInfo(Variant::COLOR, "environment_custom_color", PROPERTY_HINT_COLOR_NO_ALPHA), "set_environment_custom_color", "get_environment_custom_color" },
		{ PropertyInfo(Variant::FLOAT, "environment_custom_energy", PROPERTY_HINT_RANGE, "0,64,0.01"), "set_environment_custom_energy", "get_environment_custom_energy" },
		{ PropertyInfo(Variant::OBJECT, "camera_attributes", PROPERTY_HINT_RESOURCE_TYPE, "CameraAttributesPractical,CameraAttributesPhysical"), "set_camera_attributes", "get_camera_attributes" },
	};
	LightmapBinding::add_properties(get_static_class_name(), surroundings);

	ADD_GROUP("Gen Probes", "generate_probes_");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "generate_probes_subdiv", PROPERTY_HINT_ENUM, "Disabled,4,8,16,32"), "set_generate_probes", "get_generate_probes");
	ADD_GROUP("Data", "");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "light_data", PROPERTY_HINT_RESOURCE_TYPE, LightmapGIData::get_static_class_name()), "set_light_data", "get_light_data");
}

void LightmapGI::register_members() {
	_bind_accessors();
	_bind_properties();

	BIND_ENUM_VALUE(BAKE_QUALITY_LOW);
	BIND_ENUM_VALUE(BAKE_QUALITY_MEDIUM);
	BIND_ENUM_VALUE(BAKE_QUALITY_HIGH);
	BIND_ENUM_VALUE(BAKE_QUALITY_ULTRA);

	BIND_ENUM_VALUE(GENERATE_PROBES_DISABLED);
	BIND_ENUM_VALUE(GENERATE_PROBES_SUBDIV_4);
	BIND_ENUM_VALUE(GENERATE_PROBES_SUBDIV_8);
	BIND_ENUM_VALUE(GENERATE_PROBES_SUBDIV_16);
	BIND_ENUM_VALUE(GENERATE_PROBES_SUBDIV_32);

	BIND_ENUM_VALUE(BAKE_ERROR_OK);
	BIND_ENUM_VALUE(BAKE_ERROR_NO_SCENE_ROOT);
	BIND_ENUM_VALUE(BAKE_ERROR_FOREIGN_DATA);
	BIND_ENUM_VALUE(BAKE_ERROR_NO_LIGHTMAPPER);
	BIND_ENUM_VALUE(BAKE_ERROR_NO_SAVE_PATH);
	BIND_ENUM_VALUE(BAKE_ERROR_NO_MESHES);
	BIND_ENUM_VALUE(BAKE_ERROR_MESHES_INVALID);
	BIND_ENUM_VALUE(BAKE_ERROR_CANT_CREATE_IMAGE);
	BIND_ENUM_VALUE(BAKE_ERROR_USER_ABORTED);
	BIND_ENUM_VALUE(BAKE_ERROR_TEXTURE_SIZE_TOO_SMALL);
	BIND_ENUM_VALUE(BAKE_ERROR_LIGHTMAP_TOO_SMALL);
	BIND_ENUM_VALUE(BAKE_ERROR_ATLAS_TOO_SMALL);
	BIND_ENUM_VALUE(BAKE_ERROR_TEXTURE_EXCEEDS_DEVICE_LIMIT);

	BIND_ENUM_VALUE(ENVIRONMENT_MODE_DISABLED);
	BIND_ENUM_VALUE(ENVIRONMENT_MODE_SCENE);
	BIND_ENUM_VALUE(ENVIRONMENT_MODE_CUSTOM_SKY);
	BIND_ENUM_VALUE(ENVIRONMENT_MODE_CUSTOM_COLOR);
}

LightmapGI::LightmapGI() = default;
