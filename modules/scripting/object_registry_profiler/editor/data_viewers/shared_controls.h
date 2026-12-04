/**************************************************************************/
/*  shared_controls.h                                                     */

#pragma once

#include "scene/ui/box_container.h"
#include "scene/ui/panel_container.h"
#include "scene/ui/tree.h"

class LineEdit;
class MenuButton;

class SpanningHeader : public PanelContainer {
	ORBLIT_CLASS(SpanningHeader, PanelContainer);

public:
	SpanningHeader(const String &in_text);
};

class DarkPanelContainer : public PanelContainer {
	ORBLIT_CLASS(DarkPanelContainer, PanelContainer);

public:
	DarkPanelContainer();
};

// Utility class that creates a filter text box and a sort menu.
// Takes a reference to a tree and applies the sort and filter to the tree.
class TreeSortAndFilterBar : public HBoxContainer {
	ORBLIT_CLASS(TreeSortAndFilterBar, HBoxContainer);

public:
	// The ways a column can be sorted, either alphabetically or numerically.
	enum SortType {
		NUMERIC_SORT = 0,
		ALPHA_SORT,
		SORT_TYPE_MAX
	};

	// Returned when a new sort is added. Each new sort can be either ascending or descending,
	// so we return the index of each sort option.
	struct SortOptionIndexes {
		int ascending;
		int descending;
	};

protected:
	// Context needed to sort the tree in a certain way.
	// Combines a sort type, the column to apply it, and if it's ascending or descending.
	struct SortItem {
		SortItem() {}
		SortItem(int in_id_arg, const String &in_label, SortType in_type_arg, bool in_ascending, int in_column) :
				id(in_id_arg), label(in_label), type(in_type_arg), ascending(in_ascending), column(in_column) {}
		int id = 0;
		String label;
		SortType type = SortType::NUMERIC_SORT;
		bool ascending = false;
		int column = 0;
	};

	struct TreeItemColumn {
		TreeItemColumn() {}
		TreeItemColumn(TreeItem *in_item, int in_column) :
				item(in_item), column(in_column) {}
		TreeItem *item = nullptr;
		int column;
	};

	struct TreeItemAlphaComparator {
		bool operator()(const TreeItemColumn &in_a_arg, const TreeItemColumn &in_b_arg) const {
			return NoCaseComparator()(in_a_arg.item->get_text(in_a_arg.column), in_b_arg.item->get_text(in_b_arg.column));
		}
	};

	struct TreeItemNumericComparator {
		bool operator()(const TreeItemColumn &in_a_arg, const TreeItemColumn &in_b_arg) const {
			return in_a_arg.item->get_text(in_a_arg.column).to_int() < in_b_arg.item->get_text(in_b_arg.column).to_int();
		}
	};

	LineEdit *filter_edit = nullptr;
	MenuButton *sort_button = nullptr;
	Tree *managed_tree = nullptr;
	HashMap<int, SortItem> sort_items;
	int current_sort = 0;

	void _apply_filter(TreeItem *in_current_node = nullptr);
	void _apply_sort();
	void _sort_changed(int in_id_arg);
	void _filter_changed(const String &in_filter);

public:
	TreeSortAndFilterBar(Tree *in_managed_tree, const String &in_filter_placeholder_text);
	void _notification(int in_what);
	SortOptionIndexes add_sort_option(const String &in_new_option, SortType in_sort_type, int in_sort_column, bool in_is_default = false);
	void clear_filter();
	void clear();
	void select_sort(int in_item_id);
	void apply();
};
