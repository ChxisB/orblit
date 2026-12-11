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
	bool _is_shown(const String &p_name) const;
	Group _get_group(const TreeItem *p_item) const;
	String _get_fold_key(const TreeItem *p_item) const;
	void _remember_folds();
	void _apply_fold(TreeItem *p_item, bool p_default);
	TreeItem *_add_group(const String &p_title, Group p_group);
	TreeItem *_add_row(TreeItem *p_group, const String &p_name, const Ref<Texture2D> &p_icon);
	TreeItem *_add_detail(TreeItem *p_variable, const String &p_label, Detail p_detail);
	void _add_function_items(TreeItem *p_group);
	void _add_variable_items(TreeItem *p_group);
	void _add_class_row(TreeItem *p_item, const Dictionary &p_variable);
	void _add_signal_items(TreeItem *p_group);
	String _make_unique_name(const TreeItem *p_group, const String &p_base) const;
	void _add_to(const TreeItem *p_group);
	void _on_button_clicked(TreeItem *p_item, int p_column, int p_id, int p_mouse_button);
	void _on_item_edited();
	void _on_variable_edited(const TreeItem *p_item, const String &p_name);
	void _on_value_cell_clicked();
	void _on_type_picked(const String &p_type, const String &p_variable);
	void _on_class_picked(const String &p_class, const String &p_variable);
	void _on_item_selected();

protected:
	void _notification(int p_what);

public:
	void show_document(const Dictionary &p_document, const String &p_function);
	void show_group(Group p_group);

	GraphScriptSidebar(const Callable &p_on_edit, const Callable &p_on_function_picked);
};
