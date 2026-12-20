/**************************************************************************/
/*  ground_slot.h                                                         */

#pragma once

#include "scene/resources/texture.h"

// One ground texture. The alpha of the albedo is the height of the surface,
// used to blend two textures. The alpha of the normal map is the roughness.
// A texture with no alpha is flat and fully rough.
class GroundSlot : public Resource {
	ORBLIT_CLASS(GroundSlot, Resource);

public:
	static constexpr float DEFAULT_REPEAT_LENGTH = 10.0f;

private:
	Ref<Texture2D> albedo;
	Ref<Texture2D> normal;
	float repeat_length = DEFAULT_REPEAT_LENGTH;

protected:
	static void register_members();

public:
	void set_albedo(const Ref<Texture2D> &in_texture);
	Ref<Texture2D> get_albedo() const;

	void set_normal(const Ref<Texture2D> &in_texture);
	Ref<Texture2D> get_normal() const;

	// Local units for the texture to repeat once. Must be above zero.
	void set_repeat_length(float in_length_arg);
	float get_repeat_length() const;
};
