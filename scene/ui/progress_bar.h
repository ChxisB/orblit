/**************************************************************************/
/*  progress_bar.h                                                        */

#pragma once

#include "scene/ui/range.h"

class ProgressBar : public Range {
	ORBLIT_CLASS(ProgressBar, Range);

	bool show_percentage = true;
	bool indeterminate = false;
	bool editor_preview_indeterminate = false;

	struct ThemeCache {
		Ref<StyleBox> background_style;
		Ref<StyleBox> fill_style;

		Ref<Font> font;
		int font_size = 0;
		Color font_color;
		int font_outline_size = 0;
		Color font_outline_color;
	} theme_cache;

protected:
	void _notification(int in_what);
	void _validate_property(PropertyInfo &in_property) const;

	static void register_members();

	double indeterminate_min_speed = 200.0;

public:
	enum FillMode {
		FILL_BEGIN_TO_END,
		FILL_END_TO_BEGIN,
		FILL_TOP_TO_BOTTOM,
		FILL_BOTTOM_TO_TOP,
		FILL_MODE_MAX
	};

	void set_fill_mode(int in_fill);
	int get_fill_mode();

	void set_show_percentage(bool in_visible);
	bool is_percentage_shown() const;

	void set_indeterminate(bool in_indeterminate);
	bool is_indeterminate() const;

	void set_editor_preview_indeterminate(bool in_indeterminate_preview);
	bool is_editor_preview_indeterminate_enabled() const;

	Size2 get_minimum_size() const override;
	ProgressBar();

private:
	float _indeterminate_fill_progress = 0;

	FillMode mode = FILL_BEGIN_TO_END;
};

DECLARE_VARIANT_ENUM(ProgressBar::FillMode);
