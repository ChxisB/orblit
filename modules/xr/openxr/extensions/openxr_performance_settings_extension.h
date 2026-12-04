/**************************************************************************/
/*  openxr_performance_settings_extension.h                               */

#pragma once

#include "../openxr_interface.h"
#include "../util.h"
#include "openxr_extension_wrapper.h"

class OpenXRPerformanceSettingsExtension : public OpenXRExtensionWrapper {
public:
	static OpenXRPerformanceSettingsExtension *get_singleton();

	OpenXRPerformanceSettingsExtension();
	virtual ~OpenXRPerformanceSettingsExtension() override;

	virtual HashMap<String, bool *> get_requested_extensions(XrVersion in_version_arg) override;

	virtual void on_instance_created(const XrInstance in_instance) override;
	virtual bool on_event_polled(const XrEventDataBuffer &event) override;

	bool is_available();

	void set_cpu_level(OpenXRInterface::PerfSettingsLevel in_level);
	void set_gpu_level(OpenXRInterface::PerfSettingsLevel in_level);

private:
	static OpenXRPerformanceSettingsExtension *singleton;

	bool available = false;

	XrPerfSettingsLevelEXT level_to_openxr(OpenXRInterface::PerfSettingsLevel in_level);
	OpenXRInterface::PerfSettingsSubDomain openxr_to_sub_domain(XrPerfSettingsSubDomainEXT in_sub_domain);
	OpenXRInterface::PerfSettingsNotificationLevel openxr_to_notification_level(XrPerfSettingsNotificationLevelEXT in_notification_level);

	EXT_PROTO_XRRESULT_FUNC3(xrPerfSettingsSetPerformanceLevelEXT, (XrSession), session, (XrPerfSettingsDomainEXT), domain, (XrPerfSettingsLevelEXT), level)
};
