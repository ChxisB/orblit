/**************************************************************************/
/*  color_channel_selector.h                                              */

#pragma once

#include "scene/ui/box_container.h"

class PanelContainer;
class Button;

class ColorChannelSelector : public HBoxContainer {
	ORBLIT_CLASS(ColorChannelSelector, HBoxContainer);

	static const unsigned int CHANNEL_COUNT = 4;

public:
	ColorChannelSelector();

	void set_available_channels_mask(uint32_t in_mask_arg);
	uint32_t get_selected_channels_mask() const;
	Vector4 get_selected_channel_factors() const;

private:
	void _notification(int in_what);

	void on_channel_button_toggled(bool in_unused_pressed);
	void create_button(unsigned int in_channel_index, const String &in_text, Control *in_parent);
	void on_toggled(bool in_pressed);

	static void register_members();

	Button *channel_buttons[CHANNEL_COUNT] = {};
	PanelContainer *panel = nullptr;
	Button *toggle_button = nullptr;
};
