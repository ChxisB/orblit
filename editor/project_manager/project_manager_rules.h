/**************************************************************************/
/*  project_manager_rules.h                                               */

#pragma once

#include "core/string/ustring.h"
#include "core/variant/variant.h"

// The project manager's wording that follows from values alone, kept apart so tests can reach it.
namespace ProjectManagerRules {

struct FeatureWarning {
	String text;
	bool offer_backup = false;
	// Opening rewrites a project of another version.
	bool names_version = false;
};

// Why a name cannot be a tag, or an empty string for a good one.
[[nodiscard]] String get_tag_name_problem(const String &in_name);
// The stored form of a typed tag. Underscores show as spaces in the list.
[[nodiscard]] String to_tag(const String &in_typed);
// What to warn about before opening a project that asks for features this build may not have.
[[nodiscard]] FeatureWarning describe_features(const PackedStringArray &in_features);
[[nodiscard]] String describe_recovery_mode(bool in_after_crash);

} // namespace ProjectManagerRules
