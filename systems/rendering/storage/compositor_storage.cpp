/**************************************************************************/
/*  compositor_storage.cpp                                                */

#include "compositor_storage.h"

// Storage

RendererCompositorStorage *RendererCompositorStorage::singleton = nullptr;

RendererCompositorStorage::RendererCompositorStorage() {
	singleton = this;
}

RendererCompositorStorage::~RendererCompositorStorage() {
	singleton = nullptr;
}

// Compositor effect

RID RendererCompositorStorage::compositor_effect_allocate() {
	return compositor_effects_owner.allocate_rid();
}

void RendererCompositorStorage::compositor_effect_initialize(RID in_rid) {
	compositor_effects_owner.initialize_rid(in_rid, CompositorEffect());
}

void RendererCompositorStorage::compositor_effect_free(RID in_rid) {
	CompositorEffect *effect = compositor_effects_owner.get_or_null(in_rid);
	RETURN_IF_NULL(effect);

	// Remove this RID from any compositor that uses it.
	for (const RID &compositor_rid : compositor_owner.get_owned_list()) {
		Compositor *compositor = compositor_owner.get_or_null(compositor_rid);
		if (compositor) {
			compositor->compositor_effects.erase(in_rid);
		}
	}

	// Update motion vector count if needed.
	if (effect->is_enabled && effect->flags.has_flag(RenderingSystemEnums::CompositorEffectFlags::COMPOSITOR_EFFECT_FLAG_NEEDS_MOTION_VECTORS)) {
		num_compositor_effects_with_motion_vectors--;
	}

	compositor_effects_owner.free(in_rid);
}

void RendererCompositorStorage::compositor_effect_set_callback(RID in_effect, RenderingSystemEnums::CompositorEffectCallbackType in_callback_type, const Callable &in_callback) {
	CompositorEffect *effect = compositor_effects_owner.get_or_null(in_effect);
	RETURN_IF_NULL(effect);

	effect->callback_type = in_callback_type;
	effect->callback = in_callback;
}

void RendererCompositorStorage::compositor_effect_set_enabled(RID in_effect, bool in_enabled) {
	CompositorEffect *effect = compositor_effects_owner.get_or_null(in_effect);
	RETURN_IF_NULL(effect);

	if (effect->is_enabled != in_enabled && effect->flags.has_flag(RenderingSystemEnums::CompositorEffectFlags::COMPOSITOR_EFFECT_FLAG_NEEDS_MOTION_VECTORS)) {
		if (in_enabled) {
			num_compositor_effects_with_motion_vectors++;
		} else {
			num_compositor_effects_with_motion_vectors--;
		}
	}

	effect->is_enabled = in_enabled;
}

bool RendererCompositorStorage::compositor_effect_get_enabled(RID in_effect) const {
	CompositorEffect *effect = compositor_effects_owner.get_or_null(in_effect);
	RETURN_VALUE_IF_NULL(effect, false);

	return effect->is_enabled;
}

RenderingSystemEnums::CompositorEffectCallbackType RendererCompositorStorage::compositor_effect_get_callback_type(RID in_effect) const {
	CompositorEffect *effect = compositor_effects_owner.get_or_null(in_effect);
	RETURN_VALUE_IF_NULL(effect, RenderingSystemEnums::COMPOSITOR_EFFECT_CALLBACK_TYPE_MAX);

	return effect->callback_type;
}

Callable RendererCompositorStorage::compositor_effect_get_callback(RID in_effect) const {
	CompositorEffect *effect = compositor_effects_owner.get_or_null(in_effect);
	RETURN_VALUE_IF_NULL(effect, Callable());

	return effect->callback;
}

void RendererCompositorStorage::compositor_effect_set_flag(RID in_effect, RenderingSystemEnums::CompositorEffectFlags p_flag, bool in_set_arg) {
	CompositorEffect *effect = compositor_effects_owner.get_or_null(in_effect);
	RETURN_IF_NULL(effect);

	if (effect->is_enabled && p_flag == RenderingSystemEnums::CompositorEffectFlags::COMPOSITOR_EFFECT_FLAG_NEEDS_MOTION_VECTORS) {
		bool was_set = effect->flags.has_flag(RenderingSystemEnums::CompositorEffectFlags::COMPOSITOR_EFFECT_FLAG_NEEDS_MOTION_VECTORS);

		if (was_set != in_set_arg) {
			if (in_set_arg) {
				num_compositor_effects_with_motion_vectors++;
			} else {
				num_compositor_effects_with_motion_vectors--;
			}
		}
	}

	if (in_set_arg) {
		effect->flags.set_flag(p_flag);
	} else {
		effect->flags.clear_flag(p_flag);
	}
}

bool RendererCompositorStorage::compositor_effect_get_flag(RID in_effect, RenderingSystemEnums::CompositorEffectFlags p_flag) const {
	CompositorEffect *effect = compositor_effects_owner.get_or_null(in_effect);
	RETURN_VALUE_IF_NULL(effect, false);

	return effect->flags.has_flag(p_flag);
}

// Compositor

RID RendererCompositorStorage::compositor_allocate() {
	return compositor_owner.allocate_rid();
}

void RendererCompositorStorage::compositor_initialize(RID in_rid) {
	compositor_owner.initialize_rid(in_rid, Compositor());
}

void RendererCompositorStorage::compositor_free(RID in_rid) {
	compositor_owner.free(in_rid);
}

// compositor effects

void RendererCompositorStorage::compositor_set_compositor_effects(RID in_compositor, const Vector<RID> &in_effects) {
	Compositor *compositor = compositor_owner.get_or_null(in_compositor);
	RETURN_IF_NULL(compositor);

	compositor->compositor_effects.clear();
	for (const RID &effect : in_effects) {
		if (is_compositor_effect(effect)) {
			compositor->compositor_effects.push_back(effect);
		}
	}
}

Vector<RID> RendererCompositorStorage::compositor_get_compositor_effects(RID in_compositor, RenderingSystemEnums::CompositorEffectCallbackType in_callback_type, bool in_enabled_only) const {
	Compositor *compositor = compositor_owner.get_or_null(in_compositor);
	RETURN_VALUE_IF_NULL(compositor, Vector<RID>());

	if (in_enabled_only || in_callback_type != RenderingSystemEnums::COMPOSITOR_EFFECT_CALLBACK_TYPE_ANY) {
		Vector<RID> effects;

		for (RID rid : compositor->compositor_effects) {
			if ((!in_enabled_only || compositor_effect_get_enabled(rid)) && (in_callback_type == RenderingSystemEnums::COMPOSITOR_EFFECT_CALLBACK_TYPE_ANY || compositor_effect_get_callback_type(rid) == in_callback_type)) {
				effects.push_back(rid);
			}
		}

		return effects;
	} else {
		return compositor->compositor_effects;
	}
}
