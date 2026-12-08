/**************************************************************************/
/*  swf_shape.h                                                           */

#pragma once

#include "swf_reader.h"

class SwfShapeReader {
public:
	// Reads a SHAPEWITHSTYLE record. version is 1 to 4 for DefineShape to DefineShape4.
	// Gradients become the average of their stops. Bitmap fills are left out.
	[[nodiscard]] static bool read(SwfReader &out_reader, int in_version_arg, SwfShape &out_shape);
};
