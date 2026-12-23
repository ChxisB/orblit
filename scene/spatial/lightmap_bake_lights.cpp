/**************************************************************************/
/*  lightmap_bake_lights.cpp                                              */

#include "lightmap_bake_lights.h"

LightmapLightFeed::Emitter LightmapLightFeed::_make_emitter(const LightmapBakeLight &in_light) const {
	const Light3D &light = *in_light.light;

	Emitter emitter;
	emitter.name = light.get_name();
	emitter.is_static = light.get_bake_mode() == Light3D::BAKE_STATIC;
	emitter.xform = in_light.xform;
	emitter.color = light.get_color().srgb_to_linear();
	emitter.energy = light.get_param(Light3D::PARAM_ENERGY);
	// Indirect energy only scales the bounces, so physical units leave it alone.
	emitter.indirect_energy = light.get_param(Light3D::PARAM_INDIRECT_ENERGY);

	if (physical_units) {
		emitter.energy *= light.get_param(Light3D::PARAM_INTENSITY);
		emitter.color *= light.get_correlated_color().srgb_to_linear();
		emitter.energy *= 1.0 / Math::PI;
	}
	return emitter;
}

void LightmapLightFeed::add(const LightmapBakeLight &in_light) {
	Light3D *light = in_light.light;
	// Editor only lights would make the bake differ from the running project.
	if (light->is_editor_only()) {
		return;
	}

	Emitter emitter = _make_emitter(in_light);
	if (const DirectionalLight3D *directional = Object::cast_to<DirectionalLight3D>(light)) {
		_add_directional(emitter, *directional);
	} else if (Object::cast_to<OmniLight3D>(light)) {
		_add_omni(emitter, *light);
	} else if (Object::cast_to<SpotLight3D>(light)) {
		_add_spot(emitter, *light);
	} else if (const AreaLight3D *area = Object::cast_to<AreaLight3D>(light)) {
		_add_area(emitter, *area);
	}
}

void LightmapLightFeed::_add_directional(const Emitter &in_emitter, const DirectionalLight3D &in_light) {
	// A sky only light is already part of the environment.
	if (in_light.get_sky_mode() == DirectionalLight3D::SKY_MODE_SKY_ONLY) {
		return;
	}
	lightmapper.add_directional_light(in_emitter.name, in_emitter.is_static, in_emitter.direction(), in_emitter.color, in_emitter.energy, in_emitter.indirect_energy,
			in_light.get_param(Light3D::PARAM_SIZE), in_light.get_param(Light3D::PARAM_SHADOW_BLUR));
}

void LightmapLightFeed::_add_omni(Emitter &r_emitter, const Light3D &in_light) {
	if (physical_units) {
		r_emitter.energy *= (1.0 / (Math::PI * 4.0));
	}
	lightmapper.add_omni_light(r_emitter.name, r_emitter.is_static, r_emitter.xform.origin, r_emitter.color, r_emitter.energy, r_emitter.indirect_energy,
			in_light.get_param(Light3D::PARAM_RANGE), in_light.get_param(Light3D::PARAM_ATTENUATION),
			in_light.get_param(Light3D::PARAM_SIZE), in_light.get_param(Light3D::PARAM_SHADOW_BLUR));
}

void LightmapLightFeed::_add_spot(Emitter &r_emitter, const Light3D &in_light) {
	if (physical_units) {
		r_emitter.energy *= (1.0 / Math::PI);
	}
	lightmapper.add_spot_light(r_emitter.name, r_emitter.is_static, r_emitter.xform.origin, r_emitter.direction(), r_emitter.color, r_emitter.energy, r_emitter.indirect_energy,
			in_light.get_param(Light3D::PARAM_RANGE), in_light.get_param(Light3D::PARAM_ATTENUATION),
			in_light.get_param(Light3D::PARAM_SPOT_ANGLE), in_light.get_param(Light3D::PARAM_SPOT_ATTENUATION),
			in_light.get_param(Light3D::PARAM_SIZE), in_light.get_param(Light3D::PARAM_SHADOW_BLUR));
}

void LightmapLightFeed::_add_area(Emitter &r_emitter, const AreaLight3D &in_light) {
	if (physical_units) {
		r_emitter.energy *= (1.0 / Math::PI * 2.0);
	}
	const Vector2 area_size = in_light.get_area_size();
	const Vector3 side_x = r_emitter.xform.basis.get_column(Vector3::AXIS_X).normalized() * area_size.x;
	const Vector3 side_y = r_emitter.xform.basis.get_column(Vector3::AXIS_Y).normalized() * area_size.y;
	if (in_light.is_area_normalizing_energy()) {
		const float surface_area = area_size.x * area_size.y;
		r_emitter.energy /= surface_area;
	}
	const LightmapAreaAtlas::Entry texture = atlas.find(in_light.get_area_texture());

	lightmapper.add_area_light(r_emitter.name, r_emitter.is_static, r_emitter.xform.origin, r_emitter.direction(), r_emitter.color, r_emitter.energy, r_emitter.indirect_energy,
			in_light.get_param(Light3D::PARAM_RANGE), in_light.get_param(Light3D::PARAM_ATTENUATION), side_x, side_y,
			in_light.get_param(Light3D::PARAM_SIZE), in_light.get_param(Light3D::PARAM_SHADOW_BLUR), texture.texture_rect, texture.max_mipmap);
}
