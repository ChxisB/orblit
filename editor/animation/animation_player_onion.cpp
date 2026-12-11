/**************************************************************************/
/*  animation_player_onion.cpp                                            */

#include "core/config/project_settings.h"
#include "core/object/callable_mp.h"
#include "core/os/os.h"
#include "editor/animation/animation_player_editor_plugin.h"
#include "editor/editor_node.h"
#include "editor/scene/canvas_item_editor_plugin.h"
#include "editor/scene/spatial/entity_spatial_editor_plugin.h"
#include "editor/settings/editor_settings.h"
#include "scene/stage/stage.h"
#include "scene/stage/window.h"
#include "scene/ui/option_button.h"
#include "systems/display/display_system.h"
#include "systems/rendering/rendering_system.h"

namespace {

Size2 skin_window_size() {
	return DisplaySystem::get_singleton()->window_get_size(DisplaySystemEnums::MAIN_WINDOW_ID);
}

// Draws the main viewport into one capture viewport, and leaves the capture inactive again.
void skin_render_capture(const RID &in_capture, const RID &in_root_viewport) {
	RS *rs = RS::get_singleton();
	rs->viewport_set_active(in_capture, true);
	rs->viewport_set_parent_viewport(in_root_viewport, in_capture);
	rs->draw(false);
	rs->viewport_set_active(in_capture, false);
}

} //namespace

void AnimationPlayerEditor::_toggle_onion_option(bool &io_option, int in_option) {
	io_option = !io_option;
	PopupMenu *menu = onion_skinning->get_popup();
	menu->set_item_checked(menu->get_item_index(in_option), io_option);
}

void AnimationPlayerEditor::_onion_skinning_menu(int in_option) {
	PopupMenu *menu = onion_skinning->get_popup();

	switch (in_option) {
		case ONION_SKINNING_ENABLE: {
			onion.enabled = !onion.enabled;
			if (!onion.enabled) {
				_stop_onion_skinning();
				break;
			}
			if (get_player() && !get_player()->has_animation(SCENE_NAME(RESET))) {
				EditorNode::get_singleton()->show_warning(TTR("Onion skinning requires a RESET animation."));
			}
			_start_onion_skinning(); // It will check for RESET animation anyway.
		} break;
		case ONION_SKINNING_PAST: {
			// At least one of past and future stays checked.
			onion.past = onion.future ? !onion.past : true;
			menu->set_item_checked(menu->get_item_index(in_option), onion.past);
		} break;
		case ONION_SKINNING_FUTURE: {
			onion.future = onion.past ? !onion.future : true;
			menu->set_item_checked(menu->get_item_index(in_option), onion.future);
		} break;
		case ONION_SKINNING_1_STEP:
		case ONION_SKINNING_2_STEPS:
		case ONION_SKINNING_3_STEPS: {
			onion.steps = (in_option - ONION_SKINNING_1_STEP) + 1;
			const int first_step_item = menu->get_item_index(ONION_SKINNING_1_STEP);
			for (int i = 0; i <= ONION_SKINNING_LAST_STEPS_OPTION - ONION_SKINNING_1_STEP; i++) {
				menu->set_item_checked(first_step_item + i, (int)onion.steps == i + 1);
			}
		} break;
		case ONION_SKINNING_DIFFERENCES_ONLY:
			_toggle_onion_option(onion.differences_only, in_option);
			break;
		case ONION_SKINNING_FORCE_WHITE_MODULATE:
			_toggle_onion_option(onion.force_white_modulate, in_option);
			break;
		case ONION_SKINNING_INCLUDE_GIZMOS:
			_toggle_onion_option(onion.include_gizmos, in_option);
			break;
	}
}

void AnimationPlayerEditor::_editor_visibility_changed() {
	if (!is_visible() || !animation->has_selectable_items()) {
		return;
	}
	_start_onion_skinning();
}

void AnimationPlayerEditor::_set_onion_overlay(bool in_enabled) {
	// The flag changes first, so the redraw it asks for already sees the new state.
	onion.can_overlay = in_enabled;
	plugin->update_overlays();
}

bool AnimationPlayerEditor::_are_onion_layers_valid() {
	RETURN_VALUE_IF(!onion.past && !onion.future, false);

	return onion.captures.size() == onion.get_capture_count() && onion.capture_size == skin_window_size();
}

void AnimationPlayerEditor::_allocate_onion_layers() {
	_free_onion_layers();

	const int count = onion.get_capture_count();
	const Size2 size = skin_window_size();
	onion.captures.resize(count);
	onion.captures_valid.resize(count);

	RS *rs = RS::get_singleton();
	for (int i = 0; i < count; i++) {
		// The last capture holds the present when only the differences are drawn.
		const bool is_present = onion.differences_only && i == count - 1;

		// Each capture is a viewport with a canvas item attached that renders a full-size rect with the contents of the main viewport.
		const RID capture = rs->viewport_create();
		onion.captures[i] = capture;
		rs->viewport_set_size(capture, size.width, size.height);
		rs->viewport_set_update_mode(capture, RenderingSystemEnums::VIEWPORT_UPDATE_ALWAYS);
		rs->viewport_set_transparent_background(capture, !is_present);
		rs->viewport_attach_canvas(capture, onion.capture.canvas);
	}

	// Point the capture canvas item at the current root viewport texture again, in case it is stale.
	rs->canvas_item_clear(onion.capture.canvas_item);
	rs->canvas_item_add_texture_rect(onion.capture.canvas_item, Rect2(Point2(), Point2(size.x, -size.y)), get_stage()->get_root()->get_texture()->get_rid());

	onion.capture_size = size;
}

void AnimationPlayerEditor::_free_onion_layers() {
	for (const RID &capture : onion.captures) {
		if (capture.is_valid()) {
			RS::get_singleton()->free_rid(capture);
		}
	}
	onion.captures_valid.clear();
	onion.captures.clear();
}

void AnimationPlayerEditor::_ensure_onion_layers() {
	if (!_are_onion_layers_valid()) {
		_allocate_onion_layers();
	}
}

void AnimationPlayerEditor::_prepare_onion_layers_1() {
	// This runs once per viewport, and only the first call of a frame acts.
	const int64_t current_frame = get_stage()->get_frame();
	if (current_frame == onion.last_frame) {
		return;
	}

	if (!onion.enabled || !is_visible() || !get_player() || !get_player()->has_animation(SCENE_NAME(RESET))) {
		_stop_onion_skinning();
		return;
	}

	onion.last_frame = current_frame;

	// The viewports redraw without the layers before anything is captured.
	_set_onion_overlay(false);
	if (player->is_playing()) {
		return;
	}

	// The captures follow after the viewports have refreshed.
	member_callable(this, &AnimationPlayerEditor::_prepare_onion_layers_2_prolog).call_deferred();
}

void AnimationPlayerEditor::_hide_editor_clutter() {
	// shortcut: the whole editor state is saved and restored, not only the entries that change.
	if (Entity3DEditor::get_singleton()->is_visible()) {
		onion.temp.spatial_edit_state = Entity3DEditor::get_singleton()->get_state();
		Entity3DEditor::get_singleton()->set_state(AnimationPlayerRules::get_calm_spatial_state(onion.temp.spatial_edit_state, onion.include_gizmos));
		return;
	}

	onion.temp.canvas_edit_state = CanvasItemEditor::get_singleton()->get_state();
	CanvasItemEditor::get_singleton()->set_state(AnimationPlayerRules::get_calm_canvas_state(onion.temp.canvas_edit_state, onion.include_gizmos));
}

void AnimationPlayerEditor::_restore_editor_clutter() {
	if (Entity3DEditor::get_singleton()->is_visible()) {
		Entity3DEditor::get_singleton()->set_state(onion.temp.spatial_edit_state);
	} else {
		CanvasItemEditor::get_singleton()->set_state(onion.temp.canvas_edit_state);
	}
}

void AnimationPlayerEditor::_prepare_onion_layers_2_prolog() {
	const Ref<Animation> anim = player->get_animation(player->get_assigned_animation());
	if (anim.is_null()) {
		return;
	}

	_ensure_onion_layers();
	_hide_editor_clutter();

	// Tweak the root viewport to ensure it's rendered before our target.
	RS *rs = RS::get_singleton();
	const RID root_viewport = get_stage()->get_root()->get_viewport_rid();
	onion.temp.screen_rect = Rect2(Vector2(), skin_window_size());
	rs->viewport_attach_to_screen(root_viewport, Rect2(), DisplaySystemEnums::INVALID_WINDOW_ID);
	rs->viewport_set_update_mode(root_viewport, RenderingSystemEnums::VIEWPORT_UPDATE_ALWAYS);

	// The present scene is captured as it is, so the layers can be compared with it.
	RID present;
	if (onion.differences_only) {
		rs->canvas_item_set_material(onion.capture.canvas_item, RID());
		present = onion.captures[onion.captures.size() - 1];
		skin_render_capture(present, root_viewport);
	}

	onion.temp.anim_values_backup = player->make_backup();
	onion.temp.anim_player_position = player->get_current_animation_position();

	// Every past and future step is rendered with the capture shader.
	Ref<ShaderMaterial> capture_material = onion.capture.material;
	rs->canvas_item_set_material(onion.capture.canvas_item, capture_material->get_rid());
	capture_material->set_shader_parameter("backdrop", GET_PROJECT_SETTING("rendering/environment/defaults/default_clear_color"));
	capture_material->set_shader_parameter("only_changes", onion.differences_only);
	capture_material->set_shader_parameter("now_frame", onion.differences_only ? rs->viewport_get_texture(present) : RID());
	capture_material->set_shader_parameter("tint", onion.force_white_modulate ? Color(1, 1, 1) : Color(GET_EDITOR_SETTING("editors/animation/onion_layers_past_color")));

	_prepare_onion_layers_2_step_prepare(onion.past ? -(int)onion.steps : 0, 0);
}

void AnimationPlayerEditor::_next_onion_step(int in_step_offset, uint32_t in_capture_idx) {
	const int last_step_offset = onion.future ? onion.steps : 0;
	if (in_step_offset < last_step_offset) {
		_prepare_onion_layers_2_step_prepare(in_step_offset + 1, in_capture_idx);
	} else {
		_prepare_onion_layers_2_epilog();
	}
}

void AnimationPlayerEditor::_prepare_onion_layers_2_step_prepare(int in_step_offset, uint32_t in_capture_idx) {
	if (in_step_offset == 0) {
		// The present step is skipped, and the layers after it take the color of the future.
		if (!onion.force_white_modulate) {
			onion.capture.material->set_shader_parameter("tint", GET_EDITOR_SETTING("editors/animation/onion_layers_future_color"));
		}
		_next_onion_step(in_step_offset, in_capture_idx);
		return;
	}

	const Ref<Animation> anim = player->get_animation(player->get_assigned_animation());
	const double position = onion.temp.anim_player_position + in_step_offset * anim->get_step();

	const bool valid = anim->get_loop_mode() != Animation::LOOP_NONE || (position >= 0 && position <= anim->get_length());
	onion.captures_valid[in_capture_idx] = valid;
	if (!valid) {
		_next_onion_step(in_step_offset, in_capture_idx + 1);
		return;
	}

	player->seek_internal(position, true, true, false);
	OS::get_singleton()->get_main_loop()->process(0);
	// The frame has to run first, so that callbacks, updates and notifications settle and
	// everything (transforms, skeletons and so on) looks the way the capture should show it.
	member_callable(this, &AnimationPlayerEditor::_prepare_onion_layers_2_step_capture).call_deferred(in_step_offset, in_capture_idx);
}

void AnimationPlayerEditor::_prepare_onion_layers_2_step_capture(int in_step_offset, uint32_t in_capture_idx) {
	ASSERT_IN_DEV_BUILD(in_step_offset != 0);
	ASSERT_IN_DEV_BUILD(onion.captures_valid[in_capture_idx]);

	skin_render_capture(onion.captures[in_capture_idx], get_stage()->get_root()->get_viewport_rid());
	_next_onion_step(in_step_offset, in_capture_idx + 1);
}

void AnimationPlayerEditor::_prepare_onion_layers_2_epilog() {
	// Restore root viewport.
	RS *rs = RS::get_singleton();
	const RID root_viewport = get_stage()->get_root()->get_viewport_rid();
	rs->viewport_set_parent_viewport(root_viewport, RID());
	rs->viewport_attach_to_screen(root_viewport, onion.temp.screen_rect, DisplaySystemEnums::MAIN_WINDOW_ID);
	rs->viewport_set_update_mode(root_viewport, RenderingSystemEnums::VIEWPORT_UPDATE_WHEN_VISIBLE);

	// The animation state comes back by seeking to the old position and by restoring the backup.
	// Each covers what the other misses:
	// - Seeking leaves out values that the user changed on a node after the player last wrote it.
	// - The backup leaves out values that only follow from the animation, such as a look-at modifier.
	// FIXME: The backup is made from the reset animation, so only values with a proper reset
	//        animation survive, and the first case above stays open. It is good enough.
	player->seek_internal(onion.temp.anim_player_position, true, true, false);
	player->restore(onion.temp.anim_values_backup);

	_restore_editor_clutter();

	// The viewports get the layers overlaid for the real render.
	_set_onion_overlay(true);
}

void AnimationPlayerEditor::_start_onion_skinning() {
	if (get_player() && !get_player()->has_animation(SCENE_NAME(RESET))) {
		onion.enabled = false;
		onion_toggle->set_pressed_no_signal(false);
		return;
	}

	const Callable on_frame = member_callable(this, &AnimationPlayerEditor::_prepare_onion_layers_1);
	if (!get_stage()->is_connected(CACHED_NAME("process_frame"), on_frame)) {
		get_stage()->connect(CACHED_NAME("process_frame"), on_frame);
	}
}

void AnimationPlayerEditor::_stop_onion_skinning() {
	const Callable on_frame = member_callable(this, &AnimationPlayerEditor::_prepare_onion_layers_1);
	if (!get_stage()->is_connected(CACHED_NAME("process_frame"), on_frame)) {
		return;
	}
	get_stage()->disconnect(CACHED_NAME("process_frame"), on_frame);

	_free_onion_layers();

	_set_onion_overlay(false);
	onion.temp = {};
}

void AnimationPlayerEditor::forward_force_draw_over_viewport(Control *in_overlay) {
	// The viewport size can change under the captures, so they are checked first.
	if (!onion.can_overlay || !_are_onion_layers_valid()) {
		return;
	}

	const RID item_rid = in_overlay->get_canvas_item();
	Rect2 src_rect = in_overlay->get_global_rect();
	// The captures are stored upside down, so the source rect is mirrored vertically.
	const float flipped_y = onion.capture_size.y - (src_rect.position.y + src_rect.size.y);
	src_rect.position.y = flipped_y;
	src_rect.size.y = -src_rect.size.y;
	const Rect2 dst_rect = Rect2(Point2(), in_overlay->get_size());

	// A present capture at the end has no fade, and is left out.
	const LocalVector<float> alphas = AnimationPlayerRules::get_onion_alphas(onion.past, onion.future, onion.steps);
	for (uint32_t capture_idx = 0; capture_idx < alphas.size(); capture_idx++) {
		if (onion.captures_valid[capture_idx]) {
			RS::get_singleton()->canvas_item_add_texture_rect_region(item_rid, dst_rect, RS::get_singleton()->viewport_get_texture(onion.captures[capture_idx]), src_rect, Color(1, 1, 1, alphas[capture_idx]));
		}
	}
}
