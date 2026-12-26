/**************************************************************************/
/*  ai_path.cpp                                                           */

#include "ai_path.h"

#include "core/variant/variant.h"

namespace AiPath {

namespace {

// A leading dot covers "..", and a trailing dot or space is dropped by Windows, which would name another file.
bool _is_safe_part(const String &in_part) {
	return !in_part.is_empty() && !in_part.begins_with(".") && !in_part.ends_with(".") && !in_part.ends_with(" ") && !in_part.contains("\\") && !in_part.contains(":");
}

} // namespace

String get_problem(const String &in_path) {
	if (in_path.begins_with("res://")) {
		bool safe = true;
		for (const String &part : in_path.substr(6).split("/")) {
			safe = safe && _is_safe_part(part);
		}
		if (safe) {
			return String();
		}
	}
	return vformat("%s is not a path to a file of the project. It takes a path under res:// with no hidden part and no \"..\".", in_path);
}

} // namespace AiPath
