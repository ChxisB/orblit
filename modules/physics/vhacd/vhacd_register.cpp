/**************************************************************************/
/*  vhacd_register.cpp                                                    */

#include "vhacd_register.h"

#include "scene/resources/mesh.h"

#include <plugins/vhacd/public/VHACD.h>

static Vector<Vector<Vector3>> convex_decompose(const real_t *in_vertices, int in_vertex_count, const uint32_t *in_triangles, int in_triangle_count, const Ref<MeshConvexDecompositionSettings> &in_settings, Vector<Vector<uint32_t>> *out_convex_indices) {
	VHACD::IVHACD::Parameters params;
	params.m_concavity = in_settings->get_max_concavity();
	params.m_alpha = in_settings->get_symmetry_planes_clipping_bias();
	params.m_beta = in_settings->get_revolution_axes_clipping_bias();
	params.m_minVolumePerCH = in_settings->get_min_volume_per_convex_hull();
	params.m_resolution = in_settings->get_resolution();
	params.m_maxNumVerticesPerCH = in_settings->get_max_num_vertices_per_convex_hull();
	params.m_planeDownsampling = in_settings->get_plane_downsampling();
	params.m_convexhullDownsampling = in_settings->get_convex_hull_downsampling();
	params.m_pca = in_settings->get_normalize_mesh();
	params.m_mode = in_settings->get_mode();
	params.m_convexhullApproximation = in_settings->get_convex_hull_approximation();
	params.m_oclAcceleration = true;
	params.m_maxConvexHulls = in_settings->get_max_convex_hulls();
	params.m_projectHullVertices = in_settings->get_project_hull_vertices();

	VHACD::IVHACD *decomposer = VHACD::CreateVHACD();
	decomposer->Compute(in_vertices, in_vertex_count, in_triangles, in_triangle_count, params);

	int hull_count = decomposer->GetNConvexHulls();

	Vector<Vector<Vector3>> ret;
	ret.resize(hull_count);

	if (out_convex_indices) {
		out_convex_indices->resize(hull_count);
	}

	for (int i = 0; i < hull_count; i++) {
		VHACD::IVHACD::ConvexHull hull;
		decomposer->GetConvexHull(i, hull);

		Vector<Vector3> &points = ret.write[i];
		points.resize(hull.m_nPoints);

		Vector3 *w = points.ptrw();
		for (uint32_t j = 0; j < hull.m_nPoints; ++j) {
			for (int k = 0; k < 3; k++) {
				w[j][k] = hull.m_points[j * 3 + k];
			}
		}

		if (out_convex_indices) {
			Vector<uint32_t> &indices = out_convex_indices->write[i];
			indices.resize(hull.m_nTriangles * 3);

			memcpy(indices.ptrw(), hull.m_triangles, hull.m_nTriangles * 3 * sizeof(uint32_t));
		}
	}

	decomposer->Clean();
	decomposer->Release();

	return ret;
}

void initialize_vhacd_module(ModuleInitializationLevel in_level) {
	if (in_level != MODULE_INITIALIZATION_LEVEL_SCENE) {
		return;
	}

	Mesh::convex_decomposition_function = convex_decompose;
}

void uninitialize_vhacd_module(ModuleInitializationLevel in_level) {
	if (in_level != MODULE_INITIALIZATION_LEVEL_SCENE) {
		return;
	}

	Mesh::convex_decomposition_function = nullptr;
}
