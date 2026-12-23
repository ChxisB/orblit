/**************************************************************************/
/*  test_editor_files_look.cpp                                            */
/**************************************************************************/

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_editor_files_look)

#ifdef TOOLS_ENABLED

#include "core/config/project_settings.h"
#include "core/io/image.h"
#include "editor/docks/filesystem_breadcrumbs.h"
#include "editor/docks/filesystem_dock.h"
#include "editor/docks/filesystem_foot.h"
#include "scene/resources/image_texture.h"
#include "scene/stage/stage.h"
#include "scene/stage/window.h"
#include "scene/ui/label.h"
#include "scene/ui/line_edit.h"
#include "tests/click_helpers.h"
#include "tests/signal_watcher.h"

namespace TestEditorFilesLook {

// Names the project for one case.
struct ProjectName {
	const Variant before = ProjectSettings::get_singleton()->get_setting("application/config/name");
	explicit ProjectName(const String &in_name) { ProjectSettings::get_singleton()->set_setting("application/config/name", in_name); }
	~ProjectName() { ProjectSettings::get_singleton()->set_setting("application/config/name", before); }
};

// A control shown on the stage for one case.
template <typename T>
struct Shown {
	T *control = heap_new(T);

	Shown() {
		control->set_size(Size2(600, 200));
		Stage::get_singleton()->get_root()->add_child(control);
		MessageQueue::get_singleton()->flush();
	}

	~Shown() { heap_delete(control); }
};

static PackedStringArray button_texts(const Entity *in_from) {
	PackedStringArray texts;
	for (int i = 0; i < in_from->get_child_count(); i++) {
		const Entity *child = in_from->get_child(i);
		const Button *button = Object::cast_to<Button>(child);
		if (button != nullptr && button->is_visible_in_stage() && !button->get_text().is_empty()) {
			texts.push_back(button->get_text());
		}
		texts.append_array(button_texts(child));
	}
	return texts;
}

TEST_CASE("[Editor] The files path starts at the project and names each folder") {
	const ProjectName name("Lantern Cove");
	const Shown<FileSystemBreadcrumbs> path;
	path.control->set_folder("res://cove/props/");
	MessageQueue::get_singleton()->flush();
	CHECK(button_texts(path.control) == PackedStringArray({ "Lantern Cove", "cove", "props" }));
}

TEST_CASE("[Editor] A project with no name still has a files path") {
	const ProjectName name("");
	CHECK(FileSystemBreadcrumbs::get_project_label() == "Project");
}

TEST_CASE("[Editor] Pressing a folder in the files path asks for that folder") {
	const ProjectName name("Lantern Cove");
	const Shown<FileSystemBreadcrumbs> path;
	path.control->set_folder("res://cove/props");
	MessageQueue::get_singleton()->flush();

	SIGNAL_WATCH(path.control, "path_chosen");
	TestClicks::click(TestClicks::find_button(path.control, "cove"));
	SIGNAL_CHECK("path_chosen", { { "res://cove/" } });
	SIGNAL_UNWATCH(path.control, "path_chosen");
}

TEST_CASE("[Editor] A files path is shown and typed without res://") {
	CHECK(FileSystemBreadcrumbs::get_shown_path("res://cove/props/lantern.glb") == "cove/props/lantern.glb");
	CHECK(FileSystemBreadcrumbs::get_real_path("cove/props") == "res://cove/props");
	CHECK(FileSystemBreadcrumbs::get_real_path("res://cove") == "res://cove");

	const Shown<FileSystemBreadcrumbs> path;
	path.control->set_folder("res://cove/props/");
	path.control->start_typing();
	LineEdit *typed = TestClicks::find_first<LineEdit>(path.control);
	REQUIRE(typed != nullptr);
	CHECK(typed->is_visible_in_stage());
	CHECK(typed->get_text() == "cove/props/");

	SIGNAL_WATCH(path.control, "path_chosen");
	typed->emit_signal("text_submitted", String("cove"));
	SIGNAL_CHECK("path_chosen", { { "res://cove" } });
	CHECK_FALSE(typed->is_visible_in_stage());
	SIGNAL_UNWATCH(path.control, "path_chosen");
}

TEST_CASE("[Editor] The files foot shows a short path and copies the real one") {
	const Shown<FileSystemFoot> foot;
	foot.control->set_file("res://cove/props/lantern.glb", "Packed scene");
	foot.control->set_item_count(30);
	MessageQueue::get_singleton()->flush();

	const auto says = [&foot](const String &in_text) {
		return TestClicks::find_where<Label>(foot.control, [&in_text](const Label *in_label) { return in_label->get_text() == in_text; }) != nullptr;
	};
	CHECK(says("lantern.glb"));
	CHECK(says("cove/props/lantern.glb"));
	CHECK(says("30 items"));

	TestClicks::click(TestClicks::find_button(foot.control, "Copy path"));
	CHECK(DisplaySystem::get_singleton()->clipboard_get() == "res://cove/props/lantern.glb");
}

TEST_CASE("[Editor] The files foot names the project for its root folder") {
	const ProjectName name("Lantern Cove");
	const Shown<FileSystemFoot> foot;
	foot.control->set_file("res://", "Folder");
	MessageQueue::get_singleton()->flush();

	const auto says = [&foot](const String &in_text) {
		return TestClicks::find_where<Label>(foot.control, [&in_text](const Label *in_label) { return in_label->get_text() == in_text; }) != nullptr;
	};
	CHECK(says("Lantern Cove"));
	CHECK_FALSE(says("res:"));
}

TEST_CASE("[Editor] A narrow files foot keeps the name and drops the path") {
	const Shown<FileSystemFoot> foot;
	foot.control->set_size(Size2(280, 40));
	foot.control->set_file("res://cove/props/lantern.glb", "Packed scene");
	MessageQueue::get_singleton()->flush();

	const auto shows = [&foot](const String &in_text) {
		const Label *label = TestClicks::find_where<Label>(foot.control, [&in_text](const Label *in_label) { return in_label->get_text() == in_text; });
		return label != nullptr && label->is_visible_in_stage();
	};
	CHECK(shows("lantern.glb"));
	CHECK_FALSE(shows("cove/props/lantern.glb"));
	Button *copy = TestClicks::find_where<Button>(foot.control, [](const Button *in_button) { return in_button->get_tooltip_text() == "Copy path"; });
	REQUIRE(copy != nullptr);
	CHECK(copy->get_text().is_empty());

	foot.control->set_size(Size2(700, 40));
	MessageQueue::get_singleton()->flush();
	CHECK(shows("cove/props/lantern.glb"));
}

// Lets a case ask how much room a row keeps for its count.
struct CountingTree : public FileSystemTree {
	using FileSystemTree::_get_row_tail_width;
};

TEST_CASE("[Editor] A folder in the files tree keeps room for how many files it holds") {
	const Shown<CountingTree> tree;
	TreeItem *folder = tree.control->create_item();
	TreeItem *empty = tree.control->create_item(folder);
	FileSystemTree::set_file_count(folder, 4);
	FileSystemTree::set_file_count(empty, 0);

	CHECK(FileSystemTree::get_count_text(folder) == "4");
	CHECK(FileSystemTree::get_count_text(empty).is_empty());
	CHECK(tree.control->_get_row_tail_width(folder) > 0);
	CHECK(tree.control->_get_row_tail_width(empty) == 0);
}

// Records where a grid item says its icon and label go.
struct TileList : public ItemList {
	ItemTile drawn;

	virtual void _draw_tile_backdrop(const ItemTile &in_tile) override { drawn = in_tile; }
};

TEST_CASE("[Editor] A grid item tells its list where the icon and label go") {
	const Shown<TileList> list;
	list.control->set_icon_mode(ItemList::ICON_MODE_TOP);
	list.control->set_fixed_icon_size(Size2i(64, 64));
	list.control->set_fixed_column_width(96);
	list.control->add_item("lantern.glb", ImageTexture::create_from_image(Image::create_empty(16, 16, false, Image::FORMAT_RGBA8)));
	MessageQueue::get_singleton()->flush();

	CHECK(list.control->drawn.index == 0);
	CHECK(list.control->drawn.icon_box.size == Size2(64, 64));
	CHECK(list.control->drawn.label_box.position.y >= list.control->drawn.icon_box.get_end().y);
	CHECK(list.control->drawn.label_box.size.y > 0);
}

} // namespace TestEditorFilesLook

#endif // TOOLS_ENABLED
