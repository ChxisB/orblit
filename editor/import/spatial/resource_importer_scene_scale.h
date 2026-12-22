/**************************************************************************/
/*  resource_importer_scene_scale.h                                       */

#pragma once

#include "core/math/vector3.h"

class Entity;

namespace SceneImportScale {

// Bakes a scale into the positions, meshes, skins and animation keys below the root, so that the
// root itself can keep a scale of one.
void apply_to_descendants(Entity *in_root, const Vector3 &in_scale);

} //namespace SceneImportScale
