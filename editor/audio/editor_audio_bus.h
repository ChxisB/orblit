/**************************************************************************/
/*  editor_audio_bus.h                                                    */
/**************************************************************************/

#pragma once

#include "editor/audio/audio_bus_actions.h"
#include "scene/ui/button.h"
#include "scene/ui/label.h"
#include "scene/ui/line_edit.h"
#include "scene/ui/menu_button.h"
#include "scene/ui/option_button.h"
#include "scene/ui/panel_container.h"
#include "scene/ui/slider.h"
#include "scene/ui/tree.h"

class EditorAudioBuses;
class EditorAudioLevel;
class HBoxContainer;
class VBoxContainer;

// One bus card of the audio dock: name, volume with its level, solo, mute and bypass, then the
// effects and where the bus goes. The effects list is implemented in editor_audio_bus_effects.cpp.
class EditorAudioBus : public PanelContainer {
	ORBLIT_CLASS(EditorAudioBus, PanelContainer);

	EditorAudioBuses *buses = nullptr;
	bool is_master = false;
	bool updating_bus = false;
	mutable bool hovering_drop = false;
	float peak_db = -100;

	LineEdit *track_name = nullptr;
	Label *volume_label = nullptr;
	MenuButton *bus_options = nullptr;
	HSlider *slider = nullptr;
	EditorAudioLevel *level = nullptr;
	Button *effects_button = nullptr;
	Button *solo = nullptr;
	Button *mute = nullptr;
	Button *bypass = nullptr;

	VBoxContainer *details = nullptr;
	Tree *effects = nullptr;
	OptionButton *send = nullptr;

	PopupMenu *effect_options = nullptr;
	PopupMenu *bus_popup = nullptr;
	PopupMenu *delete_effect_popup = nullptr;

	void _build_header(VBoxContainer *in_column);
	void _build_volume(VBoxContainer *in_column);
	void _build_actions(VBoxContainer *in_column);
	[[nodiscard]] Button *_build_toggle(HBoxContainer *in_row, const String &in_tooltip, const Callable &in_pressed);
	void _build_details(VBoxContainer *in_column);
	void _build_effects_tree(VBoxContainer *in_column);
	void _build_send_menu(VBoxContainer *in_column);
	void _build_effect_menu();
	void _build_bus_menu();
	void _build_delete_effect_menu();

	void _apply_theme();
	void _apply_toggle_theme(Button *in_button, const Ref<Texture2D> &in_icon, const Color &in_color);
	void _draw_frame();
	void _update_level();
	void _update_details_icon();
	void _details_toggled(bool in_open);
	void _clear_drop_hover();

	[[nodiscard]] bool _is_on_send_dot(const Point2 &in_point) const;
	[[nodiscard]] Variant _drag_send();
	[[nodiscard]] Variant _drag_bus(const Point2 &in_point);

	void _name_changed(const String &in_new_name);
	void _name_focus_exit() { _name_changed(track_name->get_text()); }
	void _volume_changed(float in_normalized);
	void _show_value(float in_normalized);
	void _solo_toggled();
	void _mute_toggled();
	void _bypass_toggled();
	void _commit_flag(audio_bus_actions::BusFlag in_flag, const Button *in_button);
	void _send_selected(int in_which);
	void _bus_popup_pressed(int in_option);
	void _open_bus_menu(const Point2 &in_at);

	void _fill_effects();
	[[nodiscard]] TreeItem *_effect_item_at(const Point2 &in_point) const;
	[[nodiscard]] int _selected_effect() const;
	void _effect_edited();
	void _effect_add(int in_which);
	void _effect_selected();
	void _delete_effect_pressed(int in_option);
	void _effect_rmb(const Vector2 &in_pos_arg, MouseButton in_button);
	void _effects_gui_input(Ref<InputEvent> in_event);

	Variant get_drag_data_fw(const Point2 &in_point, Control *in_from);
	bool can_drop_data_fw(const Point2 &in_point, const Variant &in_data_arg, Control *in_from) const;
	void drop_data_fw(const Point2 &in_point, const Variant &in_data_arg, Control *in_from);

	virtual void gui_input(const Ref<InputEvent> &in_event) override;
	virtual Variant get_drag_data(const Point2 &in_point) override;
	virtual bool can_drop_data(const Point2 &in_point, const Variant &in_data_arg) const override;
	virtual void drop_data(const Point2 &in_point, const Variant &in_data_arg) override;

protected:
	static void register_members();
	void _notification(int in_what);

public:
	virtual CursorShape get_cursor_shape(const Point2 &in_pos_arg = Point2()) const override;
	virtual String get_tooltip(const Point2 &in_pos_arg) const override;

	void update_bus();
	void update_send();
	// Shows the effects and the send, as a press on the effects button does.
	void open_details();

	EditorAudioBus(EditorAudioBuses *in_buses = nullptr, bool in_is_master = false);
};

// Opens a popup menu with its corner at `in_at`, in screen coordinates.
void audio_bus_popup_at(PopupMenu *in_menu, const Point2 &in_at);
