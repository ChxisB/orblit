/**************************************************************************/
/*  test_default_theme.cpp                                                */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_default_theme)

#include "scene/resources/font.h"
#include "scene/resources/style_box_flat.h"
#include "scene/resources/theme.h"
#include "scene/theme/default_theme.h"
#include "scene/theme/theme_db.h"

namespace TestDefaultTheme {

DefaultThemeFonts make_fonts() {
	DefaultThemeFonts fonts;
	fonts.regular.instantiate();
	fonts.bold.instantiate();
	fonts.bold_italics.instantiate();
	fonts.italics.instantiate();
	return fonts;
}

// Everything install_default_theme() changes in the ThemeDB singleton.
struct ThemeDBSnapshot {
	Ref<Theme> default_theme;
	float fallback_base_scale;
	Ref<Font> fallback_font;
	int fallback_font_size;
	Ref<Texture2D> fallback_icon;
	Ref<StyleBox> fallback_stylebox;

	static ThemeDBSnapshot take() {
		ThemeDB *theme_db = ThemeDB::get_singleton();
		ThemeDBSnapshot snapshot;
		snapshot.default_theme = theme_db->get_default_theme();
		snapshot.fallback_base_scale = theme_db->get_fallback_base_scale();
		snapshot.fallback_font = theme_db->get_fallback_font();
		snapshot.fallback_font_size = theme_db->get_fallback_font_size();
		snapshot.fallback_icon = theme_db->get_fallback_icon();
		snapshot.fallback_stylebox = theme_db->get_fallback_stylebox();
		return snapshot;
	}

	void restore() const {
		ThemeDB *theme_db = ThemeDB::get_singleton();
		theme_db->set_default_theme(default_theme);
		theme_db->set_fallback_base_scale(fallback_base_scale);
		theme_db->set_fallback_font(fallback_font);
		theme_db->set_fallback_font_size(fallback_font_size);
		theme_db->set_fallback_icon(fallback_icon);
		theme_db->set_fallback_stylebox(fallback_stylebox);
	}
};

struct ScaledConstant {
	const char *type;
	const char *name;
	float scale;
	int expected;
};

TEST_CASE("[DefaultTheme] Constants follow the scale") {
	// Rounded sizes, cut sizes and sizes that are never scaled.
	const ScaledConstant cases[] = {
		{ "Button", "h_separation", 1.0, 4 },
		{ "Button", "h_separation", 2.0, 8 },
		{ "Button", "h_separation", 0.75, 3 },
		{ "Tree", "item_margin", 1.5, 24 },
		{ "Window", "title_height", 1.0, 36 },
		{ "Window", "title_height", 1.5, 54 },
		{ "Window", "title_height", 0.75, 27 },
		{ "Window", "close_v_offset", 1.25, 30 },
		{ "Button", "outline_size", 3.0, 0 },
		{ "LineEdit", "caret_width", 3.0, 1 },
		{ "ColorPicker", "sv_width", 2.0, 512 },
	};
	for (const ScaledConstant &c : cases) {
		const DefaultThemeContents built = build_default_theme(make_fonts(), c.scale);
		const int actual = built.theme->get_constant(c.name, c.type);
		CHECK_MESSAGE(actual == c.expected, vformat("%s/%s at scale %f is %d, expected %d.", c.type, c.name, c.scale, actual, c.expected));
	}
}

TEST_CASE("[DefaultTheme] Theme defaults come from the fonts and the scale") {
	const DefaultThemeFonts fonts = make_fonts();
	const DefaultThemeContents built = build_default_theme(fonts, 1.5);

	CHECK(built.theme->get_default_font() == fonts.regular);
	CHECK(built.theme->get_default_font_size() == 24);
	CHECK(built.theme->get_default_base_scale() == 1.5f);
	CHECK(built.theme->get_font("bold_font", "RichTextLabel") == fonts.bold);
	CHECK(built.theme->get_font("italics_font", "RichTextLabel") == fonts.italics);
	CHECK(built.theme->get_font("bold_italics_font", "RichTextLabel") == fonts.bold_italics);
	// Controls that leave their font unset resolve to the theme default.
	CHECK(built.theme->get_font("font", "Button") == fonts.regular);
	CHECK(built.theme->get_font_size("font_size", "Button") == 24);
	CHECK(built.theme->get_font_size("font_size", "HeaderLarge") == 28);
}

TEST_CASE("[DefaultTheme] Fallbacks are an error icon and a red outline") {
	const DefaultThemeContents built = build_default_theme(make_fonts(), 2.0);

	CHECK(built.fallback_icon.is_valid());
	Ref<StyleBoxFlat> style = built.fallback_style;
	REQUIRE(style.is_valid());
	CHECK_FALSE(style->is_draw_center_enabled());
	CHECK(style->get_border_width(SIDE_LEFT) == 4);
	CHECK(style->get_corner_radius(CORNER_TOP_LEFT) == 0);
	CHECK(style->get_bg_color() == Color(1, 0.365, 0.365));
}

TEST_CASE("[DefaultTheme] Controls share the boxes that are meant to be shared") {
	const DefaultThemeContents built = build_default_theme(make_fonts(), 1.0);
	const Ref<Theme> &theme = built.theme;

	SUBCASE("Button boxes are used by every button type") {
		CHECK(theme->get_stylebox("normal", "Button") == theme->get_stylebox("normal", "MenuBar"));
		CHECK(theme->get_stylebox("hover", "Button") == theme->get_stylebox("hover", "MenuButton"));
		CHECK(theme->get_stylebox("pressed", "Button") == theme->get_stylebox("button_pressed", "Tree"));
	}

	SUBCASE("The focus outline is one box") {
		const Ref<StyleBox> focus = theme->get_stylebox("focus", "Button");
		CHECK(focus == theme->get_stylebox("focus", "LinkButton"));
		CHECK(focus == theme->get_stylebox("cursor", "Tree"));
		CHECK(focus == theme->get_stylebox("focus", "ItemList"));
	}

	SUBCASE("Toggle controls draw no box and share their padding") {
		CHECK(theme->get_stylebox("normal", "CheckBox") == theme->get_stylebox("hover_pressed", "CheckBox"));
		CHECK(theme->get_stylebox("normal", "CheckBox") != theme->get_stylebox("normal", "CheckButton"));
	}

	SUBCASE("Selected and focused rows are separate boxes") {
		CHECK(theme->get_stylebox("selected", "Tree") != theme->get_stylebox("selected_focus", "Tree"));
		CHECK(theme->get_stylebox("normal", "OptionButton") != theme->get_stylebox("normal_mirrored", "OptionButton"));
	}

	SUBCASE("Both separators come from one line style") {
		CHECK(theme->get_stylebox("separator", "HSeparator") == theme->get_stylebox("separator", "PopupMenu"));
		CHECK(theme->get_stylebox("separator", "HSeparator") != theme->get_stylebox("separator", "VSeparator"));
	}

	SUBCASE("Both scroll bars share their grabbers") {
		CHECK(theme->get_stylebox("grabber", "HScrollBar") == theme->get_stylebox("grabber", "VScrollBar"));
		CHECK(theme->get_stylebox("scroll", "HScrollBar") != theme->get_stylebox("scroll", "VScrollBar"));
	}
}

TEST_CASE("[DefaultTheme] Type variations name their base type") {
	const DefaultThemeContents built = build_default_theme(make_fonts(), 1.0);

	CHECK(built.theme->get_type_variation_base("FlatButton") == "Button");
	CHECK(built.theme->get_type_variation_base("FlatMenuButton") == "MenuButton");
	CHECK(built.theme->get_type_variation_base("HeaderMedium") == "Label");
	CHECK(built.theme->get_type_variation_base("TooltipPanel") == "PopupPanel");
	CHECK(built.theme->get_type_variation_base("GraphNodeTitleLabel") == "Label");
}

TEST_CASE("[DefaultTheme] Flat buttons keep the size of a normal button") {
	const DefaultThemeContents built = build_default_theme(make_fonts(), 2.0);
	const Ref<StyleBoxFlat> normal = built.theme->get_stylebox("normal", "Button");
	const Ref<StyleBox> flat = built.theme->get_stylebox("normal", "FlatButton");

	for (int side = 0; side < 4; side++) {
		CHECK(flat->get_margin(static_cast<Side>(side)) == normal->get_margin(static_cast<Side>(side)) + normal->get_border_width(static_cast<Side>(side)));
	}
}

TEST_CASE("[DefaultTheme] Installing sets the theme and the fallbacks") {
	const ThemeDBSnapshot before = ThemeDBSnapshot::take();

	Ref<FontFile> font;
	font.instantiate();
	DefaultThemeOptions options;
	options.scale = 2.0;
	options.font = font;
	install_default_theme(options);

	ThemeDB *theme_db = ThemeDB::get_singleton();
	const Ref<Theme> theme = theme_db->get_default_theme();
	CHECK(theme_db->get_fallback_base_scale() == 2.0f);
	CHECK(theme_db->get_fallback_font() == font);
	CHECK(theme_db->get_fallback_font_size() == 32);
	CHECK(theme_db->get_fallback_icon().is_valid());
	CHECK(theme_db->get_fallback_stylebox().is_valid());
	CHECK(theme->get_default_font() == font);

	SUBCASE("Bold text is the regular font made heavier") {
		Ref<FontVariation> bold = theme->get_font("bold_font", "RichTextLabel");
		REQUIRE(bold.is_valid());
		CHECK(bold->get_base_font() == font);
		CHECK(Math::is_equal_approx(bold->get_variation_embolden(), 1.2f));
		CHECK(bold->get_variation_transform() == Transform2D());
	}

	SUBCASE("Italic text is the regular font slanted") {
		const Transform2D slant(1.0, 0.2, 0.0, 1.0, 0.0, 0.0);
		Ref<FontVariation> italics = theme->get_font("italics_font", "RichTextLabel");
		REQUIRE(italics.is_valid());
		CHECK(italics->get_base_font() == font);
		CHECK(Math::is_equal_approx(italics->get_variation_embolden(), 0.0f));
		CHECK_MESSAGE(italics->get_variation_transform() == slant, "Italics slant the font.");
	}

	SUBCASE("Bold italic text is both") {
		const Transform2D slant(1.0, 0.2, 0.0, 1.0, 0.0, 0.0);
		Ref<FontVariation> bold_italics = theme->get_font("bold_italics_font", "RichTextLabel");
		REQUIRE(bold_italics.is_valid());
		CHECK(Math::is_equal_approx(bold_italics->get_variation_embolden(), 1.2f));
		CHECK_MESSAGE(bold_italics->get_variation_transform() == slant, "Bold italics slant the font.");
	}

	before.restore();
}

TEST_CASE("[DefaultTheme] Installing keeps the scale between 0.5 and 8") {
	const ThemeDBSnapshot before = ThemeDBSnapshot::take();
	Ref<FontFile> font;
	font.instantiate();

	DefaultThemeOptions options;
	options.font = font;

	options.scale = 100.0;
	install_default_theme(options);
	CHECK(ThemeDB::get_singleton()->get_fallback_base_scale() == 8.0f);
	CHECK(ThemeDB::get_singleton()->get_default_theme()->get_default_base_scale() == 8.0f);

	options.scale = 0.01;
	install_default_theme(options);
	CHECK(ThemeDB::get_singleton()->get_fallback_base_scale() == 0.5f);
	CHECK(ThemeDB::get_singleton()->get_fallback_font_size() == 8);

	before.restore();
}

} // namespace TestDefaultTheme
