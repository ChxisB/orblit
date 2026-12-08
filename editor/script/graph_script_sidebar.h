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
	TreeItem *_add_group(const String &p_title, Group p_group);
	void _add_function_items(TreeItem *p_group);
	void _add_variable_items(TreeItem *p_group);
	void _add_class_cell(TreeItem *p_item, const Dictionary &p_variable);
	void _add_signal_items(TreeItem *p_group);
	String _make_unique_name(const TreeItem *p_group, const String &p_base) const;
	void _add_to(const TreeItem *p_group);
	void _on_button_clicked(TreeItem *p_item, int p_column, int p_id, int p_mouse_button);
	void _on_item_edited();
	void _on_variable_edited(const TreeItem *p_item, const String &p_name);
	void _on_class_cell_clicked();
	void _on_class_picked(const String &p_class, const String &p_variable);
	void _on_item_selected();

protected:
	void _notification(int p_what);

public:
	void show_document(const Dictionary &p_document, const String &p_function);

	GraphScriptSidebar(const Callable &p_on_edit, const Callable &p_on_function_picked);
};
