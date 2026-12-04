/**************************************************************************/
/*  navigation_region_planar_editor_plugin.cpp                                */

#include "navigation_region_planar_editor_plugin.h"

#include "core/object/callable_mp.h"
#include "editor/editor_node.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/settings/editor_settings.h"
#include "scene/planar/navigation/navigation_region_planar.h"
#include "scene/stage/timer.h"
#include "scene/ui/dialogs.h"

Ref<NavigationPolygon> NavigationRegion2DEditor::_ensure_navpoly() const {
	Ref<NavigationPolygon> navpoly = node->get_navigation_polygon();
	if (navpoly.is_null()) {
		navpoly.instantiate();
		node->set_navigation_polygon(navpoly);
	}
	return navpoly;
}

Entity2D *NavigationRegion2DEditor::_get_node() const {
	return node;
}

void NavigationRegion2DEditor::_set_node(Entity *in_polygon) {
	node = Object::cast_to<NavigationRegion2D>(in_polygon);
	if (node) {
		Ref<NavigationPolygon> navpoly = node->get_navigation_polygon();
		if (navpoly.is_valid() && navpoly->get_outline_count() > 0 && navpoly->get_polygon_count() == 0) {
			// We have outlines drawn / added by the user but no polygons were created for this navmesh yet so let's bake once immediately.
			_rebake_timer_timeout();
		}
	}
}

int NavigationRegion2DEditor::_get_polygon_count() const {
	Ref<NavigationPolygon> navpoly = node->get_navigation_polygon();
	if (navpoly.is_valid()) {
		return navpoly->get_outline_count();
	} else {
		return 0;
	}
}

Variant NavigationRegion2DEditor::_get_polygon(int in_idx_arg) const {
	Ref<NavigationPolygon> navpoly = node->get_navigation_polygon();
	if (navpoly.is_valid()) {
		return navpoly->get_outline(in_idx_arg);
	} else {
		return Variant(Vector<Vector2>());
	}
}

void NavigationRegion2DEditor::_set_polygon(int in_idx_arg, const Variant &in_polygon) const {
	Ref<NavigationPolygon> navpoly = _ensure_navpoly();
	navpoly->set_outline(in_idx_arg, in_polygon);

	if (rebake_timer && _rebake_timer_delay >= 0.0) {
		rebake_timer->start();
	}
}

void NavigationRegion2DEditor::_action_add_polygon(const Variant &in_polygon) {
	Ref<NavigationPolygon> navpoly = _ensure_navpoly();
	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->add_do_method(navpoly.ptr(), "add_outline", in_polygon);
	undo_redo->add_undo_method(navpoly.ptr(), "remove_outline", navpoly->get_outline_count());

	if (rebake_timer && _rebake_timer_delay >= 0.0) {
		rebake_timer->start();
	}
}

void NavigationRegion2DEditor::_action_remove_polygon(int in_idx_arg) {
	Ref<NavigationPolygon> navpoly = _ensure_navpoly();
	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->add_do_method(navpoly.ptr(), "remove_outline", in_idx_arg);
	undo_redo->add_undo_method(navpoly.ptr(), "add_outline_at_index", navpoly->get_outline(in_idx_arg), in_idx_arg);

	if (rebake_timer && _rebake_timer_delay >= 0.0) {
		rebake_timer->start();
	}
}

void NavigationRegion2DEditor::_action_set_polygon(int in_idx_arg, const Variant &in_previous, const Variant &in_polygon) {
	Ref<NavigationPolygon> navpoly = _ensure_navpoly();
	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->add_do_method(navpoly.ptr(), "set_outline", in_idx_arg, in_polygon);
	undo_redo->add_undo_method(navpoly.ptr(), "set_outline", in_idx_arg, in_previous);

	if (rebake_timer && _rebake_timer_delay >= 0.0) {
		rebake_timer->start();
	}
}

bool NavigationRegion2DEditor::_has_resource() const {
	return node && node->get_navigation_polygon().is_valid();
}

void NavigationRegion2DEditor::_create_resource() {
	if (!node) {
		return;
	}

	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(TTR("Create Navigation Polygon"));
	undo_redo->add_do_method(node, "set_navigation_polygon", Ref<NavigationPolygon>(heap_new(NavigationPolygon)));
	undo_redo->add_undo_method(node, "set_navigation_polygon", Variant(Ref<RefCounted>()));
	undo_redo->commit_action();

	_menu_option(MODE_CREATE);
}

NavigationRegion2DEditor::NavigationRegion2DEditor() {
	bake_hbox = heap_new(HBoxContainer);
	add_child(bake_hbox);

	button_bake = heap_new(Button);
	button_bake->set_flat(true);
	bake_hbox->add_child(button_bake);
	button_bake->set_toggle_mode(true);
	button_bake->set_text(TTR("Bake NavigationPolygon"));
	button_bake->set_tooltip_text(TTR("Bakes the NavigationPolygon by first parsing the scene for source geometry and then creating the navigation polygon vertices and polygons."));
	button_bake->connect(SCENE_NAME(pressed), member_callable(this, &NavigationRegion2DEditor::_bake_pressed));

	button_reset = heap_new(Button);
	button_reset->set_flat(true);
	bake_hbox->add_child(button_reset);
	button_reset->set_text(TTR("Clear NavigationPolygon"));
	button_reset->set_tooltip_text(TTR("Clears the internal NavigationPolygon outlines, vertices and polygons."));
	button_reset->connect(SCENE_NAME(pressed), member_callable(this, &NavigationRegion2DEditor::_clear_pressed));

	bake_info = heap_new(Label);
	bake_info->set_focus_mode(FOCUS_ACCESSIBILITY);
	bake_hbox->add_child(bake_info);

	rebake_timer = heap_new(Timer);
	add_child(rebake_timer);
	rebake_timer->set_one_shot(true);
	_rebake_timer_delay = GET_EDITOR_SETTING("editors/polygon_editor/auto_bake_delay");
	if (_rebake_timer_delay >= 0.0) {
		rebake_timer->set_wait_time(_rebake_timer_delay);
	}
	rebake_timer->connect("timeout", member_callable(this, &NavigationRegion2DEditor::_rebake_timer_timeout));

	err_dialog = heap_new(AcceptDialog);
	err_dialog->set_flag(Window::FLAG_RESIZE_DISABLED, true);
	add_child(err_dialog);
	node = nullptr;
}

void NavigationRegion2DEditor::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_ENTER_STAGE: {
			button_bake->set_button_icon(get_editor_theme_icon(CACHED_NAME("Bake")));
			button_reset->set_button_icon(get_editor_theme_icon(CACHED_NAME("Reload")));
		} break;
		case EditorSettings::NOTIFICATION_EDITOR_SETTINGS_CHANGED: {
			if (rebake_timer) {
				_rebake_timer_delay = GET_EDITOR_SETTING("editors/polygon_editor/auto_bake_delay");
				if (_rebake_timer_delay >= 0.0) {
					rebake_timer->set_wait_time(_rebake_timer_delay);
				}
			}
		} break;
	}
}

void NavigationRegion2DEditor::_bake_pressed() {
	if (rebake_timer) {
		rebake_timer->stop();
	}
	button_bake->set_pressed(false);

	RETURN_IF_NULL(node);
	Ref<NavigationPolygon> navigation_polygon = node->get_navigation_polygon();
	if (navigation_polygon.is_null()) {
		err_dialog->set_text(TTR("A NavigationPolygon resource must be set or created for this node to work."));
		err_dialog->popup_centered();
		return;
	}

	node->bake_navigation_polygon(true);

	node->queue_redraw();
}

void NavigationRegion2DEditor::_clear_pressed() {
	if (rebake_timer) {
		rebake_timer->stop();
	}
	if (node) {
		if (node->get_navigation_polygon().is_valid()) {
			node->get_navigation_polygon()->clear();
			// Needed to update all the region internals.
			node->set_navigation_polygon(node->get_navigation_polygon());
		}
	}

	button_bake->set_pressed(false);
	bake_info->set_text("");

	if (node) {
		node->queue_redraw();
	}
}

void NavigationRegion2DEditor::_update_polygon_editing_state() {
	if (!_get_node()) {
		return;
	}

	if (node != nullptr && node->get_navigation_polygon().is_valid()) {
		bake_hbox->show();
	} else {
		bake_hbox->hide();
	}
}

void NavigationRegion2DEditor::_rebake_timer_timeout() {
	if (!node) {
		return;
	}
	Ref<NavigationPolygon> navigation_polygon = node->get_navigation_polygon();
	if (navigation_polygon.is_null()) {
		return;
	}

	node->bake_navigation_polygon(true);
	node->queue_redraw();
}

NavigationRegion2DEditorPlugin::NavigationRegion2DEditorPlugin() :
		AbstractPolygon2DEditorPlugin(heap_new(NavigationRegion2DEditor), "NavigationRegion2D") {
}
