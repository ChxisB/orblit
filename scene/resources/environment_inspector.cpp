/**************************************************************************/
/*  environment_inspector.cpp                                             */

// Which Environment properties the inspector leaves out, so that it only shows
// the ones that change the picture.

#include "core/config/engine.h"
#include "core/config/project_settings.h"
#include "core/os/os.h"
#include "scene/resources/environment.h"

void Environment::_validate_property(PropertyInfo &in_property) const {
	if (!Engine::get_singleton()->is_editor_hint()) {
		return;
	}
	const String property_name = in_property.name;
	// Each property belongs to at most one of these, so their order is free.
	if (_hides_background_property(property_name) || _hides_lighting_property(property_name) || _hides_tone_or_fog_property(property_name) ||
			_hides_glow_property(property_name) || _hides_ssao_property(property_name)) {
		in_property.usage = PROPERTY_USAGE_NO_EDITOR;
	}
}

bool Environment::_hides_background_property(const String &in_name) const {
	if (in_name == "background_color") {
		return background.mode != BG_COLOR && ambient.source != AMBIENT_SOURCE_COLOR;
	}
	if (in_name == "background_canvas_max_layer") {
		return background.mode != BG_CANVAS;
	}
	if (in_name == "background_camera_feed_id") {
		return background.mode != BG_CAMERA_FEED;
	}
	return in_name == "background_intensity" &&
			!GET_PROJECT_SETTING_CACHED(bool, "rendering/lights_and_shadows/use_physical_light_units");
}

bool Environment::_hides_lighting_property(const String &in_name) const {
	// A sky can show as the background, light the scene or be mirrored by it.
	if (in_name == "sky" || in_name == "sky_custom_fov" || in_name == "sky_rotation" ||
			in_name == "ambient_light_sky_contribution") {
		return background.mode != BG_SKY && ambient.source != AMBIENT_SOURCE_SKY &&
				ambient.reflection_source != REFLECTION_SOURCE_SKY;
	}
	if (in_name == "ambient_light_color" || in_name == "ambient_light_energy") {
		return ambient.source == AMBIENT_SOURCE_DISABLED;
	}
	return false;
}

bool Environment::_hides_tone_or_fog_property(const String &in_name) const {
	if (in_name == "tonemap_white") {
		// Linear has no white point and AgX reads its own.
		return tonemap.mapper == TONE_MAPPER_LINEAR || tonemap.mapper == TONE_MAPPER_AGX;
	}
	if (in_name == "tonemap_agx_white" || in_name == "tonemap_agx_contrast") {
		return tonemap.mapper != TONE_MAPPER_AGX;
	}
	if (in_name == "fog_aerial_perspective") {
		return background.mode != BG_SKY;
	}
	if (in_name == "fog_depth_curve" || in_name == "fog_depth_begin" || in_name == "fog_depth_end") {
		return fog.mode == FOG_MODE_EXPONENTIAL;
	}
	return false;
}

bool Environment::_hides_glow_property(const String &in_name) const {
	if (!in_name.begins_with("glow_")) {
		return false;
	}
	const bool mixing = glow.blend_mode == GLOW_BLEND_MODE_MIX;
	// The compatibility renderer has a simpler glow with fewer controls.
	const bool compatibility = OS::get_singleton()->get_current_rendering_method() == "gl_compatibility";
	if (compatibility) {
		return in_name.begins_with("glow_levels") || in_name == "glow_normalized" || in_name == "glow_strength" ||
				in_name == "glow_mix" || in_name == "glow_blend_mode" || in_name == "glow_map_strength" ||
				in_name == "glow_map";
	}
	if (in_name == "glow_intensity") {
		return mixing;
	}
	return in_name == "glow_mix" && !mixing;
}

bool Environment::_hides_ssao_property(const String &in_name) const {
	if (!in_name.begins_with("ssao_") || OS::get_singleton()->get_current_rendering_method() == "forward_plus") {
		return false;
	}
	// The other renderers only read these three.
	return in_name != "ssao_enabled" && in_name != "ssao_radius" && in_name != "ssao_intensity";
}
