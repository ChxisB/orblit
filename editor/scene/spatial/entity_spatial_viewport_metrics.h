/**************************************************************************/
/*  entity_spatial_viewport_metrics.h                                     */

#pragma once

#include "core/math/aabb.h"
#include "core/math/transform_spatial.h"

// Numbers the 3D viewport derives for what it shows: selection boxes and frame time averages.
namespace EntityViewportMetrics {

// The frame time that fills a history before real samples arrive. It is 120 frames per second, so the
// first average on screen is reasonable.
constexpr double INITIAL_FRAME_MS = 8.333333;

void fill_frame_history(double *out_history, int in_count);

// Stores the sample over the oldest one and moves the write index on. Returns the average of the history.
double push_frame_sample(double *io_history, int &io_index, int in_count, double in_sample);

// The transform that fits a unit box around the bounds of a node, grown by the margin on every side.
Transform3D fit_box_to_bounds(const Transform3D &in_node, const AABB &in_bounds, const Vector3 &in_margin);

} //namespace EntityViewportMetrics
