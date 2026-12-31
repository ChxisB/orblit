/**************************************************************************/
/*  sky_cloud_front.h                                                     */
/**************************************************************************/

#pragma once

#include "scene/resources/material.h"
#include "scene/spatial/mesh_instance_spatial.h"

// The clouds in front of solid things, for a camera near the cloud layer or
// above it. The sky pass draws cloud only behind the world. This is a quad over
// the screen that marches the same cloud again, from the camera to whatever is
// in a pixel.
class SkyCloudFront final : public MeshInstance3D {
	ORBLIT_CLASS(SkyCloudFront, MeshInstance3D);

	Ref<ShaderMaterial> material;

public:
	// How far under the cloud base it starts to fade in, in meters.
	static constexpr real_t FADE_DEPTH = 200.0;
	// Water, rain and glass have priorities near 0, so this is drawn over them.
	static constexpr int RENDER_PRIORITY = 100;

	// How much of it a camera at this height needs, from 0 to 1.
	[[nodiscard]] static real_t get_fade(real_t in_eye_height, real_t in_cloud_base);

	// Takes the sky's values, so that both march the same cloud.
	[[nodiscard]] const Ref<ShaderMaterial> &get_material() const { return material; }
	// A fade of 0 hides it, and hidden it costs nothing. `in_brightness` is what
	// the renderer multiplies the sky's clouds by.
	void set_view(real_t in_fade, real_t in_brightness);

	SkyCloudFront();
};
