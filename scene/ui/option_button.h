/**************************************************************************/
/*  option_button.h                                                       */

#pragma once

#include "scene/property_list_helper.h"
#include "scene/ui/button.h"
#include "scene/ui/popup_menu.h"

class OptionButton : public Button {
	ORBLIT_CLASS(OptionButton, Button);

	bool disable_shortcuts = false;
	PopupMenu *popup = nullptr;
	int current = -1;
	bool fit_to_longest_item = true;
	Vector2 _cached_size;
	bool cache_refresh_pending = false;
	bool allow_reselect = false;
	bool initialized = false;
	int queued_current = -1;

	struct ThemeCache {
		Ref<StyleBox> normal;

		Color font_color;
		Color font_focus_color;
		Color font_pressed_color;
		Color font_hover_color;
		Color font_hover_pressed_color;
		Color font_disabled_color;

		int h_separation = 0;

		Ref<Texture2D> arrow_icon;
		int arrow_margin = 0;
		int modulate_arrow = 0;
	} theme_cache;

	static inline PropertyListHelper base_property_helper;
	PropertyListHelper property_helper;

	void _focused(int in_which);
	void _selected(int in_which);
	void _select(int in_which, bool in_emit = false);
	void _select_int(int in_which);
	void _refresh_size_cache();
	void _dummy_setter() {} // Stub for PropertyListHelper (_set() doesn't use it).

	virtual void pressed() override;

protected:
	Size2 get_minimum_size() const override;
	virtual void _queue_update_size_cache() override;
	virtual String _get_translated_text(const String &in_text) const override;

	void _notification(int in_what);
	bool _set(const StringName &in_name_arg, const Variant &in_value);
	bool _get(const StringName &in_name_arg, Variant &out_ret) const { return property_helper.property_get_value(in_name_arg, out_ret); }
	void _get_property_list(List<PropertyInfo> *in_list_arg) const { property_helper.get_property_list(in_list_arg); }
	bool _property_can_revert(const StringName &in_name_arg) const { return property_helper.property_can_revert(in_name_arg); }
	bool _property_get_revert(const StringName &in_name_arg, Variant &out_property) const { return property_helper.property_get_revert(in_name_arg, out_property); }
	void _validate_property(PropertyInfo &in_property) const;
	static void register_members();

	virtual void shortcut_input(const Ref<InputEvent> &in_event) override;

public:
	// ATTENTION: This is used by the POT generator's scene parser. If the number of properties returned by `_get_items()` ever changes,
	// this value should be updated to reflect the new size.
	static const int ITEM_PROPERTY_SIZE = 5;

	void add_icon_item(const Ref<Texture2D> &in_icon, const String &in_label, int in_id_arg = -1);
	void add_item(const String &in_label, int in_id_arg = -1);

	void set_item_text(int in_idx_arg, const String &in_text);
	void set_item_icon(int in_idx_arg, const Ref<Texture2D> &in_icon);
	void set_item_id(int in_idx_arg, int in_id_arg);
	void set_item_metadata(int in_idx_arg, const Variant &in_metadata);
	void set_item_disabled(int in_idx_arg, bool in_disabled);
	void set_item_tooltip(int in_idx_arg, const String &in_tooltip);
	void set_item_auto_translate_mode(int in_idx_arg, AutoTranslateMode in_mode);

	String get_item_text(int in_idx_arg) const;
	Ref<Texture2D> get_item_icon(int in_idx_arg) const;
	int get_item_id(int in_idx_arg) const;
	int get_item_index(int in_id_arg) const;
	Variant get_item_metadata(int in_idx_arg) const;
	bool is_item_disabled(int in_idx_arg) const;
	bool is_item_separator(int in_idx_arg) const;
	String get_item_tooltip(int in_idx_arg) const;
	AutoTranslateMode get_item_auto_translate_mode(int in_idx_arg) const;

	void set_search_bar_enabled(bool in_enabled);
	bool is_search_bar_enabled() const;

	void set_search_bar_min_item_count(int in_count);
	int get_search_bar_min_item_count() const;

	void set_search_bar_fuzzy_search_enabled(bool in_enabled);
	bool is_search_bar_fuzzy_search_enabled() const;

	void set_search_bar_fuzzy_search_max_misses(int in_max_misses);
	int get_search_bar_fuzzy_search_max_misses() const;

	bool has_selectable_items() const;
	int get_selectable_item(bool in_from_last = false) const;

	void set_item_count(int in_count);
	int get_item_count() const;
	void set_fit_to_longest_item(bool in_fit);
	bool is_fit_to_longest_item() const;

	void set_allow_reselect(bool in_allow);
	bool get_allow_reselect() const;

	void add_separator(const String &in_text = "");

	void clear();

	void select(int in_idx_arg);
	int get_selected() const;
	int get_selected_id() const;
	Variant get_selected_metadata() const;

	void remove_item(int in_idx_arg);

	PopupMenu *get_popup() const;
	void show_popup();

	void set_disable_shortcuts(bool in_disabled);

#ifdef TOOLS_ENABLED
	PackedStringArray get_configuration_warnings() const override;
#endif

	OptionButton(const String &in_text = String());
	~OptionButton();
};
