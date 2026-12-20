/**************************************************************************/
/*  demo_car_models.h                                                     */

#pragma once

#include "core/string/ustring.h"

class VehicleBody3D;

// The cars of the Car yard template. Each is built from a side outline, so no
// model files are needed.
namespace DemoCarModels {

constexpr int COUNT = 24;

// The caller owns the returned car. It faces +Z with its wheels on y = 0, and
// keeps its "title", "specs" and "power" as metadata.
VehicleBody3D *build(int in_index);

} // namespace DemoCarModels
