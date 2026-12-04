/**************************************************************************/
/*  particle_process_material_editor_plugin.h                             */

#pragma once

#include "editor/inspector/editor_properties.h"
#include "editor/plugins/editor_plugin.h"

class Button;
class EditorSpinSlider;
class Label;
class ParticleProcessMaterial;
class Range;
class VBoxContainer;

class ParticleProcessMaterialMinMaxPropertyEditor : public EditorProperty {
	ORBLIT_CLASS(ParticleProcessMaterialMinMaxPropertyEditor, EditorProperty);

	enum class Hover {
		NONE,
		LEFT,
		RIGHT,
		MIDDLE,
	};

	enum class Drag {
		NONE,
		LEFT,
		RIGHT,
		MIDDLE,
		SCALE,
	};

	enum class Mode {
		RANGE,
		MIDPOINT,
	};

	Ref<Texture2D> range_slider_left_icon;
	Ref<Texture2D> range_slider_right_icon;

	Color background_color;
	Color normal_color;
	Color hovered_color;
	Color drag_color;
	Color midpoint_color;

	Control *range_edit_widget = nullptr;
	Button *toggle_mode_button = nullptr;
	Range *min_range = nullptr;
	Range *max_range = nullptr;

	EditorSpinSlider *min_edit = nullptr;
	EditorSpinSlider *max_edit = nullptr;

	Vector2 edit_size;
	Vector2 margin;
	Vector2 usable_area;

	Vector2 property_range;

	bool mouse_inside = false;
	Hover hover = Hover::NONE;

	Drag drag = Drag::NONE;
	float drag_from_value = 0.0;
	float drag_midpoint = 0.0;
	float drag_origin = 0.0;

	Mode slider_mode = Mode::RANGE;

	void _update_sizing();
	void _range_edit_draw();
	void _range_edit_gui_input(const Ref<InputEvent> &in_event);
	void _set_mouse_inside(bool in_inside);

	float _get_min_ratio() const;
	float _get_max_ratio() const;
	float _get_left_offset() const;
	float _get_right_offset() const;
	Rect2 _get_middle_rect() const;

	void _set_clamped_values(float in_min, float in_max);
	void _sync_property();

	void _update_mode();
	void _toggle_mode(bool in_edit_mode);
	void _update_slider_values();
	void _sync_sliders(float, const EditorSpinSlider *in_changed_slider);
	float _get_max_spread() const;

protected:
	void _notification(int in_what);

public:
	void setup(float in_min, float in_max, float in_step_arg, bool in_allow_less, bool in_allow_greater, bool in_degrees);
	virtual void update_property() override;

	ParticleProcessMaterialMinMaxPropertyEditor();
};

class EditorInspectorParticleProcessMaterialPlugin : public EditorInspectorPlugin {
	ORBLIT_CLASS(EditorInspectorParticleProcessMaterialPlugin, EditorInspectorPlugin);

public:
	virtual bool can_handle(Object *in_object) override;
	virtual bool parse_property(Object *in_object, const Variant::Type in_type_arg, const String &in_path, const PropertyHint in_hint, const String &in_hint_text, const BitField<PropertyUsageFlags> in_usage, const bool in_wide = false) override;
};
