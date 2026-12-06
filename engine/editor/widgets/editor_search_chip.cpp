/**************************************************************************/
/*  editor_search_chip.cpp                                                */

#include "editor_search_chip.h"

#include "core/object/callable_mp.h"
#include "core/os/keyboard.h"
#include "core/os/os.h"
#include "editor/themes/editor_scale.h"
#include "scene/ui/label.h"
#include "scene/ui/margin_container.h"

// Wide enough for the icon, the word and a short key.
static constexpr int CHIP_WIDTH = 140;
static constexpr int CHIP_HEIGHT = 36;
// Matches the padding the header buttons draw inside their edge.
static constexpr int KEY_PAD = 14;
// Least space between the word and the key.
static constexpr int KEY_GAP = 8;

// A Mac prints its modifiers as the glyphs on its keys, which also keeps the key short.
static String _get_compact_text(const String &p_text) {
	if (!OS::prefer_meta_over_ctrl()) {
		return p_text;
	}
	static const struct {
		Key key;
		const char32_t *glyph;
	} GLYPHS[] = { { Key::CTRL, U"⌃" }, { Key::ALT, U"⌥" }, { Key::SHIFT, U"⇧" }, { Key::META, U"⌘" } };
	String text = p_text;
	for (const auto &entry : GLYPHS) {
		text = text.replace(String(find_keycode_name(entry.key)) + "+", entry.glyph);
	}
	return text;
}

// The chip grows past its usual width when a long key would run into the word.
void EditorSearchChip::_fit() {
	// Sizes read the theme, which a chip outside the stage has not got. Entering the stage fits it.
	if (!is_inside_stage()) {
		return;
	}
	const int needed = get_minimum_size().x + EDSCALE_RND(KEY_GAP) + key->get_minimum_size().x;
	set_custom_minimum_size(Size2(MAX(needed, EDSCALE_RND(CHIP_WIDTH)), EDSCALE_RND(CHIP_HEIGHT)));
}

void EditorSearchChip::_update_key() {
	key->set_text(_get_compact_text(shortcut->get_as_text()));
	_fit();
}

String EditorSearchChip::get_key_text() const {
	return key->get_text();
}

void EditorSearchChip::_notification(int p_what) {
	if (p_what == NOTIFICATION_THEME_CHANGED) {
		set_button_icon(get_editor_theme_icon(SNAME("Search")));
		_fit();
	}
}

EditorSearchChip::EditorSearchChip(const Ref<Shortcut> &p_shortcut) :
		shortcut(p_shortcut) {
	set_theme_type_variation("HeaderSearchButton");
	set_text(TTRC("Search"));
	set_text_alignment(HORIZONTAL_ALIGNMENT_LEFT);
	set_shortcut(shortcut);
	set_shortcut_in_tooltip(true);
	set_focus_mode(FOCUS_ACCESSIBILITY);

	// A button draws no children of its own, so the key fills it by anchors.
	MarginContainer *margin = memnew(MarginContainer);
	margin->set_mouse_filter(MOUSE_FILTER_IGNORE);
	margin->add_theme_constant_override("margin_right", EDSCALE_RND(KEY_PAD));
	add_child(margin);
	margin->set_anchors_and_offsets_preset(PRESET_FULL_RECT);

	key = memnew(Label);
	key->set_theme_type_variation("SwitcherKey");
	key->set_horizontal_alignment(HORIZONTAL_ALIGNMENT_RIGHT);
	key->set_vertical_alignment(VERTICAL_ALIGNMENT_CENTER);
	key->set_mouse_filter(MOUSE_FILTER_IGNORE);
	margin->add_child(key);
	// The key learns its font after the chip does, so its size is read again when it settles.
	key->connect(SceneStringName(minimum_size_changed), callable_mp(this, &EditorSearchChip::_fit));
	_update_key();
	shortcut->connect(CoreStringName(changed), callable_mp(this, &EditorSearchChip::_update_key));
}
