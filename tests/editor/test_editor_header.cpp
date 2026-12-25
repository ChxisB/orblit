/**************************************************************************/
/*  test_editor_header.cpp                                                */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_editor_header)

#ifdef TOOLS_ENABLED

#include "editor/editor_string_names.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_metrics.h"
#include "editor/themes/editor_palette.h"
#include "editor/themes/editor_scale.h"
#include "editor/themes/editor_theme_manager.h"
#include "editor/widgets/editor_panel_menu.h"
#include "editor/widgets/editor_search_chip.h"
#include "editor/widgets/editor_switcher.h"
#include "editor/widgets/editor_title_bar.h"
#include "scene/resources/style_box_flat.h"
#include "scene/scene_string_names.h"
#include "scene/stage/stage.h"
#include "scene/stage/window.h"
#include "scene/ui/popup_menu.h"
#include "scene/ui/tab_container.h"

namespace TestEditorHeader {

static const char *const palette_names[] = { "Ember", "Graphite", "Orchid", "Tide" };

static Ref<StyleBoxFlat> menu_box(const Ref<EditorTheme> &in_theme, const StringName &in_state_arg) {
	return in_theme->get_stylebox(in_state_arg, "MainMenuBar");
}

TEST_CASE("[Editor][EditorHeader] A menu is a rounded box, lit by the palette") {
	EditorThemeManager::initialize();
	const Variant old_preset = GET_EDITOR_SETTING("interface/theme/color_preset");

	for (const char *name : palette_names) {
		const EditorPalette *palette = EditorPalette::find(name);
		REQUIRE(palette != nullptr);
		EditorSettings::get_singleton()->set_manually("interface/theme/color_preset", name);
		const Ref<EditorTheme> theme = EditorThemeManager::generate_theme();

		const Ref<StyleBoxFlat> normal = menu_box(theme, "normal");
		const Ref<StyleBoxFlat> hover = menu_box(theme, "hover");
		const Ref<StyleBoxFlat> open = menu_box(theme, "pressed");
		REQUIRE(normal.is_valid());
		REQUIRE(hover.is_valid());
		REQUIRE(open.is_valid());

		CHECK_MESSAGE(normal->get_bg_color().a == 0, name);
		CHECK_MESSAGE(hover->get_bg_color() == palette->raised, name);
		CHECK_MESSAGE(open->get_bg_color() == palette->accent_tint_fill, name);
		CHECK_MESSAGE(menu_box(theme, "hover_pressed")->get_bg_color() == palette->accent_tint_fill, name);

		// The corners match the header's buttons, so the bar has one shape.
		CHECK_MESSAGE(normal->get_corner_radius(CORNER_TOP_LEFT) == EDSCALE_RND(EditorMetrics::HEADER_RADIUS), name);
		CHECK_MESSAGE(open->get_corner_radius(CORNER_BOTTOM_RIGHT) == EDSCALE_RND(EditorMetrics::HEADER_RADIUS), name);

		CHECK_MESSAGE(normal->get_content_margin(SIDE_LEFT) == EDSCALE_RND(8), name);
		CHECK_MESSAGE(normal->get_content_margin(SIDE_RIGHT) == EDSCALE_RND(8), name);

		const Ref<Font> font = theme->get_font(SCENE_NAME(font), "MainMenuBar");
		const int font_size = theme->get_font_size(SCENE_NAME(font_size), "MainMenuBar");
		const real_t height = font->get_height(font_size) + normal->get_minimum_size().y;
		CHECK_MESSAGE(Math::abs(height - EDSCALE_RND(34)) <= 1, name);

		CHECK_MESSAGE(theme->get_constant("h_separation", "MainMenuBar") == EDSCALE_RND(4), name);
	}

	EditorSettings::get_singleton()->set_manually("interface/theme/color_preset", old_preset);
	EditorThemeManager::finalize();
}

TEST_CASE("[Editor][EditorHeader] The header is one row of the panel colour over a rounded content sheet") {
	EditorThemeManager::initialize();
	const Variant old_preset = GET_EDITOR_SETTING("interface/theme/color_preset");

	for (const char *name : palette_names) {
		const EditorPalette *palette = EditorPalette::find(name);
		REQUIRE(palette != nullptr);
		EditorSettings::get_singleton()->set_manually("interface/theme/color_preset", name);
		const Ref<EditorTheme> theme = EditorThemeManager::generate_theme();

		const Ref<StyleBoxFlat> chrome = theme->get_stylebox(SCENE_NAME(panel), "HeaderChrome");
		REQUIRE(chrome.is_valid());
		CHECK_MESSAGE(chrome->get_bg_color() == palette->panel, name);
		CHECK_MESSAGE(chrome->get_border_width(SIDE_BOTTOM) == 0, name);
		CHECK_MESSAGE(chrome->get_corner_radius(CORNER_TOP_LEFT) == 0, name);

		// The sheet under it is the window colour. Its top corners are round and its top edge is lit.
		const Ref<StyleBoxFlat> sheet = theme->get_stylebox(SCENE_NAME(panel), "ContentSheet");
		REQUIRE_MESSAGE(sheet.is_valid(), name);
		CHECK_MESSAGE(sheet->get_bg_color() == palette->window, name);
		CHECK_MESSAGE(sheet->get_border_color() == palette->control_edge_lit, name);
		CHECK_MESSAGE(sheet->get_border_width(SIDE_TOP) == 1, name);
		CHECK_MESSAGE(sheet->get_border_width(SIDE_BOTTOM) == 0, name);
		// The first island sits one margin inside the sheet, so its curve is concentric when the radii differ by that margin.
		const int margin = theme->get_constant("window_border_margin", EditorStringName(Editor));
		const int island_radius = theme->get_constant("island_radius", EditorStringName(Editor));
		CHECK_MESSAGE(sheet->get_corner_radius(CORNER_TOP_LEFT) == island_radius + margin, name);
		CHECK_MESSAGE(sheet->get_corner_radius(CORNER_TOP_RIGHT) == island_radius + margin, name);
		CHECK_MESSAGE(sheet->get_corner_radius(CORNER_BOTTOM_LEFT) == 0, name);
		// The first island must clear the curve, so the sheet keeps the window border margin.
		CHECK_MESSAGE(sheet->get_content_margin(SIDE_LEFT) == theme->get_constant("window_border_margin", EditorStringName(Editor)), name);

		// There is no second bar and no crumb.
		CHECK_MESSAGE(!theme->has_stylebox(SCENE_NAME(panel), "HeaderSheet"), name);
		CHECK_MESSAGE(!theme->has_stylebox("normal", "CrumbProject"), name);

		// The switcher is a button on the header. Search is a field.
		const Ref<StyleBoxFlat> switcher = theme->get_stylebox("normal", "HeaderSwitcher");
		CHECK_MESSAGE(switcher->get_bg_color() == palette->panel, name);
		CHECK_MESSAGE(switcher->get_border_color() == palette->control_edge_lit, name);
		const Ref<StyleBoxFlat> search = theme->get_stylebox("normal", "HeaderSearchButton");
		CHECK_MESSAGE(search->get_bg_color() == palette->field, name);
		CHECK_MESSAGE(search->get_border_color() == palette->control_edge_lit, name);
		for (const Ref<StyleBoxFlat> &box : { switcher, search }) {
			CHECK_MESSAGE(box->get_corner_radius(CORNER_TOP_LEFT) == EDSCALE_RND(EditorMetrics::HEADER_RADIUS), name);
		}
	}

	EditorSettings::get_singleton()->set_manually("interface/theme/color_preset", old_preset);
	EditorThemeManager::finalize();
}

TEST_CASE("[Stage][Editor][EditorHeader] The switcher and Search are 36 px high inside the 52 px row") {
	TabContainer *tabs = heap_new(TabContainer);
	EditorSwitcher *switcher = heap_new(EditorSwitcher(tabs));
	const Ref<Shortcut> shortcut = ED_SHORTCUT("test/header_search", "Header Search", KeyModifierMask::CMD_OR_CTRL | Key::K);
	EditorSearchChip *chip = heap_new(EditorSearchChip(shortcut));
	for (Control *control : { static_cast<Control *>(tabs), static_cast<Control *>(switcher), static_cast<Control *>(chip) }) {
		Stage::get_singleton()->get_root()->add_child(control);
	}
	MessageQueue::get_singleton()->flush();

	const int control_height = EDSCALE_RND(36);
	CHECK(Math::round(switcher->get_combined_minimum_size().y) == control_height);
	CHECK(chip->get_combined_minimum_size().y == control_height);
	CHECK(control_height < EditorTitleBar::get_row_height(true, 0));

	for (Control *control : { static_cast<Control *>(chip), static_cast<Control *>(switcher), static_cast<Control *>(tabs) }) {
		heap_delete(control);
	}
}

TEST_CASE("[Editor][EditorHeader] The panel buttons have no fill until they are hovered") {
	EditorThemeManager::initialize();
	const Variant old_preset = GET_EDITOR_SETTING("interface/theme/color_preset");

	for (const char *name : palette_names) {
		const EditorPalette *palette = EditorPalette::find(name);
		REQUIRE(palette != nullptr);
		EditorSettings::get_singleton()->set_manually("interface/theme/color_preset", name);
		const Ref<EditorTheme> theme = EditorThemeManager::generate_theme();

		const Ref<StyleBoxFlat> normal = theme->get_stylebox("normal", "HeaderPanelButton");
		const Ref<StyleBoxFlat> hover = theme->get_stylebox("hover", "HeaderPanelButton");
		REQUIRE(normal.is_valid());
		REQUIRE(hover.is_valid());

		CHECK_MESSAGE(normal->get_bg_color().a == 0, name);
		CHECK_MESSAGE(normal->get_border_width(SIDE_TOP) == 0, name);
		CHECK_MESSAGE(hover->get_bg_color() == palette->raised, name);
		CHECK_MESSAGE(normal->get_corner_radius(CORNER_TOP_LEFT) == EDSCALE_RND(EditorMetrics::HEADER_RADIUS), name);
		CHECK_MESSAGE(theme->get_color("icon_normal_color", "HeaderPanelButton") == palette->text_soft, name);
		CHECK_MESSAGE(theme->get_color("icon_hover_color", "HeaderPanelButton") == palette->text, name);
		CHECK_MESSAGE(theme->has_icon("Assistant", EditorStringName(EditorIcons)), name);
		CHECK_MESSAGE(theme->has_icon("ListSelect", EditorStringName(EditorIcons)), name);
	}

	EditorSettings::get_singleton()->set_manually("interface/theme/color_preset", old_preset);
	EditorThemeManager::finalize();
}

TEST_CASE("[Editor][EditorHeader] Play is one button in two halves that tint together") {
	EditorThemeManager::initialize();
	const Variant old_preset = GET_EDITOR_SETTING("interface/theme/color_preset");

	for (const char *name : palette_names) {
		const EditorPalette *palette = EditorPalette::find(name);
		REQUIRE(palette != nullptr);
		EditorSettings::get_singleton()->set_manually("interface/theme/color_preset", name);
		const Ref<EditorTheme> theme = EditorThemeManager::generate_theme();

		const Ref<StyleBoxFlat> button = theme->get_stylebox("normal", "RunBarPlayButton");
		const Ref<StyleBoxFlat> menu = theme->get_stylebox("normal", "RunBarPlayMenu");
		const Ref<StyleBoxFlat> playing = theme->get_stylebox("normal", "RunBarPlayMenuActive");
		REQUIRE(button.is_valid());
		REQUIRE(menu.is_valid());
		REQUIRE(playing.is_valid());

		const int radius = EDSCALE_RND(EditorMetrics::HEADER_RADIUS);
		CHECK_MESSAGE(button->get_corner_radius(CORNER_TOP_LEFT) == radius, name);
		CHECK_MESSAGE(button->get_corner_radius(CORNER_TOP_RIGHT) == 0, name);
		CHECK_MESSAGE(menu->get_corner_radius(CORNER_TOP_LEFT) == 0, name);
		CHECK_MESSAGE(menu->get_corner_radius(CORNER_BOTTOM_RIGHT) == radius, name);
		CHECK_MESSAGE(button->get_bg_color() == palette->accent, name);
		CHECK_MESSAGE(menu->get_bg_color() == palette->accent, name);
		// While a game runs, the menu half takes the tint of the button half.
		CHECK_MESSAGE(playing->get_bg_color() == palette->accent_tint_fill, name);
		CHECK_MESSAGE(theme->get_stylebox("pressed", "RunBarPlayButton")->get_class() == "StyleBoxFlat", name);
	}

	EditorSettings::get_singleton()->set_manually("interface/theme/color_preset", old_preset);
	EditorThemeManager::finalize();
}

TEST_CASE("[Editor][EditorHeader] The menu row is 52 px with pills and 36 px without") {
	CHECK(EditorTitleBar::get_row_height(true, 0) == EDSCALE_RND(52));
	CHECK(EditorTitleBar::get_row_height(false, 0) == EDSCALE_RND(36));

	// The window buttons may need more room than the row would give.
	CHECK(EditorTitleBar::get_row_height(false, 60) == 60);
	CHECK(EditorTitleBar::get_row_height(true, 60) == 60);
}

static void press_key(Key in_key) {
	Ref<InputEventKey> event = InputEventKey::create_reference(in_key);
	event->set_pressed(true);
	Stage::get_singleton()->get_root()->push_input(event);
	MessageQueue::get_singleton()->flush();
}

TEST_CASE("[Stage][Editor][EditorHeader] The three dots keep one side panel open") {
	Control *todo = heap_new(Control);
	Control *chat = heap_new(Control);
	EditorPanelMenu *menu = heap_new(EditorPanelMenu);
	menu->add_panel("Todo", todo, ED_SHORTCUT("test/header_todo", "Todo", Key::F9));
	menu->add_panel("Chat", chat, ED_SHORTCUT("test/header_chat", "Chat", Key::F10));
	for (Control *control : { todo, chat, static_cast<Control *>(menu) }) {
		Stage::get_singleton()->get_root()->add_child(control);
	}
	todo->hide();
	chat->hide();
	MessageQueue::get_singleton()->flush();

	SUBCASE("a key opens its panel and shuts the other") {
		press_key(Key::F9);
		CHECK(todo->is_visible());
		CHECK_FALSE(chat->is_visible());
		press_key(Key::F10);
		CHECK_FALSE(todo->is_visible());
		CHECK(chat->is_visible());
		press_key(Key::F10);
		CHECK_FALSE(chat->is_visible());
	}

	SUBCASE("the menu ticks the panel that is open") {
		chat->show();
		menu->get_popup()->emit_signal("about_to_popup");
		CHECK_FALSE(menu->get_popup()->is_item_checked(0));
		CHECK(menu->get_popup()->is_item_checked(1));
	}

	for (Control *control : { static_cast<Control *>(menu), chat, todo }) {
		heap_delete(control);
	}
}

} // namespace TestEditorHeader

#endif // TOOLS_ENABLED
