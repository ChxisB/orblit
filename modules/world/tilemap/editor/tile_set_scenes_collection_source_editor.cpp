/**************************************************************************/
/*  tile_set_scenes_collection_source_editor.cpp                          */

#include "tile_set_scenes_collection_source_editor.h"

#include "tile_set_editor.h"

#include "core/io/resource_loader.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "editor/editor_node.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/file_system/editor_file_system.h"
#include "editor/inspector/editor_resource_preview.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_scale.h"
#include "editor/widgets/editor_file_dialog.h"
#include "scene/ui/button.h"
#include "scene/ui/item_list.h"
#include "scene/ui/label.h"
#include "scene/ui/split_container.h"

void TileSetScenesCollectionSourceEditor::TileSetScenesCollectionProxyObject::set_id(int in_id_arg) {
	RETURN_IF(in_id_arg < 0);
	if (source_id == in_id_arg) {
		return;
	}
	RETURN_IF_MSG(tile_set->has_source(in_id_arg), vformat("Cannot change TileSet Scenes Collection source ID. Another TileSet source exists with id %d.", in_id_arg));

	int previous_source = source_id;
	source_id = in_id_arg; // source_id must be updated before, because it's used by the source list update.
	tile_set->set_source_id(previous_source, in_id_arg);
	emit_signal(CoreStringName(changed), "id");
}

int TileSetScenesCollectionSourceEditor::TileSetScenesCollectionProxyObject::get_id() {
	return source_id;
}

bool TileSetScenesCollectionSourceEditor::TileSetScenesCollectionProxyObject::_set(const StringName &in_name_arg, const Variant &in_value) {
	String name = in_name_arg;
	if (name == "name") {
		// Use the resource_name property to store the source's name.
		name = "resource_name";
	}
	bool valid = false;
	tile_set_scenes_collection_source->set(name, in_value, &valid);
	if (valid) {
		emit_signal(CoreStringName(changed), String(name).utf8().get_data());
	}
	return valid;
}

bool TileSetScenesCollectionSourceEditor::TileSetScenesCollectionProxyObject::_get(const StringName &in_name_arg, Variant &out_ret) const {
	if (tile_set_scenes_collection_source.is_null()) {
		return false;
	}
	String name = in_name_arg;
	if (name == "name") {
		// Use the resource_name property to store the source's name.
		name = "resource_name";
	}
	bool valid = false;
	out_ret = tile_set_scenes_collection_source->get(name, &valid);
	return valid;
}

void TileSetScenesCollectionSourceEditor::TileSetScenesCollectionProxyObject::_get_property_list(List<PropertyInfo> *in_list_arg) const {
	in_list_arg->push_back(PropertyInfo(Variant::STRING, "name", PROPERTY_HINT_NONE, ""));
}

void TileSetScenesCollectionSourceEditor::TileSetScenesCollectionProxyObject::register_members() {
	// -- Shape and layout --
	ClassRegistry::bind_method(D_METHOD("set_id", "id"), &TileSetScenesCollectionSourceEditor::TileSetScenesCollectionProxyObject::set_id);
	ClassRegistry::bind_method(D_METHOD("get_id"), &TileSetScenesCollectionSourceEditor::TileSetScenesCollectionProxyObject::get_id);

	ADD_PROPERTY(PropertyInfo(Variant::INT, "id"), "set_id", "get_id");

	ADD_SIGNAL(MethodInfo("changed", PropertyInfo(Variant::STRING, "what")));
}

void TileSetScenesCollectionSourceEditor::TileSetScenesCollectionProxyObject::edit(Ref<TileSet> in_tile_set, TileSetScenesCollectionSource *in_tile_set_scenes_collection_source, int in_source_id) {
	RETURN_IF(in_tile_set.is_null());
	RETURN_IF_NULL(in_tile_set_scenes_collection_source);
	RETURN_IF(in_source_id < 0);
	RETURN_IF(in_tile_set->get_source(in_source_id) != in_tile_set_scenes_collection_source);

	if (tile_set == in_tile_set && tile_set_scenes_collection_source == in_tile_set_scenes_collection_source && source_id == in_source_id) {
		return;
	}

	// Disconnect to changes.
	if (tile_set_scenes_collection_source.is_valid()) {
		tile_set_scenes_collection_source->disconnect(CoreStringName(property_list_changed), member_callable((Object *)this, &Object::notify_property_list_changed));
	}

	tile_set = in_tile_set;
	tile_set_scenes_collection_source = in_tile_set_scenes_collection_source;
	source_id = in_source_id;

	// Connect to changes.
	if (tile_set_scenes_collection_source.is_valid()) {
		if (!tile_set_scenes_collection_source->is_connected(CoreStringName(property_list_changed), member_callable((Object *)this, &Object::notify_property_list_changed))) {
			tile_set_scenes_collection_source->connect(CoreStringName(property_list_changed), member_callable((Object *)this, &Object::notify_property_list_changed));
		}
	}

	notify_property_list_changed();
}

// -- Proxy object used by the tile inspector --
bool TileSetScenesCollectionSourceEditor::SceneTileProxyObject::_set(const StringName &in_name_arg, const Variant &in_value) {
	if (tile_set_scenes_collection_source.is_null()) {
		return false;
	}

	if (in_name_arg == "id") {
		int as_int = int(in_value);
		RETURN_VALUE_IF(as_int < 0, false);
		RETURN_VALUE_IF(tile_set_scenes_collection_source->has_scene_tile_id(as_int), false);
		tile_set_scenes_collection_source->set_scene_tile_id(scene_id, as_int);
		scene_id = as_int;
		emit_signal(CoreStringName(changed), "id");
		for (int i = 0; i < tile_set_scenes_collection_source_editor->scene_tiles_list->get_item_count(); i++) {
			if (int(tile_set_scenes_collection_source_editor->scene_tiles_list->get_item_metadata(i)) == scene_id) {
				tile_set_scenes_collection_source_editor->scene_tiles_list->select(i);
				break;
			}
		}
		return true;
	} else if (in_name_arg == "scene") {
		tile_set_scenes_collection_source->set_scene_tile_scene(scene_id, in_value);
		emit_signal(CoreStringName(changed), "scene");
		return true;
	} else if (in_name_arg == "display_placeholder") {
		tile_set_scenes_collection_source->set_scene_tile_display_placeholder(scene_id, in_value);
		emit_signal(CoreStringName(changed), "display_placeholder");
		return true;
	}

	return false;
}

bool TileSetScenesCollectionSourceEditor::SceneTileProxyObject::_get(const StringName &in_name_arg, Variant &out_ret) const {
	if (tile_set_scenes_collection_source.is_null()) {
		return false;
	}

	if (in_name_arg == "id") {
		out_ret = scene_id;
		return true;
	} else if (in_name_arg == "scene") {
		out_ret = tile_set_scenes_collection_source->get_scene_tile_scene(scene_id);
		return true;
	} else if (in_name_arg == "display_placeholder") {
		out_ret = tile_set_scenes_collection_source->get_scene_tile_display_placeholder(scene_id);
		return true;
	}

	return false;
}

void TileSetScenesCollectionSourceEditor::SceneTileProxyObject::_get_property_list(List<PropertyInfo> *in_list_arg) const {
	if (tile_set_scenes_collection_source.is_null()) {
		return;
	}

	in_list_arg->push_back(PropertyInfo(Variant::INT, "id", PROPERTY_HINT_NONE, ""));
	in_list_arg->push_back(PropertyInfo(Variant::OBJECT, "scene", PROPERTY_HINT_RESOURCE_TYPE, Prefab::get_static_class_name()));
	in_list_arg->push_back(PropertyInfo(Variant::BOOL, "display_placeholder", PROPERTY_HINT_NONE, ""));
}

void TileSetScenesCollectionSourceEditor::SceneTileProxyObject::edit(TileSetScenesCollectionSource *in_tile_set_scenes_collection_source, int in_scene_id) {
	RETURN_IF_NULL(in_tile_set_scenes_collection_source);
	RETURN_IF(!in_tile_set_scenes_collection_source->has_scene_tile_id(in_scene_id));

	if (tile_set_scenes_collection_source == in_tile_set_scenes_collection_source && scene_id == in_scene_id) {
		return;
	}

	tile_set_scenes_collection_source = in_tile_set_scenes_collection_source;
	scene_id = in_scene_id;

	notify_property_list_changed();
}

void TileSetScenesCollectionSourceEditor::SceneTileProxyObject::register_members() {
	ADD_SIGNAL(MethodInfo("changed", PropertyInfo(Variant::STRING, "what")));
}

void TileSetScenesCollectionSourceEditor::_scenes_collection_source_proxy_object_changed(const String &in_what, const Ref<TileSetScenesCollectionProxyObject> &in_object) {
	if (in_what == "id") {
		emit_signal(CACHED_NAME("source_id_changed"), in_object->get_id());
	}
}

void TileSetScenesCollectionSourceEditor::_tile_set_scenes_collection_source_changed() {
	tile_set_scenes_collection_source_changed_needs_update = true;
}

void TileSetScenesCollectionSourceEditor::_scene_thumbnail_done(const String &in_path, const Ref<Texture2D> &in_preview, const Ref<Texture2D> &in_small_preview, int in_idx_arg) {
	if (in_idx_arg >= 0 && in_idx_arg < scene_tiles_list->get_item_count()) {
		scene_tiles_list->set_item_icon(in_idx_arg, in_preview);
	}
}

void TileSetScenesCollectionSourceEditor::_scenes_list_item_activated(int in_index) {
	Ref<Prefab> prefab = tile_set_scenes_collection_source->get_scene_tile_scene(scene_tiles_list->get_item_metadata(in_index));
	if (prefab.is_valid()) {
		EditorNode::get_singleton()->open_scene(prefab->get_path());
	}
}

void TileSetScenesCollectionSourceEditor::_source_add_pressed() {
	if (!scene_select_dialog) {
		scene_select_dialog = heap_new(EditorFileDialog);
		add_child(scene_select_dialog);
		scene_select_dialog->set_file_mode(EditorFileDialog::FILE_MODE_OPEN_FILE);
		scene_select_dialog->connect("file_selected", member_callable(this, &TileSetScenesCollectionSourceEditor::_scene_file_selected));

		for (const String &E : Vector<String>{ "oscn", "oscnb" }) {
			scene_select_dialog->add_filter("*." + E, E.to_upper());
		}
	}
	scene_select_dialog->popup_file_dialog();
}

void TileSetScenesCollectionSourceEditor::_scene_file_selected(const String &in_path) {
	Ref<Prefab> scene = ResourceLoader::load(in_path);

	int scene_id = tile_set_scenes_collection_source->get_next_scene_tile_id();
	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(TTR("Add a Scene Tile"));
	undo_redo->add_do_method(*tile_set_scenes_collection_source, "create_scene_tile", scene, scene_id);
	undo_redo->add_do_method(this, "_update_all");
	undo_redo->add_undo_method(*tile_set_scenes_collection_source, "remove_scene_tile", scene_id);
	undo_redo->add_undo_method(this, "_update_all");
	undo_redo->commit_action();
}

void TileSetScenesCollectionSourceEditor::_source_delete_pressed() {
	Vector<int> selected_indices = scene_tiles_list->get_selected_items();
	RETURN_IF(selected_indices.is_empty());
	int scene_id = scene_tiles_list->get_item_metadata(selected_indices[0]);

	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(TTR("Remove a Scene Tile"));
	undo_redo->add_do_method(*tile_set_scenes_collection_source, "remove_scene_tile", scene_id);
	undo_redo->add_do_method(this, "_update_all");
	undo_redo->add_undo_method(*tile_set_scenes_collection_source, "create_scene_tile", tile_set_scenes_collection_source->get_scene_tile_scene(scene_id), scene_id);
	undo_redo->add_undo_method(this, "_update_all");
	undo_redo->commit_action();
}

void TileSetScenesCollectionSourceEditor::_update_source_inspector() {
	// Update the proxy object.
	scenes_collection_source_proxy_object.instantiate();
	scenes_collection_source_proxy_object->connect(CoreStringName(changed), member_callable(this, &TileSetScenesCollectionSourceEditor::_scenes_collection_source_proxy_object_changed).bind(scenes_collection_source_proxy_object));
	scenes_collection_source_proxy_object->edit(tile_set, *tile_set_scenes_collection_source, tile_set_source_id);
	scenes_collection_source_inspector->edit(scenes_collection_source_proxy_object.ptr());
}

void TileSetScenesCollectionSourceEditor::_update_tile_inspector() {
	Vector<int> selected_indices = scene_tiles_list->get_selected_items();
	bool has_atlas_tile_selected = (selected_indices.size() > 0);

	// Update the proxy object.
	if (has_atlas_tile_selected) {
		tile_proxy_object.instantiate(this);
		tile_proxy_object->connect(CoreStringName(changed), member_callable(this, &TileSetScenesCollectionSourceEditor::_update_scenes_list).unbind(1));
		tile_proxy_object->connect(CoreStringName(changed), member_callable(this, &TileSetScenesCollectionSourceEditor::_update_action_buttons).unbind(1));
		int scene_id = scene_tiles_list->get_item_metadata(selected_indices[0]);
		tile_proxy_object->edit(*tile_set_scenes_collection_source, scene_id);
		tile_inspector->edit(tile_proxy_object.ptr());
	}

	// Update visibility.
	tile_inspector_label->set_visible(has_atlas_tile_selected);
	tile_inspector->set_visible(has_atlas_tile_selected);
}

void TileSetScenesCollectionSourceEditor::_update_action_buttons() {
	Vector<int> selected_indices = scene_tiles_list->get_selected_items();
	scene_tile_delete_button->set_disabled(selected_indices.is_empty() || read_only);
}

void TileSetScenesCollectionSourceEditor::_update_all() {
	_update_scenes_list();
	_update_action_buttons();
	_update_tile_inspector();
}

void TileSetScenesCollectionSourceEditor::_update_scenes_list() {
	if (tile_set_scenes_collection_source.is_null()) {
		return;
	}

	// Get the previously selected id.
	Vector<int> selected_indices = scene_tiles_list->get_selected_items();
	int old_selected_scene_id = (selected_indices.size() > 0) ? int(scene_tiles_list->get_item_metadata(selected_indices[0])) : -1;

	// Clear the list.
	scene_tiles_list->clear();

	// Rebuild the list.
	int to_reselect = -1;
	for (int i = 0; i < tile_set_scenes_collection_source->get_scene_tiles_count(); i++) {
		int scene_id = tile_set_scenes_collection_source->get_scene_tile_id(i);

		Ref<Prefab> scene = tile_set_scenes_collection_source->get_scene_tile_scene(scene_id);

		int item_index = 0;
		if (scene.is_valid()) {
			item_index = scene_tiles_list->add_item(vformat("%s (path:%s id:%d)", scene->get_path().get_file().get_basename(), scene->get_path(), scene_id));
			EditorResourcePreview::get_singleton()->queue_edited_resource_preview(scene, member_callable(this, &TileSetScenesCollectionSourceEditor::_scene_thumbnail_done).bind(i));
		} else {
			item_index = scene_tiles_list->add_item(TTR("Tile with Invalid Scene"), get_editor_theme_icon(CACHED_NAME("Prefab")));
		}
		scene_tiles_list->set_item_metadata(item_index, scene_id);

		if (old_selected_scene_id >= 0 && scene_id == old_selected_scene_id) {
			to_reselect = i;
		}
	}
	if (scene_tiles_list->get_item_count() == 0) {
		scene_tiles_list->add_item(TTR("Drag and drop scenes here or use the Add button."));
		scene_tiles_list->set_item_disabled(-1, true);
	}

	// Reselect if needed.
	if (to_reselect >= 0) {
		scene_tiles_list->select(to_reselect);
	}

	// Icon size update.
	int int_size = int(GET_EDITOR_SETTING("filesystem/file_dialog/thumbnail_size")) * EDSCALE;
	scene_tiles_list->set_fixed_icon_size(Vector2(int_size, int_size));
}

void TileSetScenesCollectionSourceEditor::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_START: {
			scenes_collection_source_inspector->add_custom_property_description("TileSetScenesCollectionProxyObject", "id", TTRC("The tile's unique identifier within this TileSet. Each tile stores its source ID, so changing one may make tiles invalid."));
			scenes_collection_source_inspector->add_custom_property_description("TileSetScenesCollectionProxyObject", "name", TTRC("The human-readable name for the scene collection. Use a descriptive name here for organizational purposes (such as \"obstacles\", \"decoration\", etc.)."));

			tile_inspector->add_custom_property_description("SceneTileProxyObject", "id", TTRC("ID of the scene tile in the collection. Each painted tile has associated ID, so changing this property may cause your TileMaps to not display properly."));
			tile_inspector->add_custom_property_description("SceneTileProxyObject", "scene", TTRC("Absolute path to the scene associated with this tile."));
			tile_inspector->add_custom_property_description("SceneTileProxyObject", "display_placeholder", TTRC("If [code]true[/code], a placeholder marker will be displayed on top of the scene's preview. The marker is displayed anyway if the scene has no valid preview."));
		} break;

		case NOTIFICATION_TRANSLATION_CHANGED: {
			_update_scenes_list();
		} break;

		case NOTIFICATION_THEME_CHANGED: {
			scene_tile_add_button->set_button_icon(get_editor_theme_icon(CACHED_NAME("Add")));
			scene_tile_delete_button->set_button_icon(get_editor_theme_icon(CACHED_NAME("Remove")));
			_update_scenes_list();
		} break;

		case NOTIFICATION_INTERNAL_FRAME: {
			if (tile_set_scenes_collection_source_changed_needs_update) {
				read_only = false;
				// Add the listener again and check for read-only status.
				if (tile_set.is_valid()) {
					read_only = EditorNode::get_singleton()->is_resource_read_only(tile_set);
				}

				// Update everything.
				_update_source_inspector();
				_update_scenes_list();
				_update_action_buttons();
				_update_tile_inspector();
				tile_set_scenes_collection_source_changed_needs_update = false;
			}
		} break;

		case NOTIFICATION_VISIBILITY_CHANGED: {
			// Update things just in case.
			_update_scenes_list();
			_update_action_buttons();
		} break;
	}
}

void TileSetScenesCollectionSourceEditor::edit(Ref<TileSet> in_tile_set, TileSetScenesCollectionSource *in_tile_set_scenes_collection_source, int in_source_id) {
	RETURN_IF(in_tile_set.is_null());
	RETURN_IF_NULL(in_tile_set_scenes_collection_source);
	RETURN_IF(in_source_id < 0);
	RETURN_IF(in_tile_set->get_source(in_source_id) != in_tile_set_scenes_collection_source);

	bool new_read_only_state = false;
	if (in_tile_set.is_valid()) {
		new_read_only_state = EditorNode::get_singleton()->is_resource_read_only(in_tile_set);
	}

	if (in_tile_set == tile_set && in_tile_set_scenes_collection_source == *tile_set_scenes_collection_source && in_source_id == tile_set_source_id && new_read_only_state == read_only) {
		return;
	}

	// Remove listener for old objects.
	if (tile_set_scenes_collection_source.is_valid()) {
		tile_set_scenes_collection_source->disconnect_changed(member_callable(this, &TileSetScenesCollectionSourceEditor::_tile_set_scenes_collection_source_changed));
	}

	// Change the edited object.
	tile_set = in_tile_set;
	tile_set_scenes_collection_source = in_tile_set_scenes_collection_source;
	tile_set_source_id = in_source_id;

	// Read-only status is false by default
	read_only = new_read_only_state;

	if (tile_set.is_valid()) {
		scenes_collection_source_inspector->set_read_only(read_only);
		tile_inspector->set_read_only(read_only);

		scene_tile_add_button->set_disabled(read_only);
	}

	// Add the listener again.
	if (tile_set_scenes_collection_source.is_valid()) {
		tile_set_scenes_collection_source->connect_changed(member_callable(this, &TileSetScenesCollectionSourceEditor::_tile_set_scenes_collection_source_changed));
	}

	// Update everything.
	_update_source_inspector();
	_update_scenes_list();
	_update_action_buttons();
	_update_tile_inspector();
}

void TileSetScenesCollectionSourceEditor::_drop_data_fw(const Point2 &in_point, const Variant &in_data_arg, Control *in_from) {
	if (!_can_drop_data_fw(in_point, in_data_arg, in_from)) {
		return;
	}

	if (in_from == scene_tiles_list) {
		// Handle dropping a texture in the list of atlas resources.
		Dictionary d = in_data_arg;
		const Vector<String> files = d["files"];
		for (const String &file : files) {
			const Ref<Prefab> resource = ResourceLoader::load(file);
			if (resource.is_valid()) {
				int scene_id = tile_set_scenes_collection_source->get_next_scene_tile_id();
				EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
				undo_redo->create_action(TTR("Add a Scene Tile"));
				undo_redo->add_do_method(*tile_set_scenes_collection_source, "create_scene_tile", resource, scene_id);
				undo_redo->add_do_method(this, "_update_all");
				undo_redo->add_undo_method(*tile_set_scenes_collection_source, "remove_scene_tile", scene_id);
				undo_redo->add_undo_method(this, "_update_all");
				undo_redo->commit_action();
			}
		}
	}
}

bool TileSetScenesCollectionSourceEditor::_can_drop_data_fw(const Point2 &in_point, const Variant &in_data_arg, Control *in_from) const {
	if (in_from == scene_tiles_list) {
		Dictionary d = in_data_arg;

		if (!d.has("type")) {
			return false;
		}

		// Check if we have a Texture2D.
		if (String(d["type"]) == "files") {
			Vector<String> files = d["files"];

			if (files.is_empty()) {
				return false;
			}

			for (int i = 0; i < files.size(); i++) {
				String ftype = EditorFileSystem::get_singleton()->get_file_type(files[i]);

				if (!ClassRegistry::is_parent_class(ftype, "Prefab")) {
					return false;
				}
			}

			return true;
		}
	}
	return false;
}

void TileSetScenesCollectionSourceEditor::register_members() {
	ClassRegistry::bind_method(D_METHOD("_update_all"), &TileSetScenesCollectionSourceEditor::_update_all);

	ADD_SIGNAL(MethodInfo("source_id_changed", PropertyInfo(Variant::INT, "source_id")));
}

TileSetScenesCollectionSourceEditor::TileSetScenesCollectionSourceEditor() {
	// -- Right side --
	HSplitContainer *split_container_right_side = heap_new(HSplitContainer);
	split_container_right_side->set_h_size_flags(SIZE_EXPAND_FILL);
	add_child(split_container_right_side);

	// Middle panel.
	ScrollContainer *middle_panel = heap_new(ScrollContainer);
	middle_panel->set_horizontal_scroll_mode(ScrollContainer::SCROLL_MODE_DISABLED);
	middle_panel->set_custom_minimum_size(Size2(200, 0) * EDSCALE);
	split_container_right_side->add_child(middle_panel);

	VBoxContainer *middle_vbox_container = heap_new(VBoxContainer);
	middle_vbox_container->set_h_size_flags(SIZE_EXPAND_FILL);
	middle_panel->add_child(middle_vbox_container);

	// Scenes collection source inspector.
	scenes_collection_source_inspector_label = heap_new(Label);
	scenes_collection_source_inspector_label->set_focus_mode(FOCUS_ACCESSIBILITY);
	scenes_collection_source_inspector_label->set_text(TTRC("Scenes collection properties:"));
	middle_vbox_container->add_child(scenes_collection_source_inspector_label);

	scenes_collection_source_inspector = heap_new(EditorInspector);
	scenes_collection_source_inspector->set_vertical_scroll_mode(ScrollContainer::SCROLL_MODE_DISABLED);
	scenes_collection_source_inspector->set_use_doc_hints(true);
	middle_vbox_container->add_child(scenes_collection_source_inspector);

	// Tile inspector.
	tile_inspector_label = heap_new(Label);
	tile_inspector_label->set_text(TTRC("Tile properties:"));
	tile_inspector_label->hide();
	middle_vbox_container->add_child(tile_inspector_label);

	tile_inspector = heap_new(EditorInspector);
	tile_inspector->set_vertical_scroll_mode(ScrollContainer::SCROLL_MODE_DISABLED);
	tile_inspector->set_use_doc_hints(true);
	tile_inspector->set_use_folding(true);
	middle_vbox_container->add_child(tile_inspector);

	// Scenes list.
	VBoxContainer *right_vbox_container = heap_new(VBoxContainer);
	split_container_right_side->add_child(right_vbox_container);

	scene_tiles_list = heap_new(ItemList);
	scene_tiles_list->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	scene_tiles_list->set_h_size_flags(SIZE_EXPAND_FILL);
	scene_tiles_list->set_v_size_flags(SIZE_EXPAND_FILL);
	scene_tiles_list->set_theme_type_variation("ItemListSecondary");
	SET_DRAG_FORWARDING_CDU(scene_tiles_list, TileSetScenesCollectionSourceEditor);
	scene_tiles_list->connect(SCENE_NAME(item_selected), member_callable(this, &TileSetScenesCollectionSourceEditor::_update_tile_inspector).unbind(1));
	scene_tiles_list->connect(SCENE_NAME(item_selected), member_callable(this, &TileSetScenesCollectionSourceEditor::_update_action_buttons).unbind(1));
	scene_tiles_list->connect("item_activated", member_callable(this, &TileSetScenesCollectionSourceEditor::_scenes_list_item_activated));
	scene_tiles_list->set_texture_filter(CanvasItem::TEXTURE_FILTER_NEAREST);
	right_vbox_container->add_child(scene_tiles_list);

	HBoxContainer *scenes_bottom_actions = heap_new(HBoxContainer);
	right_vbox_container->add_child(scenes_bottom_actions);

	scene_tile_add_button = heap_new(Button);
	scene_tile_add_button->set_theme_type_variation(SCENE_NAME(FlatButton));
	scene_tile_add_button->connect(SCENE_NAME(pressed), member_callable(this, &TileSetScenesCollectionSourceEditor::_source_add_pressed));
	scene_tile_add_button->set_accessibility_name(TTRC("Add"));
	scenes_bottom_actions->add_child(scene_tile_add_button);

	scene_tile_delete_button = heap_new(Button);
	scene_tile_delete_button->set_theme_type_variation(SCENE_NAME(FlatButton));
	scene_tile_delete_button->set_disabled(true);
	scene_tile_delete_button->connect(SCENE_NAME(pressed), member_callable(this, &TileSetScenesCollectionSourceEditor::_source_delete_pressed));
	scene_tile_delete_button->set_accessibility_name(TTRC("Delete"));
	scenes_bottom_actions->add_child(scene_tile_delete_button);

	EditorInspector::add_inspector_plugin(heap_new(TileSourceInspectorPlugin));
}
