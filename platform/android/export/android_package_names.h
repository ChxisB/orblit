/**************************************************************************/
/*  android_package_names.h                                               */

#pragma once

#include "core/string/ustring.h"

enum class AndroidPackageProblem {
	NONE,
	MISSING,
	EMPTY_SEGMENT,
	BAD_CHARACTER,
	DIGIT_FIRST,
	UNDERSCORE_FIRST,
	NO_SEPARATOR,
};

struct AndroidPackageCheck {
	AndroidPackageProblem problem = AndroidPackageProblem::NONE;
	// Set for BAD_CHARACTER and UNDERSCORE_FIRST.
	char32_t character = 0;
};

// Turns a project name into a package segment. A name without a usable
// character becomes "noname".
String android_package_basename(const String &in_project_name);

// Checks a package name after "$genname" has been replaced.
AndroidPackageCheck android_check_package_name(const String &in_package);
