/**************************************************************************/
/*  prefab_editor_plugin.cpp                                              */

#include "prefab_editor_plugin.h"

#include "core/object/callable_mp.h"
#include "editor/editor_node.h"
#include "scene/resources/prefab.h"

void PrefabEditor::_on_open_scene_pressed() {
	// Using deferred call because changing scene updates the Inspector and thus destroys this plugin.
	member_callable(EditorNode::get_singleton(), &EditorNode::open_scene).call_deferred(prefab->get_path(), false, false, false);
}

PrefabEditor::PrefabEditor(Ref<Prefab> &in_prefab) {
	prefab = in_prefab;

	EditorInspectorActionButton *open_scene_button = heap_new(EditorInspectorActionButton(TTRC("Open Scene"), CACHED_NAME("Prefab")));
	open_scene_button->connect(SCENE_NAME(pressed), member_callable(this, &PrefabEditor::_on_open_scene_pressed));
	open_scene_button->set_disabled(!prefab->get_path().get_file().is_valid_filename());
	add_child(open_scene_button);

	add_child(heap_new(Control)); // Add padding before the regular properties.
}

///////////////////////

bool EditorInspectorPluginPrefab::can_handle(Object *in_object) {
	return Object::cast_to<Prefab>(in_object) != nullptr;
}

void EditorInspectorPluginPrefab::parse_begin(Object *in_object) {
	Ref<Prefab> prefab(in_object);
	PrefabEditor *editor = heap_new(PrefabEditor(prefab));
	add_custom_control(editor);
}

///////////////////////

PrefabEditorPlugin::PrefabEditorPlugin() {
	Ref<EditorInspectorPluginPrefab> plugin;
	plugin.instantiate();
	add_inspector_plugin(plugin);
}
