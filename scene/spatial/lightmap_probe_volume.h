/**************************************************************************/
/*  lightmap_probe_volume.h                                               */

#pragma once

#include "core/containers/local_vector.h"
#include "core/math/vector3.h"
#include "core/variant/variant.h"
#include "scene/spatial/lightmap_bake_job.h"

// The tetrahedra between the probes, and the BSP tree that finds the one around
// a point.
struct LightmapProbeVolume {
	// Four probe indices each.
	PackedInt32Array tetrahedra;
	// Six 32 bit values a node: the plane, then the children over and under it.
	PackedInt32Array bsp_tree;
};

[[nodiscard]] LightmapProbeVolume lightmap_build_probe_volume(const LocalVector<Vector3> &in_probes, const LightmapBakeProgress &in_progress);
