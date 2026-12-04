/**************************************************************************/
/*  openxr_huawei_controller_extension.h                                  */

#pragma once

#include "openxr_extension_wrapper.h"

class OpenXRHuaweiControllerExtension : public OpenXRExtensionWrapper {
	ORBLIT_CLASS(OpenXRHuaweiControllerExtension, OpenXRExtensionWrapper);

protected:
	static void register_members() {}

public:
	virtual HashMap<String, bool *> get_requested_extensions(XrVersion in_version_arg) override;

	bool is_available();

	virtual void on_register_metadata(OpenXRInteractionProfileMetadata *in_interaction_profile_metadata) override;

private:
	bool available = false;
};
