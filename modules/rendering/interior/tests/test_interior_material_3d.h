/**************************************************************************/
/*  test_interior_material_3d.h                                           */

#pragma once

#include "../interior_material_3d.h"
#include "../interior_shader.h"

#include "systems/rendering/shader_language.h"
#include "systems/rendering/shader_types.h"
#include "tests/test_macros.h"

namespace TestInteriorMaterial3D {

TEST_CASE("[Stage][InteriorMaterial3D] The shader compiles and each of its values has a property") {
	ShaderLanguage language;
	ShaderLanguage::ShaderCompileInfo info;
	info.functions = ShaderTypes::get_singleton()->get_functions(RenderingSystemEnums::SHADER_SPATIAL);
	info.render_modes = ShaderTypes::get_singleton()->get_modes(RenderingSystemEnums::SHADER_SPATIAL);
	info.shader_types = ShaderTypes::get_singleton()->get_types();
	REQUIRE_MESSAGE(language.compile(InteriorShader::CODE, info) == OK, language.get_error_text());

	Ref<InteriorMaterial3D> material;
	material.instantiate();
	CHECK_EQ(material->get_shader_mode(), Shader::MODE_SPATIAL);
	for (const KeyValue<StringName, ShaderLanguage::ShaderNode::Uniform> &uniform : language.get_shader()->uniforms) {
		bool is_property = false;
		material->get(uniform.key, &is_property);
		CHECK_MESSAGE(is_property, String(uniform.key));
	}
}

TEST_CASE("[Stage][InteriorMaterial3D] It takes another pass and a draw order") {
	Ref<InteriorMaterial3D> material;
	material.instantiate();
	List<PropertyInfo> properties;
	material->get_property_list(&properties);

	int offered = 0;
	for (const PropertyInfo &property : properties) {
		const bool wanted = property.name == "next_pass" || property.name == "render_priority";
		offered += wanted && property.usage != PROPERTY_USAGE_NONE;
	}
	CHECK_EQ(offered, 2);
}

TEST_CASE("[Stage][InteriorMaterial3D] Values stay in range") {
	Ref<InteriorMaterial3D> material;
	material.instantiate();

	material->set_rooms(Vector2i(0, -2));
	material->set_room_depth(-1.0);
	material->set_frame_width(0.9);
	material->set_lit_share(2.0);
	material->set_light_energy(-1.0);
	material->set_unlit_energy(-1.0);

	CHECK_EQ(material->get_rooms(), Vector2i(1, 1));
	CHECK(material->get_room_depth() > 0.0);
	CHECK_EQ(material->get_frame_width(), doctest::Approx(0.5));
	CHECK_EQ(material->get_lit_share(), doctest::Approx(1.0));
	CHECK_EQ(material->get_light_energy(), doctest::Approx(0.0));
	CHECK_EQ(material->get_unlit_energy(), doctest::Approx(0.0));
}

} //namespace TestInteriorMaterial3D
