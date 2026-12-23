/**************************************************************************/
/*  audio_meter_notches.h                                                 */

#pragma once

#include "core/containers/local_vector.h"
#include "scene/ui/control.h"

// The dB scale drawn beside the meters of a bus strip.
class EditorAudioMeterNotches : public Control {
	ORBLIT_CLASS(EditorAudioMeterNotches, Control);

	static constexpr float LINE_LENGTH = 5.0f;
	static constexpr float LABEL_SPACE = 2.0f;

	struct Notch {
		float position = 0; // From 0 at the bottom to 1 at the top.
		float db = 0;
		bool labeled = false;
	};

	LocalVector<Notch> notches;

	struct ThemeCache {
		Color notch_color;

		Ref<Font> font;
		int font_size = 0;
	} theme_cache;

	virtual void _update_theme_item_cache() override;

	static void register_members();
	void _notification(int in_what);
	void _draw_audio_notches();

public:
	void add_notch(float in_normalized_offset, float in_db_value, bool in_render_value = false);
	Size2 get_minimum_size() const override;
};
