/**************************************************************************/
/*  test_sky_uniforms.h                                                   */

#pragma once

#include "../sky_uniforms.h"

#include "scene/resources/material.h"
#include "tests/test_macros.h"

namespace TestSkyUniforms {

TEST_CASE("[Sky][SkyUniforms] The same value is written once") {
	Ref<ShaderMaterial> material;
	material.instantiate();
	SkyUniforms uniforms(material);

	uniforms.set("level", 1.0);
	CHECK(uniforms.get_write_count() == 1);
	CHECK(double(material->get_shader_parameter("level")) == doctest::Approx(1.0));

	uniforms.set("level", 1.0);
	CHECK(uniforms.get_write_count() == 1);

	uniforms.set("level", 2.0);
	CHECK(uniforms.get_write_count() == 2);
	CHECK(double(material->get_shader_parameter("level")) == doctest::Approx(2.0));
}

TEST_CASE("[Sky][SkyUniforms] Each name keeps its own last value") {
	Ref<ShaderMaterial> material;
	material.instantiate();
	SkyUniforms uniforms(material);

	uniforms.set("direction", Vector3(0, 1, 0));
	uniforms.set("level", 0.5);
	CHECK(uniforms.get_write_count() == 2);

	uniforms.set("direction", Vector3(0, 1, 0));
	uniforms.set("level", 0.5);
	CHECK(uniforms.get_write_count() == 2);

	uniforms.set("direction", Vector3(1, 0, 0));
	CHECK(uniforms.get_write_count() == 3);
}

TEST_CASE("[Sky][SkyUniforms] The material is not touched when nothing changed") {
	Ref<ShaderMaterial> material;
	material.instantiate();
	SkyUniforms uniforms(material);
	uniforms.set("level", 1.0);

	// A write from outside shows whether the cache skipped the material.
	material->set_shader_parameter("level", 5.0);
	uniforms.set("level", 1.0);
	CHECK(double(material->get_shader_parameter("level")) == doctest::Approx(5.0));
	CHECK(uniforms.get_write_count() == 1);
}

TEST_CASE("[Sky][SkyUniforms] Without a material nothing is written") {
	SkyUniforms uniforms;
	uniforms.set("level", 1.0);
	CHECK(uniforms.get_write_count() == 0);
}

} // namespace TestSkyUniforms
