/**************************************************************************/
/*  javascript_bridge_singleton.h                                         */

#pragma once

#include "core/object/ref_counted.h"

class JavaScriptObject : public RefCounted {
private:
	ORBLIT_CLASS(JavaScriptObject, RefCounted);

protected:
	virtual bool _set(const StringName &in_name_arg, const Variant &in_value) { return false; }
	virtual bool _get(const StringName &in_name_arg, Variant &out_ret) const { return false; }
	virtual void _get_property_list(List<PropertyInfo> *in_list_arg) const {}
};

class JavaScriptBridge : public Object {
private:
	ORBLIT_CLASS(JavaScriptBridge, Object);

	static JavaScriptBridge *singleton;

protected:
	static void register_members();

public:
	Variant eval(const String &in_code_arg, bool in_use_global_exec_context = false);
	Ref<JavaScriptObject> get_interface(const String &in_interface);
	Ref<JavaScriptObject> create_callback(const Callable &in_callable);
	bool is_js_buffer(Ref<JavaScriptObject> in_js_obj);
	PackedByteArray js_buffer_to_packed_byte_array(Ref<JavaScriptObject> in_js_obj);
	Variant _create_object_bind(const Variant **in_args, int in_argcount, Callable::CallError &out_error_arg);
	void download_buffer(Vector<uint8_t> in_arr, const String &in_name_arg, const String &in_mime = "application/octet-stream");
	bool pwa_needs_update() const;
	Error pwa_update();
	void force_fs_sync();

	static JavaScriptBridge *get_singleton();
	JavaScriptBridge();
	~JavaScriptBridge();
};
