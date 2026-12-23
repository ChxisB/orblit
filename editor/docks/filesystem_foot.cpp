/**************************************************************************/
/*  filesystem_foot.cpp                                                   */

#include "filesystem_foot.h"

#include "core/io/file_access.h"
#include "core/object/callable_mp.h"
#include "editor/docks/filesystem_breadcrumbs.h"
#include "editor/editor_string_names.h"
#include "editor/themes/editor_scale.h"
#include "scene/ui/button.h"
#include "scene/ui/label.h"
#include "scene/ui/panel_container.h"
#include "scene/ui/texture_rect.h"
#include "systems/display/display_system.h"

// Narrower than this, the path would crowd out the name. The breadcrumbs name the folder anyway.
static constexpr int FOOT_WIDE_WIDTH = 480;

static Label *_make_line(Control *in_parent) {
	Label *line = heap_new(Label);
	line->set_auto_translate_mode(Control::AUTO_TRANSLATE_MODE_DISABLED);
	line->set_clip_text(true);
	line->set_text_overrun_behavior(TextSystem::OVERRUN_TRIM_ELLIPSIS);
	line->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	line->set_v_size_flags(Control::SIZE_SHRINK_CENTER);
	in_parent->add_child(line);
	return line;
}

void FileSystemFoot::set_file(const String &in_path, const String &in_kind, const Ref<Texture2D> &in_icon) {
	file_path = in_path;
	const bool picked = !in_path.is_empty();
	file_box->set_visible(picked);
	copy_button->set_visible(picked);
	_fit();
	if (!picked) {
		return;
	}

	String info = in_kind;
	if (!in_path.ends_with("/") && FileAccess::exists(in_path)) {
		info += String::utf8(" · ") + String::humanize_size(FileAccess::get_size(in_path));
	}
	icon->set_texture(in_icon);
	const String shown = FileSystemBreadcrumbs::get_shown_path(in_path);
	// The project root has no name of its own.
	name->set_text(shown.is_empty() ? FileSystemBreadcrumbs::get_project_label() : in_path.trim_suffix("/").get_file());
	detail->set_text(info);
	path->set_text(shown);
	path->set_tooltip_text(path->get_text());
}

void FileSystemFoot::_fit() {
	const bool wide = get_size().x >= FOOT_WIDE_WIDTH * EDSCALE;
	const bool picked = !file_path.is_empty();
	path->set_visible(picked && wide);
	count->set_visible(!picked || wide);
	// The icon alone leaves room for what kind of file it is.
	copy_button->set_text(wide ? TTRC("Copy path") : "");
}

void FileSystemFoot::set_item_count(int in_count) {
	count->set_text(vformat(TTRN("%d item", "%d items", in_count), in_count));
}

// The copied path is the real one, so it still loads when pasted into a script.
void FileSystemFoot::_copy_path() {
	DisplaySystem::get_singleton()->clipboard_set(file_path);
}

void FileSystemFoot::_restyle() {
	const Color dim = get_theme_color(CACHED_NAME("font_placeholder_color"), EditorStringName(Editor));
	for (Label *line : { detail, path, count }) {
		line->add_theme_color_override(SCENE_NAME(font_color), dim);
	}
	const StringName badge = CACHED_NAME("FootBadge");
	const StringName tint = CACHED_NAME("icon_color");
	icon->set_self_modulate(has_theme_color(tint, badge) ? get_theme_color(tint, badge) : Color(1, 1, 1));
	name->add_theme_font_override(SCENE_NAME(font), get_theme_font(CACHED_NAME("bold"), EditorStringName(EditorFonts)));
	path->add_theme_font_override(SCENE_NAME(font), get_theme_font(CACHED_NAME("source"), EditorStringName(EditorFonts)));
	copy_button->set_button_icon(get_editor_theme_icon(CACHED_NAME("ActionCopy")));
}

void FileSystemFoot::_notification(int in_what) {
	if (in_what == NOTIFICATION_THEME_CHANGED) {
		_restyle();
	} else if (in_what == NOTIFICATION_RESIZED) {
		_fit();
	}
}

void FileSystemFoot::_build_file_box() {
	HBoxContainer *box = heap_new(HBoxContainer);
	box->set_h_size_flags(SIZE_EXPAND_FILL);
	add_child(box);
	file_box = box;

	PanelContainer *badge = heap_new(PanelContainer);
	badge->set_theme_type_variation("FootBadge");
	badge->set_v_size_flags(SIZE_SHRINK_CENTER);
	box->add_child(badge);
	icon = heap_new(TextureRect);
	icon->set_expand_mode(TextureRect::EXPAND_IGNORE_SIZE);
	icon->set_stretch_mode(TextureRect::STRETCH_KEEP_ASPECT_CENTERED);
	icon->set_custom_minimum_size(Size2(16, 16) * EDSCALE);
	badge->add_child(icon);

	VBoxContainer *lines = heap_new(VBoxContainer);
	lines->set_h_size_flags(SIZE_EXPAND_FILL);
	lines->add_theme_constant_override("separation", 0);
	box->add_child(lines);
	name = _make_line(lines);
	detail = _make_line(lines);
}

FileSystemFoot::FileSystemFoot() {
	_build_file_box();

	path = _make_line(this);
	path->set_horizontal_alignment(HORIZONTAL_ALIGNMENT_RIGHT);
	path->set_stretch_ratio(2);
	path->set_mouse_filter(MOUSE_FILTER_PASS);

	copy_button = heap_new(Button);
	copy_button->set_tooltip_text(TTRC("Copy path"));
	copy_button->set_accessibility_name(TTRC("Copy path"));
	copy_button->set_v_size_flags(SIZE_SHRINK_CENTER);
	copy_button->connect(SCENE_NAME(pressed), member_callable(this, &FileSystemFoot::_copy_path));
	add_child(copy_button);

	count = heap_new(Label);
	count->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	count->set_v_size_flags(SIZE_SHRINK_CENTER);
	count->set_h_size_flags(SIZE_SHRINK_END);
	add_child(count);

	set_file(String(), String());
}
