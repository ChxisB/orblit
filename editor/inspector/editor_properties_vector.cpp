/**************************************************************************/
/*  editor_properties_vector.cpp                                          */

#include "editor_properties_vector.h"

#include "core/object/callable_mp.h"
#include "editor/editor_string_names.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_scale.h"
#include "editor/widgets/editor_spin_slider.h"
#include "scene/ui/box_container.h"
#include "scene/ui/texture_button.h"

const String EditorPropertyVectorN::COMPONENT_LABELS[4] = { "x", "y", "z", "w" };

void EditorPropertyVectorN::_set_read_only(bool in_read_only) {
	for (EditorSpinSlider *spin : spin_sliders) {
		spin->set_read_only(in_read_only);
	}
}

void EditorPropertyVectorN::_value_changed(double val, const String &in_name_arg) {
	if (linked->is_pressed()) {
		int changed_component = -1;
		for (int i = 0; i < component_count; i++) {
			if (in_name_arg == COMPONENT_LABELS[i]) {
				changed_component = i;
				break;
			}
		}
		ASSERT_IN_DEV_BUILD(changed_component >= 0);

		for (int i = 0; i < component_count - 1; i++) {
			int slider_idx = (changed_component + 1 + i) % component_count;
			int ratio_idx = changed_component * (component_count - 1) + i;

			if (ratio[ratio_idx] == 0) {
				continue;
			}

			spin_sliders[slider_idx]->set_value_no_signal(spin_sliders[changed_component]->get_value() * ratio[ratio_idx]);
		}
	}

	Variant v;
	Callable::CallError cerror;
	Variant::construct(vector_type, v, nullptr, 0, cerror);

	for (int i = 0; i < component_count; i++) {
		if (radians_as_degrees) {
			v.set(i, Math::deg_to_rad(spin_sliders[i]->get_value()));
		} else {
			v.set(i, spin_sliders[i]->get_value());
		}
	}
	emit_changed(get_edited_property(), v, linked->is_pressed() ? "" : in_name_arg);
}

void EditorPropertyVectorN::update_property() {
	Variant val = get_edited_property_value();
	for (int i = 0; i < component_count; i++) {
		if (radians_as_degrees) {
			spin_sliders[i]->set_value_no_signal(Math::rad_to_deg((real_t)val.get(i)));
		} else {
			spin_sliders[i]->set_value_no_signal(val.get(i));
		}
	}
	_update_ratio();
}

void EditorPropertyVectorN::_update_ratio() {
	linked->set_modulate(Color(1, 1, 1, linked->is_pressed() ? 1.0 : 0.5));

	double *ratio_write = ratio.ptrw();
	for (int i = 0; i < ratio.size(); i++) {
		int base_slider_idx = i / (component_count - 1);
		int secondary_slider_idx = ((base_slider_idx + 1) + i % (component_count - 1)) % component_count;

		if (spin_sliders[base_slider_idx]->get_value() != 0) {
			ratio_write[i] = spin_sliders[secondary_slider_idx]->get_value() / spin_sliders[base_slider_idx]->get_value();
		}
	}
}

void EditorPropertyVectorN::_store_link(bool in_linked) {
	if (!get_edited_object()) {
		return;
	}
	const String key = vformat("%s:%s", get_edited_object()->get_class(), get_edited_property());
	EditorSettings::get_singleton()->set_project_metadata("linked_properties", key, in_linked);
}

void EditorPropertyVectorN::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_START: {
			if (linked->is_visible()) {
				if (get_edited_object()) {
					const String key = vformat("%s:%s", get_edited_object()->get_class(), get_edited_property());
					linked->set_pressed_no_signal(EditorSettings::get_singleton()->get_project_metadata("linked_properties", key, true));
					_update_ratio();
				}
			}
		} break;

		case NOTIFICATION_THEME_CHANGED: {
			int icon_size = get_theme_constant(CACHED_NAME("class_icon_size"), EditorStringName(Editor));

			linked->set_texture_normal(get_editor_theme_icon(CACHED_NAME("Unlinked")));
			linked->set_texture_pressed(get_editor_theme_icon(CACHED_NAME("Instance")));
			linked->set_custom_minimum_size(Size2(icon_size + 8 * EDSCALE, 0));

			const Color *colors = _get_property_colors();
			for (int i = 0; i < component_count; i++) {
				spin_sliders[i]->add_theme_color_override("label_color", colors[i]);
			}
		} break;
	}
}

void EditorPropertyVectorN::setup(const EditorPropertyRangeHint &in_range_hint, bool in_link, bool in_is_int) {
	radians_as_degrees = in_range_hint.radians_as_degrees;

	for (EditorSpinSlider *spin : spin_sliders) {
		spin->set_min(in_range_hint.min);
		spin->set_max(in_range_hint.max);
		spin->set_step(in_range_hint.step);
		if (in_range_hint.hide_control) {
			spin->set_control_state(EditorSpinSlider::CONTROL_STATE_HIDE);
		}
		spin->set_allow_greater(true);
		spin->set_allow_lesser(true);
		spin->set_suffix(in_range_hint.suffix);
		spin->set_editing_integer(in_is_int);
	}

	if (!in_link) {
		linked->hide();
	}
}

EditorPropertyVectorN::EditorPropertyVectorN(Variant::Type in_type_arg, bool in_force_wide, bool in_horizontal) {
	vector_type = in_type_arg;
	switch (vector_type) {
		case Variant::VECTOR2:
		case Variant::VECTOR2I:
			component_count = 2;
			break;

		case Variant::VECTOR3:
		case Variant::VECTOR3I:
			component_count = 3;
			break;

		case Variant::VECTOR4:
		case Variant::VECTOR4I:
			component_count = 4;
			break;

		default: // Needed to silence a warning.
			PRINT_ERROR("Not a Vector type.");
			break;
	}
	bool horizontal = in_force_wide || in_horizontal;

	HBoxContainer *hb = heap_new(HBoxContainer);
	hb->set_h_size_flags(SIZE_EXPAND_FILL);

	BoxContainer *bc;

	if (in_force_wide) {
		bc = heap_new(HBoxContainer);
		hb->add_child(bc);
	} else if (horizontal) {
		bc = heap_new(HBoxContainer);
		hb->add_child(bc);
		set_bottom_editor(hb);
	} else {
		bc = heap_new(VBoxContainer);
		hb->add_child(bc);
	}
	bc->set_h_size_flags(SIZE_EXPAND_FILL);

	spin_sliders.resize(component_count);
	EditorSpinSlider **spin = spin_sliders.ptrw();

	for (int i = 0; i < component_count; i++) {
		spin[i] = heap_new(EditorSpinSlider);
		bc->add_child(spin[i]);
		spin[i]->set_flat(true);
		spin[i]->set_label(String(COMPONENT_LABELS[i]));
		spin[i]->set_label_chip(true);
		spin[i]->set_accessibility_name(String(COMPONENT_LABELS[i]));
		if (horizontal) {
			spin[i]->set_h_size_flags(SIZE_EXPAND_FILL);
		}
		spin[i]->connect(SCENE_NAME(value_changed), member_callable(this, &EditorPropertyVectorN::_value_changed).bind(String(COMPONENT_LABELS[i])));
		add_focusable(spin[i]);
	}

	ratio.resize(component_count * (component_count - 1));
	ratio.fill(1.0);

	linked = heap_new(TextureButton);
	linked->set_toggle_mode(true);
	linked->set_stretch_mode(TextureButton::STRETCH_KEEP_CENTERED);
	linked->set_tooltip_text(TTR("Lock/Unlock Component Ratio"));
	linked->connect(SCENE_NAME(pressed), member_callable(this, &EditorPropertyVectorN::_update_ratio));
	linked->connect(SCENE_NAME(toggled), member_callable(this, &EditorPropertyVectorN::_store_link));
	hb->add_child(linked);

	add_child(hb);
	if (!horizontal) {
		set_label_reference(spin_sliders[0]); // Show text and buttons around this.
	}
}

void EditorPropertyVectorN::set_deferred_drag_mode_enabled(bool in_enabled) {
	EditorProperty::set_deferred_drag_mode_enabled(in_enabled);

	for (int i = 0; i < component_count; i++) {
		spin_sliders[i]->set_deferred_drag_mode_enabled(in_enabled);
	}
}

EditorPropertyVector2::EditorPropertyVector2(bool in_force_wide) :
		EditorPropertyVectorN(Variant::VECTOR2, in_force_wide, GET_EDITOR_SETTING("interface/inspector/horizontal_vector2_editing")) {}

EditorPropertyVector2i::EditorPropertyVector2i(bool in_force_wide) :
		EditorPropertyVectorN(Variant::VECTOR2I, in_force_wide, GET_EDITOR_SETTING("interface/inspector/horizontal_vector2_editing")) {}

EditorPropertyVector3::EditorPropertyVector3(bool in_force_wide) :
		EditorPropertyVectorN(Variant::VECTOR3, in_force_wide, GET_EDITOR_SETTING("interface/inspector/horizontal_vector_types_editing")) {}

EditorPropertyVector3i::EditorPropertyVector3i(bool in_force_wide) :
		EditorPropertyVectorN(Variant::VECTOR3I, in_force_wide, GET_EDITOR_SETTING("interface/inspector/horizontal_vector_types_editing")) {}

EditorPropertyVector4::EditorPropertyVector4(bool in_force_wide) :
		EditorPropertyVectorN(Variant::VECTOR4, in_force_wide, GET_EDITOR_SETTING("interface/inspector/horizontal_vector_types_editing")) {}

EditorPropertyVector4i::EditorPropertyVector4i(bool in_force_wide) :
		EditorPropertyVectorN(Variant::VECTOR4I, in_force_wide, GET_EDITOR_SETTING("interface/inspector/horizontal_vector_types_editing")) {}
