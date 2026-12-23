/**************************************************************************/
/*  test_quick_open_rules.cpp                                             */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_quick_open_rules);

#ifdef TOOLS_ENABLED

#include "core/io/dir_access.h"
#include "editor/widgets/editor_quick_open_history.h"
#include "editor/widgets/editor_quick_open_rules.h"
#include "tests/test_utils.h"

namespace TestQuickOpenRules {

TEST_CASE("[Editor][QuickOpen] A match is split between the folder and the file name") {
	using QuickOpenRules::get_file_name_highlight;
	using QuickOpenRules::get_folder_highlight;
	const Vector2i nothing(-1, -1);

	CHECK(get_folder_highlight(Vector2i(4, 5), 6) == Vector2i(4, 2));
	CHECK(get_file_name_highlight(Vector2i(4, 5), 6) == Vector2i(0, 2));
	CHECK(get_folder_highlight(Vector2i(0, 3), 6) == Vector2i(0, 3));
	CHECK(get_file_name_highlight(Vector2i(0, 3), 6) == nothing);
	CHECK(get_folder_highlight(Vector2i(8, 2), 6) == nothing);
	CHECK(get_file_name_highlight(Vector2i(8, 2), 6) == Vector2i(1, 2));
	CHECK(get_folder_highlight(Vector2i(2, 0), 6) == nothing);
	CHECK(get_file_name_highlight(Vector2i(8, 0), 6) == nothing);
}

TEST_CASE("[Editor][QuickOpen] Keys step through a list") {
	using QuickOpenRules::step_list_selection;
	CHECK(step_list_selection(Key::UP, 0, 25) == 24);
	CHECK(step_list_selection(Key::DOWN, 24, 25) == 0);
	CHECK(step_list_selection(Key::DOWN, 3, 25) == 4);
	CHECK(step_list_selection(Key::PAGEDOWN, 3, 25) == 13);
	CHECK(step_list_selection(Key::PAGEDOWN, 20, 25) == 24);
	CHECK(step_list_selection(Key::PAGEUP, 4, 25) == 0);
	CHECK(step_list_selection(Key::LEFT, 5, 25) == 5);
}

TEST_CASE("[Editor][QuickOpen] Keys step through a grid") {
	using QuickOpenRules::step_grid_selection;
	CHECK(step_grid_selection(Key::LEFT, 0, 10, 4) == 9);
	CHECK(step_grid_selection(Key::RIGHT, 9, 10, 4) == 0);
	CHECK(step_grid_selection(Key::UP, 0, 10, 4) == 9);
	CHECK(step_grid_selection(Key::UP, 2, 10, 4) == 0);
	CHECK(step_grid_selection(Key::UP, 6, 10, 4) == 2);
	CHECK(step_grid_selection(Key::DOWN, 9, 10, 4) == 0);
	CHECK(step_grid_selection(Key::DOWN, 7, 10, 4) == 9);
	CHECK(step_grid_selection(Key::DOWN, 1, 10, 4) == 5);
	CHECK(step_grid_selection(Key::PAGEDOWN, 0, 30, 4) == 12);
	CHECK(step_grid_selection(Key::PAGEUP, 13, 30, 4) == 1);
}

TEST_CASE("[Editor][QuickOpen] Prefab files are told apart by extension") {
	CHECK(QuickOpenRules::is_scene_file("res://level.oscn"));
	CHECK(QuickOpenRules::is_scene_file("res://level.oscnb"));
	CHECK(QuickOpenRules::is_scene_file("res://level.oresb"));
	CHECK_FALSE(QuickOpenRules::is_scene_file("res://level.ores"));
	CHECK_FALSE(QuickOpenRules::is_scene_file("res://level.gd"));
}

static ResourceUID::ID add_quick_open_test_uid(const String &in_path) {
	const ResourceUID::ID uid = ResourceUID::get_singleton()->create_id();
	ResourceUID::get_singleton()->add_id(uid, in_path);
	return uid;
}

TEST_CASE("[Editor][QuickOpen] Loading history drops picks whose resource is gone") {
	const ResourceUID::ID kept = add_quick_open_test_uid("res://quick_open_kept.ores");
	const String kept_text = ResourceUID::get_singleton()->id_to_text(kept);
	const String gone_text = ResourceUID::get_singleton()->id_to_text(ResourceUID::get_singleton()->create_id());

	const String path = TestUtils::get_temp_path("quick_open_history_load.cfg");
	Ref<ConfigFile> written;
	written.instantiate();
	written->set_value("selected_history", "Prefab", PackedStringArray({ gone_text, kept_text }));
	written->set_value("selected_history", "Script", PackedStringArray({ gone_text }));
	REQUIRE(written->save(path) == OK);

	QuickOpenHistory history;
	history.load(path);
	REQUIRE(history.find("Prefab"));
	CHECK(*history.find("Prefab") == Vector<ResourceUID::ID>({ kept }));
	REQUIRE(history.find("Script"));
	CHECK(history.find("Script")->is_empty());

	Ref<ConfigFile> saved;
	saved.instantiate();
	REQUIRE(saved->load(path) == OK);
	CHECK(PackedStringArray(saved->get_value("selected_history", "Prefab")) == PackedStringArray({ kept_text }));
	CHECK_FALSE(saved->has_section_key("selected_history", "Script"));

	ResourceUID::get_singleton()->remove_id(kept);
}

TEST_CASE("[Editor][QuickOpen] History keeps the newest picks first") {
	const String path = TestUtils::get_temp_path("quick_open_history_record.cfg");
	DirAccess::remove_absolute(path);
	QuickOpenHistory history;
	history.load(path);
	CHECK_FALSE(history.find("Prefab"));

	Vector<ResourceUID::ID> uids;
	for (int i = 0; i <= QuickOpenHistory::MAX_PICKS; i++) {
		uids.push_back(ResourceUID::get_singleton()->create_id());
		history.record("Prefab", uids[i]);
	}
	const Vector<ResourceUID::ID> *picks = history.find("Prefab");
	REQUIRE(picks);
	CHECK(picks->size() == QuickOpenHistory::MAX_PICKS);
	CHECK((*picks)[0] == uids[QuickOpenHistory::MAX_PICKS]);
	CHECK_FALSE(picks->has(uids[0]));

	history.record("Prefab", uids[5]);
	CHECK(picks->size() == QuickOpenHistory::MAX_PICKS);
	CHECK((*picks)[0] == uids[5]);
	CHECK(picks->count(uids[5]) == 1);
}

TEST_CASE("[Editor][QuickOpen] Pruning forgets resources removed after loading") {
	const ResourceUID::ID first = add_quick_open_test_uid("res://quick_open_first.ores");
	const ResourceUID::ID second = add_quick_open_test_uid("res://quick_open_second.ores");

	const String path = TestUtils::get_temp_path("quick_open_history_prune.cfg");
	DirAccess::remove_absolute(path);
	QuickOpenHistory history;
	history.load(path);
	history.record("Prefab", first);
	history.record("Prefab", second);

	ResourceUID::get_singleton()->remove_id(second);
	history.prune("Prefab");
	REQUIRE(history.find("Prefab"));
	CHECK(*history.find("Prefab") == Vector<ResourceUID::ID>({ first }));

	ResourceUID::get_singleton()->remove_id(first);
	history.prune("Prefab");
	CHECK_FALSE(history.find("Prefab"));
}

} // namespace TestQuickOpenRules

#endif // TOOLS_ENABLED
