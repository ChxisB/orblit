/**************************************************************************/
/*  canvas_item_redraw.cpp                                                */

// When an item draws again, and the oversampling level it draws with.

#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "scene/resources/dpi_texture.h"
#include "scene/stage/canvas_item.h"
#include "scene/stage/viewport.h"
#include "systems/rendering/rendering_system.h"

CanvasItem *CanvasItem::current_item_drawn = nullptr;

void CanvasItem::queue_redraw() {
	RETURN_IF_WRONG_THREAD; // Any thread that may access the node may ask.
	if (!is_inside_stage() || redraw.queued) {
		return;
	}
	redraw.queued = true;
	member_callable(this, &CanvasItem::_redraw_callback).call_deferred();
}

void CanvasItem::_redraw_callback() {
	if (!is_inside_stage()) {
		redraw.queued = false;
		return;
	}

	if (redraw.has_commands) {
		RenderingSystem::get_singleton()->canvas_item_clear(get_canvas_item());
		redraw.has_commands = false;
	}
	if (is_visible_in_stage()) {
		_run_draw_pass();
	}
	redraw.queued = false; // Cleared last, so a queue_redraw() from _draw() does not loop.
}

void CanvasItem::_run_draw_pass() {
	drawing = true;
	if (oversampling.scale > 0 && _is_oversampling_with_scale()) {
		_hold_oversampling_level(oversampling.scale * get_viewport()->get_oversampling());
		TextSystem::set_current_drawn_item_oversampling(oversampling.held_level);
	} else {
		TextSystem::set_current_drawn_item_oversampling(get_viewport()->get_oversampling());
	}

	current_item_drawn = this;
	notification(NOTIFICATION_DRAW);
	emit_signal(SCENE_NAME(draw));
	ORBLIT_VIRTUAL_CALL(_draw);
	current_item_drawn = nullptr;

	TextSystem::set_current_drawn_item_oversampling(0.0);
	drawing = false;
	redraw.has_commands = true;
}

void CanvasItem::_hold_oversampling_level(double in_level) {
	if (oversampling.held_level == in_level) {
		return;
	}
	// The new level is referenced first, so a cache both levels share is never dropped in between.
	TS->reference_oversampling_level(in_level);
	DPITexture::reference_scaling_level(in_level);
	_release_oversampling_level();
	oversampling.held_level = in_level;
}

void CanvasItem::_release_oversampling_level() {
	if (oversampling.held_level > 0) {
		TS->unreference_oversampling_level(oversampling.held_level);
		DPITexture::unreference_scaling_level(oversampling.held_level);
		oversampling.held_level = -1.0;
	}
}

bool CanvasItem::_is_oversampling_with_scale() const {
	if (oversampling.mode == OVERSAMPLING_WITH_SCALE_PARENT_NODE) {
		const CanvasItem *parent_item = get_parent_item();
		if (parent_item) {
			return parent_item->_is_oversampling_with_scale();
		}
	}
	return oversampling.mode == OVERSAMPLING_WITH_SCALE_ENABLED;
}

void CanvasItem::_update_oversampling(bool in_propagate) {
	if (in_propagate) {
		for (CanvasItem *child : item_children) {
			if (!child->top_level && child->get_oversampling_with_scale() == OVERSAMPLING_WITH_SCALE_PARENT_NODE) {
				child->_update_oversampling(true);
			}
		}
	}
	if (!parent_visible_in_tree) {
		return;
	}

	const bool applies = _is_oversampling_with_scale();
	if (!applies) {
		oversampling.scale = -1.0;
	} else {
		const Size2 global_scale = get_global_transform().get_scale();
		const double scale = MAX(global_scale.x, global_scale.y);
		if (scale != oversampling.scale) {
			oversampling.scale = scale;
			queue_redraw();
		}
	}
	if (oversampling.applies != applies) {
		oversampling.applies = applies;
		queue_redraw();
	}
}

void CanvasItem::set_oversampling_with_scale(OversamplingWithScale in_mode) {
	if (oversampling.mode != in_mode) {
		oversampling.mode = in_mode;
		_update_oversampling(true);
	}
}
