/**************************************************************************/
/*  ground_prop.h                                                         */

#pragma once

#include "scene/resources/mesh.h"

// One thing a ground scatters, such as a tuft of grass or a rock. Where a
// scatter puts it follows the density, the slope limit and the holes of the
// ground. How it sits follows the height offset, the scale range, the yaw and
// whether it leans on the surface.
class GroundProp : public Resource {
	ORBLIT_CLASS(GroundProp, Resource);

public:
	static constexpr float DEFAULT_DENSITY = 0.1f;

private:
	Ref<Mesh> mesh;
	float height_offset = 0.0f;
	float density = DEFAULT_DENSITY;
	float scale_min = 1.0f;
	float scale_max = 1.0f;
	float slope_max = 90.0f;
	bool random_yaw = true;
	bool align_to_normal = false;
	bool cast_shadows = true;
	float visibility_range = 0.0f;

protected:
	static void register_members();

public:
	void set_mesh(const Ref<Mesh> &in_mesh);
	Ref<Mesh> get_mesh() const;

	// Local units up from the surface.
	void set_height_offset(float in_offset_arg);
	float get_height_offset() const;

	// Instances for each square local unit. Zero or more.
	void set_density(float in_density);
	float get_density() const;

	// Each instance gets a scale between the two, so the order does not matter.
	// Both must be above zero.
	void set_scale_min(float in_scale);
	float get_scale_min() const;
	void set_scale_max(float in_scale);
	float get_scale_max() const;

	// Degrees, 0 to 90. A steeper spot gets no instance.
	void set_slope_max(float in_degrees);
	float get_slope_max() const;

	void set_random_yaw(bool in_enabled);
	bool is_random_yaw() const;

	void set_align_to_normal(bool in_enabled);
	bool is_aligned_to_normal() const;

	void set_cast_shadows(bool in_enabled);
	bool is_casting_shadows() const;

	// Units from the camera beyond which the instances are hidden. Zero means
	// they are never hidden.
	void set_visibility_range(float in_range_arg);
	float get_visibility_range() const;
};
