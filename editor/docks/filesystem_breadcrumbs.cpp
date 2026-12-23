/**************************************************************************/
/*  filesystem_breadcrumbs.cpp                                            */

#include "filesystem_breadcrumbs.h"

#include "core/config/project_settings.h"
#include "core/object/callable_mp.h"
#include "editor/editor_string_names.h"
#include "scene/ui/box_container.h"
#include "scene/ui/button.h"
#include "scene/ui/line_edit.h"
#include "scene/ui/scroll_container.h"
#include "scene/ui/texture_rect.h"

static const char *const FAVORITES = "Favorites";

String FileSystemBreadcrumbs::get_shown_path(const String &in_path) {
	return in_path.trim_prefix("res://");
}

String FileSystemBreadcrumbs::get_real_path(const String &in_typed) {
	return in_typed.contains("://") ? in_typed : "res://" + in_typed.trim_prefix("/");
}

String FileSystemBreadcrumbs::get_project_label() {
	const String name = GET_PROJECT_SETTING("application/config/name");
	return name.is_empty() ? TTR("Project") : name;
}

void FileSystemBreadcrumbs::set_folder(const String &in_folder) {
	folder = in_folder;
	_rebuild();
}

void FileSystemBreadcrumbs::_add_crumb(const String &in_text, const String &in_path) {
	if (crumbs->get_child_count() > 0) {
		TextureRect *chevron = heap_new(TextureRect);
		chevron->set_texture(get_editor_theme_icon(CACHED_NAME("ChevronRight")));
		chevron->set_stretch_mode(TextureRect::STRETCH_KEEP_CENTERED);
		chevron->set_flip_h(is_layout_rtl());
		chevron->set_mouse_filter(MOUSE_FILTER_PASS);
		crumbs->add_child(chevron);
	}

	Button *crumb = heap_new(Button);
	crumb->set_text(in_text);
	crumb->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	crumb->set_focus_mode(FOCUS_ACCESSIBILITY);
	crumb->set_theme_type_variation(SCENE_NAME(FlatButton));
	crumb->connect(SCENE_NAME(pressed), member_callable(this, &FileSystemBreadcrumbs::_crumb_pressed).bind(in_path));
	crumbs->add_child(crumb);
}

void FileSystemBreadcrumbs::_rebuild() {
	// The pressed name can be the one asking for this, so the old ones leave on the next frame.
	while (crumbs->get_child_count() > 0) {
		Entity *child = crumbs->get_child(0);
		crumbs->remove_child(child);
		child->queue_destroy();
	}

	if (folder == FAVORITES) {
		_add_crumb(TTR("Favorites"), folder);
	} else {
		_add_crumb(get_project_label(), "res://");
		String path = "res://";
		for (const String &part : get_shown_path(folder).split("/", false)) {
			path += part + "/";
			_add_crumb(part, path);
		}
	}

	Button *first = Object::cast_to<Button>(crumbs->get_child(0));
	first->set_button_icon(get_editor_theme_icon(CACHED_NAME("Folder")));
	Button *current = Object::cast_to<Button>(crumbs->get_child(-1));
	current->set_theme_type_variation(CACHED_NAME("PathCrumbCurrent"));
	member_callable(this, &FileSystemBreadcrumbs::_show_end).call_deferred();
}

// A path too long for the row keeps the folder on show in view.
void FileSystemBreadcrumbs::_show_end() {
	scroll->set_h_scroll(scroll->get_h_scroll_bar()->get_max());
}

void FileSystemBreadcrumbs::_crumb_pressed(const String &in_path) {
	emit_signal(CACHED_NAME("path_chosen"), in_path);
}

void FileSystemBreadcrumbs::start_typing() {
	path_edit->set_text(folder == FAVORITES ? String() : get_shown_path(folder));
	scroll->hide();
	path_edit->show();
	path_edit->grab_focus();
	path_edit->select_all();
}

void FileSystemBreadcrumbs::_stop_typing() {
	path_edit->hide();
	scroll->show();
}

void FileSystemBreadcrumbs::_path_submitted(const String &in_text) {
	_stop_typing();
	emit_signal(CACHED_NAME("path_chosen"), get_real_path(in_text.strip_edges()));
}

void FileSystemBreadcrumbs::_editing_toggled(bool in_editing) {
	if (!in_editing) {
		_stop_typing();
	}
}

void FileSystemBreadcrumbs::gui_input(const Ref<InputEvent> &in_event) {
	const Ref<InputEventMouseButton> button = in_event;
	if (button.is_valid() && button->is_pressed() && button->get_button_index() == MouseButton::LEFT) {
		start_typing();
		accept_event();
	}
}

void FileSystemBreadcrumbs::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_THEME_CHANGED:
		case NOTIFICATION_TRANSLATION_CHANGED:
		case NOTIFICATION_LAYOUT_DIRECTION_CHANGED: {
			_rebuild();
		} break;
	}
}

void FileSystemBreadcrumbs::register_members() {
	ADD_SIGNAL(MethodInfo("path_chosen", PropertyInfo(Variant::STRING, "path")));
}

FileSystemBreadcrumbs::FileSystemBreadcrumbs() {
	set_theme_type_variation("PathCrumbs");

	scroll = heap_new(ScrollContainer);
	scroll->set_horizontal_scroll_mode(ScrollContainer::SCROLL_MODE_SHOW_NEVER);
	scroll->set_vertical_scroll_mode(ScrollContainer::SCROLL_MODE_DISABLED);
	scroll->set_mouse_filter(MOUSE_FILTER_PASS);
	scroll->connect(SCENE_NAME(resized), member_callable(this, &FileSystemBreadcrumbs::_show_end), CONNECT_DEFERRED);
	add_child(scroll);

	crumbs = heap_new(HBoxContainer);
	crumbs->add_theme_constant_override("separation", 0);
	scroll->add_child(crumbs);

	path_edit = heap_new(LineEdit);
	path_edit->set_structured_text_bidi_override(TextSystem::STRUCTURED_TEXT_FILE);
	path_edit->set_accessibility_name(TTRC("Path"));
	path_edit->connect(SCENE_NAME(text_submitted), member_callable(this, &FileSystemBreadcrumbs::_path_submitted));
	path_edit->connect(CACHED_NAME("editing_toggled"), member_callable(this, &FileSystemBreadcrumbs::_editing_toggled));
	path_edit->hide();
	add_child(path_edit);
}
