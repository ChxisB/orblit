/**************************************************************************/
/*  graph_script_sidebar.h                                                */

#pragma once

#include "core/variant/callable.h"
#include "core/variant/dictionary.h"
#include "scene/ui/box_container.h"

class GraphNameList;
class Tree;
class TreeItem;

// The functions, variables and signals of a graph script. A click on a function picks it. Every other
// change goes to the edit callback as a method of the script and its arguments.
// An Object variable can name the entity or resource class it holds, picked from a list.
class GraphScriptSidebar : public VBoxContainer {
	ORBLIT_CLASS(GraphScriptSidebar, VBoxContainer);

	enum Group {
		FUNCTIONS,
		VARIABLES,
		SIGNALS,
	};

	enum Column {
		NAME,
		TYPE,
		CLASS,
		DEFAULT,
		EXPORT,
		COLUMN_COUNT,
	};

	enum ButtonId {
		ADD,
		REMOVE,
		CLEAR_CLASS,
	};

	Tree *tree = nullptr;
	GraphNameList *class_list = nullptr;
	Callable on_edit;
	Callable on_function_picked;
	Dictionary document;
	String picked_function;

	void _fill();
	TreeItem *_add_group(const String &in_title, Group in_group_arg);
	void _add_function_items(TreeItem *in_group_arg);
	void _add_variable_items(TreeItem *in_group_arg);
	void _add_class_cell(TreeItem *in_item, const Dictionary &in_variable);
	void _add_signal_items(TreeItem *in_group_arg);
	String _make_unique_name(const TreeItem *in_group_arg, const String &in_base) const;
	void _add_to(const TreeItem *in_group_arg);
	void _on_button_clicked(TreeItem *in_item, int in_column, int in_id_arg, int in_mouse_button);
	void _on_item_edited();
	void _on_variable_edited(const TreeItem *in_item, const String &in_name_arg);
	void _on_class_cell_clicked();
	void _on_class_picked(const String &in_class, const String &in_variable);
	void _on_item_selected();

protected:
	void _notification(int in_what);

public:
	void show_document(const Dictionary &in_document, const String &in_function);

	GraphScriptSidebar(const Callable &in_on_edit, const Callable &in_on_function_picked);
};
