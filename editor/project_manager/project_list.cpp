/**************************************************************************/
/*  project_list.cpp                                                      */

#include "project_list.h"

#include "core/config/project_settings.h"
#include "core/input/input.h"
#include "core/io/dir_access.h"
#include "core/object/callable_mp.h"
#include "core/os/os.h"
#include "core/os/time.h"
#include "core/version.h"
#include "editor/editor_string_names.h"
#include "editor/file_system/editor_paths.h"
#include "editor/project_manager/project_hero.h"
#include "editor/project_manager/project_manager.h"
#include "editor/project_manager/project_tag.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_scale.h"
#include "scene/resources/image_texture.h"
#include "scene/ui/button.h"
#include "scene/ui/dialogs.h"
#include "scene/ui/flow_container.h"
#include "scene/ui/label.h"
#include "scene/ui/line_edit.h"
#include "scene/ui/popup_menu.h"
#include "scene/ui/progress_bar.h"
#include "scene/ui/texture_button.h"
#include "scene/ui/texture_rect.h"
#include "systems/display/accessibility_system.h"

void ProjectListItemControl::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_THEME_CHANGED: {
			if (icon_needs_reload) {
				// The project icon may not be loaded by the time the control is displayed,
				// so use a loading placeholder.
				project_icon->set_texture(get_editor_theme_icon(CACHED_NAME("ProjectIconLoading")));
			}

			project_title->begin_bulk_theme_override();
			project_title->add_theme_font_override(SCENE_NAME(font), get_theme_font(CACHED_NAME("title"), EditorStringName(EditorFonts)));
			project_title->add_theme_font_size_override(SCENE_NAME(font_size), get_theme_font_size(CACHED_NAME("title_size"), EditorStringName(EditorFonts)));
			project_title->add_theme_color_override(SCENE_NAME(font_color), get_theme_color(SCENE_NAME(font_color), CACHED_NAME("ProjectList")));
			project_title->end_bulk_theme_override();

			project_path->add_theme_color_override(SCENE_NAME(font_color), get_theme_color(SCENE_NAME(font_color), CACHED_NAME("ProjectList")));

			switch (version_match_type) {
				case VersionMatchType::PROJECT_USES_OLDER_MAJOR:
					project_different_version->set_texture(get_editor_theme_icon(CACHED_NAME("ProjectUpgradeMajor")));
					break;
				case VersionMatchType::PROJECT_USES_OLDER_MINOR:
					project_different_version->set_texture(get_editor_theme_icon(CACHED_NAME("ProjectUpgrade")));
					break;
				case VersionMatchType::PROJECT_USES_NEWER_MAJOR:
					project_different_version->set_texture(get_editor_theme_icon(CACHED_NAME("ProjectDowngradeMajor")));
					break;
				case VersionMatchType::PROJECT_USES_NEWER_MINOR:
					project_different_version->set_texture(get_editor_theme_icon(CACHED_NAME("ProjectDowngrade")));
					break;
				default:
					break;
			}

			project_unsupported_features->set_texture(get_editor_theme_icon(CACHED_NAME("NodeWarning")));

			favorite_focus_color = get_theme_color(CACHED_NAME("accent_color"), EditorStringName(Editor));
			_update_favorite_button_focus_color();
			if (is_favorite) {
				favorite_button->set_texture_normal(get_editor_theme_icon(CACHED_NAME("Favorites")));
			} else {
				favorite_button->set_texture_normal(get_editor_theme_icon(CACHED_NAME("Unfavorite")));
			}

			if (project_is_missing) {
				explore_button->set_button_icon(get_editor_theme_icon(CACHED_NAME("FileBroken")));
#if !defined(ANDROID_ENABLED) && !defined(WEB_ENABLED)
			} else {
				explore_button->set_button_icon(get_editor_theme_icon(CACHED_NAME("Load")));
#endif
			}
			menu_button->set_button_icon(get_editor_theme_icon(CACHED_NAME("GuiTabMenuHl")));
		} break;

		case NOTIFICATION_MOUSE_ENTER: {
			is_hovering = true;
			queue_redraw();
			queue_accessibility_update();
		} break;

		case NOTIFICATION_MOUSE_EXIT: {
			is_hovering = false;
			queue_redraw();
			queue_accessibility_update();
		} break;

		case NOTIFICATION_ACCESSIBILITY_UPDATE: {
			RID ae = get_accessibility_element();
			RETURN_IF(ae.is_null());

			AccessibilitySystem::get_singleton()->update_set_role(ae, AccessibilitySystemEnums::AccessibilityRole::ROLE_LIST_BOX_OPTION);
			AccessibilitySystem::get_singleton()->update_set_name(ae, TTR("Project") + " " + project_title->get_text());
			AccessibilitySystem::get_singleton()->update_set_value(ae, project_title->get_text());

			AccessibilitySystem::get_singleton()->update_add_action(ae, AccessibilitySystemEnums::AccessibilityAction::ACTION_CLICK, member_callable(this, &ProjectListItemControl::_accessibility_action_open));
			AccessibilitySystem::get_singleton()->update_add_action(ae, AccessibilitySystemEnums::AccessibilityAction::ACTION_SCROLL_INTO_VIEW, member_callable(this, &ProjectListItemControl::_accessibility_action_scroll_into_view));
			AccessibilitySystem::get_singleton()->update_add_action(ae, AccessibilitySystemEnums::AccessibilityAction::ACTION_FOCUS, member_callable(this, &ProjectListItemControl::_accessibility_action_focus));
			AccessibilitySystem::get_singleton()->update_add_action(ae, AccessibilitySystemEnums::AccessibilityAction::ACTION_BLUR, member_callable(this, &ProjectListItemControl::_accessibility_action_blur));

			ProjectList *pl = get_list();
			if (pl) {
				AccessibilitySystem::get_singleton()->update_set_list_item_index(ae, pl->get_index(this));
			}
			AccessibilitySystem::get_singleton()->update_set_list_item_level(ae, 0);
			AccessibilitySystem::get_singleton()->update_set_list_item_selected(ae, is_selected);
		} break;

		case NOTIFICATION_FOCUS_ENTER: {
			ProjectList *pl = get_list();
			if (pl) {
				int idx = pl->get_index(this);
				if (idx >= 0) {
					// has_focus(true) is false on mouse-initiated focus, true on keyboard navigation.
					pl->select_project(idx, !has_focus(true));

					pl->emit_signal(CACHED_NAME(ProjectList::SIGNAL_SELECTION_CHANGED));
				}
			}
		} break;

		case NOTIFICATION_DRAW: {
			if (is_selected && is_hovering) {
				draw_style_box(get_theme_stylebox(CACHED_NAME("hover_pressed"), CACHED_NAME("ProjectList")), Rect2(Point2(), get_size()));
			} else if (is_selected) {
				draw_style_box(get_theme_stylebox(CACHED_NAME("selected"), CACHED_NAME("ProjectList")), Rect2(Point2(), get_size()));
			} else if (is_hovering) {
				draw_style_box(get_theme_stylebox(CACHED_NAME("hovered"), CACHED_NAME("ProjectList")), Rect2(Point2(), get_size()));
			}
			// Due to how this control works, we can't rely on the built-in way of checking for focus visibility.
			if (has_focus() && !is_focus_hidden) {
				draw_style_box(get_theme_stylebox(CACHED_NAME("focus"), CACHED_NAME("ProjectList")), Rect2(Point2(), get_size()));
			}

			draw_line(Point2(0, get_size().y + 1), Point2(get_size().x, get_size().y + 1), get_theme_color(CACHED_NAME("guide_color"), CACHED_NAME("ProjectList")));
		} break;
	}
}

ProjectList *ProjectListItemControl::get_list() const {
	if (!is_inside_stage()) {
		return nullptr;
	}
	ProjectList *pl = Object::cast_to<ProjectList>(get_parent()->get_parent()->get_parent());
	return pl;
}

void ProjectListItemControl::_accessibility_action_scroll_into_view(const Variant &in_data_arg) {
	ProjectList *pl = get_list();
	if (pl) {
		int idx = pl->get_index(this);
		if (idx >= 0) {
			pl->ensure_project_visible(idx);
		}
	}
}

void ProjectListItemControl::_accessibility_action_open(const Variant &in_data_arg) {
	ProjectList *pl = get_list();
	if (pl && !pl->project_opening_initiated) {
		pl->emit_signal(CACHED_NAME(ProjectList::SIGNAL_PROJECT_ASK_OPEN));
	}
}

void ProjectListItemControl::_accessibility_action_focus(const Variant &in_data_arg) {
	ProjectList *pl = get_list();
	if (pl) {
		int idx = pl->get_index(this);
		if (idx >= 0) {
			pl->ensure_project_visible(idx);
			pl->select_project(idx);
		}
	}
}

void ProjectListItemControl::_accessibility_action_blur(const Variant &in_data_arg) {
	ProjectList *pl = get_list();
	if (pl) {
		int idx = pl->get_index(this);
		if (idx >= 0) {
			pl->ensure_project_visible(idx);
			pl->deselect_project(idx);
		}
	}
}
void ProjectListItemControl::_update_favorite_button_focus_color() {
	if (favorite_button->has_focus()) {
		favorite_button->set_self_modulate(favorite_focus_color);
	} else {
		favorite_button->set_self_modulate(Color(1.0, 1.0, 1.0, 1.0));
	}
}

void ProjectListItemControl::_favorite_button_pressed() {
	emit_signal(CACHED_NAME("favorite_pressed"));
}

void ProjectListItemControl::_explore_button_pressed() {
	emit_signal(CACHED_NAME("explore_pressed"));
}

void ProjectListItemControl::_request_menu() {
	emit_signal(CACHED_NAME("request_menu"), Vector2(menu_button->get_global_position() - get_global_position()));
}

void ProjectListItemControl::set_project_title(const String &in_title) {
	project_title->set_text(in_title);
	project_title->set_accessibility_name(TTRC("Project Name"));
	queue_accessibility_update();
}

void ProjectListItemControl::set_project_path(const String &in_path) {
	project_path->set_text(in_path);
	project_path->set_accessibility_name(TTRC("Project Path"));
	queue_accessibility_update();
}

void ProjectListItemControl::set_tags(const PackedStringArray &in_tags, ProjectList *in_parent_list) {
	for (const String &tag : in_tags) {
		ProjectTag *tag_control = heap_new(ProjectTag(tag));
		tag_container->add_child(tag_control);
		tag_control->connect_button_to(member_callable(in_parent_list, &ProjectList::add_search_tag).bind(tag));
	}
}

void ProjectListItemControl::set_project_icon(const Ref<Texture2D> &in_icon) {
	icon_needs_reload = false;

	// The default project icon is 128×128 to look crisp on hiDPI displays,
	// but we want the actual displayed size to be 96×96 on loDPI displays.
	project_icon->set_expand_mode(TextureRect::EXPAND_IGNORE_SIZE);
	project_icon->set_custom_minimum_size(Size2(96, 96) * EDSCALE);
	project_icon->set_stretch_mode(TextureRect::STRETCH_KEEP_ASPECT_CENTERED);

	project_icon->set_texture(in_icon);
}

Ref<Texture2D> ProjectListItemControl::get_project_icon() const {
	return project_icon->get_texture();
}

void ProjectListItemControl::set_last_edited_info(const String &in_info) {
	last_edited_info->set_text(in_info);
}

void ProjectListItemControl::set_project_version(const String &in_info) {
	project_version->set_text(in_info);
}

void ProjectListItemControl::set_unsupported_features(PackedStringArray in_features) {
	if (in_features.size() > 0) {
		String tooltip_text = "";
		bool unknown_version = false;
		for (int i = 0; i < in_features.size(); i++) {
			if (ProjectList::project_feature_looks_like_version(in_features[i])) {
				PackedStringArray project_version_split = in_features[i].split(".");
				int project_version_major = 0, project_version_minor = 0;
				if (project_version_split.size() >= 2) {
					project_version_major = project_version_split[0].to_int();
					project_version_minor = project_version_split[1].to_int();
				}

				version_match_type = VersionMatchType::PROJECT_USES_SAME;
				if (project_version_major > ORBLIT_VERSION_MAJOR) {
					version_match_type = VersionMatchType::PROJECT_USES_NEWER_MAJOR;
				} else if (project_version_major < ORBLIT_VERSION_MAJOR) {
					version_match_type = VersionMatchType::PROJECT_USES_OLDER_MAJOR;
				} else {
					// Project is same major version.
					// Is it the same minor version, or an upgrade or downgrade?
					if (project_version_minor > ORBLIT_VERSION_MINOR) {
						version_match_type = VersionMatchType::PROJECT_USES_NEWER_MINOR;
					} else if (project_version_minor < ORBLIT_VERSION_MINOR) {
						version_match_type = VersionMatchType::PROJECT_USES_OLDER_MINOR;
					}
				}

				if (version_match_type != VersionMatchType::PROJECT_USES_SAME) {
					String project_version_tooltip_text = TTR("This project was last edited in a different Orblit version: ") + in_features[i] + "\n";
					if (version_match_type == VersionMatchType::PROJECT_USES_OLDER_MAJOR || version_match_type == VersionMatchType::PROJECT_USES_OLDER_MINOR) {
						project_version_tooltip_text += vformat(TTR("Opening it will upgrade it to Orblit %s.%s."), ORBLIT_VERSION_MAJOR, ORBLIT_VERSION_MINOR) + "\n";
					} else if (version_match_type == VersionMatchType::PROJECT_USES_NEWER_MAJOR || version_match_type == VersionMatchType::PROJECT_USES_NEWER_MINOR) {
						project_version_tooltip_text += vformat(TTR("Opening it will downgrade it to Orblit %s.%s."), ORBLIT_VERSION_MAJOR, ORBLIT_VERSION_MINOR) + "\n";
						project_version_tooltip_text += TTR("Downgrading projects is not recommended.") + "\n";
					}
					project_different_version->set_focus_mode(FOCUS_ACCESSIBILITY);
					project_different_version->set_tooltip_text(project_version_tooltip_text);
					project_different_version->show();
				} else {
					project_different_version->hide();
				}
			} else {
				if (in_features[i] == "3.x") {
					version_match_type = VersionMatchType::PROJECT_USES_OLDER_MAJOR;
					String project_version_tooltip_text = TTR("This project was last edited in a different Orblit version: ") + in_features[i] + "\n";
					project_version_tooltip_text += vformat(TTR("Opening it will upgrade it to Orblit %s.%s."), ORBLIT_VERSION_MAJOR, ORBLIT_VERSION_MINOR) + "\n";
					project_different_version->set_focus_mode(FOCUS_ACCESSIBILITY);
					project_different_version->set_tooltip_text(project_version_tooltip_text);
					project_different_version->show();
				} else if (in_features[i] == "u-ver") {
					unknown_version = true;
					project_different_version->hide();
				}
			}

			in_features.remove_at(i);
			i--;
		}

		// This is actually triggered when the project.orblit file's config_version
		// is less than 4, so perhaps it'd be more accurate to say the engine configuration
		// file's version is not supported...? If the config/features array includes
		// a proper version number, it will be displayed alongside the "unknown version"
		// warning otherwise.
		if (unknown_version) {
			tooltip_text += TTR("This project uses an unknown version of Orblit.") + "\n";
		}
		if (in_features.size() > 0) {
			String unsupported_features_str = String(", ").join(in_features);
			tooltip_text += TTR("This project uses features unsupported by the current build:") + "\n" + unsupported_features_str;
		}

		if (tooltip_text.is_empty()) {
			return;
		}
		project_version->set_tooltip_text(tooltip_text);
		project_unsupported_features->set_focus_mode(FOCUS_ACCESSIBILITY);
		project_unsupported_features->set_tooltip_text(tooltip_text);
		project_unsupported_features->show();
	} else {
		project_different_version->hide();
		project_unsupported_features->hide();
	}
}

bool ProjectListItemControl::should_load_project_icon() const {
	return icon_needs_reload;
}

void ProjectListItemControl::set_selected(bool in_selected, bool in_hide_focus) {
	is_selected = in_selected;
	is_focus_hidden = is_selected && in_hide_focus;
	queue_redraw();
	queue_accessibility_update();
}

void ProjectListItemControl::set_is_favorite(bool in_favorite) {
	is_favorite = in_favorite;
	if (in_favorite) {
		favorite_button->set_texture_normal(get_editor_theme_icon(CACHED_NAME("Favorites")));
		favorite_button->set_accessibility_name(TTRC("Remove from Favorites"));
	} else {
		favorite_button->set_texture_normal(get_editor_theme_icon(CACHED_NAME("Unfavorite")));
		favorite_button->set_accessibility_name(TTRC("Add to Favorites"));
	}
}

void ProjectListItemControl::set_is_missing(bool in_missing) {
	project_is_missing = in_missing;

	if (project_is_missing) {
		project_icon->set_modulate(Color(1, 1, 1, 0.5));

		explore_button->set_button_icon(get_editor_theme_icon(CACHED_NAME("FileBroken")));
		explore_button->set_tooltip_text(TTRC("Error: Project is missing on the filesystem."));
	} else {
#if defined(ANDROID_ENABLED) || defined(WEB_ENABLED)
		// Opening the system file manager is not supported on the Android and web editors.
		explore_button->hide();
#else // !defined(ANDROID_ENABLED) && !defined(WEB_ENABLED)
		explore_button->set_button_icon(get_editor_theme_icon(CACHED_NAME("Load")));
		explore_button->set_tooltip_text(OS::get_singleton()->get_platform_string(OS::PLATFORM_STRING_FILE_MANAGER_OPEN));
#endif // defined(ANDROID_ENABLED) || defined(WEB_ENABLED)
	}
}

void ProjectListItemControl::set_is_grayed(bool in_grayed) {
	if (in_grayed) {
		main_vbox->set_modulate(Color(1, 1, 1, 0.5));
		// Don't make the icon less prominent if the parent is already grayed out.
		explore_button->set_modulate(Color(1, 1, 1, 1.0));
	} else {
		main_vbox->set_modulate(Color(1, 1, 1, 1.0));
		explore_button->set_modulate(Color(1, 1, 1, 0.5));
	}
}

void ProjectListItemControl::register_members() {
	ADD_SIGNAL(MethodInfo("favorite_pressed"));
	ADD_SIGNAL(MethodInfo("explore_pressed"));
	ADD_SIGNAL(MethodInfo("request_menu"));
}

ProjectListItemControl::ProjectListItemControl() {
	set_focus_mode(FocusMode::FOCUS_ALL);
	set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	set_theme_type_variation("LauncherProjectCard");
	set_custom_minimum_size(Size2(300, 0) * EDSCALE);

	main_vbox = heap_new(VBoxContainer);
	add_child(main_vbox);

	// The thumbnail holds the icon, with the favorite and menu buttons on top of it.
	PanelContainer *thumbnail = heap_new(PanelContainer);
	thumbnail->set_theme_type_variation("LauncherThumbnail");
	thumbnail->set_custom_minimum_size(Size2(0, 150) * EDSCALE);
	thumbnail->set_mouse_filter(MOUSE_FILTER_PASS);
	main_vbox->add_child(thumbnail);

	project_icon = heap_new(TextureRect);
	project_icon->set_name("ProjectIcon");
	project_icon->set_h_size_flags(SIZE_SHRINK_CENTER);
	project_icon->set_v_size_flags(SIZE_SHRINK_CENTER);
	project_icon->set_mouse_filter(MOUSE_FILTER_PASS);
	thumbnail->add_child(project_icon);

	HBoxContainer *overlay = heap_new(HBoxContainer);
	overlay->set_v_size_flags(SIZE_SHRINK_BEGIN);
	overlay->set_mouse_filter(MOUSE_FILTER_PASS);
	thumbnail->add_child(overlay);

	favorite_button = heap_new(TextureButton);
	favorite_button->set_name("FavoriteButton");
	favorite_button->set_tooltip_text(TTRC("Toggle Favorite"));
	favorite_button->set_auto_translate_mode(AUTO_TRANSLATE_MODE_ALWAYS);
	// This makes the project's "hover" style display correctly when hovering the favorite icon.
	favorite_button->set_mouse_filter(MOUSE_FILTER_PASS);
	overlay->add_child(favorite_button);
	favorite_button->connect(SCENE_NAME(pressed), member_callable(this, &ProjectListItemControl::_favorite_button_pressed));
	favorite_button->connect(SCENE_NAME(focus_entered), member_callable(this, &ProjectListItemControl::_update_favorite_button_focus_color));
	favorite_button->connect(SCENE_NAME(focus_exited), member_callable(this, &ProjectListItemControl::_update_favorite_button_focus_color));

	Control *overlay_gap = heap_new(Control);
	overlay_gap->set_h_size_flags(SIZE_EXPAND_FILL);
	overlay_gap->set_mouse_filter(MOUSE_FILTER_PASS);
	overlay->add_child(overlay_gap);

	menu_button = heap_new(Button);
	menu_button->set_theme_type_variation("LauncherCardMenu");
	menu_button->set_tooltip_text(TTRC("Project actions"));
	menu_button->set_mouse_filter(MOUSE_FILTER_PASS);
	overlay->add_child(menu_button);
	menu_button->connect(SCENE_NAME(pressed), member_callable(this, &ProjectListItemControl::_request_menu));

	// Title, version and the warnings about it.
	HBoxContainer *title_hb = heap_new(HBoxContainer);
	main_vbox->add_child(title_hb);

	project_title = heap_new(Label);
	project_title->set_focus_mode(FOCUS_ACCESSIBILITY);
	project_title->set_name("ProjectName");
	project_title->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	project_title->set_clip_text(true);
	project_title->set_text_overrun_behavior(TextSystem::OVERRUN_TRIM_ELLIPSIS);
	title_hb->add_child(project_title);

	project_unsupported_features = heap_new(TextureRect);
	project_unsupported_features->set_name("ProjectUnsupportedFeatures");
	project_unsupported_features->set_stretch_mode(TextureRect::STRETCH_KEEP_CENTERED);
	title_hb->add_child(project_unsupported_features);
	project_unsupported_features->hide();

	project_different_version = heap_new(TextureRect);
	project_different_version->set_name("ProjectDifferentVersion");
	project_different_version->set_stretch_mode(TextureRect::STRETCH_KEEP_CENTERED);
	title_hb->add_child(project_different_version);
	project_different_version->hide();

	project_version = heap_new(Label);
	project_version->set_focus_mode(FOCUS_ACCESSIBILITY);
	project_version->set_name("ProjectVersion");
	project_version->set_mouse_filter(Control::MOUSE_FILTER_PASS);
	project_version->set_modulate(Color(1, 1, 1, 0.5));
	title_hb->add_child(project_version);

	// The path and the button that shows it in the file manager.
	HBoxContainer *path_hb = heap_new(HBoxContainer);
	main_vbox->add_child(path_hb);

	explore_button = heap_new(Button);
	explore_button->set_name("ExploreButton");
	explore_button->set_tooltip_auto_translate_mode(AUTO_TRANSLATE_MODE_ALWAYS);
	explore_button->set_mouse_filter(MOUSE_FILTER_PASS);
	explore_button->set_tooltip_text(TTRC("Open in file manager"));
	explore_button->set_flat(true);
	path_hb->add_child(explore_button);
	explore_button->connect(SCENE_NAME(pressed), member_callable(this, &ProjectListItemControl::_explore_button_pressed));

	project_path = heap_new(Label);
	project_path->set_name("ProjectPath");
	project_path->set_focus_mode(FOCUS_ACCESSIBILITY);
	project_path->set_structured_text_bidi_override(TextSystem::STRUCTURED_TEXT_FILE);
	project_path->set_clip_text(true);
	project_path->set_text_overrun_behavior(TextSystem::OVERRUN_TRIM_ELLIPSIS);
	project_path->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	project_path->set_modulate(Color(1, 1, 1, 0.5));
	path_hb->add_child(project_path);

	last_edited_info = heap_new(Label);
	last_edited_info->set_focus_mode(FOCUS_ACCESSIBILITY);
	last_edited_info->set_name("LastEditedInfo");
	last_edited_info->set_mouse_filter(Control::MOUSE_FILTER_PASS);
	last_edited_info->set_tooltip_auto_translate_mode(AUTO_TRANSLATE_MODE_ALWAYS);
	last_edited_info->set_tooltip_text(TTRC("Last edited timestamp"));
	last_edited_info->set_modulate(Color(1, 1, 1, 0.5));
	main_vbox->add_child(last_edited_info);

	tag_container = heap_new(HFlowContainer);
	main_vbox->add_child(tag_container);
}

struct ProjectListComparator {
	ProjectList::FilterOption order_option = ProjectList::FilterOption::EDIT_DATE;

	// operator<
	_FORCE_INLINE_ bool operator()(const ProjectList::Item &a, const ProjectList::Item &b) const {
		if (a.favorite && !b.favorite) {
			return true;
		}
		if (b.favorite && !a.favorite) {
			return false;
		}
		switch (order_option) {
			case ProjectList::PATH:
				return a.path < b.path;
			case ProjectList::EDIT_DATE:
				return a.last_edited > b.last_edited;
			case ProjectList::TAGS:
				return a.tag_sort_string < b.tag_sort_string;
			default:
				return a.project_name < b.project_name;
		}
	}
};

String ProjectList::Item::get_last_edited_string() const {
	if (missing) {
		return TTR("Missing Date");
	}

	OS::TimeZoneInfo tz = OS::get_singleton()->get_time_zone_info();
	return Time::get_singleton()->get_datetime_string_from_unix_time(last_edited + tz.bias * 60, true);
}

// Helpers.

bool ProjectList::project_feature_looks_like_version(const String &in_feature) {
	return in_feature.contains_char('.') && in_feature.substr(0, 3).is_numeric();
}

// Notifications.

void ProjectList::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_TRANSLATION_CHANGED: {
			if (is_ready()) {
				for (const Item &item : _projects) {
					_update_project_control_translatable_fields(item);
				}
				_update_hero();
				update_dock_menu();
			}
		} break;

		case NOTIFICATION_THEME_CHANGED: {
			if (project_context_menu) {
				_update_menu_icons();
			}
		} break;

		case NOTIFICATION_FRAME: {
			// Load icons as a coroutine to speed up launch when you have hundreds of projects.
			if (_icon_load_index < _projects.size()) {
				Item &item = _projects.write[_icon_load_index];
				if (item.control->should_load_project_icon()) {
					_load_project_icon(_icon_load_index);
				}
				_icon_load_index++;

				// Scan directories in thread to avoid blocking the window.
			} else if (scan_data && scan_data->scan_in_progress.is_set()) {
				// Wait for the thread.
			} else {
				set_frame_enabled(false);
				if (scan_data) {
					_scan_finished();
				}
			}
		} break;

		case NOTIFICATION_ACCESSIBILITY_UPDATE: {
			RID ae = get_accessibility_element();
			RETURN_IF(ae.is_null());

			AccessibilitySystem::get_singleton()->update_set_role(ae, AccessibilitySystemEnums::AccessibilityRole::ROLE_LIST_BOX);
			AccessibilitySystem::get_singleton()->update_set_list_item_count(ae, _projects.size());
			AccessibilitySystem::get_singleton()->update_set_flag(ae, AccessibilitySystemEnums::AccessibilityFlags::FLAG_MULTISELECTABLE, false);
		}
	}
}

// Projects scan.

void ProjectList::_scan_thread(void *in_scan_data) {
	ScanData *scan_data = static_cast<ScanData *>(in_scan_data);

	for (const String &base_path : scan_data->paths_to_scan) {
		print_verbose(vformat("Scanning for projects in \"%s\".", base_path));
		_scan_folder_recursive(base_path, &scan_data->found_projects, scan_data->scan_in_progress);

		if (!scan_data->scan_in_progress.is_set()) {
			print_verbose("Scan aborted.");
			break;
		}
	}
	print_verbose(vformat("Found %d project(s).", scan_data->found_projects.size()));
	scan_data->scan_in_progress.clear();
}

void ProjectList::_scan_finished() {
	if (scan_data->scan_in_progress.is_set()) {
		// Abort scanning.
		scan_data->scan_in_progress.clear();
	}

	scan_data->thread->wait_to_finish();
	heap_delete(scan_data->thread);
	if (scan_progress) {
		scan_progress->hide();
	}

	for (const String &E : scan_data->found_projects) {
		add_project(E, false);
	}
	heap_delete(scan_data);
	scan_data = nullptr;

	save_config();

	if (ProjectManager::get_singleton()->is_initialized()) {
		update_project_list();
	}
}

// Initialization & loading.

void ProjectList::_migrate_config() {
	// Proposal #1637 moved the project list from editor settings to a separate config file
	// If the new config file doesn't exist, populate it from EditorSettings
	if (FileAccess::exists(_config_path)) {
		return;
	}

	List<PropertyInfo> properties;
	EditorSettings::get_singleton()->get_property_list(&properties);

	for (const PropertyInfo &E : properties) {
		// This is actually something like "projects/C:::Documents::Orblit::Projects::MyGame"
		String property_key = E.name;
		if (!property_key.begins_with("projects/")) {
			continue;
		}

		String path = GET_EDITOR_SETTING(property_key);
		print_line("Migrating legacy project '" + path + "'.");

		String favoriteKey = "favorite_projects/" + property_key.get_slicec('/', 1);
		bool favorite = EditorSettings::get_singleton()->has_setting(favoriteKey);
		add_project(path, favorite);
		if (favorite) {
			EditorSettings::get_singleton()->erase(favoriteKey);
		}
		EditorSettings::get_singleton()->erase(property_key);
	}

	save_config();
}

void ProjectList::save_config() {
	_config.save(_config_path);
}

// Load project data from in_property_key and return it in a ProjectList::Item.
// in_favorite is passed directly into the Item.
ProjectList::Item ProjectList::load_project_data(const String &in_path, bool in_favorite) {
	String conf = in_path.path_join("project.orblit");
	bool grayed = false;
	bool missing = false;
	bool recovery_mode = false;

	Ref<ConfigFile> cf = heap_new(ConfigFile);
	Error cf_err = cf->load(conf);

	int config_version = 0;
	String cf_project_name;
	String project_name = TTR("Unnamed Project");
	if (cf_err == OK) {
		cf_project_name = cf->get_value("application", "config/name", "");
		if (!cf_project_name.is_empty()) {
			project_name = cf_project_name.xml_unescape();
		}
		config_version = (int)cf->get_value("", "config_version", 0);
	}

	if (config_version > ProjectSettings::CONFIG_VERSION) {
		// Comes from an incompatible (more recent) Orblit version, gray it out.
		grayed = true;
	}

	const String description = cf->get_value("application", "config/description", "");
	const PackedStringArray tags = cf->get_value("application", "config/tags", PackedStringArray());
	const String main_scene = cf->get_value("application", "run/main_scene", "");

	String icon = cf->get_value("application", "config/icon", "");
	if (icon.begins_with("uid://")) {
		Error err;
		Ref<FileAccess> file = FileAccess::open(in_path.path_join(".orblit/uid_cache.bin"), FileAccess::READ, &err);
		if (err == OK) {
			icon = ResourceUID::get_path_from_cache(file, icon);
			if (icon.is_empty()) {
				PRINT_WARNING(vformat("Could not load icon from UID for project at path \"%s\". Make sure UID cache exists.", in_path));
			}
		} else {
			// Cache does not exist yet, so ignore and fallback to default icon.
			icon = "";
		}
	}

	PackedStringArray project_features = cf->get_value("application", "config/features", PackedStringArray());
	PackedStringArray unsupported_features = ProjectSettings::get_unsupported_features(project_features);

	String project_version = "?";
	for (int i = 0; i < project_features.size(); i++) {
		if (ProjectList::project_feature_looks_like_version(project_features[i])) {
			project_version = project_features[i];
			break;
		}
	}

	if (config_version < ProjectSettings::CONFIG_VERSION) {
		// Previous versions may not have unsupported features.
		if (config_version == 4) {
			unsupported_features.push_back("3.x");
			project_version = "3.x";
		} else {
			unsupported_features.push_back("u-ver");
		}
	}

	uint64_t last_edited = 0;
	if (cf_err == OK) {
		int *cached_time = modified_time_cache.getptr(in_path);
		if (cached_time) {
			// Modified time may change as a result of Project Manager actions, which will affect sorting.
			// For that reason, the time is read only once.
			last_edited = *cached_time;
		} else {
			// The modification date marks the date the project was last edited.
			// This is because the `project.orblit` file will always be modified
			// when editing a project (but not when running it).
			last_edited = FileAccess::get_modified_time(conf);
			modified_time_cache[in_path] = last_edited;
		}
	} else {
		grayed = true;
		missing = true;
	}

	for (const String &tag : tags) {
		ProjectManager::get_singleton()->add_new_tag(tag);
	}

	// We can't use OS::get_user_dir() because it attempts to load paths from the current loaded project through ProjectSettings,
	// while here we're parsing project files externally. Therefore, we have to replicate its behavior.
	String user_dir;
	if (!cf_project_name.is_empty()) {
		String appname = OS::get_singleton()->get_safe_dir_name(cf_project_name);
		bool use_custom_dir = cf->get_value("application", "config/use_custom_user_dir", false);
		if (use_custom_dir) {
			String custom_dir = OS::get_singleton()->get_safe_dir_name(cf->get_value("application", "config/custom_user_dir_name", ""), true);
			if (custom_dir.is_empty()) {
				custom_dir = appname;
			}
			user_dir = custom_dir;
		} else {
			user_dir = OS::get_singleton()->get_orblit_dir_name().path_join("app_userdata").path_join(appname);
		}
	} else {
		user_dir = OS::get_singleton()->get_orblit_dir_name().path_join("app_userdata").path_join("[unnamed project]");
	}

	String recovery_mode_lock_file = OS::get_singleton()->get_user_data_dir(user_dir).path_join(".recovery_mode_lock");
	recovery_mode = FileAccess::exists(recovery_mode_lock_file);

	return Item(project_name, description, project_version, tags, in_path, icon, main_scene, unsupported_features, last_edited, in_favorite, grayed, missing, recovery_mode, config_version);
}

void ProjectList::_update_icons_async() {
	_icon_load_index = 0;
	set_frame_enabled(true);
}

void ProjectList::_load_project_icon(int in_index) {
	Item &item = _projects.write[in_index];

	Ref<Texture2D> default_icon = get_editor_theme_icon(CACHED_NAME("DefaultProjectIcon"));
	Ref<Texture2D> icon;
	if (!item.icon.is_empty()) {
		Ref<Image> img;
		img.instantiate();
		Error err = img->load(item.icon.replace_first("res://", item.path + "/"));
		if (err == OK) {
			img->resize(default_icon->get_width(), default_icon->get_height(), Image::INTERPOLATE_LANCZOS);
			icon = ImageTexture::create_from_image(img);
		}
	}
	if (icon.is_null()) {
		icon = default_icon;
	}

	item.control->set_project_icon(icon);
	if (in_index == _featured_index) {
		hero->set_project_icon(icon);
	}
}

// Project list updates.

void ProjectList::update_project_list() {
	// This is a full, hard reload of the list. Don't call this unless really required, it's expensive.
	// If you have 150 projects, it may read through 150 files on your disk at once + load 150 icons.
	// FIXME: Does it really have to be a full, hard reload? Runtime updates should be made much cheaper.

	if (ProjectManager::get_singleton()->is_initialized()) {
		// Clear whole list
		for (int i = 0; i < _projects.size(); ++i) {
			Item &project = _projects.write[i];
			CRASH_IF(project.control == nullptr);

			heap_delete(project.control); // Why not queue_destroy()?
		}

		_projects.clear();
		_last_clicked = "";
		_selected_project_paths.clear();

		load_project_list();
	}

	// Create controls
	for (int i = 0; i < _projects.size(); ++i) {
		_create_project_item_control(i);
	}

	sort_projects();
	_update_icons_async();
	update_dock_menu();

	set_v_scroll(0);
	emit_signal(CACHED_NAME(SIGNAL_LIST_CHANGED));
	queue_accessibility_update();
}

void ProjectList::sort_projects() {
	SortArray<Item, ProjectListComparator> sorter;
	sorter.compare.order_option = _order_option;
	sorter.sort(_projects.ptrw(), _projects.size());

	String search_term;
	PackedStringArray tags;

	if (!_search_term.is_empty()) {
		PackedStringArray search_parts = _search_term.split(" ");
		if (search_parts.size() > 1 || search_parts[0].begins_with("tag:")) {
			PackedStringArray remaining;
			for (const String &part : search_parts) {
				if (part.begins_with("tag:")) {
					tags.push_back(part.get_slicec(':', 1));
				} else {
					remaining.append(part);
				}
			}
			search_term = String(" ").join(remaining); // Search term without tags.
		} else {
			search_term = _search_term;
		}
	}

	_featured_index = _find_featured_index();

	for (int i = 0; i < _projects.size(); ++i) {
		Item &item = _projects.write[i];

		bool item_visible = true;
		if (!_search_term.is_empty()) {
			String search_path;
			if (search_term.contains_char('/')) {
				// Search path will match the whole path
				search_path = item.path;
			} else {
				// Search path will only match the last path component to make searching more strict
				search_path = item.path.get_file();
			}

			bool missing_tags = false;
			for (const String &tag : tags) {
				if (!item.tags.has(tag)) {
					missing_tags = true;
					break;
				}
			}

			// When searching, display projects whose name or path contain the search term and whose tags match the searched tags.
			item_visible = !missing_tags && (search_term.is_empty() || item.project_name.containsn(search_term) || search_path.containsn(search_term));
		}

		item.listed = item_visible;
		item.control->set_visible(item_visible && i != _featured_index);
	}

	for (int i = 0; i < _projects.size(); ++i) {
		Item &item = _projects.write[i];
		item.control->get_parent()->move_child(item.control, i);
	}
	_update_hero();

	// Rewind the coroutine because order of projects changed
	_update_icons_async();
	update_dock_menu();
	queue_accessibility_update();
}

int ProjectList::get_project_count() const {
	return _projects.size();
}

void ProjectList::find_projects(const String &in_path) {
	PackedStringArray paths = { in_path };
	find_projects_multiple(paths);
}

void ProjectList::find_projects_multiple(const PackedStringArray &in_paths) {
	if (!scan_progress && is_inside_stage()) {
		scan_progress = heap_new(AcceptDialog);
		scan_progress->set_title(TTRC("Scanning"));
		scan_progress->set_ok_button_text(TTRC("Cancel"));

		VBoxContainer *vb = heap_new(VBoxContainer);
		scan_progress->add_child(vb);

		Label *label = heap_new(Label);
		label->set_text(TTRC("Scanning for projects..."));
		vb->add_child(label);

		ProgressBar *progress = heap_new(ProgressBar);
		progress->set_indeterminate(true);
		vb->add_child(progress);

		add_child(scan_progress);
		scan_progress->connect(SCENE_NAME(confirmed), member_callable(this, &ProjectList::_scan_finished));
		scan_progress->connect("canceled", member_callable(this, &ProjectList::_scan_finished));
	}

	scan_data = heap_new(ScanData);
	scan_data->paths_to_scan = in_paths;
	scan_data->scan_in_progress.set();

	scan_data->thread = heap_new(Thread);
	scan_data->thread->start(_scan_thread, scan_data);

	if (scan_progress) {
		scan_progress->reset_size();
		scan_progress->popup_centered();
	}
	set_frame_enabled(true);
}

void ProjectList::load_project_list() {
	_config.load(_config_path);
	Vector<String> sections = _config.get_sections();

	for (const String &path : sections) {
		bool favorite = _config.get_value(path, "favorite", false);
		_projects.push_back(load_project_data(path, favorite));
	}
}

void ProjectList::_scan_folder_recursive(const String &in_path, List<String> *out_projects, const SafeFlag &in_scan_active) {
	if (!in_scan_active.is_set()) {
		return;
	}

	Ref<DirAccess> da = DirAccess::create(DirAccess::ACCESS_FILESYSTEM);
	Error error = da->change_dir(in_path);
	RETURN_IF_MSG(error != OK, vformat("Failed to open the path \"%s\" for scanning (code %d).", in_path, error));

	da->list_dir_begin();
	String n = da->get_next();
	while (!n.is_empty()) {
		if (!in_scan_active.is_set()) {
			return;
		}

		if (da->current_is_dir() && n[0] != '.') {
			_scan_folder_recursive(da->get_current_dir().path_join(n), out_projects, in_scan_active);
		} else if (n == "project.orblit") {
			out_projects->push_back(da->get_current_dir());
		}
		n = da->get_next();
	}
	da->list_dir_end();
}

// Project list items.

void ProjectList::add_project(const String &dir_path, bool favorite) {
	if (!_config.has_section(dir_path)) {
		_config.set_value(dir_path, "favorite", favorite);
	}
	queue_accessibility_update();
}

int ProjectList::refresh_project(const String &dir_path) {
	// Reloads information about a specific project.
	// If it wasn't loaded and should be in the list, it is added (i.e new project).
	// If it isn't in the list anymore, it is removed.
	// If it is in the list but doesn't exist anymore, it is marked as missing.

	bool should_be_in_list = _config.has_section(dir_path);
	bool is_favorite = _config.get_value(dir_path, "favorite", false);

	bool was_selected = _selected_project_paths.has(dir_path);

	// Remove item in any case
	for (int i = 0; i < _projects.size(); ++i) {
		const Item &existing_item = _projects[i];
		if (existing_item.path == dir_path) {
			_remove_project(i, false);
			break;
		}
	}

	int index = -1;
	if (should_be_in_list) {
		// Recreate it with updated info

		Item item = load_project_data(dir_path, is_favorite);

		_projects.push_back(item);
		_create_project_item_control(_projects.size() - 1);

		sort_projects();

		for (int i = 0; i < _projects.size(); ++i) {
			if (_projects[i].path == dir_path) {
				if (was_selected) {
					ensure_project_visible(i);
				}
				_load_project_icon(i);

				index = i;
				break;
			}
		}
	}

	return index;
}

int ProjectList::get_index(const ProjectListItemControl *in_control) const {
	for (int i = 0; i < _projects.size(); ++i) {
		if (_projects[i].control == in_control) {
			return i;
		}
	}
	return -1;
}

void ProjectList::ensure_project_visible(int in_index) {
	if (in_index == _featured_index) {
		hero->grab_open_focus();
		return;
	}
	// Since follow focus is enabled.
	_projects[in_index].control->grab_focus(true);
}

void ProjectList::_create_project_item_control(int in_index) {
	// Will be added last in the list, so make sure indexes match
	RETURN_IF(in_index != project_list_flow->get_child_count());

	Item &item = _projects.write[in_index];
	RETURN_IF(item.control != nullptr); // Already created

	ProjectListItemControl *hb = heap_new(ProjectListItemControl);
	item.control = hb;

	_update_project_control_translatable_fields(item);

	hb->set_project_path(item.path);
	hb->set_tooltip_text(item.description);
	hb->set_tags(item.tags, this);
	hb->set_project_version(item.project_version);

	hb->set_is_favorite(item.favorite);
	hb->set_is_missing(item.missing);
	hb->set_is_grayed(item.grayed);

	hb->connect(SCENE_NAME(gui_input), member_callable(this, &ProjectList::_list_item_input).bind(hb));
	hb->connect("favorite_pressed", member_callable(this, &ProjectList::_on_favorite_pressed).bind(hb));

#if !defined(ANDROID_ENABLED) && !defined(WEB_ENABLED)
	hb->connect("explore_pressed", member_callable(this, &ProjectList::_on_explore_pressed).bind(item.path));
#endif
	hb->connect("request_menu", member_callable(this, &ProjectList::_open_menu).bind(hb));

	project_list_flow->add_child(hb);
}

void ProjectList::_update_project_control_translatable_fields(const Item &item) {
	ProjectListItemControl *control = item.control;

	control->set_project_title(!item.missing ? item.project_name : TTR("Missing Project"));
	control->set_last_edited_info(item.get_last_edited_string());
	control->set_unsupported_features(item.unsupported_features.duplicate());
}

void ProjectList::_toggle_project(int in_index) {
	// This methods adds to the selection or removes from the
	// selection.
	Item &item = _projects.write[in_index];

	if (_selected_project_paths.has(item.path)) {
		_deselect_project_nocheck(in_index);
	} else {
		_select_project_nocheck(in_index);
	}
}

void ProjectList::_remove_project(int in_index, bool in_update_config) {
	const Item item = _projects[in_index]; // Take a copy

	_selected_project_paths.erase(item.path);

	if (_last_clicked == item.path) {
		_last_clicked = "";
	}

	heap_delete(item.control);
	_projects.remove_at(in_index);

	if (in_update_config) {
		_config.erase_section(item.path);
		// Not actually saving the file, in case you are doing more changes to settings
	}

	queue_accessibility_update();
	update_dock_menu();
}

void ProjectList::_list_item_input(const Ref<InputEvent> &in_ev, Control *in_hb) {
	Ref<InputEventMouseButton> mb = in_ev;
	int clicked_index = in_hb->get_index();
	const Item &clicked_project = _projects[clicked_index];

	if (mb.is_valid() && mb->is_pressed()) {
		if (mb->get_button_index() == MouseButton::LEFT) {
			if (mb->is_shift_pressed() && _selected_project_paths.size() > 0 && !_last_clicked.is_empty() && clicked_project.path != _last_clicked) {
				int anchor_index = -1;
				for (int i = 0; i < _projects.size(); ++i) {
					const Item &p = _projects[i];
					if (p.path == _last_clicked) {
						anchor_index = p.control->get_index();
						break;
					}
				}
				CRASH_IF(anchor_index == -1);
				_select_project_range(anchor_index, clicked_index);

			} else if (mb->is_command_or_control_pressed()) {
				_toggle_project(clicked_index);

			} else {
				_last_clicked = clicked_project.path;
				select_project(clicked_index, true);
			}

			emit_signal(CACHED_NAME(SIGNAL_SELECTION_CHANGED));

			// Do not allow opening a project more than once using a single project manager instance.
			// Opening the same project in several editor instances at once can lead to various issues.
			if (!mb->is_command_or_control_pressed() && mb->is_double_click() && !project_opening_initiated) {
				emit_signal(CACHED_NAME(SIGNAL_PROJECT_ASK_OPEN));
			}
		} else if (mb->get_button_index() == MouseButton::RIGHT) {
			_open_menu(mb->get_position(), in_hb);
		}
	}

	Ref<InputEventKey> kev = in_ev;

	if (kev.is_valid() && kev->is_pressed()) {
		switch (kev->get_keycode()) {
			case Key::ENTER: {
				if (!project_opening_initiated) {
					emit_signal(CACHED_NAME(SIGNAL_PROJECT_ASK_OPEN));
				}
				accept_event();
			} break;
			case Key::E: {
				_on_explore_pressed(clicked_project.path);
				accept_event();
			} break;
			case Key::F: {
				if (kev->is_command_or_control_pressed()) {
					return; // Focus the search box by the ProjectManager.
				}
				_on_favorite_pressed(in_hb);
				accept_event();
			} break;
			default: {
			} break;
		}
	}
}

void ProjectList::_on_favorite_pressed(Entity *in_hb) {
	ProjectListItemControl *control = Object::cast_to<ProjectListItemControl>(in_hb);

	int index = control->get_index();
	Item item = _projects.write[index]; // Take copy

	item.favorite = !item.favorite;

	_config.set_value(item.path, "favorite", item.favorite);
	save_config();

	_projects.write[index] = item;

	control->set_is_favorite(item.favorite);

	sort_projects();

	// As controls are sorted, the calls are delayed in case follow focus does not take effect.
	if (Input::get_singleton()->is_key_pressed(Key::ALT)) {
		member_callable((ScrollContainer *)this, &ScrollContainer::ensure_control_visible).call_deferred(control);
	} else {
		// Do not follow the control when toggling.
		member_callable(this, &ProjectList::ensure_project_visible).call_deferred(index);
	}

	update_dock_menu();
}

void ProjectList::_on_explore_pressed(const String &in_path) {
	OS::get_singleton()->shell_show_in_file_manager(in_path, true);
}

int ProjectList::_find_featured_index() const {
	// The hero stays out of the way while a search narrows the list.
	if (!_search_term.is_empty()) {
		return -1;
	}
	int featured = -1;
	for (int i = 0; i < _projects.size(); ++i) {
		if (!_projects[i].missing && (featured < 0 || _projects[i].last_edited > _projects[featured].last_edited)) {
			featured = i;
		}
	}
	return featured;
}

void ProjectList::_update_hero() {
	hero->set_visible(_featured_index >= 0);
	if (_featured_index < 0) {
		return;
	}
	const Item &item = _projects[_featured_index];
	hero->show_project(item.project_name, item.path, item.get_last_edited_string());
	hero->set_project_icon(item.control->get_project_icon());
}

void ProjectList::_open_featured() {
	select_project(_featured_index, true);
	emit_signal(CACHED_NAME(SIGNAL_SELECTION_CHANGED));
	if (!project_opening_initiated) {
		emit_signal(CACHED_NAME(SIGNAL_PROJECT_ASK_OPEN));
	}
}

void ProjectList::_open_featured_menu(const Vector2 &in_screen_position) {
	select_project(_featured_index, true);
	emit_signal(CACHED_NAME(SIGNAL_SELECTION_CHANGED));
	_popup_menu(_featured_index, in_screen_position);
}

void ProjectList::_open_menu(const Vector2 &in_at, Control *in_hb) {
	_popup_menu(in_hb->get_index(), in_hb->get_screen_position() + in_at);
}

void ProjectList::_popup_menu(int in_index, const Vector2 &in_screen_position) {
	const Item &clicked_project = _projects[in_index];

	if (!project_context_menu) {
		project_context_menu = heap_new(PopupMenu);
		project_context_menu->add_item(TTRC("Open in Editor"), MENU_EDIT);
		project_context_menu->add_item(TTRC("Open in Editor (Verbose Mode)"), MENU_EDIT_VERBOSE);
		project_context_menu->add_item(TTRC("Open in Editor (Recovery Mode)"), MENU_EDIT_RECOVERY);
		project_context_menu->add_item(TTRC("Run Project"), MENU_RUN);
		project_context_menu->add_separator();
#if !defined(ANDROID_ENABLED) && !defined(WEB_ENABLED)
		project_context_menu->add_item(OS::get_singleton()->get_platform_string(OS::PLATFORM_STRING_FILE_MANAGER_OPEN), MENU_SHOW_IN_FILE_MANAGER);
#endif // !defined(ANDROID_ENABLED) && !defined(WEB_ENABLED)
		project_context_menu->add_item(TTRC("Copy Path"), MENU_COPY_PATH);
		project_context_menu->add_separator();
		project_context_menu->add_item(TTRC("Rename"), MENU_RENAME);
		project_context_menu->add_item(TTRC("Manage Tags"), MENU_MANAGE_TAGS);
		project_context_menu->add_item(TTRC("Duplicate"), MENU_DUPLICATE);
		project_context_menu->add_item(TTRC("Remove from Project List"), MENU_REMOVE);
		add_child(project_context_menu);
		project_context_menu->connect(SCENE_NAME(id_pressed), member_callable(this, &ProjectList::_menu_option));
		_update_menu_icons();
	}
	if (clicked_project.control->is_visible_in_stage()) {
		clicked_project.control->grab_focus(true);
	}

	for (int id : Vector<int>{
				 MENU_EDIT,
				 MENU_EDIT_VERBOSE,
				 MENU_EDIT_RECOVERY,
				 MENU_RUN,
#if !defined(ANDROID_ENABLED) && !defined(WEB_ENABLED)
				 MENU_SHOW_IN_FILE_MANAGER,
#endif
				 MENU_RENAME,
				 MENU_MANAGE_TAGS,
				 MENU_DUPLICATE }) {
		project_context_menu->set_item_disabled(project_context_menu->get_item_index(id), clicked_project.missing);
	}

	project_context_menu->set_position(in_screen_position);
	project_context_menu->reset_size();
	project_context_menu->popup();
}

void ProjectList::_menu_option(int in_option) {
	emit_signal(SIGNAL_MENU_OPTION_SELECTED, in_option);
}

void ProjectList::_update_menu_icons() {
	project_context_menu->set_item_icon(project_context_menu->get_item_index(MENU_EDIT), get_editor_theme_icon("Edit"));
	project_context_menu->set_item_icon(project_context_menu->get_item_index(MENU_EDIT_VERBOSE), get_editor_theme_icon("Notification"));
	project_context_menu->set_item_icon(project_context_menu->get_item_index(MENU_EDIT_RECOVERY), get_editor_theme_icon("NodeWarning"));
	project_context_menu->set_item_icon(project_context_menu->get_item_index(MENU_RUN), get_editor_theme_icon("Play"));
#if !defined(ANDROID_ENABLED) && !defined(WEB_ENABLED)
	project_context_menu->set_item_icon(project_context_menu->get_item_index(MENU_SHOW_IN_FILE_MANAGER), get_editor_theme_icon("Load"));
#endif
	project_context_menu->set_item_icon(project_context_menu->get_item_index(MENU_COPY_PATH), get_editor_theme_icon("ActionCopy"));
	project_context_menu->set_item_icon(project_context_menu->get_item_index(MENU_RENAME), get_editor_theme_icon("Rename"));
	project_context_menu->set_item_icon(project_context_menu->get_item_index(MENU_MANAGE_TAGS), get_editor_theme_icon("Script"));
	project_context_menu->set_item_icon(project_context_menu->get_item_index(MENU_DUPLICATE), get_editor_theme_icon("Duplicate"));
	project_context_menu->set_item_icon(project_context_menu->get_item_index(MENU_REMOVE), get_editor_theme_icon("Remove"));
}

// Project list selection.

void ProjectList::_clear_project_selection() {
	Vector<Item> previous_selected_items = get_selected_projects();
	_selected_project_paths.clear();

	for (int i = 0; i < previous_selected_items.size(); ++i) {
		previous_selected_items[i].control->set_selected(false);
	}
	queue_accessibility_update();
}

void ProjectList::_select_project_nocheck(int in_index, bool in_hide_focus) {
	Item &item = _projects.write[in_index];
	_selected_project_paths.insert(item.path);
	item.control->set_selected(true, in_hide_focus);
	queue_accessibility_update();
}

void ProjectList::_deselect_project_nocheck(int in_index) {
	Item &item = _projects.write[in_index];
	_selected_project_paths.erase(item.path);
	item.control->set_selected(false);
	queue_accessibility_update();
}

inline void _sort_project_range(int &a, int &b) {
	if (a > b) {
		int temp = a;
		a = b;
		b = temp;
	}
}

void ProjectList::_select_project_range(int in_begin, int in_end_arg) {
	_clear_project_selection();

	_sort_project_range(in_begin, in_end_arg);
	for (int i = in_begin; i <= in_end_arg; ++i) {
		_select_project_nocheck(i);
	}
}

void ProjectList::select_project(int in_index, bool in_hide_focus) {
	// This method keeps only one project selected.
	_clear_project_selection();
	_select_project_nocheck(in_index, in_hide_focus);
}

void ProjectList::deselect_project(int in_index) {
	_deselect_project_nocheck(in_index);
}

void ProjectList::select_first_visible_project() {
	_clear_project_selection();

	for (int i = 0; i < _projects.size(); i++) {
		if (_projects[i].listed) {
			_select_project_nocheck(i);
			break;
		}
	}
}

void ProjectList::deselect_all_visible_projects() {
	for (int i = 0; i < _projects.size(); i++) {
		if (_projects[i].listed) {
			_deselect_project_nocheck(i);
		}
	}
}

void ProjectList::select_all_visible_projects() {
	for (int i = 0; i < _projects.size(); i++) {
		if (_projects[i].listed) {
			_select_project_nocheck(i);
		}
	}
}

Vector<ProjectList::Item> ProjectList::get_selected_projects() const {
	Vector<Item> items;
	if (_selected_project_paths.is_empty()) {
		return items;
	}
	items.resize(_selected_project_paths.size());
	int j = 0;
	for (int i = 0; i < _projects.size(); ++i) {
		const Item &item = _projects[i];
		if (_selected_project_paths.has(item.path)) {
			items.write[j++] = item;
		}
	}
	RETURN_VALUE_IF(j != items.size(), items);
	return items;
}

const HashSet<String> &ProjectList::get_selected_project_keys() const {
	// Faster if that's all you need
	return _selected_project_paths;
}

int ProjectList::get_single_selected_index() const {
	if (_selected_project_paths.is_empty()) {
		// Default selection
		return 0;
	}
	String key;
	if (_selected_project_paths.size() == 1) {
		// Only one selected
		key = *_selected_project_paths.begin();
	} else {
		// Multiple selected, consider the last clicked one as "main"
		key = _last_clicked;
	}
	for (int i = 0; i < _projects.size(); ++i) {
		if (_projects[i].path == key) {
			return i;
		}
	}
	return 0;
}

void ProjectList::erase_selected_projects(bool in_delete_project_contents) {
	if (_selected_project_paths.is_empty()) {
		return;
	}

	for (int i = 0; i < _projects.size(); ++i) {
		Item &item = _projects.write[i];
		if (_selected_project_paths.has(item.path) && item.listed) {
			_config.erase_section(item.path);

			// Comment out for now until we have a better warning system to
			// ensure users delete their project only.
			//if (in_delete_project_contents) {
			//	OS::get_singleton()->move_to_trash(item.path);
			//}

			heap_delete(item.control);
			_projects.remove_at(i);
			--i;
		}
	}

	save_config();
	_selected_project_paths.clear();
	_last_clicked = "";

	update_dock_menu();
}

// Missing projects.

bool ProjectList::is_any_project_missing() const {
	for (int i = 0; i < _projects.size(); ++i) {
		if (_projects[i].missing) {
			return true;
		}
	}
	return false;
}

void ProjectList::erase_missing_projects() {
	if (_projects.is_empty()) {
		return;
	}

	int deleted_count = 0;
	int remaining_count = 0;

	for (int i = 0; i < _projects.size(); ++i) {
		const Item &item = _projects[i];

		if (item.missing) {
			_remove_project(i, true);
			--i;
			++deleted_count;

		} else {
			++remaining_count;
		}
	}

	print_line("Removed " + itos(deleted_count) + " projects from the list, remaining " + itos(remaining_count) + " projects");
	save_config();
}

// Project list sorting and filtering.

void ProjectList::set_search_term(String in_search_term) {
	_search_term = in_search_term;
}

void ProjectList::add_search_tag(const String &in_tag) {
	const String tag_string = "tag:" + in_tag;

	int exists = _search_term.find(tag_string);
	if (exists > -1) {
		_search_term = _search_term.erase(exists, tag_string.length() + 1);
	} else if (_search_term.is_empty() || _search_term.ends_with(" ")) {
		_search_term += tag_string;
	} else {
		_search_term += " " + tag_string;
	}
	ProjectManager::get_singleton()->get_search_box()->set_text(_search_term);

	sort_projects();
}

void ProjectList::set_order_option(int in_option, bool in_save) {
	FilterOption selected = (FilterOption)in_option;
	if (in_save) {
		EditorSettings::get_singleton()->set("project_manager/sorting_order", in_option);
		EditorSettings::get_singleton()->save();
	}
	_order_option = selected;

	sort_projects();
}

// Global menu integration.

void ProjectList::update_dock_menu() {
	if (!NativeMenu::get_singleton()->has_feature(NativeMenu::FEATURE_GLOBAL_MENU)) {
		return;
	}
	RID dock_rid = NativeMenu::get_singleton()->get_system_menu(NativeMenu::DOCK_MENU_ID);
	NativeMenu::get_singleton()->clear(dock_rid);

	int favs_added = 0;
	int total_added = 0;
	for (int i = 0; i < _projects.size(); ++i) {
		if (!_projects[i].grayed && !_projects[i].missing) {
			if (_projects[i].favorite) {
				favs_added++;
			} else {
				if (favs_added != 0) {
					NativeMenu::get_singleton()->add_separator(dock_rid);
				}
				favs_added = 0;
			}
			NativeMenu::get_singleton()->add_item(dock_rid, _projects[i].project_name + " ( " + _projects[i].path + " )", member_callable(this, &ProjectList::_global_menu_open_project), Callable(), i);
			total_added++;
		}
	}
	if (total_added != 0) {
		NativeMenu::get_singleton()->add_separator(dock_rid);
	}
	NativeMenu::get_singleton()->add_item(dock_rid, TTR("New Window"), member_callable(this, &ProjectList::_global_menu_new_window));
}

void ProjectList::_global_menu_new_window(const Variant &in_tag) {
	List<String> args;
	args.push_back("-p");
	OS::get_singleton()->create_instance(args);
}

void ProjectList::_global_menu_open_project(const Variant &in_tag) {
	int idx = (int)in_tag;

	if (idx >= 0 && idx < _projects.size()) {
		String conf = _projects[idx].path.path_join("project.orblit");
		List<String> args;
		args.push_back(conf);
		OS::get_singleton()->create_instance(args);
	}
}

// Object methods.

void ProjectList::register_members() {
	ADD_SIGNAL(MethodInfo(SIGNAL_LIST_CHANGED));
	ADD_SIGNAL(MethodInfo(SIGNAL_SELECTION_CHANGED));
	ADD_SIGNAL(MethodInfo(SIGNAL_PROJECT_ASK_OPEN));
	ADD_SIGNAL(MethodInfo(SIGNAL_MENU_OPTION_SELECTED));
}

ProjectList::ProjectList() {
	set_follow_focus(true);

	VBoxContainer *content = heap_new(VBoxContainer);
	content->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	content->add_theme_constant_override("separation", 16 * EDSCALE);
	add_child(content);

	hero = heap_new(ProjectHero);
	hero->hide();
	hero->connect("open_pressed", member_callable(this, &ProjectList::_open_featured));
	hero->connect("menu_pressed", member_callable(this, &ProjectList::_open_featured_menu));
	content->add_child(hero);

	project_list_flow = heap_new(HFlowContainer);
	project_list_flow->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	project_list_flow->add_theme_constant_override("h_separation", 16 * EDSCALE);
	project_list_flow->add_theme_constant_override("v_separation", 16 * EDSCALE);
	content->add_child(project_list_flow);

	_config_path = EditorPaths::get_singleton()->get_data_dir().path_join("projects.cfg");
	_migrate_config();
}
