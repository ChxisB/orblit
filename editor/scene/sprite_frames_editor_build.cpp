/**************************************************************************/
/*  sprite_frames_editor_build.cpp                                        */

#include "core/object/callable_mp.h"
#include "core/os/keyboard.h"
#include "editor/scene/sprite_frames_editor_plugin.h"
#include "editor/settings/editor_command_palette.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_scale.h"
#include "editor/widgets/editor_file_dialog.h"
#include "scene/ui/flow_container.h"
#include "scene/ui/separator.h"
#include "scene/ui/split_container.h"

namespace SpriteFramesBuild {

struct ShortcutSpec {
	Button *button;
	const char *path;
	const char *label;
	Key key;
};

Button *toolbar_button(Entity *parent, const char *accessibility_name, const Callable &on_pressed) {
	Button *button = heap_new(Button);
	button->set_theme_type_variation(SCENE_NAME(FlatButton));
	if (accessibility_name) {
		button->set_accessibility_name(accessibility_name);
	}
	parent->add_child(button);
	if (on_pressed.is_valid()) {
		button->connect(SCENE_NAME(pressed), on_pressed);
	}
	return button;
}

Button *frame_zoom_button(Entity *parent, const char *tooltip, const Callable &on_pressed) {
	Button *button = heap_new(Button);
	button->set_flat(true);
	button->set_tooltip_text(tooltip);
	button->connect(SCENE_NAME(pressed), on_pressed);
	parent->add_child(button);
	return button;
}

template <size_t N>
void bind_shortcuts(const ShortcutSpec (&specs)[N], Control *context) {
	for (const ShortcutSpec &spec : specs) {
		if (context) {
			spec.button->set_shortcut_context(context);
		}
		spec.button->set_shortcut(ED_SHORTCUT(spec.path, spec.label, spec.key));
	}
}

} // namespace SpriteFramesBuild

using namespace SpriteFramesBuild;

void SpriteFramesEditor::_build_animation_column(HSplitContainer *split) {
	VBoxContainer *column = heap_new(VBoxContainer);
	split->add_child(column);
	column->set_custom_minimum_size(Size2(150 * EDSCALE, 0));

	VBoxContainer *content = heap_new(VBoxContainer);
	column->add_margin_child(TTRC("Animations:"), content, true);
	content->set_v_size_flags(SIZE_EXPAND_FILL);

	HBoxContainer *buttons = heap_new(HBoxContainer);
	content->add_child(buttons);
	_build_animation_buttons(buttons);
	_build_animation_list(content);
}

void SpriteFramesEditor::_build_animation_buttons(HBoxContainer *row) {
	anim_tools.add = toolbar_button(row, TTRC("Add Animation"), member_callable(this, &SpriteFramesEditor::_animation_add));
	anim_tools.duplicate = toolbar_button(row, TTRC("Duplicate Animation"), member_callable(this, &SpriteFramesEditor::_animation_duplicate));
	anim_tools.duplicate->set_visible(false);
	anim_tools.cut = toolbar_button(row, TTRC("Cut Animation"), member_callable(this, &SpriteFramesEditor::_animation_cut));
	anim_tools.copy = toolbar_button(row, TTRC("Copy Animation"), member_callable(this, &SpriteFramesEditor::_animation_copy));
	anim_tools.paste = toolbar_button(row, TTRC("Paste Animation"), member_callable(this, &SpriteFramesEditor::_animation_paste));
	anim_tools.remove = toolbar_button(row, TTRC("Delete Animation"), member_callable(this, &SpriteFramesEditor::_animation_remove));
	anim_tools.remove->set_disabled(true);

	playback.autoplay_container = heap_new(HBoxContainer);
	row->add_child(playback.autoplay_container);
	playback.autoplay_container->add_child(heap_new(VSeparator));
	playback.autoplay = toolbar_button(playback.autoplay_container, nullptr, member_callable(this, &SpriteFramesEditor::_autoplay_pressed));
	playback.autoplay->set_tooltip_text(TTRC("Autoplay on Load"));
	playback.autoplay->set_toggle_mode(true);

	row->add_child(heap_new(VSeparator));
	anim_tools.loop = toolbar_button(row, nullptr, member_callable(this, &SpriteFramesEditor::_animation_loop_pressed));
	anim_tools.loop->set_toggle_mode(true);
	anim_tools.loop->set_tooltip_text(TTRC("Animation Looping"));

	anim_tools.speed = heap_new(SpinBox);
	anim_tools.speed->set_format(TTR("%s FPS"));
	anim_tools.speed->set_min(0);
	anim_tools.speed->set_max(120);
	anim_tools.speed->set_step(0.01);
	anim_tools.speed->set_custom_arrow_step(1);
	anim_tools.speed->set_tooltip_text(TTRC("Animation Speed"));
	anim_tools.speed->get_line_edit()->set_expand_to_text_length_enabled(true);
	anim_tools.speed->get_line_edit()->connect(SCENE_NAME(resized), member_callable(this, &SpriteFramesEditor::_animation_speed_resized));
	anim_tools.speed->connect(SCENE_NAME(value_changed), member_callable(this, &SpriteFramesEditor::_animation_speed_changed));
	row->add_child(anim_tools.speed);
}

void SpriteFramesEditor::_build_animation_list(VBoxContainer *column) {
	anim_tools.search = heap_new(LineEdit);
	column->add_child(anim_tools.search);
	anim_tools.search->set_h_size_flags(SIZE_EXPAND_FILL);
	anim_tools.search->set_placeholder(TTRC("Filter Animations"));
	anim_tools.search->set_clear_button_enabled(true);
	anim_tools.search->connect(SCENE_NAME(text_changed), member_callable(this, &SpriteFramesEditor::_animation_search_text_changed));

	anim_tools.list = heap_new(Tree);
	column->add_child(anim_tools.list);
	anim_tools.list->set_v_size_flags(SIZE_EXPAND_FILL);
	anim_tools.list->set_hide_root(true);
	anim_tools.list->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	anim_tools.list->set_theme_type_variation("TreeSecondary");
	anim_tools.list->set_allow_reselect(true);
	// The cell_selected signal arrives before the speed box loses focus and applies its change, so it is deferred.
	anim_tools.list->connect("cell_selected", member_callable(this, &SpriteFramesEditor::_animation_selected), CONNECT_DEFERRED);
	anim_tools.list->connect("item_edited", member_callable(this, &SpriteFramesEditor::_animation_name_edited));
}

void SpriteFramesEditor::_build_frame_column(HSplitContainer *split) {
	missing_anim_label = heap_new(Label);
	missing_anim_label->hide();
	missing_anim_label->set_text(TTRC("This resource does not have any animations."));
	missing_anim_label->set_focus_mode(FOCUS_ACCESSIBILITY);
	missing_anim_label->set_vertical_alignment(VERTICAL_ALIGNMENT_CENTER);
	missing_anim_label->set_horizontal_alignment(HORIZONTAL_ALIGNMENT_CENTER);
	missing_anim_label->set_v_size_flags(SIZE_EXPAND_FILL);
	missing_anim_label->set_h_size_flags(SIZE_EXPAND_FILL);
	split->add_child(missing_anim_label);

	anim_frames_vb = heap_new(VBoxContainer);
	split->add_child(anim_frames_vb);
	anim_frames_vb->set_h_size_flags(SIZE_EXPAND_FILL);
	anim_frames_vb->hide();

	VBoxContainer *content = heap_new(VBoxContainer);
	anim_frames_vb->add_margin_child(TTRC("Animation Frames:"), content, true);

	HFlowContainer *toolbar = heap_new(HFlowContainer);
	content->add_child(toolbar);
	_build_playback_buttons(toolbar);
	_build_frame_buttons(toolbar);
	_build_frame_duration(toolbar);

	Control *spacer = heap_new(Control);
	spacer->set_mouse_filter(MOUSE_FILTER_PASS);
	spacer->set_h_size_flags(SIZE_EXPAND_FILL);
	toolbar->add_child(spacer);

	_build_frame_zoom_buttons(toolbar);
	_build_frame_list(content);
}

void SpriteFramesEditor::_build_playback_buttons(HFlowContainer *row) {
	playback.container = heap_new(HBoxContainer);
	playback.container->set_layout_direction(LAYOUT_DIRECTION_LTR);
	row->add_child(playback.container);

	playback.play_bw_from = toolbar_button(playback.container, nullptr, member_callable(this, &SpriteFramesEditor::_play_bw_from_pressed));
	playback.play_bw = toolbar_button(playback.container, nullptr, member_callable(this, &SpriteFramesEditor::_play_bw_pressed));
	playback.stop = toolbar_button(playback.container, nullptr, member_callable(this, &SpriteFramesEditor::_stop_pressed));
	playback.play = toolbar_button(playback.container, nullptr, member_callable(this, &SpriteFramesEditor::_play_pressed));
	playback.play_from = toolbar_button(playback.container, nullptr, member_callable(this, &SpriteFramesEditor::_play_from_pressed));

	row->add_child(heap_new(VSeparator));
}

void SpriteFramesEditor::_build_frame_buttons(HFlowContainer *row) {
	HBoxContainer *actions = heap_new(HBoxContainer);
	row->add_child(actions);

	frame_tools.load = toolbar_button(actions, TTRC("Load"), member_callable(this, &SpriteFramesEditor::_load_pressed));
	frame_tools.load_sheet = toolbar_button(actions, TTRC("Load Sheet"), member_callable(this, &SpriteFramesEditor::_open_sprite_sheet));
	actions->add_child(heap_new(VSeparator));
	frame_tools.copy = toolbar_button(actions, TTRC("Copy"), member_callable(this, &SpriteFramesEditor::_copy_pressed));
	frame_tools.paste = toolbar_button(actions, TTRC("Paste"), member_callable(this, &SpriteFramesEditor::_paste_pressed));
	actions->add_child(heap_new(VSeparator));
	frame_tools.empty_before = toolbar_button(actions, TTRC("Empty Before"), member_callable(this, &SpriteFramesEditor::_empty_pressed));
	frame_tools.empty_after = toolbar_button(actions, TTRC("Empty After"), member_callable(this, &SpriteFramesEditor::_empty2_pressed));
	actions->add_child(heap_new(VSeparator));
	frame_tools.move_up = toolbar_button(actions, TTRC("Move Up"), member_callable(this, &SpriteFramesEditor::_up_pressed));
	frame_tools.move_down = toolbar_button(actions, TTRC("Move Down"), member_callable(this, &SpriteFramesEditor::_down_pressed));
	frame_tools.remove = toolbar_button(actions, TTRC("Delete Frame"), member_callable(this, &SpriteFramesEditor::_delete_pressed));
	actions->add_child(heap_new(VSeparator));
}

void SpriteFramesEditor::_build_frame_duration(HFlowContainer *row) {
	HBoxContainer *box = heap_new(HBoxContainer);
	row->add_child(box);

	box->add_child(heap_new(Label(TTRC("Frame Duration:"))));

	frame_tools.duration = heap_new(SpinBox);
	frame_tools.duration->set_format(U"×%s");
	frame_tools.duration->set_min(SPRITE_FRAME_MINIMUM_DURATION); // Zero would divide by zero in playback.
	frame_tools.duration->set_max(10);
	frame_tools.duration->set_step(0.01);
	frame_tools.duration->set_custom_arrow_step(0.1);
	frame_tools.duration->set_allow_lesser(false);
	frame_tools.duration->set_allow_greater(true);
	frame_tools.duration->set_accessibility_name(TTRC("Frame Duration:"));
	frame_tools.duration->connect(SCENE_NAME(value_changed), member_callable(this, &SpriteFramesEditor::_frame_duration_changed));
	box->add_child(frame_tools.duration);
}

void SpriteFramesEditor::_build_frame_zoom_buttons(HFlowContainer *row) {
	HBoxContainer *box = heap_new(HBoxContainer);
	row->add_child(box);

	frame_tools.zoom_out = frame_zoom_button(box, TTRC("Zoom Out"), member_callable(this, &SpriteFramesEditor::_zoom_out));
	frame_tools.zoom_reset = frame_zoom_button(box, TTRC("Zoom Reset"), member_callable(this, &SpriteFramesEditor::_zoom_reset));
	frame_tools.zoom_in = frame_zoom_button(box, TTRC("Zoom In"), member_callable(this, &SpriteFramesEditor::_zoom_in));
}

void SpriteFramesEditor::_build_frame_list(VBoxContainer *column) {
	file = heap_new(EditorFileDialog);
	file->connect("files_selected", member_callable(this, &SpriteFramesEditor::_file_load_request).bind(-1));
	add_child(file);

	ItemList *list = heap_new(ItemList);
	frame_tools.list = list;
	list->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	list->set_v_size_flags(SIZE_EXPAND_FILL);
	list->set_icon_mode(ItemList::ICON_MODE_TOP);
	list->set_texture_filter(TEXTURE_FILTER_NEAREST_WITH_MIPMAPS);
	list->set_select_mode(ItemList::SELECT_MULTI);
	list->set_theme_type_variation("ItemListSecondary");
	list->set_max_columns(0);
	list->set_max_text_lines(2);
	SET_DRAG_FORWARDING_GCD(list, SpriteFramesEditor);
	list->connect(SCENE_NAME(gui_input), member_callable(this, &SpriteFramesEditor::_frame_list_gui_input));
	// The selection signal arrives before the duration box loses focus and applies its change, so it is deferred.
	list->connect("multi_selected", member_callable(this, &SpriteFramesEditor::_frame_list_item_selected), CONNECT_DEFERRED);
	column->add_child(list);
}

void SpriteFramesEditor::_build_dialogs() {
	dialog = heap_new(AcceptDialog);
	dialog->set_flag(Window::FLAG_RESIZE_DISABLED, true);
	add_child(dialog);

	delete_dialog = heap_new(ConfirmationDialog);
	delete_dialog->set_flag(Window::FLAG_RESIZE_DISABLED, true);
	add_child(delete_dialog);
	delete_dialog->connect(SCENE_NAME(confirmed), member_callable(this, &SpriteFramesEditor::_animation_remove_confirmed));
}

void SpriteFramesEditor::_assign_animation_shortcuts() {
	const ShortcutSpec specs[] = {
		{ anim_tools.add, "sprite_frames/new_animation", TTRC("Add Animation"), KeyModifierMask::CMD_OR_CTRL | Key::N },
		{ anim_tools.duplicate, "sprite_frames/duplicate_animation", TTRC("Duplicate Animation"), KeyModifierMask::CMD_OR_CTRL | Key::D },
		{ anim_tools.cut, "sprite_frames/cut_animation", TTRC("Cut Animation"), KeyModifierMask::CMD_OR_CTRL | Key::X },
		{ anim_tools.copy, "sprite_frames/copy_animation", TTRC("Copy Animation"), KeyModifierMask::CMD_OR_CTRL | Key::C },
		{ anim_tools.paste, "sprite_frames/paste_animation", TTRC("Paste Animation"), KeyModifierMask::CMD_OR_CTRL | Key::V },
		{ anim_tools.remove, "sprite_frames/delete_animation", TTRC("Delete Animation"), Key::KEY_DELETE },
	};
	bind_shortcuts(specs, anim_tools.list);
}

void SpriteFramesEditor::_assign_frame_shortcuts() {
	// The playback keys work anywhere in the dock.
	const ShortcutSpec playback_specs[] = {
		{ playback.play_bw_from, "sprite_frames/play_animation_backwards", TTRC("Play Animation Backwards"), Key::A },
		{ playback.play_bw, "sprite_frames/play_animation_from_end", TTRC("Play Animation Backwards from End"), KeyModifierMask::SHIFT + Key::A },
		{ playback.stop, "sprite_frames/stop_animation", TTRC("Pause/Stop Animation"), Key::S },
		{ playback.play, "sprite_frames/play_animation_from_start", TTRC("Play Animation from Start"), KeyModifierMask::SHIFT + Key::D },
		{ playback.play_from, "sprite_frames/play_animation", TTRC("Play Animation"), Key::D },
	};
	bind_shortcuts(playback_specs, nullptr);

	const ShortcutSpec frame_specs[] = {
		{ frame_tools.load, "sprite_frames/load_from_file", TTRC("Add Frame from File"), KeyModifierMask::CMD_OR_CTRL | Key::O },
		{ frame_tools.load_sheet, "sprite_frames/load_from_sheet", TTRC("Add Frames from Sprite Sheet"), KeyModifierMask::CMD_OR_CTRL | KeyModifierMask::SHIFT | Key::O },
		{ frame_tools.remove, "sprite_frames/delete", TTRC("Delete Frame"), Key::KEY_DELETE },
		{ frame_tools.copy, "sprite_frames/copy", TTRC("Copy Frame(s)"), KeyModifierMask::CMD_OR_CTRL | Key::C },
		{ frame_tools.paste, "sprite_frames/paste", TTRC("Paste Frame(s)"), KeyModifierMask::CMD_OR_CTRL | Key::V },
		{ frame_tools.empty_before, "sprite_frames/empty_before", TTRC("Insert Empty (Before Selected)"), KeyModifierMask::ALT | Key::LEFT },
		{ frame_tools.empty_after, "sprite_frames/empty_after", TTRC("Insert Empty (After Selected)"), KeyModifierMask::ALT | Key::RIGHT },
		{ frame_tools.move_up, "sprite_frames/move_left", TTRC("Move Frame Left"), KeyModifierMask::CMD_OR_CTRL | Key::LEFT },
		{ frame_tools.move_down, "sprite_frames/move_right", TTRC("Move Frame Right"), KeyModifierMask::CMD_OR_CTRL | Key::RIGHT },
	};
	bind_shortcuts(frame_specs, frame_tools.list);

	frame_tools.zoom_out->set_shortcut_context(frame_tools.list);
	frame_tools.zoom_out->set_shortcut(ED_SHORTCUT_ARRAY("sprite_frames/zoom_out", TTRC("Zoom Out"),
			{ int32_t(KeyModifierMask::CMD_OR_CTRL | Key::MINUS), int32_t(KeyModifierMask::CMD_OR_CTRL | Key::KP_SUBTRACT) }));
	frame_tools.zoom_in->set_shortcut_context(frame_tools.list);
	frame_tools.zoom_in->set_shortcut(ED_SHORTCUT_ARRAY("sprite_frames/zoom_in", TTRC("Zoom In"),
			{ int32_t(KeyModifierMask::CMD_OR_CTRL | Key::EQUAL), int32_t(KeyModifierMask::CMD_OR_CTRL | Key::KP_ADD) }));
}

void SpriteFramesEditor::_init_zoom_limits() {
	// Editor scales below 100% must not shrink thumbnails, which would blur pixel art.
	const float scale = MAX(1.0f, EDSCALE);
	thumbnail_default_size = 96 * scale;
	// The default size is already scaled, so thumbnail zoom counts from 1.
	thumbnail_zoom = { 1.0f, 0.1f, 8.0f };
	sheet_zoom = { scale, 0.01f * scale, 128.0f * scale };
	_zoom_reset();
}

SpriteFramesEditor::SpriteFramesEditor() {
	set_global(false);
	set_name(TTRC("SpriteFrames"));
	set_transient(true);
	set_icon_name("SpriteFrames");
	set_default_slot(EditorDock::DOCK_SLOT_BOTTOM);
	set_dock_shortcut(ED_SHORTCUT_AND_COMMAND("bottom_panels/toggle_sprite_frames_bottom_panel", TTRC("Open SpriteFrames Dock")));
	set_available_layouts(EditorDock::DOCK_LAYOUT_HORIZONTAL | EditorDock::DOCK_LAYOUT_FLOATING);
	edited_anim = SCENE_NAME(default_);

	HSplitContainer *main_split = heap_new(HSplitContainer);
	add_child(main_split);
	_build_animation_column(main_split);
	_build_frame_column(main_split);
	_build_dialogs();
	_build_sheet_dialog();
	_assign_animation_shortcuts();
	_assign_frame_shortcuts();
	_init_zoom_limits();

	// The offset keeps the filter box wide by default while it can still shrink, which a minimum size would prevent.
	main_split->set_split_offset(56 * EDSCALE);
}
