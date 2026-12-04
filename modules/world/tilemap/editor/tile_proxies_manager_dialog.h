/**************************************************************************/
/*  tile_proxies_manager_dialog.h                                         */

#pragma once

#include "../tile_set.h"

#include "editor/inspector/editor_properties.h"
#include "scene/ui/dialogs.h"
#include "scene/ui/item_list.h"

class EditorPropertyVector2i;
class EditorUndoRedoManager;

class TileProxiesManagerDialog : public ConfirmationDialog {
	ORBLIT_CLASS(TileProxiesManagerDialog, ConfirmationDialog);

private:
	int committed_actions_count = 0;
	Ref<TileSet> tile_set;

	TileMapCell from;
	TileMapCell to;

	// GUI
	ItemList *source_level_list = nullptr;
	ItemList *coords_level_list = nullptr;
	ItemList *alternative_level_list = nullptr;

	EditorPropertyInteger *source_from_property_editor = nullptr;
	EditorPropertyVector2i *coords_from_property_editor = nullptr;
	EditorPropertyInteger *alternative_from_property_editor = nullptr;
	EditorPropertyInteger *source_to_property_editor = nullptr;
	EditorPropertyVector2i *coords_to_property_editor = nullptr;
	EditorPropertyInteger *alternative_to_property_editor = nullptr;

	PopupMenu *popup_menu = nullptr;
	void _right_clicked(int in_item, Vector2 in_local_mouse_pos, MouseButton in_mouse_button_index, Object *in_item_list);
	void _menu_id_pressed(int in_id_arg);
	void _delete_selected_bindings();
	void _update_lists();
	void _update_enabled_property_editors();
	void _property_changed(const String &in_path, const Variant &in_value, const String &in_name_arg, bool in_changing);
	void _add_button_pressed();

	void _clear_invalid_button_pressed();
	void _clear_all_button_pressed();

protected:
	bool _set(const StringName &in_name_arg, const Variant &in_value);
	bool _get(const StringName &in_name_arg, Variant &out_ret) const;
	void _unhandled_key_input(Ref<InputEvent> in_event);
	virtual void cancel_pressed() override;
	static void register_members();

public:
	void update_tile_set(Ref<TileSet> in_tile_set);

	TileProxiesManagerDialog();
};
