/**************************************************************************/
/*  test_stage_kind_names.cpp                                             */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_stage_kind_names)

#ifdef TOOLS_ENABLED

#include "core/object/class_registry.h"
#include "editor/scene/stage_kind_names.h"

namespace TestStageKindNames {

TEST_CASE("[Editor] Common classes have a plain name and others have none") {
	CHECK(StageKindNames::get_plain_name("Camera3D") == "Camera");
	CHECK(StageKindNames::get_plain_name("Entity") == "Empty thing");
	CHECK(StageKindNames::get_plain_name("CharacterBody3D") == "Character");
	CHECK(StageKindNames::get_plain_name("ClassWithNoRow").is_empty());
	CHECK(StageKindNames::get_plain_name("").is_empty());
}

TEST_CASE("[Editor] Every plain name belongs to a class the engine registers") {
	const Vector<StringName> classes = StageKindNames::get_classes();
	CHECK(classes.size() > 40);
	for (const StringName &name : classes) {
		INFO(String(name).utf8().get_data());
		CHECK(ClassRegistry::class_exists(name));
		CHECK_FALSE(StageKindNames::get_plain_name(name).is_empty());
	}
}

} // namespace TestStageKindNames

#endif // TOOLS_ENABLED
