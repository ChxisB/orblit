/**************************************************************************/
/*  test_collada.cpp                                                      */
/**************************************************************************/
/*                         This file is part of:                          */
/*                             ORBLIT ENGINE                              */
/*                        https://orblitengine.com                        */
/**************************************************************************/

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_collada)

#ifdef TOOLS_ENABLED

#include "core/io/file_access.h"
#include "editor/import/spatial/collada.h"
#include "tests/test_utils.h"

namespace TestCollada {

static Error load_document(Collada &r_document, const String &in_scenes) {
	const String path = TestUtils::get_temp_path("skeletons.dae");
	Ref<FileAccess> file = FileAccess::open(path, FileAccess::WRITE);
	file->store_string("<?xml version=\"1.0\"?><COLLADA version=\"1.4.1\"><library_visual_scenes>" + in_scenes + "</library_visual_scenes></COLLADA>");
	file.unref();
	return r_document.load(path, Collada::IMPORT_FLAG_SCENE);
}

static const Collada::NodeSkeleton *owner_of(Collada &p_document, const String &p_joint) {
	return static_cast<Collada::NodeJoint *>(p_document.state.scene_map[p_joint])->owner;
}

static String joint(const String &p_id, const String &p_children = String()) {
	return "<node id=\"" + p_id + "\" type=\"JOINT\">" + p_children + "</node>";
}

static String skinned(const String &p_first_joint, const String &p_second_joint) {
	return "<node id=\"mesh\"><instance_controller url=\"#skin\"><skeleton>#" + p_first_joint + "</skeleton><skeleton>#" + p_second_joint + "</skeleton></instance_controller></node>";
}

TEST_CASE("[Collada] A skin that names joints of another visual scene") {
	Collada document;
	MUTE_ERROR_PRINTING;
	const Error err = load_document(document, "<visual_scene id=\"joints\">" + joint("a") + joint("b") + "</visual_scene><visual_scene id=\"meshes\">" + skinned("a", "b") + "</visual_scene>");
	UNMUTE_ERROR_PRINTING;
	CHECK(err == OK);
	CHECK(owner_of(document, "a") == owner_of(document, "b"));
}

TEST_CASE("[Collada] A skin that names a nested skeleton before the outer one") {
	Collada document;
	MUTE_ERROR_PRINTING;
	const Error err = load_document(document, "<visual_scene id=\"scene\">" + joint("outer", "<node id=\"between\">" + joint("inner") + "</node>") + skinned("inner", "outer") + "</visual_scene>");
	UNMUTE_ERROR_PRINTING;
	CHECK(err == OK);
	CHECK(owner_of(document, "inner") != owner_of(document, "outer"));
}

} // namespace TestCollada

#endif // TOOLS_ENABLED
