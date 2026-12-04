/**************************************************************************/
/*  winrt_utils.h                                                         */

#pragma once

#include "winrt_defines.h"

#include "core/typedefs.h"
#include "core/variant/callable.h"
#include "core/variant/variant.h"
#include "systems/display/display_system_enums.h"

#include <windows.h>

class WinRTWindowData;
class Texture2D;

class WinRTUtils {
public:
	static bool is_api_contract_present(const String &in_contract, uint16_t in_version_arg);
	static bool is_type_present(const String &in_type_arg);
	static HRESULT activation_factory(const String &in_class_name, REFIID in_iid, void **in_factory);

	static bool is_initialized();

	static void init();
	static bool create_queue(const String &in_appid);
	static void destroy_queue();
	static void cleanup();

	static bool try_show_onecore_emoji_picker();
	static Vector<String> get_preferred_locales();

	static WinRTWindowData *create_wd(HWND in_window_arg, const Callable &in_color_cb, int64_t in_window_id);
	static bool window_has_display_info(const WinRTWindowData *in_data_arg);
	static void window_get_advanced_color_info(const WinRTWindowData *in_data_arg, bool &out_hdr_supported, float &out_min_luminance, float &out_max_luminance, float &out_max_average_luminance, float &out_sdr_white_level);
	static void destroy_wd(WinRTWindowData *in_data_arg);

	static DisplaySystemEnums::NotificationID send_toast_notification(const String &in_title, const String &in_text, const Ref<Texture2D> &in_image_arg, const Callable &in_callback);
	static void hide_toast_notification(DisplaySystemEnums::NotificationID in_id_arg);
};
