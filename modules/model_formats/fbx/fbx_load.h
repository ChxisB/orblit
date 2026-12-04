/**************************************************************************/
/*  fbx_load.h                                                            */

#pragma once

#include "core/io/file_access.h"

#include <ufbx.h>

// Reading a file with the parser, on the engine's file access and worker threads.
namespace FBXLoad {

struct Options {
	bool geometry_helper_nodes = false;
	bool discard_meshes_and_materials = false;
};

// Returns null and fills r_error when the file cannot be parsed. The caller owns
// the scene.
[[nodiscard]] ufbx_scene *load_scene(FileAccess *in_file, const Options &in_options, ufbx_error &r_error);

// Prints what the parser repaired or skipped, a few of each kind.
void report_warnings(const ufbx_scene &in_scene);

} // namespace FBXLoad
