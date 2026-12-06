/**************************************************************************/
/*  launcher_start_page.cpp                                               */

#include "launcher_start_page.h"

#include "core/version.h"
#include "editor/themes/editor_scale.h"
#include "scene/ui/box_container.h"
#include "scene/ui/button.h"
#include "scene/ui/label.h"
#include "scene/ui/link_button.h"
#include "scene/ui/panel_container.h"

struct Card {
	const char *icon;
	const char *title;
	const char *line;
};

// A list of cases is data. The icon names are editor icons.
static const Card cards[] = {
	{ "Prefab", TTRC("Scene"), TTRC("A level, a menu or a part you reuse.") },
	{ "Script", TTRC("Script"), TTRC("Join steps with wires, no code needed.") },
	{ "Play", TTRC("Play"), TTRC("Run your game and watch it while it runs.") },
};

static Label *make_label(const String &in_text, const StringName &in_variation, bool in_wrap) {
	Label *label = heap_new(Label);
	label->set_text(in_text);
	label->set_theme_type_variation(in_variation);
	if (in_wrap) {
		label->set_autowrap_mode(TextSystem::AUTOWRAP_WORD_SMART);
	}
	return label;
}

void LauncherStartPage::_notification(int in_what) {
	if (in_what != NOTIFICATION_THEME_CHANGED) {
		return;
	}
	new_project_button->set_button_icon(get_editor_theme_icon(CACHED_NAME("Add")));
	open_folder_button->set_button_icon(get_editor_theme_icon(CACHED_NAME("Folder")));
	for (int i = 0; i < card_badges.size(); i++) {
		card_badges[i]->set_button_icon(get_editor_theme_icon(StringName(cards[i].icon)));
	}
}

LauncherStartPage::LauncherStartPage(const Callable &in_on_new_project, const Callable &in_on_open_folder) {
	set_v_size_flags(SIZE_EXPAND_FILL);

	VBoxContainer *column = heap_new(VBoxContainer);
	column->set_custom_minimum_size(Size2(660, 0) * EDSCALE);
	column->add_theme_constant_override("separation", 36 * EDSCALE);
	add_child(column);

	VBoxContainer *intro = heap_new(VBoxContainer);
	intro->add_theme_constant_override("separation", 10 * EDSCALE);
	column->add_child(intro);

	intro->add_child(make_label(TTRC("Let's make your first game."), "LauncherHeading", false));

	Label *lead = make_label(TTRC("A project holds your scenes, scripts and settings. Pick a start and give it a name. Orblit sets up the rest."), "LauncherLead", true);
	lead->set_custom_minimum_size(Size2(540, 0) * EDSCALE);
	lead->set_h_size_flags(SIZE_SHRINK_BEGIN);
	intro->add_child(lead);

	HBoxContainer *actions = heap_new(HBoxContainer);
	actions->add_theme_constant_override("separation", 12 * EDSCALE);
	column->add_child(actions);

	new_project_button = heap_new(Button);
	new_project_button->set_text(TTRC("New project"));
	new_project_button->set_theme_type_variation("LauncherAccentButton");
	new_project_button->connect(SCENE_NAME(pressed), in_on_new_project);
	actions->add_child(new_project_button);

	open_folder_button = heap_new(Button);
	open_folder_button->set_text(TTRC("Open a folder..."));
	open_folder_button->set_theme_type_variation("LauncherOutlineButton");
	open_folder_button->connect(SCENE_NAME(pressed), in_on_open_folder);
	actions->add_child(open_folder_button);

	VBoxContainer *words = heap_new(VBoxContainer);
	words->add_theme_constant_override("separation", 16 * EDSCALE);
	column->add_child(words);

	words->add_child(make_label(TTRC("THREE WORDS YOU WILL SEE"), "LauncherSection", false));

	HBoxContainer *row = heap_new(HBoxContainer);
	row->add_theme_constant_override("separation", 12 * EDSCALE);
	words->add_child(row);
	for (const Card &card : cards) {
		PanelContainer *panel = heap_new(PanelContainer);
		panel->set_theme_type_variation("LauncherCard");
		panel->set_h_size_flags(SIZE_EXPAND_FILL);
		row->add_child(panel);

		VBoxContainer *body = heap_new(VBoxContainer);
		body->add_theme_constant_override("separation", 8 * EDSCALE);
		panel->add_child(body);

		Button *badge = heap_new(Button);
		badge->set_theme_type_variation("LauncherBadge");
		badge->set_focus_mode(FOCUS_NONE);
		badge->set_mouse_filter(MOUSE_FILTER_IGNORE);
		badge->set_h_size_flags(SIZE_SHRINK_BEGIN);
		body->add_child(badge);
		card_badges.push_back(badge);

		body->add_child(make_label(card.title, "LauncherCardTitle", false));
		body->add_child(make_label(card.line, "LauncherCardLine", true));
	}

	LinkButton *guide = heap_new(LinkButton);
	guide->set_text(TTRC("Read the guide on orblitengine.com"));
	guide->set_theme_type_variation("LauncherGuideLink");
	guide->set_uri(ORBLIT_VERSION_DOCS_URL "/");
	column->add_child(guide);
}
