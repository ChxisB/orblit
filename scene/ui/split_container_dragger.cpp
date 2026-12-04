/**************************************************************************/
/*  split_container_dragger.cpp                                           */

#include "core/config/engine.h"
#include "core/input/input.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "scene/ui/split_container.h"
#include "scene/ui/texture_rect.h"
#include "systems/display/accessibility_system.h"

SplitContainer *SplitContainerMultiDragger::outer_container() const {
	Entity *dragger = get_parent();
	return dragger ? Object::cast_to<SplitContainer>(dragger->get_parent()) : nullptr;
}

void SplitContainerMultiDragger::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_MOUSE_ENTER:
		case NOTIFICATION_MOUSE_EXIT: {
			// Hovering with a button held would be the start of some other drag, so only preview the grab icon when idle.
			if (!session.active && !Input::get_singleton()->is_mouse_button_pressed(MouseButton::LEFT)) {
				split_container->show_grabber_icon(in_what == NOTIFICATION_MOUSE_ENTER ? dragger_index : -1);
			}
		} break;
	}
}

void SplitContainerMultiDragger::gui_input(const Ref<InputEvent> &in_event) {
	SplitContainer *outer = outer_container();
	RETURN_IF_NULL(outer);
	RETURN_IF_NULL(split_container);

	// Both containers must be draggable, and the nested one must be on screen.
	if (!outer->can_move_dividers() || !split_container->can_move_dividers() || !split_container->is_visible_in_stage()) {
		return;
	}

	Ref<InputEventMouseButton> button = in_event;
	if (button.is_valid() && button->get_button_index() == MouseButton::LEFT) {
		on_button(button);
	}

	Ref<InputEventMouseMotion> motion = in_event;
	if (motion.is_valid()) {
		on_motion(motion);
	}
}

void SplitContainerMultiDragger::on_button(const Ref<InputEventMouseButton> &in_button) {
	// The event is left unaccepted on purpose, so the outer divider underneath gets it too.
	if (!in_button->is_pressed()) {
		stop_dragging();
		return;
	}
	split_container->show_grabber_icon(dragger_index);
	split_container->begin_divider_drag(session, dragger_index, get_transform().xform(in_button->get_position()));
}

void SplitContainerMultiDragger::on_motion(const Ref<InputEventMouseMotion> &in_motion) {
	if (!session.active) {
		return;
	}
	const bool mirrored = !split_container->is_vertical() && is_layout_rtl();
	split_container->drag_divider(session, dragger_index, get_transform().xform(in_motion->get_position()), mirrored);
}

Control::CursorShape SplitContainerMultiDragger::get_cursor_shape(const Point2 &in_pos_arg) const {
	SplitContainer *outer = outer_container();
	RETURN_VALUE_IF_NULL(outer, CURSOR_ARROW);
	if (session.active || (!outer->is_collapsed() && outer->is_dragging_enabled())) {
		return CURSOR_DRAG;
	}
	return Control::get_cursor_shape(in_pos_arg);
}

void SplitContainerMultiDragger::update_position() {
	if (session.active || is_queued_for_deletion()) {
		return;
	}
	SplitContainer *outer = outer_container();
	RETURN_IF_NULL(outer);
	RETURN_IF_BAD_INDEX(dragger_index, (int)split_container->dividers.size());

	// Along the outer split axis the handle follows its parent bar. Across it, the handle follows the nested divider.
	const int axis = outer->split_axis();
	const int cross = outer->cross_axis();
	Point2 position;
	position[axis] = get_parent_control()->get_global_position()[axis];
	position[cross] = split_container->dividers[dragger_index]->get_global_position()[cross];
	set_global_position(position);
}

void SplitContainerMultiDragger::stop_dragging() {
	if (!session.active) {
		return;
	}
	session.active = false;
	split_container->show_grabber_icon(-1);
	update_position();
	split_container->emit_signal(CACHED_NAME("drag_ended"));
}

SplitContainerMultiDragger::SplitContainerMultiDragger() {
	set_mouse_filter(MOUSE_FILTER_PASS);
}

SplitContainer *SplitContainerDragger::container() const {
	return Object::cast_to<SplitContainer>(get_parent());
}

SplitContainer *SplitContainerDragger::movable_container() const {
	SplitContainer *owner = container();
	return owner && owner->can_move_dividers() ? owner : nullptr;
}

void SplitContainerDragger::gui_input(const Ref<InputEvent> &in_event) {
	RETURN_IF(in_event.is_null());

	SplitContainer *owner = container();
	RETURN_IF_NULL(owner);
	if (!owner->can_move_dividers()) {
		return;
	}

	const int nudge = key_nudge_direction(in_event, owner->is_vertical());
	if (nudge != 0) {
		owner->nudge_divider(dragger_index, nudge);
		accept_event();
		return;
	}

	Ref<InputEventMouseButton> button = in_event;
	if (button.is_valid()) {
		handle_button(*owner, button);
	}

	Ref<InputEventMouseMotion> motion = in_event;
	if (motion.is_valid()) {
		handle_motion(*owner, motion);
	}
}

int SplitContainerDragger::key_nudge_direction(const Ref<InputEvent> &in_event, bool in_vertical) const {
	// Left and right swap in right-to-left layouts so the arrow always points the way the bar moves.
	const bool rtl = is_layout_rtl();
	const StringName &toward_start = in_vertical ? CACHED_NAME("ui_up") : (rtl ? CACHED_NAME("ui_right") : CACHED_NAME("ui_left"));
	const StringName &toward_end = in_vertical ? CACHED_NAME("ui_down") : (rtl ? CACHED_NAME("ui_left") : CACHED_NAME("ui_right"));

	if (in_event->is_action_pressed(toward_start, true)) {
		return -1;
	}
	if (in_event->is_action_pressed(toward_end, true)) {
		return 1;
	}
	return 0;
}

void SplitContainerDragger::handle_button(SplitContainer &io_owner, const Ref<InputEventMouseButton> &in_button) {
	if (in_button->get_button_index() != MouseButton::LEFT) {
		return;
	}
	if (in_button->is_pressed()) {
		io_owner.begin_divider_drag(session, dragger_index, get_transform().xform(in_button->get_position()));
	} else {
		stop_dragging();
	}
	accept_event();
}

void SplitContainerDragger::handle_motion(SplitContainer &io_owner, const Ref<InputEventMouseMotion> &in_motion) {
	if (!session.active) {
		return;
	}
	const bool mirrored = !io_owner.is_vertical() && is_layout_rtl();
	io_owner.drag_divider(session, dragger_index, get_transform().xform(in_motion->get_position()), mirrored);
}

Control::CursorShape SplitContainerDragger::get_cursor_shape(const Point2 &in_pos_arg) const {
	const SplitContainer *owner = container();
	if (owner && !owner->is_collapsed() && owner->is_dragging_enabled()) {
		return owner->is_vertical() ? CURSOR_VSPLIT : CURSOR_HSPLIT;
	}
	return Control::get_cursor_shape(in_pos_arg);
}

void SplitContainerDragger::on_accessibility_increment(const Variant &) {
	if (SplitContainer *owner = movable_container()) {
		owner->nudge_divider(dragger_index, -1);
	}
}

void SplitContainerDragger::on_accessibility_decrement(const Variant &) {
	if (SplitContainer *owner = movable_container()) {
		owner->nudge_divider(dragger_index, 1);
	}
}

void SplitContainerDragger::on_accessibility_set_value(const Variant &in_value) {
	if (SplitContainer *owner = movable_container()) {
		owner->set_split_offset((int)in_value, dragger_index);
		owner->clamp_split_offset(dragger_index);
	}
}

String SplitContainerDragger::_get_accessibility_name() const {
	return RTR("Drag to resize");
}

void SplitContainerDragger::publish_accessibility() {
	if (dragger_index < 0) {
		return;
	}
	RID element = get_accessibility_element();
	RETURN_IF(element.is_null());

	AccessibilitySystem *access = AccessibilitySystem::get_singleton();
	access->update_set_role(element, AccessibilitySystemEnums::AccessibilityRole::ROLE_SPLITTER);

	SplitContainer *owner = movable_container();
	if (!owner) {
		return;
	}
	owner->clamp_split_offset(dragger_index);
	access->update_set_num_value(element, owner->get_split_offset(dragger_index));

	access->update_add_action(element, AccessibilitySystemEnums::AccessibilityAction::ACTION_DECREMENT, member_callable(this, &SplitContainerDragger::on_accessibility_decrement));
	access->update_add_action(element, AccessibilitySystemEnums::AccessibilityAction::ACTION_INCREMENT, member_callable(this, &SplitContainerDragger::on_accessibility_increment));
	access->update_add_action(element, AccessibilitySystemEnums::AccessibilityAction::ACTION_SET_VALUE, member_callable(this, &SplitContainerDragger::on_accessibility_set_value));
}

void SplitContainerDragger::set_touch_dragger_enabled(bool in_enabled) {
	if (in_enabled) {
		create_touch_dragger();
	} else {
		remove_touch_dragger();
	}
	queue_redraw();
}

void SplitContainerDragger::create_touch_dragger() {
	SplitContainer *owner = container();
	if (touch_dragger || !owner) {
		return;
	}
	touch_dragger = heap_new(TextureRect);
	update_touch_dragger();
	touch_dragger->set_modulate(owner->theme_cache.touch_dragger_color);
	touch_dragger->connect(SCENE_NAME(gui_input), member_callable(this, &SplitContainerDragger::on_touch_input));
	touch_dragger->connect(SCENE_NAME(mouse_exited), member_callable(this, &SplitContainerDragger::on_touch_exited));
	add_child(touch_dragger, false, Entity::INTERNAL_MODE_FRONT);
}

void SplitContainerDragger::remove_touch_dragger() {
	if (!touch_dragger) {
		return;
	}
	// The node lives until the end of the frame. Disconnecting stops it calling back into a dragger that no longer tracks it.
	touch_dragger->disconnect(SCENE_NAME(gui_input), member_callable(this, &SplitContainerDragger::on_touch_input));
	touch_dragger->disconnect(SCENE_NAME(mouse_exited), member_callable(this, &SplitContainerDragger::on_touch_exited));
	touch_dragger->queue_destroy();
	touch_dragger = nullptr;
}

void SplitContainerDragger::update_touch_dragger() {
	SplitContainer *owner = container();
	if (!touch_dragger || !owner) {
		return;
	}
	touch_dragger->set_texture(owner->touch_icon_for_axis());
	touch_dragger->set_anchors_and_offsets_preset(Control::PRESET_CENTER);
	touch_dragger->set_default_cursor_shape(owner->is_vertical() ? CURSOR_VSPLIT : CURSOR_HSPLIT);
	touch_dragger->set_visible(owner->is_dragging_enabled());
}

void SplitContainerDragger::on_touch_exited() {
	SplitContainer *owner = container();
	if (!touch_dragger || !owner || session.active) {
		return;
	}
	touch_dragger->set_modulate(owner->theme_cache.touch_dragger_color);
}

void SplitContainerDragger::on_touch_input(const Ref<InputEvent> &in_event) {
	SplitContainer *owner = container();
	if (!touch_dragger || !owner) {
		return;
	}

	Ref<InputEventMouseButton> button = in_event;
	if (button.is_valid() && button->get_button_index() == MouseButton::LEFT) {
		touch_dragger->set_modulate(button->is_pressed() ? owner->theme_cache.touch_dragger_pressed_color : owner->theme_cache.touch_dragger_color);
	}

	Ref<InputEventMouseMotion> motion = in_event;
	if (motion.is_valid() && !session.active) {
		touch_dragger->set_modulate(owner->theme_cache.touch_dragger_hover_color);
	}
}

void SplitContainerDragger::stop_dragging() {
	RETURN_IF_WRONG_THREAD;
	if (!session.active) {
		return;
	}
	session.active = false;
	queue_redraw();
	if (SplitContainer *owner = container()) {
		owner->emit_signal(CACHED_NAME("drag_ended"));
	}
	for (Entity *child : iterate_children()) {
		SplitContainerMultiDragger *handle = Object::cast_to<SplitContainerMultiDragger>(child);
		if (handle) {
			handle->stop_dragging();
		}
	}
}

void SplitContainerDragger::set_hovered(bool in_inside) {
	mouse_inside = in_inside;
	SplitContainer *owner = container();
	if (owner && owner->theme_cache.autohide) {
		queue_redraw();
	}
}

void SplitContainerDragger::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_ACCESSIBILITY_UPDATE: {
			publish_accessibility();
		} break;

		case NOTIFICATION_THEME_CHANGED: {
			SplitContainer *owner = container();
			if (touch_dragger && owner) {
				touch_dragger->set_modulate(owner->theme_cache.touch_dragger_color);
				touch_dragger->set_texture(owner->touch_icon_for_axis());
			}
		} break;

		case NOTIFICATION_MOUSE_ENTER: {
			set_hovered(true);
		} break;

		case NOTIFICATION_MOUSE_EXIT: {
			set_hovered(false);
		} break;

		case NOTIFICATION_FOCUS_EXIT: {
			stop_dragging();
		} break;

		case NOTIFICATION_VISIBILITY_CHANGED: {
			if (session.active && !is_visible_in_stage()) {
				stop_dragging();
			}
		} break;

		case NOTIFICATION_DRAW: {
			paint_divider();
		} break;
	}
}

void SplitContainerDragger::paint_divider() {
	const SplitContainer *owner = container();
	if (!owner) {
		return;
	}
	draw_style_box(owner->theme_cache.split_bar_background, bar_rect);
	paint_grabber(*owner);
	paint_drag_area_highlight(*owner);
}

bool SplitContainerDragger::grabber_visible(const SplitContainer &in_owner) const {
	// Touch draggers replace the grabber icon.
	if (in_owner.touch_dragger_enabled || in_owner.dragger_visibility != SplitContainer::DRAGGER_VISIBLE) {
		return false;
	}
	return session.active || mouse_inside || !in_owner.theme_cache.autohide || in_owner.grabber_shown_for == dragger_index;
}

void SplitContainerDragger::paint_grabber(const SplitContainer &in_owner) {
	if (!grabber_visible(in_owner)) {
		return;
	}
	Ref<Texture2D> icon = in_owner.grabber_icon_for_axis();
	const float room = in_owner.vertical ? (in_owner.get_size().x - icon->get_size().x) : (in_owner.get_size().y - icon->get_size().y);
	// Skip the icon when the drag area margins leave no space for it.
	const bool fits = room - in_owner.drag_area_margin_begin - in_owner.drag_area_margin_end > 0;
	if (!fits) {
		return;
	}
	draw_texture(icon, (bar_rect.get_position() + (bar_rect.get_size() - icon->get_size()) * 0.5));
}

void SplitContainerDragger::paint_drag_area_highlight(const SplitContainer &in_owner) {
	if (!in_owner.highlight_drag_area || !Engine::get_singleton()->is_editor_hint()) {
		return;
	}
	draw_rect(Rect2(Vector2(0, 0), get_size()), in_owner.dragging_enabled ? Color(1, 1, 0, 0.3) : Color(1, 0, 0, 0.3));
}

SplitContainerDragger::SplitContainerDragger() {
	set_focus_mode(FOCUS_ACCESSIBILITY);
}
