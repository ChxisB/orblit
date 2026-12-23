/**************************************************************************/
/*  test_graph_node.cpp                                                   */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_graph_node)

#ifndef ADVANCED_GUI_DISABLED

#include "scene/resources/style_box_flat.h"
#include "scene/stage/stage.h"
#include "scene/stage/window.h"
#include "scene/ui/graph_node.h"
#include "tests/signal_watcher.h"

namespace TestGraphNode {

TEST_CASE("[GraphNode][Stage]") {
	SUBCASE("[GraphNode] Graph Entity only child on delete should not cause error.") {
		// Setup.
		GraphNode *test_node = heap_new(GraphNode);
		test_node->set_name("Graph Entity");
		Control *test_child = heap_new(Control);
		test_child->set_name("child");
		test_node->add_child(test_child);

		// Test.
		test_node->remove_child(test_child);
		CHECK(test_node->get_child_count(false) == 0);

		heap_delete(test_child);
		heap_delete(test_node);
	}
}

static const Color NO_TINT(1, 1, 1, 1);

static void set_input(GraphNode *in_node, bool in_enabled) {
	in_node->set_slot(0, in_enabled, 0, NO_TINT, false, 0, NO_TINT);
}

TEST_CASE("[GraphNode][Stage] A slot's settings stay with its row") {
	Ref<StyleBoxFlat> box;
	box.instantiate();
	box->set_content_margin_all(7);
	GraphNode *node = heap_new(GraphNode);
	node->add_theme_style_override("slot", box);
	Entity *not_a_row = heap_new(Entity);
	node->add_child(not_a_row);
	Control *row = heap_new(Control);
	row->set_custom_minimum_size(Size2(40, 10));
	node->add_child(row);
	Stage::get_singleton()->get_root()->add_child(node);

	SUBCASE("A child that takes no row does not shift the boxes") {
		node->set_slot(0, true, 0, NO_TINT, false, 0, NO_TINT, Ref<Texture2D>(), Ref<Texture2D>(), false);
		Stage::get_singleton()->process(0);
		const float unboxed_left = row->get_position().x;

		node->set_slot_draw_stylebox(0, true);
		Stage::get_singleton()->process(0);
		CHECK(row->get_position().x == unboxed_left + 7);
	}

	SUBCASE("A slot with no ports can still hide its box") {
		node->move_child(not_a_row, -1);
		node->set_slot(0, false, 0, NO_TINT, false, 0, NO_TINT, Ref<Texture2D>(), Ref<Texture2D>(), false);
		Stage::get_singleton()->process(0);
		CHECK_FALSE(node->is_slot_draw_stylebox(0));
	}

	SUBCASE("Dropping a slot's ports tells the graph") {
		set_input(node, true);
		CHECK(node->get_input_port_count() == 1);

		SIGNAL_WATCH(node, "slot_updated");
		set_input(node, false);
		CHECK(node->get_input_port_count() == 0);
		SIGNAL_CHECK("slot_updated", { { 0 } });

		set_input(node, true);
		SIGNAL_DISCARD("slot_updated");
		node->clear_slot(0);
		SIGNAL_CHECK("slot_updated", { { 0 } });
		SIGNAL_UNWATCH(node, "slot_updated");
	}

	SUBCASE("Editing a slot property keeps its metadata") {
		set_input(node, true);
		node->set_slot_metadata_left(0, "kept");
		node->set("slot/0/left_type", 3);
		CHECK(node->get_slot_type_left(0) == 3);
		CHECK(node->get_slot_metadata_left(0) == Variant("kept"));
	}

	heap_delete(node);
}

} // namespace TestGraphNode

#endif // ADVANCED_GUI_DISABLED
