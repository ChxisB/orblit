/**************************************************************************/
/*  shared_object.h                                                       */

#pragma once

#include "core/containers/vector.h"
#include "core/string/ustring.h"

struct SharedObject {
	String path;
	Vector<String> tags;
	String target;

	SharedObject(const String &in_path, const Vector<String> &in_tags, const String &in_target) :
			path(in_path),
			tags(in_tags),
			target(in_target) {
	}

	SharedObject() {}
};
