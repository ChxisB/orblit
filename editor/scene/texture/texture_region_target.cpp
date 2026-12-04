/**************************************************************************/
/*  texture_region_target.cpp                                             */

#include "texture_region_target.h"

#include "editor/editor_undo_redo_manager.h"
#include "scene/planar/sprite_planar.h"
#include "scene/resources/atlas_texture.h"
#include "scene/resources/material.h"
#include "scene/resources/style_box_texture.h"
#include "scene/scene_string_names.h"
#include "scene/spatial/sprite_spatial.h"
#include "scene/stage/viewport.h"
#include "scene/ui/nine_patch_rect.h"

namespace {

CanvasItem::TextureFilter filter_from_material(BaseMaterial3D::TextureFilter p_filter) {
	switch (p_filter) {
		case BaseMaterial3D::TEXTURE_FILTER_NEAREST:
			return CanvasItem::TEXTURE_FILTER_NEAREST;
		case BaseMaterial3D::TEXTURE_FILTER_LINEAR:
			return CanvasItem::TEXTURE_FILTER_LINEAR;
		case BaseMaterial3D::TEXTURE_FILTER_NEAREST_WITH_MIPMAPS:
			return CanvasItem::TEXTURE_FILTER_NEAREST_WITH_MIPMAPS;
		case BaseMaterial3D::TEXTURE_FILTER_LINEAR_WITH_MIPMAPS:
			return CanvasItem::TEXTURE_FILTER_LINEAR_WITH_MIPMAPS;
		case BaseMaterial3D::TEXTURE_FILTER_NEAREST_WITH_MIPMAPS_ANISOTROPIC:
			return CanvasItem::TEXTURE_FILTER_NEAREST_WITH_MIPMAPS_ANISOTROPIC;
		case BaseMaterial3D::TEXTURE_FILTER_LINEAR_WITH_MIPMAPS_ANISOTROPIC:
			return CanvasItem::TEXTURE_FILTER_LINEAR_WITH_MIPMAPS_ANISOTROPIC;
		default:
			// Inheriting is resolved against the project default.
			return CanvasItem::TEXTURE_FILTER_PARENT_NODE;
	}
}

CanvasItem::TextureFilter filter_from_default(const Viewport *p_scene_root) {
	if (!p_scene_root) {
		return CanvasItem::TEXTURE_FILTER_NEAREST_WITH_MIPMAPS;
	}
	switch (p_scene_root->get_default_canvas_item_texture_filter()) {
		case Viewport::DEFAULT_CANVAS_ITEM_TEXTURE_FILTER_NEAREST:
			return CanvasItem::TEXTURE_FILTER_NEAREST;
		case Viewport::DEFAULT_CANVAS_ITEM_TEXTURE_FILTER_LINEAR:
			return CanvasItem::TEXTURE_FILTER_LINEAR;
		case Viewport::DEFAULT_CANVAS_ITEM_TEXTURE_FILTER_LINEAR_WITH_MIPMAPS:
			return CanvasItem::TEXTURE_FILTER_LINEAR_WITH_MIPMAPS;
		default:
			return CanvasItem::TEXTURE_FILTER_NEAREST_WITH_MIPMAPS;
	}
}

} // namespace

Object *TextureRegionTarget::_get_object() const {
	if (stylebox.is_valid()) {
		return stylebox.ptr();
	}
	if (atlas.is_valid()) {
		return atlas.ptr();
	}
	if (sprite_2d) {
		return sprite_2d;
	}
	if (sprite_3d) {
		return sprite_3d;
	}
	return ninepatch;
}

const char *TextureRegionTarget::_get_region_setter() const {
	return atlas.is_valid() ? "set_region" : "set_region_rect";
}

void TextureRegionTarget::watch(Object *p_object, const Callable &p_texture_changed, const Callable &p_region_changed) {
	sprite_2d = Object::cast_to<Sprite2D>(p_object);
	sprite_3d = Object::cast_to<Sprite3D>(p_object);
	ninepatch = Object::cast_to<NinePatchRect>(p_object);
	stylebox = Ref<StyleBoxTexture>(Object::cast_to<StyleBoxTexture>(p_object));
	atlas = Ref<AtlasTexture>(Object::cast_to<AtlasTexture>(p_object));

	if (stylebox.is_valid() || atlas.is_valid()) {
		Resource *resource = Object::cast_to<Resource>(p_object);
		resource->connect_changed(p_texture_changed);
		resource->connect_changed(p_region_changed);
	} else {
		p_object->connect(SCENE_NAME(texture_changed), p_texture_changed);
		p_object->connect(SCENE_NAME(item_rect_changed), p_region_changed);
	}
}

void TextureRegionTarget::release(const Callable &p_texture_changed, const Callable &p_region_changed) {
	if (stylebox.is_valid() || atlas.is_valid()) {
		Resource *resource = Object::cast_to<Resource>(_get_object());
		resource->disconnect_changed(p_texture_changed);
		resource->disconnect_changed(p_region_changed);
	} else if (Object *node = _get_object()) {
		node->disconnect(SCENE_NAME(texture_changed), p_texture_changed);
		node->disconnect(SCENE_NAME(item_rect_changed), p_region_changed);
	}

	sprite_2d = nullptr;
	sprite_3d = nullptr;
	ninepatch = nullptr;
	stylebox.unref();
	atlas.unref();
}

bool TextureRegionTarget::holds(const Entity *p_node) const {
	return p_node == sprite_2d || p_node == sprite_3d || p_node == ninepatch;
}

Ref<Texture2D> TextureRegionTarget::get_texture() const {
	if (sprite_2d) {
		return sprite_2d->get_texture();
	}
	if (sprite_3d) {
		return sprite_3d->get_texture();
	}
	if (ninepatch) {
		return ninepatch->get_texture();
	}
	if (stylebox.is_valid()) {
		return stylebox->get_texture();
	}
	return atlas.is_valid() ? atlas->get_atlas() : Ref<Texture2D>();
}

Rect2 TextureRegionTarget::get_stored_region() const {
	if (atlas.is_valid()) {
		return atlas->get_region();
	}
	if (stylebox.is_valid()) {
		return stylebox->get_region_rect();
	}
	if (ninepatch) {
		return ninepatch->get_region_rect();
	}
	if (sprite_2d) {
		return sprite_2d->get_region_rect();
	}
	return sprite_3d ? sprite_3d->get_region_rect() : Rect2();
}

Rect2 TextureRegionTarget::get_region() const {
	const Rect2 stored = get_stored_region();
	const Ref<Texture2D> texture = get_texture();
	if (stored == Rect2() && texture.is_valid()) {
		return Rect2(Vector2(), texture->get_size());
	}
	return stored;
}

void TextureRegionTarget::set_region(const Rect2 &p_region) {
	if (atlas.is_valid()) {
		atlas->set_region(p_region);
	} else if (stylebox.is_valid()) {
		stylebox->set_region_rect(p_region);
	} else if (ninepatch) {
		ninepatch->set_region_rect(p_region);
	} else if (sprite_2d) {
		sprite_2d->set_region_rect(p_region);
	} else if (sprite_3d) {
		sprite_3d->set_region_rect(p_region);
	}
}

float TextureRegionTarget::get_margin(Side p_side) const {
	if (ninepatch) {
		return ninepatch->get_patch_margin(p_side);
	}
	return stylebox.is_valid() ? stylebox->get_texture_margin(p_side) : 0.0f;
}

void TextureRegionTarget::set_margin(Side p_side, float p_width) {
	if (ninepatch) {
		ninepatch->set_patch_margin(p_side, p_width);
	} else if (stylebox.is_valid()) {
		stylebox->set_texture_margin(p_side, p_width);
	}
}

CanvasItem::TextureFilter TextureRegionTarget::_get_own_filter() const {
	if (ninepatch) {
		return ninepatch->get_texture_filter_in_tree();
	}
	if (sprite_2d) {
		return sprite_2d->get_texture_filter_in_tree();
	}
	if (sprite_3d) {
		return filter_from_material(sprite_3d->get_texture_filter());
	}
	return CanvasItem::TEXTURE_FILTER_NEAREST_WITH_MIPMAPS;
}

CanvasItem::TextureFilter TextureRegionTarget::get_texture_filter(const Viewport *p_scene_root) const {
	const CanvasItem::TextureFilter own = _get_own_filter();
	// Nodes that inherit all the way up end here.
	return own == CanvasItem::TEXTURE_FILTER_PARENT_NODE ? filter_from_default(p_scene_root) : own;
}

void TextureRegionTarget::add_region_change(EditorUndoRedoManager *p_undo_redo, const Rect2 &p_to, const Rect2 &p_from) const {
	Object *object = _get_object();
	if (!object) {
		return;
	}
	p_undo_redo->add_do_method(object, _get_region_setter(), p_to);
	p_undo_redo->add_undo_method(object, _get_region_setter(), p_from);
}

void TextureRegionTarget::add_margin_change(EditorUndoRedoManager *p_undo_redo, Side p_side, float p_from) const {
	if (!has_margins()) {
		return;
	}
	Object *object = _get_object();
	const char *setter = ninepatch ? "set_patch_margin" : "set_texture_margin";
	// A nine patch margin is a whole number, so it is recorded as one.
	const Variant current = ninepatch ? Variant(ninepatch->get_patch_margin(p_side)) : Variant(stylebox->get_texture_margin(p_side));
	p_undo_redo->add_do_method(object, setter, p_side, current);
	p_undo_redo->add_undo_method(object, setter, p_side, p_from);
	if (stylebox.is_valid()) {
		stylebox->emit_changed();
	}
}
