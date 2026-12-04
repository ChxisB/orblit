/**************************************************************************/
/*  editor_icons.h                                                        */

#pragma once

#include "scene/resources/theme.h"

void editor_configure_icons(bool in_dark_icon_and_font);
void editor_register_icons(const Ref<Theme> &in_theme, bool in_dark_theme, float in_icon_saturation, int in_thumb_size, float in_gizmo_handle_scale);
void editor_copy_icons(const Ref<Theme> &in_theme, const Ref<Theme> &in_old_theme);

String get_default_project_icon();
