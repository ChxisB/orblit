/**************************************************************************/
/*  renderer_canvas_cull.cpp                                              */

#include "renderer_canvas_cull.h"

#include "core/config/engine.h"
#include "core/config/project_settings.h"
#include "core/math/geometry_planar.h"
#include "core/math/transform_interpolator.h"
#include "systems/rendering/renderer_viewport.h"
#include "systems/rendering/rendering_system_default.h"
#include "systems/rendering/rendering_system_globals.h"
#include "systems/rendering/storage/texture_storage.h"

// Use the same antialiasing feather size as StyleBoxFlat's default
// (but doubled, as it's specified for both sides here).
// This value is empirically determined to provide good antialiasing quality
// while not making lines appear too soft.
const static float FEATHER_SIZE = 1.25f;

static RendererCanvasCull *_canvas_cull_singleton = nullptr;

void RendererCanvasCull::_dependency_changed(Dependency::DependencyChangedNotification in_notification, DependencyTracker *in_tracker) {
	Item *item = (Item *)in_tracker->userdata;

	switch (in_notification) {
		case Dependency::DEPENDENCY_CHANGED_MATERIAL: {
			_canvas_cull_singleton->_item_queue_update(item, true);
		} break;
		default: {
		} break;
	}
}

void RendererCanvasCull::_dependency_deleted(const RID &in_dependency, DependencyTracker *in_tracker) {
	Item *item = (Item *)in_tracker->userdata;

	if (in_dependency == item->material) {
		_canvas_cull_singleton->canvas_item_set_material(item->self, RID());
	}
	_canvas_cull_singleton->_item_queue_update(item, true);
}

void RendererCanvasCull::_render_canvas_item_tree(RID in_to_render_target, Canvas::ChildItem *in_child_items, int in_child_item_count, const Transform2D &in_transform, const Rect2 &in_clip_rect, const Color &in_modulate, RendererCanvasRender::Light *in_lights, RendererCanvasRender::Light *in_directional_lights, RenderingSystemEnums::CanvasItemTextureFilter in_default_filter, RenderingSystemEnums::CanvasItemTextureRepeat in_default_repeat, bool in_snap_2d_vertices_to_pixel, uint32_t in_canvas_cull_mask, RenderingSystemTypes::RenderInfo *out_render_info) {
	RENDER_TIMESTAMP("Cull CanvasItem Tree");

	// This is used to avoid passing the camera transform down the rendering
	// function calls, as it won't be used in 99% of cases, because the camera
	// transform is normally concatenated with the item global transform.
	_current_camera_transform = in_transform;

	memset(z_list, 0, z_range * sizeof(RendererCanvasRender::Item *));
	memset(z_last_list, 0, z_range * sizeof(RendererCanvasRender::Item *));

	for (int i = 0; i < in_child_item_count; i++) {
		_cull_canvas_item(in_child_items[i].item, in_transform, in_clip_rect, Color(1, 1, 1, 1), 0, z_list, z_last_list, nullptr, nullptr, false, in_canvas_cull_mask, Point2(), 1, nullptr);
	}

	RendererCanvasRender::Item *list = nullptr;
	RendererCanvasRender::Item *list_end = nullptr;

	for (int i = 0; i < z_range; i++) {
		if (!z_list[i]) {
			continue;
		}
		if (!list) {
			list = z_list[i];
			list_end = z_last_list[i];
		} else {
			list_end->next = z_list[i];
			list_end = z_last_list[i];
		}
	}

	RENDER_TIMESTAMP("Render CanvasItems");

	bool sdf_flag;
	RSG::canvas_render->canvas_render_items(in_to_render_target, list, in_modulate, in_lights, in_directional_lights, in_transform, in_default_filter, in_default_repeat, in_snap_2d_vertices_to_pixel, sdf_flag, out_render_info);
	if (sdf_flag) {
		sdf_used = true;
	}
}

void RendererCanvasCull::_collect_ysort_children(RendererCanvasCull::Item *in_canvas_item, RendererCanvasCull::Item *in_material_owner, const Color &in_modulate, RendererCanvasCull::Item **out_items, int &out_index_arg, int &out_ysort_children_count, int in_z, uint32_t in_canvas_cull_mask) {
	int child_item_count = in_canvas_item->child_items.size();
	RendererCanvasCull::Item **child_items = in_canvas_item->child_items.ptrw();
	for (int i = 0; i < child_item_count; i++) {
		if (child_items[i]->visible) {
			if (child_items[i]->visibility_layer & in_canvas_cull_mask) {
				// To y-sort according to the item's final position, physics interpolation
				// and transform snapping need to be applied before y-sorting.
				Transform2D child_xform;
				if (!_interpolation_data.interpolation_enabled || !child_items[i]->interpolated || !child_items[i]->on_interpolate_transform_list) {
					child_xform = child_items[i]->xform_curr;
				} else {
					real_t f = Engine::get_singleton()->get_physics_interpolation_fraction();
					TransformInterpolator::interpolate_transform_2d(child_items[i]->xform_prev, child_items[i]->xform_curr, child_xform, f);
				}

				if (snapping_2d_transforms_to_pixel) {
					child_xform.columns[2] = (child_xform.columns[2] + Point2(0.5, 0.5)).floor();
				}

				out_items[out_index_arg] = child_items[i];
				child_items[i]->ysort_xform = in_canvas_item->ysort_xform * child_xform;
				child_items[i]->material_owner = child_items[i]->use_parent_material ? in_material_owner : nullptr;
				child_items[i]->ysort_modulate = in_modulate;
				child_items[i]->ysort_index = out_index_arg;
				child_items[i]->ysort_parent_abs_z_index = in_z;

				if (!child_items[i]->repeat_source) {
					child_items[i]->repeat_size = in_canvas_item->repeat_size;
					child_items[i]->repeat_times = in_canvas_item->repeat_times;
					child_items[i]->repeat_source_item = in_canvas_item->repeat_source_item;
				}

				// Y sorted canvas items are flattened into out_items. Calculate their absolute z index to use when rendering out_items.
				int abs_z = 0;
				if (child_items[i]->z_relative) {
					abs_z = CLAMP(in_z + child_items[i]->z_index, RenderingSystemEnums::CANVAS_ITEM_Z_MIN, RenderingSystemEnums::CANVAS_ITEM_Z_MAX);
				} else {
					abs_z = child_items[i]->z_index;
				}

				out_index_arg++;

				if (child_items[i]->sort_y) {
					_collect_ysort_children(child_items[i], child_items[i]->use_parent_material ? in_material_owner : child_items[i], in_modulate * child_items[i]->modulate, out_items, out_index_arg, out_ysort_children_count, abs_z, in_canvas_cull_mask);
				}
			} else {
				out_ysort_children_count--;
				if (child_items[i]->sort_y) {
					out_ysort_children_count -= child_items[i]->ysort_children_count;
				}
			}
		}
	}
}

int RendererCanvasCull::_count_ysort_children(RendererCanvasCull::Item *in_canvas_item) {
	int ysort_children_count = 0;
	int child_item_count = in_canvas_item->child_items.size();
	RendererCanvasCull::Item *const *child_items = in_canvas_item->child_items.ptr();
	for (int i = 0; i < child_item_count; i++) {
		if (child_items[i]->visible) {
			ysort_children_count++;
			if (child_items[i]->sort_y) {
				if (child_items[i]->ysort_children_count == -1) {
					child_items[i]->ysort_children_count = _count_ysort_children(child_items[i]);
				}
				ysort_children_count += child_items[i]->ysort_children_count;
			}
		}
	}
	return ysort_children_count;
}

void RendererCanvasCull::_mark_ysort_dirty(RendererCanvasCull::Item *ysort_owner) {
	do {
		ysort_owner->ysort_children_count = -1;
		ysort_owner = canvas_item_owner.owns(ysort_owner->parent) ? canvas_item_owner.get_or_null(ysort_owner->parent) : nullptr;
	} while (ysort_owner && ysort_owner->sort_y);
}

void RendererCanvasCull::_attach_canvas_item_for_draw(RendererCanvasCull::Item *ci, RendererCanvasCull::Item *in_canvas_clip, RendererCanvasRender::Item **out_z_list, RendererCanvasRender::Item **out_z_last_list, const Transform2D &in_transform, const Rect2 &in_clip_rect, Rect2 in_global_rect, const Color &in_modulate, int in_z, RendererCanvasCull::Item *in_material_owner, bool in_use_canvas_group, RendererCanvasRender::Item *out_canvas_group_from) {
	if (ci->copy_back_buffer) {
		ci->copy_back_buffer->screen_rect = in_transform.xform(ci->copy_back_buffer->rect).intersection(in_clip_rect);
	}

	if (in_use_canvas_group) {
		int zidx = in_z - RenderingSystemEnums::CANVAS_ITEM_Z_MIN;
		if (out_canvas_group_from == nullptr) {
			// no list before processing this item, means must put stuff in group from the beginning of list.
			out_canvas_group_from = out_z_list[zidx];
		} else {
			// there was a list before processing, so begin group from this one.
			out_canvas_group_from = out_canvas_group_from->next;
		}

		if (out_canvas_group_from) {
			// Has a place to begin the group from!

			//compute a global rect (in global coords) for children in the same z layer
			Rect2 rect_accum;
			RendererCanvasRender::Item *c = out_canvas_group_from;
			while (c) {
				if (c == out_canvas_group_from) {
					rect_accum = c->global_rect_cache;
				} else {
					rect_accum = rect_accum.merge(c->global_rect_cache);
				}

				c = c->next;
			}

			// We have two choices now, if user has drawn something, we must assume users wants to draw the "mask", so compute the size based on this.
			// If nothing has been drawn, we just take it over and draw it ourselves.
			if (ci->canvas_group->fit_empty && (ci->commands == nullptr || (ci->commands->next == nullptr && ci->commands->type == RendererCanvasCull::Item::Command::TYPE_RECT && (static_cast<RendererCanvasCull::Item::CommandRect *>(ci->commands)->flags & RendererCanvasRender::CANVAS_RECT_IS_GROUP)))) {
				// No commands, or sole command is the one used to draw, so we (re)create the draw command.
				ci->clear();

				if (rect_accum == Rect2()) {
					rect_accum.size = Size2(1, 1);
				}

				rect_accum = rect_accum.grow(ci->canvas_group->fit_margin);

				//draw it?
				RendererCanvasRender::Item::CommandRect *crect = ci->alloc_command<RendererCanvasRender::Item::CommandRect>();

				crect->flags = RendererCanvasRender::CANVAS_RECT_IS_GROUP; // so we can recognize it later
				crect->rect = in_transform.affine_inverse().xform(rect_accum);
				crect->modulate = Color(1, 1, 1, 1);

				//the global rect is used to do the copying, so update it
				in_global_rect = rect_accum.grow(ci->canvas_group->clear_margin); //grow again by clear margin
				in_global_rect.position += in_clip_rect.position;
			} else {
				in_global_rect.position -= in_clip_rect.position;

				in_global_rect = in_global_rect.merge(rect_accum); //must use both rects for this
				in_global_rect = in_global_rect.grow(ci->canvas_group->clear_margin); //grow by clear margin

				in_global_rect.position += in_clip_rect.position;
			}

			// Very important that this is cleared after used in RendererCanvasRender to avoid
			// potential crashes.
			out_canvas_group_from->canvas_group_owner = ci;
		}
	}

	if (((ci->commands != nullptr || ci->visibility_notifier) && in_clip_rect.intersects(in_global_rect, true)) || ci->vp_render || ci->copy_back_buffer) {
		// Something to draw?

		if (ci->update_when_visible) {
			RenderingSystemDefault::redraw_request();
		}

		if (ci->commands != nullptr || ci->copy_back_buffer) {
			ci->final_transform = !ci->use_identity_transform ? in_transform : _current_camera_transform;
			ci->final_modulate = in_modulate * ci->self_modulate;
			ci->global_rect_cache = in_global_rect;
			ci->global_rect_cache.position -= in_clip_rect.position;
			ci->light_masked = false;

			int zidx = in_z - RenderingSystemEnums::CANVAS_ITEM_Z_MIN;

			if (out_z_last_list[zidx]) {
				out_z_last_list[zidx]->next = ci;
				out_z_last_list[zidx] = ci;

			} else {
				out_z_list[zidx] = ci;
				out_z_last_list[zidx] = ci;
			}

			ci->z_final = in_z;

			ci->next = nullptr;
		}

		if (ci->visibility_notifier) {
			if (!ci->visibility_notifier->visible_element.in_list()) {
				visibility_notifier_list.add(&ci->visibility_notifier->visible_element);
				ci->visibility_notifier->just_visible = true;
			}

			ci->visibility_notifier->visible_in_frame = RSG::rasterizer->get_frame_number();
		}
	} else if (ci->repeat_source) {
		// If repeat source does not draw itself it still needs transform updated as its child items' repeat offsets are relative to it.
		ci->final_transform = in_transform;
	}
}

void RendererCanvasCull::_cull_canvas_item(Item *in_canvas_item, const Transform2D &in_parent_xform, const Rect2 &in_clip_rect, const Color &in_modulate, int in_z, RendererCanvasRender::Item **out_z_list, RendererCanvasRender::Item **out_z_last_list, Item *in_canvas_clip, Item *in_material_owner, bool in_is_already_y_sorted, uint32_t in_canvas_cull_mask, const Point2 &in_repeat_size, int in_repeat_times, RendererCanvasRender::Item *in_repeat_source_item) {
	Item *ci = in_canvas_item;

	if (!ci->visible) {
		return;
	}

	if (!(ci->visibility_layer & in_canvas_cull_mask)) {
		return;
	}

	if (ci->children_order_dirty) {
		ci->child_items.sort_custom<ItemIndexSort>();
		ci->children_order_dirty = false;
	}

	if (ci->use_parent_material && in_material_owner) {
		ci->material_owner = in_material_owner;
	} else {
		in_material_owner = ci;
		ci->material_owner = nullptr;
	}

	Color modulate = ci->modulate * in_modulate;

	if (modulate.a < 0.007) {
		return;
	}

	Rect2 rect = ci->get_rect();

	if (ci->visibility_notifier) {
		if (ci->visibility_notifier->area.size != Vector2()) {
			rect = rect.merge(ci->visibility_notifier->area);
		}
	}

	// Always calculate final transform as if not using identity xform.
	// This is so the expected transform is passed to children.
	// However, if use_identity_xform is set,
	// we can override the transform for rendering purposes for this item only.
	Transform2D self_xform;
	Transform2D final_xform;
	if (in_is_already_y_sorted) {
		// Y-sorted item's final transform is calculated before y-sorting,
		// and is passed as `in_parent_xform` afterwards. No need to recalculate.
		final_xform = in_parent_xform;
	} else {
		if (!_interpolation_data.interpolation_enabled || !ci->interpolated || !ci->on_interpolate_transform_list) {
			self_xform = ci->xform_curr;
		} else {
			real_t f = Engine::get_singleton()->get_physics_interpolation_fraction();
			TransformInterpolator::interpolate_transform_2d(ci->xform_prev, ci->xform_curr, self_xform, f);
		}

		Transform2D parent_xform = in_parent_xform;

		if (snapping_2d_transforms_to_pixel) {
			self_xform.columns[2] = (self_xform.columns[2] + Point2(0.5, 0.5)).floor();
			parent_xform.columns[2] = (parent_xform.columns[2] + Point2(0.5, 0.5)).floor();
		}

		final_xform = parent_xform * self_xform;
	}

	Point2 repeat_size = in_repeat_size;
	int repeat_times = in_repeat_times;
	RendererCanvasRender::Item *repeat_source_item = in_repeat_source_item;

	if (ci->repeat_source) {
		repeat_size = ci->repeat_size;
		repeat_times = ci->repeat_times;
		repeat_source_item = ci;
	} else {
		ci->repeat_size = repeat_size;
		ci->repeat_times = repeat_times;
		ci->repeat_source_item = repeat_source_item;
	}

	Rect2 global_rect;
	if (!in_canvas_item->use_identity_transform) {
		global_rect = final_xform.xform(rect);
	} else {
		global_rect = _current_camera_transform.xform(rect);
	}
	if (repeat_source_item && (repeat_size.x || repeat_size.y)) {
		// Top-left repeated rect.
		Rect2 corner_rect = global_rect;
		corner_rect.position -= repeat_source_item->final_transform.basis_xform((repeat_times / 2) * repeat_size);
		global_rect = corner_rect;

		// Plus top-right repeated rect.
		Size2 size_x_offset = repeat_source_item->final_transform.basis_xform(repeat_times * Size2(repeat_size.x, 0));
		corner_rect.position += size_x_offset;
		global_rect = global_rect.merge(corner_rect);

		// Plus bottom-right repeated rect.
		corner_rect.position += repeat_source_item->final_transform.basis_xform(repeat_times * Size2(0, repeat_size.y));
		global_rect = global_rect.merge(corner_rect);

		// Plus bottom-left repeated rect.
		corner_rect.position -= size_x_offset;
		global_rect = global_rect.merge(corner_rect);
	}
	global_rect.position += in_clip_rect.position;

	int child_item_count = ci->child_items.size();
	Item **child_items = ci->child_items.ptrw();

	if (ci->clip) {
		if (in_canvas_clip != nullptr) {
			ci->final_clip_rect = in_canvas_clip->final_clip_rect.intersection(global_rect);
		} else {
			ci->final_clip_rect = in_clip_rect.intersection(global_rect);
		}
		if (ci->final_clip_rect.size.width < 0.5 || ci->final_clip_rect.size.height < 0.5) {
			// The clip rect area is 0, so don't draw the item.
			return;
		}
		ci->final_clip_rect.position = ci->final_clip_rect.position.round();
		ci->final_clip_rect.size = ci->final_clip_rect.size.round();
		ci->final_clip_owner = ci;

	} else {
		ci->final_clip_owner = in_canvas_clip;
	}

	int parent_z = in_z;
	if (ci->z_relative) {
		in_z = CLAMP(in_z + ci->z_index, RenderingSystemEnums::CANVAS_ITEM_Z_MIN, RenderingSystemEnums::CANVAS_ITEM_Z_MAX);
	} else {
		in_z = ci->z_index;
	}

	if (ci->sort_y) {
		if (!in_is_already_y_sorted) {
			if (ci->ysort_children_count == -1) {
				ci->ysort_children_count = _count_ysort_children(ci);
			}

			child_item_count = ci->ysort_children_count + 1;
			child_items = (Item **)alloca(child_item_count * sizeof(Item *));

			ci->ysort_xform = Transform2D();
			ci->ysort_modulate = Color(ci->modulate[0] ? 1 / ci->modulate[0] : 0, ci->modulate[1] ? 1 / ci->modulate[1] : 0, ci->modulate[2] ? 1 / ci->modulate[2] : 0, ci->modulate[3] ? 1 / ci->modulate[3] : 0);
			ci->ysort_index = 0;
			ci->ysort_parent_abs_z_index = parent_z;
			child_items[0] = ci;
			int i = 1;
			_collect_ysort_children(ci, in_material_owner, Color(1, 1, 1, 1), child_items, i, child_item_count, in_z, in_canvas_cull_mask);

			SortArray<Item *, ItemYSort> sorter;
			sorter.sort(child_items, child_item_count);

			for (i = 0; i < child_item_count; i++) {
				_cull_canvas_item(child_items[i], final_xform * child_items[i]->ysort_xform, in_clip_rect, modulate * child_items[i]->ysort_modulate, child_items[i]->ysort_parent_abs_z_index, out_z_list, out_z_last_list, (Item *)ci->final_clip_owner, (Item *)child_items[i]->material_owner, true, in_canvas_cull_mask, child_items[i]->repeat_size, child_items[i]->repeat_times, child_items[i]->repeat_source_item);
			}
		} else {
			RendererCanvasRender::Item *canvas_group_from = nullptr;
			bool use_canvas_group = ci->canvas_group != nullptr && (ci->canvas_group->fit_empty || ci->commands != nullptr);
			if (use_canvas_group) {
				int zidx = in_z - RenderingSystemEnums::CANVAS_ITEM_Z_MIN;
				canvas_group_from = out_z_last_list[zidx];
			}

			_attach_canvas_item_for_draw(ci, in_canvas_clip, out_z_list, out_z_last_list, final_xform, in_clip_rect, global_rect, modulate, in_z, in_material_owner, use_canvas_group, canvas_group_from);
		}
	} else {
		RendererCanvasRender::Item *canvas_group_from = nullptr;
		bool use_canvas_group = ci->canvas_group != nullptr && (ci->canvas_group->fit_empty || ci->commands != nullptr);
		if (use_canvas_group) {
			int zidx = in_z - RenderingSystemEnums::CANVAS_ITEM_Z_MIN;
			canvas_group_from = out_z_last_list[zidx];
		}

		for (int i = 0; i < child_item_count; i++) {
			if (!child_items[i]->behind && !use_canvas_group) {
				continue;
			}
			_cull_canvas_item(child_items[i], final_xform, in_clip_rect, modulate, in_z, out_z_list, out_z_last_list, (Item *)ci->final_clip_owner, in_material_owner, false, in_canvas_cull_mask, repeat_size, repeat_times, repeat_source_item);
		}
		_attach_canvas_item_for_draw(ci, in_canvas_clip, out_z_list, out_z_last_list, final_xform, in_clip_rect, global_rect, modulate, in_z, in_material_owner, use_canvas_group, canvas_group_from);
		for (int i = 0; i < child_item_count; i++) {
			if (child_items[i]->behind || use_canvas_group) {
				continue;
			}
			_cull_canvas_item(child_items[i], final_xform, in_clip_rect, modulate, in_z, out_z_list, out_z_last_list, (Item *)ci->final_clip_owner, in_material_owner, false, in_canvas_cull_mask, repeat_size, repeat_times, repeat_source_item);
		}
	}
}

void RendererCanvasCull::render_canvas(RID in_render_target, Canvas *in_canvas, const Transform2D &in_transform, RendererCanvasRender::Light *in_lights, RendererCanvasRender::Light *in_directional_lights, const Rect2 &in_clip_rect, RenderingSystemEnums::CanvasItemTextureFilter in_default_filter, RenderingSystemEnums::CanvasItemTextureRepeat in_default_repeat, bool in_snap_2d_transforms_to_pixel, bool in_snap_2d_vertices_to_pixel, uint32_t canvas_cull_mask, RenderingSystemTypes::RenderInfo *out_render_info) {
	sdf_used = false;
	snapping_2d_transforms_to_pixel = in_snap_2d_transforms_to_pixel;

	if (in_canvas->children_order_dirty) {
		in_canvas->child_items.sort();
		in_canvas->children_order_dirty = false;
	}

	int l = in_canvas->child_items.size();
	Canvas::ChildItem *ci = in_canvas->child_items.ptrw();

	_render_canvas_item_tree(in_render_target, ci, l, in_transform, in_clip_rect, in_canvas->modulate, in_lights, in_directional_lights, in_default_filter, in_default_repeat, in_snap_2d_vertices_to_pixel, canvas_cull_mask, out_render_info);
}

bool RendererCanvasCull::was_sdf_used() {
	return sdf_used;
}

RID RendererCanvasCull::canvas_allocate() {
	return canvas_owner.allocate_rid();
}
void RendererCanvasCull::canvas_initialize(RID in_rid) {
	canvas_owner.initialize_rid(in_rid);
}

void RendererCanvasCull::canvas_set_item_mirroring(RID in_canvas, RID in_item, const Point2 &in_mirroring) {
	Canvas *canvas = canvas_owner.get_or_null(in_canvas);
	RETURN_IF_NULL(canvas);
	Item *canvas_item = canvas_item_owner.get_or_null(in_item);
	RETURN_IF_NULL(canvas_item);

	int idx = canvas->find_item(canvas_item);
	RETURN_IF(idx == -1);

	bool is_repeat_source = (in_mirroring.x || in_mirroring.y);
	canvas_item->repeat_source = is_repeat_source;
	canvas_item->repeat_source_item = is_repeat_source ? canvas_item : nullptr;
	canvas_item->repeat_size = in_mirroring;
	canvas_item->repeat_times = 1;
}

void RendererCanvasCull::canvas_set_item_repeat(RID in_item, const Point2 &in_repeat_size, int in_repeat_times) {
	RETURN_IF(in_repeat_times < 0);
	Item *canvas_item = canvas_item_owner.get_or_null(in_item);
	RETURN_IF_NULL(canvas_item);

	bool is_repeat_source = (in_repeat_size.x || in_repeat_size.y) && in_repeat_times;
	canvas_item->repeat_source = is_repeat_source;
	canvas_item->repeat_source_item = is_repeat_source ? canvas_item : nullptr;
	canvas_item->repeat_size = in_repeat_size;
	canvas_item->repeat_times = in_repeat_times;
}

void RendererCanvasCull::canvas_set_modulate(RID in_canvas, const Color &in_color) {
	Canvas *canvas = canvas_owner.get_or_null(in_canvas);
	RETURN_IF_NULL(canvas);
	canvas->modulate = in_color;
}

void RendererCanvasCull::canvas_set_disable_scale(bool in_disable) {
	disable_scale = in_disable;
}

void RendererCanvasCull::canvas_set_parent(RID in_canvas, RID in_parent, float in_scale) {
	Canvas *canvas = canvas_owner.get_or_null(in_canvas);
	RETURN_IF_NULL(canvas);

	canvas->parent = in_parent;
	canvas->parent_scale = in_scale;
}

RID RendererCanvasCull::canvas_item_allocate() {
	return canvas_item_owner.allocate_rid();
}
void RendererCanvasCull::canvas_item_initialize(RID in_rid) {
	canvas_item_owner.initialize_rid(in_rid);
	Item *instance = canvas_item_owner.get_or_null(in_rid);
	instance->self = in_rid;
}

void RendererCanvasCull::canvas_item_set_parent(RID in_item, RID in_parent) {
	Item *canvas_item = canvas_item_owner.get_or_null(in_item);
	RETURN_IF_NULL(canvas_item);

	if (canvas_item->parent.is_valid()) {
		if (canvas_owner.owns(canvas_item->parent)) {
			Canvas *canvas = canvas_owner.get_or_null(canvas_item->parent);
			canvas->erase_item(canvas_item);
		} else if (canvas_item_owner.owns(canvas_item->parent)) {
			Item *item_owner = canvas_item_owner.get_or_null(canvas_item->parent);
			item_owner->child_items.erase(canvas_item);

			if (item_owner->sort_y) {
				_mark_ysort_dirty(item_owner);
			}
		}

		canvas_item->parent = RID();
	}

	if (in_parent.is_valid()) {
		if (canvas_owner.owns(in_parent)) {
			Canvas *canvas = canvas_owner.get_or_null(in_parent);
			Canvas::ChildItem ci;
			ci.item = canvas_item;
			canvas->child_items.push_back(ci);
			canvas->children_order_dirty = true;
		} else if (canvas_item_owner.owns(in_parent)) {
			Item *item_owner = canvas_item_owner.get_or_null(in_parent);
			item_owner->child_items.push_back(canvas_item);
			item_owner->children_order_dirty = true;

			if (item_owner->sort_y) {
				_mark_ysort_dirty(item_owner);
			}

		} else {
			RETURN_AFTER_ERROR_MSG("Invalid parent.");
		}
	}

	canvas_item->parent = in_parent;
}

void RendererCanvasCull::canvas_item_set_visible(RID in_item, bool in_visible) {
	Item *canvas_item = canvas_item_owner.get_or_null(in_item);
	RETURN_IF_NULL(canvas_item);

	canvas_item->visible = in_visible;

	_mark_ysort_dirty(canvas_item);
}

void RendererCanvasCull::canvas_item_set_light_mask(RID in_item, int in_mask_arg) {
	Item *canvas_item = canvas_item_owner.get_or_null(in_item);
	RETURN_IF_NULL(canvas_item);

	canvas_item->light_mask = in_mask_arg;
}

void RendererCanvasCull::canvas_item_set_transform(RID in_item, const Transform2D &in_transform) {
	Item *canvas_item = canvas_item_owner.get_or_null(in_item);
	RETURN_IF_NULL(canvas_item);

	if (_interpolation_data.interpolation_enabled && canvas_item->interpolated) {
		if (!canvas_item->on_interpolate_transform_list) {
			_interpolation_data.canvas_item_transform_update_list_curr->push_back(in_item);
			canvas_item->on_interpolate_transform_list = true;
		} else {
			ASSERT_IN_DEV_BUILD(_interpolation_data.canvas_item_transform_update_list_curr->size() > 0);
		}
	}

	canvas_item->xform_curr = in_transform;
}

void RendererCanvasCull::canvas_item_set_visibility_layer(RID in_item, uint32_t in_visibility_layer) {
	Item *canvas_item = canvas_item_owner.get_or_null(in_item);
	RETURN_IF_NULL(canvas_item);

	canvas_item->visibility_layer = in_visibility_layer;
}

uint32_t RendererCanvasCull::canvas_item_get_visibility_layer(RID in_item) {
	Item *canvas_item = canvas_item_owner.get_or_null(in_item);
	if (!canvas_item) {
		return 0;
	}
	return canvas_item->visibility_layer;
}

void RendererCanvasCull::canvas_item_set_clip(RID in_item, bool in_clip) {
	Item *canvas_item = canvas_item_owner.get_or_null(in_item);
	RETURN_IF_NULL(canvas_item);

	canvas_item->clip = in_clip;
}

void RendererCanvasCull::canvas_item_set_distance_field_mode(RID in_item, bool in_enable) {
	Item *canvas_item = canvas_item_owner.get_or_null(in_item);
	RETURN_IF_NULL(canvas_item);

	canvas_item->distance_field = in_enable;
}

void RendererCanvasCull::canvas_item_set_custom_rect(RID in_item, bool in_custom_rect, const Rect2 &in_rect_arg) {
	Item *canvas_item = canvas_item_owner.get_or_null(in_item);
	RETURN_IF_NULL(canvas_item);

	canvas_item->custom_rect = in_custom_rect;
	canvas_item->rect = in_rect_arg;
}

void RendererCanvasCull::canvas_item_set_modulate(RID in_item, const Color &in_color) {
	Item *canvas_item = canvas_item_owner.get_or_null(in_item);
	RETURN_IF_NULL(canvas_item);

	canvas_item->modulate = in_color;
}

void RendererCanvasCull::canvas_item_set_self_modulate(RID in_item, const Color &in_color) {
	Item *canvas_item = canvas_item_owner.get_or_null(in_item);
	RETURN_IF_NULL(canvas_item);

	canvas_item->self_modulate = in_color;
}

void RendererCanvasCull::canvas_item_set_draw_behind_parent(RID in_item, bool in_enable) {
	Item *canvas_item = canvas_item_owner.get_or_null(in_item);
	RETURN_IF_NULL(canvas_item);

	canvas_item->behind = in_enable;
}

void RendererCanvasCull::canvas_item_set_use_identity_transform(RID in_item, bool in_enable) {
	Item *canvas_item = canvas_item_owner.get_or_null(in_item);
	RETURN_IF_NULL(canvas_item);

	canvas_item->use_identity_transform = in_enable;
}

void RendererCanvasCull::canvas_item_set_update_when_visible(RID in_item, bool in_update) {
	Item *canvas_item = canvas_item_owner.get_or_null(in_item);
	RETURN_IF_NULL(canvas_item);

	canvas_item->update_when_visible = in_update;
}

// Compensate the width added by the antialiasing feather by reducing the base line width.
// For line widths lower than or equal to 1.0, this is done with a multiplier,
// while line widths greater than 1.0 use a constant offset clamped to a width of 1.0.
// While the offset is not equal to `FEATHER_SIZE`, this is empirically determined
// to give a good result on various foreground/background colors.
// This method assumes the check for whether the line is antialiased
// has already been done.
float RendererCanvasCull::canvas_item_get_compensated_antialiasing_width(float in_width_arg) const {
	if (in_width_arg > 0.0f) {
		if (in_width_arg <= (FEATHER_SIZE * 2.0f + CMP_EPSILON)) {
			return in_width_arg * 0.5f;
		} else if (in_width_arg <= (FEATHER_SIZE * 4.0f + CMP_EPSILON)) {
			// Progressively lerp between the two methods (multiplier and offset).
			return Math::remap(in_width_arg, FEATHER_SIZE * 2.0f, FEATHER_SIZE * 4.0f, in_width_arg * 0.5f, in_width_arg - FEATHER_SIZE * 0.5f);
		} else {
			// Use a constant offset.
			return in_width_arg - FEATHER_SIZE * 0.5f;
		}
	}

	return in_width_arg;
}

void RendererCanvasCull::canvas_item_add_line(RID in_item, const Point2 &in_from, const Point2 &in_to, const Color &in_color, float in_width_arg, bool in_antialiased) {
	Item *canvas_item = canvas_item_owner.get_or_null(in_item);
	RETURN_IF_NULL(canvas_item);

	Item::CommandPrimitive *line = canvas_item->alloc_command<Item::CommandPrimitive>();
	RETURN_IF_NULL(line);

	Vector2 diff = (in_from - in_to);
	Vector2 dir = diff.orthogonal().normalized();

	if (in_antialiased) {
		in_width_arg = canvas_item_get_compensated_antialiasing_width(in_width_arg);
	}

	Vector2 t = dir * in_width_arg * 0.5;

	Vector2 begin_left;
	Vector2 begin_right;
	Vector2 end_left;
	Vector2 end_right;

	if (in_width_arg >= 0.0) {
		begin_left = in_from + t;
		begin_right = in_from - t;
		end_left = in_to + t;
		end_right = in_to - t;

		line->points[0] = begin_left;
		line->points[1] = begin_right;
		line->points[2] = end_right;
		line->points[3] = end_left;
		line->point_count = 4;
	} else {
		begin_left = in_from;
		begin_right = in_from;
		end_left = in_to;
		end_right = in_to;

		line->points[0] = in_from;
		line->points[1] = in_to;
		line->point_count = 2;
	}
	for (uint32_t i = 0; i < line->point_count; i++) {
		line->colors[i] = in_color;
	}

	if (in_antialiased) {
		float border_size = FEATHER_SIZE;

		if (0.0f <= in_width_arg && in_width_arg < 1.0f) {
			border_size *= in_width_arg;
		}
		Vector2 dir2 = diff.normalized();

		Vector2 border = dir * border_size;
		Vector2 border2 = dir2 * border_size;

		Color transparent = Color(in_color, 0.0);

		{
			Item::CommandPrimitive *left_border = canvas_item->alloc_command<Item::CommandPrimitive>();
			RETURN_IF_NULL(left_border);

			left_border->points[0] = begin_left;
			left_border->points[1] = begin_left + border;
			left_border->points[2] = end_left + border;
			left_border->points[3] = end_left;

			left_border->colors[0] = in_color;
			left_border->colors[1] = transparent;
			left_border->colors[2] = transparent;
			left_border->colors[3] = in_color;

			left_border->point_count = 4;
		}
		{
			Item::CommandPrimitive *right_border = canvas_item->alloc_command<Item::CommandPrimitive>();
			RETURN_IF_NULL(right_border);

			right_border->points[0] = begin_right;
			right_border->points[1] = begin_right - border;
			right_border->points[2] = end_right - border;
			right_border->points[3] = end_right;

			right_border->colors[0] = in_color;
			right_border->colors[1] = transparent;
			right_border->colors[2] = transparent;
			right_border->colors[3] = in_color;

			right_border->point_count = 4;
		}
		{
			Item::CommandPrimitive *top_border = canvas_item->alloc_command<Item::CommandPrimitive>();
			RETURN_IF_NULL(top_border);

			top_border->points[0] = begin_left;
			top_border->points[1] = begin_left + border2;
			top_border->points[2] = begin_right + border2;
			top_border->points[3] = begin_right;

			top_border->colors[0] = in_color;
			top_border->colors[1] = transparent;
			top_border->colors[2] = transparent;
			top_border->colors[3] = in_color;

			top_border->point_count = 4;
		}
		{
			Item::CommandPrimitive *bottom_border = canvas_item->alloc_command<Item::CommandPrimitive>();
			RETURN_IF_NULL(bottom_border);

			bottom_border->points[0] = end_left;
			bottom_border->points[1] = end_left - border2;
			bottom_border->points[2] = end_right - border2;
			bottom_border->points[3] = end_right;

			bottom_border->colors[0] = in_color;
			bottom_border->colors[1] = transparent;
			bottom_border->colors[2] = transparent;
			bottom_border->colors[3] = in_color;

			bottom_border->point_count = 4;
		}
		{
			Item::CommandPrimitive *top_left_corner = canvas_item->alloc_command<Item::CommandPrimitive>();
			RETURN_IF_NULL(top_left_corner);

			top_left_corner->points[0] = begin_left;
			top_left_corner->points[1] = begin_left + border2;
			top_left_corner->points[2] = begin_left + border + border2;
			top_left_corner->points[3] = begin_left + border;

			top_left_corner->colors[0] = in_color;
			top_left_corner->colors[1] = transparent;
			top_left_corner->colors[2] = transparent;
			top_left_corner->colors[3] = transparent;

			top_left_corner->point_count = 4;
		}
		{
			Item::CommandPrimitive *top_right_corner = canvas_item->alloc_command<Item::CommandPrimitive>();
			RETURN_IF_NULL(top_right_corner);

			top_right_corner->points[0] = begin_right;
			top_right_corner->points[1] = begin_right + border2;
			top_right_corner->points[2] = begin_right - border + border2;
			top_right_corner->points[3] = begin_right - border;

			top_right_corner->colors[0] = in_color;
			top_right_corner->colors[1] = transparent;
			top_right_corner->colors[2] = transparent;
			top_right_corner->colors[3] = transparent;

			top_right_corner->point_count = 4;
		}
		{
			Item::CommandPrimitive *bottom_left_corner = canvas_item->alloc_command<Item::CommandPrimitive>();
			RETURN_IF_NULL(bottom_left_corner);

			bottom_left_corner->points[0] = end_left;
			bottom_left_corner->points[1] = end_left - border2;
			bottom_left_corner->points[2] = end_left + border - border2;
			bottom_left_corner->points[3] = end_left + border;

			bottom_left_corner->colors[0] = in_color;
			bottom_left_corner->colors[1] = transparent;
			bottom_left_corner->colors[2] = transparent;
			bottom_left_corner->colors[3] = transparent;

			bottom_left_corner->point_count = 4;
		}
		{
			Item::CommandPrimitive *bottom_right_corner = canvas_item->alloc_command<Item::CommandPrimitive>();
			RETURN_IF_NULL(bottom_right_corner);

			bottom_right_corner->points[0] = end_right;
			bottom_right_corner->points[1] = end_right - border2;
			bottom_right_corner->points[2] = end_right - border - border2;
			bottom_right_corner->points[3] = end_right - border;

			bottom_right_corner->colors[0] = in_color;
			bottom_right_corner->colors[1] = transparent;
			bottom_right_corner->colors[2] = transparent;
			bottom_right_corner->colors[3] = transparent;

			bottom_right_corner->point_count = 4;
		}
	}
}

static Vector2 compute_polyline_segment_dir(const Vector<Point2> &in_points_arg, int in_index, const Vector2 &in_prev_segment_dir) {
	int point_count = in_points_arg.size();

	bool is_last_point = (in_index == point_count - 1);

	Vector2 segment_dir;

	if (is_last_point) {
		segment_dir = in_prev_segment_dir;
	} else {
		segment_dir = (in_points_arg[in_index + 1] - in_points_arg[in_index]).normalized();

		if (segment_dir.is_zero_approx()) {
			segment_dir = in_prev_segment_dir;
		}
	}

	return segment_dir;
}

static Vector2 compute_polyline_edge_offset_clamped(const Vector2 &in_segment_dir, const Vector2 &in_prev_segment_dir) {
	Vector2 bisector;
	float length = 1.0f;

	bisector = (in_prev_segment_dir * in_segment_dir.length() - in_segment_dir * in_prev_segment_dir.length()).normalized();

	float angle = std::atan2(bisector.cross(in_prev_segment_dir), bisector.dot(in_prev_segment_dir));
	float sin_angle = std::sin(angle);

	if (!Math::is_zero_approx(sin_angle) && !in_segment_dir.is_equal_approx(in_prev_segment_dir)) {
		length = 1.0f / sin_angle;
		length = CLAMP(length, -3.0f, 3.0f);
	} else {
		bisector = in_segment_dir.orthogonal();
	}

	if (bisector.is_zero_approx()) {
		bisector = in_segment_dir.orthogonal();
	}

	return bisector * length;
}

void RendererCanvasCull::canvas_item_add_polyline(RID in_item, const Vector<Point2> &in_points_arg, const Vector<Color> &in_colors, float in_width_arg, bool in_antialiased) {
	RETURN_IF(in_points_arg.size() < 2);
	Item *canvas_item = canvas_item_owner.get_or_null(in_item);
	RETURN_IF_NULL(canvas_item);

	Color color = Color(1, 1, 1, 1);

	Vector<int> indices;
	int point_count = in_points_arg.size();

	Item::CommandPolygon *pline = canvas_item->alloc_command<Item::CommandPolygon>();
	RETURN_IF_NULL(pline);

	if (in_antialiased) {
		in_width_arg = canvas_item_get_compensated_antialiasing_width(in_width_arg);
	}

	if (in_width_arg < 0) {
		if (in_antialiased) {
			PRINT_WARNING("Antialiasing is not supported for thin polylines drawn using line strips (`p_width < 0`).");
		}

		pline->primitive = RenderingSystemEnums::PRIMITIVE_LINE_STRIP;

		if (in_colors.size() == 1 || in_colors.size() == point_count) {
			pline->polygon.create(indices, in_points_arg, in_colors);
		} else {
			Vector<Color> colors;
			if (in_colors.is_empty()) {
				colors.push_back(color);
			} else {
				colors.resize(point_count);
				Color *colors_ptr = colors.ptrw();
				for (int i = 0; i < point_count; i++) {
					if (i < in_colors.size()) {
						color = in_colors[i];
					}
					colors_ptr[i] = color;
				}
			}
			pline->polygon.create(indices, in_points_arg, colors);
		}
		return;
	}

	int polyline_point_count = point_count * 2;

	bool loop = in_points_arg[0].is_equal_approx(in_points_arg[point_count - 1]);
	Vector2 first_segment_dir;
	Vector2 last_segment_dir;

	// Search for first non-zero vector between two segments.
	for (int i = 1; i < point_count; i++) {
		first_segment_dir = (in_points_arg[i] - in_points_arg[i - 1]).normalized();

		if (!first_segment_dir.is_zero_approx()) {
			break;
		}
	}

	// Search for last non-zero vector between two segments.
	for (int i = point_count - 1; i >= 1; i--) {
		last_segment_dir = (in_points_arg[i] - in_points_arg[i - 1]).normalized();

		if (!last_segment_dir.is_zero_approx()) {
			break;
		}
	}

	PackedColorArray colors;
	PackedVector2Array points;

	// Additional 2+2 vertices to antialias begin+end of the middle triangle strip.
	colors.resize(polyline_point_count + ((in_antialiased && !loop) ? 4 : 0));
	points.resize(polyline_point_count + ((in_antialiased && !loop) ? 4 : 0));

	Vector2 *points_ptr = points.ptrw();
	Color *colors_ptr = colors.ptrw();

	if (in_antialiased) {
		float border_size = FEATHER_SIZE;
		if (in_width_arg < 1.0f) {
			border_size *= in_width_arg;
		}
		Color color2 = Color(1, 1, 1, 0);

		Item::CommandPolygon *pline_left = canvas_item->alloc_command<Item::CommandPolygon>();
		RETURN_IF_NULL(pline_left);

		Item::CommandPolygon *pline_right = canvas_item->alloc_command<Item::CommandPolygon>();
		RETURN_IF_NULL(pline_right);

		PackedColorArray colors_left;
		PackedVector2Array points_left;

		PackedColorArray colors_right;
		PackedVector2Array points_right;

		// 2+2 additional vertices for begin+end corners.
		// 1 additional vertex to swap the orientation of the triangles within the end corner's quad.
		colors_left.resize(polyline_point_count + (loop ? 0 : 5));
		points_left.resize(polyline_point_count + (loop ? 0 : 5));

		colors_right.resize(polyline_point_count + (loop ? 0 : 5));
		points_right.resize(polyline_point_count + (loop ? 0 : 5));

		Color *colors_left_ptr = colors_left.ptrw();
		Vector2 *points_left_ptr = points_left.ptrw();

		Vector2 *points_right_ptr = points_right.ptrw();
		Color *colors_right_ptr = colors_right.ptrw();

		Vector2 prev_segment_dir;
		for (int i = 0; i < point_count; i++) {
			bool is_first_point = (i == 0);
			bool is_last_point = (i == point_count - 1);

			Vector2 segment_dir = compute_polyline_segment_dir(in_points_arg, i, prev_segment_dir);
			if (is_first_point && loop) {
				prev_segment_dir = last_segment_dir;
			} else if (is_last_point && loop) {
				prev_segment_dir = first_segment_dir;
			}

			Vector2 base_edge_offset;
			if (is_first_point && !loop) {
				base_edge_offset = first_segment_dir.orthogonal();
			} else if (is_last_point && !loop) {
				base_edge_offset = last_segment_dir.orthogonal();
			} else {
				base_edge_offset = compute_polyline_edge_offset_clamped(segment_dir, prev_segment_dir);
			}

			Vector2 edge_offset = base_edge_offset * (in_width_arg * 0.5f);
			Vector2 border = base_edge_offset * border_size;
			Vector2 pos = in_points_arg[i];

			int j = i * 2 + (loop ? 0 : 2);

			points_ptr[j + 0] = pos + edge_offset;
			points_ptr[j + 1] = pos - edge_offset;

			points_left_ptr[j + 0] = pos + edge_offset;
			points_left_ptr[j + 1] = pos + edge_offset + border;

			points_right_ptr[j + 0] = pos - edge_offset;
			points_right_ptr[j + 1] = pos - edge_offset - border;

			if (i < in_colors.size()) {
				color = in_colors[i];
				color2 = Color(color.r, color.g, color.b, 0);
			}

			colors_ptr[j + 0] = color;
			colors_ptr[j + 1] = color;

			colors_left_ptr[j + 0] = color;
			colors_left_ptr[j + 1] = color2;

			colors_right_ptr[j + 0] = color;
			colors_right_ptr[j + 1] = color2;

			if (is_first_point && !loop) {
				Vector2 begin_border = -segment_dir * border_size;

				points_ptr[0] = pos + edge_offset + begin_border;
				points_ptr[1] = pos - edge_offset + begin_border;

				colors_ptr[0] = color2;
				colors_ptr[1] = color2;

				points_left_ptr[0] = pos + edge_offset + begin_border;
				points_left_ptr[1] = pos + edge_offset + begin_border + border;

				colors_left_ptr[0] = color2;
				colors_left_ptr[1] = color2;

				points_right_ptr[0] = pos - edge_offset + begin_border;
				points_right_ptr[1] = pos - edge_offset + begin_border - border;

				colors_right_ptr[0] = color2;
				colors_right_ptr[1] = color2;
			}

			if (is_last_point && !loop) {
				Vector2 end_border = prev_segment_dir * border_size;
				int end_index = polyline_point_count + 2;

				points_ptr[end_index + 0] = pos + edge_offset + end_border;
				points_ptr[end_index + 1] = pos - edge_offset + end_border;

				colors_ptr[end_index + 0] = color2;
				colors_ptr[end_index + 1] = color2;

				// Swap orientation of the triangles within both end corner quads so the visual seams
				// between triangles goes from the edge corner. Done by going back to the edge corner
				// (1 additional vertex / zero-area triangle per left/right corner).
				points_left_ptr[end_index + 0] = pos + edge_offset;
				points_left_ptr[end_index + 1] = pos + edge_offset + end_border + border;
				points_left_ptr[end_index + 2] = pos + edge_offset + end_border;

				colors_left_ptr[end_index + 0] = color;
				colors_left_ptr[end_index + 1] = color2;
				colors_left_ptr[end_index + 2] = color2;

				points_right_ptr[end_index + 0] = pos - edge_offset;
				points_right_ptr[end_index + 1] = pos - edge_offset + end_border - border;
				points_right_ptr[end_index + 2] = pos - edge_offset + end_border;

				colors_right_ptr[end_index + 0] = color;
				colors_right_ptr[end_index + 1] = color2;
				colors_right_ptr[end_index + 2] = color2;
			}

			prev_segment_dir = segment_dir;
		}

		pline_left->primitive = RenderingSystemEnums::PRIMITIVE_TRIANGLE_STRIP;
		pline_left->polygon.create(indices, points_left, colors_left);

		pline_right->primitive = RenderingSystemEnums::PRIMITIVE_TRIANGLE_STRIP;
		pline_right->polygon.create(indices, points_right, colors_right);
	} else {
		// Makes a single triangle strip for drawing the line.

		Vector2 prev_segment_dir;
		for (int i = 0; i < point_count; i++) {
			bool is_first_point = (i == 0);
			bool is_last_point = (i == point_count - 1);

			Vector2 segment_dir = compute_polyline_segment_dir(in_points_arg, i, prev_segment_dir);
			if (is_first_point && loop) {
				prev_segment_dir = last_segment_dir;
			} else if (is_last_point && loop) {
				prev_segment_dir = first_segment_dir;
			}

			Vector2 base_edge_offset;
			if (is_first_point && !loop) {
				base_edge_offset = first_segment_dir.orthogonal();
			} else if (is_last_point && !loop) {
				base_edge_offset = last_segment_dir.orthogonal();
			} else {
				base_edge_offset = compute_polyline_edge_offset_clamped(segment_dir, prev_segment_dir);
			}

			Vector2 edge_offset = base_edge_offset * (in_width_arg * 0.5f);
			Vector2 pos = in_points_arg[i];

			points_ptr[i * 2 + 0] = pos + edge_offset;
			points_ptr[i * 2 + 1] = pos - edge_offset;

			if (i < in_colors.size()) {
				color = in_colors[i];
			}

			colors_ptr[i * 2 + 0] = color;
			colors_ptr[i * 2 + 1] = color;

			prev_segment_dir = segment_dir;
		}
	}

	pline->primitive = RenderingSystemEnums::PRIMITIVE_TRIANGLE_STRIP;
	pline->polygon.create(indices, points, colors);
}

void RendererCanvasCull::canvas_item_add_multiline(RID in_item, const Vector<Point2> &in_points_arg, const Vector<Color> &in_colors, float in_width_arg, bool in_antialiased) {
	RETURN_IF(in_points_arg.is_empty() || in_points_arg.size() % 2 != 0);
	RETURN_IF(in_colors.size() != 1 && in_colors.size() * 2 != in_points_arg.size());

	// We don't need to compensate width for antialiasing here,
	// since the width is already compensated in `canvas_item_add_line()`.

	// TODO: `canvas_item_add_line`(`multiline`, `polyline`) share logic, should factor out.
	if (in_width_arg < 0) {
		if (in_antialiased) {
			PRINT_WARNING("Antialiasing is not supported for thin multilines drawn using line strips (`p_width < 0`).");
		}
		Item *canvas_item = canvas_item_owner.get_or_null(in_item);
		RETURN_IF_NULL(canvas_item);

		Vector<Color> colors;
		if (in_colors.size() == 1) {
			colors = in_colors;
		} else { //} else if (in_colors.size() << 1 == in_points_arg.size()) {
			colors.resize(in_points_arg.size());
			Color *colors_ptr = colors.ptrw();
			for (int i = 0; i < in_colors.size(); i++) {
				Color color = in_colors[i];
				colors_ptr[i * 2 + 0] = color;
				colors_ptr[i * 2 + 1] = color;
			}
		}

		Item::CommandPolygon *pline = canvas_item->alloc_command<Item::CommandPolygon>();
		RETURN_IF_NULL(pline);
		pline->primitive = RenderingSystemEnums::PRIMITIVE_LINES;
		pline->polygon.create(Vector<int>(), in_points_arg, colors);
	} else {
		if (in_colors.size() == 1) {
			Color color = in_colors[0];
			for (int i = 0; i < in_points_arg.size() >> 1; i++) {
				Vector2 from = in_points_arg[i * 2 + 0];
				Vector2 to = in_points_arg[i * 2 + 1];

				canvas_item_add_line(in_item, from, to, color, in_width_arg, in_antialiased);
			}
		} else { //} else if (in_colors.size() << 1 == in_points_arg.size()) {
			for (int i = 0; i < in_colors.size(); i++) {
				Color color = in_colors[i];
				Vector2 from = in_points_arg[i * 2 + 0];
				Vector2 to = in_points_arg[i * 2 + 1];

				canvas_item_add_line(in_item, from, to, color, in_width_arg, in_antialiased);
			}
		}
	}
}

void RendererCanvasCull::canvas_item_add_rect(RID in_item, const Rect2 &in_rect_arg, const Color &in_color, bool in_antialiased) {
	Item *canvas_item = canvas_item_owner.get_or_null(in_item);
	RETURN_IF_NULL(canvas_item);

	// Adjust the rectangle size to account for the antialiasing width.
	const Rect2 &rect_adjusted = in_antialiased ? in_rect_arg.grow(-FEATHER_SIZE * 0.25f) : in_rect_arg;

	Item::CommandRect *rect = canvas_item->alloc_command<Item::CommandRect>();
	RETURN_IF_NULL(rect);
	rect->modulate = in_color;
	rect->rect = rect_adjusted;

	// Add feathers.
	if (in_antialiased) {
		float border_size = FEATHER_SIZE;

		const real_t size = MIN(rect_adjusted.size.width, rect_adjusted.size.height);
		if (0.0f <= size && size < 1.0f) {
			border_size *= size;
		}

		const Vector2 vec_down = Vector2(0.0f, rect_adjusted.size.height);
		const Vector2 vec_right = Vector2(rect_adjusted.size.width, 0.0f);

		const Vector2 begin_left = rect_adjusted.position;
		const Vector2 begin_right = rect_adjusted.position + vec_down;
		const Vector2 end_left = rect_adjusted.position + vec_right;
		const Vector2 end_right = rect_adjusted.position + rect_adjusted.size;

		const Vector2 dir = Vector2(0.0f, -1.0f);
		const Vector2 dir2 = Vector2(-1.0f, 0.0f);
		const Vector2 border = dir * border_size;
		const Vector2 border2 = dir2 * border_size;

		Color transparent = Color(in_color, 0.0);

		{
			Item::CommandPrimitive *left_border = canvas_item->alloc_command<Item::CommandPrimitive>();
			RETURN_IF_NULL(left_border);

			left_border->points[0] = begin_left;
			left_border->points[1] = begin_left + border;
			left_border->points[2] = end_left + border;
			left_border->points[3] = end_left;

			left_border->colors[0] = in_color;
			left_border->colors[1] = transparent;
			left_border->colors[2] = transparent;
			left_border->colors[3] = in_color;

			left_border->point_count = 4;
		}
		{
			Item::CommandPrimitive *right_border = canvas_item->alloc_command<Item::CommandPrimitive>();
			RETURN_IF_NULL(right_border);

			right_border->points[0] = begin_right;
			right_border->points[1] = begin_right - border;
			right_border->points[2] = end_right - border;
			right_border->points[3] = end_right;

			right_border->colors[0] = in_color;
			right_border->colors[1] = transparent;
			right_border->colors[2] = transparent;
			right_border->colors[3] = in_color;

			right_border->point_count = 4;
		}
		{
			Item::CommandPrimitive *top_border = canvas_item->alloc_command<Item::CommandPrimitive>();
			RETURN_IF_NULL(top_border);

			top_border->points[0] = begin_left;
			top_border->points[1] = begin_left + border2;
			top_border->points[2] = begin_right + border2;
			top_border->points[3] = begin_right;

			top_border->colors[0] = in_color;
			top_border->colors[1] = transparent;
			top_border->colors[2] = transparent;
			top_border->colors[3] = in_color;

			top_border->point_count = 4;
		}
		{
			Item::CommandPrimitive *bottom_border = canvas_item->alloc_command<Item::CommandPrimitive>();
			RETURN_IF_NULL(bottom_border);

			bottom_border->points[0] = end_left;
			bottom_border->points[1] = end_left - border2;
			bottom_border->points[2] = end_right - border2;
			bottom_border->points[3] = end_right;

			bottom_border->colors[0] = in_color;
			bottom_border->colors[1] = transparent;
			bottom_border->colors[2] = transparent;
			bottom_border->colors[3] = in_color;

			bottom_border->point_count = 4;
		}
		{
			Item::CommandPrimitive *top_left_corner = canvas_item->alloc_command<Item::CommandPrimitive>();
			RETURN_IF_NULL(top_left_corner);

			top_left_corner->points[0] = begin_left;
			top_left_corner->points[1] = begin_left + border2;
			top_left_corner->points[2] = begin_left + border + border2;
			top_left_corner->points[3] = begin_left + border;

			top_left_corner->colors[0] = in_color;
			top_left_corner->colors[1] = transparent;
			top_left_corner->colors[2] = transparent;
			top_left_corner->colors[3] = transparent;

			top_left_corner->point_count = 4;
		}
		{
			Item::CommandPrimitive *top_right_corner = canvas_item->alloc_command<Item::CommandPrimitive>();
			RETURN_IF_NULL(top_right_corner);

			top_right_corner->points[0] = begin_right;
			top_right_corner->points[1] = begin_right + border2;
			top_right_corner->points[2] = begin_right - border + border2;
			top_right_corner->points[3] = begin_right - border;

			top_right_corner->colors[0] = in_color;
			top_right_corner->colors[1] = transparent;
			top_right_corner->colors[2] = transparent;
			top_right_corner->colors[3] = transparent;

			top_right_corner->point_count = 4;
		}
		{
			Item::CommandPrimitive *bottom_left_corner = canvas_item->alloc_command<Item::CommandPrimitive>();
			RETURN_IF_NULL(bottom_left_corner);

			bottom_left_corner->points[0] = end_left;
			bottom_left_corner->points[1] = end_left - border2;
			bottom_left_corner->points[2] = end_left + border - border2;
			bottom_left_corner->points[3] = end_left + border;

			bottom_left_corner->colors[0] = in_color;
			bottom_left_corner->colors[1] = transparent;
			bottom_left_corner->colors[2] = transparent;
			bottom_left_corner->colors[3] = transparent;

			bottom_left_corner->point_count = 4;
		}
		{
			Item::CommandPrimitive *bottom_right_corner = canvas_item->alloc_command<Item::CommandPrimitive>();
			RETURN_IF_NULL(bottom_right_corner);

			bottom_right_corner->points[0] = end_right;
			bottom_right_corner->points[1] = end_right - border2;
			bottom_right_corner->points[2] = end_right - border - border2;
			bottom_right_corner->points[3] = end_right - border;

			bottom_right_corner->colors[0] = in_color;
			bottom_right_corner->colors[1] = transparent;
			bottom_right_corner->colors[2] = transparent;
			bottom_right_corner->colors[3] = transparent;

			bottom_right_corner->point_count = 4;
		}
	}
}

void RendererCanvasCull::canvas_item_add_ellipse(RID in_item, const Point2 &in_pos_arg, float in_major, float in_minor, const Color &in_color, bool in_antialiased) {
	Item *canvas_item = canvas_item_owner.get_or_null(in_item);
	RETURN_IF_NULL(canvas_item);

	static const int ellipse_segments = 64;

	float major = in_major;
	float minor = in_minor;
	if (in_antialiased) {
		// Adjust the diameter to account for the antialiasing width.
		major = MAX(0.0f, major - FEATHER_SIZE * 0.25f);
		minor = MAX(0.0f, minor - FEATHER_SIZE * 0.25f);
	}

	{
		Item::CommandPolygon *ellipse = canvas_item->alloc_command<Item::CommandPolygon>();
		RETURN_IF_NULL(ellipse);

		ellipse->primitive = RenderingSystemEnums::PRIMITIVE_TRIANGLES;

		Vector<int> indices;
		Vector<Vector2> points;

		points.resize(ellipse_segments + 2);
		Vector2 *points_ptr = points.ptrw();

		// Store ellipse center in the last point.
		points_ptr[ellipse_segments + 1] = in_pos_arg;

		const real_t ellipse_point_step = Math::TAU / ellipse_segments;

		for (int i = 0; i < ellipse_segments + 1; i++) {
			float angle = i * ellipse_point_step;
			points_ptr[i].x = Math::cos(angle) * major;
			points_ptr[i].y = Math::sin(angle) * minor;
			points_ptr[i] += in_pos_arg;
		}

		indices.resize(ellipse_segments * 3);
		int *indices_ptr = indices.ptrw();

		for (int i = 0; i < ellipse_segments; i++) {
			indices_ptr[i * 3 + 0] = ellipse_segments + 1;
			indices_ptr[i * 3 + 1] = i;
			indices_ptr[i * 3 + 2] = i + 1;
		}

		Vector<Color> color;
		color.push_back(in_color);
		ellipse->polygon.create(indices, points, color);
	}

	if (in_antialiased) {
		float border_size = FEATHER_SIZE;

		const float max_axis = fmax(major, minor) * 2.0f;
		if (0.0f <= max_axis && max_axis < 1.0f) {
			border_size *= max_axis * 0.5f;
		}

		Item::CommandPolygon *feather = canvas_item->alloc_command<Item::CommandPolygon>();
		RETURN_IF_NULL(feather);
		feather->primitive = RenderingSystemEnums::PRIMITIVE_TRIANGLE_STRIP;

		Color transparent = Color(in_color, 0.0);

		Vector<int> indices;
		Vector<Color> colors;
		Vector<Vector2> points;

		points.resize(2 * ellipse_segments + 2);
		colors.resize(2 * ellipse_segments + 2);

		const real_t ellipse_point_step = Math::TAU / ellipse_segments;

		Vector2 *points_ptr = points.ptrw();
		Color *colors_ptr = colors.ptrw();

		for (int i = 0; i < ellipse_segments + 1; i++) {
			const float angle = i * ellipse_point_step;
			const float c = Math::cos(angle);
			const float s = Math::sin(angle);

			points_ptr[i * 2].x = c * major;
			points_ptr[i * 2].y = s * minor;
			points_ptr[i * 2] += in_pos_arg;

			points_ptr[i * 2 + 1].x = c * (major + border_size);
			points_ptr[i * 2 + 1].y = s * (minor + border_size);
			points_ptr[i * 2 + 1] += in_pos_arg;

			colors_ptr[i * 2] = in_color;
			colors_ptr[i * 2 + 1] = transparent;
		}

		feather->polygon.create(indices, points, colors);
	}
}

void RendererCanvasCull::canvas_item_add_circle(RID in_item, const Point2 &in_pos_arg, float in_radius, const Color &in_color, bool in_antialiased) {
	canvas_item_add_ellipse(in_item, in_pos_arg, in_radius, in_radius, in_color, in_antialiased);
}

void RendererCanvasCull::canvas_item_add_texture_rect(RID in_item, const Rect2 &in_rect_arg, RID in_texture, bool in_tile, const Color &in_modulate, bool in_transpose) {
	Item *canvas_item = canvas_item_owner.get_or_null(in_item);
	RETURN_IF_NULL(canvas_item);

	Item::CommandRect *rect = canvas_item->alloc_command<Item::CommandRect>();
	RETURN_IF_NULL(rect);
	rect->modulate = in_modulate;
	rect->rect = in_rect_arg;
	rect->flags = 0;
	if (in_tile) {
		rect->flags |= RendererCanvasRender::CANVAS_RECT_TILE;
		rect->flags |= RendererCanvasRender::CANVAS_RECT_REGION;
		rect->source = Rect2(0, 0, Math::abs(in_rect_arg.size.width), Math::abs(in_rect_arg.size.height));
	}

	if (in_rect_arg.size.x < 0) {
		rect->flags |= RendererCanvasRender::CANVAS_RECT_FLIP_H;
		rect->rect.size.x = -rect->rect.size.x;
	}
	if (in_rect_arg.size.y < 0) {
		rect->flags |= RendererCanvasRender::CANVAS_RECT_FLIP_V;
		rect->rect.size.y = -rect->rect.size.y;
	}
	if (in_transpose) {
		rect->flags |= RendererCanvasRender::CANVAS_RECT_TRANSPOSE;
		SWAP(rect->rect.size.x, rect->rect.size.y);
	}

	rect->texture = in_texture;
}

void RendererCanvasCull::canvas_item_add_msdf_texture_rect_region(RID in_item, const Rect2 &in_rect_arg, RID in_texture, const Rect2 &in_src_rect, const Color &in_modulate, int in_outline_size, float in_px_range, float in_scale) {
	Item *canvas_item = canvas_item_owner.get_or_null(in_item);
	RETURN_IF_NULL(canvas_item);

	Item::CommandRect *rect = canvas_item->alloc_command<Item::CommandRect>();
	RETURN_IF_NULL(rect);
	rect->modulate = in_modulate;
	rect->rect = in_rect_arg;

	rect->texture = in_texture;

	rect->source = in_src_rect;
	rect->flags = RendererCanvasRender::CANVAS_RECT_REGION | RendererCanvasRender::CANVAS_RECT_MSDF;

	if (in_rect_arg.size.x < 0) {
		rect->flags |= RendererCanvasRender::CANVAS_RECT_FLIP_H;
		rect->rect.size.x = -rect->rect.size.x;
	}
	if (in_src_rect.size.x < 0) {
		rect->flags ^= RendererCanvasRender::CANVAS_RECT_FLIP_H;
		rect->source.size.x = -rect->source.size.x;
	}
	if (in_rect_arg.size.y < 0) {
		rect->flags |= RendererCanvasRender::CANVAS_RECT_FLIP_V;
		rect->rect.size.y = -rect->rect.size.y;
	}
	if (in_src_rect.size.y < 0) {
		rect->flags ^= RendererCanvasRender::CANVAS_RECT_FLIP_V;
		rect->source.size.y = -rect->source.size.y;
	}
	rect->outline = (float)in_outline_size / in_scale / 4.0;
	rect->px_range = in_px_range;
}

void RendererCanvasCull::canvas_item_add_lcd_texture_rect_region(RID in_item, const Rect2 &in_rect_arg, RID in_texture, const Rect2 &in_src_rect, const Color &in_modulate) {
	Item *canvas_item = canvas_item_owner.get_or_null(in_item);
	RETURN_IF_NULL(canvas_item);

	Item::CommandRect *rect = canvas_item->alloc_command<Item::CommandRect>();
	RETURN_IF_NULL(rect);
	rect->modulate = in_modulate;
	rect->rect = in_rect_arg;

	rect->texture = in_texture;

	rect->source = in_src_rect;
	rect->flags = RendererCanvasRender::CANVAS_RECT_REGION | RendererCanvasRender::CANVAS_RECT_LCD;

	if (in_rect_arg.size.x < 0) {
		rect->flags |= RendererCanvasRender::CANVAS_RECT_FLIP_H;
		rect->rect.size.x = -rect->rect.size.x;
	}
	if (in_src_rect.size.x < 0) {
		rect->flags ^= RendererCanvasRender::CANVAS_RECT_FLIP_H;
		rect->source.size.x = -rect->source.size.x;
	}
	if (in_rect_arg.size.y < 0) {
		rect->flags |= RendererCanvasRender::CANVAS_RECT_FLIP_V;
		rect->rect.size.y = -rect->rect.size.y;
	}
	if (in_src_rect.size.y < 0) {
		rect->flags ^= RendererCanvasRender::CANVAS_RECT_FLIP_V;
		rect->source.size.y = -rect->source.size.y;
	}
}

void RendererCanvasCull::canvas_item_add_texture_rect_region(RID in_item, const Rect2 &in_rect_arg, RID in_texture, const Rect2 &in_src_rect, const Color &in_modulate, bool in_transpose, bool in_clip_uv) {
	Item *canvas_item = canvas_item_owner.get_or_null(in_item);
	RETURN_IF_NULL(canvas_item);

	Item::CommandRect *rect = canvas_item->alloc_command<Item::CommandRect>();
	RETURN_IF_NULL(rect);
	rect->modulate = in_modulate;
	rect->rect = in_rect_arg;

	rect->texture = in_texture;

	rect->source = in_src_rect;
	rect->flags = RendererCanvasRender::CANVAS_RECT_REGION;

	if (in_rect_arg.size.x < 0) {
		rect->flags |= RendererCanvasRender::CANVAS_RECT_FLIP_H;
		rect->rect.size.x = -rect->rect.size.x;
	}
	if (in_src_rect.size.x < 0) {
		rect->flags ^= RendererCanvasRender::CANVAS_RECT_FLIP_H;
		rect->source.size.x = -rect->source.size.x;
	}
	if (in_rect_arg.size.y < 0) {
		rect->flags |= RendererCanvasRender::CANVAS_RECT_FLIP_V;
		rect->rect.size.y = -rect->rect.size.y;
	}
	if (in_src_rect.size.y < 0) {
		rect->flags ^= RendererCanvasRender::CANVAS_RECT_FLIP_V;
		rect->source.size.y = -rect->source.size.y;
	}

	if (in_transpose) {
		rect->flags |= RendererCanvasRender::CANVAS_RECT_TRANSPOSE;
		SWAP(rect->rect.size.x, rect->rect.size.y);
	}

	if (in_clip_uv) {
		rect->flags |= RendererCanvasRender::CANVAS_RECT_CLIP_UV;
	}
}

void RendererCanvasCull::canvas_item_add_nine_patch(RID in_item, const Rect2 &in_rect_arg, const Rect2 &in_source, RID in_texture, const Vector2 &in_topleft, const Vector2 &in_bottomright, RenderingSystemEnums::NinePatchAxisMode in_x_axis_mode, RenderingSystemEnums::NinePatchAxisMode in_y_axis_mode, bool in_draw_center, const Color &in_modulate) {
	Item *canvas_item = canvas_item_owner.get_or_null(in_item);
	RETURN_IF_NULL(canvas_item);

	Item::CommandNinePatch *style = canvas_item->alloc_command<Item::CommandNinePatch>();
	RETURN_IF_NULL(style);

	style->texture = in_texture;

	style->rect = in_rect_arg;
	style->source = in_source;
	style->draw_center = in_draw_center;
	style->color = in_modulate;
	style->margin[SIDE_LEFT] = in_topleft.x;
	style->margin[SIDE_TOP] = in_topleft.y;
	style->margin[SIDE_RIGHT] = in_bottomright.x;
	style->margin[SIDE_BOTTOM] = in_bottomright.y;
	style->axis_x = in_x_axis_mode;
	style->axis_y = in_y_axis_mode;
}

void RendererCanvasCull::canvas_item_add_primitive(RID in_item, const Vector<Point2> &in_points_arg, const Vector<Color> &in_colors, const Vector<Point2> &in_uvs, RID in_texture) {
	uint32_t pc = in_points_arg.size();
	RETURN_IF(pc == 0 || pc > 4);

	Item *canvas_item = canvas_item_owner.get_or_null(in_item);
	RETURN_IF_NULL(canvas_item);

	Item::CommandPrimitive *prim = canvas_item->alloc_command<Item::CommandPrimitive>();
	RETURN_IF_NULL(prim);

	for (int i = 0; i < in_points_arg.size(); i++) {
		prim->points[i] = in_points_arg[i];
		if (i < in_uvs.size()) {
			prim->uvs[i] = in_uvs[i];
		}
		if (i < in_colors.size()) {
			prim->colors[i] = in_colors[i];
		} else if (in_colors.size()) {
			prim->colors[i] = in_colors[0];
		} else {
			prim->colors[i] = Color(1, 1, 1, 1);
		}
	}

	prim->point_count = in_points_arg.size();

	prim->texture = in_texture;
}

void RendererCanvasCull::canvas_item_add_polygon(RID in_item, const Vector<Point2> &in_points_arg, const Vector<Color> &in_colors, const Vector<Point2> &in_uvs, RID in_texture) {
	Item *canvas_item = canvas_item_owner.get_or_null(in_item);
	RETURN_IF_NULL(canvas_item);
#ifdef DEBUG_ENABLED
	int pointcount = in_points_arg.size();
	RETURN_IF(pointcount < 3);
	int color_size = in_colors.size();
	int uv_size = in_uvs.size();
	RETURN_IF(color_size != 0 && color_size != 1 && color_size != pointcount);
	RETURN_IF(uv_size != 0 && (uv_size != pointcount));
#endif
	Vector<int> indices = Geometry2D::triangulate_polygon(in_points_arg);
	RETURN_IF_MSG(indices.is_empty(), "Invalid polygon data, triangulation failed.");

	Item::CommandPolygon *polygon = canvas_item->alloc_command<Item::CommandPolygon>();
	RETURN_IF_NULL(polygon);
	polygon->primitive = RenderingSystemEnums::PRIMITIVE_TRIANGLES;
	polygon->texture = in_texture;
	polygon->polygon.create(indices, in_points_arg, in_colors, in_uvs);
}

void RendererCanvasCull::canvas_item_add_triangle_array(RID in_item, const Vector<int> &in_indices_arg, const Vector<Point2> &in_points_arg, const Vector<Color> &in_colors, const Vector<Point2> &in_uvs, const Vector<int> &in_bones, const Vector<float> &in_weights, RID in_texture, int in_count) {
	Item *canvas_item = canvas_item_owner.get_or_null(in_item);
	RETURN_IF_NULL(canvas_item);

	int vertex_count = in_points_arg.size();
	RETURN_IF(vertex_count == 0);
	RETURN_IF(!in_colors.is_empty() && in_colors.size() != vertex_count && in_colors.size() != 1);
	RETURN_IF(!in_uvs.is_empty() && in_uvs.size() != vertex_count);
	RETURN_IF(!in_bones.is_empty() && in_bones.size() != vertex_count * 4);
	RETURN_IF(!in_weights.is_empty() && in_weights.size() != vertex_count * 4);

	Item::CommandPolygon *polygon = canvas_item->alloc_command<Item::CommandPolygon>();
	RETURN_IF_NULL(polygon);

	polygon->texture = in_texture;

	polygon->polygon.create(in_indices_arg, in_points_arg, in_colors, in_uvs, in_bones, in_weights, in_count);

	polygon->primitive = RenderingSystemEnums::PRIMITIVE_TRIANGLES;
}

void RendererCanvasCull::canvas_item_add_set_transform(RID in_item, const Transform2D &in_transform) {
	Item *canvas_item = canvas_item_owner.get_or_null(in_item);
	RETURN_IF_NULL(canvas_item);

	Item::CommandTransform *tr = canvas_item->alloc_command<Item::CommandTransform>();
	RETURN_IF_NULL(tr);
	tr->xform = in_transform;
}

void RendererCanvasCull::canvas_item_add_mesh(RID in_item, const RID &in_mesh, const Transform2D &in_transform, const Color &in_modulate, RID in_texture) {
	Item *canvas_item = canvas_item_owner.get_or_null(in_item);
	RETURN_IF_NULL(canvas_item);
	RETURN_IF(!in_mesh.is_valid());

	Item::CommandMesh *m = canvas_item->alloc_command<Item::CommandMesh>();
	RETURN_IF_NULL(m);
	m->mesh = in_mesh;
	if (canvas_item->skeleton.is_valid()) {
		m->mesh_instance = RSG::mesh_storage->mesh_instance_create(in_mesh);
		RSG::mesh_storage->mesh_instance_set_skeleton(m->mesh_instance, canvas_item->skeleton);
	}

	m->texture = in_texture;

	m->transform = in_transform;
	m->modulate = in_modulate;
}

void RendererCanvasCull::canvas_item_add_particles(RID in_item, RID in_particles, RID in_texture) {
	Item *canvas_item = canvas_item_owner.get_or_null(in_item);
	RETURN_IF_NULL(canvas_item);

	Item::CommandParticles *part = canvas_item->alloc_command<Item::CommandParticles>();
	RETURN_IF_NULL(part);
	part->particles = in_particles;

	part->texture = in_texture;

	//take the chance and request processing for them, at least once until they become visible again
	RSG::particles_storage->particles_request_process(in_particles);
}

void RendererCanvasCull::canvas_item_add_multimesh(RID in_item, RID in_mesh, RID in_texture) {
	Item *canvas_item = canvas_item_owner.get_or_null(in_item);
	RETURN_IF_NULL(canvas_item);

	Item::CommandMultiMesh *mm = canvas_item->alloc_command<Item::CommandMultiMesh>();
	RETURN_IF_NULL(mm);
	mm->multimesh = in_mesh;

	mm->texture = in_texture;
}

void RendererCanvasCull::canvas_item_add_clip_ignore(RID in_item, bool in_ignore) {
	Item *canvas_item = canvas_item_owner.get_or_null(in_item);
	RETURN_IF_NULL(canvas_item);

	Item::CommandClipIgnore *ci = canvas_item->alloc_command<Item::CommandClipIgnore>();
	RETURN_IF_NULL(ci);
	ci->ignore = in_ignore;
}

void RendererCanvasCull::canvas_item_add_animation_slice(RID in_item, double in_animation_length, double in_slice_begin, double in_slice_end, double in_offset_arg) {
	Item *canvas_item = canvas_item_owner.get_or_null(in_item);
	RETURN_IF_NULL(canvas_item);

	Item::CommandAnimationSlice *as = canvas_item->alloc_command<Item::CommandAnimationSlice>();
	RETURN_IF_NULL(as);
	as->animation_length = in_animation_length;
	as->slice_begin = in_slice_begin;
	as->slice_end = in_slice_end;
	as->offset = in_offset_arg;
}

void RendererCanvasCull::canvas_item_set_sort_children_by_y(RID in_item, bool in_enable) {
	Item *canvas_item = canvas_item_owner.get_or_null(in_item);
	RETURN_IF_NULL(canvas_item);

	canvas_item->sort_y = in_enable;

	_mark_ysort_dirty(canvas_item);
}

void RendererCanvasCull::canvas_item_set_z_index(RID in_item, int in_z) {
	RETURN_IF(in_z < RenderingSystemEnums::CANVAS_ITEM_Z_MIN || in_z > RenderingSystemEnums::CANVAS_ITEM_Z_MAX);

	Item *canvas_item = canvas_item_owner.get_or_null(in_item);
	RETURN_IF_NULL(canvas_item);

	canvas_item->z_index = in_z;
}

void RendererCanvasCull::canvas_item_set_z_as_relative_to_parent(RID in_item, bool in_enable) {
	Item *canvas_item = canvas_item_owner.get_or_null(in_item);
	RETURN_IF_NULL(canvas_item);

	canvas_item->z_relative = in_enable;
}

void RendererCanvasCull::canvas_item_attach_skeleton(RID in_item, RID in_skeleton) {
	Item *canvas_item = canvas_item_owner.get_or_null(in_item);
	RETURN_IF_NULL(canvas_item);
	if (canvas_item->skeleton == in_skeleton) {
		return;
	}
	canvas_item->skeleton = in_skeleton;

	Item::Command *c = canvas_item->commands;

	while (c) {
		if (c->type == Item::Command::TYPE_MESH) {
			Item::CommandMesh *cm = static_cast<Item::CommandMesh *>(c);
			if (canvas_item->skeleton.is_valid()) {
				if (cm->mesh_instance.is_null()) {
					cm->mesh_instance = RSG::mesh_storage->mesh_instance_create(cm->mesh);
				}
				RSG::mesh_storage->mesh_instance_set_skeleton(cm->mesh_instance, canvas_item->skeleton);
			} else {
				if (cm->mesh_instance.is_valid()) {
					RSG::mesh_storage->mesh_instance_free(cm->mesh_instance);
					cm->mesh_instance = RID();
				}
			}
		}
		c = c->next;
	}
}

void RendererCanvasCull::canvas_item_set_copy_to_backbuffer(RID in_item, bool in_enable, const Rect2 &in_rect_arg) {
	Item *canvas_item = canvas_item_owner.get_or_null(in_item);
	RETURN_IF_NULL(canvas_item);
	if (in_enable && (canvas_item->copy_back_buffer == nullptr)) {
		canvas_item->copy_back_buffer = heap_new(RendererCanvasRender::Item::CopyBackBuffer);
	}
	if (!in_enable && (canvas_item->copy_back_buffer != nullptr)) {
		heap_delete(canvas_item->copy_back_buffer);
		canvas_item->copy_back_buffer = nullptr;
	}

	if (in_enable) {
		canvas_item->copy_back_buffer->rect = in_rect_arg;
		canvas_item->copy_back_buffer->full = in_rect_arg == Rect2();
	}
}

void RendererCanvasCull::canvas_item_clear(RID in_item) {
	Item *canvas_item = canvas_item_owner.get_or_null(in_item);
	RETURN_IF_NULL(canvas_item);

	canvas_item->clear();

#ifdef DEBUG_ENABLED
	if (debug_redraw) {
		canvas_item->debug_redraw_time = debug_redraw_time;
	}
#endif
}

void RendererCanvasCull::canvas_item_set_draw_index(RID in_item, int in_index) {
	Item *canvas_item = canvas_item_owner.get_or_null(in_item);
	RETURN_IF_NULL(canvas_item);

	canvas_item->index = in_index;

	if (canvas_item_owner.owns(canvas_item->parent)) {
		Item *canvas_item_parent = canvas_item_owner.get_or_null(canvas_item->parent);
		canvas_item_parent->children_order_dirty = true;
		return;
	}

	Canvas *canvas = canvas_owner.get_or_null(canvas_item->parent);
	if (canvas) {
		canvas->children_order_dirty = true;
		return;
	}
}

void RendererCanvasCull::canvas_item_set_material(RID in_item, RID in_material) {
	Item *canvas_item = canvas_item_owner.get_or_null(in_item);
	RETURN_IF_NULL(canvas_item);

	canvas_item->material = in_material;
	_item_queue_update(canvas_item, true);
}

void RendererCanvasCull::canvas_item_set_use_parent_material(RID in_item, bool in_enable) {
	Item *canvas_item = canvas_item_owner.get_or_null(in_item);
	RETURN_IF_NULL(canvas_item);

	canvas_item->use_parent_material = in_enable;
	_item_queue_update(canvas_item, true);
}

void RendererCanvasCull::canvas_item_set_instance_shader_parameter(RID in_item, const StringName &in_parameter, const Variant &in_value) {
	Item *item = canvas_item_owner.get_or_null(in_item);
	RETURN_IF_NULL(item);

	item->instance_uniforms.set(item->self, in_parameter, in_value);
}

Variant RendererCanvasCull::canvas_item_get_instance_shader_parameter(RID in_item, const StringName &in_parameter) const {
	const Item *item = const_cast<RendererCanvasCull *>(this)->canvas_item_owner.get_or_null(in_item);
	RETURN_VALUE_IF_NULL(item, Variant());

	return item->instance_uniforms.get(in_parameter);
}

Variant RendererCanvasCull::canvas_item_get_instance_shader_parameter_default_value(RID in_item, const StringName &in_parameter) const {
	const Item *item = const_cast<RendererCanvasCull *>(this)->canvas_item_owner.get_or_null(in_item);
	RETURN_VALUE_IF_NULL(item, Variant());

	return item->instance_uniforms.get_default(in_parameter);
}

void RendererCanvasCull::canvas_item_get_instance_shader_parameter_list(RID in_item, List<PropertyInfo> *in_parameters) const {
	RETURN_IF_NULL(in_parameters);
	const Item *item = const_cast<RendererCanvasCull *>(this)->canvas_item_owner.get_or_null(in_item);
	RETURN_IF_NULL(item);
	const_cast<RendererCanvasCull *>(this)->update_dirty_items();

	item->instance_uniforms.get_property_list(*in_parameters);
}

void RendererCanvasCull::canvas_item_set_visibility_notifier(RID in_item, bool in_enable, const Rect2 &in_area, const Callable &in_enter_callable, const Callable &in_exit_callable) {
	Item *canvas_item = canvas_item_owner.get_or_null(in_item);
	RETURN_IF_NULL(canvas_item);

	if (in_enable) {
		if (!canvas_item->visibility_notifier) {
			canvas_item->visibility_notifier = visibility_notifier_allocator.alloc();
		}
		canvas_item->visibility_notifier->area = in_area;
		canvas_item->visibility_notifier->enter_callable = in_enter_callable;
		canvas_item->visibility_notifier->exit_callable = in_exit_callable;

	} else {
		if (canvas_item->visibility_notifier) {
			visibility_notifier_allocator.free(canvas_item->visibility_notifier);
			canvas_item->visibility_notifier = nullptr;
		}
	}
}

void RendererCanvasCull::canvas_item_set_debug_redraw(bool in_enabled) {
	debug_redraw = in_enabled;
	RSG::canvas_render->set_debug_redraw(in_enabled, debug_redraw_time, debug_redraw_color);
}

bool RendererCanvasCull::canvas_item_get_debug_redraw() const {
	return debug_redraw;
}

void RendererCanvasCull::canvas_item_set_interpolated(RID in_item, bool in_interpolated) {
	Item *canvas_item = canvas_item_owner.get_or_null(in_item);
	RETURN_IF_NULL(canvas_item);
	canvas_item->interpolated = in_interpolated;
}

void RendererCanvasCull::canvas_item_reset_physics_interpolation(RID in_item) {
	Item *canvas_item = canvas_item_owner.get_or_null(in_item);
	RETURN_IF_NULL(canvas_item);
	canvas_item->xform_prev = canvas_item->xform_curr;
}

// Useful especially for origin shifting.
void RendererCanvasCull::canvas_item_transform_physics_interpolation(RID in_item, const Transform2D &in_transform) {
	Item *canvas_item = canvas_item_owner.get_or_null(in_item);
	RETURN_IF_NULL(canvas_item);
	canvas_item->xform_prev = in_transform * canvas_item->xform_prev;
	canvas_item->xform_curr = in_transform * canvas_item->xform_curr;
}

void RendererCanvasCull::canvas_item_set_canvas_group_mode(RID in_item, RenderingSystemEnums::CanvasGroupMode in_mode, float in_clear_margin, bool in_fit_empty, float in_fit_margin, bool in_blur_mipmaps) {
	Item *canvas_item = canvas_item_owner.get_or_null(in_item);
	RETURN_IF_NULL(canvas_item);

	if (in_mode == RenderingSystemEnums::CANVAS_GROUP_MODE_DISABLED) {
		if (canvas_item->canvas_group != nullptr) {
			heap_delete(canvas_item->canvas_group);
			canvas_item->canvas_group = nullptr;
		}
	} else {
		if (canvas_item->canvas_group == nullptr) {
			canvas_item->canvas_group = heap_new(RendererCanvasRender::Item::CanvasGroup);
		}
		canvas_item->canvas_group->mode = in_mode;
		canvas_item->canvas_group->fit_empty = in_fit_empty;
		canvas_item->canvas_group->fit_margin = in_fit_margin;
		canvas_item->canvas_group->blur_mipmaps = in_blur_mipmaps;
		canvas_item->canvas_group->clear_margin = in_clear_margin;
	}
}

RID RendererCanvasCull::canvas_light_allocate() {
	return canvas_light_owner.allocate_rid();
}
void RendererCanvasCull::canvas_light_initialize(RID in_rid) {
	canvas_light_owner.initialize_rid(in_rid);
	RendererCanvasRender::Light *clight = canvas_light_owner.get_or_null(in_rid);
	clight->light_internal = RSG::canvas_render->light_create();
}

void RendererCanvasCull::canvas_light_set_mode(RID in_light, RenderingSystemEnums::CanvasLightMode in_mode) {
	RendererCanvasRender::Light *clight = canvas_light_owner.get_or_null(in_light);
	RETURN_IF_NULL(clight);

	if (clight->mode == in_mode) {
		return;
	}

	RID canvas = clight->canvas;

	if (canvas.is_valid()) {
		canvas_light_attach_to_canvas(in_light, RID());
	}

	clight->mode = in_mode;

	if (canvas.is_valid()) {
		canvas_light_attach_to_canvas(in_light, canvas);
	}
}

void RendererCanvasCull::canvas_light_attach_to_canvas(RID in_light, RID in_canvas) {
	RendererCanvasRender::Light *clight = canvas_light_owner.get_or_null(in_light);
	RETURN_IF_NULL(clight);

	if (clight->canvas.is_valid()) {
		Canvas *canvas = canvas_owner.get_or_null(clight->canvas);
		if (clight->mode == RenderingSystemEnums::CANVAS_LIGHT_MODE_POINT) {
			canvas->lights.erase(clight);
		} else {
			canvas->directional_lights.erase(clight);
		}
	}

	if (!canvas_owner.owns(in_canvas)) {
		in_canvas = RID();
	}

	clight->canvas = in_canvas;

	if (clight->canvas.is_valid()) {
		Canvas *canvas = canvas_owner.get_or_null(clight->canvas);
		if (clight->mode == RenderingSystemEnums::CANVAS_LIGHT_MODE_POINT) {
			canvas->lights.insert(clight);
		} else {
			canvas->directional_lights.insert(clight);
		}
	}
}

void RendererCanvasCull::canvas_light_set_enabled(RID in_light, bool in_enabled) {
	RendererCanvasRender::Light *clight = canvas_light_owner.get_or_null(in_light);
	RETURN_IF_NULL(clight);

	clight->enabled = in_enabled;
}

void RendererCanvasCull::canvas_light_set_texture_scale(RID in_light, float in_scale) {
	RendererCanvasRender::Light *clight = canvas_light_owner.get_or_null(in_light);
	RETURN_IF_NULL(clight);

	clight->scale = in_scale;
}

void RendererCanvasCull::canvas_light_set_transform(RID in_light, const Transform2D &in_transform) {
	RendererCanvasRender::Light *clight = canvas_light_owner.get_or_null(in_light);
	RETURN_IF_NULL(clight);

	if (_interpolation_data.interpolation_enabled && clight->interpolated) {
		if (!clight->on_interpolate_transform_list) {
			_interpolation_data.canvas_light_transform_update_list_curr->push_back(in_light);
			clight->on_interpolate_transform_list = true;
		} else {
			ASSERT_IN_DEV_BUILD(_interpolation_data.canvas_light_transform_update_list_curr->size() > 0);
		}
	}

	clight->xform_curr = in_transform;
}

void RendererCanvasCull::canvas_light_set_texture(RID in_light, RID in_texture) {
	RendererCanvasRender::Light *clight = canvas_light_owner.get_or_null(in_light);
	RETURN_IF_NULL(clight);

	if (clight->texture == in_texture) {
		return;
	}
	clight->texture = in_texture;
	clight->version++;
	RSG::canvas_render->light_set_texture(clight->light_internal, in_texture);
}

void RendererCanvasCull::canvas_light_set_texture_offset(RID in_light, const Vector2 &in_offset_arg) {
	RendererCanvasRender::Light *clight = canvas_light_owner.get_or_null(in_light);
	RETURN_IF_NULL(clight);

	clight->texture_offset = in_offset_arg;
}

void RendererCanvasCull::canvas_light_set_color(RID in_light, const Color &in_color) {
	RendererCanvasRender::Light *clight = canvas_light_owner.get_or_null(in_light);
	RETURN_IF_NULL(clight);

	clight->color = in_color;
}

void RendererCanvasCull::canvas_light_set_height(RID in_light, float in_height_arg) {
	RendererCanvasRender::Light *clight = canvas_light_owner.get_or_null(in_light);
	RETURN_IF_NULL(clight);

	clight->height = in_height_arg;
}

void RendererCanvasCull::canvas_light_set_energy(RID in_light, float in_energy) {
	RendererCanvasRender::Light *clight = canvas_light_owner.get_or_null(in_light);
	RETURN_IF_NULL(clight);

	clight->energy = in_energy;
}

void RendererCanvasCull::canvas_light_set_z_range(RID in_light, int in_min_z, int in_max_z) {
	RendererCanvasRender::Light *clight = canvas_light_owner.get_or_null(in_light);
	RETURN_IF_NULL(clight);

	clight->z_min = in_min_z;
	clight->z_max = in_max_z;
}

void RendererCanvasCull::canvas_light_set_layer_range(RID in_light, int in_min_layer, int in_max_layer) {
	RendererCanvasRender::Light *clight = canvas_light_owner.get_or_null(in_light);
	RETURN_IF_NULL(clight);

	clight->layer_max = in_max_layer;
	clight->layer_min = in_min_layer;
}

void RendererCanvasCull::canvas_light_set_item_cull_mask(RID in_light, int in_mask_arg) {
	RendererCanvasRender::Light *clight = canvas_light_owner.get_or_null(in_light);
	RETURN_IF_NULL(clight);

	clight->item_mask = in_mask_arg;
}

void RendererCanvasCull::canvas_light_set_item_shadow_cull_mask(RID in_light, int in_mask_arg) {
	RendererCanvasRender::Light *clight = canvas_light_owner.get_or_null(in_light);
	RETURN_IF_NULL(clight);

	clight->item_shadow_mask = in_mask_arg;
}

void RendererCanvasCull::canvas_light_set_directional_distance(RID in_light, float in_distance) {
	RendererCanvasRender::Light *clight = canvas_light_owner.get_or_null(in_light);
	RETURN_IF_NULL(clight);

	clight->directional_distance = in_distance;
}

void RendererCanvasCull::canvas_light_set_blend_mode(RID in_light, RenderingSystemEnums::CanvasLightBlendMode in_mode) {
	RendererCanvasRender::Light *clight = canvas_light_owner.get_or_null(in_light);
	RETURN_IF_NULL(clight);

	clight->blend_mode = in_mode;
}

void RendererCanvasCull::canvas_light_set_shadow_enabled(RID in_light, bool in_enabled) {
	RendererCanvasRender::Light *clight = canvas_light_owner.get_or_null(in_light);
	RETURN_IF_NULL(clight);

	if (clight->use_shadow == in_enabled) {
		return;
	}
	clight->use_shadow = in_enabled;
	clight->version++;
	RSG::canvas_render->light_set_use_shadow(clight->light_internal, clight->use_shadow);
}

void RendererCanvasCull::canvas_light_set_shadow_filter(RID in_light, RenderingSystemEnums::CanvasLightShadowFilter in_filter) {
	RendererCanvasRender::Light *clight = canvas_light_owner.get_or_null(in_light);
	RETURN_IF_NULL(clight);

	clight->shadow_filter = in_filter;
}

void RendererCanvasCull::canvas_light_set_shadow_color(RID in_light, const Color &in_color) {
	RendererCanvasRender::Light *clight = canvas_light_owner.get_or_null(in_light);
	RETURN_IF_NULL(clight);

	clight->shadow_color = in_color;
}

void RendererCanvasCull::canvas_light_set_shadow_smooth(RID in_light, float in_smooth) {
	RendererCanvasRender::Light *clight = canvas_light_owner.get_or_null(in_light);
	RETURN_IF_NULL(clight);
	clight->shadow_smooth = in_smooth;
}

void RendererCanvasCull::canvas_light_set_interpolated(RID in_light, bool in_interpolated) {
	RendererCanvasRender::Light *clight = canvas_light_owner.get_or_null(in_light);
	RETURN_IF_NULL(clight);
	clight->interpolated = in_interpolated;
}

void RendererCanvasCull::canvas_light_reset_physics_interpolation(RID in_light) {
	RendererCanvasRender::Light *clight = canvas_light_owner.get_or_null(in_light);
	RETURN_IF_NULL(clight);
	clight->xform_prev = clight->xform_curr;
}

void RendererCanvasCull::canvas_light_transform_physics_interpolation(RID in_light, const Transform2D &in_transform) {
	RendererCanvasRender::Light *clight = canvas_light_owner.get_or_null(in_light);
	RETURN_IF_NULL(clight);
	clight->xform_prev = in_transform * clight->xform_prev;
	clight->xform_curr = in_transform * clight->xform_curr;
}

RID RendererCanvasCull::canvas_light_occluder_allocate() {
	return canvas_light_occluder_owner.allocate_rid();
}
void RendererCanvasCull::canvas_light_occluder_initialize(RID in_rid) {
	return canvas_light_occluder_owner.initialize_rid(in_rid);
}

void RendererCanvasCull::canvas_light_occluder_attach_to_canvas(RID in_occluder, RID in_canvas) {
	RendererCanvasRender::LightOccluderInstance *occluder = canvas_light_occluder_owner.get_or_null(in_occluder);
	RETURN_IF_NULL(occluder);

	if (occluder->canvas.is_valid()) {
		Canvas *canvas = canvas_owner.get_or_null(occluder->canvas);
		canvas->occluders.erase(occluder);
	}

	if (!canvas_owner.owns(in_canvas)) {
		in_canvas = RID();
	}

	occluder->canvas = in_canvas;

	if (occluder->canvas.is_valid()) {
		Canvas *canvas = canvas_owner.get_or_null(occluder->canvas);
		canvas->occluders.insert(occluder);
	}
}

void RendererCanvasCull::canvas_light_occluder_set_enabled(RID in_occluder, bool in_enabled) {
	RendererCanvasRender::LightOccluderInstance *occluder = canvas_light_occluder_owner.get_or_null(in_occluder);
	RETURN_IF_NULL(occluder);

	occluder->enabled = in_enabled;
}

void RendererCanvasCull::canvas_light_occluder_set_polygon(RID in_occluder, RID in_polygon) {
	RendererCanvasRender::LightOccluderInstance *occluder = canvas_light_occluder_owner.get_or_null(in_occluder);
	RETURN_IF_NULL(occluder);

	if (occluder->polygon.is_valid()) {
		LightOccluderPolygon *occluder_poly = canvas_light_occluder_polygon_owner.get_or_null(occluder->polygon);
		if (occluder_poly) {
			occluder_poly->owners.erase(occluder);
		}
	}

	occluder->polygon = in_polygon;
	occluder->occluder = RID();

	if (occluder->polygon.is_valid()) {
		LightOccluderPolygon *occluder_poly = canvas_light_occluder_polygon_owner.get_or_null(in_polygon);
		if (!occluder_poly) {
			occluder->polygon = RID();
			RETURN_IF_NULL(occluder_poly);
		} else {
			occluder_poly->owners.insert(occluder);
			occluder->occluder = occluder_poly->occluder;
			occluder->aabb_cache = occluder_poly->aabb;
			occluder->cull_cache = occluder_poly->cull_mode;
		}
	}
}

void RendererCanvasCull::canvas_light_occluder_set_as_sdf_collision(RID in_occluder, bool in_enable) {
	RendererCanvasRender::LightOccluderInstance *occluder = canvas_light_occluder_owner.get_or_null(in_occluder);
	RETURN_IF_NULL(occluder);

	occluder->sdf_collision = in_enable;
}

void RendererCanvasCull::canvas_light_occluder_set_transform(RID in_occluder, const Transform2D &in_xform) {
	RendererCanvasRender::LightOccluderInstance *occluder = canvas_light_occluder_owner.get_or_null(in_occluder);
	RETURN_IF_NULL(occluder);

	if (_interpolation_data.interpolation_enabled && occluder->interpolated) {
		if (!occluder->on_interpolate_transform_list) {
			_interpolation_data.canvas_light_occluder_transform_update_list_curr->push_back(in_occluder);
			occluder->on_interpolate_transform_list = true;
		} else {
			ASSERT_IN_DEV_BUILD(_interpolation_data.canvas_light_occluder_transform_update_list_curr->size() > 0);
		}
	}

	occluder->xform_curr = in_xform;
}

void RendererCanvasCull::canvas_light_occluder_set_light_mask(RID in_occluder, int in_mask_arg) {
	RendererCanvasRender::LightOccluderInstance *occluder = canvas_light_occluder_owner.get_or_null(in_occluder);
	RETURN_IF_NULL(occluder);

	occluder->light_mask = in_mask_arg;
}

void RendererCanvasCull::canvas_light_occluder_set_interpolated(RID in_occluder, bool in_interpolated) {
	RendererCanvasRender::LightOccluderInstance *occluder = canvas_light_occluder_owner.get_or_null(in_occluder);
	RETURN_IF_NULL(occluder);
	occluder->interpolated = in_interpolated;
}

void RendererCanvasCull::canvas_light_occluder_reset_physics_interpolation(RID in_occluder) {
	RendererCanvasRender::LightOccluderInstance *occluder = canvas_light_occluder_owner.get_or_null(in_occluder);
	RETURN_IF_NULL(occluder);
	occluder->xform_prev = occluder->xform_curr;
}

void RendererCanvasCull::canvas_light_occluder_transform_physics_interpolation(RID in_occluder, const Transform2D &in_transform) {
	RendererCanvasRender::LightOccluderInstance *occluder = canvas_light_occluder_owner.get_or_null(in_occluder);
	RETURN_IF_NULL(occluder);
	occluder->xform_prev = in_transform * occluder->xform_prev;
	occluder->xform_curr = in_transform * occluder->xform_curr;
}

RID RendererCanvasCull::canvas_occluder_polygon_allocate() {
	return canvas_light_occluder_polygon_owner.allocate_rid();
}
void RendererCanvasCull::canvas_occluder_polygon_initialize(RID in_rid) {
	canvas_light_occluder_polygon_owner.initialize_rid(in_rid);
	LightOccluderPolygon *occluder_poly = canvas_light_occluder_polygon_owner.get_or_null(in_rid);
	occluder_poly->occluder = RSG::canvas_render->occluder_polygon_create();
}

void RendererCanvasCull::canvas_occluder_polygon_set_shape(RID in_occluder_polygon, const Vector<Vector2> &in_shape, bool in_closed) {
	LightOccluderPolygon *occluder_poly = canvas_light_occluder_polygon_owner.get_or_null(in_occluder_polygon);
	RETURN_IF_NULL(occluder_poly);

	uint32_t pc = in_shape.size();
	RETURN_IF(pc < 2);

	occluder_poly->aabb = Rect2();
	const Vector2 *r = in_shape.ptr();
	for (uint32_t i = 0; i < pc; i++) {
		if (i == 0) {
			occluder_poly->aabb.position = r[i];
		} else {
			occluder_poly->aabb.expand_to(r[i]);
		}
	}

	RSG::canvas_render->occluder_polygon_set_shape(occluder_poly->occluder, in_shape, in_closed);

	for (RendererCanvasRender::LightOccluderInstance *E : occluder_poly->owners) {
		E->aabb_cache = occluder_poly->aabb;
	}
}

void RendererCanvasCull::canvas_occluder_polygon_set_cull_mode(RID in_occluder_polygon, RenderingSystemEnums::CanvasOccluderPolygonCullMode in_mode) {
	LightOccluderPolygon *occluder_poly = canvas_light_occluder_polygon_owner.get_or_null(in_occluder_polygon);
	RETURN_IF_NULL(occluder_poly);
	occluder_poly->cull_mode = in_mode;
	RSG::canvas_render->occluder_polygon_set_cull_mode(occluder_poly->occluder, in_mode);
	for (RendererCanvasRender::LightOccluderInstance *E : occluder_poly->owners) {
		E->cull_cache = in_mode;
	}
}

void RendererCanvasCull::canvas_set_shadow_texture_size(int in_size_arg) {
	RSG::canvas_render->set_shadow_texture_size(in_size_arg);
}

RID RendererCanvasCull::canvas_texture_allocate() {
	return RSG::texture_storage->canvas_texture_allocate();
}
void RendererCanvasCull::canvas_texture_initialize(RID in_rid) {
	RSG::texture_storage->canvas_texture_initialize(in_rid);
}

void RendererCanvasCull::canvas_texture_set_channel(RID in_canvas_texture, RenderingSystemEnums::CanvasTextureChannel in_channel, RID in_texture) {
	RSG::texture_storage->canvas_texture_set_channel(in_canvas_texture, in_channel, in_texture);
}

void RendererCanvasCull::canvas_texture_set_shading_parameters(RID in_canvas_texture, const Color &in_base_color, float in_shininess) {
	RSG::texture_storage->canvas_texture_set_shading_parameters(in_canvas_texture, in_base_color, in_shininess);
}

void RendererCanvasCull::canvas_texture_set_texture_filter(RID in_canvas_texture, RenderingSystemEnums::CanvasItemTextureFilter in_filter) {
	RSG::texture_storage->canvas_texture_set_texture_filter(in_canvas_texture, in_filter);
}

void RendererCanvasCull::canvas_texture_set_texture_repeat(RID in_canvas_texture, RenderingSystemEnums::CanvasItemTextureRepeat in_repeat) {
	RSG::texture_storage->canvas_texture_set_texture_repeat(in_canvas_texture, in_repeat);
}

void RendererCanvasCull::canvas_item_set_default_texture_filter(RID in_item, RenderingSystemEnums::CanvasItemTextureFilter in_filter) {
	Item *ci = canvas_item_owner.get_or_null(in_item);
	RETURN_IF_NULL(ci);
	ci->texture_filter = in_filter;
}
void RendererCanvasCull::canvas_item_set_default_texture_repeat(RID in_item, RenderingSystemEnums::CanvasItemTextureRepeat in_repeat) {
	Item *ci = canvas_item_owner.get_or_null(in_item);
	RETURN_IF_NULL(ci);
	ci->texture_repeat = in_repeat;
}

void RendererCanvasCull::update_visibility_notifiers() {
	SelfList<Item::VisibilityNotifierData> *E = visibility_notifier_list.first();
	while (E) {
		SelfList<Item::VisibilityNotifierData> *N = E->next();

		Item::VisibilityNotifierData *visibility_notifier = E->self();
		if (visibility_notifier->just_visible) {
			visibility_notifier->just_visible = false;

			if (visibility_notifier->enter_callable.is_valid()) {
				if (RSG::threaded) {
					visibility_notifier->enter_callable.call_deferred();
				} else {
					visibility_notifier->enter_callable.call();
				}
			}
		} else {
			if (visibility_notifier->visible_in_frame != RSG::rasterizer->get_frame_number()) {
				visibility_notifier_list.remove(E);

				if (visibility_notifier->exit_callable.is_valid()) {
					if (RSG::threaded) {
						visibility_notifier->exit_callable.call_deferred();
					} else {
						visibility_notifier->exit_callable.call();
					}
				}
			}
		}

		E = N;
	}
}

Rect2 RendererCanvasCull::_debug_canvas_item_get_rect(RID in_item) {
	Item *canvas_item = canvas_item_owner.get_or_null(in_item);
	RETURN_VALUE_IF_NULL(canvas_item, Rect2());
	return canvas_item->get_rect();
}

void RendererCanvasCull::_item_queue_update(Item *in_item, bool in_update_dependencies) {
	if (in_update_dependencies) {
		in_item->update_dependencies = true;
	}

	if (!in_item->update_item.in_list()) {
		_item_update_list.add(&in_item->update_item);
	}
}

void RendererCanvasCull::update_dirty_items() {
	while (_item_update_list.first()) {
		_update_dirty_item(_item_update_list.first()->self());
	}

	// Instance updates may affect resources.
	RSG::utilities->update_dirty_resources();
}

void RendererCanvasCull::_update_dirty_item(Item *in_item) {
	if (in_item->update_dependencies) {
		RID material = in_item->material;

		if (in_item->use_parent_material) {
			Item *parent = canvas_item_owner.get_or_null(in_item->parent);
			while (parent != nullptr) {
				material = parent->material;
				if (!parent->use_parent_material) {
					break;
				}
				parent = canvas_item_owner.get_or_null(parent->parent);
			}
		}

		in_item->dependency_tracker.update_begin();

		in_item->instance_uniforms.materials_start();

		if (material.is_valid()) {
			in_item->instance_uniforms.materials_append(material);
			RSG::material_storage->material_update_dependency(material, &in_item->dependency_tracker);
		}

		if (in_item->instance_uniforms.materials_finish(in_item->self)) {
			in_item->instance_allocated_shader_uniforms_offset = in_item->instance_uniforms.location();
		}

		in_item->dependency_tracker.update_end();
	}
	_item_update_list.remove(&in_item->update_item);
	in_item->update_dependencies = false;
}

void RendererCanvasCull::update() {
	update_dirty_items();
}

bool RendererCanvasCull::free(RID in_rid) {
	if (canvas_owner.owns(in_rid)) {
		Canvas *canvas = canvas_owner.get_or_null(in_rid);
		RETURN_VALUE_IF_NULL(canvas, false);

		while (canvas->viewports.size()) {
			RendererViewport::Viewport *vp = RSG::viewport->viewport_owner.get_or_null(*canvas->viewports.begin());
			RETURN_VALUE_IF_NULL(vp, true);

			HashMap<RID, RendererViewport::Viewport::CanvasData>::Iterator E = vp->canvas_map.find(in_rid);
			RETURN_VALUE_IF(!E, true);
			vp->canvas_map.erase(in_rid);

			canvas->viewports.erase(*canvas->viewports.begin());
		}

		for (int i = 0; i < canvas->child_items.size(); i++) {
			canvas->child_items[i].item->parent = RID();
		}

		for (RendererCanvasRender::Light *E : canvas->lights) {
			E->canvas = RID();
		}

		for (RendererCanvasRender::LightOccluderInstance *E : canvas->occluders) {
			E->canvas = RID();
		}

		canvas_owner.free(in_rid);

	} else if (canvas_item_owner.owns(in_rid)) {
		Item *canvas_item = canvas_item_owner.get_or_null(in_rid);
		RETURN_VALUE_IF_NULL(canvas_item, true);
		_interpolation_data.notify_free_canvas_item(in_rid, *canvas_item);

		if (canvas_item->parent.is_valid()) {
			if (canvas_owner.owns(canvas_item->parent)) {
				Canvas *canvas = canvas_owner.get_or_null(canvas_item->parent);
				canvas->erase_item(canvas_item);
			} else if (canvas_item_owner.owns(canvas_item->parent)) {
				Item *item_owner = canvas_item_owner.get_or_null(canvas_item->parent);
				item_owner->child_items.erase(canvas_item);

				if (item_owner->sort_y) {
					_mark_ysort_dirty(item_owner);
				}
			}
		}

		for (int i = 0; i < canvas_item->child_items.size(); i++) {
			canvas_item->child_items[i]->parent = RID();
		}

		if (canvas_item->visibility_notifier != nullptr) {
			visibility_notifier_allocator.free(canvas_item->visibility_notifier);
		}

		canvas_item_set_material(canvas_item->self, RID());
		update_dirty_items();
		canvas_item->instance_uniforms.free(canvas_item->self);

		if (canvas_item->canvas_group != nullptr) {
			heap_delete(canvas_item->canvas_group);
			canvas_item->canvas_group = nullptr;
		}

		canvas_item_owner.free(in_rid);

	} else if (canvas_light_owner.owns(in_rid)) {
		RendererCanvasRender::Light *canvas_light = canvas_light_owner.get_or_null(in_rid);
		RETURN_VALUE_IF_NULL(canvas_light, true);
		_interpolation_data.notify_free_canvas_light(in_rid, *canvas_light);

		if (canvas_light->canvas.is_valid()) {
			Canvas *canvas = canvas_owner.get_or_null(canvas_light->canvas);
			if (canvas) {
				canvas->lights.erase(canvas_light);
			}
		}

		RSG::canvas_render->free(canvas_light->light_internal);

		canvas_light_owner.free(in_rid);

	} else if (canvas_light_occluder_owner.owns(in_rid)) {
		RendererCanvasRender::LightOccluderInstance *occluder = canvas_light_occluder_owner.get_or_null(in_rid);
		RETURN_VALUE_IF_NULL(occluder, true);
		_interpolation_data.notify_free_canvas_light_occluder(in_rid, *occluder);

		if (occluder->polygon.is_valid()) {
			LightOccluderPolygon *occluder_poly = canvas_light_occluder_polygon_owner.get_or_null(occluder->polygon);
			if (occluder_poly) {
				occluder_poly->owners.erase(occluder);
			}
		}

		if (occluder->canvas.is_valid() && canvas_owner.owns(occluder->canvas)) {
			Canvas *canvas = canvas_owner.get_or_null(occluder->canvas);
			canvas->occluders.erase(occluder);
		}

		canvas_light_occluder_owner.free(in_rid);

	} else if (canvas_light_occluder_polygon_owner.owns(in_rid)) {
		LightOccluderPolygon *occluder_poly = canvas_light_occluder_polygon_owner.get_or_null(in_rid);
		RETURN_VALUE_IF_NULL(occluder_poly, true);
		RSG::canvas_render->free(occluder_poly->occluder);

		while (occluder_poly->owners.size()) {
			(*occluder_poly->owners.begin())->polygon = RID();
			occluder_poly->owners.remove(occluder_poly->owners.begin());
		}

		canvas_light_occluder_polygon_owner.free(in_rid);
	} else {
		return false;
	}

	return true;
}

template <typename T>
void RendererCanvasCull::_free_rids(T &in_owner, const char *in_type_arg) {
	LocalVector<RID> owned = in_owner.get_owned_list();
	if (owned.size()) {
		if (owned.size() == 1) {
			PRINT_WARNING(vformat("1 RID of type \"%s\" was leaked.", in_type_arg));
		} else {
			PRINT_WARNING(vformat("%d RIDs of type \"%s\" were leaked.", owned.size(), in_type_arg));
		}
		for (const RID &rid : owned) {
			free(rid);
		}
	}
}

void RendererCanvasCull::finalize() {
	_free_rids(canvas_owner, "Canvas");
	_free_rids(canvas_item_owner, "CanvasItem");
	_free_rids(canvas_light_owner, "CanvasLight");
	_free_rids(canvas_light_occluder_owner, "CanvasLightOccluder");
	_free_rids(canvas_light_occluder_polygon_owner, "CanvasLightOccluderPolygon");
}

void RendererCanvasCull::tick() {
	if (_interpolation_data.interpolation_enabled) {
		update_interpolation_tick(true);
	}
}

void RendererCanvasCull::update_interpolation_tick(bool in_process) {
#define ORBLIT_UPDATE_INTERPOLATION_TICK(m_list_prev, m_list_curr, m_type, m_owner_list) \
	/* Detect any that were on the previous transform list that are no longer active. */ \
	for (unsigned int n = 0; n < _interpolation_data.m_list_prev->size(); n++) { \
		const RID &rid = (*_interpolation_data.m_list_prev)[n]; \
		m_type *item = m_owner_list.get_or_null(rid); \
		/* no longer active? (either the instance deleted or no longer being transformed) */ \
		if (item && !item->on_interpolate_transform_list) { \
			item->xform_prev = item->xform_curr; \
		} \
	} \
	/* and now for any in the transform list (being actively interpolated), */ \
	/* keep the previous transform value up to date and ready for next tick */ \
	if (in_process) { \
		for (unsigned int n = 0; n < _interpolation_data.m_list_curr->size(); n++) { \
			const RID &rid = (*_interpolation_data.m_list_curr)[n]; \
			m_type *item = m_owner_list.get_or_null(rid); \
			if (item) { \
				item->xform_prev = item->xform_curr; \
				item->on_interpolate_transform_list = false; \
			} \
		} \
	} \
	SWAP(_interpolation_data.m_list_curr, _interpolation_data.m_list_prev); \
	_interpolation_data.m_list_curr->clear();

	ORBLIT_UPDATE_INTERPOLATION_TICK(canvas_item_transform_update_list_prev, canvas_item_transform_update_list_curr, Item, canvas_item_owner);
	ORBLIT_UPDATE_INTERPOLATION_TICK(canvas_light_transform_update_list_prev, canvas_light_transform_update_list_curr, RendererCanvasRender::Light, canvas_light_owner);
	ORBLIT_UPDATE_INTERPOLATION_TICK(canvas_light_occluder_transform_update_list_prev, canvas_light_occluder_transform_update_list_curr, RendererCanvasRender::LightOccluderInstance, canvas_light_occluder_owner);

#undef ORBLIT_UPDATE_INTERPOLATION_TICK
}

void RendererCanvasCull::InterpolationData::notify_free_canvas_item(RID in_rid, RendererCanvasCull::Item &out_canvas_item) {
	out_canvas_item.on_interpolate_transform_list = false;

	if (!interpolation_enabled) {
		return;
	}

	// If the instance was on any of the lists, remove.
	canvas_item_transform_update_list_curr->erase_multiple_unordered(in_rid);
	canvas_item_transform_update_list_prev->erase_multiple_unordered(in_rid);
}

void RendererCanvasCull::InterpolationData::notify_free_canvas_light(RID in_rid, RendererCanvasRender::Light &out_canvas_light) {
	out_canvas_light.on_interpolate_transform_list = false;

	if (!interpolation_enabled) {
		return;
	}

	// If the instance was on any of the lists, remove.
	canvas_light_transform_update_list_curr->erase_multiple_unordered(in_rid);
	canvas_light_transform_update_list_prev->erase_multiple_unordered(in_rid);
}

void RendererCanvasCull::InterpolationData::notify_free_canvas_light_occluder(RID in_rid, RendererCanvasRender::LightOccluderInstance &out_canvas_light_occluder) {
	out_canvas_light_occluder.on_interpolate_transform_list = false;

	if (!interpolation_enabled) {
		return;
	}

	// If the instance was on any of the lists, remove.
	canvas_light_occluder_transform_update_list_curr->erase_multiple_unordered(in_rid);
	canvas_light_occluder_transform_update_list_prev->erase_multiple_unordered(in_rid);
}

RendererCanvasCull::RendererCanvasCull() {
	_canvas_cull_singleton = this;

	z_list = (RendererCanvasRender::Item **)heap_alloc(z_range * sizeof(RendererCanvasRender::Item *));
	z_last_list = (RendererCanvasRender::Item **)heap_alloc(z_range * sizeof(RendererCanvasRender::Item *));

	disable_scale = false;

	debug_redraw_time = DEFINE_PROJECT_SETTING(PropertyInfo(Variant::FLOAT, "debug/canvas_items/debug_redraw_time", PROPERTY_HINT_RANGE, "0.1,2,0.001,or_greater"), 1.0);
	debug_redraw_color = DEFINE_PROJECT_SETTING(PropertyInfo(Variant::COLOR, "debug/canvas_items/debug_redraw_color"), Color(1.0, 0.2, 0.2, 0.5));
}

RendererCanvasCull::~RendererCanvasCull() {
	heap_free(z_list);
	heap_free(z_last_list);
	_canvas_cull_singleton = nullptr;
}
