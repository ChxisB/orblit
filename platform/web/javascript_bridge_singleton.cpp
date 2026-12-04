/**************************************************************************/
/*  javascript_bridge_singleton.cpp                                       */

#include "api/javascript_bridge_singleton.h"

#include "os_web.h"

#include <emscripten.h>

#ifdef PROXY_TO_PTHREAD_ENABLED
#include "core/object/callable_mp.h"
#endif

extern "C" {
extern void orblit_js_os_download_buffer(const uint8_t *in_buf_arg, int in_buf_size_arg, const char *in_name_arg, const char *in_mime);
}

#ifdef JAVASCRIPT_EVAL_ENABLED

extern "C" {
typedef union {
	int64_t i;
	double r;
	void *p;
} orblit_js_wrapper_ex;

typedef int (*OrblitJSWrapperVariant2JSCallback)(const void **in_args, int in_pos_arg, orblit_js_wrapper_ex *out_val_arg, void **in_lock);
typedef void (*OrblitJSWrapperFreeLockCallback)(void **in_lock, int in_type_arg);
extern int orblit_js_wrapper_interface_get(const char *in_name_arg);
extern int orblit_js_wrapper_object_call(int in_id_arg, const char *in_method, void **in_args, int in_argc, OrblitJSWrapperVariant2JSCallback in_variant2js_callback, orblit_js_wrapper_ex *in_cb_rval, void **in_lock, OrblitJSWrapperFreeLockCallback in_lock_callback);
extern int orblit_js_wrapper_object_get(int in_id_arg, orblit_js_wrapper_ex *in_val, const char *in_prop);
extern int orblit_js_wrapper_object_getvar(int in_id_arg, int in_type_arg, orblit_js_wrapper_ex *in_val);
extern int orblit_js_wrapper_object_setvar(int in_id_arg, int in_key_type, orblit_js_wrapper_ex *in_key_ex, int in_val_type, orblit_js_wrapper_ex *in_val_ex);
extern void orblit_js_wrapper_object_set(int in_id_arg, const char *in_name_arg, int in_type_arg, orblit_js_wrapper_ex *in_val);
extern void orblit_js_wrapper_object_unref(int in_id_arg);
extern int orblit_js_wrapper_create_cb(void *in_ref, void (*in_callback)(void *in_ref, int in_arg_id, int in_argc));
extern void orblit_js_wrapper_object_set_cb_ret(int in_type_arg, orblit_js_wrapper_ex *in_val);
extern int orblit_js_wrapper_create_object(const char *in_method, void **in_args, int in_argc, OrblitJSWrapperVariant2JSCallback in_variant2js_callback, orblit_js_wrapper_ex *in_cb_rval, void **in_lock, OrblitJSWrapperFreeLockCallback in_lock_callback);
extern int orblit_js_wrapper_object_is_buffer(int in_id_arg);
extern int orblit_js_wrapper_object_transfer_buffer(int in_id_arg, void *in_byte_arr, void *in_byte_arr_write, void *(*in_callback)(void *in_ptr_arg, void *in_ptr2, int in_len_arg));
};

class JavaScriptObjectImpl : public JavaScriptObject {
	ORBLIT_SOFTCLASS(JavaScriptObjectImpl, JavaScriptObject);

private:
	friend class JavaScriptBridge;

	int _js_id = 0;
	Callable _callable;

	WASM_EXPORT static int _variant2js(const void **in_args, int in_pos_arg, orblit_js_wrapper_ex *out_val_arg, void **in_lock);
	WASM_EXPORT static void _free_lock(void **in_lock, int in_type_arg);
	WASM_EXPORT static Variant _js2variant(int in_type_arg, orblit_js_wrapper_ex *in_val);
	WASM_EXPORT static void *_alloc_variants(int in_size_arg);
	WASM_EXPORT static void callback(void *in_ref, int in_arg_id, int in_argc);
	static void _callback(const JavaScriptObjectImpl *obj, Variant arg);

protected:
	bool _set(const StringName &in_name_arg, const Variant &in_value) override;
	bool _get(const StringName &in_name_arg, Variant &out_ret) const override;
	void _get_property_list(List<PropertyInfo> *in_list_arg) const override;

public:
	Variant getvar(const Variant &in_key, bool *out_valid = nullptr) const override;
	void setvar(const Variant &in_key, const Variant &in_value, bool *out_valid = nullptr) override;
	Variant callp(const StringName &in_method, const Variant **in_args, int in_argc, Callable::CallError &out_error_arg) override;
	JavaScriptObjectImpl() {}
	JavaScriptObjectImpl(int in_id_arg) { _js_id = in_id_arg; }
	~JavaScriptObjectImpl() {
		if (_js_id) {
			orblit_js_wrapper_object_unref(_js_id);
		}
	}
};

bool JavaScriptObjectImpl::_set(const StringName &in_name_arg, const Variant &in_value) {
	RETURN_VALUE_IF_MSG(!_js_id, false, "Invalid JS instance");
	const String name = in_name_arg;
	orblit_js_wrapper_ex exchange;
	void *lock = nullptr;
	const Variant *v = &in_value;
	int type = _variant2js((const void **)&v, 0, &exchange, &lock);
	orblit_js_wrapper_object_set(_js_id, name.utf8().get_data(), type, &exchange);
	if (lock) {
		_free_lock(&lock, type);
	}
	return true;
}

bool JavaScriptObjectImpl::_get(const StringName &in_name_arg, Variant &out_ret) const {
	RETURN_VALUE_IF_MSG(!_js_id, false, "Invalid JS instance");
	const String name = in_name_arg;
	orblit_js_wrapper_ex exchange;
	int type = orblit_js_wrapper_object_get(_js_id, &exchange, name.utf8().get_data());
	out_ret = _js2variant(type, &exchange);
	return true;
}

Variant JavaScriptObjectImpl::getvar(const Variant &in_key, bool *out_valid) const {
	if (out_valid) {
		*out_valid = false;
	}
	orblit_js_wrapper_ex exchange;
	void *lock = nullptr;
	const Variant *v = &in_key;
	int prop_type = _variant2js((const void **)&v, 0, &exchange, &lock);
	int type = orblit_js_wrapper_object_getvar(_js_id, prop_type, &exchange);
	if (lock) {
		_free_lock(&lock, prop_type);
	}
	if (type < 0) {
		return Variant();
	}
	if (out_valid) {
		*out_valid = true;
	}
	return _js2variant(type, &exchange);
}

void JavaScriptObjectImpl::setvar(const Variant &in_key, const Variant &in_value, bool *out_valid) {
	if (out_valid) {
		*out_valid = false;
	}
	orblit_js_wrapper_ex kex, vex;
	void *klock = nullptr;
	void *vlock = nullptr;
	const Variant *kv = &in_key;
	const Variant *vv = &in_value;
	int ktype = _variant2js((const void **)&kv, 0, &kex, &klock);
	int vtype = _variant2js((const void **)&vv, 0, &vex, &vlock);
	int ret = orblit_js_wrapper_object_setvar(_js_id, ktype, &kex, vtype, &vex);
	if (klock) {
		_free_lock(&klock, ktype);
	}
	if (vlock) {
		_free_lock(&vlock, vtype);
	}
	if (ret == 0 && out_valid) {
		*out_valid = true;
	}
}

void JavaScriptObjectImpl::_get_property_list(List<PropertyInfo> *in_list_arg) const {
}

void JavaScriptObjectImpl::_free_lock(void **in_lock, int in_type_arg) {
	RETURN_IF_NULL_MSG(*in_lock, "No lock to free!");
	const Variant::Type type = (Variant::Type)in_type_arg;
	switch (type) {
		case Variant::STRING: {
			CharString *cs = (CharString *)(*in_lock);
			heap_delete(cs);
			*in_lock = nullptr;
		} break;
		default:
			RETURN_AFTER_ERROR_MSG("Unknown lock type to free. Likely a bug.");
	}
}

Variant JavaScriptObjectImpl::_js2variant(int in_type_arg, orblit_js_wrapper_ex *in_val) {
	Variant::Type type = (Variant::Type)in_type_arg;
	switch (type) {
		case Variant::BOOL:
			return Variant((bool)in_val->i);
		case Variant::INT:
			return in_val->i;
		case Variant::FLOAT:
			return in_val->r;
		case Variant::STRING: {
			String out = String::utf8((const char *)in_val->p);
			free(in_val->p);
			return out;
		}
		case Variant::OBJECT: {
			return heap_new(JavaScriptObjectImpl(in_val->i));
		}
		default:
			return Variant();
	}
}

int JavaScriptObjectImpl::_variant2js(const void **in_args, int in_pos_arg, orblit_js_wrapper_ex *out_val_arg, void **in_lock) {
	const Variant **args = (const Variant **)in_args;
	const Variant *v = args[in_pos_arg];
	Variant::Type type = v->get_type();
	switch (type) {
		case Variant::BOOL:
			out_val_arg->i = v->operator bool() ? 1 : 0;
			break;
		case Variant::INT: {
			const int64_t tmp = v->operator int64_t();
			if (tmp >= 1LL << 31) {
				out_val_arg->r = (double)tmp;
				return Variant::FLOAT;
			}
			out_val_arg->i = v->operator int64_t();
		} break;
		case Variant::FLOAT:
			out_val_arg->r = v->operator real_t();
			break;
		case Variant::STRING: {
			CharString *cs = heap_new(CharString(v->operator String().utf8()));
			out_val_arg->p = (void *)cs->get_data();
			*in_lock = (void *)cs;
		} break;
		case Variant::OBJECT: {
			JavaScriptObject *js_obj = Object::cast_to<JavaScriptObject>(v->operator Object *());
			out_val_arg->i = js_obj != nullptr ? ((JavaScriptObjectImpl *)js_obj)->_js_id : 0;
		} break;
		default:
			break;
	}
	return type;
}

Variant JavaScriptObjectImpl::callp(const StringName &in_method, const Variant **in_args, int in_argc, Callable::CallError &out_error_arg) {
	orblit_js_wrapper_ex exchange;
	const String method = in_method;
	void *lock = nullptr;
	const int type = orblit_js_wrapper_object_call(_js_id, method.utf8().get_data(), (void **)in_args, in_argc, &_variant2js, &exchange, &lock, &_free_lock);
	out_error_arg.error = Callable::CallError::CALL_OK;
	if (type < 0) {
		out_error_arg.error = Callable::CallError::CALL_ERROR_INSTANCE_IS_NULL;
		return Variant();
	}
	return _js2variant(type, &exchange);
}

void JavaScriptObjectImpl::callback(void *in_ref, int in_args_id, int in_argc) {
	const JavaScriptObjectImpl *obj = (JavaScriptObjectImpl *)in_ref;
	RETURN_IF_MSG(!obj->_callable.is_valid(), "JavaScript callback failed.");

	Array arg_arr;
	for (int i = 0; i < in_argc; i++) {
		orblit_js_wrapper_ex exchange;
		exchange.i = i;
		int type = orblit_js_wrapper_object_getvar(in_args_id, Variant::INT, &exchange);
		arg_arr.push_back(_js2variant(type, &exchange));
	}
	Variant arg = arg_arr;

#ifdef PROXY_TO_PTHREAD_ENABLED
	if (!Thread::is_main_thread()) {
		static_callable(JavaScriptObjectImpl::_callback).call_deferred(obj, arg);
		return;
	}
#endif

	_callback(obj, arg);
}

void JavaScriptObjectImpl::_callback(const JavaScriptObjectImpl *obj, Variant arg) {
	obj->_callable.call(arg);

	// Set return value
	orblit_js_wrapper_ex exchange;
	void *lock = nullptr;
	Variant ret;
	const Variant *v = &ret;
	int type = _variant2js((const void **)&v, 0, &exchange, &lock);
	orblit_js_wrapper_object_set_cb_ret(type, &exchange);
	if (lock) {
		_free_lock(&lock, type);
	}
}

Ref<JavaScriptObject> JavaScriptBridge::create_callback(const Callable &in_callable) {
	Ref<JavaScriptObjectImpl> out = heap_new(JavaScriptObjectImpl);
	out->_callable = in_callable;
	out->_js_id = orblit_js_wrapper_create_cb(out.ptr(), JavaScriptObjectImpl::callback);
	return out;
}

Ref<JavaScriptObject> JavaScriptBridge::get_interface(const String &in_interface) {
	int js_id = orblit_js_wrapper_interface_get(in_interface.utf8().get_data());
	RETURN_VALUE_IF_MSG(!js_id, Ref<JavaScriptObject>(), "No interface '" + in_interface + "' registered.");
	return Ref<JavaScriptObject>(heap_new(JavaScriptObjectImpl(js_id)));
}

Variant JavaScriptBridge::_create_object_bind(const Variant **in_args, int in_argcount, Callable::CallError &out_error_arg) {
	if (in_argcount < 1) {
		out_error_arg.error = Callable::CallError::CALL_ERROR_TOO_FEW_ARGUMENTS;
		out_error_arg.expected = 1;
		return Ref<JavaScriptObject>();
	}
	if (!in_args[0]->is_string()) {
		out_error_arg.error = Callable::CallError::CALL_ERROR_INVALID_ARGUMENT;
		out_error_arg.argument = 0;
		out_error_arg.expected = Variant::STRING;
		return Ref<JavaScriptObject>();
	}
	orblit_js_wrapper_ex exchange;
	const String object = *in_args[0];
	void *lock = nullptr;
	const Variant **args = in_argcount > 1 ? &in_args[1] : nullptr;
	const int type = orblit_js_wrapper_create_object(object.utf8().get_data(), (void **)args, in_argcount - 1, &JavaScriptObjectImpl::_variant2js, &exchange, &lock, &JavaScriptObjectImpl::_free_lock);
	out_error_arg.error = Callable::CallError::CALL_OK;
	if (type < 0) {
		out_error_arg.error = Callable::CallError::CALL_ERROR_INSTANCE_IS_NULL;
		return Ref<JavaScriptObject>();
	}
	return JavaScriptObjectImpl::_js2variant(type, &exchange);
}

extern "C" {
union js_eval_ret {
	uint32_t b;
	double d;
	char *s;
};

extern int orblit_js_eval(const char *in_js, int in_use_global_ctx, union js_eval_ret *in_union_ptr, void *in_byte_arr, void *in_byte_arr_write, void *(*in_callback)(void *in_ptr_arg, void *in_ptr2, int in_len_arg));
}

void *resize_PackedByteArray_and_open_write(void *in_arr, void *out_write, int in_len_arg) {
	PackedByteArray *arr = (PackedByteArray *)in_arr;
	VectorWriteProxy<uint8_t> *write = (VectorWriteProxy<uint8_t> *)out_write;
	arr->resize(in_len_arg);
	*write = arr->write;
	return arr->ptrw();
}

Variant JavaScriptBridge::eval(const String &in_code_arg, bool in_use_global_exec_context) {
	union js_eval_ret js_data;
	PackedByteArray arr;
	VectorWriteProxy<uint8_t> arr_write;

	Variant::Type return_type = static_cast<Variant::Type>(orblit_js_eval(in_code_arg.utf8().get_data(), in_use_global_exec_context, &js_data, &arr, &arr_write, resize_PackedByteArray_and_open_write));

	switch (return_type) {
		case Variant::BOOL:
			return js_data.b;
		case Variant::FLOAT:
			return js_data.d;
		case Variant::STRING: {
			String str = String::utf8(js_data.s);
			free(js_data.s); // Must free the string allocated in JS.
			return str;
		}
		case Variant::PACKED_BYTE_ARRAY:
			arr_write = VectorWriteProxy<uint8_t>();
			return arr;
		default:
			return Variant();
	}
}

bool JavaScriptBridge::is_js_buffer(Ref<JavaScriptObject> in_js_obj) {
	Ref<JavaScriptObjectImpl> obj = in_js_obj;
	if (obj.is_null()) {
		return false;
	}
	return orblit_js_wrapper_object_is_buffer(obj->_js_id);
}

PackedByteArray JavaScriptBridge::js_buffer_to_packed_byte_array(Ref<JavaScriptObject> in_js_obj) {
	RETURN_VALUE_IF_MSG(!is_js_buffer(in_js_obj), PackedByteArray(), "The JavaScript object is not a buffer.");
	Ref<JavaScriptObjectImpl> obj = in_js_obj;

	PackedByteArray arr;
	VectorWriteProxy<uint8_t> arr_write;

	orblit_js_wrapper_object_transfer_buffer(obj->_js_id, &arr, &arr_write, resize_PackedByteArray_and_open_write);

	arr_write = VectorWriteProxy<uint8_t>();
	return arr;
}

#endif // JAVASCRIPT_EVAL_ENABLED

void JavaScriptBridge::download_buffer(Vector<uint8_t> in_arr, const String &in_name_arg, const String &in_mime) {
	orblit_js_os_download_buffer(in_arr.ptr(), in_arr.size(), in_name_arg.utf8().get_data(), in_mime.utf8().get_data());
}

bool JavaScriptBridge::pwa_needs_update() const {
	return OS_Web::get_singleton()->pwa_needs_update();
}

Error JavaScriptBridge::pwa_update() {
	return OS_Web::get_singleton()->pwa_update();
}

void JavaScriptBridge::force_fs_sync() {
	OS_Web::get_singleton()->force_fs_sync();
}
