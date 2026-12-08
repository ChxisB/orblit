/**************************************************************************/
/*  test_light_planar.cpp                                                 */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_light_planar)

#include "core/io/image.h"
#include "scene/planar/light_planar.h"
#include "scene/stage/stage.h"
#include "scene/stage/window.h"

namespace TestSpotLight2D {

// The cone image is 128 px square with the apex at the center, pointing along +X.
constexpr int CENTER = 64;

static real_t alpha_at(const Ref<Image> &in_image_arg, int in_dx, int in_dy) {
	return in_image_arg->get_pixel(CENTER + in_dx, CENTER + in_dy).a;
}

TEST_CASE("[SpotLight2D] The cone lights its own direction and nothing else") {
	const Ref<Image> image = SpotLight2D::make_cone_image(60.0, 0.0);

	CHECK(alpha_at(image, 32, 0) == doctest::Approx(0.49).epsilon(0.03));
	CHECK(alpha_at(image, 32, 32) == 0.0); // 45 degrees, outside a 30 degree half angle.
	CHECK(alpha_at(image, -32, 0) == 0.0); // Behind the apex.
	CHECK(alpha_at(image, 60, 60) == 0.0); // Past the reach.
}

TEST_CASE("[SpotLight2D] Softness fades the edge of the cone") {
	const Ref<Image> hard = SpotLight2D::make_cone_image(60.0, 0.0);
	const Ref<Image> soft = SpotLight2D::make_cone_image(60.0, 1.0);

	// 15 degrees off the axis, inside the cone.
	const real_t hard_alpha = alpha_at(hard, 31, 8);
	const real_t soft_alpha = alpha_at(soft, 31, 8);
	CHECK(soft_alpha > 0.0);
	CHECK(soft_alpha < hard_alpha);
}

TEST_CASE("[Stage][SpotLight2D] A light builds its texture when it enters the stage") {
	SpotLight2D *light = heap_new(SpotLight2D);
	CHECK(light->get_texture().is_null());

	Stage::get_singleton()->get_root()->add_child(light);
	REQUIRE(light->get_texture().is_valid());
	CHECK(light->get_texture()->get_size() == Size2(128, 128));

	heap_delete(light);
}

TEST_CASE("[Stage][SpotLight2D] A light keeps its settings in range") {
	SpotLight2D *light = heap_new(SpotLight2D);

	light->set_cone_angle(0.0);
	CHECK(light->get_cone_angle() == 1.0);
	light->set_cone_angle(360.0);
	CHECK(light->get_cone_angle() == 180.0);
	light->set_softness(-1.0);
	CHECK(light->get_softness() == 0.0);
	light->set_softness(2.0);
	CHECK(light->get_softness() == 1.0);

	heap_delete(light);
}

TEST_CASE("[Stage][SpotLight2D] A changed setting rebuilds the texture and the same value does not") {
	SpotLight2D *light = heap_new(SpotLight2D);
	Stage::get_singleton()->get_root()->add_child(light);
	const Ref<Texture2D> before = light->get_texture();

	light->set_cone_angle(light->get_cone_angle());
	CHECK(light->get_texture() == before);

	light->set_cone_angle(90.0);
	CHECK(light->get_texture() != before);

	heap_delete(light);
}

TEST_CASE("[Stage][SpotLight2D] Settings made before the light enters the stage cost no texture") {
	SpotLight2D *light = heap_new(SpotLight2D);

	light->set_cone_angle(90.0);
	light->set_softness(0.5);
	CHECK(light->get_texture().is_null());

	heap_delete(light);
}

TEST_CASE("[Stage][SpotLight2D] The generated texture is not saved") {
	SpotLight2D *light = heap_new(SpotLight2D);

	List<PropertyInfo> properties;
	light->get_property_list(&properties);
	bool found_cone_angle = false;
	for (const PropertyInfo &property : properties) {
		if (property.name == "texture") {
			CHECK_FALSE((property.usage & PROPERTY_USAGE_STORAGE) != 0);
		}
		found_cone_angle = found_cone_angle || property.name == "cone_angle";
	}
	CHECK(found_cone_angle);

	heap_delete(light);
}

} // namespace TestSpotLight2D
