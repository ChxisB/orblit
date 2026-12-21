/**************************************************************************/
/*  android_package_names.cpp                                             */

#include "android_package_names.h"

#include "core/string/char_utils.h"

String android_package_basename(const String &in_project_name) {
	String name;
	const String lowered = in_project_name.to_lower();
	for (int i = 0; i < lowered.length(); i++) {
		const char32_t c = lowered[i];
		// A package segment cannot start with a digit, so leading digits are dropped.
		const bool leading_digit = name.is_empty() && is_digit(c);
		if (!leading_digit && is_ascii_identifier_char(c)) {
			name += String::chr(c);
		}
	}
	return name.is_empty() ? String("noname") : name;
}

AndroidPackageCheck android_check_package_name(const String &in_package) {
	if (in_package.is_empty()) {
		return { AndroidPackageProblem::MISSING, 0 };
	}
	int separators = 0;
	bool segment_start = true;
	for (int i = 0; i < in_package.length(); i++) {
		const char32_t c = in_package[i];
		if (c == '.') {
			if (segment_start) {
				return { AndroidPackageProblem::EMPTY_SEGMENT, c };
			}
			separators++;
			segment_start = true;
			continue;
		}
		if (!is_ascii_identifier_char(c)) {
			return { AndroidPackageProblem::BAD_CHARACTER, c };
		}
		if (segment_start && is_digit(c)) {
			return { AndroidPackageProblem::DIGIT_FIRST, c };
		}
		if (segment_start && is_underscore(c)) {
			return { AndroidPackageProblem::UNDERSCORE_FIRST, c };
		}
		segment_start = false;
	}
	if (separators == 0) {
		return { AndroidPackageProblem::NO_SEPARATOR, 0 };
	}
	return { segment_start ? AndroidPackageProblem::EMPTY_SEGMENT : AndroidPackageProblem::NONE, 0 };
}
