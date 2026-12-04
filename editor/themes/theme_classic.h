/**************************************************************************/
/*  theme_classic.h                                                       */

#pragma once

#include "editor/themes/editor_theme_manager.h"

class ThemeClassic {
public:
	static void populate_shared_styles(const Ref<EditorTheme> &in_theme, EditorThemeManager::ThemeConfiguration &in_config);
	static void populate_standard_styles(const Ref<EditorTheme> &in_theme, EditorThemeManager::ThemeConfiguration &in_config);
	static void populate_editor_styles(const Ref<EditorTheme> &in_theme, EditorThemeManager::ThemeConfiguration &in_config);
};
