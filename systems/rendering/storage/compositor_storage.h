/**************************************************************************/
/*  compositor_storage.h                                                  */

#pragma once

#include "core/containers/rid_owner.h"
#include "systems/rendering/rendering_system_enums.h"

class RendererCompositorStorage {
private:
	static RendererCompositorStorage *singleton;
	int num_compositor_effects_with_motion_vectors = 0;

	// Compositor effect
	struct CompositorEffect {
		bool is_enabled = true;
		RenderingSystemEnums::CompositorEffectCallbackType callback_type;
		Callable callback;

		BitField<RenderingSystemEnums::CompositorEffectFlags> flags = {};
	};

	mutable RID_Owner<CompositorEffect, true> compositor_effects_owner;

	// Compositor
	struct Compositor {
		// Compositor effects
		Vector<RID> compositor_effects;
	};

	mutable RID_Owner<Compositor, true> compositor_owner;

public:
	static RendererCompositorStorage *get_singleton() { return singleton; }
	int get_num_compositor_effects_with_motion_vectors() const { return num_compositor_effects_with_motion_vectors; }

	RendererCompositorStorage();
	virtual ~RendererCompositorStorage();

	// Compositor effect
	RID compositor_effect_allocate();
	void compositor_effect_initialize(RID in_rid);
	void compositor_effect_free(RID in_rid);

	bool is_compositor_effect(RID in_effect) const {
		return compositor_effects_owner.owns(in_effect);
	}

	void compositor_effect_set_enabled(RID in_effect, bool in_enabled);
	bool compositor_effect_get_enabled(RID in_effect) const;

	void compositor_effect_set_callback(RID in_effect, RenderingSystemEnums::CompositorEffectCallbackType in_callback_type, const Callable &in_callback);
	RenderingSystemEnums::CompositorEffectCallbackType compositor_effect_get_callback_type(RID in_effect) const;
	Callable compositor_effect_get_callback(RID in_effect) const;

	void compositor_effect_set_flag(RID in_effect, RenderingSystemEnums::CompositorEffectFlags p_flag, bool in_set_arg);
	bool compositor_effect_get_flag(RID in_effect, RenderingSystemEnums::CompositorEffectFlags p_flag) const;

	// Compositor
	RID compositor_allocate();
	void compositor_initialize(RID in_rid);
	void compositor_free(RID in_rid);

	bool is_compositor(RID in_compositor) const {
		return compositor_owner.owns(in_compositor);
	}

	void compositor_set_compositor_effects(RID in_compositor, const Vector<RID> &in_effects);
	Vector<RID> compositor_get_compositor_effects(RID in_compositor, RenderingSystemEnums::CompositorEffectCallbackType in_callback_type = RenderingSystemEnums::COMPOSITOR_EFFECT_CALLBACK_TYPE_ANY, bool in_enabled_only = true) const;
};
