/**************************************************************************/
/*  rendering_context_driver_d3d12.cpp                                    */

#include "rendering_context_driver_d3d12.h"

#include "core/config/engine.h"
#include "core/config/project_settings.h"
#include "core/containers/local_vector.h"
#include "core/string/ustring.h"

ORBLIT_GCC_WARNING_PUSH_AND_IGNORE("-Wnon-virtual-dtor")
ORBLIT_CLANG_WARNING_PUSH_AND_IGNORE("-Wnon-virtual-dtor")
#include <dxcapi.h>
ORBLIT_GCC_WARNING_POP
ORBLIT_CLANG_WARNING_POP

#include <dxgi1_6.h>

#if !defined(_MSC_VER)
#include <plugins/directx_headers/include/dxguids/dxguids.h>

#include <guiddef.h>
#endif

using Microsoft::WRL::ComPtr;

// Note: symbols are not available in MinGW and old MSVC import libraries.
// GUID values from https://github.com/microsoft/DirectX-Headers/blob/7a9f4d06911d30eecb56a4956dab29dcca2709ed/include/directx/d3d12.idl#L5877-L5881
const GUID CLSID_D3D12DebugOrblit = { 0xf2352aeb, 0xdd84, 0x49fe, { 0xb9, 0x7b, 0xa9, 0xdc, 0xfd, 0xcc, 0x1b, 0x4f } };
const GUID CLSID_D3D12SDKConfigurationOrblit = { 0x7cda6aca, 0xa03e, 0x49c8, { 0x94, 0x58, 0x03, 0x34, 0xd2, 0x0e, 0x07, 0xce } };

#ifdef PIX_ENABLED
#if defined(__GNUC__)
#define _MSC_VER 1800
#endif
#define USE_PIX
#include <WinPixEventRuntime/pix3.h>
#if defined(__GNUC__)
#undef _MSC_VER
#endif
#endif

RenderingContextDriverD3D12::RenderingContextDriverD3D12() {}

RenderingContextDriverD3D12::~RenderingContextDriverD3D12() {
	// Let's release manually everything that may still be holding
	// onto the DLLs before freeing them.
	device_factory.Reset();
	dxgi_factory.Reset();

	if (lib_d3d12) {
		FreeLibrary(lib_d3d12);
	}
	if (lib_dxgi) {
		FreeLibrary(lib_dxgi);
	}
#ifdef DCOMP_ENABLED
	if (lib_dcomp) {
		FreeLibrary(lib_dcomp);
	}
#endif
}

Error RenderingContextDriverD3D12::_init_device_factory() {
	uint32_t agility_sdk_version = GET_PROJECT_SETTING("rendering/rendering_device/d3d12/agility_sdk_version");
	String agility_sdk_path = String(".\\") + Engine::get_singleton()->get_architecture_name();

	lib_d3d12 = LoadLibraryW(L"D3D12.dll");
	RETURN_VALUE_IF_NULL(lib_d3d12, ERR_CANT_CREATE);

	lib_dxgi = LoadLibraryW(L"DXGI.dll");
	RETURN_VALUE_IF_NULL(lib_dxgi, ERR_CANT_CREATE);

#ifdef DCOMP_ENABLED
	lib_dcomp = LoadLibraryW(L"Dcomp.dll");
	RETURN_VALUE_IF_NULL(lib_dcomp, ERR_CANT_CREATE);
#endif

	// Note: symbol is not available in MinGW import library.
	PFN_D3D12_GET_INTERFACE d3d_D3D12GetInterface = (PFN_D3D12_GET_INTERFACE)(void *)GetProcAddress(lib_d3d12, "D3D12GetInterface");
	if (!d3d_D3D12GetInterface) {
		return OK; // Fallback to the system loader.
	}

	ComPtr<ID3D12SDKConfiguration1> sdk_config;
	HRESULT hr = d3d_D3D12GetInterface(CLSID_D3D12SDKConfigurationOrblit, IID_PPV_ARGS(sdk_config.GetAddressOf()));
	if (SUCCEEDED(hr)) {
		hr = sdk_config->CreateDeviceFactory(agility_sdk_version, agility_sdk_path.ascii().get_data(), IID_PPV_ARGS(device_factory.GetAddressOf()));
		if (FAILED(hr)) {
			sdk_config->CreateDeviceFactory(agility_sdk_version, ".\\", IID_PPV_ARGS(device_factory.GetAddressOf()));
		}
		// If both calls failed, device factory is going to be nullptr, and D3D12CreateDevice is going to be used as fallback.
	}
	return OK;
}

Error RenderingContextDriverD3D12::_initialize_debug_layers() {
	ComPtr<ID3D12Debug> debug_controller;
	HRESULT res;

	if (device_factory) {
		res = device_factory->GetConfigurationInterface(CLSID_D3D12DebugOrblit, IID_PPV_ARGS(&debug_controller));
	} else {
		PFN_D3D12_GET_DEBUG_INTERFACE d3d_D3D12GetDebugInterface = (PFN_D3D12_GET_DEBUG_INTERFACE)(void *)GetProcAddress(lib_d3d12, "D3D12GetDebugInterface");
		RETURN_VALUE_IF_NULL(d3d_D3D12GetDebugInterface, ERR_CANT_CREATE);

		res = d3d_D3D12GetDebugInterface(IID_PPV_ARGS(&debug_controller));
	}

	RETURN_VALUE_IF(!SUCCEEDED(res), ERR_QUERY_FAILED);
	debug_controller->EnableDebugLayer();
	return OK;
}

Error RenderingContextDriverD3D12::_create_dxgi_factory() {
	const UINT dxgi_factory_flags = use_validation_layers() ? DXGI_CREATE_FACTORY_DEBUG : 0;

	typedef HRESULT(WINAPI * PFN_DXGI_CREATE_DXGI_FACTORY2)(UINT, REFIID, void **);
	PFN_DXGI_CREATE_DXGI_FACTORY2 dxgi_CreateDXGIFactory2 = (PFN_DXGI_CREATE_DXGI_FACTORY2)(void *)GetProcAddress(lib_dxgi, "CreateDXGIFactory2");
	RETURN_VALUE_IF_NULL(dxgi_CreateDXGIFactory2, ERR_CANT_CREATE);

	HRESULT res = dxgi_CreateDXGIFactory2(dxgi_factory_flags, IID_PPV_ARGS(&dxgi_factory));
	RETURN_VALUE_IF(!SUCCEEDED(res), ERR_CANT_CREATE);

	return OK;
}

Error RenderingContextDriverD3D12::_initialize_devices() {
	// Create the initial DXGI factory.
	Error err = _create_dxgi_factory();
	RETURN_VALUE_IF(err != OK, err);

	HRESULT res;

	// Enumerate all possible adapters.
	LocalVector<IDXGIAdapter1 *> adapters;
	IDXGIAdapter1 *adapter = nullptr;
	do {
		adapter = create_adapter(adapters.size());
		if (adapter != nullptr) {
			adapters.push_back(adapter);
		}
	} while (adapter != nullptr);

	RETURN_VALUE_IF_MSG(adapters.is_empty(), ERR_CANT_CREATE, "Adapters enumeration reported zero accessible devices.");

	// Fill the device descriptions with the adapters.
	driver_devices.resize(adapters.size());
	for (uint32_t i = 0; i < adapters.size(); ++i) {
		DXGI_ADAPTER_DESC1 desc = {};
		adapters[i]->GetDesc1(&desc);

		Device &device = driver_devices[i];
		device.name = desc.Description;
		device.vendor = desc.VendorId;

		if (desc.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) {
			device.type = DEVICE_TYPE_CPU;
		} else {
			const bool has_dedicated_vram = desc.DedicatedVideoMemory > 0;
			device.type = has_dedicated_vram ? DEVICE_TYPE_DISCRETE_GPU : DEVICE_TYPE_INTEGRATED_GPU;
		}
	}

	// Release all created adapters.
	for (uint32_t i = 0; i < adapters.size(); ++i) {
		adapters[i]->Release();
	}

	ComPtr<IDXGIFactory5> factory_5;
	dxgi_factory.As(&factory_5);
	if (factory_5 != nullptr) {
		// The type is important as in general, sizeof(bool) != sizeof(BOOL).
		BOOL feature_supported = FALSE;
		res = factory_5->CheckFeatureSupport(DXGI_FEATURE_PRESENT_ALLOW_TEARING, &feature_supported, sizeof(feature_supported));
		if (SUCCEEDED(res)) {
			tearing_supported = feature_supported;
		} else {
			PRINT_ERROR("CheckFeatureSupport failed with error " + vformat("0x%08ux", (uint64_t)res) + ".");
		}
	}

	return OK;
}

bool RenderingContextDriverD3D12::use_validation_layers() const {
	return Engine::get_singleton()->is_validation_layers_enabled();
}

Error RenderingContextDriverD3D12::initialize() {
	Error err = _init_device_factory();
	RETURN_VALUE_IF(err != OK, ERR_CANT_CREATE);

	if (use_validation_layers()) {
		err = _initialize_debug_layers();
		RETURN_VALUE_IF(err != OK, ERR_CANT_CREATE);
	}

	err = _initialize_devices();
	RETURN_VALUE_IF(err != OK, ERR_CANT_CREATE);

	return OK;
}

const RenderingContextDriver::Device &RenderingContextDriverD3D12::device_get(uint32_t in_device_index) const {
	ASSERT_IN_DEV_BUILD(in_device_index < driver_devices.size());
	return driver_devices[in_device_index];
}

uint32_t RenderingContextDriverD3D12::device_get_count() const {
	return driver_devices.size();
}

bool RenderingContextDriverD3D12::device_supports_present(uint32_t in_device_index, SurfaceID in_surface) const {
	// All devices should support presenting to any surface.
	return true;
}

RenderingDeviceDriver *RenderingContextDriverD3D12::driver_create() {
	return heap_new(RenderingDeviceDriverD3D12(this));
}

void RenderingContextDriverD3D12::driver_free(RenderingDeviceDriver *in_driver) {
	heap_delete(in_driver);
}

RenderingContextDriver::SurfaceID RenderingContextDriverD3D12::surface_create(const void *in_platform_data) {
	const WindowPlatformData *wpd = (const WindowPlatformData *)(in_platform_data);
	Surface *surface = heap_new(Surface);
	surface->hwnd = wpd->window;
	return SurfaceID(surface);
}

void RenderingContextDriverD3D12::surface_set_size(SurfaceID in_surface, uint32_t in_width_arg, uint32_t in_height_arg) {
	Surface *surface = (Surface *)(in_surface);
	surface->width = in_width_arg;
	surface->height = in_height_arg;
	surface->needs_resize = true;
}

void RenderingContextDriverD3D12::surface_set_vsync_mode(SurfaceID in_surface, DisplaySystemEnums::VSyncMode in_vsync_mode) {
	Surface *surface = (Surface *)(in_surface);
	surface->vsync_mode = in_vsync_mode;
	surface->needs_resize = true;
}

DisplaySystemEnums::VSyncMode RenderingContextDriverD3D12::surface_get_vsync_mode(SurfaceID in_surface) const {
	Surface *surface = (Surface *)(in_surface);
	return surface->vsync_mode;
}

void RenderingContextDriverD3D12::surface_set_hdr_output_enabled(SurfaceID in_surface, bool in_enabled) {
	Surface *surface = (Surface *)(in_surface);
	surface->hdr_output = in_enabled;
	surface->needs_resize = true;
}

bool RenderingContextDriverD3D12::surface_get_hdr_output_enabled(SurfaceID in_surface) const {
	Surface *surface = (Surface *)(in_surface);
	return surface->hdr_output;
}

void RenderingContextDriverD3D12::surface_set_hdr_output_reference_luminance(SurfaceID in_surface, float in_reference_luminance) {
	Surface *surface = (Surface *)(in_surface);
	surface->hdr_reference_luminance = in_reference_luminance;
}

float RenderingContextDriverD3D12::surface_get_hdr_output_reference_luminance(SurfaceID in_surface) const {
	Surface *surface = (Surface *)(in_surface);
	return surface->hdr_reference_luminance;
}

void RenderingContextDriverD3D12::surface_set_hdr_output_max_luminance(SurfaceID in_surface, float in_max_luminance) {
	Surface *surface = (Surface *)(in_surface);
	surface->hdr_max_luminance = in_max_luminance;
}

float RenderingContextDriverD3D12::surface_get_hdr_output_max_luminance(SurfaceID in_surface) const {
	Surface *surface = (Surface *)(in_surface);
	return surface->hdr_max_luminance;
}

void RenderingContextDriverD3D12::surface_set_hdr_output_linear_luminance_scale(SurfaceID in_surface, float in_linear_luminance_scale) {
	Surface *surface = (Surface *)(in_surface);
	surface->hdr_linear_luminance_scale = in_linear_luminance_scale;
}

float RenderingContextDriverD3D12::surface_get_hdr_output_linear_luminance_scale(SurfaceID in_surface) const {
	Surface *surface = (Surface *)(in_surface);
	return surface->hdr_linear_luminance_scale;
}

float RenderingContextDriverD3D12::surface_get_hdr_output_max_value(SurfaceID in_surface) const {
	Surface *surface = (Surface *)(in_surface);
	return MAX(surface->hdr_max_luminance / MAX(surface->hdr_reference_luminance, 1.0f), 1.0f);
}

uint32_t RenderingContextDriverD3D12::surface_get_width(SurfaceID in_surface) const {
	Surface *surface = (Surface *)(in_surface);
	return surface->width;
}

uint32_t RenderingContextDriverD3D12::surface_get_height(SurfaceID in_surface) const {
	Surface *surface = (Surface *)(in_surface);
	return surface->height;
}

void RenderingContextDriverD3D12::surface_set_needs_resize(SurfaceID in_surface, bool in_needs_resize) {
	Surface *surface = (Surface *)(in_surface);
	surface->needs_resize = in_needs_resize;
}

bool RenderingContextDriverD3D12::surface_get_needs_resize(SurfaceID in_surface) const {
	Surface *surface = (Surface *)(in_surface);
	return surface->needs_resize;
}

void RenderingContextDriverD3D12::surface_destroy(SurfaceID in_surface) {
	Surface *surface = (Surface *)(in_surface);
	heap_delete(surface);
}

bool RenderingContextDriverD3D12::is_debug_utils_enabled() const {
#ifdef PIX_ENABLED
	return true;
#else
	return false;
#endif
}

IDXGIAdapter1 *RenderingContextDriverD3D12::create_adapter(uint32_t in_adapter_index) const {
	ComPtr<IDXGIFactory6> factory_6;
	dxgi_factory.As(&factory_6);

	// TODO: Use IDXCoreAdapterList, which gives more comprehensive information.
	IDXGIAdapter1 *adapter = nullptr;
	if (factory_6) {
		if (factory_6->EnumAdapterByGpuPreference(in_adapter_index, DXGI_GPU_PREFERENCE_HIGH_PERFORMANCE, IID_PPV_ARGS(&adapter)) == DXGI_ERROR_NOT_FOUND) {
			return nullptr;
		}
	} else {
		if (dxgi_factory->EnumAdapters1(in_adapter_index, &adapter) == DXGI_ERROR_NOT_FOUND) {
			return nullptr;
		}
	}

	return adapter;
}

ID3D12DeviceFactory *RenderingContextDriverD3D12::device_factory_get() const {
	return device_factory.Get();
}

IDXGIFactory2 *RenderingContextDriverD3D12::dxgi_factory_get() {
	// Check if the factory is still current. It can become invalid if displays change
	if (dxgi_factory && !dxgi_factory->IsCurrent()) {
		dxgi_factory.Reset();
		_create_dxgi_factory();
	}
	return dxgi_factory.Get();
}

bool RenderingContextDriverD3D12::get_tearing_supported() const {
	return tearing_supported;
}
