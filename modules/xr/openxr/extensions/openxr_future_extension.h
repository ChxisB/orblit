/**************************************************************************/
/*  openxr_future_extension.h                                             */

#pragma once

/*
	The OpenXR future extension forms the basis of OpenXR's ability to
	execute logic asynchronously.

	Asynchronous functions will return a future object which can be
	polled each frame to determine if the asynchronous function has
	been completed.

	If so the future can be used to obtain final return values.
	The API call for this is often part of the extension that utilizes
	the future.

	We will be using Orblit Callables to drive responses on futures.
*/

#include "../util.h"
#include "openxr_extension_wrapper.h"

#include "core/object/ref_counted.h"

#include <openxr/openxr.h>

class OpenXRFutureExtension;

class OpenXRFutureResult : public RefCounted {
	ORBLIT_CLASS(OpenXRFutureResult, RefCounted);

	friend class OpenXRFutureExtension;

protected:
	static void register_members();

	void _mark_as_finished();
	void _mark_as_cancelled();

public:
	enum ResultStatus {
		RESULT_RUNNING,
		RESULT_FINISHED,
		RESULT_CANCELLED,
	};

	ResultStatus get_status() const;
	XrFutureEXT get_future() const;

	void set_result_value(const Variant &in_result_value);
	Variant get_result_value() const;

	void cancel_future();

	OpenXRFutureResult(XrFutureEXT in_future, const Callable &in_on_success);

private:
	ResultStatus status = RESULT_RUNNING;
	XrFutureEXT future;
	Variant result_value;
	Callable on_success_callback;

	uint64_t _get_future() const;
};

DECLARE_VARIANT_ENUM(OpenXRFutureResult::ResultStatus);

class OpenXRFutureExtension : public OpenXRExtensionWrapper {
	ORBLIT_CLASS(OpenXRFutureExtension, OpenXRExtensionWrapper);

protected:
	static void register_members();

public:
	static OpenXRFutureExtension *get_singleton();

	OpenXRFutureExtension();
	virtual ~OpenXRFutureExtension() override;

	virtual HashMap<String, bool *> get_requested_extensions(XrVersion in_version_arg) override;

	virtual void on_instance_created(const XrInstance in_instance) override;
	virtual void on_instance_destroyed() override;
	virtual void on_session_destroyed() override;

	virtual void on_process() override;

	bool is_active() const;

	Ref<OpenXRFutureResult> register_future(XrFutureEXT in_future, const Callable &in_on_success = Callable());
	void cancel_future(XrFutureEXT in_future);

private:
	static OpenXRFutureExtension *singleton;

	bool future_ext = false;

	HashMap<XrFutureEXT, Ref<OpenXRFutureResult>> futures;

	// Make these accessible from NativeExtension and/or scripts
	Ref<OpenXRFutureResult> _register_future(uint64_t in_future, const Callable &in_on_success = Callable());
	void _cancel_future(uint64_t in_future);

	// OpenXR API call wrappers

	// Futures
	EXT_PROTO_XRRESULT_FUNC3(xrPollFutureEXT, (XrInstance), instance, (const XrFuturePollInfoEXT *), poll_info, (XrFuturePollResultEXT *), poll_result);
	EXT_PROTO_XRRESULT_FUNC2(xrCancelFutureEXT, (XrInstance), instance, (const XrFutureCancelInfoEXT *), cancel_info);
};
