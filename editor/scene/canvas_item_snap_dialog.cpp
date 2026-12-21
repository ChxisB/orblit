/**************************************************************************/
/*  canvas_item_snap_dialog.cpp                                           */

#include "canvas_item_snap_dialog.h"

#include "scene/ui/box_container.h"
#include "scene/ui/grid_container.h"
#include "scene/ui/label.h"
#include "scene/ui/separator.h"
#include "scene/ui/spin_box.h"

namespace {

constexpr int GRID_RANGE = 16384;
constexpr int ROTATION_RANGE = 360;

// Describes one spin box. The caller keeps the pointer it gets back.
struct SpinSpec {
	double min_value = 0;
	double max_value = 0;
	double step = 0; // Zero keeps the default step.
	bool allow_lesser = false;
	bool allow_greater = false;
	const char32_t *format = nullptr;
	bool plural_steps = false;
};

Label *add_row_label(GridContainer *in_grid, const String &in_text) {
	Label *label = heap_new(Label);
	label->set_text(in_text);
	label->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	in_grid->add_child(label);
	return label;
}

SpinBox *add_spin(GridContainer *in_grid, const SpinSpec &in_spec, const String &in_accessibility_name) {
	SpinBox *spin = heap_new(SpinBox);
	spin->set_min(in_spec.min_value);
	spin->set_max(in_spec.max_value);
	if (in_spec.step > 0) {
		spin->set_step(in_spec.step);
	}
	spin->set_allow_lesser(in_spec.allow_lesser);
	spin->set_allow_greater(in_spec.allow_greater);
	if (in_spec.plural_steps) {
		spin->set_format_with_plural("%d step", "%d steps"); // TTRN("%s step", "%s steps")
		spin->set_format_auto_translate_mode(Entity::AUTO_TRANSLATE_MODE_INHERIT);
	} else if (in_spec.format) {
		spin->set_format(in_spec.format);
	}
	spin->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	spin->set_select_all_on_focus(true);
	spin->set_accessibility_name(in_accessibility_name);
	in_grid->add_child(spin);
	return spin;
}

GridContainer *add_grid(VBoxContainer *in_parent, int in_columns) {
	GridContainer *grid = heap_new(GridContainer);
	grid->set_columns(in_columns);
	in_parent->add_child(grid);
	return grid;
}

} // namespace

SnapDialog::SnapDialog() {
	set_title(TTRC("Configure Snap"));

	VBoxContainer *rows = heap_new(VBoxContainer);
	add_child(rows);

	const SpinSpec offset_spec{ -GRID_RANGE, GRID_RANGE, 0, true, true, U"%s px" };
	const SpinSpec step_spec{ 1, GRID_RANGE, 0, false, true, U"%s px" };
	const SpinSpec primary_spec{ 1, GRID_RANGE, 1, false, true, nullptr, true };
	const SpinSpec angle_spec{ -ROTATION_RANGE, ROTATION_RANGE, 0, false, false, U"%s°" };
	const SpinSpec scale_spec{ 0.01, 100, 0.01, false, true };

	GridContainer *grid = add_grid(rows, 3);
	add_row_label(grid, TTRC("Grid Offset:"));
	grid_offset_x = add_spin(grid, offset_spec, TTRC("X Offset"));
	grid_offset_y = add_spin(grid, offset_spec, TTRC("Y Offset"));
	add_row_label(grid, TTRC("Grid Step:"));
	grid_step_x = add_spin(grid, step_spec, TTRC("X Step"));
	// Both step boxes carry the "X Step" name. It is the translation key, so it stays.
	grid_step_y = add_spin(grid, step_spec, TTRC("X Step"));
	add_row_label(grid, TTRC("Primary Line Every:"));
	primary_grid_step_x = add_spin(grid, primary_spec, TTRC("X Primary Step"));
	primary_grid_step_y = add_spin(grid, primary_spec, TTRC("Y Primary Step"));

	rows->add_child(heap_new(HSeparator));

	// A second grid with fewer columns, so the separator can sit above it.
	grid = add_grid(rows, 2);
	add_row_label(grid, TTRC("Rotation Offset:"));
	rotation_offset = add_spin(grid, angle_spec, TTRC("Rotation Offset:"));
	add_row_label(grid, TTRC("Rotation Step:"));
	rotation_step = add_spin(grid, angle_spec, TTRC("Rotation Step:"));

	rows->add_child(heap_new(HSeparator));

	grid = add_grid(rows, 2);
	add_row_label(grid, TTRC("Scale Step:"));
	scale_step = add_spin(grid, scale_spec, TTRC("Scale Step:"));
}

void SnapDialog::set_fields(const SnapSettings &in_settings) {
	grid_offset_x->set_value(in_settings.grid_offset.x);
	grid_offset_y->set_value(in_settings.grid_offset.y);
	grid_step_x->set_value(in_settings.grid_step.x);
	grid_step_y->set_value(in_settings.grid_step.y);
	primary_grid_step_x->set_value(in_settings.primary_grid_step.x);
	primary_grid_step_y->set_value(in_settings.primary_grid_step.y);
	rotation_offset->set_value(Math::rad_to_deg(in_settings.rotation_offset));
	rotation_step->set_value(Math::rad_to_deg(in_settings.rotation_step));
	scale_step->set_value(in_settings.scale_step);
}

SnapSettings SnapDialog::get_fields() const {
	SnapSettings out;
	out.grid_offset = Point2(grid_offset_x->get_value(), grid_offset_y->get_value());
	out.grid_step = Point2(grid_step_x->get_value(), grid_step_y->get_value());
	out.primary_grid_step = Vector2i(primary_grid_step_x->get_value(), primary_grid_step_y->get_value());
	out.rotation_offset = Math::deg_to_rad(rotation_offset->get_value());
	out.rotation_step = Math::deg_to_rad(rotation_step->get_value());
	out.scale_step = scale_step->get_value();
	return out;
}
