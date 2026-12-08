/**************************************************************************/
/*  test_editor_project_list.cpp                                          */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_editor_project_list)

#ifdef TOOLS_ENABLED

#include "editor/file_system/project_card.h"
#include "editor/project_manager/project_list.h"
#include "scene/resources/image_texture.h"
#include "scene/stage/stage.h"
#include "scene/stage/window.h"
#include "scene/ui/grid_container.h"
#include "scene/ui/label.h"
#include "scene/ui/texture_rect.h"

namespace TestEditorProjectList {

TEST_CASE("[Editor][ProjectList] An age reads as words and gives up after a week") {
	CHECK(ProjectList::describe_age(10) == "Just now");
	CHECK(ProjectList::describe_age(-5) == "Just now");
	CHECK(ProjectList::describe_age(60) == "1 minute ago");
	CHECK(ProjectList::describe_age(5 * 3600) == "5 hours ago");
	CHECK(ProjectList::describe_age(26 * 3600) == "Yesterday");
	CHECK(ProjectList::describe_age(3 * 86400) == "3 days ago");
	CHECK(ProjectList::describe_age(8 * 86400).is_empty());
}

TEST_CASE("[Editor][ProjectList] A row shows two tags and counts the rest") {
	ProjectList *list = heap_new(ProjectList);
	ProjectListItemControl *row = heap_new(ProjectListItemControl);
	list->add_child(row);

	PackedStringArray tags;
	tags.push_back("alpha");
	tags.push_back("beta");
	tags.push_back("gamma");
	tags.push_back("delta");
	row->set_tags(tags, list);

	CHECK(row->find_children("*", "ProjectTag", true, false).size() == 2);
	TypedArray<Entity> pills = row->find_children("*", "Label", true, false);
	bool found_count = false;
	for (int i = 0; i < pills.size(); i++) {
		Label *label = Object::cast_to<Label>(pills[i]);
		if (label->get_text() == "+2") {
			found_count = true;
			CHECK(label->get_tooltip_text() == "gamma, delta");
		}
	}
	CHECK(found_count);

	heap_delete(list);
}

TEST_CASE("[Editor][ProjectList] A card picture is the middle of the view at 16:9") {
	for (const Size2i view : { Size2i(1600, 900), Size2i(2000, 450), Size2i(320, 1000), Size2i(3, 1) }) {
		// Green in the middle 16:9 part of the view and blue outside it, so any blue in the card is a bad crop.
		Ref<Image> image = Image::create_empty(view.x, view.y, false, Image::FORMAT_RGBA8);
		image->fill(Color(0, 0, 1));
		const Size2i middle = view.x * 9 > view.y * 16 ? Size2i(view.y * 16 / 9, view.y) : Size2i(view.x, view.x * 9 / 16);
		image->fill_rect(Rect2i((view - middle) / 2, middle), Color(0, 1, 0));

		const Ref<Image> card = ProjectCard::make_image(image);
		CHECK(card->get_width() == ProjectCard::WIDTH);
		CHECK(card->get_height() == ProjectCard::HEIGHT);
		for (const Vector2i pixel : { Vector2i(0, 0), Vector2i(ProjectCard::WIDTH - 1, ProjectCard::HEIGHT - 1), Vector2i(ProjectCard::WIDTH / 2, ProjectCard::HEIGHT / 2) }) {
			CHECK_MESSAGE(card->get_pixel(pixel.x, pixel.y).g > 0.9f, "The card keeps the middle of a ", view, " view.");
			CHECK(card->get_pixel(pixel.x, pixel.y).b < 0.1f);
		}
	}
}

TEST_CASE("[Editor][ProjectList] Cards sit two to a row with the name over the version and the last edit") {
	ProjectList *list = heap_new(ProjectList);
	// The sizes of a control are only kept once it is in the stage.
	Stage::get_singleton()->get_root()->add_child(list);
	list->set_size(Size2(1000, 800));
	GridContainer *grid = Object::cast_to<GridContainer>(list->get_child(0));
	REQUIRE(grid != nullptr);

	ProjectListItemControl *first = heap_new(ProjectListItemControl);
	grid->add_child(first);
	first->set_project_title("Moon base");
	first->set_project_version("2.1");
	first->set_last_edited_info("Yesterday");
	// The picture box takes its height from its width, so the grid sorts twice.
	Stage::get_singleton()->process(0);
	Stage::get_singleton()->process(0);
	CHECK_MESSAGE(Math::abs(first->get_size().x - grid->get_size().x / 2) <= 1, "A lone card keeps to its half of the grid.");

	const Control *picture = Object::cast_to<Control>(first->find_child("ProjectIcon", true, false));
	const Control *name = Object::cast_to<Control>(first->find_child("ProjectName", true, false));
	const Control *version = Object::cast_to<Control>(first->find_child("ProjectVersion", true, false));
	const Label *edited = Object::cast_to<Label>(first->find_child("LastEditedInfo", true, false));
	REQUIRE((picture && name && version && edited));
	CHECK(picture->get_size().y > 0);
	CHECK(picture->get_size().y == Math::round(picture->get_size().x * 9 / 16));
	CHECK(picture->get_global_position().y < name->get_global_position().y);
	CHECK(name->get_global_position().y < version->get_global_position().y);
	CHECK(version->get_global_position().y == edited->get_global_position().y);
	CHECK(version->get_global_position().x < edited->get_global_position().x);
	CHECK(edited->get_horizontal_alignment() == HORIZONTAL_ALIGNMENT_RIGHT);

	ProjectListItemControl *second = heap_new(ProjectListItemControl);
	grid->add_child(second);
	Stage::get_singleton()->process(0);
	CHECK(second->get_position().y == first->get_position().y);
	CHECK(second->get_position().x > first->get_position().x + first->get_size().x);

	first->set_tags(PackedStringArray({ "multiplayer prototype", "procedural terrain" }), list);
	first->set_last_edited_info("Monday 8 December 2026 at 14:32");
	Stage::get_singleton()->process(0);
	CHECK_MESSAGE(grid->get_size().x <= list->get_size().x, "Long tags and a long date wrap instead of widening the grid.");
	CHECK(first->get_size().x == second->get_size().x);

	heap_delete(list);
}

TEST_CASE("[Editor][ProjectList] A card with no picture shows shapes, not an icon") {
	ProjectListItemControl *card = heap_new(ProjectListItemControl);
	Stage::get_singleton()->get_root()->add_child(card);
	Stage::get_singleton()->process(0);
	const TextureRect *picture = Object::cast_to<TextureRect>(card->find_child("ProjectIcon", true, false));
	REQUIRE(picture != nullptr);
	CHECK_MESSAGE(picture->get_texture().is_null(), "The shapes draw where a picture would go.");

	Ref<Image> image = Image::create_empty(16, 9, false, Image::FORMAT_RGB8);
	card->set_project_picture(ImageTexture::create_from_image(image));
	CHECK(picture->get_texture().is_valid());

	heap_delete(card);
}

} // namespace TestEditorProjectList

#endif // TOOLS_ENABLED
