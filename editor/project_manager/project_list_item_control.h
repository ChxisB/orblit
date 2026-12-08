/**************************************************************************/
/*  project_list_item_control.h                                           */

#pragma once

#include "editor/project_manager/project_list_rules.h"
#include "scene/ui/panel_container.h"

class Button;
class HBoxContainer;
class Label;
class ProjectList;
class TextureButton;
class TextureRect;
class VBoxContainer;

// The card of one project in the list.
class ProjectListItemControl : public PanelContainer {
	ORBLIT_CLASS(ProjectListItemControl, PanelContainer)

	VBoxContainer *body = nullptr;
	TextureButton *favorite_button = nullptr;

	PanelContainer *picture_box = nullptr;
	TextureRect *project_icon = nullptr;
	Label *project_title = nullptr;
	Label *last_edited_info = nullptr;
	Label *project_version = nullptr;
	Label *missing_pill = nullptr;
	TextureRect *project_unsupported_features = nullptr;
	Label *project_different_version = nullptr;
	HBoxContainer *tag_container = nullptr;
	Button *menu_button = nullptr;

	Color favorite_focus_color;

	bool icon_needs_reload = true;
	uint32_t shape_seed = 0;
	bool is_selected = false;
	bool is_focus_hidden = false;
	bool is_hovering = false;
	bool is_favorite = false;

	static constexpr int MAX_SHOWN_TAGS = 2;

	ProjectListRules::VersionRelation version_relation = ProjectListRules::VersionRelation::SAME;

	void _build_picture();
	void _build_title_row();
	void _build_row_buttons(HBoxContainer *in_row);
	void _build_pill_row();

	void _fit_picture();
	void _draw_placeholder();
	void _update_favorite_button_focus_color();
	void _update_favorite_look();
	void _favorite_button_pressed();
	void _request_menu();

	void _apply_theme();
	void _set_hovering(bool in_hovering);
	void _update_accessibility();
	void _select_on_focus();
	void _draw_highlight();

	void _apply_version_feature(const String &in_feature);
	[[nodiscard]] String _describe_version_change(const String &in_feature) const;
	void _show_version_pill(const String &in_tooltip);
	void _show_feature_warning(bool in_unknown_version, const PackedStringArray &in_unnamed_features);

	// Null until the card is in the tree of a list.
	[[nodiscard]] ProjectList *get_list() const;
	// The row of this card in its list, or -1. The list comes back through r_list.
	[[nodiscard]] int _get_row(ProjectList *&r_list) const;

	void _accessibility_action_open(const Variant &in_data_arg);
	void _accessibility_action_scroll_into_view(const Variant &in_data_arg);
	void _accessibility_action_focus(const Variant &in_data_arg);
	void _accessibility_action_blur(const Variant &in_data_arg);

protected:
	void _notification(int in_what);
	static void register_members();

public:
	void set_project_title(const String &in_title);
	void set_tags(const PackedStringArray &in_tags, ProjectList *in_parent_list);
	void set_project_picture(const Ref<Texture2D> &in_picture);
	void set_shape_seed(uint32_t in_seed);
	void set_last_edited_info(const String &in_info);
	void set_project_version(const String &in_version_arg);
	void set_unsupported_features(const PackedStringArray &in_features);

	[[nodiscard]] bool should_load_project_icon() const { return icon_needs_reload; }
	[[nodiscard]] bool is_older_version() const { return version_relation == ProjectListRules::VersionRelation::OLDER_MAJOR || version_relation == ProjectListRules::VersionRelation::OLDER_MINOR; }
	void set_selected(bool in_selected, bool in_hide_focus = false);

	void set_is_favorite(bool in_favorite);
	void set_is_missing(bool in_missing);
	void set_is_grayed(bool in_grayed);

	ProjectListItemControl();
};
