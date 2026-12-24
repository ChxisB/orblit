/**************************************************************************/
/*  todo_dock.h                                                           */

#pragma once

#include "core/containers/hash_map.h"
#include "core/containers/vector.h"
#include "editor/docks/todo_scanner.h"
#include "scene/ui/box_container.h"

class Button;
class Tree;
class TreeItem;

// The marked comments of the project's scripts, a group per marker. A double click opens the script at the line.
class TodoDock final : public VBoxContainer {
	ORBLIT_CLASS(TodoDock, VBoxContainer);

	Tree *tree = nullptr;
	VBoxContainer *empty_state = nullptr;
	Button *refresh_button = nullptr;

	Vector<TodoItem> items;
	bool need_refresh = true;

	void _collect(const String &in_dir_arg, const HashMap<String, Vector<String>> &in_delimiters);
	void _add_group(TreeItem *in_root, const String &in_marker);
	Color _get_marker_color(const String &in_marker) const;
	void _refresh();
	void _on_filesystem_changed();
	void _on_item_activated();
	void _build_header();
	void _build_empty_state();

protected:
	void _notification(int in_what);

public:
	TodoDock();
};
