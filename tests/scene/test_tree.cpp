/**************************************************************************/
/*  test_tree.cpp                                                         */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_tree)

#ifndef ADVANCED_GUI_DISABLED

#include "scene/resources/image_texture.h"
#include "scene/stage/stage.h"
#include "scene/stage/window.h"
#include "scene/ui/tree.h"

namespace TestTree {

// Owns one heap tree. Copying would delete it twice, so copies are deleted and moves are not declared.
// Staged trees extend it, so it is open on purpose.
struct TreeOwner {
	Tree *tree = heap_new(Tree);

	TreeOwner() = default;
	TreeOwner(const TreeOwner &) = delete;
	TreeOwner &operator=(const TreeOwner &) = delete;
	~TreeOwner() { heap_delete(tree); }
};

// A tree that sits under the stage root with a fixed size, so layout queries have rows to answer.
struct StagedTree final : TreeOwner {
	explicit StagedTree(const Size2 &in_size) {
		Stage::get_singleton()->get_root()->add_child(tree);
		tree->set_size(in_size);
	}
};

// A root with three children in a row.
struct FlatTree final : TreeOwner {
	TreeItem *root = tree->create_item();
	TreeItem *first = tree->create_item(root);
	TreeItem *second = tree->create_item(root);
	TreeItem *third = tree->create_item(root);
};

// The flat tree with three children under the second row.
struct NestedTree final : TreeOwner {
	TreeItem *root = tree->create_item();
	TreeItem *first = tree->create_item(root);
	TreeItem *second = tree->create_item(root);
	TreeItem *third = tree->create_item(root);
	TreeItem *inner_first = tree->create_item(second);
	TreeItem *inner_second = tree->create_item(second);
	TreeItem *inner_third = tree->create_item(second);
};

// The six neighbors an item can report without wrapping. A null link means there is none.
struct Links {
	TreeItem *next;
	TreeItem *next_visible;
	TreeItem *next_in_tree;
	TreeItem *prev;
	TreeItem *prev_visible;
	TreeItem *prev_in_tree;
};

// The four neighbors an item reports when the walk wraps around the ends of the tree.
struct WrappedLinks {
	TreeItem *next_visible;
	TreeItem *next_in_tree;
	TreeItem *prev_visible;
	TreeItem *prev_in_tree;
};

void expect_links(TreeItem *in_item, const Links &in_links, const char *in_name) {
	CHECK_MESSAGE(in_item->get_next() == in_links.next, vformat("get_next of %s.", in_name));
	CHECK_MESSAGE(in_item->get_next_visible() == in_links.next_visible, vformat("get_next_visible of %s.", in_name));
	CHECK_MESSAGE(in_item->get_next_in_tree() == in_links.next_in_tree, vformat("get_next_in_tree of %s.", in_name));
	CHECK_MESSAGE(in_item->get_prev() == in_links.prev, vformat("get_prev of %s.", in_name));
	CHECK_MESSAGE(in_item->get_prev_visible() == in_links.prev_visible, vformat("get_prev_visible of %s.", in_name));
	CHECK_MESSAGE(in_item->get_prev_in_tree() == in_links.prev_in_tree, vformat("get_prev_in_tree of %s.", in_name));
}

void expect_wrapped_links(TreeItem *in_item, const WrappedLinks &in_links, const char *in_name) {
	CHECK_MESSAGE(in_item->get_next_visible(true) == in_links.next_visible, vformat("Wrapped get_next_visible of %s.", in_name));
	CHECK_MESSAGE(in_item->get_next_in_tree(true) == in_links.next_in_tree, vformat("Wrapped get_next_in_tree of %s.", in_name));
	CHECK_MESSAGE(in_item->get_prev_visible(true) == in_links.prev_visible, vformat("Wrapped get_prev_visible of %s.", in_name));
	CHECK_MESSAGE(in_item->get_prev_in_tree(true) == in_links.prev_in_tree, vformat("Wrapped get_prev_in_tree of %s.", in_name));
}

void expect_children(TreeItem *in_parent, std::initializer_list<TreeItem *> in_order) {
	CHECK(in_parent->get_child_count() == int(in_order.size()));
	int position = 0;
	for (TreeItem *wanted : in_order) {
		CHECK_MESSAGE(in_parent->get_child(position) == wanted, vformat("Child %d is the wrong item.", position));
		position++;
	}
}

TEST_CASE("[Stage][Tree] An item created without a parent goes under the root") {
	TreeOwner owner;
	TreeItem *root = owner.tree->create_item();

	TreeItem *first = owner.tree->create_item();
	TreeItem *second = owner.tree->create_item(root);

	expect_children(root, { first, second });
}

TEST_CASE("[Stage][Tree] An item can be created at a chosen position") {
	TreeOwner owner;
	TreeItem *root = owner.tree->create_item();

	TreeItem *last = owner.tree->create_item(root);
	TreeItem *head = owner.tree->create_item(root, 0);
	TreeItem *middle = owner.tree->create_item(root, 1);

	expect_children(root, { head, middle, last });
}

TEST_CASE("[Stage][Tree] A removed child can be added again at the end") {
	FlatTree flat;

	flat.root->remove_child(flat.first);
	expect_children(flat.root, { flat.second, flat.third });

	flat.root->add_child(flat.first);
	expect_children(flat.root, { flat.second, flat.third, flat.first });

	TreeItem *created = flat.root->create_child();
	expect_children(flat.root, { flat.second, flat.third, flat.first, created });
}

TEST_CASE("[Stage][Tree] Moving an item before another changes where later items are created") {
	FlatTree flat;

	flat.third->move_before(flat.second);
	TreeItem *at_head = flat.tree->create_item(flat.root, 0);
	TreeItem *in_the_middle = flat.tree->create_item(flat.root, 2);

	expect_children(flat.root, { at_head, flat.first, in_the_middle, flat.third, flat.second });
}

TEST_CASE("[Stage][Tree] Clearing the children empties the row") {
	TreeOwner owner;
	TreeItem *root = owner.tree->create_item();
	for (int i = 0; i < 12; i++) {
		owner.tree->create_item();
	}
	CHECK(root->get_child_count() == 12);

	root->clear_children();

	CHECK(root->get_child_count() == 0);
}

TEST_CASE("[Stage][Tree] The last item is the deepest last descendant") {
	TreeOwner owner;
	TreeItem *root = owner.tree->create_item();
	TreeItem *last = nullptr;
	for (int i = 0; i < 12; i++) {
		last = owner.tree->create_item();
	}
	CHECK(root->get_child_count() == 12);
	CHECK(owner.tree->get_last_item() == last);

	TreeItem *parent_of_nested = last;
	for (int i = 0; i < 6; i++) {
		last = owner.tree->create_item(parent_of_nested);
	}
	CHECK(owner.tree->get_last_item() == last);
}

TEST_CASE("[Stage][Tree] The last item follows removing and adding the last child") {
	TreeOwner owner;
	TreeItem *root = owner.tree->create_item();
	TreeItem *earlier = owner.tree->create_item(root);
	TreeItem *latest = owner.tree->create_item(root);
	CHECK(owner.tree->get_last_item() == latest);

	root->remove_child(latest);
	CHECK(root->get_child_count() == 1);
	CHECK(owner.tree->get_last_item() == earlier);

	root->add_child(latest);
	CHECK(root->get_child_count() == 2);
	CHECK(owner.tree->get_last_item() == latest);
}

TEST_CASE("[Stage][Tree] Neighbors in a flat tree") {
	FlatTree flat;

	expect_links(flat.root, { nullptr, flat.first, flat.first, nullptr, nullptr, nullptr }, "root");
	expect_links(flat.first, { flat.second, flat.second, flat.second, nullptr, flat.root, flat.root }, "first");
	expect_links(flat.second, { flat.third, flat.third, flat.third, flat.first, flat.first, flat.first }, "second");
	expect_links(flat.third, { nullptr, nullptr, nullptr, flat.second, flat.second, flat.second }, "third");
}

TEST_CASE("[Stage][Tree] A hidden root is skipped when walking backwards") {
	FlatTree flat;
	flat.tree->set_hide_root(true);

	expect_links(flat.root, { nullptr, flat.first, flat.first, nullptr, nullptr, nullptr }, "root");
	expect_links(flat.first, { flat.second, flat.second, flat.second, nullptr, nullptr, nullptr }, "first");
	expect_links(flat.second, { flat.third, flat.third, flat.third, flat.first, flat.first, flat.first }, "second");
	expect_links(flat.third, { nullptr, nullptr, nullptr, flat.second, flat.second, flat.second }, "third");
}

TEST_CASE("[Stage][Tree] Neighbors around an expanded item with children") {
	NestedTree nested;

	expect_links(nested.first, { nested.second, nested.second, nested.second, nullptr, nested.root, nested.root }, "first");
	expect_links(nested.second, { nested.third, nested.inner_first, nested.inner_first, nested.first, nested.first, nested.first }, "second");
	expect_links(nested.inner_first, { nested.inner_second, nested.inner_second, nested.inner_second, nullptr, nested.second, nested.second }, "inner first");
	expect_links(nested.inner_second, { nested.inner_third, nested.inner_third, nested.inner_third, nested.inner_first, nested.inner_first, nested.inner_first }, "inner second");
	expect_links(nested.inner_third, { nullptr, nested.third, nested.third, nested.inner_second, nested.inner_second, nested.inner_second }, "inner third");
	expect_links(nested.third, { nullptr, nullptr, nullptr, nested.second, nested.inner_third, nested.inner_third }, "third");
}

TEST_CASE("[Stage][Tree] A collapsed item hides its children from visible walks only") {
	NestedTree nested;
	nested.second->set_collapsed(true);

	CHECK(nested.second->get_next_visible() == nested.third);
	CHECK(nested.second->get_next_in_tree() == nested.inner_first);
	CHECK(nested.third->get_prev_visible() == nested.second);
	CHECK(nested.third->get_prev_in_tree() == nested.inner_third);
}

TEST_CASE("[Stage][Tree] Wrapping joins the last item to the root") {
	FlatTree flat;

	expect_wrapped_links(flat.root, { flat.first, flat.first, flat.third, flat.third }, "root");
	expect_wrapped_links(flat.first, { flat.second, flat.second, flat.root, flat.root }, "first");
	expect_wrapped_links(flat.second, { flat.third, flat.third, flat.first, flat.first }, "second");
	expect_wrapped_links(flat.third, { flat.root, flat.root, flat.second, flat.second }, "third");
}

TEST_CASE("[Stage][Tree] Wrapping past a hidden root lands on the last item") {
	FlatTree flat;
	flat.tree->set_hide_root(true);

	expect_wrapped_links(flat.root, { flat.first, flat.first, flat.third, flat.third }, "root");
	expect_wrapped_links(flat.first, { flat.second, flat.second, flat.third, flat.third }, "first");
	expect_wrapped_links(flat.second, { flat.third, flat.third, flat.first, flat.first }, "second");
	expect_wrapped_links(flat.third, { flat.root, flat.root, flat.second, flat.second }, "third");
}

TEST_CASE("[Stage][Tree] Wrapping walks into and out of nested children") {
	NestedTree nested;

	expect_wrapped_links(nested.first, { nested.second, nested.second, nested.root, nested.root }, "first");
	expect_wrapped_links(nested.second, { nested.inner_first, nested.inner_first, nested.first, nested.first }, "second");
	expect_wrapped_links(nested.inner_first, { nested.inner_second, nested.inner_second, nested.second, nested.second }, "inner first");
	expect_wrapped_links(nested.inner_third, { nested.third, nested.third, nested.inner_second, nested.inner_second }, "inner third");
	expect_wrapped_links(nested.third, { nested.root, nested.root, nested.inner_third, nested.inner_third }, "third");
}

TEST_CASE("[Stage][Tree] A drop beside a child of a hidden root may land above or below it") {
	StagedTree staged(Size2(300, 300));
	staged.tree->set_hide_root(true);
	staged.tree->set_drop_mode_flags(Tree::DROP_MODE_ON_ITEM | Tree::DROP_MODE_INBETWEEN);
	TreeItem *root = staged.tree->create_item();
	TreeItem *first = staged.tree->create_item(root);
	staged.tree->create_item(root);
	MessageQueue::get_singleton()->flush();

	// Both points sit in the indent space, left of the content of the first item.
	const Rect2 row = staged.tree->get_item_rect(first);
	const Point2 upper_half = row.position + Point2(1, 2);
	const Point2 lower_half = row.position + Point2(1, row.size.height - 2);

	// The hidden root has no row of its own, so its children can take a sibling above them.
	CHECK(staged.tree->get_drop_section_at_position(upper_half) == -1);
	CHECK(staged.tree->get_drop_section_at_position(lower_half) == 1);
}

TEST_CASE("[Stage][Tree] Scrolling to an item keeps it below the sticky rows") {
	StagedTree staged(Size2(300, 200));
	staged.tree->set_hide_root(true);
	staged.tree->add_theme_constant_override("scroll_max_sticky_items", 2);
	TreeItem *root = staged.tree->create_item();
	TreeItem *parent = staged.tree->create_item(root);
	Vector<TreeItem *> children;
	for (int i = 0; i < 50; i++) {
		children.push_back(staged.tree->create_item(parent));
	}
	MessageQueue::get_singleton()->flush();

	// The parent sticks once its children scroll past it. Drawing is what finds the sticky rows.
	staged.tree->scroll_to_item(children[35]);
	staged.tree->notification(Control::NOTIFICATION_DRAW);
	const float sticky_height = staged.tree->get_item_rect(parent).size.height;

	// A row just above the view is scrolled back in, under the sticky parent.
	TreeItem *revealed = children[25];
	staged.tree->scroll_to_item(revealed);
	staged.tree->notification(Control::NOTIFICATION_DRAW);
	CHECK(staged.tree->get_item_rect(revealed).position.y >= sticky_height);
}

TEST_CASE("[Stage][Tree] A cell that runs on to the right stops at a cell with buttons") {
	StagedTree staged(Size2(300, 200));
	staged.tree->set_columns(2);
	staged.tree->set_hide_root(true);
	TreeItem *item = staged.tree->create_item(staged.tree->create_item());
	item->set_text(0, "label");
	item->set_expand_right(0, true);
	item->add_button(1, ImageTexture::create_from_image(Image::create_empty(16, 16, false, Image::FORMAT_RGBA8)), 9);
	MessageQueue::get_singleton()->flush();

	// The second cell is empty but keeps its button, so a click on it presses the button.
	const Point2 on_button = staged.tree->get_item_rect(item, 1, 0).get_center();
	CHECK(staged.tree->get_button_id_at_position(on_button) == 9);
	CHECK(staged.tree->get_column_at_position(on_button) == 1);
}

TEST_CASE("[Stage][Tree] Hit testing skips the columns a cell runs over") {
	StagedTree staged(Size2(400, 200));
	staged.tree->set_columns(3);
	staged.tree->set_hide_root(true);
	TreeItem *item = staged.tree->create_item(staged.tree->create_item());
	item->set_text(0, "label");
	item->set_expand_right(0, true);
	item->set_text(2, "last");
	MessageQueue::get_singleton()->flush();

	CHECK(staged.tree->get_column_at_position(staged.tree->get_item_rect(item, 1).get_center()) == 0);
	CHECK(staged.tree->get_column_at_position(staged.tree->get_item_rect(item, 2).get_center()) == 2);

	MUTE_ERROR_PRINTING;
	item->propagate_check(7); // No such column, so nothing happens.
	UNMUTE_ERROR_PRINTING;
}

TEST_CASE("[Stage][Tree] A walk for a visible row ends when nothing is visible") {
	FlatTree flat;
	flat.root->set_visible(false);

	for (const bool hide_root : { false, true }) {
		flat.tree->set_hide_root(hide_root);
		for (TreeItem *from : { flat.root, flat.first, flat.second, flat.third }) {
			CHECK(from->get_next_visible(true) == nullptr);
			CHECK(from->get_prev_visible(true) == nullptr);
		}
	}
}

TEST_CASE("[Stage][Tree] A removed branch can still be walked and checked") {
	NestedTree nested;
	nested.root->remove_child(nested.second);

	CHECK(nested.inner_third->get_next_in_tree(true) == nullptr);
	CHECK(nested.second->get_prev_in_tree() == nullptr);
	CHECK(nested.second->get_prev_in_tree(true) == nested.inner_third);

	nested.inner_first->set_checked(0, true);
	nested.inner_first->propagate_check(0);
	CHECK(nested.second->is_indeterminate(0));
	nested.second->set_checked(0, true);
	nested.second->propagate_check(0);
	CHECK(nested.inner_third->is_checked(0));

	nested.root->add_child(nested.second); // The tree frees it again.
}

TEST_CASE("[Stage][Tree] A choice list takes its limits from the values it names") {
	TreeOwner owner;
	TreeItem *item = owner.tree->create_item();
	item->set_cell_mode(0, TreeItem::CELL_MODE_RANGE);
	item->set_text(0, "x,y:7,z,w:-3");

	double min = 0.0;
	double max = 0.0;
	double step = 1.0;
	item->get_range_config(0, min, max, step);
	CHECK(min == -3.0);
	CHECK(max == 7.0);
	CHECK(step == 0.0);
}

} // namespace TestTree

#endif // ADVANCED_GUI_DISABLED
