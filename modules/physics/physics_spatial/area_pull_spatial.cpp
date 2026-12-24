/**************************************************************************/
/*  area_pull_spatial.cpp                                                 */

#include "area_pull_spatial.h"

static PS3DE::AreaSpaceOverrideMode orblit_area_override(const OrblitArea3D &in_area, PS3DE::AreaParameter in_param) {
	return (PS3DE::AreaSpaceOverrideMode)(int)in_area.get_param(in_param);
}

void OrblitAreaPull3D::blend(const OrblitArea3D &in_area) {
	if (!gravity.closed) {
		const PS3DE::AreaSpaceOverrideMode mode = orblit_area_override(in_area, PS3DE::AREA_PARAM_GRAVITY_OVERRIDE_MODE);
		// Point gravity costs a square root, so it is only worked out when it counts.
		if (mode != PS3DE::AREA_SPACE_OVERRIDE_DISABLED) {
			Vector3 share;
			in_area.compute_gravity(position, share);
			gravity.blend(mode, share);
		}
	}
	if (!linear_damp.closed) {
		linear_damp.blend(orblit_area_override(in_area, PS3DE::AREA_PARAM_LINEAR_DAMP_OVERRIDE_MODE), in_area.get_linear_damp());
	}
	if (!angular_damp.closed) {
		angular_damp.blend(orblit_area_override(in_area, PS3DE::AREA_PARAM_ANGULAR_DAMP_OVERRIDE_MODE), in_area.get_angular_damp());
	}
}

void OrblitAreaPull3D::finish_with(const OrblitArea3D *default_area) {
	RETURN_IF_NULL(default_area);

	if (!gravity.closed) {
		Vector3 share;
		default_area->compute_gravity(position, share);
		gravity.blend(PS3DE::AREA_SPACE_OVERRIDE_COMBINE_REPLACE, share);
	}
	if (!linear_damp.closed) {
		linear_damp.blend(PS3DE::AREA_SPACE_OVERRIDE_COMBINE_REPLACE, default_area->get_linear_damp());
	}
	if (!angular_damp.closed) {
		angular_damp.blend(PS3DE::AREA_SPACE_OVERRIDE_COMBINE_REPLACE, default_area->get_angular_damp());
	}
}
