/**************************************************************************/
/*  test_editor_build_profile.cpp                                         */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_editor_build_profile)

#ifdef TOOLS_ENABLED

#include "editor/settings/editor_build_profile.h"
#include "tests/test_utils.h"

namespace TestEditorBuildProfile {

using Profile = EditorBuildProfile;

TEST_CASE("[Editor] A build profile keeps what it was saved with") {
	Ref<Profile> saved;
	saved.instantiate();
	saved->set_disable_class("Label", true);
	saved->set_disable_build_option(Profile::BUILD_OPTION_SPATIAL, true);
	saved->set_disable_build_option(Profile::BUILD_OPTION_VULKAN, true);
	// Off by default, so turning it on is what has to be written.
	saved->set_disable_build_option(Profile::BUILD_OPTION_TEXT_SYSTEM_FALLBACK, false);
	saved->set_force_detect_classes("Timer");

	const String path = TestUtils::get_temp_path("saved.build");
	REQUIRE(saved->save_to_file(path) == OK);

	Ref<Profile> loaded;
	loaded.instantiate();
	REQUIRE(loaded->load_from_file(path) == OK);

	CHECK(loaded->is_class_disabled("Label"));
	CHECK(loaded->get_force_detect_classes() == "Timer");
	for (int index = 0; index < Profile::BUILD_OPTION_MAX; index++) {
		const Profile::BuildOption option = Profile::BuildOption(index);
		CHECK(loaded->is_build_option_disabled(option) == saved->is_build_option_disabled(option));
	}
}

TEST_CASE("[Editor] A disabled class takes its subclasses with it") {
	Ref<Profile> profile;
	profile.instantiate();
	profile->set_disable_class("Entity", true);

	CHECK(profile->is_class_disabled("Label"));
	CHECK_FALSE(profile->is_class_disabled("Resource"));
}

TEST_CASE("[Editor] Every build option has its text and a later place than what it needs") {
	for (int index = 0; index < Profile::BUILD_OPTION_MAX; index++) {
		const Profile::BuildOption option = Profile::BuildOption(index);
		CHECK_FALSE(Profile::get_build_option_identifier(option).is_empty());
		CHECK_FALSE(Profile::get_build_option_name(option).is_empty());
		CHECK_FALSE(Profile::get_build_option_description(option).is_empty());
		for (const Profile::BuildOption needed : Profile::get_build_option_dependencies(option)) {
			CHECK(needed < option);
		}
	}
}

} // namespace TestEditorBuildProfile

#endif // TOOLS_ENABLED
