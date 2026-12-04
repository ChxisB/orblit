/**************************************************************************/
/*  editor_audio_buses.h                                                  */

#pragma once

#include "editor/docks/editor_dock.h"
#include "editor/plugins/editor_plugin.h"
#include "scene/ui/button.h"
#include "scene/ui/control.h"
#include "scene/ui/line_edit.h"
#include "scene/ui/menu_button.h"
#include "scene/ui/option_button.h"
#include "scene/ui/panel.h"
#include "scene/ui/panel_container.h"
#include "scene/ui/scroll_container.h"
#include "scene/ui/slider.h"
#include "scene/ui/texture_progress_bar.h"
#include "scene/ui/tree.h"

class EditorAudioBuses;
class EditorFileDialog;
class Gradient;
class GradientTexture2D;
class HBoxContainer;
class StyleBoxFlat;
class Timer;

class EditorAudioBus : public PanelContainer {
	ORBLIT_CLASS(EditorAudioBus, PanelContainer);

	LineEdit *track_name = nullptr;
	MenuButton *bus_options = nullptr;
	VSlider *slider = nullptr;

	int cc;
	static const int CHANNELS_MAX = 4;

	struct {
		bool prev_active = false;

		float peak_l;
		float peak_r;

		TextureProgressBar *vu_l = nullptr;
		TextureProgressBar *vu_r = nullptr;

		Panel *peak_indicator_l = nullptr;
		Panel *peak_indicator_r = nullptr;
		Timer *peak_timer_l = nullptr;
		Timer *peak_timer_r = nullptr;

		bool indicator_fall_l = false;
		bool indicator_fall_r = false;
	} channel[CHANNELS_MAX];

	// Divides positive and negative dB values.
	const PackedFloat32Array gradient_offsets = { 0.0, 0.72, 0.74 };
	PackedColorArray active_gradient_colors;
	PackedColorArray inactive_gradient_colors;
	Color under_tint_color;
	Color over_tint_color;

	Ref<GradientTexture2D> active_bus_texture;
	Ref<Gradient> active_gradient;
	Ref<GradientTexture2D> inactive_bus_texture;
	Ref<Gradient> inactive_gradient;

	Ref<StyleBoxFlat> peak_indicator_stylebox_l;
	Ref<StyleBoxFlat> peak_indicator_stylebox_r;

	const float vu_width = 16;
	const float vu_height = 128;
	float peak_indicator_range;

	OptionButton *send = nullptr;

	PopupMenu *effect_options = nullptr;
	PopupMenu *bus_popup = nullptr;
	PopupMenu *delete_effect_popup = nullptr;

	Panel *audio_value_preview_box = nullptr;
	Label *audio_value_preview_label = nullptr;
	Timer *preview_timer = nullptr;

	Button *solo = nullptr;
	Button *mute = nullptr;
	Button *bypass = nullptr;

	Tree *effects = nullptr;

	bool updating_bus = false;
	bool is_master;
	mutable bool hovering_drop = false;

	virtual void gui_input(const Ref<InputEvent> &in_event) override;
	void _effects_gui_input(Ref<InputEvent> in_event);
	void _bus_popup_pressed(int in_option);

	void _name_changed(const String &in_new_name);
	void _name_focus_exit() { _name_changed(track_name->get_text()); }
	void _volume_changed(float in_normalized);
	float _normalized_volume_to_scaled_db(float normalized);
	float _scaled_db_to_normalized_volume(float db);
	void _show_value(float slider_value);
	void _hide_value_preview();
	void _enable_indicator_fall();
	void _solo_toggled();
	void _mute_toggled();
	void _bypass_toggled();
	void _send_selected(int in_which);
	void _effect_edited();
	void _effect_add(int in_which);
	void _effect_selected();
	void _delete_effect_pressed(int in_option);
	void _effect_rmb(const Vector2 &in_pos_arg, MouseButton in_button);
	void _update_visible_channels();

	virtual Variant get_drag_data(const Point2 &in_point) override;
	virtual bool can_drop_data(const Point2 &in_point, const Variant &in_data_arg) const override;
	virtual void drop_data(const Point2 &in_point, const Variant &in_data_arg) override;

	Variant get_drag_data_fw(const Point2 &in_point, Control *in_from);
	bool can_drop_data_fw(const Point2 &in_point, const Variant &in_data_arg, Control *in_from) const;
	void drop_data_fw(const Point2 &in_point, const Variant &in_data_arg, Control *in_from);

	friend class EditorAudioBuses;

	EditorAudioBuses *buses = nullptr;

protected:
	static void register_members();
	void _notification(int in_what);

public:
	void update_bus();
	void update_send();

	EditorAudioBus(EditorAudioBuses *in_buses = nullptr, bool in_is_master = false);
};

class EditorAudioBusDrop : public Control {
	ORBLIT_CLASS(EditorAudioBusDrop, Control);

	virtual bool can_drop_data(const Point2 &in_point, const Variant &in_data_arg) const override;
	virtual void drop_data(const Point2 &in_point, const Variant &in_data_arg) override;

	mutable bool hovering_drop = false;

protected:
	static void register_members();
	void _notification(int in_what);
};

class EditorAudioBuses : public EditorDock {
	ORBLIT_CLASS(EditorAudioBuses, EditorDock);

	enum class MenuOption {
		LOAD,
		SAVE_AS,
		LOAD_DEFAULT,
		CREATE,
	};

	HBoxContainer *top_hb = nullptr;

	MarginContainer *bus_mc = nullptr;
	ScrollContainer *bus_scroll = nullptr;
	HBoxContainer *bus_hb = nullptr;

	EditorAudioBusDrop *drop_end = nullptr;

	Label *file = nullptr;

	Button *add = nullptr;
	MenuButton *menu = nullptr;

	Timer *save_timer = nullptr;
	String edited_path;

	void _update_file_label();
	void _update_file_label_size();

	void _rebuild_buses();
	void _update_bus(int in_index);
	void _update_sends();

	void _add_bus();
	void _delete_bus(Object *in_which);
	void _duplicate_bus(int in_which);
	void _reset_bus_volume(Object *in_which);

	void _request_drop_end();
	void _drop_at_index(int in_bus, int in_index);

	void _server_save();
	void _file_moved(const String &in_old_path, const String &in_new_path);
	void _file_removed(const String &in_file);

	void _select_layout();
	void _load_layout();
	void _save_as_layout();
	void _load_default_layout();
	void _new_layout();
	void _menu_option(int in_option);

	EditorFileDialog *file_dialog = nullptr;
	bool new_layout = false;

	void _file_dialog_callback(const String &in_string_arg);

protected:
	static void register_members();
	void _notification(int in_what);

	virtual void update_layout(EditorDock::DockLayout in_layout, int in_slot) override;

public:
	void open_layout(const String &in_path);

	static EditorAudioBuses *register_editor();

	EditorAudioBuses();
};

class EditorAudioMeterNotches : public Control {
	ORBLIT_CLASS(EditorAudioMeterNotches, Control);

private:
	struct AudioNotch {
		float relative_position = 0;
		float db_value = 0;
		bool render_db_value = false;

		_FORCE_INLINE_ AudioNotch(float out_pos_arg, float db_v, bool rndr_val) {
			relative_position = out_pos_arg;
			db_value = db_v;
			render_db_value = rndr_val;
		}

		_FORCE_INLINE_ AudioNotch(const AudioNotch &n) {
			relative_position = n.relative_position;
			db_value = n.db_value;
			render_db_value = n.render_db_value;
		}

		_FORCE_INLINE_ void operator=(const EditorAudioMeterNotches::AudioNotch &n) {
			relative_position = n.relative_position;
			db_value = n.db_value;
			render_db_value = n.render_db_value;
		}

		_FORCE_INLINE_ AudioNotch() {}
	};

	List<AudioNotch> notches;

	struct ThemeCache {
		Color notch_color;

		Ref<Font> font;
		int font_size = 0;
	} theme_cache;

public:
	const float line_length = 5.0f;
	const float label_space = 2.0f;

	void add_notch(float in_normalized_offset, float in_db_value, bool in_render_value = false);
	Size2 get_minimum_size() const override;

private:
	virtual void _update_theme_item_cache() override;

	static void register_members();
	void _notification(int in_what);
	void _draw_audio_notches();
};

class AudioBusesEditorPlugin : public EditorPlugin {
	ORBLIT_CLASS(AudioBusesEditorPlugin, EditorPlugin);

	EditorAudioBuses *audio_bus_editor = nullptr;

public:
	virtual String get_plugin_name() const override { return "SampleLibrary"; }
	virtual void edit(Object *in_node_arg) override;
	virtual bool handles(Object *in_node_arg) const override;
	virtual void make_visible(bool in_visible) override;

	AudioBusesEditorPlugin(EditorAudioBuses *in_node_arg);
};
