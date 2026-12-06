/**************************************************************************/
/*  stage_kind_names.h                                                    */

#pragma once

#include "core/containers/vector.h"
#include "core/string/string_name.h"
#include "core/string/ustring.h"

// What the scene tree calls a kind of entity in plain words, such as "Camera"
// for Camera3D.
class StageKindNames {
public:
	// Empty when the class has no plain name.
	static String get_plain_name(const StringName &in_class);
	static Vector<StringName> get_classes();
};
