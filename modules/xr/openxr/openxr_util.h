/**************************************************************************/
/*  openxr_util.h                                                         */

#pragma once

#include "core/string/ustring.h"

#include <openxr/openxr.h>
#include <openxr/openxr_reflection.h>

#define XR_ENUM_CASE_STR(name, val) \
	case name: \
		return #name;
#define XR_ENUM_SWITCH(enumType, var) \
	switch (var) { \
		XR_LIST_ENUM_##enumType(XR_ENUM_CASE_STR) default : return "Unknown " #enumType ": " + String::num_int64(int64_t(var)); \
	}

class OpenXRUtil {
public:
	static String get_result_string(XrResult in_result);
	static String get_view_configuration_name(XrViewConfigurationType in_view_configuration);
	static String get_reference_space_name(XrReferenceSpaceType in_reference_space);
	static String get_structure_type_name(XrStructureType in_structure_type);
	static String get_session_state_name(XrSessionState in_session_state);
	static String get_action_type_name(XrActionType in_action_type);
	static String get_environment_blend_mode_name(XrEnvironmentBlendMode in_blend_mode);
	static String make_xr_version_string(XrVersion in_version_arg);
	static String get_handle_as_hex_string(void *in_handle_arg);
	static String string_from_xruuid(const XrUuid &xr_uuid);
	static XrUuid xruuid_from_string(const String &in_uuid);

	// Copied from OpenXR xr_linear.h private header, so we can still link against
	// system-provided packages without relying on our `thirdparty` code.

	// Column-major, pre-multiplied. This type does not exist in the OpenXR API and is provided for convenience.
	typedef struct XrMatrix4x4f {
		float m[16];
	} XrMatrix4x4f;

	static void XrMatrix4x4f_CreateProjection(XrMatrix4x4f *result, const float tanAngleLeft, const float tanAngleRight,
			const float tanAngleUp, const float tanAngleDown, const float nearZ, const float farZ);
	static void XrMatrix4x4f_CreateProjectionFov(XrMatrix4x4f *result, const XrFovf fov, const float nearZ, const float farZ);
};
