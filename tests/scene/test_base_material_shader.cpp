/**************************************************************************/
/*  test_base_material_shader.cpp                                         */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_base_material_shader)

#include "scene/resources/base_material_shader.h"
#include "scene/resources/material.h"
#include "systems/rendering/rendering_system.h"

// A build without 3D has no scene shader language to compile against.
#ifndef SPATIAL_DISABLED
namespace TestBaseMaterialShader {

// A shader that does not compile reports no uniforms at all. Features that
// triplanar mapping ignores print a warning, which is muted here.
static bool declares(const Ref<BaseMaterial3D> &in_material, const String &in_uniform) {
	List<PropertyInfo> uniforms;
	MUTE_ERROR_PRINTING;
	RS::get_singleton()->get_shader_parameter_list(in_material->get_shader_rid(), &uniforms);
	UNMUTE_ERROR_PRINTING;
	for (const PropertyInfo &uniform : uniforms) {
		if (uniform.name == in_uniform) {
			return true;
		}
	}
	return false;
}

static Ref<BaseMaterial3D> with_every_feature(bool in_orm, bool in_triplanar) {
	Ref<BaseMaterial3D> material;
	if (in_orm) {
		material = Ref<BaseMaterial3D>(heap_new(ORMMaterial3D));
	} else {
		material = Ref<BaseMaterial3D>(heap_new(StandardMaterial3D));
	}
	for (int i = 0; i < BaseMaterial3D::FEATURE_MAX; i++) {
		material->set_feature(BaseMaterial3D::Feature(i), true);
	}
	material->set_flag(BaseMaterial3D::FLAG_UV1_USE_TRIPLANAR, in_triplanar);
	material->set_flag(BaseMaterial3D::FLAG_UV2_USE_TRIPLANAR, in_triplanar);
	material->set_flag(BaseMaterial3D::FLAG_ALBEDO_TEXTURE_MSDF, true);
	material->set_transparency(BaseMaterial3D::TRANSPARENCY_ALPHA_SCISSOR);
	material->set_alpha_antialiasing(BaseMaterial3D::ALPHA_ANTIALIASING_ALPHA_TO_COVERAGE);
	material->set_distance_fade(BaseMaterial3D::DISTANCE_FADE_OBJECT_DITHER);
	material->set_heightmap_deep_parallax(true);
	material->set_proximity_fade_enabled(true);
	material->set_grow_enabled(true);
	material->set_wind_enabled(true);
	material->set_weather_enabled(true);
	return material;
}

TEST_CASE("[Stage][BaseMaterial3D] Every feature together gives a shader that compiles") {
	for (int billboard = 0; billboard < BaseMaterial3D::BILLBOARD_MAX; billboard++) {
		for (int triplanar = 0; triplanar < 2; triplanar++) {
			const Ref<BaseMaterial3D> standard = with_every_feature(false, triplanar == 1);
			standard->set_billboard_mode(BaseMaterial3D::BillboardMode(billboard));
			CHECK(declares(standard, "texture_metallic"));

			const Ref<BaseMaterial3D> packed = with_every_feature(true, triplanar == 1);
			packed->set_billboard_mode(BaseMaterial3D::BillboardMode(billboard));
			CHECK(declares(packed, "texture_orm"));
		}
	}
}

TEST_CASE("[Stage][BaseMaterial3D] Per vertex ORM and a premultiplied detail layer give shaders that compile") {
	const Ref<ORMMaterial3D> packed(heap_new(ORMMaterial3D));
	packed->set_shading_mode(BaseMaterial3D::SHADING_MODE_PER_VERTEX);
	CHECK(declares(packed, "texture_orm"));

	const Ref<StandardMaterial3D> standard(heap_new(StandardMaterial3D));
	standard->set_feature(BaseMaterial3D::FEATURE_DETAIL, true);
	standard->set_detail_blend_mode(BaseMaterial3D::BLEND_MODE_PREMULT_ALPHA);
	CHECK(declares(standard, "texture_detail_albedo"));
}

TEST_CASE("[Stage][BaseMaterial3D] Only a material with wind reads the wind") {
	const Ref<StandardMaterial3D> material(heap_new(StandardMaterial3D));
	CHECK_FALSE(declares(material, "wind_bend"));

	material->set_wind_enabled(true);
	CHECK(declares(material, "wind_bend"));
	CHECK(material->get_wind_bend() == doctest::Approx(0.3f));
	CHECK(declares(material, "wind_sway"));
	CHECK(material->get_wind_sway() == 0.0f);
	material->set_wind_sway(-1.0f);
	CHECK(material->get_wind_sway() == 0.0f);

	material->set_wind_height(0.0f);
	CHECK(material->get_wind_height() > 0.0f);
}

TEST_CASE("[Stage][BaseMaterial3D] Only a weathered material reads the world weather") {
	const Ref<StandardMaterial3D> material(heap_new(StandardMaterial3D));
	// The headless renderer keeps no shader code, so ask the writer for it.
	CHECK_FALSE(BaseMaterialShaderWriter(**material, false).write().contains("orblit_surface_weather"));
	const RID dry = material->get_shader_rid();

	material->set_weather_enabled(true);
	CHECK(BaseMaterialShaderWriter(**material, false).write().contains("orblit_surface_weather"));
	CHECK(material->get_shader_rid() != dry);
	CHECK(declares(material, "roughness"));
}

} // namespace TestBaseMaterialShader
#endif // SPATIAL_DISABLED
