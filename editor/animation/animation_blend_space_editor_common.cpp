/**************************************************************************/
/*  animation_blend_space_editor_common.cpp                               */

#include "animation_blend_space_editor_common.h"

#include "core/io/resource_loader.h"
#include "core/object/class_registry.h"
#include "editor/animation/animation_tree_editor_plugin.h"
#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_scale.h"
#include "editor/widgets/editor_file_dialog.h"
#include "scene/resources/style_box.h"
#include "scene/stage/timer.h"
#include "scene/ui/box_container.h"
#include "scene/ui/button.h"
#include "scene/ui/label.h"
#include "scene/ui/line_edit.h"
#include "scene/ui/option_button.h"
#include "scene/ui/panel_container.h"
#include "scene/ui/popup_menu.h"
#include "scene/ui/separator.h"
#include "scene/ui/spin_box.h"

namespace BlendSpaceEditing {

int first_rect_at(const Vector<Rect2> &p_rects, const Point2 &p_position) {
	for (int i = 0; i < p_rects.size(); i++) {
		if (p_rects[i].has_point(p_position)) {
			return i;
		}
	}
	return -1;
}

float name_editor_left(float p_center, float p_width, float p_canvas_width, float p_margin) {
	const real_t inner_width = p_canvas_width - p_margin * 2;
	const float left = p_center - p_width / 2.0;
	return CLAMP(left, p_margin, p_margin + inner_width - p_width);
}

Style Style::of(const Control *p_owner) {
	Style style;
	style.line = p_owner->get_theme_color(SCENE_NAME(font_color), CACHED_NAME("Label"));
	style.accent = p_owner->get_theme_color(CACHED_NAME("accent_color"), EditorStringName(Editor));
	style.font = p_owner->get_theme_font(SCENE_NAME(font), CACHED_NAME("Label"));
	style.font_size = p_owner->get_theme_font_size(SCENE_NAME(font_size), CACHED_NAME("Label"));
	style.key = p_owner->get_editor_theme_icon(CACHED_NAME("KeyValue"));
	style.key_selected = p_owner->get_editor_theme_icon(CACHED_NAME("KeySelected"));
	style.key_invalid = p_owner->get_editor_theme_icon(CACHED_NAME("KeyInvalid"));
	return style;
}

Color Style::faded(double p_alpha_scale) const {
	Color color = line;
	color.a *= p_alpha_scale;
	return color;
}

const Ref<Texture2D> &Style::key_for(bool p_broken, bool p_selected) const {
	if (p_broken) {
		return key_invalid;
	}
	return p_selected ? key_selected : key;
}

Color Style::cursor(bool p_blending) const {
	return p_blending ? accent : faded(0.5);
}

void draw_point_label(CanvasItem *p_canvas, const Style &p_style, const PointLabel &p_label, Vector<Rect2> &r_rects) {
	const Color color = p_label.selected ? p_style.accent : p_style.line;
	p_canvas->draw_string(p_style.font, p_label.position, p_label.text, HORIZONTAL_ALIGNMENT_LEFT, -1, p_style.font_size, color);

	if (r_rects.size() <= p_label.point) {
		r_rects.resize(p_label.point + 1);
	}
	const Point2 top_left(p_label.position.x, p_label.position.y - p_style.font->get_ascent(p_style.font_size));
	r_rects.write[p_label.point] = Rect2(top_left, p_label.size);
}

void draw_blend_cross(CanvasItem *p_canvas, const Point2 &p_center, const Color &p_color) {
	const float gap = 5 * EDSCALE;
	const float reach = 15 * EDSCALE;
	for (const Vector2 &arm : { Vector2(1, 0), Vector2(-1, 0), Vector2(0, 1), Vector2(0, -1) }) {
		p_canvas->draw_line(p_center + arm * gap, p_center + arm * reach, p_color, Math::round(2 * EDSCALE));
	}
}

void draw_zero_mark(CanvasItem *p_canvas, const Style &p_style, const Rect2 &p_area, real_t p_x) {
	const Point2 origin = p_area.position;
	const real_t bottom = p_area.size.height;
	const float width = Math::round(EDSCALE);
	const real_t baseline = bottom - p_style.font->get_height(p_style.font_size) + p_style.font->get_ascent(p_style.font_size);

	p_canvas->draw_line(origin + Point2(p_x, bottom - 1), origin + Point2(p_x, bottom - 5 * EDSCALE), p_style.line, width);
	p_canvas->draw_string(p_style.font, origin + Point2(p_x + 4 * EDSCALE, baseline), "0", HORIZONTAL_ALIGNMENT_LEFT, -1, p_style.font_size, p_style.line);
	p_canvas->draw_line(origin + Point2(p_x, bottom - 5 * EDSCALE), origin + Point2(p_x, 0), p_style.faded(0.5), width);
}

void draw_column_lines(CanvasItem *p_canvas, const Rect2 &p_area, const GridSpan &p_span, const Color &p_color) {
	for_each_grid_line(p_span, [&](int p_x) {
		const Point2 top = p_area.position + Point2(p_x, 0);
		p_canvas->draw_line(top, p_area.position + Point2(p_x, p_area.size.height), p_color, Math::round(EDSCALE));
	});
}

Button *add_flat_button(Control *p_parent, const String &p_tooltip) {
	Button *button = heap_new(Button);
	button->set_theme_type_variation(SCENE_NAME(FlatButton));
	p_parent->add_child(button);
	button->set_tooltip_text(p_tooltip);
	return button;
}

Button *add_toggle_button(Control *p_parent, const String &p_tooltip) {
	Button *button = add_flat_button(p_parent, p_tooltip);
	button->set_toggle_mode(true);
	return button;
}

Button *add_tool_button(Control *p_parent, const Ref<ButtonGroup> &p_group, const String &p_tooltip) {
	Button *button = add_toggle_button(p_parent, p_tooltip);
	button->set_button_group(p_group);
	return button;
}

VSeparator *add_separator(Control *p_parent) {
	VSeparator *separator = heap_new(VSeparator);
	p_parent->add_child(separator);
	return separator;
}

static void _fit_to_text(LineEdit *p_edit, int p_minimum_characters) {
	p_edit->add_theme_constant_override("minimum_character_width", p_minimum_characters);
	p_edit->set_expand_to_text_length_enabled(true);
}

SpinBox *add_snap_box(Control *p_parent, const String &p_accessibility_name) {
	SpinBox *box = heap_new(SpinBox);
	p_parent->add_child(box);
	box->set_min(0.01);
	box->set_step(0.01);
	box->set_max(1000);
	box->set_accessibility_name(p_accessibility_name);
	_fit_to_text(box->get_line_edit(), 2);
	return box;
}

SpinBox *make_limit_box(double p_low, double p_high, const String &p_accessibility_name, HorizontalAlignment p_alignment) {
	SpinBox *box = heap_new(SpinBox);
	box->set_min(p_low);
	box->set_max(p_high);
	box->set_step(STEP_UNIT);
	box->set_accessibility_name(p_accessibility_name);
	box->get_line_edit()->set_expand_to_text_length_enabled(true);
	box->set_horizontal_alignment(p_alignment);
	return box;
}

LineEdit *make_axis_label_edit(const String &p_accessibility_name, HorizontalAlignment p_alignment) {
	LineEdit *edit = heap_new(LineEdit);
	edit->set_accessibility_name(p_accessibility_name);
	edit->set_expand_to_text_length_enabled(true);
	edit->set_horizontal_alignment(p_alignment);
	return edit;
}

// A field with no box or padding, so that the text stays where the label was.
static LineEdit *_make_bare_field(const Color &p_accent) {
	LineEdit *field = heap_new(LineEdit);
	field->add_theme_color_override(SCENE_NAME(font_color), p_accent);
	field->add_theme_color_override("selection_color", p_accent);
	field->add_theme_color_override("font_selected_color", Color::named("white"));

	Ref<StyleBoxEmpty> bare = heap_new(StyleBoxEmpty);
	bare->set_content_margin_all(0);
	field->add_theme_style_override(CoreStringName(normal), bare);
	for (const char *state : { "focus", "read_only" }) {
		field->add_theme_style_override(state, heap_new(StyleBoxEmpty));
	}
	field->set_flat(true);
	return field;
}

void add_axis_row(BoxContainer *p_row, Control *p_first, Control *p_middle, Control *p_last) {
	p_row->add_child(p_first);
	p_row->add_spacer();
	p_row->add_child(p_middle);
	p_row->add_spacer();
	p_row->add_child(p_last);
}

Surface Surface::add_to(Control *p_parent) {
	Surface surface;
	surface.panel = heap_new(PanelContainer);
	surface.panel->set_clip_contents(true);
	p_parent->add_child(surface.panel);
	surface.panel->set_h_size_flags(Control::SIZE_EXPAND_FILL);

	surface.canvas = heap_new(Control);
	surface.canvas->set_focus_mode(Control::FOCUS_ALL);
	surface.canvas->set_anchors_preset(Control::PRESET_FULL_RECT);
	surface.panel->add_child(surface.canvas);
	return surface;
}

void NameEditor::open(Control *p_canvas, int p_point, const Color &p_accent, const String &p_name) {
	canvas = p_canvas;
	point = p_point;
	field = _make_bare_field(p_accent);
	canvas->add_child(field);
	field->add_theme_constant_override("minimum_character_width", 0);
	field->set_text(p_name);
	field->set_horizontal_alignment(HORIZONTAL_ALIGNMENT_CENTER);
	field->set_expand_to_text_length_enabled(true);
}

void NameEditor::_center(float p_width, float p_top) {
	const float left = name_editor_left(center_x, p_width, canvas->get_size().x, POINT_MARGIN * EDSCALE);
	field->set_position(Vector2(left, p_top));
}

void NameEditor::cover(const Rect2 &p_label, float p_center_x) {
	center_x = p_center_x;
	field->set_size(p_label.size);
	_center(p_label.size.x, p_label.position.y - 1 * EDSCALE);
}

void NameEditor::fit_text() {
	// Shrinking first lets the minimum size follow shorter text.
	field->set_size(Vector2(0, field->get_size().y));
	_center(field->get_minimum_size().x, field->get_position().y);
}

void NameEditor::close() {
	if (field) {
		field->queue_destroy();
		field = nullptr;
	}
	point = -1;
}

Action::Action(const String &p_name, Object *p_target, UndoRedo::MergeMode p_merge) :
		undo_redo(EditorUndoRedoManager::get_singleton()), target(p_target) {
	undo_redo->create_action(p_name, p_merge);
}

void set_button_icons(const Control *p_owner, std::initializer_list<ButtonIcon> p_icons) {
	for (const ButtonIcon &entry : p_icons) {
		entry.button->set_button_icon(p_owner->get_editor_theme_icon(entry.icon));
	}
}

MixControls MixControls::add_to(Control *p_parent) {
	MixControls mix;
	p_parent->add_child(heap_new(Label(TTR("Sync"))));
	mix.sync = heap_new(OptionButton);
	for (const String &mode : { TTR("None"), TTR("Independent"), TTR("Cyclic Mutable"), TTR("Cyclic Constant") }) {
		mix.sync->add_item(mode);
	}
	p_parent->add_child(mix.sync);

	mix.cycle_length = heap_new(SpinBox);
	mix.cycle_length->set_min(0.0);
	mix.cycle_length->set_max(99.0);
	mix.cycle_length->set_step(0.001);
	mix.cycle_length->set_allow_greater(true);
	mix.cycle_length->set_format("%s s");
	mix.cycle_length->set_accessibility_name(TTRC("Cyclic Length"));
	mix.cycle_length->set_tooltip_text(TTR("Cycle length in seconds for cyclic sync. All animations are time-scaled to complete one cycle in this duration."));
	p_parent->add_child(mix.cycle_length);

	add_separator(p_parent);

	p_parent->add_child(heap_new(Label(TTR("Blend"))));
	mix.blend_mode = heap_new(OptionButton);
	p_parent->add_child(mix.blend_mode);
	return mix;
}

void MixControls::set_read_only(bool p_read_only) const {
	sync->set_disabled(p_read_only);
	cycle_length->set_editable(!p_read_only);
	blend_mode->set_disabled(p_read_only);
}

void MixControls::fill_blend_modes(const Control *p_theme_owner) const {
	blend_mode->clear();
	blend_mode->add_icon_item(p_theme_owner->get_editor_theme_icon(CACHED_NAME("TrackContinuous")), TTR("Continuous"), 0);
	blend_mode->add_icon_item(p_theme_owner->get_editor_theme_icon(CACHED_NAME("TrackDiscrete")), TTR("Discrete"), 1);
	blend_mode->add_icon_item(p_theme_owner->get_editor_theme_icon(CACHED_NAME("TrackCapture")), TTR("Capture"), 2);
}

static SpinBox *_add_index_box(Control *p_parent) {
	SpinBox *box = heap_new(SpinBox);
	p_parent->add_child(box);
	box->set_min(0);
	box->set_step(1);
	box->set_allow_greater(false);
	box->set_allow_lesser(false);
	box->set_accessibility_name(TTRC("Blend Point Index"));
	_fit_to_text(box->get_line_edit(), 1);
	box->set_tooltip_text(TTR("Index of the blend point.\nValues outside of the valid range will be clamped to the nearest index."));
	return box;
}

PointRow PointRow::add_to(Control *p_parent) {
	PointRow row;
	row.box = heap_new(HBoxContainer);
	row.box->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	p_parent->add_child(row.box);

	Control *spacer = heap_new(Control);
	spacer->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	row.box->add_child(spacer);

	row.open = heap_new(Button);
	row.box->add_child(row.open);
	row.open->set_text(TTR("Open"));
	row.open->set_tooltip_text(TTR("Open in editor."));
	row.open_separator = add_separator(row.box);

	row.box->add_child(heap_new(Label(TTR("Index"))));
	row.index = _add_index_box(row.box);
	add_separator(row.box);
	row.box->add_child(heap_new(Label(TTR("Position"))));

	row.box->hide();
	row.open->hide();
	row.open_separator->hide();
	return row;
}

SpinBox *PointRow::add_position_box(const String &p_accessibility_name) const {
	SpinBox *position = heap_new(SpinBox);
	box->add_child(position);
	position->set_min(-ABS_MAX);
	position->set_max(ABS_MAX);
	position->set_step(STEP_UNIT);
	position->set_accessibility_name(p_accessibility_name);
	_fit_to_text(position->get_line_edit(), 3);
	return position;
}

void PointRow::show_for(const Ref<AnimationNode> &p_node, bool p_read_only) const {
	const bool openable = AnimationTreeEditor::get_singleton()->can_edit(p_node);
	open->set_visible(openable);
	open_separator->set_visible(openable);
	box->set_visible(!p_read_only);
}

void PointRow::show_index(int p_point, int p_count, bool p_read_only) const {
	index->set_max(p_count - 1);
	index->set_value(p_point);
	index->set_editable(p_count > 1 && !p_read_only);
}

void IndexHint::add_to(Entity *p_owner, CanvasItem *p_canvas) {
	canvas = p_canvas;
	cooldown = heap_new(Timer);
	p_owner->add_child(cooldown);
	cooldown->set_wait_time(1.5);
	cooldown->set_one_shot(true);
}

void IndexHint::focus() {
	cooldown->stop();
	focused = true;
	shown = true;
	canvas->queue_redraw();
}

void IndexHint::blur() {
	focused = false;
	cooldown->start();
}

void IndexHint::flash() {
	cooldown->stop();
	shown = true;
	cooldown->start();
	canvas->queue_redraw();
}

void IndexHint::expire() {
	if (!focused) {
		shown = false;
		canvas->queue_redraw();
	}
}

void AddMenu::add_to(Entity *p_owner) {
	menu = heap_new(PopupMenu);
	p_owner->add_child(menu);

	animations = heap_new(PopupMenu);
	animations->set_auto_translate_mode(Entity::AUTO_TRANSLATE_MODE_DISABLED);
	menu->add_child(animations);

	open_file = heap_new(EditorFileDialog);
	p_owner->add_child(open_file);
	open_file->set_title(TTR("Open Animation Node"));
	open_file->set_file_mode(EditorFileDialog::FILE_MODE_OPEN_FILE);
}

void AddMenu::_list_animations(const AnimationTree *p_tree, const Ref<Texture2D> &p_icon) {
	const LocalVector<StringName> names = p_tree->get_sorted_animation_list();
	if (names.is_empty()) {
		animations->add_item(TTR("No available animations"));
		animations->set_item_disabled(-1, true);
		return;
	}
	for (const StringName &name : names) {
		animations->add_icon_item(p_icon, name);
		listed_animations.push_back(name);
	}
}

void AddMenu::_list_node_types() {
	LocalVector<StringName> types;
	ClassRegistry::get_inheriters_from_class(CACHED_NAME("AnimationRootNode"), types);
	types.sort_custom<StringName::AlphCompare>();

	for (const StringName &type : types) {
		const String label = String(type).replace_first("AnimationNode", "");
		// Animations have their own submenu, and a state machine owns its start and end.
		if (label == "Animation" || label == "StartState" || label == "EndState") {
			continue;
		}
		const int id = menu->get_item_count();
		menu->add_item(vformat(TTR("Add %s"), label), id);
		menu->set_item_metadata(id, type);
	}
}

void AddMenu::popup(const AnimationTree *p_tree, const Ref<Texture2D> &p_animation_icon, const Point2 &p_position) {
	menu->clear(false);
	animations->clear();
	listed_animations.clear();

	menu->add_submenu_entity_item(TTR("Add Animation"), animations);
	_list_animations(p_tree, p_animation_icon);
	_list_node_types();

	const Ref<AnimationNode> clipboard = EditorSettings::get_singleton()->get_resource_clipboard();
	if (clipboard.is_valid()) {
		menu->add_separator();
		menu->add_item(TTR("Paste"), MENU_PASTE);
	}
	menu->add_separator();
	menu->add_item(TTR("Load..."), MENU_LOAD_FILE);

	menu->set_position(p_position);
	menu->reset_size();
	menu->popup();
}

void AddMenu::load_file(const String &p_path) {
	loaded_file = ResourceLoader::load(p_path);
	if (loaded_file.is_null()) {
		EditorNode::get_singleton()->show_warning(TTR("This type of node can't be used. Only animation nodes are allowed."));
	}
}

void AddMenu::_popup_file_dialog() {
	open_file->clear_filters();
	List<String> extensions;
	ResourceLoader::get_recognized_extensions_for_type("AnimationRootNode", &extensions);
	for (const String &extension : extensions) {
		open_file->add_filter("*." + extension);
	}
	open_file->popup_file_dialog();
}

Ref<AnimationRootNode> AddMenu::take_node_for(int p_choice) {
	Ref<AnimationRootNode> node;
	if (p_choice == MENU_LOAD_FILE) {
		_popup_file_dialog();
		return node;
	}

	if (p_choice == MENU_LOAD_FILE_CONFIRM) {
		node = loaded_file;
		loaded_file.unref();
	} else if (p_choice == MENU_PASTE) {
		node = EditorSettings::get_singleton()->get_resource_clipboard();
	} else {
		const String type = menu->get_item_metadata(p_choice);
		Object *obj = ClassRegistry::instantiate(type);
		RETURN_VALUE_IF_NULL(obj, node);
		AnimationNode *an = Object::cast_to<AnimationNode>(obj);
		RETURN_VALUE_IF_NULL(an, node);
		node = Ref<AnimationNode>(an);
	}

	if (node.is_null()) {
		EditorNode::get_singleton()->show_warning(TTR("This type of node can't be used. Only root nodes are allowed."));
	}
	return node;
}

} // namespace BlendSpaceEditing
