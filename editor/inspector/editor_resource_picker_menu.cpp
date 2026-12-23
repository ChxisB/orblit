/**************************************************************************/
/*  editor_resource_picker_menu.cpp                                       */

#include "core/io/resource_loader.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "core/os/os.h"
#include "editor/doc/editor_help.h"
#include "editor/docks/filesystem_dock.h"
#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "editor/inspector/editor_resource_picker.h"
#include "editor/plugins/editor_resource_conversion_plugin.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_scale.h"
#include "editor/widgets/editor_file_dialog.h"
#include "editor/widgets/editor_quick_open_dialog.h"
#include "scene/ui/button.h"

static bool _picker_array_has_resource(const Array &p_array) {
	for (int i = 0; i < p_array.size(); i++) {
		if (Ref<Resource>(p_array[i]).is_valid()) {
			return true;
		}
	}
	return false;
}

// Whether copying this resource alone would still share other resources with the original.
static bool _has_sub_resources(const Ref<Resource> &p_resource) {
	List<PropertyInfo> properties;
	p_resource->get_property_list(&properties);

	for (const PropertyInfo &property : properties) {
		const Variant value = p_resource->get(property.name);
		if (property.type == Variant::OBJECT) {
			const bool is_copied = property.hint == PROPERTY_HINT_RESOURCE_TYPE && !(property.usage & PROPERTY_USAGE_NEVER_DUPLICATE);
			if (is_copied && value.get_validated_object()) {
				return true;
			}
		} else if (property.type == Variant::ARRAY) {
			if (_picker_array_has_resource(value)) {
				return true;
			}
		} else if (property.type == Variant::DICTIONARY) {
			const Dictionary entries = value;
			if (_picker_array_has_resource(entries.keys()) || _picker_array_has_resource(entries.values())) {
				return true;
			}
		}
	}
	return false;
}

void EditorResourcePicker::_ensure_resource_menu() {
	if (edit_menu) {
		return;
	}
	edit_menu = heap_new(PopupMenu);
	edit_menu->add_theme_constant_override("icon_max_width", get_theme_constant(CACHED_NAME("class_icon_size"), EditorStringName(Editor)));
	edit_menu->set_search_bar_enabled(true);
	edit_menu->set_search_bar_min_item_count(10);
	edit_menu->connect(SCENE_NAME(id_pressed), member_callable(this, &EditorResourcePicker::_edit_menu_cbk));
	edit_menu->connect("popup_hide", member_callable((BaseButton *)edit_button, &BaseButton::set_pressed).bind(false));
	add_child(edit_menu);
}

bool EditorResourcePicker::_is_menu_open() const {
	return edit_menu && edit_menu->is_visible();
}

void EditorResourcePicker::_close_menu() {
	edit_button->set_pressed(false);
	edit_menu->hide();
}

// Opens under the arrow button, with the right edges lined up.
void EditorResourcePicker::_update_menu() {
	if (_is_menu_open()) {
		_close_menu();
		return;
	}
	_update_menu_items();

	const Point2 corner = edit_button->get_screen_rect().get_end();
	edit_menu->reset_size();
	const int width = edit_menu->get_contents_minimum_size().width;
	edit_menu->set_position(corner - Vector2(width, 0));
	edit_menu->popup();
}

// A right click opens the same menu at the pointer.
void EditorResourcePicker::_button_input(const Ref<InputEvent> &p_event) {
	const Ref<InputEventMouseButton> click = p_event;
	if (click.is_null() || !click->is_pressed() || click->get_button_index() != MouseButton::RIGHT) {
		return;
	}
	// A read only picker with no value has nothing to offer.
	if (edited_resource.is_null() && !is_editable()) {
		return;
	}
	if (_is_menu_open()) {
		_close_menu();
		return;
	}
	_update_menu_items();

	edit_menu->reset_size();
	edit_menu->set_position(get_screen_position() + click->get_position());
	edit_menu->popup();
}

void EditorResourcePicker::_add_menu_item(const StringName &p_icon, const String &p_label, int p_id) {
	edit_menu->add_icon_item(get_editor_theme_icon(p_icon), p_label, p_id);
}

void EditorResourcePicker::_update_menu_items() {
	_ensure_resource_menu();
	edit_menu->clear();

	if (is_editable()) {
		set_create_options(edit_menu);
		_add_menu_item(CACHED_NAME("LoadQuick"), TTR("Quick Load..."), OBJ_MENU_QUICKLOAD);
		edit_menu->set_item_tooltip(-1, TTR("Opens a quick menu to select from a list of allowed Resource files."));
		_add_menu_item(CACHED_NAME("Load"), TTR("Load..."), OBJ_MENU_LOAD);
	}
	if (edited_resource.is_valid()) {
		_add_resource_items();
	}
	_add_clipboard_items();
	if (is_editable() && edited_resource.is_valid()) {
		_add_conversion_items();
	}
}

// What can be done with the current value.
void EditorResourcePicker::_add_resource_items() {
	// A resource imported as part of another scene opens read only, so the entry says "Inspect".
	if (EditorNode::get_singleton()->is_resource_read_only(edited_resource, true)) {
		_add_menu_item(CACHED_NAME("Search"), TTR("Inspect"), OBJ_MENU_INSPECT);
	} else {
		_add_menu_item(CACHED_NAME("Edit"), TTR("Edit"), OBJ_MENU_INSPECT);
		edit_menu->set_item_disabled(-1, force_allow_unique);
	}

	if (is_editable()) {
		_add_edit_items();
	}

	if (edited_resource->get_path().is_resource_file()) {
		edit_menu->add_separator();
		_add_menu_item(CACHED_NAME("ShowInFileSystem"), TTR("Show in FileSystem"), OBJ_MENU_SHOW_IN_FILE_SYSTEM);
	}
}

void EditorResourcePicker::_add_edit_items() {
	if (!_is_custom_type_script()) {
		_add_menu_item(CACHED_NAME("Clear"), TTR("Clear"), OBJ_MENU_CLEAR);
		edit_menu->set_item_disabled(-1, force_allow_unique);
	}

	_add_unique_item();
	if (_has_sub_resources(edited_resource)) {
		_add_recursive_unique_item();
	}

	_add_menu_item(CACHED_NAME("Save"), TTR("Save"), OBJ_MENU_SAVE);
	edit_menu->set_item_disabled(-1, force_allow_unique);
	_add_menu_item(CACHED_NAME("Save"), TTR("Save As..."), OBJ_MENU_SAVE_AS);
	edit_menu->set_item_disabled(-1, force_allow_unique);
}

void EditorResourcePicker::_add_unique_item() {
	const bool can_unique = _is_uniqueness_enabled();
	_add_menu_item(CACHED_NAME("Duplicate"), TTR("Make Unique"), OBJ_MENU_MAKE_UNIQUE);
	edit_menu->set_item_disabled(-1, !can_unique);

	OS *os = OS::get_singleton();
	const bool is_apple = os->has_feature("macos") || os->has_feature("web_macos") || os->has_feature("web_ios");
	const String drag_hint = vformat(TTR("Hold %s while drag-and-dropping from the FileSystem dock or another resource picker to automatically make a dropped resource unique."), is_apple ? "Cmd" : "Ctrl");

	if (can_unique) {
		edit_menu->set_item_tooltip(-1, drag_hint);
		return;
	}
	EditorNode *editor = EditorNode::get_singleton();
	if (editor->is_resource_internal_to_scene(edited_resource) && editor->get_resource_count(edited_resource) == 1) {
		edit_menu->set_item_tooltip(-1, TTR("This Resource is already unique.") + "\n" + drag_hint);
	} else if (_find_parent_resource().is_valid()) {
		edit_menu->set_item_tooltip(-1, TTR("In order to duplicate it, make its parent Resource unique.") + "\n" + drag_hint);
	}
}

void EditorResourcePicker::_add_recursive_unique_item() {
	const bool can_unique = _is_uniqueness_enabled(true);
	_add_menu_item(CACHED_NAME("Duplicate"), TTR("Make Unique (Recursive)"), OBJ_MENU_MAKE_UNIQUE_RECURSIVE);
	edit_menu->set_item_disabled(-1, !can_unique);

	EditorNode *editor = EditorNode::get_singleton();
	if (can_unique || editor->get_editor_selection()->get_full_selected_node_list().size() != 1) {
		return;
	}
	const Ref<Resource> parent = _find_parent_resource();
	const bool is_parent_shared = parent.is_valid() && editor->get_resource_count(parent) > 1;
	edit_menu->set_item_tooltip(-1, is_parent_shared ? TTRC("In order to duplicate recursively, make its parent Resource unique.") : TTRC("Subresources have already been made unique."));
}

bool EditorResourcePicker::_can_paste() const {
	const Ref<Resource> clipboard = EditorSettings::get_singleton()->get_resource_clipboard();
	if (!is_editable() || clipboard.is_null()) {
		return false;
	}
	if (base_type.is_empty()) {
		return true;
	}

	const String type_name = _get_resource_type(clipboard);
	for (const String &base : base_type.split(",")) {
		if (ClassRegistry::is_parent_class(type_name, base) || EditorNode::get_editor_data().script_class_is_parent(type_name, base)) {
			return true;
		}
	}
	return false;
}

void EditorResourcePicker::_add_clipboard_items() {
	const bool can_copy = edited_resource.is_valid();
	const bool can_paste = _can_paste();
	if (!can_copy && !can_paste) {
		return;
	}

	edit_menu->add_separator();
	if (can_copy) {
		_add_menu_item(CACHED_NAME("ActionCopy"), TTRC("Copy"), OBJ_MENU_COPY);
	}
	if (can_paste) {
		_add_menu_item(CACHED_NAME("ActionPaste"), TTRC("Paste"), OBJ_MENU_PASTE);
		_add_menu_item(CACHED_NAME("ActionPaste"), TTRC("Paste as Unique"), OBJ_MENU_PASTE_AS_UNIQUE);
	}
}

void EditorResourcePicker::_add_conversion_items() {
	const Vector<Ref<EditorResourceConversionPlugin>> conversions = EditorNode::get_singleton()->find_resource_conversion_plugin_for_resource(edited_resource);
	if (!conversions.is_empty()) {
		edit_menu->add_separator();
	}

	for (int i = 0; i < conversions.size(); i++) {
		const String target = conversions[i]->converts_to();
		const StringName icon = has_theme_icon(target, EditorStringName(EditorIcons)) ? StringName(target) : CACHED_NAME("Object");
		_add_menu_item(icon, vformat(TTR("Convert to %s"), target), CONVERT_BASE_ID + i);
	}
}

void EditorResourcePicker::set_create_options(Object *p_menu) {
	_ensure_resource_menu();
	// A script that lists its own entries replaces these.
	if (ORBLIT_VIRTUAL_CALL(_set_create_options, p_menu)) {
		return;
	}
	if (base_type.is_empty()) {
		return;
	}

	_ensure_allowed_types();
	if (!allowed_types_without_convert.is_empty()) {
		edit_menu->add_separator(TTRC("New"));
	}

	int listed = 0;
	for (const StringName &type : allowed_types_without_convert) {
		const bool is_engine_class = ClassRegistry::class_exists(type);
		if (is_engine_class && !ClassRegistry::can_instantiate(type)) {
			continue;
		}
		if (!is_engine_class && ScriptSystem::is_global_class(type)) {
			const Ref<Script> script = ResourceLoader::load(ScriptSystem::get_global_class_path(type));
			if (script.is_null() || !script->is_script_valid() || script->is_abstract()) {
				continue;
			}
		} else if (!is_engine_class) {
			CONTINUE_IF_MSG(true, vformat(R"(Invalid class "%s")", type));
		}

		inheritors_array.push_back(type);
		edit_menu->add_icon_item(EditorNode::get_singleton()->get_class_icon(type), type, TYPE_BASE_ID + listed);
		edit_menu->set_item_auto_translate_mode(-1, AUTO_TRANSLATE_MODE_DISABLED);

		HashMap<String, DocData::ClassDoc>::Iterator doc = EditorHelp::get_doc_data()->class_list.find(type);
		if (doc) {
			edit_menu->set_item_tooltip(-1, DTR(doc->value.brief_description));
		}
		listed++;
	}

	if (edit_menu->get_item_count()) {
		edit_menu->add_separator();
	}
}

bool EditorResourcePicker::handle_menu_selected(int p_id) {
	bool is_handled = false;
	ORBLIT_VIRTUAL_CALL(_handle_menu_selected, p_id, is_handled);
	return is_handled;
}

// One case for each menu entry.
void EditorResourcePicker::_edit_menu_cbk(int p_id) {
	switch (p_id) {
		case OBJ_MENU_LOAD: {
			_show_load_dialog();
		} break;
		case OBJ_MENU_QUICKLOAD: {
			_show_quick_load();
		} break;
		case OBJ_MENU_INSPECT: {
			if (edited_resource.is_valid()) {
				emit_signal(CACHED_NAME("resource_selected"), edited_resource, true);
			}
		} break;
		case OBJ_MENU_CLEAR: {
			edited_resource = Ref<Resource>();
			_resource_changed();
		} break;
		case OBJ_MENU_MAKE_UNIQUE: {
			_make_unique();
		} break;
		case OBJ_MENU_MAKE_UNIQUE_RECURSIVE: {
			_show_duplicate_dialog();
		} break;
		case OBJ_MENU_SAVE: {
			if (edited_resource.is_valid()) {
				EditorNode::get_singleton()->save_resource(edited_resource);
			}
		} break;
		case OBJ_MENU_SAVE_AS: {
			_save_as();
		} break;
		case OBJ_MENU_COPY: {
			EditorSettings::get_singleton()->set_resource_clipboard(edited_resource);
		} break;
		case OBJ_MENU_PASTE: {
			_paste();
		} break;
		case OBJ_MENU_PASTE_AS_UNIQUE: {
			edited_resource = EditorSettings::get_singleton()->get_resource_clipboard();
			// Sub-resources bring up the dialog that asks which of them to copy.
			_edit_menu_cbk(_has_sub_resources(edited_resource) ? OBJ_MENU_MAKE_UNIQUE_RECURSIVE : OBJ_MENU_MAKE_UNIQUE);
		} break;
		case OBJ_MENU_SHOW_IN_FILE_SYSTEM: {
			FileSystemDock::get_singleton()->navigate_to_path(edited_resource->get_path());
		} break;
		default: {
			// Subclasses see their own ids first.
			if (handle_menu_selected(p_id)) {
				break;
			}

			if (p_id >= CONVERT_BASE_ID) {
				const int to_type = p_id - CONVERT_BASE_ID;
				const Vector<Ref<EditorResourceConversionPlugin>> conversions = EditorNode::get_singleton()->find_resource_conversion_plugin_for_resource(edited_resource);
				RETURN_IF_BAD_INDEX(to_type, conversions.size());

				const Ref<Resource> converted = conversions[to_type]->convert(edited_resource);
				if (converted.is_valid()) {
					edited_resource = converted;
					_resource_changed();
				}
				break;
			}

			RETURN_IF(inheritors_array.is_empty());

			const Variant obj = _instantiate_listed_type(p_id - TYPE_BASE_ID);
			const Ref<Resource> resp(obj);
			BREAK_IF(resp.is_null());
			_adopt_new_resource(resp, obj);
		} break;
	}
}

void EditorResourcePicker::_show_load_dialog() {
	List<String> extensions;
	// Splitting an empty type still gives one entry, which would list every extension.
	const Vector<String> types = base_type.is_empty() ? Vector<String>() : base_type.split(",");
	for (const String &listed : types) {
		// An empty type asks for every resource extension.
		const String base = listed == "Resource" ? String() : listed;
		ResourceLoader::get_recognized_extensions_for_type(base, &extensions);
		if (ScriptSystem::is_global_class(base)) {
			ResourceLoader::get_recognized_extensions_for_type(ScriptSystem::get_global_class_native_base(base), &extensions);
		}
	}

	if (!file_dialog) {
		file_dialog = heap_new(EditorFileDialog);
		file_dialog->set_file_mode(EditorFileDialog::FILE_MODE_OPEN_FILE);
		file_dialog->connect("file_selected", member_callable(this, &EditorResourcePicker::_file_selected));
		add_child(file_dialog);
	}

	file_dialog->clear_filters();
	HashSet<String> added;
	for (const String &extension : extensions) {
		if (added.has(extension)) {
			continue;
		}
		added.insert(extension);
		file_dialog->add_filter("*." + extension, extension.to_upper());
	}
	file_dialog->popup_file_dialog();
}

void EditorResourcePicker::_show_quick_load() {
	Vector<StringName> types;
	for (const String &type : base_type.split(",")) {
		types.push_back(type);
	}

	EditorQuickOpenDialog *quick_open = EditorNode::get_singleton()->get_quick_open_dialog();
	const Callable on_picked = member_callable(this, &EditorResourcePicker::_file_selected);
	if (resource_owner) {
		quick_open->popup_dialog_for_property(types, resource_owner, property_path, on_picked);
	} else {
		quick_open->popup_dialog(types, on_picked);
	}
}

void EditorResourcePicker::_make_unique() {
	if (edited_resource.is_null()) {
		return;
	}
	Ref<Resource> unique_resource = edited_resource->duplicate();
	RETURN_IF(unique_resource.is_null()); // duplicate() may fail.

	edited_resource = unique_resource;
	_resource_changed();
}

void EditorResourcePicker::_save_as() {
	if (edited_resource.is_null()) {
		return;
	}
	EditorNode *editor = EditorNode::get_singleton();
	const Callable on_saved = member_callable(this, &EditorResourcePicker::_resource_saved);
	if (!editor->is_connected("resource_saved", on_saved)) {
		editor->connect("resource_saved", on_saved);
	}
	editor->save_resource_as(edited_resource);
}

// A pasted resource built into another scene or resource is copied, so the two don't share it.
void EditorResourcePicker::_paste() {
	edited_resource = EditorSettings::get_singleton()->get_resource_clipboard();

	const Entity *scene = EditorNode::get_singleton()->get_edited_scene();
	bool is_foreign = false;
	if (scene && edited_resource->is_built_in()) {
		const String container = edited_resource->get_path().get_slice("::", 0);
		const Resource *owner = Object::cast_to<Resource>(resource_owner);
		is_foreign = container != scene->get_scene_file_path() && !(owner && container == owner->get_path().get_slice("::", 0));
	}

	if (is_foreign) {
		_edit_menu_cbk(OBJ_MENU_MAKE_UNIQUE);
	} else {
		_resource_changed();
	}
}

Variant EditorResourcePicker::_instantiate_listed_type(int p_index) const {
	const String type_name = inheritors_array[p_index];
	Variant instance;
	if (ScriptSystem::is_global_class(type_name)) {
		instance = EditorNode::get_editor_data().script_class_instance(type_name);
	} else {
		instance = ClassRegistry::instantiate(type_name);
	}
	if (!instance) {
		instance = EditorNode::get_editor_data().instantiate_custom_type(type_name, "Resource");
	}
	return instance;
}

void EditorResourcePicker::_adopt_new_resource(const Ref<Resource> &p_resource, const Variant &p_object) {
	// A built-in resource takes its base path from whatever holds it.
	EditorNode::setup_built_in_resource(p_resource, _get_owner_path());
	EditorNode::get_editor_data().instantiate_object_properties(p_object);

	// The old value stays alive until the display has moved off it (GH-88286).
	const Ref<Resource> previous = edited_resource;
	edited_resource = p_resource;
	_resource_changed();

	// People usually want to set something up in a new resource, so open it in place.
	if (edited_resource.is_valid() && bool(GET_EDITOR_SETTING("interface/inspector/open_resources_in_current_inspector"))) {
		emit_signal(CACHED_NAME("_resource_expand_requested"), edited_resource, false);
	}
}
