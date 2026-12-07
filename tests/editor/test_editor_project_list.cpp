/**************************************************************************/
/*  test_editor_project_list.cpp                                          */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_editor_project_list)

#ifdef TOOLS_ENABLED

#include "editor/project_manager/project_list.h"
#include "editor/project_manager/project_tag.h"
#include "scene/ui/label.h"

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

} // namespace TestEditorProjectList

#endif // TOOLS_ENABLED
