/**************************************************************************/
/*  todo_dock.h                                                           */

#pragma once

#include "core/containers/hash_map.h"
#include "core/containers/vector.h"
#include "editor/docks/editor_dock.h"
#include "editor/docks/todo_scanner.h"

class Button;
class Tree;
class TreeItem;
class VBoxContainer;

// The marked comments of the project's scripts, a group per marker. A double click opens the script at the line.
class TodoDock : public EditorDock {
	ORBLIT_CLASS(TodoDock, EditorDock);

	Tree *tree = nullptr;
	VBoxContainer *empty_state = nullptr;
	Button *refresh_button = nullptr;

	Vector<TodoItem> items;
	bool need_refresh = true;

	void _collect(const String &p_dir, const HashMap<String, Vector<String>> &p_delimiters);
	void _add_group(TreeItem *p_root, const String &p_marker);
	Color _get_marker_color(const String &p_marker) const;
	void _refresh();
	void _on_filesystem_changed();
	void _on_item_activated();

protected:
	void _notification(int p_what);

public:
	TodoDock();
};
