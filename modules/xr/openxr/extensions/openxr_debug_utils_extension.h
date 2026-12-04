/**************************************************************************/
/*  openxr_debug_utils_extension.h                                        */

#pragma once

#include "../util.h"
#include "openxr_extension_wrapper.h"

class OpenXRDebugUtilsExtension : public OpenXRExtensionWrapper {
	ORBLIT_CLASS(OpenXRDebugUtilsExtension, OpenXRExtensionWrapper);

protected:
	static void register_members() {}

public:
	static OpenXRDebugUtilsExtension *get_singleton();

	OpenXRDebugUtilsExtension();
	virtual ~OpenXRDebugUtilsExtension() override;

	virtual HashMap<String, bool *> get_requested_extensions(XrVersion in_version_arg) override;
	virtual void on_instance_created(const XrInstance in_instance) override;
	virtual void on_instance_destroyed() override;

	bool get_active();

	void set_object_name(XrObjectType in_object_type, uint64_t in_object_handle, const char *in_object_name);
	void begin_debug_label_region(const char *in_label_name);
	void end_debug_label_region();
	void insert_debug_label(const char *in_label_name);

private:
	static OpenXRDebugUtilsExtension *singleton;

	// related extensions
	bool debug_utils_ext = false;

	// debug handlers
	XrDebugUtilsMessengerEXT default_messenger = XR_NULL_HANDLE;

	static XrBool32 XRAPI_PTR _debug_callback(XrDebugUtilsMessageSeverityFlagsEXT in_message_severity, XrDebugUtilsMessageTypeFlagsEXT in_message_types, const XrDebugUtilsMessengerCallbackDataEXT *in_callback_data, void *in_user_data);
	XrBool32 debug_callback(XrDebugUtilsMessageSeverityFlagsEXT in_message_severity, XrDebugUtilsMessageTypeFlagsEXT in_message_types, const XrDebugUtilsMessengerCallbackDataEXT *in_callback_data, void *in_user_data);

	// OpenXR API call wrappers
	EXT_PROTO_XRRESULT_FUNC3(xrCreateDebugUtilsMessengerEXT, (XrInstance), in_instance, (const XrDebugUtilsMessengerCreateInfoEXT *), in_create_info, (XrDebugUtilsMessengerEXT *), in_messenger)
	EXT_PROTO_XRRESULT_FUNC1(xrDestroyDebugUtilsMessengerEXT, (XrDebugUtilsMessengerEXT), in_messenger)
	EXT_PROTO_XRRESULT_FUNC2(xrSetDebugUtilsObjectNameEXT, (XrInstance), in_instance, (const XrDebugUtilsObjectNameInfoEXT *), in_name_info)
	EXT_PROTO_XRRESULT_FUNC2(xrSessionBeginDebugUtilsLabelRegionEXT, (XrSession), in_session_arg, (const XrDebugUtilsLabelEXT *), in_label_info)
	EXT_PROTO_XRRESULT_FUNC1(xrSessionEndDebugUtilsLabelRegionEXT, (XrSession), in_session_arg)
	EXT_PROTO_XRRESULT_FUNC2(xrSessionInsertDebugUtilsLabelEXT, (XrSession), in_session_arg, (const XrDebugUtilsLabelEXT *), in_label_info)
};
