/**************************************************************************/
/*  graph_script_sidebar.h                                                */

#pragma once

#include "core/containers/hash_map.h"
#include "core/variant/callable.h"
#include "core/variant/dictionary.h"
#include "scene/ui/box_container.h"

class FilterLineEdit;
class GraphNameList;
class Texture2D;
class Tree;
class TreeItem;

// The functions, variables or signals of a graph script, one group at a time under a heading like the
// Inspector's. A click on a function picks it. Every other change goes to the edit callback as a method of the
// script and its arguments. A variable shows its type and whether the Inspector shows it. Its default and, for
// an Object, the entity or resource class it holds, fold out below it.
class GraphScriptSidebar : public VBoxContainer {
	ORBLIT_CLASS(GraphScriptSidebar, VBoxContainer);

public:
	enum Group {
		FUNCTIONS,
		VARIABLES,
		SIGNALS,
	};

private:
	enum Column {
		NAME,
		VALUE,
		ACTIONS,
		COLUMN_COUNT,
	};

	enum Detail {
		DEFAULT,
		CLASS,
	};

	enum ButtonId {
		ADD,
		REMOVE,
		CLEAR_CLASS,
		TOGGLE_EXPORT,
	};

	FilterLineEdit *filter = nullptr;
	Tree *tree = nullptr;
	GraphNameList *type_list = nullptr;
	Callable on_edit;
	Callable on_function_picked;
	Dictionary document;
	String picked_function;
	Group shown = FUNCTIONS;
	HashMap<String, bool> folds;

	void _fill();
	bool _is_shown(const String &in_name_arg) const;
	Group _get_group(const TreeItem *in_item) const;
	String _get_fold_key(const TreeItem *in_item) const;
	void _remember_folds();
	void _apply_fold(TreeItem *in_item, bool in_default);
	TreeItem *_add_group(const String &in_title, Group in_group_arg);
	TreeItem *_add_row(TreeItem *in_group_arg, const String &in_name_arg, const Ref<Texture2D> &in_icon);
	TreeItem *_add_detail(TreeItem *in_variable, const String &in_label, Detail in_detail);
	void _add_function_items(TreeItem *in_group_arg);
	void _add_variable_items(TreeItem *in_group_arg);
	void _add_class_row(TreeItem *in_item, const Dictionary &in_variable);
	void _add_signal_items(TreeItem *in_group_arg);
	String _make_unique_name(const TreeItem *in_group_arg, const String &in_base) const;
	void _add_to(const TreeItem *in_group_arg);
	void _on_button_clicked(TreeItem *in_item, int in_column, int in_id_arg, int in_mouse_button);
	void _on_item_edited();
	void _on_variable_edited(const TreeItem *in_item, const String &in_name_arg);
	void _on_value_cell_clicked();
	void _on_type_picked(const String &in_type_arg, const String &in_variable);
	void _on_class_picked(const String &in_class, const String &in_variable);
	void _on_item_selected();

protected:
	void _notification(int in_what);

public:
	void show_document(const Dictionary &in_document, const String &in_function);
	void show_group(Group in_group_arg);

	GraphScriptSidebar(const Callable &in_on_edit, const Callable &in_on_function_picked);
};
