/**************************************************************************/
/*  entity_spatial_viewport_metrics.cpp                                   */

#include "editor/scene/spatial/entity_spatial_viewport_metrics.h"

namespace EntityViewportMetrics {

void fill_frame_history(double *out_history, int in_count) {
	for (int i = 0; i < in_count; i++) {
		out_history[i] = INITIAL_FRAME_MS;
	}
}

double push_frame_sample(double *io_history, int &io_index, int in_count, double in_sample) {
	io_history[io_index] = in_sample;
	io_index = (io_index + 1) % in_count;

	double sum = 0.0;
	for (int i = 0; i < in_count; i++) {
		sum += io_history[i];
	}
	return sum / in_count;
}

Transform3D fit_box_to_bounds(const Transform3D &in_node, const AABB &in_bounds, const Vector3 &in_margin) {
	Basis size;
	size.scale(in_bounds.size + in_margin);

	Transform3D fitted = in_node;
	fitted.translate_local(in_bounds.position - in_margin / 2);
	fitted.basis = fitted.basis * size;
	return fitted;
}

} //namespace EntityViewportMetrics
