/**************************************************************************/
/*  gltf_spec_gloss_convert.h                                             */

#pragma once

#include "extensions/gltf_spec_gloss.h"

#include "scene/resources/material.h"

// Turns the images of a specular and glossiness material into albedo, roughness
// and metallic textures. Does nothing until the material has both images.
void gltf_spec_gloss_to_rough_metal(const Ref<GLTFSpecGloss> &in_spec_gloss, const Ref<BaseMaterial3D> &in_material);
