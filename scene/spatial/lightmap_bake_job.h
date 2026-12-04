/**************************************************************************/
/*  lightmap_bake_job.h                                                   */

#pragma once

#include "scene/spatial/lightmap_bake_scene.h"
#include "scene/spatial/lightmapper.h"

// Where a bake reports to. Reporting is optional.
struct LightmapBakeProgress {
	Lightmapper::BakeStepFunc func = nullptr;
	void *userdata = nullptr;

	void report(float in_completion, const String &in_text, bool in_refresh) const {
		if (func) {
			func(in_completion, in_text, userdata, in_refresh);
		}
	}
};

// Places the lightmapper's own 0 to 1 progress inside the whole bake's.
struct LightmapProgressSlice {
	LightmapBakeProgress progress;
	float from = 0.2;
	float to = 0.8;

	static bool forward(float in_completion, const String &in_text, void *in_slice, bool in_refresh) {
		const LightmapProgressSlice *slice = static_cast<const LightmapProgressSlice *>(in_slice);
		if (!slice->progress.func) {
			return false;
		}
		return slice->progress.func(slice->from + in_completion * (slice->to - slice->from), in_text, slice->progress.userdata, in_refresh);
	}
};

// What one bake gathers on its way to the lightmapper and back.
struct LightmapBakeJob {
	Ref<Lightmapper> lightmapper;
	LightmapBakeProgress progress;
	LightmapBakeScene scene;
	Vector<Lightmapper::MeshData> mesh_data;
	AABB bounds;
	bool use_physical_light_units = false;
	float exposure_normalization = 1.0;
};
