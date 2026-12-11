/**************************************************************************/
/*  editor_properties_math.cpp                                            */

#include "core/object/callable_mp.h"
#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "editor/inspector/editor_properties.h"
#include "editor/inspector/editor_property_rules.h"
#include "editor/settings/editor_settings.h"
#include "editor/widgets/editor_spin_slider.h"
#include "scene/ui/box_container.h"
#include "scene/ui/dialogs.h"
#include "scene/ui/grid_container.h"
#include "scene/ui/label.h"

namespace {

// Every editor in this file is a handful of spin sliders. These helpers keep the
// per-type code down to the mapping between the sliders and the value.

template <typename Owner>
EditorSpinSlider *math_new_spin(Owner *in_owner, const char *in_name, void (Owner::*in_changed)(double, const String &)) {
	EditorSpinSlider *spin = heap_new(EditorSpinSlider);
	spin->set_label(in_name);
	spin->set_accessibility_name(in_name);
	spin->set_flat(true);
	spin->connect(SCENE_NAME(value_changed), member_callable(in_owner, in_changed).bind(in_name));
	return spin;
}

void math_set_read_only(EditorSpinSlider *const *in_spins, int in_count, bool in_read_only) {
	for (int i = 0; i < in_count; i++) {
		in_spins[i]->set_read_only(in_read_only);
	}
}

void math_read_values(EditorSpinSlider *const *in_spins, int in_count, double *r_values) {
	for (int i = 0; i < in_count; i++) {
		r_values[i] = in_spins[i]->get_value();
	}
}

void math_write_values(EditorSpinSlider *const *in_spins, int in_count, const double *in_values) {
	for (int i = 0; i < in_count; i++) {
		in_spins[i]->set_value_no_signal(in_values[i]);
	}
}

void math_apply_float_range(EditorSpinSlider *in_spin, const EditorPropertyRangeHint &in_hint, bool in_show_suffix) {
	in_spin->set_min(in_hint.min);
	in_spin->set_max(in_hint.max);
	in_spin->set_step(in_hint.step);
	if (in_hint.hide_control) {
		in_spin->set_control_state(EditorSpinSlider::CONTROL_STATE_HIDE);
	}
	in_spin->set_allow_greater(true);
	in_spin->set_allow_lesser(true);
	if (in_show_suffix) {
		in_spin->set_suffix(in_hint.suffix);
	}
}

// Applies the axis colors, repeating after `in_period` sliders.
void math_tint_axes(EditorSpinSlider *const *in_spins, int in_count, const Color *in_colors, int in_period) {
	for (int i = 0; i < in_count; i++) {
		in_spins[i]->add_theme_color_override("label_color", in_colors[i % in_period]);
	}
}

// A matrix or box editor: a grid of sliders that all stretch.
template <typename Owner>
GridContainer *math_new_grid(Owner *in_owner, EditorSpinSlider **r_spins, const char *const *in_names, int in_count, int in_columns, void (Owner::*in_changed)(double, const String &)) {
	GridContainer *grid = heap_new(GridContainer);
	grid->set_columns(in_columns);
	for (int i = 0; i < in_count; i++) {
		r_spins[i] = math_new_spin(in_owner, in_names[i], in_changed);
		r_spins[i]->set_h_size_flags(Control::SIZE_EXPAND_FILL);
		grid->add_child(r_spins[i]);
	}
	return grid;
}

// Rect2 and Rect2i share one arrangement: a row when wide, a 2x2 grid when the
// editor setting asks for horizontal vectors, and a column otherwise.
struct MathRectLayout {
	BoxContainer *box = nullptr;
	bool horizontal = false;
	bool two_rows = false;
};

MathRectLayout math_new_rect_layout(bool in_force_wide) {
	MathRectLayout layout;
	layout.horizontal = in_force_wide || bool(GET_EDITOR_SETTING("interface/inspector/horizontal_vector_types_editing"));
	layout.two_rows = layout.horizontal && !in_force_wide;
	if (in_force_wide) {
		layout.box = heap_new(HBoxContainer);
		return layout;
	}

	layout.box = heap_new(VBoxContainer);
	if (layout.two_rows) {
		layout.box->add_child(heap_new(HBoxContainer));
		layout.box->add_child(heap_new(HBoxContainer));
	}
	return layout;
}

void math_place_in_rect_layout(const MathRectLayout &in_layout, int in_index, Control *in_spin) {
	auto *parent = in_layout.two_rows ? in_layout.box->get_child(in_index / 2) : in_layout.box;
	parent->add_child(in_spin);
	if (in_layout.horizontal) {
		in_spin->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	}
}

} //namespace

// Rect2

void EditorPropertyRect2::_set_read_only(bool in_read_only) {
	math_set_read_only(spin, 4, in_read_only);
}

void EditorPropertyRect2::_value_changed(double val, const String &in_name_arg) {
	double v[4];
	math_read_values(spin, 4, v);
	emit_changed(get_edited_property(), Rect2(v[0], v[1], v[2], v[3]), in_name_arg);
}

void EditorPropertyRect2::update_property() {
	const Rect2 rect = get_edited_property_value();
	const double v[4] = { rect.position.x, rect.position.y, rect.size.x, rect.size.y };
	math_write_values(spin, 4, v);
}

void EditorPropertyRect2::_notification(int in_what) {
	if (in_what == NOTIFICATION_THEME_CHANGED) {
		math_tint_axes(spin, 4, _get_property_colors(), 2);
	}
}

void EditorPropertyRect2::setup(const EditorPropertyRangeHint &in_range_hint) {
	for (EditorSpinSlider *slider : spin) {
		math_apply_float_range(slider, in_range_hint, true);
	}
}

EditorPropertyRect2::EditorPropertyRect2(bool in_force_wide) {
	const MathRectLayout layout = math_new_rect_layout(in_force_wide);
	add_child(layout.box);
	if (layout.two_rows) {
		set_bottom_editor(layout.box);
	}

	static const char *const names[4] = { "x", "y", "w", "h" };
	for (int i = 0; i < 4; i++) {
		spin[i] = math_new_spin(this, names[i], &EditorPropertyRect2::_value_changed);
		math_place_in_rect_layout(layout, i, spin[i]);
		add_focusable(spin[i]);
	}
	if (!layout.horizontal) {
		set_label_reference(spin[0]);
	}
}

// Rect2i

void EditorPropertyRect2i::_set_read_only(bool in_read_only) {
	math_set_read_only(spin, 4, in_read_only);
}

void EditorPropertyRect2i::_value_changed(double val, const String &in_name_arg) {
	double v[4];
	math_read_values(spin, 4, v);
	emit_changed(get_edited_property(), Rect2i(int(v[0]), int(v[1]), int(v[2]), int(v[3])), in_name_arg);
}

void EditorPropertyRect2i::update_property() {
	const Rect2i rect = get_edited_property_value();
	const double v[4] = { double(rect.position.x), double(rect.position.y), double(rect.size.x), double(rect.size.y) };
	math_write_values(spin, 4, v);
}

void EditorPropertyRect2i::_notification(int in_what) {
	if (in_what == NOTIFICATION_THEME_CHANGED) {
		math_tint_axes(spin, 4, _get_property_colors(), 2);
	}
}

void EditorPropertyRect2i::setup(const EditorPropertyRangeHint &in_range_hint) {
	for (EditorSpinSlider *slider : spin) {
		slider->set_min(in_range_hint.min);
		slider->set_max(in_range_hint.max);
		slider->set_step(1);
		if (in_range_hint.hide_control) {
			slider->set_control_state(EditorSpinSlider::CONTROL_STATE_HIDE);
		}
		slider->set_allow_greater(true);
		slider->set_allow_lesser(true);
		slider->set_suffix(in_range_hint.suffix);
		slider->set_editing_integer(true);
	}
}

EditorPropertyRect2i::EditorPropertyRect2i(bool in_force_wide) {
	const MathRectLayout layout = math_new_rect_layout(in_force_wide);
	add_child(layout.box);
	if (layout.two_rows) {
		set_bottom_editor(layout.box);
	}

	static const char *const names[4] = { "x", "y", "w", "h" };
	for (int i = 0; i < 4; i++) {
		spin[i] = math_new_spin(this, names[i], &EditorPropertyRect2i::_value_changed);
		math_place_in_rect_layout(layout, i, spin[i]);
		add_focusable(spin[i]);
	}
	if (!layout.horizontal) {
		set_label_reference(spin[0]);
	}
}

// Plane

void EditorPropertyPlane::_set_read_only(bool in_read_only) {
	math_set_read_only(spin, 4, in_read_only);
}

void EditorPropertyPlane::_value_changed(double val, const String &in_name_arg) {
	double v[4];
	math_read_values(spin, 4, v);
	emit_changed(get_edited_property(), Plane(Vector3(v[0], v[1], v[2]), v[3]), in_name_arg);
}

void EditorPropertyPlane::update_property() {
	const Plane plane = get_edited_property_value();
	const double v[4] = { plane.normal.x, plane.normal.y, plane.normal.z, plane.d };
	math_write_values(spin, 4, v);
}

void EditorPropertyPlane::_notification(int in_what) {
	if (in_what == NOTIFICATION_THEME_CHANGED) {
		math_tint_axes(spin, 4, _get_property_colors(), 4);
	}
}

void EditorPropertyPlane::setup(const EditorPropertyRangeHint &in_range_hint) {
	for (int i = 0; i < 4; i++) {
		// Only the distance has a unit. The normal is unitless.
		math_apply_float_range(spin[i], in_range_hint, i == 3);
	}
}

EditorPropertyPlane::EditorPropertyPlane(bool in_force_wide) {
	const bool horizontal = in_force_wide || bool(GET_EDITOR_SETTING("interface/inspector/horizontal_vector_types_editing"));
	BoxContainer *box = nullptr;
	if (horizontal) {
		box = heap_new(HBoxContainer);
	} else {
		box = heap_new(VBoxContainer);
	}
	add_child(box);
	if (horizontal && !in_force_wide) {
		set_bottom_editor(box);
	}

	static const char *const names[4] = { "x", "y", "z", "d" };
	for (int i = 0; i < 4; i++) {
		spin[i] = math_new_spin(this, names[i], &EditorPropertyPlane::_value_changed);
		box->add_child(spin[i]);
		add_focusable(spin[i]);
		if (horizontal) {
			spin[i]->set_h_size_flags(SIZE_EXPAND_FILL);
		}
	}
	if (!horizontal) {
		set_label_reference(spin[0]);
	}
}

// Quaternion

void EditorPropertyQuaternion::_set_read_only(bool in_read_only) {
	math_set_read_only(spin, 4, in_read_only);
	math_set_read_only(euler, 3, in_read_only);
}

void EditorPropertyQuaternion::_edit_custom_value() {
	const bool show_euler = edit_button->is_pressed();
	edit_custom_bc->set_visible(show_euler);

	EditorSpinSlider *const *focus_targets = show_euler ? euler : spin;
	const int focus_count = show_euler ? 3 : 4;
	for (int i = 0; i < focus_count; i++) {
		focus_targets[i]->grab_focus();
	}
	update_property();
}

void EditorPropertyQuaternion::_custom_value_changed(double val) {
	double degrees[3];
	math_read_values(euler, 3, degrees);
	edit_euler = Vector3(degrees[0], degrees[1], degrees[2]);

	const Quaternion converted = EditorPropertyRules::euler_degrees_to_quaternion(edit_euler);
	const double v[4] = { converted.x, converted.y, converted.z, converted.w };
	math_write_values(spin, 4, v);
	_value_changed(-1, "");
}

void EditorPropertyQuaternion::_value_changed(double val, const String &in_name_arg) {
	double v[4];
	math_read_values(spin, 4, v);
	emit_changed(get_edited_property(), Quaternion(v[0], v[1], v[2], v[3]), in_name_arg);
}

bool EditorPropertyQuaternion::is_grabbing_euler() {
	for (EditorSpinSlider *slider : euler) {
		if (slider->is_grabbing()) {
			return true;
		}
	}
	return false;
}

void EditorPropertyQuaternion::update_property() {
	const Quaternion quat = get_edited_property_value();
	const double v[4] = { quat.x, quat.y, quat.z, quat.w };
	math_write_values(spin, 4, v);

	// Rewriting the angles while one is being dragged would fight the drag.
	if (is_grabbing_euler()) {
		return;
	}
	edit_euler = EditorPropertyRules::quaternion_to_euler_degrees(quat);
	const double degrees[3] = { edit_euler.x, edit_euler.y, edit_euler.z };
	math_write_values(euler, 3, degrees);
}

void EditorPropertyQuaternion::_warning_pressed() {
	warning_dialog->popup_centered();
}

void EditorPropertyQuaternion::_notification(int in_what) {
	if (in_what != NOTIFICATION_THEME_CHANGED) {
		return;
	}
	const Color *colors = _get_property_colors();
	math_tint_axes(spin, 4, colors, 4);
	math_tint_axes(euler, 3, colors, 3);
	edit_button->set_button_icon(get_editor_theme_icon(CACHED_NAME("Edit")));
	euler_label->add_theme_color_override(SCENE_NAME(font_color), get_theme_color(CACHED_NAME("property_color"), CACHED_NAME("EditorProperty")));
	warning->set_button_icon(get_editor_theme_icon(CACHED_NAME("NodeWarning")));
	warning->add_theme_color_override(SCENE_NAME(font_color), get_theme_color(CACHED_NAME("warning_color"), EditorStringName(Editor)));
}

void EditorPropertyQuaternion::setup(const EditorPropertyRangeHint &in_range_hint, bool in_hide_editor) {
	// A quaternion has no unit, but it may be used to store four plain values, so the suffix stays.
	for (EditorSpinSlider *slider : spin) {
		math_apply_float_range(slider, in_range_hint, true);
	}

	for (EditorSpinSlider *slider : euler) {
		slider->set_min(-360);
		slider->set_max(360);
		slider->set_step(0.1);
		slider->set_allow_greater(true);
		slider->set_allow_lesser(true);
		slider->set_suffix(U"\u00B0");
	}

	if (in_hide_editor) {
		edit_button->hide();
	}
}

BoxContainer *EditorPropertyQuaternion::_build_layouts(bool in_horizontal) {
	VBoxContainer *column = heap_new(VBoxContainer);
	edit_custom_bc = heap_new(VBoxContainer);
	edit_custom_bc->hide();
	edit_custom_bc->set_h_size_flags(SIZE_EXPAND_FILL);

	BoxContainer *euler_row = nullptr;
	if (in_horizontal) {
		default_layout = heap_new(HBoxContainer);
		euler_row = heap_new(HBoxContainer);
		set_bottom_editor(column);
	} else {
		default_layout = heap_new(VBoxContainer);
		euler_row = heap_new(VBoxContainer);
	}
	default_layout->set_h_size_flags(SIZE_EXPAND_FILL);
	euler_row->set_h_size_flags(SIZE_EXPAND_FILL);

	add_child(column);
	column->add_child(default_layout);
	column->add_child(edit_custom_bc);
	return euler_row;
}

void EditorPropertyQuaternion::_build_euler_row(BoxContainer *in_row, bool in_horizontal) {
	warning = heap_new(Button);
	warning->set_text(TTR("Temporary Euler may be changed implicitly!"));
	warning->set_clip_text(true);
	warning->set_theme_type_variation(CACHED_NAME("EditorInspectorButton"));
	warning->connect(SCENE_NAME(pressed), member_callable(this, &EditorPropertyQuaternion::_warning_pressed));

	warning_dialog = heap_new(AcceptDialog);
	warning_dialog->set_flag(Window::FLAG_RESIZE_DISABLED, true);
	add_child(warning_dialog);
	warning_dialog->set_text(TTR("Temporary Euler will not be stored in the object with the original value. Instead, it will be stored as Quaternion with irreversible conversion.\nThis is due to the fact that the result of Euler->Quaternion can be determined uniquely, but the result of Quaternion->Euler can be multi-existent."));

	euler_label = heap_new(Label);
	euler_label->set_text(TTR("Temporary Euler"));

	edit_custom_bc->add_child(warning);
	edit_custom_bc->add_child(in_row);
	in_row->add_child(euler_label);

	static const char *const axis_names[3] = { "x", "y", "z" };
	for (int i = 0; i < 3; i++) {
		euler[i] = heap_new(EditorSpinSlider);
		euler[i]->set_flat(true);
		euler[i]->set_label(axis_names[i]);
		euler[i]->set_accessibility_name(vformat(TTR("Temporary Euler %s"), axis_names[i]));
		euler[i]->connect(SCENE_NAME(value_changed), member_callable(this, &EditorPropertyQuaternion::_custom_value_changed));
		in_row->add_child(euler[i]);
		add_focusable(euler[i]);
		if (in_horizontal) {
			euler[i]->set_h_size_flags(SIZE_EXPAND_FILL);
		}
	}
}

EditorPropertyQuaternion::EditorPropertyQuaternion() {
	const bool horizontal = GET_EDITOR_SETTING("interface/inspector/horizontal_vector_types_editing");
	BoxContainer *euler_row = _build_layouts(horizontal);

	static const char *const names[4] = { "x", "y", "z", "w" };
	for (int i = 0; i < 4; i++) {
		spin[i] = math_new_spin(this, names[i], &EditorPropertyQuaternion::_value_changed);
		default_layout->add_child(spin[i]);
		add_focusable(spin[i]);
		if (horizontal) {
			spin[i]->set_h_size_flags(SIZE_EXPAND_FILL);
		}
	}

	_build_euler_row(euler_row, horizontal);

	edit_button = heap_new(Button);
	edit_button->set_accessibility_name(TTRC("Edit"));
	edit_button->set_flat(true);
	edit_button->set_toggle_mode(true);
	edit_button->set_theme_type_variation(CACHED_NAME("EditorInspectorButton"));
	edit_button->connect(SCENE_NAME(pressed), member_callable(this, &EditorPropertyQuaternion::_edit_custom_value));
	default_layout->add_child(edit_button);
	add_focusable(edit_button);

	if (!horizontal) {
		set_label_reference(spin[0]);
	}
}

// AABB

void EditorPropertyAABB::_set_read_only(bool in_read_only) {
	math_set_read_only(spin, 6, in_read_only);
}

void EditorPropertyAABB::_value_changed(double val, const String &in_name_arg) {
	double v[6];
	math_read_values(spin, 6, v);
	emit_changed(get_edited_property(), AABB(Vector3(v[0], v[1], v[2]), Vector3(v[3], v[4], v[5])), in_name_arg);
}

void EditorPropertyAABB::update_property() {
	const AABB box = get_edited_property_value();
	const double v[6] = { box.position.x, box.position.y, box.position.z, box.size.x, box.size.y, box.size.z };
	math_write_values(spin, 6, v);
}

void EditorPropertyAABB::_notification(int in_what) {
	if (in_what == NOTIFICATION_THEME_CHANGED) {
		math_tint_axes(spin, 6, _get_property_colors(), 3);
	}
}

void EditorPropertyAABB::setup(const EditorPropertyRangeHint &in_range_hint) {
	for (EditorSpinSlider *slider : spin) {
		math_apply_float_range(slider, in_range_hint, true);
	}
}

EditorPropertyAABB::EditorPropertyAABB() {
	static const char *const names[6] = { "x", "y", "z", "w", "h", "d" };
	GridContainer *grid = math_new_grid(this, spin, names, 6, 3, &EditorPropertyAABB::_value_changed);
	add_child(grid);
	for (EditorSpinSlider *slider : spin) {
		add_focusable(slider);
	}
	set_bottom_editor(grid);
}

// Transform2D

void EditorPropertyTransform2D::_set_read_only(bool in_read_only) {
	math_set_read_only(spin, 6, in_read_only);
}

// The sliders run row by row: x axis, y axis, each with its origin last.
void EditorPropertyTransform2D::_value_changed(double val, const String &in_name_arg) {
	double v[6];
	math_read_values(spin, 6, v);

	Transform2D transform;
	for (int column = 0; column < 3; column++) {
		transform[column] = Vector2(v[column], v[3 + column]);
	}
	emit_changed(get_edited_property(), transform, in_name_arg);
}

void EditorPropertyTransform2D::update_property() {
	const Transform2D transform = get_edited_property_value();
	double v[6];
	for (int column = 0; column < 3; column++) {
		v[column] = transform[column].x;
		v[3 + column] = transform[column].y;
	}
	math_write_values(spin, 6, v);
}

void EditorPropertyTransform2D::_notification(int in_what) {
	if (in_what != NOTIFICATION_THEME_CHANGED) {
		return;
	}
	const Color *colors = _get_property_colors();
	for (int i = 0; i < 6; i++) {
		// The origin vector takes the fourth color, which is cyan.
		const bool is_origin = i % 3 == 2;
		spin[i]->add_theme_color_override("label_color", is_origin ? colors[3] : colors[i % 3]);
	}
}

void EditorPropertyTransform2D::setup(const EditorPropertyRangeHint &in_range_hint) {
	for (int i = 0; i < 6; i++) {
		math_apply_float_range(spin[i], in_range_hint, i % 3 == 2);
	}
}

EditorPropertyTransform2D::EditorPropertyTransform2D(bool in_include_origin) {
	GridContainer *grid = heap_new(GridContainer);
	grid->set_columns(in_include_origin ? 3 : 2);
	add_child(grid);

	static const char *const names[6] = { "xx", "xy", "xo", "yx", "yy", "yo" };
	for (int i = 0; i < 6; i++) {
		spin[i] = math_new_spin(this, names[i], &EditorPropertyTransform2D::_value_changed);
		spin[i]->set_h_size_flags(SIZE_EXPAND_FILL);
		const bool is_origin = i % 3 == 2;
		if (in_include_origin || !is_origin) {
			grid->add_child(spin[i]);
		}
		add_focusable(spin[i]);
	}
	set_bottom_editor(grid);
}

// Basis

void EditorPropertyBasis::_set_read_only(bool in_read_only) {
	math_set_read_only(spin, 9, in_read_only);
}

void EditorPropertyBasis::_value_changed(double val, const String &in_name_arg) {
	double v[9];
	math_read_values(spin, 9, v);

	Basis basis;
	for (int row = 0; row < 3; row++) {
		basis[row] = Vector3(v[row * 3], v[row * 3 + 1], v[row * 3 + 2]);
	}
	emit_changed(get_edited_property(), basis, in_name_arg);
}

void EditorPropertyBasis::update_property() {
	const Basis basis = get_edited_property_value();
	double v[9];
	for (int row = 0; row < 3; row++) {
		for (int column = 0; column < 3; column++) {
			v[row * 3 + column] = basis[row][column];
		}
	}
	math_write_values(spin, 9, v);
}

void EditorPropertyBasis::_notification(int in_what) {
	if (in_what == NOTIFICATION_THEME_CHANGED) {
		math_tint_axes(spin, 9, _get_property_colors(), 3);
	}
}

void EditorPropertyBasis::setup(const EditorPropertyRangeHint &in_range_hint) {
	// A basis has no unit, but it may be used to store nine plain values, so the suffix stays.
	for (EditorSpinSlider *slider : spin) {
		math_apply_float_range(slider, in_range_hint, true);
	}
}

EditorPropertyBasis::EditorPropertyBasis() {
	static const char *const names[9] = { "xx", "xy", "xz", "yx", "yy", "yz", "zx", "zy", "zz" };
	GridContainer *grid = math_new_grid(this, spin, names, 9, 3, &EditorPropertyBasis::_value_changed);
	add_child(grid);
	for (EditorSpinSlider *slider : spin) {
		add_focusable(slider);
	}
	set_bottom_editor(grid);
}

// Transform3D

void EditorPropertyTransform3D::_set_read_only(bool in_read_only) {
	math_set_read_only(spin, 12, in_read_only);
}

// Four sliders per row: the three basis columns of that row, then the origin.
void EditorPropertyTransform3D::_value_changed(double val, const String &in_name_arg) {
	double v[12];
	math_read_values(spin, 12, v);

	Transform3D transform;
	for (int row = 0; row < 3; row++) {
		transform.basis[row] = Vector3(v[row * 4], v[row * 4 + 1], v[row * 4 + 2]);
		transform.origin[row] = v[row * 4 + 3];
	}
	emit_changed(get_edited_property(), transform, in_name_arg);
}

void EditorPropertyTransform3D::update_property() {
	update_using_transform(get_edited_property_value());
}

void EditorPropertyTransform3D::update_using_transform(Transform3D in_transform) {
	double v[12];
	for (int row = 0; row < 3; row++) {
		for (int column = 0; column < 3; column++) {
			v[row * 4 + column] = in_transform.basis[row][column];
		}
		v[row * 4 + 3] = in_transform.origin[row];
	}
	math_write_values(spin, 12, v);
}

void EditorPropertyTransform3D::_notification(int in_what) {
	if (in_what == NOTIFICATION_THEME_CHANGED) {
		math_tint_axes(spin, 12, _get_property_colors(), 4);
	}
}

void EditorPropertyTransform3D::setup(const EditorPropertyRangeHint &in_range_hint) {
	for (int i = 0; i < 12; i++) {
		math_apply_float_range(spin[i], in_range_hint, i % 4 == 3);
	}
}

EditorPropertyTransform3D::EditorPropertyTransform3D() {
	static const char *const names[12] = { "xx", "xy", "xz", "xo", "yx", "yy", "yz", "yo", "zx", "zy", "zz", "zo" };
	GridContainer *grid = math_new_grid(this, spin, names, 12, 4, &EditorPropertyTransform3D::_value_changed);
	add_child(grid);
	for (EditorSpinSlider *slider : spin) {
		add_focusable(slider);
	}
	set_bottom_editor(grid);
}

// Projection

void EditorPropertyProjection::_set_read_only(bool in_read_only) {
	math_set_read_only(spin, 16, in_read_only);
}

void EditorPropertyProjection::_value_changed(double val, const String &in_name_arg) {
	double v[16];
	math_read_values(spin, 16, v);

	Projection projection;
	for (int column = 0; column < 4; column++) {
		projection.columns[column] = Vector4(v[column * 4], v[column * 4 + 1], v[column * 4 + 2], v[column * 4 + 3]);
	}
	emit_changed(get_edited_property(), projection, in_name_arg);
}

void EditorPropertyProjection::update_property() {
	update_using_transform(get_edited_property_value());
}

void EditorPropertyProjection::update_using_transform(Projection in_transform) {
	double v[16];
	for (int column = 0; column < 4; column++) {
		for (int row = 0; row < 4; row++) {
			v[column * 4 + row] = in_transform.columns[column][row];
		}
	}
	math_write_values(spin, 16, v);
}

void EditorPropertyProjection::_notification(int in_what) {
	if (in_what == NOTIFICATION_THEME_CHANGED) {
		math_tint_axes(spin, 16, _get_property_colors(), 4);
	}
}

void EditorPropertyProjection::setup(const EditorPropertyRangeHint &in_range_hint) {
	for (int i = 0; i < 16; i++) {
		math_apply_float_range(spin[i], in_range_hint, i % 4 == 3);
	}
}

EditorPropertyProjection::EditorPropertyProjection() {
	static const char *const names[16] = { "xx", "xy", "xz", "xw", "yx", "yy", "yz", "yw", "zx", "zy", "zz", "zw", "wx", "wy", "wz", "ww" };
	GridContainer *grid = math_new_grid(this, spin, names, 16, 4, &EditorPropertyProjection::_value_changed);
	add_child(grid);
	for (EditorSpinSlider *slider : spin) {
		add_focusable(slider);
	}
	set_bottom_editor(grid);
}
