/**************************************************************************/
/*  rasterizer_scene_dummy.cpp                                            */

#include "rasterizer_scene_dummy.h"

#include "core/io/image.h"
#include "core/variant/typed_array.h"
#include "systems/rendering/rendering_system_globals.h"

TypedArray<Image> RasterizerSceneDummy::bake_render_uv2(RID in_base, const TypedArray<RID> &in_material_overrides, const Size2i &in_image_size) {
	return TypedArray<Image>();
}

bool RasterizerSceneDummy::free(RID in_rid) {
	if (is_environment(in_rid)) {
		environment_free(in_rid);
		return true;
	} else if (is_compositor(in_rid)) {
		compositor_free(in_rid);
		return true;
	} else if (is_compositor_effect(in_rid)) {
		compositor_effect_free(in_rid);
		return true;
	} else if (RSG::camera_attributes->owns_camera_attributes(in_rid)) {
		RSG::camera_attributes->camera_attributes_free(in_rid);
		return true;
	} else {
		return false;
	}
}
