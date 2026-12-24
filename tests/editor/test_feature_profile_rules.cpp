/**************************************************************************/
/*  test_feature_profile_rules.cpp                                        */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_feature_profile_rules);

#ifdef TOOLS_ENABLED

#include "editor/settings/feature_profile_rules.h"

namespace TestFeatureProfileRules {

TEST_CASE("[Editor][FeatureProfile] A profile name may not hold a dot or a path") {
	CHECK(FeatureProfileRules::is_valid_profile_name("Level design"));
	CHECK_FALSE(FeatureProfileRules::is_valid_profile_name(""));
	CHECK_FALSE(FeatureProfileRules::is_valid_profile_name("a.b"));
	CHECK_FALSE(FeatureProfileRules::is_valid_profile_name("a/b"));
	CHECK(FeatureProfileRules::get_file_name("art") == "art.profile");
}

TEST_CASE("[Editor][FeatureProfile] Profile names come from the files that carry the extension, sorted") {
	const Vector<String> names = FeatureProfileRules::get_profile_names({ "b.profile", "notes.txt", "a.profile.bak", "profile" });
	REQUIRE(names.size() == 2);
	CHECK(names[0] == "a");
	CHECK(names[1] == "b");
}

TEST_CASE("[Editor][FeatureProfile] A class says what is turned off for it") {
	CHECK(FeatureProfileRules::get_class_note(false, false) == "");
	CHECK(FeatureProfileRules::get_class_note(true, false) == "(Editor Disabled)");
	CHECK(FeatureProfileRules::get_class_note(false, true) == "(Properties Disabled)");
	CHECK(FeatureProfileRules::get_class_note(true, true) == "(Editor Disabled, Properties Disabled)");
}

} // namespace TestFeatureProfileRules

#endif // TOOLS_ENABLED
