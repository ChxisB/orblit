/**************************************************************************/
/*  stats_overlay.h                                                       */

#pragma once

#include "frame_window.h"
#include "stats_sample.h"

#include "scene/ui/label.h"

class StatsOverlay final : public Label {
	ORBLIT_CLASS(StatsOverlay, Label);

public:
	enum Section {
		SECTION_FRAME = 1,
		SECTION_RENDER = 2,
		SECTION_MEMORY = 4,
		SECTION_SCENE = 8,
		SECTION_PHYSICS = 16,
	};

private:
	BitField<Section> sections = SECTION_FRAME | SECTION_RENDER | SECTION_MEMORY;
	double refresh_interval = 0.5;
	StringName toggle_action;
	FrameWindow window;

	StatsSample _read_sample() const;
	void _refresh();
	void _sync_processing();
	bool _is_editor_preview() const;

protected:
	void _notification(int in_what);
	void _validate_property(PropertyInfo &in_property) const;
	static void register_members();
	void input(const Ref<InputEvent> &in_event) override;

public:
	// Pure, so a test can print any sample.
	[[nodiscard]] static String format(const StatsSample &in_sample, BitField<Section> in_sections);

	void set_sections(BitField<Section> in_sections);
	BitField<Section> get_sections() const { return sections; }

	void set_refresh_interval(double in_seconds) { refresh_interval = MAX(in_seconds, 0.05); }
	double get_refresh_interval() const { return refresh_interval; }

	void set_toggle_action(const StringName &in_action_arg);
	StringName get_toggle_action() const { return toggle_action; }
};

DECLARE_VARIANT_BITFIELD(StatsOverlay::Section);
