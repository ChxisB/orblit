/**************************************************************************/
/*  display_system_visionos.h                                             */

#pragma once

#include "backends/apple_embedded/display_system_apple_embedded.h"

class GCKeyboardHandler;

class DisplaySystemVisionOS : public DisplaySystemAppleEmbedded {
	ORBLIT_SOFTCLASS(DisplaySystemVisionOS, DisplaySystemAppleEmbedded);

	_THREAD_SAFE_CLASS_

	GCKeyboardHandler *gc_keyboard = nullptr;

	DisplaySystemVisionOS(const String &in_rendering_driver, DisplaySystemEnums::WindowMode in_mode, DisplaySystemEnums::VSyncMode in_vsync_mode, uint32_t in_flags_arg, const Vector2i *in_position, const Vector2i &in_resolution, int in_screen, DisplaySystemEnums::Context in_context_arg, int64_t in_parent_window, Error &out_error_arg);
	~DisplaySystemVisionOS();

public:
	static DisplaySystemVisionOS *get_singleton();

	static void register_visionos_driver();
	static DisplaySystem *create_func(const String &in_rendering_driver, DisplaySystemEnums::WindowMode in_mode, DisplaySystemEnums::VSyncMode in_vsync_mode, uint32_t in_flags_arg, const Vector2i *in_position, const Vector2i &in_resolution, int in_screen, DisplaySystemEnums::Context in_context_arg, int64_t in_parent_window, Error &out_error_arg);

	virtual String get_name() const override;

	virtual int screen_get_dpi(int in_screen = DisplaySystemEnums::SCREEN_OF_MAIN_WINDOW) const override;
	virtual float screen_get_scale(int in_screen = DisplaySystemEnums::SCREEN_OF_MAIN_WINDOW) const override;
	virtual float screen_get_refresh_rate(int in_screen = DisplaySystemEnums::SCREEN_OF_MAIN_WINDOW) const override;

protected:
	virtual bool _screen_hdr_is_supported() const override;
	virtual float _screen_potential_edr_headroom() const override;
	virtual float _screen_current_edr_headroom() const override;
};
