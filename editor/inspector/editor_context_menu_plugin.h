/**************************************************************************/
/*  editor_context_menu_plugin.h                                          */

#pragma once

#include "core/object/orblit_virtual.gen.h"
#include "core/object/ref_counted.h"
#include "core/variant/typed_dictionary.h"

class InputEvent;
class PopupMenu;
class Shortcut;
class Texture2D;

class EditorContextMenuPlugin : public RefCounted {
	ORBLIT_CLASS(EditorContextMenuPlugin, RefCounted);

	friend class EditorContextMenuPluginManager;

	static constexpr int MAX_ITEMS = 100;

	int slot = -1;

public:
	enum ContextMenuSlot {
		CONTEXT_SLOT_SCENE_TREE,
		CONTEXT_SLOT_FILESYSTEM,
		CONTEXT_SLOT_SCRIPT_EDITOR,
		CONTEXT_SLOT_FILESYSTEM_CREATE,
		CONTEXT_SLOT_SCRIPT_EDITOR_CODE,
		CONTEXT_SLOT_SCENE_TABS,
		CONTEXT_SLOT_2D_EDITOR,
		CONTEXT_SLOT_INSPECTOR_PROPERTY,
	};
	static constexpr int BASE_ID = 2000;

	using OptionsData = TypedDictionary<StringName, Variant>;

	struct ContextMenuItem {
		int id = 0;
		String item_name;
		Callable callable;
		Ref<Texture2D> icon;
		Ref<Shortcut> shortcut;
		PopupMenu *submenu = nullptr;
	};

private:
	HashMap<String, ContextMenuItem> context_menu_items;
	HashMap<Ref<Shortcut>, Callable> context_menu_shortcuts;

	OptionsData context_data;

protected:
	static void register_members();

	ORBLIT_VIRTUAL1(_get_menu_options, const OptionsData &);

public:
	virtual void get_options(const OptionsData &in_data_arg);

	void add_menu_shortcut(const Ref<Shortcut> &in_shortcut, const Callable &in_callable);
	void add_context_menu_item(const String &in_name_arg, const Callable &in_callable, const Ref<Texture2D> &in_texture);
	void add_context_menu_item_from_shortcut(const String &in_name_arg, const Ref<Shortcut> &in_shortcut, const Ref<Texture2D> &in_texture);
	void add_context_submenu_item(const String &in_name_arg, PopupMenu *in_menu, const Ref<Texture2D> &in_texture);
};

DECLARE_VARIANT_ENUM(EditorContextMenuPlugin::ContextMenuSlot);

class EditorContextMenuPluginManager : public Object {
	ORBLIT_CLASS(EditorContextMenuPluginManager, Object);

	using ContextMenuSlot = EditorContextMenuPlugin::ContextMenuSlot;
	static inline EditorContextMenuPluginManager *singleton = nullptr;

	LocalVector<Ref<EditorContextMenuPlugin>> plugin_list;

public:
	static EditorContextMenuPluginManager *get_singleton() { return singleton; }

	void add_plugin(ContextMenuSlot in_slot, const Ref<EditorContextMenuPlugin> &in_plugin);
	void remove_plugin(const Ref<EditorContextMenuPlugin> &in_plugin);

	bool has_plugins_for_slot(ContextMenuSlot in_slot);
	void add_options_from_plugins(PopupMenu *in_popup, ContextMenuSlot in_slot, const EditorContextMenuPlugin::OptionsData &in_data_arg, int in_id_offset = 0);
	void add_options_from_plugins(PopupMenu *in_popup, ContextMenuSlot in_slot, const Vector<String> &in_paths, const Variant &in_data_arg, int in_id_offset = 0);
	Callable match_custom_shortcut(ContextMenuSlot in_slot, const Ref<InputEvent> &in_event);
	bool activate_custom_option(ContextMenuSlot in_slot, int in_option);

	void invoke_callback(const Callable &in_callback, const Variant &in_arg);

	static void create();
	static void cleanup();
};
