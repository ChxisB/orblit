/**************************************************************************/
/*  texture_region_target.h                                               */

#pragma once

#include "core/math/rect2.h"
#include "core/object/ref_counted.h"
#include "core/variant/callable.h"
#include "scene/stage/canvas_item.h"

class AtlasTexture;
class EditorUndoRedoManager;
class NinePatchRect;
class Sprite2D;
class Sprite3D;
class StyleBoxTexture;
class Texture2D;
class Viewport;

// The thing whose region is being edited. At most one of its pointers is set.
class TextureRegionTarget {
	Sprite2D *sprite_2d = nullptr;
	Sprite3D *sprite_3d = nullptr;
	NinePatchRect *ninepatch = nullptr;
	Ref<StyleBoxTexture> stylebox;
	Ref<AtlasTexture> atlas;

	[[nodiscard]] Object *_get_object() const;
	[[nodiscard]] const char *_get_region_setter() const;
	[[nodiscard]] CanvasItem::TextureFilter _get_own_filter() const;

public:
	// Follows the object with the two callables until release().
	void watch(Object *p_object, const Callable &p_texture_changed, const Callable &p_region_changed);
	void release(const Callable &p_texture_changed, const Callable &p_region_changed);

	[[nodiscard]] bool holds(const Entity *p_node) const;
	[[nodiscard]] Ref<Texture2D> get_texture() const;
	// The rect as saved. It is empty when the whole texture shows.
	[[nodiscard]] Rect2 get_stored_region() const;
	[[nodiscard]] Rect2 get_region() const;
	void set_region(const Rect2 &p_region);

	[[nodiscard]] bool has_margins() const { return ninepatch || stylebox.is_valid(); }
	[[nodiscard]] bool is_ninepatch() const { return ninepatch != nullptr; }
	// Zero for a target without margins.
	[[nodiscard]] float get_margin(Side p_side) const;
	void set_margin(Side p_side, float p_width);

	// The filter the target draws with, so the preview matches it.
	[[nodiscard]] CanvasItem::TextureFilter get_texture_filter(const Viewport *p_scene_root) const;

	// Both add to the action that is open on p_undo_redo.
	void add_region_change(EditorUndoRedoManager *p_undo_redo, const Rect2 &p_to, const Rect2 &p_from) const;
	void add_margin_change(EditorUndoRedoManager *p_undo_redo, Side p_side, float p_from) const;
};
