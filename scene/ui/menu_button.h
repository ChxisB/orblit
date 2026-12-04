/**************************************************************************/
/*  menu_button.h                                                         */

#pragma once

#include "scene/property_list_helper.h"
#include "scene/ui/button.h"
#include "scene/ui/popup_menu.h"

class MenuButton : public Button {
	ORBLIT_CLASS(MenuButton, Button);

	bool switch_on_hover = false;
	bool disable_shortcuts = false;
	PopupMenu *popup = nullptr;

	static inline PropertyListHelper base_property_helper;
	PropertyListHelper property_helper;

	void _popup_visibility_changed(bool in_visible);

protected:
	void _notification(int in_what);
	bool _set(const StringName &in_name_arg, const Variant &in_value);
	bool _get(const StringName &in_name_arg, Variant &out_ret) const;
	void _get_property_list(List<PropertyInfo> *in_list_arg) const { property_helper.get_property_list(in_list_arg); }
	bool _property_can_revert(const StringName &in_name_arg) const { return property_helper.property_can_revert(in_name_arg); }
	bool _property_get_revert(const StringName &in_name_arg, Variant &out_property) const { return property_helper.property_get_revert(in_name_arg, out_property); }
	static void register_members();
	virtual void shortcut_input(const Ref<InputEvent> &in_event) override;

public:
	virtual void pressed() override;

	PopupMenu *get_popup() const;
	void show_popup();

	void set_switch_on_hover(bool in_enabled);
	bool is_switch_on_hover();
	void set_disable_shortcuts(bool in_disabled);

	void set_item_count(int in_count);
	int get_item_count() const;

#ifdef TOOLS_ENABLED
	PackedStringArray get_configuration_warnings() const override;
#endif

	MenuButton(const String &in_text = String());
	~MenuButton();
};
