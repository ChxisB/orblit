/**************************************************************************/
/*  graph_open_scripts.cpp                                                */

#include "graph_open_scripts.h"

#include "core/object/callable_mp.h"
#include "editor/editor_node.h"
#include "editor/script/script_editor_plugin.h"
#include "editor/widgets/filter_line_edit.h"
#include "scene/scene_string_names.h"
#include "scene/ui/item_list.h"

void GraphOpenScripts::_fill() {
	list->clear();
	// A graph editor made on its own, as a test makes one, has no Logic screen around it.
	if (ScriptEditor::get_singleton() == nullptr) {
		return;
	}
	// An empty filter shows every row, and containsn of an empty string finds nothing.
	const String text = filter->get_text();
	for (const Ref<Script> &script : ScriptEditor::get_singleton()->get_open_scripts()) {
		const String path = script->get_path();
		const String name = path.is_empty() ? TTR("[unsaved]") : path.get_file();
		if (!text.is_empty() && !name.containsn(text)) {
			continue;
		}
		const int index = list->add_item(name, EditorNode::get_singleton()->get_object_icon(script.ptr()));
		list->set_item_tooltip(index, path.is_empty() ? TTR("Unsaved file.") : path);
		list->set_item_metadata(index, script);
		if (script.ptr() == current.ptr()) {
			list->select(index);
		}
	}
}

void GraphOpenScripts::_on_item_selected(int in_index) {
	ScriptEditor::get_singleton()->edit(Ref<Resource>(list->get_item_metadata(in_index)));
}

void GraphOpenScripts::update_list(const Ref<Resource> &in_current) {
	current = in_current;
	_fill();
}

GraphOpenScripts::GraphOpenScripts() {
	filter = heap_new(FilterLineEdit);
	filter->set_placeholder(TTRC("Filter Scripts"));
	filter->set_accessibility_name(TTRC("Filter Scripts"));
	filter->connect(SCENE_NAME(text_changed), member_callable(this, &GraphOpenScripts::_fill).unbind(1));
	add_child(filter);

	list = heap_new(ItemList);
	list->set_v_size_flags(SIZE_EXPAND_FILL);
	list->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	list->set_accessibility_name(TTRC("Open Scripts"));
	list->connect(SCENE_NAME(item_selected), member_callable(this, &GraphOpenScripts::_on_item_selected));
	add_child(list);
	filter->set_forward_control(list);
}
