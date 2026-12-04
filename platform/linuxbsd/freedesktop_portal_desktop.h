/**************************************************************************/
/*  freedesktop_portal_desktop.h                                          */

#pragma once

#ifdef DBUS_ENABLED

#include "core/containers/safe_refcount.h"
#include "core/object/object.h"
#include "core/os/mutex.h"
#include "core/os/thread.h"
#include "systems/display/display_system_enums.h"

struct DBusMessage;
struct DBusConnection;
struct DBusMessageIter;

class FreeDesktopPortalDesktop : public Object {
	ORBLIT_SOFTCLASS(FreeDesktopPortalDesktop, Object);

private:
	bool unsupported = false;

	enum ReadVariantType {
		VAR_TYPE_UINT32, // u
		VAR_TYPE_BOOL, // b
		VAR_TYPE_COLOR, // (ddd)
	};

	static bool try_parse_variant(DBusMessage *in_reply_message, ReadVariantType in_type_arg, void *out_value_arg);
	// Read a setting from org.freekdesktop.portal.Settings
	bool read_setting(const char *in_namespace, const char *in_key, ReadVariantType in_type_arg, void *out_value_arg);

	static void append_dbus_string(DBusMessageIter *in_iter, const String &in_string_arg);
	static void append_dbus_dict_options(DBusMessageIter *in_iter, const TypedArray<Dictionary> &in_options, HashMap<String, String> &out_ids);
	static void append_dbus_dict_filters(DBusMessageIter *in_iter, const Vector<String> &in_filter_names, const Vector<String> &in_filter_exts, const Vector<String> &in_filter_mimes);
	static void append_dbus_dict_string(DBusMessageIter *in_iter, const String &in_key, const String &in_value, bool in_as_byte_array = false);
	static void append_dbus_dict_bool(DBusMessageIter *in_iter, const String &in_key, bool in_value);

	static bool file_chooser_parse_response(DBusMessageIter *in_iter, const Vector<String> &in_names, const HashMap<String, String> &in_ids, bool &out_cancel, Vector<String> &out_urls, int &out_index_arg, Dictionary &out_options);
	static bool color_picker_parse_response(DBusMessageIter *in_iter, bool &out_cancel, Color &out_color_arg);

	static Error make_request_token(String &out_token_arg);
	bool send_request(DBusMessage *in_message, const String &out_token_arg, String &out_response_path, String &out_response_filter);

	struct ColorPickerData {
		Callable callback;
		String filter;
		String path;
	};

	struct ColorPickerCallback {
		Callable callback;
		Variant status;
		Variant color;
	};
	List<ColorPickerCallback> pending_color_cbs;

	Mutex color_picker_mutex;
	Vector<ColorPickerData> color_pickers;

	struct FileDialogData {
		Vector<String> filter_names;
		HashMap<String, String> option_ids;
		DisplaySystemEnums::WindowID prev_focus = DisplaySystemEnums::INVALID_WINDOW_ID;
		Callable callback;
		String filter;
		String path;
		bool opt_in_cb = false;
	};

	struct FileDialogCallback {
		Callable callback;
		Variant status;
		Variant files;
		Variant index;
		Variant options;
		bool opt_in_cb = false;
	};
	List<FileDialogCallback> pending_file_cbs;

	Mutex file_dialog_mutex;
	Vector<FileDialogData> file_dialogs;
	Thread monitor_thread;
	SafeFlag monitor_thread_abort;
	DBusConnection *monitor_connection = nullptr;

	String theme_path;
	Callable system_theme_changed;
	void _system_theme_changed_callback();
	bool _is_interface_supported(const char *in_iface, uint32_t in_minimum_version);

	Mutex inhibit_mutex;
	String inhibit_path;
	String inhibit_filter;

	static void _thread_monitor(void *in_ud);

public:
	FreeDesktopPortalDesktop();
	~FreeDesktopPortalDesktop();

	bool is_supported() { return !unsupported; }
	bool is_file_chooser_supported();
	bool is_settings_supported();
	bool is_screenshot_supported();
	bool is_inhibit_supported();

	// org.freedesktop.portal.FileChooser methods.
	Error file_dialog_show(DisplaySystemEnums::WindowID in_window_id, const String &in_xid, const String &in_title, const String &in_current_directory, const String &in_root, const String &in_filename, DisplaySystemEnums::FileDialogMode in_mode, const Vector<String> &in_filters, const TypedArray<Dictionary> &in_options, const Callable &in_callback, bool in_options_in_cb);
	void process_callbacks();

	// org.freedesktop.portal.Settings methods.

	// Retrieve the system's preferred color scheme.
	// 0: No preference or unknown.
	// 1: Prefer dark appearance.
	// 2: Prefer light appearance.
	uint32_t get_appearance_color_scheme();
	Color get_appearance_accent_color();
	void set_system_theme_change_callback(const Callable &in_system_theme_changed) {
		system_theme_changed = in_system_theme_changed;
	}

	// Retrieve high-contrast setting.
	// -1: Unknown.
	// 0: Disabled.
	// 1: Enabled.
	uint32_t get_high_contrast();

	// org.freedesktop.portal.Screenshot methods.
	bool color_picker(const String &in_xid, const Callable &in_callback);

	// org.freedesktop.portal.Inhibit methods.
	bool inhibit(const String &in_xid);
	void uninhibit();
};

#endif // DBUS_ENABLED
