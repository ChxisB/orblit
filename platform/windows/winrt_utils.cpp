/**************************************************************************/
/*  winrt_utils.cpp                                                       */

#include "winrt_utils.h"

#include "core/crypto/crypto_core.h"
#include "core/io/dir_access.h"
#include "core/os/mutex.h"
#include "core/os/os.h"
#include "core/os/time.h"
#include "scene/resources/texture.h"

enum DISPATCHERQUEUE_THREAD_APARTMENTTYPE {
	DQTAT_COM_NONE = 0,
	DQTAT_COM_ASTA = 1,
	DQTAT_COM_STA = 2
};

enum DISPATCHERQUEUE_THREAD_TYPE {
	DQTYPE_THREAD_DEDICATED = 1,
	DQTYPE_THREAD_CURRENT = 2,
};

struct DispatcherQueueOptions {
	DWORD dwSize;
	DISPATCHERQUEUE_THREAD_TYPE threadType;
	DISPATCHERQUEUE_THREAD_APARTMENTTYPE apartmentType;
};

typedef HRESULT(WINAPI *CreateDispatcherQueueControllerPtr)(DispatcherQueueOptions options, void *dispatcherQueueController);
CreateDispatcherQueueControllerPtr GD_CreateDispatcherQueueController;

typedef HRESULT(WINAPI *RoGetActivationFactoryPtr)(void *classId, REFIID iid, void **factory);
RoGetActivationFactoryPtr GD_RoGetActivationFactory;

typedef HRESULT(WINAPI *CoIncrementMTAUsagePtr)(void **pCookie);
CoIncrementMTAUsagePtr GD_CoIncrementMTAUsage;

typedef HRESULT(WINAPI *CoDecrementMTAUsagePtr)(void *pCookie);
CoDecrementMTAUsagePtr GD_CoDecrementMTAUsage;

static const WCHAR *RODisplayInformationName = L"Windows.Graphics.Display.DisplayInformation";
static const WCHAR *ROGlobalizationPreferencesStaticsName = L"Windows.System.UserProfile.GlobalizationPreferences";
static const WCHAR *ROCoreInputViewName = L"Windows.UI.ViewManagement.Core.CoreInputView";
static const WCHAR *ROApiInformationName = L"Windows.Foundation.Metadata.ApiInformation";
static const WCHAR *ROToastNotificationManagerName = L"Windows.UI.Notifications.ToastNotificationManager";
static const WCHAR *ROToastNotificationName = L"Windows.UI.Notifications.ToastNotification";

class WinRTWindowData {
	friend class WinRTUtils;

	bool has_disp_info = false;
	ComPtr<RODisplayInformation5> disp_info;
	ComPtr<ROTypedEventHandler> handler;
	ROEventToken token;
};

class WinRTNotificationData : public RefCounted {
	friend class WinRTUtils;
	friend class OrblitToastActivatedEventHandler;
	friend class OrblitToastDismissedEventHandler;
	friend class OrblitToastFailedEventHandler;

	ComPtr<ROToastNotification> nt;

	String temp_file;

	DisplaySystemEnums::NotificationID nid = DisplaySystemEnums::INVALID_NOTIFICATION_ID;
	Callable cb;
	ROEventToken act_token;
	ROEventToken fail_token;
	ROEventToken dis_token;

public:
	~WinRTNotificationData() {
		if (nt) {
			nt->remove_Activated(act_token);
			nt->remove_Dismissed(dis_token);
			nt->remove_Failed(fail_token);
			nt.Reset();
		}
		if (!temp_file.is_empty()) {
			DirAccess::remove_absolute(temp_file);
		}
	}
};

DisplaySystemEnums::NotificationID notification_id = 0;
HashMap<DisplaySystemEnums::NotificationID, Ref<WinRTNotificationData>> notifications;
ComPtr<ROToastNotifier> notifier;
Mutex noti_mutex;

ORBLIT_GCC_WARNING_PUSH
ORBLIT_GCC_WARNING_IGNORE("-Wnon-virtual-dtor")
ORBLIT_GCC_WARNING_IGNORE("-Wctor-dtor-privacy")
ORBLIT_GCC_WARNING_IGNORE("-Wshadow")
ORBLIT_GCC_WARNING_IGNORE("-Wstrict-aliasing")
ORBLIT_CLANG_WARNING_PUSH
ORBLIT_CLANG_WARNING_IGNORE("-Wnon-virtual-dtor")

/**************************************************************************/
/* DisplayInformation5 events                                             */
/**************************************************************************/

class OrblitAdvancedColorInfoChangedEventHandler : public ROTypedEventHandler {
	TYPED_EVENT_HANDLER_CLASS(OrblitAdvancedColorInfoChangedEventHandler, ROTypedEventHandler)

private:
	int64_t id = 0;
	Callable cb;

public:
	HRESULT STDMETHODCALLTYPE Invoke(void *in_sender, IInspectable *in_args) {
		cb.call_deferred(id);
		return S_OK;
	}

	OrblitAdvancedColorInfoChangedEventHandler(int64_t in_id_arg, const Callable &in_cb) {
		id = in_id_arg;
		cb = in_cb;
	}
};

/**************************************************************************/
/* ToastNotification events                                               */
/**************************************************************************/

class OrblitToastActivatedEventHandler : public ROTypedEventHandler_ToastNotification_IInspectable {
	TYPED_EVENT_HANDLER_CLASS(OrblitToastActivatedEventHandler, ROTypedEventHandler_ToastNotification_IInspectable)

private:
	DisplaySystemEnums::NotificationID nid = 0;

public:
	HRESULT STDMETHODCALLTYPE Invoke(ROToastNotification *, IInspectable *) {
		MutexLock lock(noti_mutex);
		if (!notifications.has(nid)) {
			return S_OK;
		}
		Ref<WinRTNotificationData> cur_nd = notifications[nid];
		if (cur_nd->cb.is_valid()) {
			cur_nd->cb.call_deferred(nid, DisplaySystemEnums::NOTIFICATION_ACTIVATED);
		}
		notifications.erase(nid);
		return S_OK;
	}

	OrblitToastActivatedEventHandler(DisplaySystemEnums::NotificationID in_nid) {
		nid = in_nid;
	}
};

class OrblitToastDismissedEventHandler : public ROTypedEventHandler_ToastNotification_ToastDismissedEventArgs {
	TYPED_EVENT_HANDLER_CLASS(OrblitToastDismissedEventHandler, ROTypedEventHandler_ToastNotification_ToastDismissedEventArgs)

private:
	DisplaySystemEnums::NotificationID nid = 0;

public:
	HRESULT STDMETHODCALLTYPE Invoke(ROToastNotification *, ROToastDismissedEventArgs *) {
		MutexLock lock(noti_mutex);
		if (!notifications.has(nid)) {
			return S_OK;
		}
		Ref<WinRTNotificationData> cur_nd = notifications[nid];
		if (cur_nd->cb.is_valid()) {
			cur_nd->cb.call_deferred(nid, DisplaySystemEnums::NOTIFICATION_DISMISSED);
		}
		notifications.erase(nid);
		return S_OK;
	}

	OrblitToastDismissedEventHandler(DisplaySystemEnums::NotificationID in_nid) {
		nid = in_nid;
	}
};

class OrblitToastFailedEventHandler : public ROTypedEventHandler_ToastNotification_ToastFailedEventArgs {
	TYPED_EVENT_HANDLER_CLASS(OrblitToastFailedEventHandler, ROTypedEventHandler_ToastNotification_ToastFailedEventArgs)

private:
	DisplaySystemEnums::NotificationID nid = 0;

public:
	HRESULT STDMETHODCALLTYPE Invoke(ROToastNotification *, ROToastFailedEventArgs *) {
		MutexLock lock(noti_mutex);
		if (!notifications.has(nid)) {
			return S_OK;
		}
		Ref<WinRTNotificationData> cur_nd = notifications[nid];
		if (cur_nd->cb.is_valid()) {
			cur_nd->cb.call_deferred(nid, DisplaySystemEnums::NOTIFICATION_FAILED);
		}
		notifications.erase(nid);
		return S_OK;
	}

	OrblitToastFailedEventHandler(DisplaySystemEnums::NotificationID in_nid) {
		nid = in_nid;
	}
};

ORBLIT_GCC_WARNING_POP
ORBLIT_CLANG_WARNING_POP

/**************************************************************************/
/* WinRTUtils                                                             */
/**************************************************************************/

ComPtr<RODispatcherQueueController> queue_ctrl;
void *mta_cookie = nullptr;
bool api_initialized = false;

bool WinRTUtils::is_api_contract_present(const String &in_contract, uint16_t in_version_arg) {
	ComPtr<ROApiInformationStatics> api_info;
	HRESULT res = activation_factory(ROApiInformationName, IID_PPV_ARGS(&api_info));
	if (FAILED(res)) {
		return false;
	}
	Ref<HStringWrapper> name;
	name.instantiate();
	name->set_string(in_contract);

	bool ret = false;
	RETURN_VALUE_IF(FAILED(api_info->IsApiContractPresentByMajor(name->get_ptr(), in_version_arg, &ret)), false);
	return ret;
}

bool WinRTUtils::is_type_present(const String &in_type_arg) {
	ComPtr<ROApiInformationStatics> api_info;
	HRESULT res = activation_factory(ROApiInformationName, IID_PPV_ARGS(&api_info));
	if (FAILED(res)) {
		return false;
	}
	Ref<HStringWrapper> name;
	name.instantiate();
	name->set_string(in_type_arg);

	bool ret = false;
	RETURN_VALUE_IF(FAILED(api_info->IsTypePresent(name->get_ptr(), &ret)), false);
	return ret;
}

HRESULT WinRTUtils::activation_factory(const String &in_class_name, REFIID in_iid, void **in_factory) {
	Ref<HStringWrapper> name;
	name.instantiate();
	name->set_string(in_class_name);

	HRESULT res = GD_RoGetActivationFactory(name->get_ptr(), in_iid, in_factory);
	if (res == (HRESULT)0x800401F0 && !mta_cookie) {
		RETURN_VALUE_IF(FAILED(GD_CoIncrementMTAUsage(&mta_cookie)), E_ABORT);
		res = GD_RoGetActivationFactory(name->get_ptr(), in_iid, in_factory);
	}
	if (res == (HRESULT)0x80004001 || res == (HRESULT)0x80004002) {
		print_verbose(vformat("RoGetActivationFactory(%s) not supported.", in_class_name));
		return res;
	}
	RETURN_VALUE_IF_MSG(FAILED(res), res, vformat("RoGetActivationFactory(%s) failed with error 0x%08ux.", in_class_name, (uint64_t)res));

	return res;
}

bool WinRTUtils::is_initialized() {
	return api_initialized;
}

void WinRTUtils::init() {
	HMODULE combase = LoadLibraryW(L"combase.dll");
	if (!combase) {
		return;
	}
	GD_RoGetActivationFactory = (RoGetActivationFactoryPtr)(void *)GetProcAddress(combase, "RoGetActivationFactory");
	if (!GD_RoGetActivationFactory) {
		return;
	}
	GD_CoIncrementMTAUsage = (CoIncrementMTAUsagePtr)(void *)GetProcAddress(combase, "CoIncrementMTAUsage");
	if (!GD_CoIncrementMTAUsage) {
		return;
	}
	GD_CoDecrementMTAUsage = (CoDecrementMTAUsagePtr)(void *)GetProcAddress(combase, "CoDecrementMTAUsage");
	if (!GD_CoDecrementMTAUsage) {
		return;
	}
	api_initialized = true;
}

bool WinRTUtils::create_queue(const String &in_appid) {
	RETURN_VALUE_IF(!api_initialized, false);

	HMODULE coremessaging = LoadLibraryW(L"coremessaging.dll");
	if (!coremessaging) {
		return false;
	}
	GD_CreateDispatcherQueueController = (CreateDispatcherQueueControllerPtr)(void *)GetProcAddress(coremessaging, "CreateDispatcherQueueController");
	if (!GD_CreateDispatcherQueueController) {
		return false;
	}

	DispatcherQueueOptions options{ sizeof(options), DQTYPE_THREAD_CURRENT, DQTAT_COM_NONE };
	HRESULT res = GD_CreateDispatcherQueueController(options, queue_ctrl.GetAddressOf());
	RETURN_VALUE_IF_MSG(FAILED(res), false, "CreateDispatcherQueueController failed with error " + vformat("0x%08ux", (uint64_t)res) + ".");

	Ref<HStringWrapper> appid;
	appid.instantiate();
	appid->set_string(in_appid);

	ComPtr<ROToastNotificationManagerStatics> toastman_fact;
	if (SUCCEEDED(activation_factory(ROToastNotificationManagerName, IID_PPV_ARGS(&toastman_fact)))) {
		res = toastman_fact->CreateToastNotifierWithId(appid->get_ptr(), (void **)notifier.GetAddressOf());
		print_verbose(vformat("Windows.UI.Notifications.ToastNotificationManager initialized for AppID '%s'.", in_appid));
	}

	return true;
}

void WinRTUtils::destroy_queue() {
	RETURN_IF(!api_initialized);

	// Remove pending notifications.
	if (notifier) {
		notifier.Reset();
	}
	notifications.clear();

	// Shutdown queue.
	ComPtr<ROAsyncAction> action;
	RETURN_IF(FAILED(queue_ctrl->ShutdownQueueAsync((void **)action.GetAddressOf())));

	ComPtr<ROAsyncInfo> info;
	RETURN_IF(FAILED(action.As(&info)));

	ROAsyncStatus status = ROAsyncStatus::Started;
	while (status == ROAsyncStatus::Started) {
		info->get_Status((int32_t *)&status);
		MSG msg = {};
		while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
			TranslateMessage(&msg);
			DispatchMessageW(&msg);
		}
	}
	RETURN_IF_MSG(status == ROAsyncStatus::Error, "DispatcherQueueController shutdown failed.");
}

void WinRTUtils::cleanup() {
	if (mta_cookie) {
		GD_CoDecrementMTAUsage(mta_cookie);
		mta_cookie = nullptr;
	}
}

Vector<String> WinRTUtils::get_preferred_locales() {
	Vector<String> out;
	RETURN_VALUE_IF(!api_initialized, out);

	ComPtr<ROGlobalizationPreferencesStatics> glob_prefs;
	if (FAILED(activation_factory(ROGlobalizationPreferencesStaticsName, IID_PPV_ARGS(&glob_prefs)))) {
		return out;
	}

	ComPtr<ROVectorView_HSTRING> languages;
	HRESULT res = glob_prefs->get_Languages((void **)languages.GetAddressOf());
	RETURN_VALUE_IF_MSG(FAILED(res), out, "GlobalizationPreferencesStatics::get_Languages failed with error " + vformat("0x%08ux", (uint64_t)res) + ".");

	uint32_t size = 0;
	res = languages->get_Size(&size);
	RETURN_VALUE_IF_MSG(FAILED(res), out, "VectorView<HSTRING>::get_Size failed with error " + vformat("0x%08ux", (uint64_t)res) + ".");

	for (uint32_t i = 0; i < size; i++) {
		Ref<HStringWrapper> lang;
		lang.instantiate();
		CONTINUE_IF(FAILED(languages->GetAt(i, lang->get_ptrw())));

		String lang_str = lang->get_string();
		if (!lang_str.is_empty()) {
			out.push_back(lang_str.replace_char('-', '_'));
		}
	}

	return out;
}

bool WinRTUtils::try_show_onecore_emoji_picker() {
	RETURN_VALUE_IF(!api_initialized, false);

	if (!WinRTUtils::is_api_contract_present(L"Windows.Foundation.UniversalApiContract", 7)) {
		return false;
	}

	ComPtr<ROCoreInputViewStatics> core_view;
	if (FAILED(activation_factory(ROCoreInputViewName, IID_PPV_ARGS(&core_view)))) {
		return false;
	}

	ComPtr<IInspectable> core_input_view_ii;
	ComPtr<ROCoreInputView3> core_input_view;
	RETURN_VALUE_IF(FAILED(core_view->GetForCurrentView((void **)core_input_view_ii.GetAddressOf())), false);
	RETURN_VALUE_IF(FAILED(core_input_view_ii.As(&core_input_view)), false);

	bool status = false;
	RETURN_VALUE_IF(FAILED(core_input_view->TryShowWithKind((int32_t)ROCoreInputViewKind::Emoji, &status)), false);
	return status;
}

bool WinRTUtils::window_has_display_info(const WinRTWindowData *in_data_arg) {
	RETURN_VALUE_IF(!api_initialized, false);

	if (in_data_arg) {
		return in_data_arg->has_disp_info;
	} else {
		return false;
	}
}

void WinRTUtils::window_get_advanced_color_info(const WinRTWindowData *in_data_arg, bool &out_hdr_supported, float &out_min_luminance, float &out_max_luminance, float &out_max_average_luminance, float &out_sdr_white_level) {
	RETURN_IF(!api_initialized);

	if (in_data_arg && in_data_arg->has_disp_info) {
		ComPtr<ROAdvancedColorInfo> adv_info;

		RETURN_IF(FAILED(in_data_arg->disp_info->GetAdvancedColorInfo((void **)adv_info.GetAddressOf())));

		ROAdvancedColorKind color_type = ROAdvancedColorKind::StandardDynamicRange;
		RETURN_IF(FAILED(adv_info->get_CurrentAdvancedColorKind((int32_t *)&color_type)));
		out_hdr_supported = (color_type == ROAdvancedColorKind::HighDynamicRange);

		RETURN_IF(FAILED(adv_info->get_MinLuminanceInNits(&out_min_luminance)));
		RETURN_IF(FAILED(adv_info->get_MaxLuminanceInNits(&out_max_luminance)));
		RETURN_IF(FAILED(adv_info->get_MaxAverageFullFrameLuminanceInNits(&out_max_average_luminance)));
		RETURN_IF(FAILED(adv_info->get_SdrWhiteLevelInNits(&out_sdr_white_level)));
	}
}

WinRTWindowData *WinRTUtils::create_wd(HWND in_window_arg, const Callable &in_color_cb, int64_t in_window_id) {
	WinRTWindowData *wd = heap_new(WinRTWindowData);

	RETURN_VALUE_IF(!api_initialized, wd);
	if (WinRTUtils::is_api_contract_present(L"Windows.Foundation.UniversalApiContract", 6)) {
		ComPtr<RODisplayInformationStaticsInterop> interop;
		if (FAILED(activation_factory(RODisplayInformationName, IID_PPV_ARGS(&interop)))) {
			return wd;
		}

		RETURN_VALUE_IF(FAILED(interop->GetForWindow(in_window_arg, IID_PPV_ARGS(&wd->disp_info))), wd);

		OrblitAdvancedColorInfoChangedEventHandler *handler = new OrblitAdvancedColorInfoChangedEventHandler(in_window_id, in_color_cb);
		RETURN_VALUE_IF(FAILED(handler->QueryInterface(IID_PPV_ARGS(&wd->handler))), wd);
		RETURN_VALUE_IF(FAILED(wd->disp_info->add_AdvancedColorInfoChanged(wd->handler.Get(), &wd->token)), wd);

		wd->has_disp_info = true;
	}
	return wd;
}

void WinRTUtils::destroy_wd(WinRTWindowData *in_data_arg) {
	RETURN_IF(!api_initialized);
	if (in_data_arg) {
		if (in_data_arg->token) {
			in_data_arg->disp_info->remove_AdvancedColorInfoChanged(in_data_arg->token);
		}
		heap_delete(in_data_arg);
	}
}

DisplaySystemEnums::NotificationID WinRTUtils::send_toast_notification(const String &in_title, const String &in_text, const Ref<Texture2D> &in_image_arg, const Callable &in_callback) {
	if (!notifier) {
		return DisplaySystemEnums::INVALID_NOTIFICATION_ID;
	}

	Ref<HStringWrapper> text;
	text.instantiate();
	text->set_string(in_text);

	Ref<HStringWrapper> title;
	title.instantiate();
	title->set_string(in_title);

	Ref<WinRTNotificationData> nd;
	nd.instantiate();
	DisplaySystemEnums::NotificationID nid = notification_id++;

	ComPtr<ROToastNotificationManagerStatics> toastman_fact;
	RETURN_VALUE_IF(FAILED(activation_factory(ROToastNotificationManagerName, IID_PPV_ARGS(&toastman_fact))), DisplaySystemEnums::INVALID_NOTIFICATION_ID);

	ComPtr<IInspectable> xml_ii;
	RETURN_VALUE_IF(FAILED(toastman_fact->GetTemplateContent((int32_t)ROToastTemplateType::ToastImageAndText02, (void **)xml_ii.GetAddressOf())), DisplaySystemEnums::INVALID_NOTIFICATION_ID);
	ComPtr<ROXmlDocument> xml;
	RETURN_VALUE_IF(FAILED(xml_ii.As(&xml)), DisplaySystemEnums::INVALID_NOTIFICATION_ID);
	ComPtr<ROXmlNodeSelector> xml_sel;
	RETURN_VALUE_IF(FAILED(xml_ii.As(&xml_sel)), DisplaySystemEnums::INVALID_NOTIFICATION_ID);

	if (in_image_arg.is_valid()) {
		Ref<Image> img = in_image_arg->get_image();
		if (img->is_compressed()) {
			img->decompress();
		}
		img->convert(Image::FORMAT_RGBA8);

		const String TEMP_DIR = OS::get_singleton()->get_temp_path();
		uint32_t suffix_i = 0;
		String img_path;
		int pid = OS::get_singleton()->get_process_id();
		while (true) {
			String datetime = Time::get_singleton()->get_datetime_string_from_system().remove_chars("-T:");
			datetime += itos(Time::get_singleton()->get_ticks_usec());
			String suffix = datetime + (suffix_i > 0 ? itos(suffix_i) : "");
			img_path = TEMP_DIR.path_join(vformat("_noti_%x_%s.png", pid, suffix));
			if (!DirAccess::exists(img_path)) {
				break;
			}
			suffix_i += 1;
		}
		img->save_png(img_path);

		nd->temp_file = img_path;
		Ref<HStringWrapper> himage;
		himage.instantiate();
		himage->set_string(img_path);

		Ref<HStringWrapper> hxpath;
		hxpath.instantiate();
		hxpath->set_string(L"//image[@id=\"1\"]");

		Ref<HStringWrapper> hxattr;
		hxattr.instantiate();
		hxattr->set_string(L"src");

		ComPtr<ROXmlNode> xml_node;
		RETURN_VALUE_IF(FAILED(xml_sel->SelectSingleNode(hxpath->get_ptr(), (void **)xml_node.GetAddressOf())), DisplaySystemEnums::INVALID_NOTIFICATION_ID);
		ComPtr<ROXmlElement> xml_element;
		RETURN_VALUE_IF(FAILED(xml_node.As(&xml_element)), DisplaySystemEnums::INVALID_NOTIFICATION_ID);
		RETURN_VALUE_IF(FAILED(xml_element->SetAttribute(hxattr->get_ptr(), himage->get_ptr())), DisplaySystemEnums::INVALID_NOTIFICATION_ID);
	}
	{
		Ref<HStringWrapper> hxpath;
		hxpath.instantiate();
		hxpath->set_string(L"//text[@id=\"1\"]");

		ComPtr<ROXmlNode> xml_node;
		RETURN_VALUE_IF(FAILED(xml_sel->SelectSingleNode(hxpath->get_ptr(), (void **)xml_node.GetAddressOf())), DisplaySystemEnums::INVALID_NOTIFICATION_ID);
		ComPtr<ROXmlNodeSerializer> xml_node_sr;
		RETURN_VALUE_IF(FAILED(xml_node.As(&xml_node_sr)), DisplaySystemEnums::INVALID_NOTIFICATION_ID);
		RETURN_VALUE_IF(FAILED(xml_node_sr->put_InnerText(title->get_ptr())), DisplaySystemEnums::INVALID_NOTIFICATION_ID);
	}
	{
		Ref<HStringWrapper> hxpath;
		hxpath.instantiate();
		hxpath->set_string(L"//text[@id=\"2\"]");

		ComPtr<ROXmlNode> xml_node;
		RETURN_VALUE_IF(FAILED(xml_sel->SelectSingleNode(hxpath->get_ptr(), (void **)xml_node.GetAddressOf())), DisplaySystemEnums::INVALID_NOTIFICATION_ID);
		ComPtr<ROXmlNodeSerializer> xml_node_sr;
		RETURN_VALUE_IF(FAILED(xml_node.As(&xml_node_sr)), DisplaySystemEnums::INVALID_NOTIFICATION_ID);
		RETURN_VALUE_IF(FAILED(xml_node_sr->put_InnerText(text->get_ptr())), DisplaySystemEnums::INVALID_NOTIFICATION_ID);
	}

	ComPtr<ROToastNotificationFactory> toast_fact;
	RETURN_VALUE_IF(FAILED(WinRTUtils::activation_factory(ROToastNotificationName, IID_PPV_ARGS(&toast_fact))), DisplaySystemEnums::INVALID_NOTIFICATION_ID);
	RETURN_VALUE_IF(FAILED(toast_fact->CreateToastNotification(xml.Get(), (void **)nd->nt.GetAddressOf())), DisplaySystemEnums::INVALID_NOTIFICATION_ID);

	nd->nid = nid;
	nd->cb = in_callback;

	ComPtr<ROTypedEventHandler_ToastNotification_IInspectable> handler_a;
	OrblitToastActivatedEventHandler *handler_act = new OrblitToastActivatedEventHandler(nid);
	RETURN_VALUE_IF(FAILED(handler_act->QueryInterface(IID_PPV_ARGS(&handler_a))), DisplaySystemEnums::INVALID_NOTIFICATION_ID);
	RETURN_VALUE_IF(FAILED(nd->nt->add_Activated(handler_a.Get(), &nd->act_token)), DisplaySystemEnums::INVALID_NOTIFICATION_ID);

	ComPtr<ROTypedEventHandler_ToastNotification_ToastDismissedEventArgs> handler_d;
	OrblitToastDismissedEventHandler *handler_dis = new OrblitToastDismissedEventHandler(nid);
	RETURN_VALUE_IF(FAILED(handler_dis->QueryInterface(IID_PPV_ARGS(&handler_d))), DisplaySystemEnums::INVALID_NOTIFICATION_ID);
	RETURN_VALUE_IF(FAILED(nd->nt->add_Dismissed(handler_d.Get(), &nd->dis_token)), DisplaySystemEnums::INVALID_NOTIFICATION_ID);

	ComPtr<ROTypedEventHandler_ToastNotification_ToastFailedEventArgs> handler_f;
	OrblitToastFailedEventHandler *handler_fail = new OrblitToastFailedEventHandler(nid);
	RETURN_VALUE_IF(FAILED(handler_fail->QueryInterface(IID_PPV_ARGS(&handler_f))), DisplaySystemEnums::INVALID_NOTIFICATION_ID);
	RETURN_VALUE_IF(FAILED(nd->nt->add_Failed(handler_f.Get(), &nd->fail_token)), DisplaySystemEnums::INVALID_NOTIFICATION_ID);

	{
		MutexLock lock(noti_mutex);
		notifications[nid] = nd;
	}

	RETURN_VALUE_IF(FAILED(notifier->Show(nd->nt.Get())), DisplaySystemEnums::INVALID_NOTIFICATION_ID);
	return nid;
}

void WinRTUtils::hide_toast_notification(DisplaySystemEnums::NotificationID in_id_arg) {
	if (!notifier) {
		return;
	}

	MutexLock lock(noti_mutex);
	if (!notifications.has(in_id_arg)) {
		return;
	}
	Ref<WinRTNotificationData> nd = notifications[in_id_arg];
	notifications.erase(in_id_arg);

	notifier->Hide(nd->nt.Get());
}
