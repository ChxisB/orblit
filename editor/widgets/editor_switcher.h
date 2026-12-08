/**************************************************************************/
/*  editor_switcher.h                                                     */

#pragma once

#include "core/containers/hash_map.h"
#include "core/containers/vector.h"
#include "core/variant/callable.h"
#include "scene/resources/texture.h"
#include "scene/ui/button.h"

class ConfigFile;
class HBoxContainer;
class Label;
class PopupPanel;
class TabContainer;
class TextureRect;
class VBoxContainer;

// What the Logic row needs from the script editor, which owns the open scripts.
// The script editor implements it and the switcher only asks.
class LogicModes {
public:
	enum Mode {
		MODE_VISUAL,
		MODE_CODE,
		// No script is shown, so no mode is lit.
		MODE_NONE,
	};

	virtual Mode get_mode() const = 0;
	// Shows the script last used in the mode. With none open, offers a new graph or a new text file.
	// MODE_NONE does nothing.
	virtual void show_mode(Mode in_mode) = 0;
	// The listener is called each time the shown script, and so the mode, may have changed.
	virtual void set_mode_listener(const Callable &in_listener) = 0;

	virtual ~LogicModes() = default;
};

// The one button in the header that picks the main screen. Its list groups
// the screens into places, and a place with two screens shows a toggle for
// them. It reads the tabs of the container it is given, and the tab strip
// itself stays hidden.
class EditorSwitcher : public Button {
	ORBLIT_CLASS(EditorSwitcher, Button);

	struct Place {
		String title;
		String subtitle;
		String shortcut;
		Ref<Texture2D> icon;
		// Indices of the tabs that belong to this place.
		Vector<int> screens;
		bool pairs = false;
		// The place shows a Visual and Code toggle for the script editor.
		bool script_modes = false;
	};

	TabContainer *tabs = nullptr;
	LogicModes *logic_modes = nullptr;
	PopupPanel *popup = nullptr;
	VBoxContainer *rows = nullptr;
	TextureRect *place_icon = nullptr;
	Label *place_title = nullptr;
	Label *mode_title = nullptr;
	TextureRect *chevron = nullptr;
	// The screen each place showed last, by place title. A place opens on it.
	HashMap<String, int> last_screen;

	Vector<Place> _get_places() const;
	int _get_target(const Place &in_place_arg) const;
	String _get_mode_title(const Place &in_place_arg) const;
	void _on_tab_changed();
	void _open_screen(int in_screen);
	void _open_both(int in_left_arg, int in_right_arg);
	void _show_pair(int in_left_arg);
	void _open_logic(int in_screen, int in_mode);
	void _fill_rows();
	Button *_make_row(const Place &in_place_arg, int in_current);
	void _add_segments(HBoxContainer *in_row_arg, const Place &in_place_arg, int in_current);
	void _add_script_modes(HBoxContainer *in_row_arg, const Place &in_place_arg, int in_current);

protected:
	void _notification(int in_what);
	virtual void shortcut_input(const Ref<InputEvent> &in_event) override;
	virtual void pressed() override;

public:
	// The pair and its split are kept by the name of the left screen, because the order of the screens
	// depends on the plugins.
	void save_both_to_config(Ref<ConfigFile> in_config, const String &in_section) const;
	void load_both_from_config(Ref<ConfigFile> in_config, const String &in_section);

	// Without it the Logic row has no toggle.
	void set_logic_modes(LogicModes *in_modes);

	// Reads the shown screen and its mode into the header.
	void update_header();

	EditorSwitcher(TabContainer *in_tabs);
};
