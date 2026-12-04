/**************************************************************************/
/*  editor_context_menu_plugin.cpp                                        */

#include "editor_context_menu_plugin.h"

#include "core/input/shortcut.h"
#include "core/object/class_registry.h"
#include "editor/editor_string_names.h"
#include "scene/resources/texture.h"
#include "scene/ui/popup_menu.h"

void EditorContextMenuPlugin::get_options(const OptionsData &in_data_arg) {
	context_data = in_data_arg;
	ORBLIT_VIRTUAL_CALL(_get_menu_options, in_data_arg);
}

void EditorContextMenuPlugin::add_menu_shortcut(const Ref<Shortcut> &in_shortcut, const Callable &in_callable) {
	context_menu_shortcuts.insert(in_shortcut, in_callable);
}

void EditorContextMenuPlugin::add_context_menu_item(const String &in_name_arg, const Callable &in_callable, const Ref<Texture2D> &in_texture) {
	RETURN_IF_MSG(context_menu_items.has(in_name_arg), "Context menu item already registered.");
	RETURN_IF_MSG(context_menu_items.size() == MAX_ITEMS, "Maximum number of context menu items reached.");

	ContextMenuItem item;
	item.item_name = in_name_arg;
	item.callable = in_callable;
	item.icon = in_texture;
	context_menu_items.insert(in_name_arg, item);
}

void EditorContextMenuPlugin::add_context_menu_item_from_shortcut(const String &in_name_arg, const Ref<Shortcut> &in_shortcut, const Ref<Texture2D> &in_texture) {
	Callable *callback = context_menu_shortcuts.getptr(in_shortcut);
	RETURN_IF_NULL_MSG(callback, "Shortcut not registered. Use add_menu_shortcut() first.");

	ContextMenuItem item;
	item.item_name = in_name_arg;
	item.callable = *callback;
	item.icon = in_texture;
	item.shortcut = in_shortcut;
	context_menu_items.insert(in_name_arg, item);
}

void EditorContextMenuPlugin::add_context_submenu_item(const String &in_name_arg, PopupMenu *in_menu, const Ref<Texture2D> &in_texture) {
	RETURN_IF_NULL(in_menu);

	ContextMenuItem item;
	item.item_name = in_name_arg;
	item.icon = in_texture;
	item.submenu = in_menu;
	context_menu_items.insert(in_name_arg, item);
}

void EditorContextMenuPlugin::register_members() {
	ClassRegistry::bind_method(D_METHOD("add_menu_shortcut", "shortcut", "callback"), &EditorContextMenuPlugin::add_menu_shortcut);
	ClassRegistry::bind_method(D_METHOD("add_context_menu_item", "name", "callback", "icon"), &EditorContextMenuPlugin::add_context_menu_item, DEFVAL(Ref<Texture2D>()));
	ClassRegistry::bind_method(D_METHOD("add_context_menu_item_from_shortcut", "name", "shortcut", "icon"), &EditorContextMenuPlugin::add_context_menu_item_from_shortcut, DEFVAL(Ref<Texture2D>()));
	ClassRegistry::bind_method(D_METHOD("add_context_submenu_item", "name", "menu", "icon"), &EditorContextMenuPlugin::add_context_submenu_item, DEFVAL(Ref<Texture2D>()));

	ORBLIT_VIRTUAL_BIND(_get_menu_options, "data");

	BIND_ENUM_VALUE(CONTEXT_SLOT_SCENE_TREE);
	BIND_ENUM_VALUE(CONTEXT_SLOT_FILESYSTEM);
	BIND_ENUM_VALUE(CONTEXT_SLOT_SCRIPT_EDITOR);
	BIND_ENUM_VALUE(CONTEXT_SLOT_FILESYSTEM_CREATE);
	BIND_ENUM_VALUE(CONTEXT_SLOT_SCRIPT_EDITOR_CODE);
	BIND_ENUM_VALUE(CONTEXT_SLOT_SCENE_TABS);
	BIND_ENUM_VALUE(CONTEXT_SLOT_2D_EDITOR);
	BIND_ENUM_VALUE(CONTEXT_SLOT_INSPECTOR_PROPERTY);
}

void EditorContextMenuPluginManager::add_plugin(EditorContextMenuPlugin::ContextMenuSlot in_slot, const Ref<EditorContextMenuPlugin> &in_plugin) {
	RETURN_IF(in_plugin.is_null());
	RETURN_IF(plugin_list.has(in_plugin));

	in_plugin->slot = in_slot;
	plugin_list.push_back(in_plugin);
}

void EditorContextMenuPluginManager::remove_plugin(const Ref<EditorContextMenuPlugin> &in_plugin) {
	RETURN_IF(in_plugin.is_null());
	RETURN_IF(!plugin_list.has(in_plugin));

	plugin_list.erase(in_plugin);
}

bool EditorContextMenuPluginManager::has_plugins_for_slot(ContextMenuSlot in_slot) {
	for (Ref<EditorContextMenuPlugin> &plugin : plugin_list) {
		if (plugin->slot == in_slot) {
			return true;
		}
	}
	return false;
}

void EditorContextMenuPluginManager::add_options_from_plugins(PopupMenu *in_popup, ContextMenuSlot in_slot, const EditorContextMenuPlugin::OptionsData &in_data_arg, int in_id_offset) {
	bool separator_added = false;
	const int icon_size = in_popup->get_theme_constant(CACHED_NAME("class_icon_size"), EditorStringName(Editor));
	int id = EditorContextMenuPlugin::BASE_ID + in_id_offset;

	for (Ref<EditorContextMenuPlugin> &plugin : plugin_list) {
		if (plugin->slot != in_slot) {
			continue;
		}
		plugin->context_menu_items.clear();
		plugin->get_options(in_data_arg);

		HashMap<String, EditorContextMenuPlugin::ContextMenuItem> &items = plugin->context_menu_items;
		if (!separator_added && !items.is_empty()) {
			separator_added = true;
			in_popup->add_separator();
		}

		for (KeyValue<String, EditorContextMenuPlugin::ContextMenuItem> &E : items) {
			EditorContextMenuPlugin::ContextMenuItem &item = E.value;
			item.id = id;

			if (item.submenu) {
				in_popup->add_submenu_entity_item(item.item_name, item.submenu, id);
			} else {
				in_popup->add_item(item.item_name, id);
			}

			if (item.icon.is_valid()) {
				in_popup->set_item_icon(-1, item.icon);
				in_popup->set_item_icon_max_width(-1, icon_size);
			}

			if (item.shortcut.is_valid()) {
				in_popup->set_item_shortcut(-1, item.shortcut, true);
			}
			id++;
		}
	}
}

Callable EditorContextMenuPluginManager::match_custom_shortcut(EditorContextMenuPlugin::ContextMenuSlot in_slot, const Ref<InputEvent> &in_event) {
	for (Ref<EditorContextMenuPlugin> &plugin : plugin_list) {
		if (plugin->slot != in_slot) {
			continue;
		}

		for (KeyValue<Ref<Shortcut>, Callable> &E : plugin->context_menu_shortcuts) {
			if (E.key->matches_event(in_event)) {
				return E.value;
			}
		}
	}
	return Callable();
}

bool EditorContextMenuPluginManager::activate_custom_option(ContextMenuSlot in_slot, int in_option) {
	for (Ref<EditorContextMenuPlugin> &plugin : plugin_list) {
		if (plugin->slot != in_slot) {
			continue;
		}

		for (KeyValue<String, EditorContextMenuPlugin::ContextMenuItem> &E : plugin->context_menu_items) {
			if (E.value.id == in_option) {
				invoke_callback(E.value.callable, plugin->context_data);
				return true;
			}
		}
	}
	return false;
}

void EditorContextMenuPluginManager::invoke_callback(const Callable &in_callback, const Variant &in_arg) {
	const Variant *argptr = &in_arg;
	Callable::CallError ce;
	Variant result;
	in_callback.callp(&argptr, 1, result, ce);

	if (ce.error != Callable::CallError::CALL_OK) {
		RETURN_AFTER_ERROR_MSG("Failed to execute context menu callback: " + Variant::get_callable_error_text(in_callback, &argptr, 1, ce) + ".");
	}
}

void EditorContextMenuPluginManager::create() {
	RETURN_IF(singleton != nullptr);
	singleton = heap_new(EditorContextMenuPluginManager);
}

void EditorContextMenuPluginManager::cleanup() {
	RETURN_IF_NULL(singleton);
	heap_delete(singleton);
	singleton = nullptr;
}
