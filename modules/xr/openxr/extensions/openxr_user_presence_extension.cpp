/**************************************************************************/
/*  openxr_user_presence_extension.cpp                                    */

#include "openxr_user_presence_extension.h"

#include "../openxr_interface.h"

#include "core/config/project_settings.h"

OpenXRUserPresenceExtension *OpenXRUserPresenceExtension::singleton = nullptr;

OpenXRUserPresenceExtension *OpenXRUserPresenceExtension::get_singleton() {
	return singleton;
}

OpenXRUserPresenceExtension::OpenXRUserPresenceExtension() {
	singleton = this;
}

OpenXRUserPresenceExtension::~OpenXRUserPresenceExtension() {
	singleton = nullptr;
}

HashMap<String, bool *> OpenXRUserPresenceExtension::get_requested_extensions(XrVersion in_version_arg) {
	HashMap<String, bool *> request_extensions;
	if (GET_PROJECT_SETTING("xr/openxr/extensions/user_presence")) {
		request_extensions[XR_EXT_USER_PRESENCE_EXTENSION_NAME] = &available;
	}
	return request_extensions;
}

void *OpenXRUserPresenceExtension::set_system_properties_and_get_next_pointer(void *in_next_pointer) {
	if (!available) {
		return in_next_pointer;
	}

	properties.type = XR_TYPE_SYSTEM_USER_PRESENCE_PROPERTIES_EXT;
	properties.next = in_next_pointer;
	properties.supportsUserPresence = false;

	return &properties;
}

bool OpenXRUserPresenceExtension::is_active() const {
	return available && properties.supportsUserPresence;
}

void OpenXRUserPresenceExtension::on_state_ready() {
	user_present = true;
}

void OpenXRUserPresenceExtension::on_state_stopping() {
	user_present = false;
}

bool OpenXRUserPresenceExtension::on_event_polled(const XrEventDataBuffer &event) {
	if (!is_active() || event.type != XR_TYPE_EVENT_DATA_USER_PRESENCE_CHANGED_EXT) {
		return false;
	}

	const XrEventDataUserPresenceChangedEXT *user_presence_changed_event = (XrEventDataUserPresenceChangedEXT *)&event;
	if (user_present != (bool)user_presence_changed_event->isUserPresent) {
		user_present = user_presence_changed_event->isUserPresent;
		OpenXRInterface *xr_interface = OpenXRAPI::get_singleton()->get_xr_interface();
		if (xr_interface) {
			xr_interface->emit_signal(CACHED_NAME("user_presence_changed"), user_present);
		}
	}
	return true;
}

bool OpenXRUserPresenceExtension::is_user_present() const {
	return user_present;
}
