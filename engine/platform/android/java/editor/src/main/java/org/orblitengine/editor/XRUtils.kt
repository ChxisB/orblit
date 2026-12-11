package org.orblitengine.editor

import android.content.Context
import android.os.Build
import org.orblitengine.orblit.OrblitLib

internal const val HYBRID_DATA_ARG = "--openxr-hybrid-data"
internal const val EXPLICIT_HYBRID_SWITCH_ARG = "--explicit-hybrid-switch"

// Feature tags an OpenXR vendors extension asks the play window about.
internal const val HYBRID_APP_FEATURE = "orblit_openxr_hybrid_app"
internal const val HYBRID_APP_PANEL_FEATURE = "orblit_openxr_panel_app"
internal const val HYBRID_APP_SPATIAL_FEATURE = "orblit_openxr_spatial_app"

// Each category needs a matching intent filter in the editor's AndroidManifest.xml.
internal const val HYBRID_APP_PANEL_CATEGORY = "org.orblitengine.xr.hybrid.PANEL"
internal const val HYBRID_APP_IMMERSIVE_CATEGORY = "org.orblitengine.xr.hybrid.IMMERSIVE"
internal const val HYBRID_APP_SPATIAL_CATEGORY = "org.orblitengine.xr.hybrid.SPATIAL"

private const val HYBRID_LAUNCH_MODE_PANEL = 1

internal fun isNativeXRDevice(context: Context): Boolean {
	val packageManager = context.packageManager
	return packageManager.hasSystemFeature("oculus.hardware.standalone_vr") ||
		packageManager.hasSystemFeature("android.software.xr.api.openxr") ||
		Build.BRAND.equals("Pico", ignoreCase = true)
}

internal fun isHybridAppEnabled() = OrblitLib.getGlobal("xr/hybrid_app/enabled").toBoolean()

// A project with no launch mode setting starts as a panel.
internal fun isHybridAppPanelLaunch(): Boolean {
	val launchMode = OrblitLib.getGlobal("xr/hybrid_app/launch_mode")?.toIntOrNull()
	return launchMode == null || launchMode == HYBRID_LAUNCH_MODE_PANEL
}
