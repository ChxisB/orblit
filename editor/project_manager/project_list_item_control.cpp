/**************************************************************************/
/*  project_list_item_control.cpp                                         */

#include "editor/project_manager/project_list_item_control.h"

#include "core/object/callable_mp.h"
#include "core/version.h"
#include "editor/editor_string_names.h"
#include "editor/file_system/project_card.h"
#include "editor/project_manager/project_list.h"
#include "editor/project_manager/project_placeholder_art.h"
#include "editor/project_manager/project_tag.h"
#include "editor/themes/editor_scale.h"
#include "scene/ui/button.h"
#include "scene/ui/flow_container.h"
#include "scene/ui/label.h"
#include "scene/ui/texture_button.h"
#include "scene/ui/texture_rect.h"
#include "systems/display/accessibility_system.h"

// A label that lets the card below it still see the mouse.
static Label *make_project_card_label(const StringName &in_style) {
	Label *label = heap_new(Label);
	label->set_theme_type_variation(in_style);
	label->set_mouse_filter(Control::MOUSE_FILTER_PASS);
	return label;
}

void ProjectListItemControl::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_THEME_CHANGED: {
			_apply_theme();
		} break;
		case NOTIFICATION_MOUSE_ENTER:
		case NOTIFICATION_MOUSE_EXIT: {
			_set_hovering(in_what == NOTIFICATION_MOUSE_ENTER);
		} break;
		case NOTIFICATION_ACCESSIBILITY_UPDATE: {
			_update_accessibility();
		} break;
		case NOTIFICATION_FOCUS_ENTER: {
			_select_on_focus();
		} break;
		case NOTIFICATION_DRAW: {
			_draw_highlight();
		} break;
	}
}

void ProjectListItemControl::_apply_theme() {
	project_unsupported_features->set_texture(get_editor_theme_icon(CACHED_NAME("NodeWarning")));

	favorite_focus_color = get_theme_color(CACHED_NAME("accent_color"), EditorStringName(Editor));
	_update_favorite_button_focus_color();
	_update_favorite_look();
	menu_button->set_button_icon(get_editor_theme_icon(CACHED_NAME("GuiEllipsis")));
}

void ProjectListItemControl::_set_hovering(bool in_hovering) {
	is_hovering = in_hovering;
	queue_redraw();
	queue_accessibility_update();
}

void ProjectListItemControl::_update_accessibility() {
	RID ae = get_accessibility_element();
	RETURN_IF(ae.is_null());

	AccessibilitySystem *accessibility = AccessibilitySystem::get_singleton();
	accessibility->update_set_role(ae, AccessibilitySystemEnums::AccessibilityRole::ROLE_LIST_BOX_OPTION);
	accessibility->update_set_name(ae, TTR("Project") + " " + project_title->get_text());
	accessibility->update_set_value(ae, project_title->get_text());

	accessibility->update_add_action(ae, AccessibilitySystemEnums::AccessibilityAction::ACTION_CLICK, member_callable(this, &ProjectListItemControl::_accessibility_action_open));
	accessibility->update_add_action(ae, AccessibilitySystemEnums::AccessibilityAction::ACTION_SCROLL_INTO_VIEW, member_callable(this, &ProjectListItemControl::_accessibility_action_scroll_into_view));
	accessibility->update_add_action(ae, AccessibilitySystemEnums::AccessibilityAction::ACTION_FOCUS, member_callable(this, &ProjectListItemControl::_accessibility_action_focus));
	accessibility->update_add_action(ae, AccessibilitySystemEnums::AccessibilityAction::ACTION_BLUR, member_callable(this, &ProjectListItemControl::_accessibility_action_blur));

	const ProjectList *list = get_list();
	if (list) {
		accessibility->update_set_list_item_index(ae, list->get_index(this));
	}
	accessibility->update_set_list_item_level(ae, 0);
	accessibility->update_set_list_item_selected(ae, is_selected);
}

void ProjectListItemControl::_select_on_focus() {
	ProjectList *list = nullptr;
	const int row = _get_row(list);
	if (row < 0) {
		return;
	}
	// has_focus(true) is false when the mouse gave the focus and true for the keyboard.
	list->select_project(row, !has_focus(true));
	list->emit_signal(CACHED_NAME(ProjectList::SIGNAL_SELECTION_CHANGED));
}

// The list decides which cards show focus, so the built in focus drawing is not enough.
void ProjectListItemControl::_draw_highlight() {
	const Rect2 area(Point2(), get_size());
	const StringName theme_type = CACHED_NAME("ProjectList");
	if (is_selected && is_hovering) {
		draw_style_box(get_theme_stylebox(CACHED_NAME("hover_pressed"), theme_type), area);
	} else if (is_selected) {
		draw_style_box(get_theme_stylebox(CACHED_NAME("selected"), theme_type), area);
	} else if (is_hovering) {
		draw_style_box(get_theme_stylebox(CACHED_NAME("hovered"), theme_type), area);
	}
	if (has_focus() && !is_focus_hidden) {
		draw_style_box(get_theme_stylebox(CACHED_NAME("focus"), theme_type), area);
	}
}

ProjectList *ProjectListItemControl::get_list() const {
	if (!is_inside_stage()) {
		return nullptr;
	}
	return Object::cast_to<ProjectList>(get_parent()->get_parent());
}

int ProjectListItemControl::_get_row(ProjectList *&r_list) const {
	r_list = get_list();
	return r_list ? r_list->get_index(this) : -1;
}

void ProjectListItemControl::_accessibility_action_open(const Variant &in_data_arg) {
	ProjectList *list = get_list();
	if (list && !list->project_opening_initiated) {
		list->emit_signal(CACHED_NAME(ProjectList::SIGNAL_PROJECT_ASK_OPEN));
	}
}

void ProjectListItemControl::_accessibility_action_scroll_into_view(const Variant &in_data_arg) {
	ProjectList *list = nullptr;
	const int row = _get_row(list);
	if (row >= 0) {
		list->ensure_project_visible(row);
	}
}

void ProjectListItemControl::_accessibility_action_focus(const Variant &in_data_arg) {
	ProjectList *list = nullptr;
	const int row = _get_row(list);
	if (row >= 0) {
		list->ensure_project_visible(row);
		list->select_project(row);
	}
}

void ProjectListItemControl::_accessibility_action_blur(const Variant &in_data_arg) {
	ProjectList *list = nullptr;
	const int row = _get_row(list);
	if (row >= 0) {
		list->ensure_project_visible(row);
		list->deselect_project(row);
	}
}

void ProjectListItemControl::_update_favorite_button_focus_color() {
	favorite_button->set_self_modulate(favorite_button->has_focus() ? favorite_focus_color : Color(1, 1, 1, 1));
}

void ProjectListItemControl::_favorite_button_pressed() {
	emit_signal(CACHED_NAME("favorite_pressed"));
}

void ProjectListItemControl::_request_menu() {
	emit_signal(CACHED_NAME("request_menu"), Vector2(menu_button->get_global_position() - get_global_position()));
}

void ProjectListItemControl::set_project_title(const String &in_title) {
	project_title->set_text(in_title);
	project_title->set_accessibility_name(TTRC("Project Name"));
	queue_accessibility_update();
}

void ProjectListItemControl::set_tags(const PackedStringArray &in_tags, ProjectList *in_parent_list) {
	for (int i = 0; i < MIN(int(in_tags.size()), MAX_SHOWN_TAGS); i++) {
		ProjectTag *chip = heap_new(ProjectTag(in_tags[i]));
		tag_container->add_child(chip);
		chip->connect_button_to(member_callable(in_parent_list, &ProjectList::add_search_tag).bind(in_tags[i]));
	}
	// A card has room for two tags. The rest sit in the tooltip of a "+N" pill.
	const int hidden = int(in_tags.size()) - MAX_SHOWN_TAGS;
	if (hidden > 0) {
		Label *more = make_project_card_label("LauncherPill");
		more->set_text(vformat("+%d", hidden));
		more->set_tooltip_text(String(", ").join(in_tags.slice(MAX_SHOWN_TAGS)));
		tag_container->add_child(more);
	}
}

void ProjectListItemControl::set_project_picture(const Ref<Texture2D> &in_picture) {
	icon_needs_reload = false;
	project_icon->set_texture(in_picture);
}

void ProjectListItemControl::set_shape_seed(uint32_t in_seed) {
	shape_seed = in_seed;
	project_icon->queue_redraw();
}

void ProjectListItemControl::_draw_placeholder() {
	if (project_icon->get_texture().is_null()) {
		ProjectPlaceholderArt::draw(project_icon, shape_seed);
	}
}

// The box takes the shape of a card picture at any card width.
void ProjectListItemControl::_fit_picture() {
	project_icon->set_custom_minimum_size(Size2(0, Math::round(picture_box->get_size().x * ProjectCard::HEIGHT / ProjectCard::WIDTH)));
}

void ProjectListItemControl::set_last_edited_info(const String &in_info) {
	last_edited_info->set_text(in_info);
}

void ProjectListItemControl::set_project_version(const String &in_version_arg) {
	project_version->set_text(in_version_arg);
	project_version->set_visible(!in_version_arg.is_empty());
}

void ProjectListItemControl::_show_version_pill(const String &in_tooltip) {
	project_different_version->set_text(is_older_version() ? TTR("Needs update") : TTR("Newer version"));
	project_different_version->set_focus_mode(FOCUS_ACCESSIBILITY);
	project_different_version->set_tooltip_text(in_tooltip);
	project_different_version->show();
}

void ProjectListItemControl::set_unsupported_features(const PackedStringArray &in_features) {
	if (in_features.is_empty()) {
		project_different_version->hide();
		project_unsupported_features->hide();
		return;
	}
	for (const String &feature : in_features) {
		_apply_version_feature(feature);
	}
	// The card names no feature. The dialog that opens a project lists them.
	_show_feature_warning(in_features.has("u-ver"), PackedStringArray());
}

void ProjectListItemControl::_apply_version_feature(const String &in_feature) {
	if (in_feature == "u-ver") {
		project_different_version->hide();
		return;
	}
	if (ProjectList::project_feature_looks_like_version(in_feature)) {
		version_relation = ProjectListRules::compare_version(in_feature);
	} else if (in_feature == "3.x") {
		version_relation = ProjectListRules::VersionRelation::OLDER_MAJOR;
	} else {
		return;
	}
	if (version_relation == ProjectListRules::VersionRelation::SAME) {
		project_different_version->hide();
	} else {
		_show_version_pill(_describe_version_change(in_feature));
	}
}

String ProjectListItemControl::_describe_version_change(const String &in_feature) const {
	String text = TTR("This project was last edited in a different Orblit version: ") + in_feature + "\n";
	if (is_older_version()) {
		text += vformat(TTR("Opening it will upgrade it to Orblit %s.%s."), ORBLIT_VERSION_MAJOR, ORBLIT_VERSION_MINOR) + "\n";
	} else {
		text += vformat(TTR("Opening it will downgrade it to Orblit %s.%s."), ORBLIT_VERSION_MAJOR, ORBLIT_VERSION_MINOR) + "\n";
		text += TTR("Downgrading projects is not recommended.") + "\n";
	}
	return text;
}

void ProjectListItemControl::_show_feature_warning(bool in_unknown_version, const PackedStringArray &in_unnamed_features) {
	String warning;
	// "u-ver" stands for a project file from before version 4, which may not name a version at all.
	if (in_unknown_version) {
		warning += TTR("This project uses an unknown version of Orblit.") + "\n";
	}
	if (!in_unnamed_features.is_empty()) {
		warning += TTR("This project uses features unsupported by the current build:") + "\n" + String(", ").join(in_unnamed_features);
	}
	if (warning.is_empty()) {
		return;
	}
	project_version->set_tooltip_text(warning);
	project_unsupported_features->set_focus_mode(FOCUS_ACCESSIBILITY);
	project_unsupported_features->set_tooltip_text(warning);
	project_unsupported_features->show();
}

void ProjectListItemControl::set_selected(bool in_selected, bool in_hide_focus) {
	is_selected = in_selected;
	is_focus_hidden = is_selected && in_hide_focus;
	queue_redraw();
	queue_accessibility_update();
}

void ProjectListItemControl::set_is_favorite(bool in_favorite) {
	is_favorite = in_favorite;
	favorite_button->set_accessibility_name(in_favorite ? TTRC("Remove from Favorites") : TTRC("Add to Favorites"));
	_update_favorite_look();
}

// One star for both states. A favorite takes the accent and the rest stay faint.
void ProjectListItemControl::_update_favorite_look() {
	favorite_button->set_texture_normal(get_editor_theme_icon(CACHED_NAME("Favorites")));
	favorite_button->set_modulate(is_favorite ? favorite_focus_color : Color(1, 1, 1, 0.3));
}

void ProjectListItemControl::set_is_missing(bool in_missing) {
	missing_pill->set_visible(in_missing);
	if (in_missing) {
		project_icon->set_modulate(Color(1, 1, 1, 0.5));
	}
}

void ProjectListItemControl::set_is_grayed(bool in_grayed) {
	body->set_modulate(Color(1, 1, 1, in_grayed ? 0.5 : 1.0));
}

void ProjectListItemControl::register_members() {
	ADD_SIGNAL(MethodInfo("favorite_pressed"));
	ADD_SIGNAL(MethodInfo("request_menu"));
}

ProjectListItemControl::ProjectListItemControl() {
	set_focus_mode(FocusMode::FOCUS_ALL);
	set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	set_theme_type_variation("LauncherProjectCard");
	set_h_size_flags(SIZE_EXPAND_FILL);

	body = heap_new(VBoxContainer);
	body->add_theme_constant_override("separation", 10 * EDSCALE);
	add_child(body);

	_build_picture();
	_build_title_row();
	_build_pill_row();
}

void ProjectListItemControl::_build_picture() {
	picture_box = heap_new(PanelContainer);
	picture_box->set_theme_type_variation("LauncherCardPicture");
	// Cuts the picture to the rounded corners of the box.
	picture_box->set_clip_children_mode(CLIP_CHILDREN_AND_DRAW);
	picture_box->set_mouse_filter(MOUSE_FILTER_PASS);
	body->add_child(picture_box);
	picture_box->connect(SCENE_NAME(resized), member_callable(this, &ProjectListItemControl::_fit_picture));

	project_icon = heap_new(TextureRect);
	project_icon->set_name("ProjectIcon");
	project_icon->set_expand_mode(TextureRect::EXPAND_IGNORE_SIZE);
	project_icon->set_stretch_mode(TextureRect::STRETCH_KEEP_ASPECT_COVERED);
	project_icon->set_mouse_filter(MOUSE_FILTER_PASS);
	picture_box->add_child(project_icon);
	project_icon->connect(SCENE_NAME(draw), member_callable(this, &ProjectListItemControl::_draw_placeholder));
}

void ProjectListItemControl::_build_title_row() {
	HBoxContainer *row = heap_new(HBoxContainer);
	row->add_theme_constant_override("separation", 6 * EDSCALE);
	body->add_child(row);

	project_title = heap_new(Label);
	project_title->set_theme_type_variation("LauncherRowTitle");
	project_title->set_focus_mode(FOCUS_ACCESSIBILITY);
	project_title->set_name("ProjectName");
	project_title->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	project_title->set_clip_text(true);
	project_title->set_text_overrun_behavior(TextSystem::OVERRUN_TRIM_ELLIPSIS);
	row->add_child(project_title);

	project_unsupported_features = heap_new(TextureRect);
	project_unsupported_features->set_name("ProjectUnsupportedFeatures");
	project_unsupported_features->set_stretch_mode(TextureRect::STRETCH_KEEP_CENTERED);
	row->add_child(project_unsupported_features);
	project_unsupported_features->hide();

	_build_row_buttons(row);
}

void ProjectListItemControl::_build_row_buttons(HBoxContainer *in_row) {
	favorite_button = heap_new(TextureButton);
	favorite_button->set_name("FavoriteButton");
	favorite_button->set_tooltip_text(TTRC("Toggle Favorite"));
	favorite_button->set_auto_translate_mode(AUTO_TRANSLATE_MODE_ALWAYS);
	favorite_button->set_v_size_flags(SIZE_SHRINK_CENTER);
	// Lets the card keep its hover style while the mouse is over the star.
	favorite_button->set_mouse_filter(MOUSE_FILTER_PASS);
	in_row->add_child(favorite_button);
	favorite_button->connect(SCENE_NAME(pressed), member_callable(this, &ProjectListItemControl::_favorite_button_pressed));
	const Callable recolor = member_callable(this, &ProjectListItemControl::_update_favorite_button_focus_color);
	favorite_button->connect(SCENE_NAME(focus_entered), recolor);
	favorite_button->connect(SCENE_NAME(focus_exited), recolor);

	menu_button = heap_new(Button);
	menu_button->set_theme_type_variation("LauncherRowMenu");
	menu_button->set_v_size_flags(SIZE_SHRINK_CENTER);
	menu_button->set_tooltip_text(TTRC("Project actions"));
	menu_button->set_mouse_filter(MOUSE_FILTER_PASS);
	in_row->add_child(menu_button);
	menu_button->connect(SCENE_NAME(pressed), member_callable(this, &ProjectListItemControl::_request_menu));
}

void ProjectListItemControl::_build_pill_row() {
	// Pills that do not fit wrap onto a new line, so one card cannot widen its column.
	HFlowContainer *row = heap_new(HFlowContainer);
	row->add_theme_constant_override("h_separation", 6 * EDSCALE);
	row->add_theme_constant_override("v_separation", 6 * EDSCALE);
	body->add_child(row);

	missing_pill = make_project_card_label("LauncherPillError");
	missing_pill->set_text(TTRC("Missing"));
	missing_pill->set_tooltip_text(TTRC("Error: Project is missing on the filesystem."));
	missing_pill->set_auto_translate_mode(AUTO_TRANSLATE_MODE_ALWAYS);
	missing_pill->set_tooltip_auto_translate_mode(AUTO_TRANSLATE_MODE_ALWAYS);
	missing_pill->hide();
	row->add_child(missing_pill);

	project_different_version = make_project_card_label("LauncherPillWarn");
	project_different_version->set_name("ProjectDifferentVersion");
	project_different_version->hide();
	row->add_child(project_different_version);

	project_version = make_project_card_label("LauncherPill");
	project_version->set_focus_mode(FOCUS_ACCESSIBILITY);
	project_version->set_name("ProjectVersion");
	project_version->hide();
	row->add_child(project_version);

	tag_container = heap_new(HBoxContainer);
	tag_container->add_theme_constant_override("separation", 6 * EDSCALE);
	row->add_child(tag_container);

	last_edited_info = make_project_card_label("LauncherRowMeta");
	last_edited_info->set_focus_mode(FOCUS_ACCESSIBILITY);
	last_edited_info->set_name("LastEditedInfo");
	last_edited_info->set_h_size_flags(SIZE_EXPAND_FILL);
	last_edited_info->set_horizontal_alignment(HORIZONTAL_ALIGNMENT_RIGHT);
	last_edited_info->set_v_size_flags(SIZE_SHRINK_CENTER);
	last_edited_info->set_tooltip_auto_translate_mode(AUTO_TRANSLATE_MODE_ALWAYS);
	last_edited_info->set_tooltip_text(TTRC("Last edited timestamp"));
	row->add_child(last_edited_info);
}
