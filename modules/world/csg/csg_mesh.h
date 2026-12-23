#pragma once

#include "csg.h"

#include "scene/resources/mesh.h"

struct CSGMeshOptions {
	// Smooth by the angle between faces, not by each face's smooth flag.
	bool autosmooth = false;
	float smoothing_angle = 0.0; // Degrees.
	bool tangents = true;
};

// One surface for each material of the brush that has faces.
[[nodiscard]] Ref<ArrayMesh> csg_build_mesh(const CSGBrush &in_brush, const CSGMeshOptions &in_options);
