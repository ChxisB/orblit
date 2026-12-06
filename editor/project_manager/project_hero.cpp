/**************************************************************************/
/*  project_hero.cpp                                                      */

#include "project_hero.h"

#include "core/object/callable_mp.h"
#include "editor/themes/editor_scale.h"
#include "scene/ui/box_container.h"
#include "scene/ui/button.h"
#include "scene/ui/label.h"
#include "scene/ui/texture_rect.h"

void ProjectHero::_notification(int in_what) {
	if (in_what == NOTIFICATION_THEME_CHANGED) {
		menu_button->set_button_icon(get_editor_theme_icon(CACHED_NAME("GuiTabMenuHl")));
		open_button->set_button_icon(get_editor_theme_icon(CACHED_NAME("ArrowRight")));
	}
}

void ProjectHero::_open_pressed() {
	emit_signal(CACHED_NAME("open_pressed"));
}

void ProjectHero::_menu_pressed() {
	emit_signal(CACHED_NAME("menu_pressed"), Vector2(menu_button->get_screen_position()));
}

void ProjectHero::show_project(const String &in_title, const String &in_path, const String &in_edited) {
	title->set_text(in_title);
	path->set_text(in_path);
	edited->set_text(in_edited);
}

void ProjectHero::set_project_icon(const Ref<Texture2D> &in_icon) {
	icon->set_texture(in_icon);
}

void ProjectHero::grab_open_focus() {
	open_button->grab_focus(true);
}

void ProjectHero::register_members() {
	ADD_SIGNAL(MethodInfo("open_pressed"));
	ADD_SIGNAL(MethodInfo("menu_pressed", PropertyInfo(Variant::VECTOR2, "screen_position")));
}

ProjectHero::ProjectHero() {
	set_theme_type_variation("LauncherCard");
	set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);

	HBoxContainer *row = heap_new(HBoxContainer);
	row->add_theme_constant_override("separation", 24 * EDSCALE);
	add_child(row);

	PanelContainer *thumbnail = heap_new(PanelContainer);
	thumbnail->set_theme_type_variation("LauncherThumbnail");
	thumbnail->set_custom_minimum_size(Size2(320, 200) * EDSCALE);
	row->add_child(thumbnail);

	icon = heap_new(TextureRect);
	icon->set_expand_mode(TextureRect::EXPAND_IGNORE_SIZE);
	icon->set_custom_minimum_size(Size2(96, 96) * EDSCALE);
	icon->set_stretch_mode(TextureRect::STRETCH_KEEP_ASPECT_CENTERED);
	icon->set_h_size_flags(SIZE_SHRINK_CENTER);
	icon->set_v_size_flags(SIZE_SHRINK_CENTER);
	thumbnail->add_child(icon);

	VBoxContainer *text = heap_new(VBoxContainer);
	text->set_h_size_flags(SIZE_EXPAND_FILL);
	text->set_alignment(BoxContainer::ALIGNMENT_CENTER);
	text->add_theme_constant_override("separation", 8 * EDSCALE);
	row->add_child(text);

	HBoxContainer *head = heap_new(HBoxContainer);
	text->add_child(head);

	Label *section = heap_new(Label);
	section->set_text(TTRC("CONTINUE WHERE YOU LEFT OFF"));
	section->set_theme_type_variation("LauncherSection");
	section->set_h_size_flags(SIZE_EXPAND_FILL);
	head->add_child(section);

	menu_button = heap_new(Button);
	menu_button->set_theme_type_variation("LauncherCardMenu");
	menu_button->set_tooltip_text(TTRC("Project actions"));
	menu_button->connect(SCENE_NAME(pressed), member_callable(this, &ProjectHero::_menu_pressed));
	head->add_child(menu_button);

	title = heap_new(Label);
	title->set_theme_type_variation("LauncherHeroTitle");
	title->set_clip_text(true);
	title->set_text_overrun_behavior(TextSystem::OVERRUN_TRIM_ELLIPSIS);
	text->add_child(title);

	path = heap_new(Label);
	path->set_theme_type_variation("LauncherCardLine");
	path->set_clip_text(true);
	path->set_text_overrun_behavior(TextSystem::OVERRUN_TRIM_ELLIPSIS);
	text->add_child(path);

	edited = heap_new(Label);
	edited->set_theme_type_variation("LauncherCardLine");
	text->add_child(edited);

	open_button = heap_new(Button);
	open_button->set_text(TTRC("Open project"));
	open_button->set_theme_type_variation("LauncherOutlineButton");
	open_button->set_h_size_flags(SIZE_SHRINK_BEGIN);
	open_button->set_icon_alignment(HORIZONTAL_ALIGNMENT_RIGHT);
	open_button->connect(SCENE_NAME(pressed), member_callable(this, &ProjectHero::_open_pressed));
	text->add_child(open_button);
}
