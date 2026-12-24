/**************************************************************************/
/*  collada_parse.h                                                       */

#pragma once

#include "editor/import/spatial/collada.h"

// One reader for each kind of element. Each starts on its element and leaves the
// parser on the closing tag. They share a signature so a table can pick one.
namespace ColladaParse {

void read_image(XMLParser &in_parser, Collada &in_collada);
void read_material(XMLParser &in_parser, Collada &in_collada);
void read_effect(XMLParser &in_parser, Collada &in_collada);
void read_camera(XMLParser &in_parser, Collada &in_collada);
void read_light(XMLParser &in_parser, Collada &in_collada);
void read_geometry(XMLParser &in_parser, Collada &in_collada);
void read_controller(XMLParser &in_parser, Collada &in_collada);
void read_animation(XMLParser &in_parser, Collada &in_collada);
void read_animation_clip(XMLParser &in_parser, Collada &in_collada);
void read_visual_scene(XMLParser &in_parser, Collada &in_collada);
// The <scene> element, which names the visual scene to import.
void read_scene(XMLParser &in_parser, Collada &in_collada);

// Run once the whole file is read. Groups joints under skeletons and moves
// skinned meshes below the skeleton they use.
void arrange_skeletons(Collada::State &state);

} // namespace ColladaParse
