/**************************************************************************/
/*  base_material_3d_stencil.cpp                                          */

// Stencil presets. Outline and X-ray write the stencil from this material and
// draw the effect from a next pass the material creates and owns.

#include "scene/resources/material.h"

static const char *const STENCIL_OWNED_META = "_stencil_owned";

Ref<BaseMaterial3D> BaseMaterial3D::_get_stencil_next_pass() const {
	const Ref<Material> pass = get_next_pass();
	if (pass.is_null() || !pass->has_meta(STENCIL_OWNED_META)) {
		return Ref<BaseMaterial3D>();
	}
	return pass;
}

void BaseMaterial3D::_prepare_stencil_effect() {
	const bool xray = stencil_mode == STENCIL_MODE_XRAY;
	if (stencil_mode != STENCIL_MODE_OUTLINE && !xray) {
		// Drop the owned pass, keeping whatever was chained after it.
		const Ref<Material> pass = get_next_pass();
		if (pass.is_valid() && pass->has_meta(STENCIL_OWNED_META)) {
			set_next_pass(pass->get_next_pass());
		}
		return;
	}

	Ref<BaseMaterial3D> pass = _get_stencil_next_pass();
	if (pass.is_null()) {
		pass = Ref<BaseMaterial3D>(heap_new(StandardMaterial3D));
		pass->set_meta(STENCIL_OWNED_META, true);
		pass->set_next_pass(get_next_pass());
		set_next_pass(pass);
	}
	_configure_stencil_pass(pass, xray);
}

// X-ray draws through walls at the mesh's size. Outline is hidden by them and grown.
void BaseMaterial3D::_configure_stencil_pass(const Ref<BaseMaterial3D> &in_pass, bool in_xray) {
	set_stencil_flags(STENCIL_FLAG_WRITE);
	set_stencil_compare(STENCIL_COMPARE_ALWAYS);

	BaseMaterial3D &pass = **in_pass;
	pass.set_render_priority(get_render_priority() + 1);
	pass.set_shading_mode(SHADING_MODE_UNSHADED);
	pass.set_transparency(TRANSPARENCY_ALPHA);
	pass.set_flag(FLAG_DISABLE_DEPTH_TEST, in_xray);
	pass.set_grow_enabled(!in_xray);
	pass.set_grow(in_xray ? 0.0f : stencil_effect_outline_thickness);
	pass.set_albedo(stencil_effect_color);
	pass.set_stencil_mode(STENCIL_MODE_CUSTOM);
	pass.set_stencil_flags(STENCIL_FLAG_READ);
	pass.set_stencil_compare(STENCIL_COMPARE_NOT_EQUAL);
	pass.set_stencil_reference(stencil_reference);
}

// A pass either reads the stencil or writes it. The newly ticked side wins,
// and reading wins when both are ticked at once.
int BaseMaterial3D::_resolve_stencil_flags(int in_current, int in_wanted) {
	const int writes = STENCIL_FLAG_WRITE | STENCIL_FLAG_WRITE_DEPTH_FAIL;
	int wanted = in_wanted;
	if ((wanted & STENCIL_FLAG_READ) && (in_current & writes)) {
		wanted &= STENCIL_FLAG_READ;
	}
	if ((wanted & writes) && (in_current & STENCIL_FLAG_READ)) {
		wanted &= writes;
	}
	if ((wanted & STENCIL_FLAG_READ) && (wanted & writes)) {
		wanted &= STENCIL_FLAG_READ;
	}
	return wanted;
}

void BaseMaterial3D::set_stencil_mode(StencilMode in_stencil_mode) {
	if (stencil_mode == in_stencil_mode) {
		return;
	}
	if (in_stencil_mode == STENCIL_MODE_OUTLINE || in_stencil_mode == STENCIL_MODE_XRAY) {
		RETURN_IF_EDITOR_MSG(get_render_priority() >= RENDER_PRIORITY_MAX, vformat("Cannot use stencil mode Outline or Xray, when render priority is RENDER_PRIORITY_MAX(%d).", RENDER_PRIORITY_MAX));
	}
	stencil_mode = in_stencil_mode;
	_prepare_stencil_effect();
	_queue_shader_change();
	notify_property_list_changed();
}

void BaseMaterial3D::set_stencil_flags(int in_stencil_flags) {
	if (stencil_flags == in_stencil_flags) {
		return;
	}
	stencil_flags = _resolve_stencil_flags(stencil_flags, in_stencil_flags);
	_queue_shader_change();
}

void BaseMaterial3D::set_stencil_compare(StencilCompare in_op) {
	_switch_variant(stencil_compare, in_op);
}

// The owned pass follows the reference value, color and thickness.
void BaseMaterial3D::set_stencil_reference(int in_reference) {
	if (stencil_reference == in_reference) {
		return;
	}
	stencil_reference = in_reference;
	_queue_shader_change();

	const Ref<BaseMaterial3D> pass = _get_stencil_next_pass();
	if (pass.is_valid()) {
		pass->set_stencil_reference(in_reference);
	}
}

void BaseMaterial3D::set_stencil_effect_color(const Color &in_color) {
	if (stencil_effect_color == in_color) {
		return;
	}
	stencil_effect_color = in_color;

	const Ref<BaseMaterial3D> pass = _get_stencil_next_pass();
	if (pass.is_valid()) {
		pass->set_albedo(in_color);
	}
}

void BaseMaterial3D::set_stencil_effect_outline_thickness(float in_outline_thickness) {
	if (stencil_effect_outline_thickness == in_outline_thickness) {
		return;
	}
	stencil_effect_outline_thickness = in_outline_thickness;

	const Ref<BaseMaterial3D> pass = _get_stencil_next_pass();
	if (pass.is_valid()) {
		pass->set_grow(in_outline_thickness);
	}
}
