/**************************************************************************/
/*  color_channel_selector.cpp                                            */

#include "color_channel_selector.h"

#include "core/object/callable_mp.h"
#include "editor/themes/editor_scale.h"
#include "scene/resources/style_box.h"
#include "scene/ui/box_container.h"
#include "scene/ui/button.h"
#include "scene/ui/panel_container.h"

ColorChannelSelector::ColorChannelSelector() {
	toggle_button = heap_new(Button);
	toggle_button->set_flat(true);
	toggle_button->set_toggle_mode(true);
	toggle_button->connect(SCENE_NAME(toggled), member_callable(this, &ColorChannelSelector::on_toggled));
	toggle_button->set_tooltip_text(TTRC("Toggle color channel preview selection."));
	toggle_button->set_v_size_flags(Control::SIZE_SHRINK_BEGIN);
	toggle_button->set_theme_type_variation("PreviewLightButton");
	add_child(toggle_button);

	panel = heap_new(PanelContainer);
	panel->hide();

	HBoxContainer *container = heap_new(HBoxContainer);
	container->add_theme_constant_override("separation", 0);

	create_button(0, "R", container);
	create_button(1, "G", container);
	create_button(2, "B", container);
	create_button(3, "A", container);

	// Use a bit of transparency to be less distracting.
	set_modulate(Color(1, 1, 1, 0.7));

	panel->add_child(container);

	add_child(panel);
}

void ColorChannelSelector::_notification(int in_what) {
	if (in_what == NOTIFICATION_THEME_CHANGED) {
		// PanelContainer's background is invisible in the editor. We need a background.
		// And we need this in turn because buttons don't look good without background (for example, hover is transparent).
		Ref<StyleBox> bg_style = get_theme_stylebox(SCENE_NAME(panel), "TabContainer");
		RETURN_IF(bg_style.is_null());
		bg_style = bg_style->duplicate();
		// The default content margin makes the widget become a bit too large. It should be like mini-toolbar.
		bg_style->set_content_margin(SIDE_LEFT, 1.0f * EDSCALE);
		bg_style->set_content_margin(SIDE_RIGHT, 1.0f * EDSCALE);
		bg_style->set_content_margin(SIDE_TOP, 1.0f * EDSCALE);
		bg_style->set_content_margin(SIDE_BOTTOM, 1.0f * EDSCALE);
		panel->add_theme_style_override(SCENE_NAME(panel), bg_style);

		Ref<Texture2D> icon = get_editor_theme_icon(CACHED_NAME("TexturePreviewChannels"));
		toggle_button->set_button_icon(icon);
	}
}

void ColorChannelSelector::set_available_channels_mask(uint32_t in_mask_arg) {
	for (unsigned int i = 0; i < CHANNEL_COUNT; ++i) {
		const bool available = (in_mask_arg & (1u << i)) != 0;
		Button *button = channel_buttons[i];
		button->set_visible(available);
	}
}

void ColorChannelSelector::on_channel_button_toggled(bool in_unused_pressed) {
	emit_signal("selected_channels_changed");
}

uint32_t ColorChannelSelector::get_selected_channels_mask() const {
	uint32_t mask = 0;
	for (unsigned int i = 0; i < CHANNEL_COUNT; ++i) {
		Button *button = channel_buttons[i];
		if (button->is_visible() && channel_buttons[i]->is_pressed()) {
			mask |= (1 << i);
		}
	}
	return mask;
}

// Helper
Vector4 ColorChannelSelector::get_selected_channel_factors() const {
	Vector4 channel_factors;
	const uint32_t mask = get_selected_channels_mask();
	for (unsigned int i = 0; i < CHANNEL_COUNT; ++i) {
		if ((mask & (1 << i)) != 0) {
			channel_factors[i] = 1;
		}
	}
	return channel_factors;
}

void ColorChannelSelector::create_button(unsigned int in_channel_index, const String &in_text, Control *in_parent) {
	RETURN_IF(in_channel_index >= CHANNEL_COUNT);
	RETURN_IF(channel_buttons[in_channel_index] != nullptr);
	Button *button = heap_new(Button);
	button->set_text(in_text);
	button->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	button->set_toggle_mode(true);
	button->set_pressed(true);

	// Don't show focus, it stands out too much and remains visible which can be confusing.
	button->add_theme_style_override("focus", heap_new(StyleBoxEmpty));

	// Make it look similar to toolbar buttons.
	button->set_theme_type_variation(SCENE_NAME(FlatButton));

	button->connect(SCENE_NAME(toggled), member_callable(this, &ColorChannelSelector::on_channel_button_toggled));
	in_parent->add_child(button);
	channel_buttons[in_channel_index] = button;
}

void ColorChannelSelector::on_toggled(bool in_pressed) {
	panel->set_visible(in_pressed);
}

void ColorChannelSelector::register_members() {
	ADD_SIGNAL(MethodInfo("selected_channels_changed"));
}
