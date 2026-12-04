/**************************************************************************/
/*  game_view_feature_gate.h                                              */

#pragma once

#include "editor/run/editor_run_bar.h"
#include "editor/settings/editor_feature_profile.h"

// Follows whether the feature profile allows the Game view. A profile can
// switch it off while a game runs, so that one run still has to be wound down.
class GameViewFeatureGate {
	bool enabled = true;
	bool lost_mid_play = false;

public:
	void refresh() {
		const Ref<EditorFeatureProfile> profile = EditorFeatureProfileManager::get_singleton()->get_current_profile();
		enabled = profile.is_null() || !profile->is_feature_disabled(EditorFeatureProfile::FEATURE_GAME);
		lost_mid_play = !enabled && EditorRunBar::get_singleton()->is_playing();
	}

	[[nodiscard]] bool is_enabled() const { return enabled; }
	[[nodiscard]] bool hears_stop() const { return enabled || lost_mid_play; }
	void settle() { lost_mid_play = false; }
};
