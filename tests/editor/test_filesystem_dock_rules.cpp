/**************************************************************************/
/*  test_filesystem_dock_rules.cpp                                        */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_filesystem_dock_rules)

#ifdef TOOLS_ENABLED

#include "editor/docks/filesystem_dock_drag.h"
#include "editor/docks/filesystem_dock_menu.h"
#include "editor/docks/filesystem_dock_move_rules.h"
#include "editor/docks/filesystem_dock_terminal.h"

namespace TestFileSystemDockRules {

namespace Terminal = FileSystemDockTerminal;
namespace Drag = FileSystemDockDrag;
namespace Menu = FileSystemDockMenu;
namespace Move = FileSystemDockMove;

Vector<String> as_vector(const List<String> &in_list) {
	Vector<String> result;
	for (const String &item : in_list) {
		result.push_back(item);
	}
	return result;
}

void check_strings(const Vector<String> &in_actual, const Vector<String> &in_expected) {
	REQUIRE(in_actual.size() == in_expected.size());
	for (int i = 0; i < in_expected.size(); i++) {
		CHECK(in_actual[i] == in_expected[i]);
	}
}

TEST_CASE("[Editor][FileSystemDock] Each platform lists the terminals to try") {
	check_strings(Terminal::default_emulators(Terminal::Platform::WINDOWS), { "powershell" });
	check_strings(Terminal::default_emulators(Terminal::Platform::MACOS), { "open" });
	CHECK(Terminal::default_emulators(Terminal::Platform::OTHER).is_empty());

	const Vector<String> linux_emulators = Terminal::default_emulators(Terminal::Platform::LINUXBSD);
	REQUIRE(linux_emulators.size() == 8);
	CHECK(linux_emulators[0] == "gnome-terminal");
	CHECK(linux_emulators[7] == "xterm");
}

TEST_CASE("[Editor][FileSystemDock] Only Linux probes for a terminal that is installed") {
	CHECK(Terminal::pick_emulator(Terminal::Platform::MACOS, { "open" }) == "open");
	CHECK(Terminal::pick_emulator(Terminal::Platform::WINDOWS, { "first", "second" }) == "first");
	CHECK(Terminal::pick_emulator(Terminal::Platform::OTHER, { "any" }) == "any");
}

TEST_CASE("[Editor][FileSystemDock] No candidate gives no terminal") {
	CHECK(Terminal::pick_emulator(Terminal::Platform::MACOS, Vector<String>()) == "");
	CHECK(Terminal::pick_emulator(Terminal::Platform::OTHER, Vector<String>()) == "");
}

TEST_CASE("[Editor][FileSystemDock] macOS opens the default terminal bundle unless the user chose one") {
	check_strings(as_vector(Terminal::command_arguments(Terminal::Platform::MACOS, "open", "", false)), { "-b", "com.apple.terminal", "{directory}" });
	check_strings(as_vector(Terminal::command_arguments(Terminal::Platform::MACOS, "kitty", "", true)), { "{directory}" });
}

TEST_CASE("[Editor][FileSystemDock] Windows shells carry their own folder arguments") {
	check_strings(as_vector(Terminal::command_arguments(Terminal::Platform::WINDOWS, "powershell", "", false)), { "-noexit", "-command", "cd '{directory}'" });
	check_strings(as_vector(Terminal::command_arguments(Terminal::Platform::WINDOWS, "CMD.exe", "", false)), { "/K", "cd /d {directory}" });
	check_strings(as_vector(Terminal::command_arguments(Terminal::Platform::WINDOWS, "wt", "", false)), { "{directory}" });
}

TEST_CASE("[Editor][FileSystemDock] Linux terminals get the flag that sets the working folder") {
	check_strings(as_vector(Terminal::command_arguments(Terminal::Platform::LINUXBSD, "/usr/bin/konsole", "", false)), { "--workdir", "{directory}" });
	check_strings(as_vector(Terminal::command_arguments(Terminal::Platform::LINUXBSD, "lxterminal", "", false)), { "--working-directory={directory}" });
	check_strings(as_vector(Terminal::command_arguments(Terminal::Platform::LINUXBSD, "xterm", "", false)), { "-e", "cd '{directory}' && exec $SHELL" });
	check_strings(as_vector(Terminal::command_arguments(Terminal::Platform::LINUXBSD, "foot", "", false)), { "{directory}" });
}

TEST_CASE("[Editor][FileSystemDock] Flags from the user replace the built in ones") {
	check_strings(as_vector(Terminal::command_arguments(Terminal::Platform::LINUXBSD, "konsole", "--new-tab {directory}", false)), { "--new-tab", "{directory}" });
	check_strings(as_vector(Terminal::command_arguments(Terminal::Platform::OTHER, "x", "", false)), { "{directory}" });
}

TEST_CASE("[Editor][FileSystemDock] The folder replaces every placeholder") {
	List<String> arguments;
	arguments.push_back("--dir={directory}");
	arguments.push_back("keep");
	arguments.push_back("{directory}:{directory}");
	Terminal::fill_directory(arguments, "/tmp/a b");
	check_strings(as_vector(arguments), { "--dir=/tmp/a b", "keep", "/tmp/a b:/tmp/a b" });
}

TEST_CASE("[Editor][FileSystemDock] A drag of favorites is told from other drags") {
	CHECK(Drag::classify_favorite_drag(0, 3) == Drag::FavoriteDrag::NONE);
	CHECK(Drag::classify_favorite_drag(2, 0) == Drag::FavoriteDrag::ALL);
	CHECK(Drag::classify_favorite_drag(1, 1) == Drag::FavoriteDrag::MIXED);
}

TEST_CASE("[Editor][FileSystemDock] Favorites drop only where they pick a place in the list") {
	CHECK(Drag::accepts_favorite_drop(Drag::DropRow::FAVORITES_HEADING, 1));
	CHECK_FALSE(Drag::accepts_favorite_drop(Drag::DropRow::FAVORITES_HEADING, -1));
	CHECK_FALSE(Drag::accepts_favorite_drop(Drag::DropRow::FAVORITES_HEADING, 0));
	for (const int section : { -1, 0, 1 }) {
		CHECK(Drag::accepts_favorite_drop(Drag::DropRow::FAVORITE, section));
		CHECK_FALSE(Drag::accepts_favorite_drop(Drag::DropRow::OTHER, section));
	}
	CHECK(Drag::accepts_favorite_drop(Drag::DropRow::RESOURCES_ROOT, -1));
	CHECK_FALSE(Drag::accepts_favorite_drop(Drag::DropRow::RESOURCES_ROOT, 1));
}

TEST_CASE("[Editor][FileSystemDock] The insert position follows the row and the edge of the drop") {
	const Vector<String> favorites = { "a", "b", "c" };
	CHECK(Drag::favorite_insert_position(Drag::DropRow::FAVORITES_HEADING, favorites, "Favorites", 1) == 0);
	CHECK(Drag::favorite_insert_position(Drag::DropRow::RESOURCES_ROOT, favorites, "res://", -1) == 3);
	CHECK(Drag::favorite_insert_position(Drag::DropRow::FAVORITE, favorites, "b", -1) == 1);
	CHECK(Drag::favorite_insert_position(Drag::DropRow::FAVORITE, favorites, "b", 1) == 2);
}

TEST_CASE("[Editor][FileSystemDock] Dragged favorites keep their order at the new place") {
	const Vector<String> favorites = { "a", "b", "c", "d" };
	check_strings(Drag::moved_favorites(favorites, { "c" }, 0), { "c", "a", "b", "d" });
	check_strings(Drag::moved_favorites(favorites, { "a" }, 3), { "b", "c", "a", "d" });
	check_strings(Drag::moved_favorites(favorites, { "a", "c" }, 4), { "b", "d", "a", "c" });
}

TEST_CASE("[Editor][FileSystemDock] A folder cannot be dropped into itself") {
	CHECK(Drag::drops_folder_into_itself("res://a/b", { "res://a/" }));
	CHECK(Drag::drops_folder_into_itself("res://a", { "res://a/" }));
	CHECK_FALSE(Drag::drops_folder_into_itself("res://ab/", { "res://a/" }));
	CHECK_FALSE(Drag::drops_folder_into_itself("res://a/", { "res://a/x.txt" }));
}

TEST_CASE("[Editor][FileSystemDock] A drop on a tree row goes to the folder that fits it") {
	CHECK(Drag::tree_drop_target(true, false, 1, "Favorites").favorites);
	CHECK(Drag::tree_drop_target(false, true, 0, "res://a/").favorites);

	CHECK(Drag::tree_drop_target(false, false, 0, "res://a/").folder == "res://a/");
	CHECK(Drag::tree_drop_target(false, false, 2, "res://a/f.txt").folder == "res://a");
	CHECK(Drag::tree_drop_target(false, false, -1, "res://a/b/").folder == "res://a");
	CHECK(Drag::tree_drop_target(false, false, -1, "res://").folder == "");
}

TEST_CASE("[Editor][FileSystemDock] The tree row of the parent folder shows the folder name") {
	CHECK(Drag::parent_row_text("res://a/b.txt") == "a");
	CHECK(Drag::parent_row_text("res://a/b/c.txt") == "b");
	CHECK(Drag::parent_row_text("res://a/") == "a");
	CHECK(Drag::parent_row_text("res://b.txt") == "res://");
	CHECK(Drag::parent_row_text("res://") == "res://");
}

TEST_CASE("[Editor][FileSystemDock] The menu reads files, folders and scenes from the selection") {
	const auto is_scene = [](const String &in_path) { return in_path.ends_with(".tscn"); };

	const Menu::SelectionTraits nothing = Menu::describe_selection({}, {}, is_scene);
	CHECK(nothing.none);
	CHECK_FALSE(nothing.single);
	CHECK_FALSE(nothing.all_files);
	CHECK_FALSE(nothing.all_folders);
	CHECK_FALSE(nothing.root_unselected);

	const Menu::SelectionTraits scene = Menu::describe_selection({ "res://a.tscn" }, {}, is_scene);
	CHECK(scene.single);
	CHECK(scene.all_files);
	CHECK(scene.all_scenes);
	CHECK(scene.root_unselected);

	CHECK_FALSE(Menu::describe_selection({ "res://a.tscn", "res://b.png" }, {}, is_scene).all_scenes);

	const Menu::SelectionTraits folder = Menu::describe_selection({ "res://dir/" }, {}, is_scene);
	CHECK(folder.all_folders);
	CHECK_FALSE(folder.all_files);

	const Menu::SelectionTraits mixed = Menu::describe_selection({ "res://a.tscn", "res://dir/" }, {}, is_scene);
	CHECK_FALSE(mixed.all_files);
	CHECK_FALSE(mixed.all_folders);
	CHECK(mixed.all_scenes);
}

TEST_CASE("[Editor][FileSystemDock] The menu knows which selected paths are favorites") {
	const auto is_scene = [](const String &) { return false; };
	const Vector<String> favorites = { "res://a/" };

	const Menu::SelectionTraits one = Menu::describe_selection({ "res://a/" }, favorites, is_scene);
	CHECK(one.all_favorites);
	CHECK_FALSE(one.all_not_favorites);

	const Menu::SelectionTraits some = Menu::describe_selection({ "res://a/", "res://b/" }, favorites, is_scene);
	CHECK_FALSE(some.all_favorites);
	CHECK_FALSE(some.all_not_favorites);

	const Menu::SelectionTraits none = Menu::describe_selection({ "res://b/" }, favorites, is_scene);
	CHECK_FALSE(none.all_favorites);
	CHECK(none.all_not_favorites);
}

TEST_CASE("[Editor][FileSystemDock] The root folder is only looked for in the first two paths") {
	const auto is_scene = [](const String &) { return false; };
	CHECK_FALSE(Menu::describe_selection({ "res://" }, {}, is_scene).root_unselected);
	CHECK_FALSE(Menu::describe_selection({ "res://a/", "res://" }, {}, is_scene).root_unselected);
	CHECK(Menu::describe_selection({ "res://a/", "res://b/", "res://" }, {}, is_scene).root_unselected);
}

TEST_CASE("[Editor][FileSystemDock] Reimport needs one importable extension for every path") {
	const HashSet<String> recognized = { "png", "jpg" };
	CHECK(Menu::share_one_recognized_extension({ "a.png", "b.png" }, recognized));
	CHECK_FALSE(Menu::share_one_recognized_extension({ "a.png", "b.jpg" }, recognized));
	CHECK_FALSE(Menu::share_one_recognized_extension({ "a.txt" }, recognized));
	CHECK_FALSE(Menu::share_one_recognized_extension({ "a.png", "dir/" }, recognized));
}

TEST_CASE("[Editor][FileSystemDock] A new name is judged in a fixed order") {
	using Problem = Move::NameProblem;
	CHECK(Move::classify_new_name("", false) == Problem::EMPTY);
	CHECK(Move::classify_new_name("", true) == Problem::EMPTY);
	CHECK(Move::classify_new_name("a/b", false) == Problem::INVALID_CHARACTERS);
	CHECK(Move::classify_new_name("a\\b", false) == Problem::INVALID_CHARACTERS);
	CHECK(Move::classify_new_name("a:b", false) == Problem::INVALID_CHARACTERS);
	CHECK(Move::classify_new_name(".hidden", false) == Problem::LEADING_DOT);
	CHECK(Move::classify_new_name("a/.b", true) == Problem::INVALID_CHARACTERS);
	CHECK(Move::classify_new_name("ok.txt", true) == Problem::UNKNOWN_EXTENSION);
	CHECK(Move::classify_new_name("ok.txt", false) == Problem::NONE);
}

TEST_CASE("[Editor][FileSystemDock] Only folder paths get a trailing slash") {
	CHECK(Move::as_move_path(true, "res://a.txt") == "res://a.txt");
	CHECK(Move::as_move_path(true, "res://dir") == "res://dir");
	CHECK(Move::as_move_path(false, "res://dir") == "res://dir/");
	CHECK(Move::as_move_path(false, "res://dir/") == "res://dir/");
}

TEST_CASE("[Editor][FileSystemDock] A move is judged before anything changes on disk") {
	using Verdict = Move::MoveVerdict;
	CHECK(Move::judge_move("res://a.txt", "res://a.txt", true) == Verdict::SAME_PATH);
	CHECK(Move::judge_move("res://", "res://", false) == Verdict::SAME_PATH);
	CHECK(Move::judge_move("res://", "res://x/", false) == Verdict::RESOURCE_ROOT);
	CHECK(Move::judge_move("res://a/", "res://a/b/", false) == Verdict::INTO_ITSELF);
	CHECK(Move::judge_move("res://a/", "res://ab/", false) == Verdict::PROCEED);
	CHECK(Move::judge_move("res://a.txt", "res://a.txt/x", true) == Verdict::PROCEED);
	CHECK(Move::judge_move("res://a.txt", "res://b.txt", true) == Verdict::PROCEED);
}

TEST_CASE("[Editor][FileSystemDock] A name that differs only in case is taken on a case sensitive disk") {
	CHECK_FALSE(Move::name_is_taken(false, true, "res://b", "res://a"));
	CHECK(Move::name_is_taken(true, true, "res://A", "res://a"));
	CHECK_FALSE(Move::name_is_taken(true, false, "res://A", "res://a"));
	CHECK(Move::name_is_taken(true, false, "res://b", "res://a"));
}

TEST_CASE("[Editor][FileSystemDock] Conversion targets keep only what every resource offers") {
	const HashSet<String> first = { "A", "B", "C" };
	const HashSet<String> second = { "C", "A", "D" };
	const HashSet<String> common = Move::intersect_targets(first, second);
	CHECK(common.size() == 2);
	CHECK(common.has("A"));
	CHECK(common.has("C"));
	CHECK_FALSE(common.has("B"));
	CHECK(Move::intersect_targets(first, HashSet<String>()).is_empty());
}

} // namespace TestFileSystemDockRules

#endif // TOOLS_ENABLED
