/**************************************************************************/
/*  animation_blend_space_editor_common.h                                 */

#pragma once

#include "editor/editor_undo_redo_manager.h"
#include "scene/animation/animation_blend_tree.h"
#include "scene/animation/animation_tree.h"
#include "scene/stage/entity.h"
#include "scene/ui/control.h"
#include "scene/ui/option_button.h"
#include "scene/ui/spin_box.h"

#include <initializer_list>

class BoxContainer;
class Button;
class ButtonGroup;
class EditorFileDialog;
class HBoxContainer;
class LineEdit;
class PanelContainer;
class PopupMenu;
class Timer;
class VSeparator;

// What the one and two axis blend space editors share.
namespace BlendSpaceEditing {

inline constexpr float POINT_MARGIN = 6.0f;
inline constexpr float GRAB_RADIUS = 10.0f;
inline constexpr double STEP_UNIT = 0.01;
inline constexpr double ABS_MAX = 10000;

// The values the tool buttons pass to the editor.
inline constexpr int TOOL_SELECT = 0;
inline constexpr int TOOL_CREATE = 1;
inline constexpr int TOOL_BLEND = 2;
inline constexpr int TOOL_TRIANGLE = 3;

enum MenuChoice {
	MENU_LOAD_FILE = 1000,
	MENU_PASTE = 1001,
	MENU_LOAD_FILE_CONFIRM = 1002,
};

// Maps a one axis space to its canvas. The margin keeps points on the edge whole.
struct View1D {
	real_t margin = 0;
	// The canvas without its margins.
	Size2 size;
	float min = 0;
	float max = 0;

	// Pixels right of the margin.
	[[nodiscard]] float to_inner(float p_value) const {
		float x = (p_value - min) / (max - min);
		x *= size.width;
		return x;
	}

	[[nodiscard]] float to_value(real_t p_control_x) const {
		float value = (p_control_x - margin) / size.width;
		value *= max - min;
		value += min;
		return value;
	}
};

// The two axis mapping. Values grow upwards and pixels grow downwards.
struct View2D {
	Vector2 margin;
	Size2 size;
	Vector2 min;
	Vector2 max;

	// Pixels from the top left margin.
	[[nodiscard]] Vector2 to_inner(const Vector2 &p_value) const {
		Vector2 pixel = (p_value - min) / (max - min);
		pixel *= size;
		pixel.y = size.height - pixel.y;
		return pixel;
	}

	[[nodiscard]] Vector2 to_control(const Vector2 &p_value) const {
		return margin + to_inner(p_value);
	}

	[[nodiscard]] Vector2 to_value(const Vector2 &p_control) const {
		Vector2 value = (p_control - margin) / size;
		value.y = 1.0 - value.y;
		value *= max - min;
		value += min;
		return value;
	}
};

// Where a dragged point may land: on the grid when snapping, always inside the space.
struct Bounds1D {
	float min = 0;
	float max = 0;
	float step = 0;
	bool snapping = false;

	[[nodiscard]] float settle(float p_value) const {
		if (snapping) {
			p_value = Math::snapped(p_value, step);
		}
		return CLAMP(p_value, min, max);
	}
};

struct Bounds2D {
	Vector2 min;
	Vector2 max;
	Vector2 step;
	bool snapping = false;

	[[nodiscard]] Vector2 settle(Vector2 p_value) const {
		if (snapping) {
			p_value = p_value.snapped(step);
		}
		return p_value.clamp(min, max);
	}
};

// One axis of the grid: the values at both ends of a run of pixels.
struct GridSpan {
	real_t from = 0;
	real_t to = 0;
	real_t length = 0;
	real_t step = 0;
};

// Calls p_edge with each pixel where the value under it enters another grid cell.
template <typename F>
void for_each_grid_line(const GridSpan &p_span, F p_edge) {
	// A collapsed view has no pixels, and dividing by its length is undefined.
	if (p_span.length <= 0) {
		return;
	}
	int previous = 0;
	for (int i = 0; i <= p_span.length; i++) {
		const float value = p_span.from + i * (p_span.to - p_span.from) / p_span.length;
		const int cell = int(value / p_span.step);
		if (i > 0 && cell != previous) {
			p_edge(i);
		}
		previous = cell;
	}
}

[[nodiscard]] int first_rect_at(const Vector<Rect2> &p_rects, const Point2 &p_position);
// Left edge of a name editor centered on a point, kept inside the margins.
[[nodiscard]] float name_editor_left(float p_center, float p_width, float p_canvas_width, float p_margin);

template <typename Space>
[[nodiscard]] String unique_point_name(const Ref<Space> &p_space, const String &p_wanted) {
	String name = p_wanted;
	for (int suffix = 2; p_space->find_blend_point_by_name(name) != -1; suffix++) {
		name = p_wanted + " " + itos(suffix);
	}
	return name;
}

// Cyclic sync can only time animations, so other nodes get a warning key.
template <typename Space>
[[nodiscard]] bool point_breaks_cycle(const Ref<Space> &p_space, int p_point) {
	const typename Space::SyncMode mode = p_space->get_sync_mode();
	if (mode != Space::SYNC_MODE_CYCLIC_MUTABLE && mode != Space::SYNC_MODE_CYCLIC_CONSTANT) {
		return false;
	}
	const Ref<AnimationNodeAnimation> animation = p_space->get_blend_point_node(p_point);
	return animation.is_null();
}

// Theme values both canvases draw with.
struct Style {
	Color line;
	Color accent;
	Ref<Font> font;
	int font_size = 0;
	Ref<Texture2D> key;
	Ref<Texture2D> key_selected;
	Ref<Texture2D> key_invalid;

	[[nodiscard]] static Style of(const Control *p_owner);
	[[nodiscard]] Color faded(double p_alpha_scale) const;
	[[nodiscard]] const Ref<Texture2D> &key_for(bool p_broken, bool p_selected) const;
	// The blend position stands out while the blend tool is in use.
	[[nodiscard]] Color cursor(bool p_blending) const;
};

struct PointLabel {
	int point = 0;
	String text;
	Size2 size;
	Point2 position;
	bool selected = false;
};

// Also records the label's rectangle, so that clicks on the name find the point.
void draw_point_label(CanvasItem *p_canvas, const Style &p_style, const PointLabel &p_label, Vector<Rect2> &r_rects);
// The cross that marks the blend position.
void draw_blend_cross(CanvasItem *p_canvas, const Point2 &p_center, const Color &p_color);
// The "0" under a horizontal axis. p_x is measured from the left of p_area.
void draw_zero_mark(CanvasItem *p_canvas, const Style &p_style, const Rect2 &p_area, real_t p_x);
// A vertical line wherever the horizontal axis enters another grid cell.
void draw_column_lines(CanvasItem *p_canvas, const Rect2 &p_area, const GridSpan &p_span, const Color &p_color);

Button *add_flat_button(Control *p_parent, const String &p_tooltip);
Button *add_toggle_button(Control *p_parent, const String &p_tooltip);
Button *add_tool_button(Control *p_parent, const Ref<ButtonGroup> &p_group, const String &p_tooltip);
VSeparator *add_separator(Control *p_parent);
SpinBox *add_snap_box(Control *p_parent, const String &p_accessibility_name);
// The spin box for one end of an axis. The caller places it.
SpinBox *make_limit_box(double p_low, double p_high, const String &p_accessibility_name, HorizontalAlignment p_alignment);
LineEdit *make_axis_label_edit(const String &p_accessibility_name, HorizontalAlignment p_alignment);
// Lays out one axis: an end, the name in the middle, the other end.
void add_axis_row(BoxContainer *p_row, Control *p_first, Control *p_middle, Control *p_last);

// The framed canvas the space is drawn on.
struct Surface {
	PanelContainer *panel = nullptr;
	Control *canvas = nullptr;

	[[nodiscard]] static Surface add_to(Control *p_parent);
};

// The text field that renames a point where its label is drawn.
struct NameEditor {
	Control *canvas = nullptr;
	LineEdit *field = nullptr;
	int point = -1;
	float center_x = 0.0f;

	void open(Control *p_canvas, int p_point, const Color &p_accent, const String &p_name);
	// Puts the field over the label, centered on the point.
	void cover(const Rect2 &p_label, float p_center_x);
	// Grows with the text and stays centered.
	void fit_text();
	void close();

private:
	void _center(float p_width, float p_top);
};

struct ButtonIcon {
	Button *button = nullptr;
	const char *icon = nullptr;
};

void set_button_icons(const Control *p_owner, std::initializer_list<ButtonIcon> p_icons);

// One undoable change to a resource. The constructor opens the action.
class Action {
	EditorUndoRedoManager *undo_redo = nullptr;
	Object *target = nullptr;

public:
	Action(const String &p_name, Object *p_target, UndoRedo::MergeMode p_merge = UndoRedo::MERGE_DISABLE);

	template <typename... Args>
	void do_call(const StringName &p_method, const Args &...p_args) const {
		undo_redo->add_do_method(target, p_method, p_args...);
	}

	template <typename... Args>
	void undo_call(const StringName &p_method, const Args &...p_args) const {
		undo_redo->add_undo_method(target, p_method, p_args...);
	}

	template <typename N, typename P>
	void set(const StringName &p_setter, const N &p_next, const P &p_previous) const {
		do_call(p_setter, p_next);
		undo_call(p_setter, p_previous);
	}

	// Views follow the resource whichever way the action runs.
	void refresh(Object *p_view, const StringName &p_method) const {
		undo_redo->add_do_method(p_view, p_method);
		undo_redo->add_undo_method(p_view, p_method);
	}

	void select(Object *p_view, int p_next, int p_previous) const {
		undo_redo->add_do_method(p_view, "_set_selected_point", p_next);
		undo_redo->add_undo_method(p_view, "_set_selected_point", p_previous);
	}

	void commit() const { undo_redo->commit_action(); }
};

// Sync, cycle length and blend mode pickers. Both kinds of space name them the same.
struct MixControls {
	OptionButton *sync = nullptr;
	SpinBox *cycle_length = nullptr;
	OptionButton *blend_mode = nullptr;

	[[nodiscard]] static MixControls add_to(Control *p_parent);
	void set_read_only(bool p_read_only) const;
	void fill_blend_modes(const Control *p_theme_owner) const;

	template <typename Space>
	void reveal_cycle_length(int p_sync_mode) const;

	template <typename Space>
	void show(const Ref<Space> &p_space) const;

	template <typename Space>
	void record(const Action &p_action, const Ref<Space> &p_space) const;
};

// The controls for the selected point, at the end of the toolbar.
struct PointRow {
	HBoxContainer *box = nullptr;
	Button *open = nullptr;
	VSeparator *open_separator = nullptr;
	SpinBox *index = nullptr;

	[[nodiscard]] static PointRow add_to(Control *p_parent);
	SpinBox *add_position_box(const String &p_accessibility_name) const;
	void show_for(const Ref<AnimationNode> &p_node, bool p_read_only) const;
	void show_index(int p_point, int p_count, bool p_read_only) const;
};

// Point labels show indices while the index box has focus, and a moment after.
struct IndexHint {
	CanvasItem *canvas = nullptr;
	Timer *cooldown = nullptr;
	bool focused = false;
	bool shown = false;

	void add_to(Entity *p_owner, CanvasItem *p_canvas);
	void focus();
	void blur();
	void flash();
	void expire();
};

// The add point menu, its animation submenu and the load dialog.
struct AddMenu {
	PopupMenu *menu = nullptr;
	PopupMenu *animations = nullptr;
	EditorFileDialog *open_file = nullptr;
	Vector<StringName> listed_animations;
	Ref<AnimationNode> loaded_file;

	void add_to(Entity *p_owner);
	void popup(const AnimationTree *p_tree, const Ref<Texture2D> &p_animation_icon, const Point2 &p_position);
	// Keeps the node saved at p_path in loaded_file, and warns when there is none.
	void load_file(const String &p_path);
	// The node a menu choice stands for. Empty when there is none yet.
	[[nodiscard]] Ref<AnimationRootNode> take_node_for(int p_choice);

private:
	void _list_animations(const AnimationTree *p_tree, const Ref<Texture2D> &p_icon);
	void _list_node_types();
	void _popup_file_dialog();
};

template <typename Space>
void MixControls::reveal_cycle_length(int p_sync_mode) const {
	cycle_length->set_visible(p_sync_mode == Space::SYNC_MODE_CYCLIC_CONSTANT);
}

template <typename Space>
void MixControls::show(const Ref<Space> &p_space) const {
	sync->select(p_space->get_sync_mode());
	sync->set_fit_to_longest_item(false);
	cycle_length->set_value(p_space->get_cyclic_length());
	reveal_cycle_length<Space>(p_space->get_sync_mode());

	blend_mode->select(p_space->get_blend_mode());
	blend_mode->set_fit_to_longest_item(false);
}

template <typename Space>
void MixControls::record(const Action &p_action, const Ref<Space> &p_space) const {
	p_action.set("set_sync_mode", sync->get_selected(), p_space->get_sync_mode());
	p_action.set("set_cyclic_length", cycle_length->get_value(), p_space->get_cyclic_length());
	p_action.set("set_blend_mode", blend_mode->get_selected(), p_space->get_blend_mode());
}

} // namespace BlendSpaceEditing
