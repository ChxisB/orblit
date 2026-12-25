/**************************************************************************/
/*  sprite_frames_editor_sheet_build.cpp                                  */

#include "core/object/callable_mp.h"
#include "editor/scene/sprite_frames_editor_plugin.h"
#include "editor/widgets/editor_file_dialog.h"
#include "scene/ui/center_container.h"
#include "scene/ui/margin_container.h"
#include "scene/ui/option_button.h"
#include "scene/ui/panel_container.h"

namespace SpriteSheetBuild {

Button *sheet_zoom_button(Entity *parent, const char *tooltip, const Callable &on_pressed) {
	Button *button = heap_new(Button);
	button->set_theme_type_variation(SCENE_NAME(FlatButton));
	button->set_focus_mode(Control::FOCUS_ACCESSIBILITY);
	button->set_tooltip_text(tooltip);
	button->connect(SCENE_NAME(pressed), on_pressed);
	parent->add_child(button);
	return button;
}

Button *sheet_text_button(Entity *parent, const char *text, const Callable &on_pressed) {
	Button *button = heap_new(Button);
	button->set_text(text);
	button->connect(SCENE_NAME(pressed), on_pressed);
	parent->add_child(button);
	return button;
}

SpinBox *sheet_spin(double minimum, const char *accessibility_name, const Callable &on_changed) {
	SpinBox *spin = heap_new(SpinBox);
	spin->set_min(minimum);
	spin->set_step(1);
	spin->set_select_all_on_focus(true);
	spin->set_accessibility_name(accessibility_name);
	spin->connect(SCENE_NAME(value_changed), on_changed);
	return spin;
}

SpinBox *sheet_pixel_spin(double minimum, const char *accessibility_name, const Callable &on_changed) {
	SpinBox *spin = sheet_spin(minimum, accessibility_name, on_changed);
	spin->set_format("%s px");
	return spin;
}

// Adds a row with a caption on the left and `control` on the right.
void add_caption_row(VBoxContainer *column, const char *caption, Control *control, bool caption_on_top) {
	HBoxContainer *row = heap_new(HBoxContainer);
	row->set_h_size_flags(Control::SIZE_EXPAND_FILL);

	Label *label = heap_new(Label(caption));
	label->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	if (caption_on_top) {
		label->set_v_size_flags(Control::SIZE_SHRINK_BEGIN);
	}
	row->add_child(label);
	row->add_child(control);
	column->add_child(row);
}

VBoxContainer *stack_of(SpinBox *first, SpinBox *second) {
	VBoxContainer *stack = heap_new(VBoxContainer);
	stack->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	stack->add_child(first);
	stack->add_child(second);
	return stack;
}

} // namespace SpriteSheetBuild

using namespace SpriteSheetBuild;

void SpriteFramesEditor::_build_sheet_dialog() {
	sheet.dialog = heap_new(ConfirmationDialog);
	sheet.dialog->set_flag(Window::FLAG_MAXIMIZE_DISABLED, false);
	add_child(sheet.dialog);
	sheet.dialog->set_title(TTRC("Select Frames"));
	sheet.dialog->connect(SCENE_NAME(confirmed), member_callable(this, &SpriteFramesEditor::_sheet_add_frames));

	HBoxContainer *content = heap_new(HBoxContainer);
	sheet.dialog->add_child(content);
	content->set_h_size_flags(SIZE_EXPAND_FILL);
	content->set_v_size_flags(SIZE_EXPAND_FILL);

	VBoxContainer *view = heap_new(VBoxContainer);
	content->add_child(view);
	view->set_h_size_flags(SIZE_EXPAND_FILL);
	view->set_v_size_flags(SIZE_EXPAND_FILL);
	_build_sheet_toolbar(view);
	_build_sheet_view(view);
	_build_sheet_settings(content);

	sheet.picker = heap_new(EditorFileDialog);
	sheet.picker->set_title(TTRC("Create Frames from Sprite Sheet"));
	sheet.picker->set_file_mode(EditorFileDialog::FILE_MODE_OPEN_FILE);
	add_child(sheet.picker);
	// Deferred so the file dialog is hidden when the sheet dialog opens.
	// Otherwise a maximizable sheet dialog complains that it already has an exclusive child window.
	sheet.picker->connect("file_selected", member_callable(this, &SpriteFramesEditor::_prepare_sprite_sheet), CONNECT_DEFERRED);
}

void SpriteFramesEditor::_build_sheet_toolbar(VBoxContainer *column) {
	using SpriteSheetRules::FrameOrder;

	HBoxContainer *bar = heap_new(HBoxContainer);
	bar->add_child(heap_new(Label(TTRC("Frame Order"))));

	sheet.order = heap_new(OptionButton);
	const auto add_order = [this](const char *label, FrameOrder order) {
		sheet.order->add_item(label, int(order));
	};
	add_order(TTRC("As Selected"), FrameOrder::AS_SELECTED);
	sheet.order->add_separator(TTRC("By Row"));
	add_order(TTRC("Left to Right, Top to Bottom"), FrameOrder::ROW_LEFT_RIGHT_TOP_BOTTOM);
	add_order(TTRC("Left to Right, Bottom to Top"), FrameOrder::ROW_LEFT_RIGHT_BOTTOM_TOP);
	add_order(TTRC("Right to Left, Top to Bottom"), FrameOrder::ROW_RIGHT_LEFT_TOP_BOTTOM);
	add_order(TTRC("Right to Left, Bottom to Top"), FrameOrder::ROW_RIGHT_LEFT_BOTTOM_TOP);
	sheet.order->add_separator(TTRC("By Column"));
	add_order(TTRC("Top to Bottom, Left to Right"), FrameOrder::COLUMN_TOP_BOTTOM_LEFT_RIGHT);
	add_order(TTRC("Top to Bottom, Right to Left"), FrameOrder::COLUMN_TOP_BOTTOM_RIGHT_LEFT);
	add_order(TTRC("Bottom to Top, Left to Right"), FrameOrder::COLUMN_BOTTOM_TOP_LEFT_RIGHT);
	add_order(TTRC("Bottom to Top, Right to Left"), FrameOrder::COLUMN_BOTTOM_TOP_RIGHT_LEFT);
	sheet.order->connect(SCENE_NAME(item_selected), member_callable(this, &SpriteFramesEditor::_sheet_order_selected));
	bar->add_child(sheet.order);

	sheet_text_button(bar, TTRC("Select All"), member_callable(this, &SpriteFramesEditor::_sheet_select_all_frames));
	sheet_text_button(bar, TTRC("Select None"), member_callable(this, &SpriteFramesEditor::_sheet_clear_all_frames));
	bar->add_spacer();

	sheet.toggle_settings = heap_new(Button);
	sheet.toggle_settings->set_h_size_flags(SIZE_SHRINK_END);
	sheet.toggle_settings->set_theme_type_variation(SCENE_NAME(FlatButton));
	sheet.toggle_settings->set_tooltip_text(TTRC("Toggle Settings Panel"));
	sheet.toggle_settings->connect(SCENE_NAME(pressed), member_callable(this, &SpriteFramesEditor::_toggle_show_settings));
	bar->add_child(sheet.toggle_settings);

	column->add_child(bar);
}

void SpriteFramesEditor::_build_sheet_view(VBoxContainer *column) {
	PanelContainer *panel = heap_new(PanelContainer);
	panel->set_h_size_flags(SIZE_EXPAND_FILL);
	panel->set_v_size_flags(SIZE_EXPAND_FILL);
	column->add_child(panel);

	sheet.preview = heap_new(TextureRect);
	sheet.preview->set_expand_mode(TextureRect::EXPAND_IGNORE_SIZE);
	sheet.preview->set_texture_filter(TEXTURE_FILTER_NEAREST_WITH_MIPMAPS);
	sheet.preview->set_mouse_filter(MOUSE_FILTER_PASS);
	sheet.preview->connect(SCENE_NAME(draw), member_callable(this, &SpriteFramesEditor::_sheet_preview_draw));
	sheet.preview->connect(SCENE_NAME(gui_input), member_callable(this, &SpriteFramesEditor::_sheet_preview_input));

	sheet.scroll = heap_new(ScrollContainer);
	sheet.scroll->connect(SCENE_NAME(gui_input), member_callable(this, &SpriteFramesEditor::_sheet_scroll_input));
	panel->add_child(sheet.scroll);

	CenterContainer *centered = heap_new(CenterContainer);
	centered->add_child(sheet.preview);
	centered->set_h_size_flags(SIZE_EXPAND_FILL);
	centered->set_v_size_flags(SIZE_EXPAND_FILL);
	sheet.scroll->add_child(centered);

	MarginContainer *zoom_margin = heap_new(MarginContainer);
	panel->add_child(zoom_margin);
	zoom_margin->set_h_size_flags(SIZE_SHRINK_BEGIN);
	zoom_margin->set_v_size_flags(SIZE_SHRINK_BEGIN);
	zoom_margin->add_theme_constant_override("margin_top", 4);
	zoom_margin->add_theme_constant_override("margin_left", 4);

	HBoxContainer *zoom_row = heap_new(HBoxContainer);
	zoom_margin->add_child(zoom_row);
	sheet.zoom_out = sheet_zoom_button(zoom_row, TTRC("Zoom Out"), member_callable(this, &SpriteFramesEditor::_sheet_zoom_out));
	sheet.zoom_reset = sheet_zoom_button(zoom_row, TTRC("Zoom Reset"), member_callable(this, &SpriteFramesEditor::_sheet_zoom_reset));
	sheet.zoom_in = sheet_zoom_button(zoom_row, TTRC("Zoom In"), member_callable(this, &SpriteFramesEditor::_sheet_zoom_in));
	sheet.zoom_fit = sheet_zoom_button(zoom_row, TTRC("Zoom to Fit"), member_callable(this, &SpriteFramesEditor::_sheet_zoom_fit));
}

void SpriteFramesEditor::_build_sheet_settings(HBoxContainer *row) {
	sheet.settings = heap_new(VBoxContainer);
	sheet.settings->set_v_size_flags(SIZE_EXPAND_FILL);
	_build_sheet_spins(sheet.settings);
	sheet_text_button(sheet.settings, TTRC("Auto Slice"), member_callable(this, &SpriteFramesEditor::_auto_slice_sprite_sheet));
	row->add_child(sheet.settings);
}

void SpriteFramesEditor::_build_sheet_spins(VBoxContainer *column) {
	const Callable on_count = member_callable(this, &SpriteFramesEditor::_sheet_spin_changed).bind(PARAM_FRAME_COUNT);
	const Callable on_size = member_callable(this, &SpriteFramesEditor::_sheet_spin_changed).bind(PARAM_SIZE);
	const Callable on_either = member_callable(this, &SpriteFramesEditor::_sheet_spin_changed).bind(PARAM_USE_CURRENT);

	sheet.columns = sheet_spin(1, TTRC("Horizontal"), on_count);
	sheet.columns->set_h_size_flags(SIZE_EXPAND_FILL);
	sheet.columns->set_max(128);
	add_caption_row(column, TTRC("Horizontal"), sheet.columns, false);

	sheet.rows = sheet_spin(1, TTRC("Vertical"), on_count);
	sheet.rows->set_h_size_flags(SIZE_EXPAND_FILL);
	sheet.rows->set_max(128);
	add_caption_row(column, TTRC("Vertical"), sheet.rows, false);

	sheet.size_x = sheet_pixel_spin(1, TTRC("X Size"), on_size);
	sheet.size_y = sheet_pixel_spin(1, TTRC("Y Size"), on_size);
	sheet.size_x->set_h_size_flags(SIZE_EXPAND_FILL);
	sheet.size_y->set_h_size_flags(SIZE_EXPAND_FILL);
	add_caption_row(column, TTRC("Size"), stack_of(sheet.size_x, sheet.size_y), true);

	sheet.separation_x = sheet_pixel_spin(0, TTRC("X Separation"), on_either);
	sheet.separation_y = sheet_pixel_spin(0, TTRC("Y Separation"), on_either);
	add_caption_row(column, TTRC("Separation"), stack_of(sheet.separation_x, sheet.separation_y), true);

	sheet.offset_x = sheet_pixel_spin(0, TTRC("X Offset"), on_either);
	sheet.offset_y = sheet_pixel_spin(0, TTRC("Y Offset"), on_either);
	add_caption_row(column, TTRC("Offset"), stack_of(sheet.offset_x, sheet.offset_y), true);
}
