/**************************************************************************/
/*  animation_player_layout.cpp                                           */

#include "core/object/callable_mp.h"
#include "editor/animation/animation_player_editor_plugin.h"
#include "editor/animation/animation_starters.h"
#include "editor/settings/editor_command_palette.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_scale.h"
#include "editor/widgets/editor_board.h"
#include "editor/widgets/editor_file_dialog.h"
#include "scene/stage/window.h"
#include "scene/ui/label.h"
#include "scene/ui/option_button.h"
#include "systems/rendering/rendering_system.h"

namespace {

struct LayoutToolItem {
	const char *shortcut_id;
	const char *text;
	int tool;
	bool divider_before;
};

enum class LayoutOnionKind {
	HEADING,
	CHECK,
	RADIO,
	DIVIDER,
};

struct LayoutOnionItem {
	LayoutOnionKind kind;
	const char *text;
	int id;
	bool checked;
};

struct LayoutMoreItem {
	Button **target;
	const char *text;
};

Button *layout_make_flat_button(HBoxContainer *in_row) {
	Button *button = heap_new(Button);
	button->set_theme_type_variation(SCENE_NAME(FlatButton));
	in_row->add_child(button);
	return button;
}

Label *layout_make_label(HBoxContainer *in_row, const String &in_text, const char *in_variation) {
	Label *label = heap_new(Label(in_text));
	label->set_theme_type_variation(in_variation);
	in_row->add_child(label);
	return label;
}

// The layers are drawn from the capture, tinted by direction. Where the capture matches the
// background it is cut out, and with differences only so is everything the present scene shares.
const char *layout_onion_shader_code = R"(
shader_type canvas_item;

uniform sampler2D now_frame;
uniform bool only_changes;
uniform vec4 backdrop;
uniform vec4 tint;

// Zero for equal colors, rising to one as they part.
float color_gap(vec4 a, vec4 b) {
	return smoothstep(0.0, 0.005, length(a.rgb - b.rgb) / sqrt(3.0));
}

void fragment() {
	vec4 layer = texture(TEXTURE, UV);
	float opaque = color_gap(layer, backdrop);
	float changed = 1.0;
	if (only_changes) {
		// The live view comes upside down from its render target, so it is flipped here.
		// Handling the flips where the textures are made would simplify this.
		vec4 now = texture(now_frame, vec2(UV.x, 1.0 - UV.y));
		changed = 1.0 - color_gap(now, backdrop);
	}
	COLOR = vec4(layer.rgb * tint.rgb, opaque * changed);
}
)";

} //namespace

void AnimationPlayerEditor::_build_dock_properties() {
	set_focus_mode(FOCUS_ALL);
	set_shortcut_input_enabled(true);

	set_name(TTRC("Animation"));
	set_icon_name("Animation");
	set_default_slot(EditorDock::DOCK_SLOT_BOTTOM);
	set_available_layouts(EditorDock::DOCK_LAYOUT_HORIZONTAL | EditorDock::DOCK_LAYOUT_FLOATING);
	set_dock_shortcut(ED_SHORTCUT_AND_COMMAND("bottom_panels/toggle_animation_bottom_panel", TTRC("Toggle Animation Dock"), KeyModifierMask::ALT | Key::N));
}

void AnimationPlayerEditor::_build_header(HBoxContainer *in_row) {
	empty_header = heap_new(HBoxContainer);
	empty_header->set_h_size_flags(SIZE_EXPAND_FILL);
	in_row->add_child(empty_header);
	layout_make_label(empty_header, TTRC("Animation"), "BoardTitle");
	selection_note = layout_make_label(empty_header, String(), "BoardNote");

	filled_header = heap_new(HBoxContainer);
	filled_header->set_h_size_flags(SIZE_EXPAND_FILL);
	in_row->add_child(filled_header);
	_build_filled_header(filled_header);

	more = layout_make_flat_button(in_row);
	more->set_tooltip_text(TTRC("More"));
	more->set_accessibility_name(TTRC("More"));
	more->connect(SCENE_NAME(pressed), member_callable(this, &AnimationPlayerEditor::_show_more));
}

void AnimationPlayerEditor::_build_filled_header(HBoxContainer *in_row) {
	_build_animation_picker(in_row);

	HBoxContainer *playback_container = heap_new(HBoxContainer);
	playback_container->set_layout_direction(LAYOUT_DIRECTION_LTR);
	in_row->add_child(playback_container);
	play_from = layout_make_flat_button(playback_container);
	stop = layout_make_flat_button(playback_container);

	frame = heap_new(SpinBox);
	in_row->add_child(frame);
	frame->set_tooltip_text(TTRC("Animation position (in seconds)."));
	frame->set_step(0.0001);
	frame->set_custom_minimum_size(Size2(110, 0) * EDSCALE);

	in_row->add_spacer(false);

	loop = heap_new(CheckButton);
	loop->set_text(TTRC("Loop"));
	loop->connect(SCENE_NAME(toggled), member_callable(this, &AnimationPlayerEditor::_loop_toggled));
	in_row->add_child(loop);

	record = heap_new(Button);
	record->set_theme_type_variation("RecordButton");
	record->set_toggle_mode(true);
	record->set_tooltip_text(TTRC("While on, each change you make is saved as a key."));
	record->connect(SCENE_NAME(toggled), member_callable(this, &AnimationPlayerEditor::_record_toggled));
	in_row->add_child(record);

	scale = heap_new(LineEdit);
	in_row->add_child(scale);
	scale->hide();
	scale->set_tooltip_text(TTRC("Scale animation playback globally for the node."));
	scale->set_h_size_flags(SIZE_EXPAND_FILL);
}

void AnimationPlayerEditor::_build_animation_picker(HBoxContainer *in_row) {
	animation = heap_new(OptionButton);
	in_row->add_child(animation);
	animation->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	animation->set_fit_to_longest_item(false);
	animation->set_clip_text(true);
	animation->set_custom_minimum_size(Size2(160, 0) * EDSCALE);
	animation->set_tooltip_text(TTRC("Display list of animations in player."));
	animation->set_accessibility_name(TTRC("Animation"));
	animation->set_search_bar_min_item_count(10);
	animation->set_search_bar_enabled(true);

	new_button = layout_make_flat_button(in_row);
	new_button->set_tooltip_text(TTRC("New Animation"));
	new_button->set_accessibility_name(TTRC("New Animation"));
	new_button->connect(SCENE_NAME(pressed), member_callable(this, &AnimationPlayerEditor::_animation_new));
}

void AnimationPlayerEditor::_build_tool_menu() {
	delete_dialog = heap_new(ConfirmationDialog);
	delete_dialog->set_flag(Window::FLAG_RESIZE_DISABLED, true);
	add_child(delete_dialog);
	delete_dialog->connect(SCENE_NAME(confirmed), member_callable(this, &AnimationPlayerEditor::_animation_remove_confirmed));

	static const LayoutToolItem tool_items[] = {
		{ "animation_player_editor/new_animation", TTRC("New..."), TOOL_NEW_ANIM, false },
		{ "animation_player_editor/animation_libraries", TTRC("Manage Animations..."), TOOL_ANIM_LIBRARY, true },
		{ "animation_player_editor/duplicate_animation", TTRC("Duplicate..."), TOOL_DUPLICATE_ANIM, true },
		{ "animation_player_editor/rename_animation", TTRC("Rename..."), TOOL_RENAME_ANIM, true },
		{ "animation_player_editor/edit_transitions", TTRC("Edit Transitions..."), TOOL_EDIT_TRANSITIONS, false },
		{ "animation_player_editor/open_animation_in_inspector", TTRC("Open in Inspector"), TOOL_EDIT_RESOURCE, false },
		{ "animation_player_editor/remove_animation", TTRC("Remove"), TOOL_REMOVE_ANIM, true },
	};

	tool_anim = heap_new(MenuButton);
	tool_anim->set_text(TTRC("Animation"));
	tool_anim->set_tooltip_text(TTRC("Animation Tools"));
	tool_anim->set_flat(false);
	tool_anim->set_shortcut_context(this);
	PopupMenu *tool_popup = tool_anim->get_popup();
	for (const LayoutToolItem &item : tool_items) {
		if (item.divider_before) {
			tool_popup->add_separator();
		}
		tool_popup->add_shortcut(ED_SHORTCUT(item.shortcut_id, item.text), item.tool);
	}
	tool_anim->set_disabled(true);
	tool_popup->connect(SCENE_NAME(id_pressed), member_callable(this, &AnimationPlayerEditor::_animation_tool_menu));
}

// The tools used now and then. The header keeps the ones used all the time.
void AnimationPlayerEditor::_build_more_popup() {
	more_popup = heap_new(PopupPanel);
	add_child(more_popup);
	VBoxContainer *column = heap_new(VBoxContainer);
	more_popup->add_child(column);

	const LayoutMoreItem items[] = {
		{ &play, TTRC("Play from Start") },
		{ &play_bw_from, TTRC("Play Backwards") },
		{ &play_bw, TTRC("Play Backwards from End") },
		{ &autoplay, TTRC("Autoplay on Load") },
		{ &pin, TTRC("Keep Showing This Player") },
	};
	const Callable close = member_callable(static_cast<Window *>(more_popup), &Window::hide);
	for (const LayoutMoreItem &item : items) {
		Button *button = heap_new(Button);
		button->set_text(item.text);
		button->set_theme_type_variation(SCENE_NAME(FlatButton));
		button->set_text_alignment(HORIZONTAL_ALIGNMENT_LEFT);
		button->connect(SCENE_NAME(pressed), close);
		column->add_child(button);
		*item.target = button;
	}
	pin->set_toggle_mode(true);
	pin->connect(SCENE_NAME(pressed), member_callable(this, &AnimationPlayerEditor::_pin_pressed));

	HBoxContainer *onion_row = heap_new(HBoxContainer);
	column->add_child(onion_row);
	_build_onion_row(onion_row);

	column->add_child(tool_anim);
	tool_anim->get_popup()->connect(SCENE_NAME(id_pressed), close.unbind(1));
}

void AnimationPlayerEditor::_build_empty_state() {
	empty_state = heap_new(EditorEmptyState("Animation", String(), String()));
	empty_state->set_v_size_flags(SIZE_EXPAND_FILL);

	empty_record = heap_new(Button);
	empty_record->set_theme_type_variation("RecordButton");
	empty_record->connect(SCENE_NAME(pressed), member_callable(this, &AnimationPlayerEditor::_start_recording));
	empty_state->add_action(empty_record);
	_build_starter_row();
}

void AnimationPlayerEditor::_build_starter_row() {
	HBoxContainer *row = heap_new(HBoxContainer);
	row->set_alignment(BoxContainer::ALIGNMENT_CENTER);
	empty_state->get_column()->add_child(row);
	starter_row = row;

	layout_make_label(row, TTRC("or start from"), "BoardNote");
	for (int i = 0; i < AnimationStarters::COUNT; i++) {
		Button *chip = heap_new(Button);
		chip->set_text(AnimationStarters::get_title(AnimationStarter(i)));
		chip->connect(SCENE_NAME(pressed), member_callable(this, &AnimationPlayerEditor::_add_starter).bind(i));
		row->add_child(chip);
		starter_buttons.push_back(chip);
	}
}

void AnimationPlayerEditor::_build_onion_row(HBoxContainer *in_row) {
	onion_toggle = layout_make_flat_button(in_row);
	onion_toggle->set_text(TTRC("Onion Skinning"));
	onion_toggle->set_toggle_mode(true);
	onion_toggle->set_tooltip_text(TTRC("Enable Onion Skinning"));
	onion_toggle->connect(SCENE_NAME(pressed), member_callable(this, &AnimationPlayerEditor::_onion_skinning_menu).bind(ONION_SKINNING_ENABLE));

	static const LayoutOnionItem onion_items[] = {
		{ LayoutOnionKind::HEADING, TTRC("Directions"), 0, false },
		// TRANSLATORS: Opposite of "Future", refers to a direction in animation onion skinning.
		{ LayoutOnionKind::CHECK, TTRC("Past"), ONION_SKINNING_PAST, true },
		// TRANSLATORS: Opposite of "Past", refers to a direction in animation onion skinning.
		{ LayoutOnionKind::CHECK, TTRC("Future"), ONION_SKINNING_FUTURE, false },
		{ LayoutOnionKind::HEADING, TTRC("Depth"), 0, false },
		{ LayoutOnionKind::RADIO, TTRC("1 step"), ONION_SKINNING_1_STEP, true },
		{ LayoutOnionKind::RADIO, TTRC("2 steps"), ONION_SKINNING_2_STEPS, false },
		{ LayoutOnionKind::RADIO, TTRC("3 steps"), ONION_SKINNING_3_STEPS, false },
		{ LayoutOnionKind::DIVIDER, nullptr, 0, false },
		{ LayoutOnionKind::CHECK, TTRC("Differences Only"), ONION_SKINNING_DIFFERENCES_ONLY, false },
		{ LayoutOnionKind::CHECK, TTRC("Force White Modulate"), ONION_SKINNING_FORCE_WHITE_MODULATE, false },
		{ LayoutOnionKind::CHECK, TTRC("Include Gizmos (3D)"), ONION_SKINNING_INCLUDE_GIZMOS, false },
	};

	onion_skinning = heap_new(MenuButton);
	onion_skinning->set_theme_type_variation("FlatMenuButton");
	onion_skinning->set_flat(false);
	onion_skinning->set_tooltip_text(TTRC("Onion Skinning Options"));
	onion_skinning->set_accessibility_name(TTRC("Onion Skinning Options"));
	PopupMenu *onion_popup = onion_skinning->get_popup();
	for (const LayoutOnionItem &item : onion_items) {
		switch (item.kind) {
			case LayoutOnionKind::HEADING:
				onion_popup->add_separator(item.text);
				break;
			case LayoutOnionKind::DIVIDER:
				onion_popup->add_separator();
				break;
			case LayoutOnionKind::CHECK:
				onion_popup->add_check_item(item.text, item.id);
				break;
			case LayoutOnionKind::RADIO:
				onion_popup->add_radio_check_item(item.text, item.id);
				break;
		}
		if (item.checked) {
			onion_popup->set_item_checked(-1, true);
		}
	}
	onion_popup->connect(SCENE_NAME(id_pressed), member_callable(this, &AnimationPlayerEditor::_onion_skinning_menu));
	in_row->add_child(onion_skinning);
}

void AnimationPlayerEditor::_build_name_dialog() {
	name_dialog = heap_new(ConfirmationDialog);
	name_dialog->set_hide_on_ok(false);
	name_dialog->set_title(TTRC("Create New Animation"));
	add_child(name_dialog);

	VBoxContainer *name_column = heap_new(VBoxContainer);
	name_dialog->add_child(name_column);

	name_title = heap_new(Label(TTRC("Animation Name:")));
	name_column->add_child(name_title);

	// The library picker sits next to the name, and shows only when there is a choice.
	HBoxContainer *name_row = heap_new(HBoxContainer);
	name = heap_new(LineEdit);
	name_row->add_child(name);
	name->set_h_size_flags(SIZE_EXPAND_FILL);
	library = heap_new(OptionButton);
	name_row->add_child(library);
	library->hide();
	name_column->add_child(name_row);
	name_dialog->register_text_enter(name);

	error_dialog = heap_new(AcceptDialog);
	error_dialog->set_title(TTRC("Error!"));
	error_dialog->set_ok_button_text(TTRC("Close"));
	name_dialog->add_child(error_dialog);

	name_dialog->connect(SCENE_NAME(confirmed), member_callable(this, &AnimationPlayerEditor::_animation_name_edited));
}

void AnimationPlayerEditor::_build_blend_editor() {
	blend_editor.dialog = heap_new(AcceptDialog);
	blend_editor.dialog->set_hide_on_ok(true);
	blend_editor.dialog->set_ok_button_text(TTRC("Close"));
	blend_editor.dialog->set_title(TTRC("Cross-Animation Blend Times"));
	add_child(blend_editor.dialog);

	VBoxContainer *blend_column = heap_new(VBoxContainer);
	blend_editor.dialog->add_child(blend_column);

	Tree *times = heap_new(Tree);
	blend_editor.tree = times;
	times->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	times->set_hide_root(true);
	times->set_columns(2);
	times->set_column_expand_ratio(0, 10);
	times->set_column_clip_content(0, true);
	times->set_column_expand_ratio(1, 3);
	times->set_column_clip_content(1, true);
	times->set_scroll_hint_mode(Tree::SCROLL_HINT_MODE_BOTH);
	blend_column->add_margin_child(TTRC("Blend Times:"), times, true)->set_theme_type_variation("NoBorderHorizontalWindow");
	times->connect(CACHED_NAME("item_edited"), member_callable(this, &AnimationPlayerEditor::_blend_edited));

	blend_editor.next = heap_new(OptionButton);
	blend_editor.next->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	blend_editor.next->set_search_bar_min_item_count(10);
	blend_editor.next->set_search_bar_enabled(true);
	blend_editor.next->connect(SCENE_NAME(item_selected), member_callable(this, &AnimationPlayerEditor::_blend_editor_next_changed));
	blend_column->add_margin_child(TTRC("Next (Auto Queue):"), blend_editor.next);
}

void AnimationPlayerEditor::_connect_controls(VBoxContainer *in_column) {
	autoplay->set_toggle_mode(true);
	autoplay->connect(SCENE_NAME(pressed), member_callable(this, &AnimationPlayerEditor::_autoplay_pressed));
	play->connect(SCENE_NAME(pressed), member_callable(this, &AnimationPlayerEditor::_play_pressed));
	play_from->connect(SCENE_NAME(pressed), member_callable(this, &AnimationPlayerEditor::_play_from_pressed));
	play_bw->connect(SCENE_NAME(pressed), member_callable(this, &AnimationPlayerEditor::_play_bw_pressed));
	play_bw_from->connect(SCENE_NAME(pressed), member_callable(this, &AnimationPlayerEditor::_play_bw_from_pressed));
	stop->connect(SCENE_NAME(pressed), member_callable(this, &AnimationPlayerEditor::_stop_pressed));

	animation->connect(SCENE_NAME(item_selected), member_callable(this, &AnimationPlayerEditor::_animation_selected));
	frame->connect(SCENE_NAME(value_changed), member_callable(this, &AnimationPlayerEditor::_seek_value_changed).bind(false));
	scale->connect(SCENE_NAME(text_submitted), member_callable(this, &AnimationPlayerEditor::_scale_changed));

	in_column->add_child(track_editor);
	track_editor->set_v_size_flags(SIZE_EXPAND_FILL);
	track_editor->connect(CACHED_NAME("timeline_changed"), member_callable(this, &AnimationPlayerEditor::_animation_key_editor_seek));
	track_editor->connect(CACHED_NAME("animation_len_changed"), member_callable(this, &AnimationPlayerEditor::_animation_key_editor_anim_len_changed));
}

void AnimationPlayerEditor::_build_onion_capture() {
	track_editor->connect(SCENE_NAME(visibility_changed), member_callable(this, &AnimationPlayerEditor::_editor_visibility_changed));

	RS *rs = RS::get_singleton();
	onion.capture.canvas = rs->canvas_create();
	onion.capture.canvas_item = rs->canvas_item_create();
	rs->canvas_item_set_parent(onion.capture.canvas_item, onion.capture.canvas);

	onion.capture.material.instantiate();
	onion.capture.shader.instantiate();
	onion.capture.shader->set_code(layout_onion_shader_code);
	rs->material_set_shader(onion.capture.material->get_rid(), onion.capture.shader->get_rid());
}

void AnimationPlayerEditor::_register_shortcuts() {
	struct PlaybackShortcut {
		const char *id;
		const char *text;
		Key key;
	};
	static const PlaybackShortcut shortcuts[] = {
		{ "animation_editor/stop_animation", TTRC("Pause/Stop Animation"), Key::S },
		{ "animation_editor/play_animation", TTRC("Play Animation"), Key::D },
		{ "animation_editor/play_animation_backwards", TTRC("Play Animation Backwards"), Key::A },
		{ "animation_editor/play_animation_from_start", TTRC("Play Animation from Start"), KeyModifierMask::SHIFT + Key::D },
		{ "animation_editor/play_animation_from_end", TTRC("Play Animation Backwards from End"), KeyModifierMask::SHIFT + Key::A },
	};
	for (const PlaybackShortcut &entry : shortcuts) {
		ED_SHORTCUT(entry.id, entry.text, entry.key, true);
	}
}

AnimationPlayerEditor::AnimationPlayerEditor(AnimationPlayerEditorPlugin *in_plugin) {
	plugin = in_plugin;
	singleton = this;
	_build_dock_properties();

	VBoxContainer *main_column = heap_new(VBoxContainer);
	add_child(main_column);
	HBoxContainer *header_row = heap_new(HBoxContainer);
	main_column->add_child(header_row);

	_build_header(header_row);
	_build_tool_menu();
	_build_more_popup();
	_build_empty_state();
	main_column->add_child(empty_state);
	track_editor = heap_new(AnimationTrackEditor);

	file = heap_new(EditorFileDialog);
	add_child(file);
	_build_name_dialog();
	_build_blend_editor();
	_connect_controls(main_column);

	_set_recording(false);
	_update_player();

	library_editor = heap_new(AnimationLibraryEditor);
	add_child(library_editor);
	library_editor->connect(CACHED_NAME("update_editor"), member_callable(this, &AnimationPlayerEditor::_animation_player_changed));

	_build_onion_capture();
	_register_shortcuts();
}

AnimationPlayerEditor::~AnimationPlayerEditor() {
	_free_onion_layers();
	RS *rs = RS::get_singleton();
	rs->free_rid(onion.capture.canvas);
	rs->free_rid(onion.capture.canvas_item);
	onion.capture = {};
}
