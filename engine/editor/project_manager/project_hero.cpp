/**************************************************************************/
/*  project_hero.cpp                                                      */

#include "project_hero.h"

#include "core/object/callable_mp.h"
#include "editor/themes/editor_scale.h"
#include "scene/ui/box_container.h"
#include "scene/ui/button.h"
#include "scene/ui/label.h"
#include "scene/ui/texture_rect.h"

void ProjectHero::_notification(int p_what) {
	if (p_what == NOTIFICATION_THEME_CHANGED) {
		menu_button->set_button_icon(get_editor_theme_icon(SNAME("GuiTabMenuHl")));
		open_button->set_button_icon(get_editor_theme_icon(SNAME("ArrowRight")));
	}
}

void ProjectHero::_open_pressed() {
	emit_signal(SNAME("open_pressed"));
}

void ProjectHero::_menu_pressed() {
	emit_signal(SNAME("menu_pressed"), Vector2(menu_button->get_screen_position()));
}

void ProjectHero::show_project(const String &p_title, const String &p_path, const String &p_edited) {
	title->set_text(p_title);
	path->set_text(p_path);
	edited->set_text(p_edited);
}

void ProjectHero::set_project_icon(const Ref<Texture2D> &p_icon) {
	icon->set_texture(p_icon);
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

	HBoxContainer *row = memnew(HBoxContainer);
	row->add_theme_constant_override("separation", 24 * EDSCALE);
	add_child(row);

	PanelContainer *thumbnail = memnew(PanelContainer);
	thumbnail->set_theme_type_variation("LauncherThumbnail");
	thumbnail->set_custom_minimum_size(Size2(320, 200) * EDSCALE);
	row->add_child(thumbnail);

	icon = memnew(TextureRect);
	icon->set_expand_mode(TextureRect::EXPAND_IGNORE_SIZE);
	icon->set_custom_minimum_size(Size2(96, 96) * EDSCALE);
	icon->set_stretch_mode(TextureRect::STRETCH_KEEP_ASPECT_CENTERED);
	icon->set_h_size_flags(SIZE_SHRINK_CENTER);
	icon->set_v_size_flags(SIZE_SHRINK_CENTER);
	thumbnail->add_child(icon);

	VBoxContainer *text = memnew(VBoxContainer);
	text->set_h_size_flags(SIZE_EXPAND_FILL);
	text->set_alignment(BoxContainer::ALIGNMENT_CENTER);
	text->add_theme_constant_override("separation", 8 * EDSCALE);
	row->add_child(text);

	HBoxContainer *head = memnew(HBoxContainer);
	text->add_child(head);

	Label *section = memnew(Label);
	section->set_text(TTRC("CONTINUE WHERE YOU LEFT OFF"));
	section->set_theme_type_variation("LauncherSection");
	section->set_h_size_flags(SIZE_EXPAND_FILL);
	head->add_child(section);

	menu_button = memnew(Button);
	menu_button->set_theme_type_variation("LauncherCardMenu");
	menu_button->set_tooltip_text(TTRC("Project actions"));
	menu_button->connect(SceneStringName(pressed), callable_mp(this, &ProjectHero::_menu_pressed));
	head->add_child(menu_button);

	title = memnew(Label);
	title->set_theme_type_variation("LauncherHeroTitle");
	title->set_clip_text(true);
	title->set_text_overrun_behavior(TextSystem::OVERRUN_TRIM_ELLIPSIS);
	text->add_child(title);

	path = memnew(Label);
	path->set_theme_type_variation("LauncherCardLine");
	path->set_clip_text(true);
	path->set_text_overrun_behavior(TextSystem::OVERRUN_TRIM_ELLIPSIS);
	text->add_child(path);

	edited = memnew(Label);
	edited->set_theme_type_variation("LauncherCardLine");
	text->add_child(edited);

	open_button = memnew(Button);
	open_button->set_text(TTRC("Open project"));
	open_button->set_theme_type_variation("LauncherOutlineButton");
	open_button->set_h_size_flags(SIZE_SHRINK_BEGIN);
	open_button->set_icon_alignment(HORIZONTAL_ALIGNMENT_RIGHT);
	open_button->connect(SceneStringName(pressed), callable_mp(this, &ProjectHero::_open_pressed));
	text->add_child(open_button);
}
