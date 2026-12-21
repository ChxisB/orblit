/**************************************************************************/
/*  test_editor_scene_save_rules.cpp                                      */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_editor_scene_save_rules)

#ifdef TOOLS_ENABLED

#include "editor/editor_scene_save_rules.h"

namespace TestEditorSceneSaveRules {

List<String> make_extensions() {
	List<String> extensions;
	extensions.push_back("oscn");
	extensions.push_back("orscn");
	return extensions;
}

TEST_CASE("[Editor] A saved scene keeps its folder and takes the root name") {
	CHECK(EditorSceneSaveRules::get_suggested_path("res://levels/old_name.oscn", "NewName", make_extensions()) == "res://levels/NewName.oscn");
}

TEST_CASE("[Editor] The extension of a saved scene is compared in lower case") {
	CHECK(EditorSceneSaveRules::get_suggested_path("res://levels/old.OSCN", "Level", make_extensions()) == "res://levels/Level.oscn");
}

TEST_CASE("[Editor] An extension the saver does not know becomes the first one it offers") {
	CHECK(EditorSceneSaveRules::get_suggested_path("res://levels/old.tscn", "Level", make_extensions()) == "res://levels/Level.oscn");
}

TEST_CASE("[Editor] A saved scene with no saver extensions keeps its own") {
	CHECK(EditorSceneSaveRules::get_suggested_path("res://old.tscn", "Level", List<String>()) == "res://Level.tscn");
}

TEST_CASE("[Editor] A new scene takes the first extension in lower case") {
	List<String> extensions;
	extensions.push_back("OSCN");
	CHECK(EditorSceneSaveRules::get_suggested_path("", "Level", extensions) == "Level.oscn");
}

TEST_CASE("[Editor] A new scene with no saver extensions gets no suggestion") {
	CHECK(EditorSceneSaveRules::get_suggested_path("", "Level", List<String>()).is_empty());
}

TEST_CASE("[Editor] Elapsed time reads in seconds, minutes or hours") {
	CHECK(EditorSceneSaveRules::describe_elapsed_seconds(1) == "1 second ago");
	CHECK(EditorSceneSaveRules::describe_elapsed_seconds(119) == "119 seconds ago");
	CHECK(EditorSceneSaveRules::describe_elapsed_seconds(120) == "2 minutes ago");
	CHECK(EditorSceneSaveRules::describe_elapsed_seconds(7199) == "119 minutes ago");
	CHECK(EditorSceneSaveRules::describe_elapsed_seconds(7200) == "2 hours ago");
}

TEST_CASE("[Editor] The unsaved message names the scene and how the time is counted") {
	CHECK(EditorSceneSaveRules::describe_unsaved_scene("res://a.oscn", 30, false) == "Scene \"res://a.oscn\" has unsaved changes.\nLast saved: 30 seconds ago.");
	CHECK(EditorSceneSaveRules::describe_unsaved_scene("res://a.oscn", 3600, true) == "Scene \"res://a.oscn\" has unsaved changes.\nScene opened: 60 minutes ago.");
}

} //namespace TestEditorSceneSaveRules

#endif // TOOLS_ENABLED
