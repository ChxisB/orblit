/**************************************************************************/
/*  canvas_item_textures.cpp                                              */

// Texture filter and repeat. An item set to follow its parent copies the value
// down the tree, so drawing never has to walk up.

#include "scene/stage/canvas_item.h"
#include "scene/stage/viewport.h"
#include "systems/rendering/rendering_system.h"

/* FILTER */

void CanvasItem::_refresh_texture_filter_cache() const {
	if (!is_inside_stage()) {
		return;
	}
	if (texture_filter != TEXTURE_FILTER_PARENT_NODE) {
		texture_filter_cache = RenderingSystemEnums::CanvasItemTextureFilter(texture_filter);
		return;
	}
	const CanvasItem *parent_item = get_parent_item();
	texture_filter_cache = parent_item ? parent_item->texture_filter_cache : RenderingSystemEnums::CANVAS_ITEM_TEXTURE_FILTER_DEFAULT;
}

void CanvasItem::_update_self_texture_filter(RenderingSystemEnums::CanvasItemTextureFilter in_texture_filter) {
	RenderingSystem::get_singleton()->canvas_item_set_default_texture_filter(get_canvas_item(), in_texture_filter);
	queue_redraw();
}

void CanvasItem::_update_texture_filter_changed(bool in_propagate) {
	if (!is_inside_stage()) {
		return;
	}
	_refresh_texture_filter_cache();
	_update_self_texture_filter(texture_filter_cache);
	if (in_propagate) {
		_propagate_texture_filter();
	}
}

void CanvasItem::_propagate_texture_filter() {
	for (Entity *child : iterate_children()) {
		if (CanvasItem *item = Object::cast_to<CanvasItem>(child)) {
			if (item->texture_filter == TEXTURE_FILTER_PARENT_NODE) {
				item->_update_texture_filter_changed(true);
			}
		} else if (Viewport *viewport = Object::cast_to<Viewport>(child)) {
			// A viewport can pass the setting on to its own items.
			if (viewport->get_default_canvas_item_texture_filter() == Viewport::DEFAULT_CANVAS_ITEM_TEXTURE_FILTER_PARENT_NODE) {
				viewport->_update_texture_filter_changed(true);
			}
		}
	}
}

void CanvasItem::set_texture_filter(TextureFilter in_texture_filter) {
	ERR_MAIN_THREAD_GUARD; // The change travels down the tree.
	RETURN_IF_BAD_INDEX(in_texture_filter, TEXTURE_FILTER_MAX);
	if (texture_filter == in_texture_filter) {
		return;
	}
	texture_filter = in_texture_filter;
	_update_texture_filter_changed(true);
	notify_property_list_changed();
}

CanvasItem::TextureFilter CanvasItem::get_texture_filter_in_tree() const {
	ERR_READ_THREAD_GUARD_V(TEXTURE_FILTER_NEAREST);
	_refresh_texture_filter_cache();
	return static_cast<TextureFilter>(texture_filter_cache);
}

/* REPEAT */

void CanvasItem::_refresh_texture_repeat_cache() const {
	if (!is_inside_stage()) {
		return;
	}
	if (texture_repeat != TEXTURE_REPEAT_PARENT_NODE) {
		texture_repeat_cache = RenderingSystemEnums::CanvasItemTextureRepeat(texture_repeat);
		return;
	}
	const CanvasItem *parent_item = get_parent_item();
	texture_repeat_cache = parent_item ? parent_item->texture_repeat_cache : RenderingSystemEnums::CANVAS_ITEM_TEXTURE_REPEAT_DEFAULT;
}

void CanvasItem::_update_self_texture_repeat(RenderingSystemEnums::CanvasItemTextureRepeat in_texture_repeat) {
	RenderingSystem::get_singleton()->canvas_item_set_default_texture_repeat(get_canvas_item(), in_texture_repeat);
	queue_redraw();
}

void CanvasItem::_update_texture_repeat_changed(bool in_propagate) {
	if (!is_inside_stage()) {
		return;
	}
	_refresh_texture_repeat_cache();
	_update_self_texture_repeat(texture_repeat_cache);
	if (in_propagate) {
		_propagate_texture_repeat();
	}
}

void CanvasItem::_propagate_texture_repeat() {
	for (Entity *child : iterate_children()) {
		if (CanvasItem *item = Object::cast_to<CanvasItem>(child)) {
			if (item->texture_repeat == TEXTURE_REPEAT_PARENT_NODE) {
				item->_update_texture_repeat_changed(true);
			}
		} else if (Viewport *viewport = Object::cast_to<Viewport>(child)) {
			if (viewport->get_default_canvas_item_texture_repeat() == Viewport::DEFAULT_CANVAS_ITEM_TEXTURE_REPEAT_PARENT_NODE) {
				viewport->_update_texture_repeat_changed(true);
			}
		}
	}
}

void CanvasItem::set_texture_repeat(TextureRepeat in_texture_repeat) {
	ERR_MAIN_THREAD_GUARD;
	RETURN_IF_BAD_INDEX(in_texture_repeat, TEXTURE_REPEAT_MAX);
	if (texture_repeat == in_texture_repeat) {
		return;
	}
	texture_repeat = in_texture_repeat;
	_update_texture_repeat_changed(true);
	notify_property_list_changed();
}

CanvasItem::TextureRepeat CanvasItem::get_texture_repeat_in_tree() const {
	ERR_READ_THREAD_GUARD_V(TEXTURE_REPEAT_DISABLED);
	_refresh_texture_repeat_cache();
	return static_cast<TextureRepeat>(texture_repeat_cache);
}
