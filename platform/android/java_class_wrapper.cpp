/**************************************************************************/
/*  java_class_wrapper.cpp                                                */

#include "api/java_class_wrapper.h"

#include "jni_utils.h"
#include "thread_jandroid.h"

bool JavaClass::_call_method(JavaObject *in_instance, const StringName &in_method, const Variant **in_args, int in_argcount, Callable::CallError &out_error_arg, Variant &ret) {
	HashMap<StringName, List<MethodInfo>>::Iterator M = methods.find(in_method);
	if (!M) {
		out_error_arg.error = Callable::CallError::CALL_ERROR_INVALID_METHOD;
		return false;
	}

	JNIEnv *env = get_jni_env();
	RETURN_VALUE_IF_NULL(env, false);

	env->PushLocalFrame(in_argcount);
	if (env->ExceptionCheck()) {
		env->ExceptionDescribe();
		env->ExceptionClear();
		return false;
	}

	MethodInfo *method = nullptr;
	for (MethodInfo &E : M->value) {
		if (!in_instance && !E._static && !E._constructor) {
			out_error_arg.error = Callable::CallError::CALL_ERROR_INSTANCE_IS_NULL;
			continue;
		}

		int pc = E.param_types.size();
		if (in_argcount < pc) {
			out_error_arg.error = Callable::CallError::CALL_ERROR_TOO_FEW_ARGUMENTS;
			out_error_arg.expected = pc;
			continue;
		}
		if (in_argcount > pc) {
			out_error_arg.error = Callable::CallError::CALL_ERROR_TOO_MANY_ARGUMENTS;
			out_error_arg.expected = pc;
			continue;
		}
		uint32_t *ptypes = E.param_types.ptrw();
		bool valid = true;

		for (int i = 0; i < pc; i++) {
			Variant::Type arg_expected = Variant::NIL;
			switch (ptypes[i]) {
				case ARG_TYPE_VOID: {
					//bug?
				} break;
				case ARG_TYPE_BOOLEAN: {
					if (in_args[i]->get_type() != Variant::BOOL) {
						arg_expected = Variant::BOOL;
					}
				} break;
				case ARG_NUMBER_CLASS_BIT | ARG_TYPE_BYTE:
				case ARG_NUMBER_CLASS_BIT | ARG_TYPE_CHAR:
				case ARG_NUMBER_CLASS_BIT | ARG_TYPE_SHORT:
				case ARG_NUMBER_CLASS_BIT | ARG_TYPE_INT:
				case ARG_NUMBER_CLASS_BIT | ARG_TYPE_LONG:
				case ARG_TYPE_BYTE:
				case ARG_TYPE_CHAR:
				case ARG_TYPE_SHORT:
				case ARG_TYPE_INT:
				case ARG_TYPE_LONG: {
					if (!in_args[i]->is_num()) {
						arg_expected = Variant::INT;
					}
				} break;
				case ARG_NUMBER_CLASS_BIT | ARG_TYPE_FLOAT:
				case ARG_NUMBER_CLASS_BIT | ARG_TYPE_DOUBLE:
				case ARG_TYPE_FLOAT:
				case ARG_TYPE_DOUBLE: {
					if (!in_args[i]->is_num()) {
						arg_expected = Variant::FLOAT;
					}
				} break;
				case ARG_TYPE_STRING:
				case ARG_TYPE_CHARSEQUENCE: {
					if (!in_args[i]->is_string()) {
						arg_expected = Variant::STRING;
					}
				} break;
				case ARG_TYPE_CALLABLE: {
					if (in_args[i]->get_type() != Variant::CALLABLE) {
						arg_expected = Variant::CALLABLE;
					}
				} break;
				case ARG_TYPE_CLASS: {
					String cn = E.param_sigs[i].string();
					if (cn.begins_with("L") && cn.ends_with(";")) {
						cn = cn.substr(1, cn.length() - 2);
					}
					if (cn == "org/orblitengine/orblit/Dictionary") {
						if (in_args[i]->get_type() != Variant::DICTIONARY) {
							arg_expected = Variant::DICTIONARY;
						}
					} else if (in_args[i]->get_type() != Variant::OBJECT && in_args[i]->get_type() != Variant::NIL) {
						arg_expected = Variant::OBJECT;
					} else {
						Ref<RefCounted> ref = *in_args[i];
						if (ref.is_valid()) {
							if (Object::cast_to<JavaObject>(ref.ptr())) {
								Ref<JavaObject> jo = ref;
								jclass c = jni_find_class(env, cn.utf8().get_data());
								if (!c || !env->IsInstanceOf(jo->instance, c)) {
									arg_expected = Variant::OBJECT;
								} else {
									//ok
								}
							} else {
								arg_expected = Variant::OBJECT;
							}
						}
					}
				} break;
				case ARG_ARRAY_BIT | ARG_TYPE_BOOLEAN: {
					if (in_args[i]->get_type() == Variant::ARRAY) {
						Array arr = *in_args[i];
						if (arr.is_typed() && arr.get_typed_builtin() != Variant::BOOL) {
							arg_expected = Variant::ARRAY;
						}
					} else {
						arg_expected = Variant::ARRAY;
					}
				} break;
				case ARG_ARRAY_BIT | ARG_TYPE_BYTE:
				case ARG_ARRAY_BIT | ARG_TYPE_CHAR: {
					if (in_args[i]->get_type() != Variant::PACKED_BYTE_ARRAY) {
						arg_expected = Variant::PACKED_BYTE_ARRAY;
					}
				} break;
				case ARG_ARRAY_BIT | ARG_TYPE_SHORT:
				case ARG_ARRAY_BIT | ARG_TYPE_INT: {
					if (in_args[i]->get_type() == Variant::ARRAY) {
						Array arr = *in_args[i];
						if (arr.is_typed() && arr.get_typed_builtin() != Variant::INT) {
							arg_expected = Variant::ARRAY;
						}
					} else if (in_args[i]->get_type() != Variant::PACKED_INT32_ARRAY) {
						arg_expected = Variant::ARRAY;
					}
				} break;
				case ARG_ARRAY_BIT | ARG_TYPE_LONG: {
					if (in_args[i]->get_type() == Variant::ARRAY) {
						Array arr = *in_args[i];
						if (arr.is_typed() && arr.get_typed_builtin() != Variant::INT) {
							arg_expected = Variant::ARRAY;
						}
					} else if (in_args[i]->get_type() != Variant::PACKED_INT64_ARRAY) {
						arg_expected = Variant::ARRAY;
					}
				} break;
				case ARG_ARRAY_BIT | ARG_TYPE_FLOAT: {
					if (in_args[i]->get_type() == Variant::ARRAY) {
						Array arr = *in_args[i];
						if (arr.is_typed() && arr.get_typed_builtin() != Variant::FLOAT) {
							arg_expected = Variant::ARRAY;
						}
					} else if (in_args[i]->get_type() != Variant::PACKED_FLOAT32_ARRAY) {
						arg_expected = Variant::ARRAY;
					}
				} break;
				case ARG_ARRAY_BIT | ARG_TYPE_DOUBLE: {
					if (in_args[i]->get_type() == Variant::ARRAY) {
						Array arr = *in_args[i];
						if (arr.is_typed() && arr.get_typed_builtin() != Variant::FLOAT) {
							arg_expected = Variant::ARRAY;
						}
					} else if (in_args[i]->get_type() != Variant::PACKED_FLOAT64_ARRAY) {
						arg_expected = Variant::ARRAY;
					}
				} break;
				case ARG_ARRAY_BIT | ARG_TYPE_STRING:
				case ARG_ARRAY_BIT | ARG_TYPE_CHARSEQUENCE: {
					if (in_args[i]->get_type() == Variant::ARRAY) {
						Array arr = *in_args[i];
						if (arr.is_typed() && (arr.get_typed_builtin() != Variant::STRING && arr.get_typed_builtin() != Variant::STRING_NAME)) {
							arg_expected = Variant::ARRAY;
						}
					} else if (in_args[i]->get_type() != Variant::PACKED_STRING_ARRAY) {
						arg_expected = Variant::ARRAY;
					}
				} break;
				case ARG_ARRAY_BIT | ARG_TYPE_CALLABLE: {
					if (in_args[i]->get_type() == Variant::ARRAY) {
						Array arr = *in_args[i];
						if (arr.is_typed() && arr.get_typed_builtin() != Variant::CALLABLE) {
							arg_expected = Variant::ARRAY;
						}
					} else {
						arg_expected = Variant::ARRAY;
					}
				} break;
				case ARG_ARRAY_BIT | ARG_TYPE_CLASS: {
					if (in_args[i]->get_type() == Variant::ARRAY) {
						Array arr = *in_args[i];
						if (arr.is_typed() && arr.get_typed_builtin() != Variant::OBJECT) {
							arg_expected = Variant::ARRAY;
						} else {
							String cn = E.param_sigs[i].string();
							if (cn.begins_with("[L") && cn.ends_with(";")) {
								cn = cn.substr(2, cn.length() - 3);
							}
							jclass c = jni_find_class(env, cn.utf8().get_data());
							if (c) {
								for (int j = 0; j < arr.size(); j++) {
									Ref<JavaObject> jo = arr[j];
									if (jo.is_valid()) {
										if (!env->IsInstanceOf(jo->instance, c)) {
											arg_expected = Variant::ARRAY;
											break;
										}
									} else {
										arg_expected = Variant::ARRAY;
										break;
									}
								}
							} else {
								arg_expected = Variant::ARRAY;
							}
						}
					} else {
						arg_expected = Variant::ARRAY;
					}
				} break;
				default: {
					if (in_args[i]->get_type() != Variant::ARRAY) {
						arg_expected = Variant::ARRAY;
					}
				} break;
			}

			if (arg_expected != Variant::NIL) {
				out_error_arg.error = Callable::CallError::CALL_ERROR_INVALID_ARGUMENT;
				out_error_arg.argument = i;
				out_error_arg.expected = arg_expected;
				valid = false;
				break;
			}
		}
		if (!valid) {
			continue;
		}

		method = &E;
		break;
	}

	if (!method) {
		if (out_error_arg.error == Callable::CallError::CALL_ERROR_INSTANCE_IS_NULL) {
			PRINT_ERROR(vformat(R"(Cannot call static function "%s" on Java class "%s" directly. Make an instance instead.)", in_method, java_class_name));
		}
		return true; //no version convinces
	}

	out_error_arg.error = Callable::CallError::CALL_OK;

	jvalue *argv = nullptr;

	if (method->param_types.size()) {
		argv = (jvalue *)alloca(sizeof(jvalue) * method->param_types.size());
	}

	for (int i = 0; i < method->param_types.size(); i++) {
		_convert_variant_to_jvalue(env, *in_args[i], method->param_types[i], method->param_sigs[i], argv[i]);
	}

	out_error_arg.error = Callable::CallError::CALL_OK;
	bool success = true;

	switch (method->return_type) {
		case ARG_TYPE_VOID: {
			if (method->_static) {
				env->CallStaticVoidMethodA(_class, method->method, argv);
			} else {
				env->CallVoidMethodA(in_instance->instance, method->method, argv);
			}
			ret = Variant();

		} break;
		case ARG_TYPE_BOOLEAN: {
			if (method->_static) {
				ret = env->CallStaticBooleanMethodA(_class, method->method, argv);
			} else {
				ret = env->CallBooleanMethodA(in_instance->instance, method->method, argv);
			}
		} break;
		case ARG_TYPE_BYTE: {
			if (method->_static) {
				ret = env->CallStaticByteMethodA(_class, method->method, argv);
			} else {
				ret = env->CallByteMethodA(in_instance->instance, method->method, argv);
			}
		} break;
		case ARG_TYPE_CHAR: {
			if (method->_static) {
				ret = env->CallStaticCharMethodA(_class, method->method, argv);
			} else {
				ret = env->CallCharMethodA(in_instance->instance, method->method, argv);
			}
		} break;
		case ARG_TYPE_SHORT: {
			if (method->_static) {
				ret = env->CallStaticShortMethodA(_class, method->method, argv);
			} else {
				ret = env->CallShortMethodA(in_instance->instance, method->method, argv);
			}

		} break;
		case ARG_TYPE_INT: {
			if (method->_static) {
				ret = env->CallStaticIntMethodA(_class, method->method, argv);
			} else {
				ret = env->CallIntMethodA(in_instance->instance, method->method, argv);
			}

		} break;
		case ARG_TYPE_LONG: {
			if (method->_static) {
				ret = (int64_t)env->CallStaticLongMethodA(_class, method->method, argv);
			} else {
				ret = (int64_t)env->CallLongMethodA(in_instance->instance, method->method, argv);
			}

		} break;
		case ARG_TYPE_FLOAT: {
			if (method->_static) {
				ret = env->CallStaticFloatMethodA(_class, method->method, argv);
			} else {
				ret = env->CallFloatMethodA(in_instance->instance, method->method, argv);
			}

		} break;
		case ARG_TYPE_DOUBLE: {
			if (method->_static) {
				ret = env->CallStaticDoubleMethodA(_class, method->method, argv);
			} else {
				ret = env->CallDoubleMethodA(in_instance->instance, method->method, argv);
			}

		} break;
		default: {
			jobject obj;
			if (method->_constructor) {
				obj = env->NewObjectA(_class, method->method, argv);
			} else if (method->_static) {
				obj = env->CallStaticObjectMethodA(_class, method->method, argv);
			} else {
				obj = env->CallObjectMethodA(in_instance->instance, method->method, argv);
			}

			if (!obj) {
				ret = Variant();
			} else {
				if (!_convert_object_to_variant(env, obj, ret, method->return_type)) {
					ret = Variant();
					out_error_arg.error = Callable::CallError::CALL_ERROR_INVALID_METHOD;
					success = false;
				}
			}

		} break;
	}

	jobject exception = env->ExceptionOccurred();
	if (exception) {
		env->ExceptionClear();

		jclass java_class = env->GetObjectClass(exception);
		Ref<JavaClass> java_class_wrapped = JavaClassWrapper::singleton->wrap_jclass(java_class);
		env->DeleteLocalRef(java_class);

		JavaClassWrapper::singleton->exception.instantiate(java_class_wrapped, exception);
	} else {
		JavaClassWrapper::singleton->exception.unref();
	}

	env->PopLocalFrame(nullptr);

	return success;
}

bool JavaClass::_get(const StringName &in_name_arg, Variant &out_ret) const {
	// Orblit properties take precedence.
	if (RefCounted::_get(in_name_arg, out_ret)) {
		return true;
	}

	return _get_field(nullptr, in_name_arg, out_ret);
}

bool JavaClass::_set(const StringName &in_name_arg, const Variant &in_property) {
	// Orblit properties take precedence.
	if (RefCounted::_set(in_name_arg, in_property)) {
		return true;
	}

	return _set_field(nullptr, in_name_arg, in_property);
}

bool JavaClass::_get_field_value(JNIEnv *in_env, jobject in_instance, jclass in_clazz, const JavaClass::FieldInfo &in_field_info, Variant &out_ret) {
	RETURN_VALUE_IF_NULL(in_env, false);
	RETURN_VALUE_IF(in_field_info._static && !in_clazz, false);
	RETURN_VALUE_IF(!in_field_info._static && !in_instance, false);

	bool result = true;
	switch (in_field_info.field_type) {
		case ARG_TYPE_BOOLEAN:
			out_ret = in_field_info._static
					? (bool)in_env->GetStaticBooleanField(in_clazz, in_field_info.field)
					: (bool)in_env->GetBooleanField(in_instance, in_field_info.field);
			break;
		case ARG_TYPE_BYTE:
			out_ret = in_field_info._static
					? in_env->GetStaticByteField(in_clazz, in_field_info.field)
					: in_env->GetByteField(in_instance, in_field_info.field);
			break;
		case ARG_TYPE_CHAR:
			out_ret = in_field_info._static
					? in_env->GetStaticCharField(in_clazz, in_field_info.field)
					: in_env->GetCharField(in_instance, in_field_info.field);
			break;
		case ARG_TYPE_SHORT:
			out_ret = in_field_info._static
					? in_env->GetStaticShortField(in_clazz, in_field_info.field)
					: in_env->GetShortField(in_instance, in_field_info.field);
			break;
		case ARG_TYPE_INT:
			out_ret = in_field_info._static
					? in_env->GetStaticIntField(in_clazz, in_field_info.field)
					: in_env->GetIntField(in_instance, in_field_info.field);
			break;
		case ARG_TYPE_LONG:
			out_ret = in_field_info._static
					? (int64_t)in_env->GetStaticLongField(in_clazz, in_field_info.field)
					: (int64_t)in_env->GetLongField(in_instance, in_field_info.field);
			break;
		case ARG_TYPE_FLOAT:
			out_ret = in_field_info._static
					? in_env->GetStaticFloatField(in_clazz, in_field_info.field)
					: in_env->GetFloatField(in_instance, in_field_info.field);
			break;
		case ARG_TYPE_DOUBLE:
			out_ret = in_field_info._static
					? in_env->GetStaticDoubleField(in_clazz, in_field_info.field)
					: in_env->GetDoubleField(in_instance, in_field_info.field);
			break;
		default:
			jobject obj_value = in_field_info._static
					? in_env->GetStaticObjectField(in_clazz, in_field_info.field)
					: in_env->GetObjectField(in_instance, in_field_info.field);
			if (!_convert_object_to_variant(in_env, obj_value, out_ret, in_field_info.field_type)) {
				result = false;
			}
			in_env->DeleteLocalRef(obj_value);
			break;
	}

	if (in_env->ExceptionCheck()) {
		in_env->ExceptionDescribe();
		in_env->ExceptionClear();
		return false;
	}

	return result;
}

bool JavaClass::_set_field_value(JNIEnv *in_env, jobject in_instance, jclass in_clazz, const JavaClass::FieldInfo &in_field_info, const Variant &in_property) {
	RETURN_VALUE_IF_NULL(in_env, false);
	RETURN_VALUE_IF(in_field_info._static && !in_clazz, false);
	RETURN_VALUE_IF(!in_field_info._static && !in_instance, false);

	if (in_field_info._final) {
		// Cannot update final fields.
		return false;
	}

	switch (in_field_info.field_type) {
		case ARG_TYPE_BOOLEAN:
			if (in_field_info._static) {
				in_env->SetStaticBooleanField(in_clazz, in_field_info.field, in_property);
			} else {
				in_env->SetBooleanField(in_instance, in_field_info.field, in_property);
			}
			break;
		case ARG_TYPE_BYTE:
			if (in_field_info._static) {
				in_env->SetStaticByteField(in_clazz, in_field_info.field, in_property);
			} else {
				in_env->SetByteField(in_instance, in_field_info.field, in_property);
			}
			break;
		case ARG_TYPE_CHAR:
			if (in_field_info._static) {
				in_env->SetStaticCharField(in_clazz, in_field_info.field, in_property);
			} else {
				in_env->SetCharField(in_instance, in_field_info.field, in_property);
			}
			break;
		case ARG_TYPE_SHORT:
			if (in_field_info._static) {
				in_env->SetStaticShortField(in_clazz, in_field_info.field, in_property);
			} else {
				in_env->SetShortField(in_instance, in_field_info.field, in_property);
			}
			break;
		case ARG_TYPE_INT:
			if (in_field_info._static) {
				in_env->SetStaticIntField(in_clazz, in_field_info.field, in_property);
			} else {
				in_env->SetIntField(in_instance, in_field_info.field, in_property);
			}
			break;
		case ARG_TYPE_LONG:
			if (in_field_info._static) {
				in_env->SetStaticLongField(in_clazz, in_field_info.field, in_property);
			} else {
				in_env->SetLongField(in_instance, in_field_info.field, in_property);
			}
			break;
		case ARG_TYPE_FLOAT:
			if (in_field_info._static) {
				in_env->SetStaticFloatField(in_clazz, in_field_info.field, in_property);
			} else {
				in_env->SetFloatField(in_instance, in_field_info.field, in_property);
			}
			break;
		case ARG_TYPE_DOUBLE:
			if (in_field_info._static) {
				in_env->SetStaticDoubleField(in_clazz, in_field_info.field, in_property);
			} else {
				in_env->SetDoubleField(in_instance, in_field_info.field, in_property);
			}
			break;
		default:
			jvalue val;
			_convert_variant_to_jvalue(in_env, in_property, in_field_info.field_type, in_field_info.field_sig, val);
			jobject obj_value = val.l;
			if (in_field_info._static) {
				in_env->SetStaticObjectField(in_clazz, in_field_info.field, obj_value);
			} else {
				in_env->SetObjectField(in_instance, in_field_info.field, obj_value);
			}
			in_env->DeleteLocalRef(obj_value);
			break;
	}

	if (in_env->ExceptionCheck()) {
		in_env->ExceptionDescribe();
		in_env->ExceptionClear();
		return false;
	}

	return true;
}

bool JavaClass::_get_field(jobject in_instance, const StringName &in_name_arg, Variant &out_ret) const {
	if (fields.has(in_name_arg)) {
		const JavaClass::FieldInfo field_info = fields[in_name_arg];
		if (field_info._static && field_info._final) {
			out_ret = field_info.constant_value;
			return true;
		}

		JNIEnv *env = get_jni_env();
		RETURN_VALUE_IF_NULL(env, false);
		return _get_field_value(env, in_instance, _class, field_info, out_ret);
	}

	// Check the parent class.
	Ref<JavaClass> parent_class = get_java_parent_class();
	if (parent_class.is_valid()) {
		return parent_class->_get_field(in_instance, in_name_arg, out_ret);
	}

	return false;
}

bool JavaClass::_set_field(jobject in_instance, const StringName &in_name_arg, const Variant &in_property) {
	if (fields.has(in_name_arg)) {
		const JavaClass::FieldInfo field_info = fields[in_name_arg];

		JNIEnv *env = get_jni_env();
		RETURN_VALUE_IF_NULL(env, false);
		return _set_field_value(env, in_instance, _class, field_info, in_property);
	}

	// Check the parent class.
	Ref<JavaClass> parent_class = get_java_parent_class();
	if (parent_class.is_valid()) {
		return parent_class->_set_field(in_instance, in_name_arg, in_property);
	}

	return false;
}

Variant JavaClass::callp(const StringName &in_method, const Variant **in_args, int in_argcount, Callable::CallError &out_error_arg) {
	// Orblit methods take precedence.
	Variant ret = RefCounted::callp(in_method, in_args, in_argcount, out_error_arg);
	if (out_error_arg.error == Callable::CallError::CALL_OK) {
		return ret;
	}

	String method = (in_method == java_constructor_name) ? "<init>" : in_method;
	bool found = _call_method(nullptr, method, in_args, in_argcount, out_error_arg, ret);
	if (found) {
		return ret;
	}

	return Variant();
}

String JavaClass::get_java_class_name() const {
	return java_class_name;
}

TypedArray<Dictionary> JavaClass::get_java_method_list() const {
	TypedArray<Dictionary> method_list;

	for (const KeyValue<StringName, List<MethodInfo>> &item : methods) {
		for (const MethodInfo &mi : item.value) {
			Dictionary method;

			method["name"] = mi._constructor ? java_constructor_name : String(item.key);
			method["id"] = (uint64_t)mi.method;
			method["default_args"] = Array();
			method["flags"] = METHOD_FLAGS_DEFAULT & (mi._static || mi._constructor ? METHOD_FLAG_STATIC : METHOD_FLAG_NORMAL);

			{
				Array a;

				for (uint32_t argtype : mi.param_types) {
					Dictionary d;

					Variant::Type t = Variant::NIL;
					float likelihood = 0.0;
					_convert_to_variant_type(argtype, t, likelihood);
					d["type"] = t;
					if (t == Variant::OBJECT) {
						d["hint"] = PROPERTY_HINT_RESOURCE_TYPE;
						d["hint_string"] = "JavaObject";
					} else {
						d["hint"] = 0;
						d["hint_string"] = "";
					}

					a.push_back(d);
				}

				method["args"] = a;
			}

			{
				Dictionary d;

				if (mi._constructor) {
					d["type"] = Variant::OBJECT;
					d["hint"] = PROPERTY_HINT_RESOURCE_TYPE;
					d["hint_string"] = "JavaObject";
				} else {
					Variant::Type t = Variant::NIL;
					float likelihood = 0.0;
					_convert_to_variant_type(mi.return_type, t, likelihood);
					d["type"] = t;
					if (t == Variant::OBJECT) {
						d["hint"] = PROPERTY_HINT_RESOURCE_TYPE;
						d["hint_string"] = "JavaObject";
					} else {
						d["hint"] = 0;
						d["hint_string"] = "";
					}
				}

				method["return_type"] = d;
			}

			method_list.push_back(method);
		}
	}

	return method_list;
}

Ref<JavaClass> JavaClass::get_java_parent_class() const {
	RETURN_VALUE_IF_NULL(_class, Ref<JavaClass>());

	JNIEnv *env = get_jni_env();
	RETURN_VALUE_IF_NULL(env, Ref<JavaClass>());

	jclass superclass = (jclass)env->CallObjectMethod(_class, JavaClassWrapper::singleton->Class_getSuperclass);
	if (!superclass) {
		return Ref<JavaClass>();
	}

	Ref<JavaClass> ret = JavaClassWrapper::singleton->wrap_jclass(superclass);
	env->DeleteLocalRef(superclass);
	return ret;
}

String JavaClass::_to_string() {
	return "<JavaClass:" + java_class_name + ">";
}

bool JavaClass::has_java_method(const StringName &in_method) const {
	String method = (in_method == java_constructor_name) ? "<init>" : in_method;
	return methods.has(method);
}

JavaClass::JavaClass() {
}

JavaClass::~JavaClass() {
	if (_class) {
		JNIEnv *env = get_jni_env();
		RETURN_IF_NULL(env);

		env->DeleteGlobalRef(_class);
	}
}

/////////////////////

Variant JavaObject::callp(const StringName &in_method, const Variant **in_args, int in_argcount, Callable::CallError &out_error_arg) {
	// Orblit methods take precedence.
	Variant ret = RefCounted::callp(in_method, in_args, in_argcount, out_error_arg);
	if (out_error_arg.error == Callable::CallError::CALL_OK) {
		return ret;
	}

	if (instance) {
		Ref<JavaClass> c = base_class;
		while (c.is_valid()) {
			bool found = c->_call_method(this, in_method, in_args, in_argcount, out_error_arg, ret);
			if (found) {
				return ret;
			}
			c = c->get_java_parent_class();
		}
	}

	return Variant();
}

Ref<JavaClass> JavaObject::get_java_class() const {
	return base_class;
}

bool JavaObject::_get(const StringName &in_name_arg, Variant &out_ret) const {
	// Orblit properties take precedence.
	if (RefCounted::_get(in_name_arg, out_ret)) {
		return true;
	}

	if (base_class.is_valid()) {
		return base_class->_get_field(instance, in_name_arg, out_ret);
	}

	return false;
}

bool JavaObject::_set(const StringName &in_name_arg, const Variant &in_property) {
	// Orblit properties take precedence.
	if (RefCounted::_set(in_name_arg, in_property)) {
		return true;
	}

	if (base_class.is_valid()) {
		return base_class->_set_field(instance, in_name_arg, in_property);
	}

	return false;
}

String JavaObject::_to_string() {
	if (base_class.is_valid() && instance) {
		return "<JavaObject:" + base_class->java_class_name + " \"" + (String)call("toString") + "\">";
	}
	return RefCounted::_to_string();
}

bool JavaObject::has_java_method(const StringName &in_method) const {
	if (instance) {
		Ref<JavaClass> c = base_class;
		while (c.is_valid()) {
			if (c->has_java_method(in_method)) {
				return true;
			}
			c = c->get_java_parent_class();
		}
	}
	return false;
}

JavaObject::JavaObject() {
}

JavaObject::JavaObject(const Ref<JavaClass> &in_base, jobject in_instance) {
	JNIEnv *env = get_jni_env();
	RETURN_IF_NULL(env);

	base_class = in_base;
	instance = env->NewGlobalRef(in_instance);
}

JavaObject::~JavaObject() {
	if (instance) {
		JNIEnv *env = get_jni_env();
		RETURN_IF_NULL(env);

		env->DeleteGlobalRef(instance);
	}
}

////////////////////

bool JavaClassWrapper::_get_type_sig(JNIEnv *env, jobject obj, uint32_t &sig, String &strsig) {
	jstring name2 = (jstring)env->CallObjectMethod(obj, Class_getName);
	String str_type = jstring_to_string(name2, env);
	env->DeleteLocalRef(name2);
	uint32_t t = 0;

	if (str_type.begins_with("[")) {
		t = JavaClass::ARG_ARRAY_BIT;
		strsig = "[";
		str_type = str_type.substr(1);
		if (str_type.begins_with("[")) {
			print_line("Nested arrays not supported for type: " + str_type);
			return false;
		}
		if (str_type.begins_with("L")) {
			str_type = str_type.substr(1, str_type.length() - 2); //ok it's a class
		}
	}

	if (str_type == "void" || str_type == "V") {
		t |= JavaClass::ARG_TYPE_VOID;
		strsig += "V";
	} else if (str_type == "boolean" || str_type == "Z") {
		t |= JavaClass::ARG_TYPE_BOOLEAN;
		strsig += "Z";
	} else if (str_type == "byte" || str_type == "B") {
		t |= JavaClass::ARG_TYPE_BYTE;
		strsig += "B";
	} else if (str_type == "char" || str_type == "C") {
		t |= JavaClass::ARG_TYPE_CHAR;
		strsig += "C";
	} else if (str_type == "short" || str_type == "S") {
		t |= JavaClass::ARG_TYPE_SHORT;
		strsig += "S";
	} else if (str_type == "int" || str_type == "I") {
		t |= JavaClass::ARG_TYPE_INT;
		strsig += "I";
	} else if (str_type == "long" || str_type == "J") {
		t |= JavaClass::ARG_TYPE_LONG;
		strsig += "J";
	} else if (str_type == "float" || str_type == "F") {
		t |= JavaClass::ARG_TYPE_FLOAT;
		strsig += "F";
	} else if (str_type == "double" || str_type == "D") {
		t |= JavaClass::ARG_TYPE_DOUBLE;
		strsig += "D";
	} else if (str_type == "java.lang.String") {
		t |= JavaClass::ARG_TYPE_STRING;
		strsig += "Ljava/lang/String;";
	} else if (str_type == "java.lang.CharSequence") {
		t |= JavaClass::ARG_TYPE_CHARSEQUENCE;
		strsig += "Ljava/lang/CharSequence;";
	} else if (str_type == "org.orblitengine.orblit.variant.Callable") {
		t |= JavaClass::ARG_TYPE_CALLABLE;
		strsig += "Lorg/orblitengine/orblit/variant/Callable;";
	} else if (str_type == "java.lang.Boolean") {
		t |= JavaClass::ARG_TYPE_BOOLEAN | JavaClass::ARG_NUMBER_CLASS_BIT;
		strsig += "Ljava/lang/Boolean;";
	} else if (str_type == "java.lang.Byte") {
		t |= JavaClass::ARG_TYPE_BYTE | JavaClass::ARG_NUMBER_CLASS_BIT;
		strsig += "Ljava/lang/Byte;";
	} else if (str_type == "java.lang.Character") {
		t |= JavaClass::ARG_TYPE_CHAR | JavaClass::ARG_NUMBER_CLASS_BIT;
		strsig += "Ljava/lang/Character;";
	} else if (str_type == "java.lang.Short") {
		t |= JavaClass::ARG_TYPE_SHORT | JavaClass::ARG_NUMBER_CLASS_BIT;
		strsig += "Ljava/lang/Short;";
	} else if (str_type == "java.lang.Integer") {
		t |= JavaClass::ARG_TYPE_INT | JavaClass::ARG_NUMBER_CLASS_BIT;
		strsig += "Ljava/lang/Integer;";
	} else if (str_type == "java.lang.Long") {
		t |= JavaClass::ARG_TYPE_LONG | JavaClass::ARG_NUMBER_CLASS_BIT;
		strsig += "Ljava/lang/Long;";
	} else if (str_type == "java.lang.Float") {
		t |= JavaClass::ARG_TYPE_FLOAT | JavaClass::ARG_NUMBER_CLASS_BIT;
		strsig += "Ljava/lang/Float;";
	} else if (str_type == "java.lang.Double") {
		t |= JavaClass::ARG_TYPE_DOUBLE | JavaClass::ARG_NUMBER_CLASS_BIT;
		strsig += "Ljava/lang/Double;";
	} else {
		//a class likely
		strsig += "L" + str_type.replace_char('.', '/') + ";";
		t |= JavaClass::ARG_TYPE_CLASS;
	}

	sig = t;

	return true;
}

bool JavaClass::_convert_variant_to_jvalue(JNIEnv *in_env, const Variant &in_variant, uint32_t in_sig, const StringName &in_strsig, jvalue &out_ret) {
	switch (in_sig) {
		case ARG_TYPE_VOID: {
			out_ret.l = nullptr;
		} break;

		case ARG_TYPE_BOOLEAN: {
			out_ret.z = in_variant;
		} break;
		case ARG_TYPE_BYTE: {
			out_ret.b = in_variant;
		} break;
		case ARG_TYPE_CHAR: {
			out_ret.c = in_variant;
		} break;
		case ARG_TYPE_SHORT: {
			out_ret.s = in_variant;
		} break;
		case ARG_TYPE_INT: {
			out_ret.i = in_variant;
		} break;
		case ARG_TYPE_LONG: {
			out_ret.j = (int64_t)in_variant;
		} break;
		case ARG_TYPE_FLOAT: {
			out_ret.f = in_variant;
		} break;
		case ARG_TYPE_DOUBLE: {
			out_ret.d = in_variant;
		} break;
		case ARG_NUMBER_CLASS_BIT | ARG_TYPE_BOOLEAN: {
			jclass bclass = jni_find_class(in_env, "java/lang/Boolean");
			jmethodID ctor = in_env->GetMethodID(bclass, "<init>", "(Z)V");
			jvalue val;
			val.z = (bool)(in_variant);
			jobject obj = in_env->NewObjectA(bclass, ctor, &val);
			out_ret.l = obj;
			in_env->DeleteLocalRef(bclass);
		} break;
		case ARG_NUMBER_CLASS_BIT | ARG_TYPE_BYTE: {
			jclass bclass = jni_find_class(in_env, "java/lang/Byte");
			jmethodID ctor = in_env->GetMethodID(bclass, "<init>", "(B)V");
			jvalue val;
			val.b = (int)(in_variant);
			jobject obj = in_env->NewObjectA(bclass, ctor, &val);
			out_ret.l = obj;
			in_env->DeleteLocalRef(bclass);
		} break;
		case ARG_NUMBER_CLASS_BIT | ARG_TYPE_CHAR: {
			jclass bclass = jni_find_class(in_env, "java/lang/Character");
			jmethodID ctor = in_env->GetMethodID(bclass, "<init>", "(C)V");
			jvalue val;
			val.c = (int)(in_variant);
			jobject obj = in_env->NewObjectA(bclass, ctor, &val);
			out_ret.l = obj;
			in_env->DeleteLocalRef(bclass);
		} break;
		case ARG_NUMBER_CLASS_BIT | ARG_TYPE_SHORT: {
			jclass bclass = jni_find_class(in_env, "java/lang/Short");
			jmethodID ctor = in_env->GetMethodID(bclass, "<init>", "(S)V");
			jvalue val;
			val.s = (int)(in_variant);
			jobject obj = in_env->NewObjectA(bclass, ctor, &val);
			out_ret.l = obj;
			in_env->DeleteLocalRef(bclass);
		} break;
		case ARG_NUMBER_CLASS_BIT | ARG_TYPE_INT: {
			jclass bclass = jni_find_class(in_env, "java/lang/Integer");
			jmethodID ctor = in_env->GetMethodID(bclass, "<init>", "(I)V");
			jvalue val;
			val.i = (int)(in_variant);
			jobject obj = in_env->NewObjectA(bclass, ctor, &val);
			out_ret.l = obj;
			in_env->DeleteLocalRef(bclass);
		} break;
		case ARG_NUMBER_CLASS_BIT | ARG_TYPE_LONG: {
			jclass bclass = jni_find_class(in_env, "java/lang/Long");
			jmethodID ctor = in_env->GetMethodID(bclass, "<init>", "(J)V");
			jvalue val;
			val.j = (int64_t)(in_variant);
			jobject obj = in_env->NewObjectA(bclass, ctor, &val);
			out_ret.l = obj;
			in_env->DeleteLocalRef(bclass);
		} break;
		case ARG_NUMBER_CLASS_BIT | ARG_TYPE_FLOAT: {
			jclass bclass = jni_find_class(in_env, "java/lang/Float");
			jmethodID ctor = in_env->GetMethodID(bclass, "<init>", "(F)V");
			jvalue val;
			val.f = (float)(in_variant);
			jobject obj = in_env->NewObjectA(bclass, ctor, &val);
			out_ret.l = obj;
			in_env->DeleteLocalRef(bclass);
		} break;
		case ARG_NUMBER_CLASS_BIT | ARG_TYPE_DOUBLE: {
			jclass bclass = jni_find_class(in_env, "java/lang/Double");
			jmethodID ctor = in_env->GetMethodID(bclass, "<init>", "(D)V");
			jvalue val;
			val.d = (double)(in_variant);
			jobject obj = in_env->NewObjectA(bclass, ctor, &val);
			out_ret.l = obj;
			in_env->DeleteLocalRef(bclass);
		} break;
		case ARG_TYPE_STRING:
		case ARG_TYPE_CHARSEQUENCE: {
			String s = in_variant;
			jstring jStr = in_env->NewStringUTF(s.utf8().get_data());
			out_ret.l = jStr;
		} break;
		case ARG_TYPE_CALLABLE: {
			jobject jcallable = callable_to_jcallable(in_env, in_variant);
			out_ret.l = jcallable;
		} break;
		case ARG_TYPE_CLASS: {
			if (in_variant.get_type() == Variant::DICTIONARY) {
				out_ret.l = _variant_to_jobject(in_env, Variant::DICTIONARY, &in_variant);
			} else {
				Ref<JavaObject> jo = in_variant;
				if (jo.is_valid()) {
					out_ret.l = jo->instance;
				} else {
					out_ret.l = nullptr; //I hope this works
				}
			}
		} break;
		case ARG_ARRAY_BIT | ARG_TYPE_BOOLEAN: {
			Array arr = in_variant;
			jbooleanArray a = in_env->NewBooleanArray(arr.size());
			for (int j = 0; j < arr.size(); j++) {
				jboolean val = arr[j];
				in_env->SetBooleanArrayRegion(a, j, 1, &val);
			}
			out_ret.l = a;
		} break;
		case ARG_ARRAY_BIT | ARG_TYPE_BYTE: {
			jbyteArray a = nullptr;

			if (in_variant.get_type() == Variant::ARRAY) {
				Array arr = in_variant;
				a = in_env->NewByteArray(arr.size());
				for (int j = 0; j < arr.size(); j++) {
					jbyte val = arr[j];
					in_env->SetByteArrayRegion(a, j, 1, &val);
				}
			} else if (in_variant.get_type() == Variant::PACKED_BYTE_ARRAY) {
				PackedByteArray arr = in_variant;
				a = in_env->NewByteArray(arr.size());
				in_env->SetByteArrayRegion(a, 0, arr.size(), (const jbyte *)arr.ptr());
			}

			out_ret.l = a;
		} break;
		case ARG_ARRAY_BIT | ARG_TYPE_CHAR: {
			jcharArray a = nullptr;

			if (in_variant.get_type() == Variant::ARRAY) {
				Array arr = in_variant;
				a = in_env->NewCharArray(arr.size());
				for (int j = 0; j < arr.size(); j++) {
					jchar val = arr[j];
					in_env->SetCharArrayRegion(a, j, 1, &val);
				}
			} else if (in_variant.get_type() == Variant::PACKED_BYTE_ARRAY) {
				PackedByteArray arr = in_variant;
				// The data is expected to be UTF-16 encoded, so the length is half the size of the byte array.
				int size = arr.size() / 2;
				a = in_env->NewCharArray(size);
				in_env->SetCharArrayRegion(a, 0, size, (const jchar *)arr.ptr());
			}

			out_ret.l = a;

		} break;
		case ARG_ARRAY_BIT | ARG_TYPE_SHORT: {
			jshortArray a = nullptr;

			if (in_variant.get_type() == Variant::ARRAY) {
				Array arr = in_variant;
				a = in_env->NewShortArray(arr.size());
				for (int j = 0; j < arr.size(); j++) {
					jshort val = arr[j];
					in_env->SetShortArrayRegion(a, j, 1, &val);
				}
			} else if (in_variant.get_type() == Variant::PACKED_INT32_ARRAY) {
				PackedInt32Array arr = in_variant;
				a = in_env->NewShortArray(arr.size());
				for (int j = 0; j < arr.size(); j++) {
					jshort val = arr[j];
					in_env->SetShortArrayRegion(a, j, 1, &val);
				}
			}

			out_ret.l = a;

		} break;
		case ARG_ARRAY_BIT | ARG_TYPE_INT: {
			jintArray a = nullptr;

			if (in_variant.get_type() == Variant::ARRAY) {
				Array arr = in_variant;
				a = in_env->NewIntArray(arr.size());
				for (int j = 0; j < arr.size(); j++) {
					jint val = arr[j];
					in_env->SetIntArrayRegion(a, j, 1, &val);
				}
			} else if (in_variant.get_type() == Variant::PACKED_INT32_ARRAY) {
				PackedInt32Array arr = in_variant;
				a = in_env->NewIntArray(arr.size());
				in_env->SetIntArrayRegion(a, 0, arr.size(), arr.ptr());
			}

			out_ret.l = a;
		} break;
		case ARG_ARRAY_BIT | ARG_TYPE_LONG: {
			jlongArray a = nullptr;

			if (in_variant.get_type() == Variant::ARRAY) {
				Array arr = in_variant;
				a = in_env->NewLongArray(arr.size());
				for (int j = 0; j < arr.size(); j++) {
					jlong val = (int64_t)arr[j];
					in_env->SetLongArrayRegion(a, j, 1, &val);
				}
			} else if (in_variant.get_type() == Variant::PACKED_INT64_ARRAY) {
				PackedInt64Array arr = in_variant;
				a = in_env->NewLongArray(arr.size());
				in_env->SetLongArrayRegion(a, 0, arr.size(), arr.ptr());
			}

			out_ret.l = a;
		} break;
		case ARG_ARRAY_BIT | ARG_TYPE_FLOAT: {
			jfloatArray a = nullptr;

			if (in_variant.get_type() == Variant::ARRAY) {
				Array arr = in_variant;
				a = in_env->NewFloatArray(arr.size());
				for (int j = 0; j < arr.size(); j++) {
					jfloat val = arr[j];
					in_env->SetFloatArrayRegion(a, j, 1, &val);
				}
			} else if (in_variant.get_type() == Variant::PACKED_FLOAT32_ARRAY) {
				PackedFloat32Array arr = in_variant;
				a = in_env->NewFloatArray(arr.size());
				in_env->SetFloatArrayRegion(a, 0, arr.size(), arr.ptr());
			}

			out_ret.l = a;
		} break;
		case ARG_ARRAY_BIT | ARG_TYPE_DOUBLE: {
			jdoubleArray a = nullptr;

			if (in_variant.get_type() == Variant::ARRAY) {
				Array arr = in_variant;
				a = in_env->NewDoubleArray(arr.size());
				for (int j = 0; j < arr.size(); j++) {
					jdouble val = arr[j];
					in_env->SetDoubleArrayRegion(a, j, 1, &val);
				}
			} else if (in_variant.get_type() == Variant::PACKED_FLOAT64_ARRAY) {
				PackedFloat64Array arr = in_variant;
				a = in_env->NewDoubleArray(arr.size());
				in_env->SetDoubleArrayRegion(a, 0, arr.size(), arr.ptr());
			}

			out_ret.l = a;
		} break;
		case ARG_ARRAY_BIT | ARG_TYPE_STRING:
		case ARG_ARRAY_BIT | ARG_TYPE_CHARSEQUENCE: {
			jobjectArray a = nullptr;

			if (in_variant.get_type() == Variant::ARRAY) {
				Array arr = in_variant;
				jclass sclass = jni_find_class(in_env, "java/lang/String");
				a = in_env->NewObjectArray(arr.size(), sclass, nullptr);
				in_env->DeleteLocalRef(sclass);
				for (int j = 0; j < arr.size(); j++) {
					String s = arr[j];
					jstring jStr = in_env->NewStringUTF(s.utf8().get_data());
					in_env->SetObjectArrayElement(a, j, jStr);
					in_env->DeleteLocalRef(jStr);
				}
			} else if (in_variant.get_type() == Variant::PACKED_STRING_ARRAY) {
				PackedStringArray arr = in_variant;
				jclass sclass = jni_find_class(in_env, "java/lang/String");
				a = in_env->NewObjectArray(arr.size(), sclass, nullptr);
				in_env->DeleteLocalRef(sclass);
				for (int j = 0; j < arr.size(); j++) {
					String s = arr[j];
					jstring jStr = in_env->NewStringUTF(s.utf8().get_data());
					in_env->SetObjectArrayElement(a, j, jStr);
					in_env->DeleteLocalRef(jStr);
				}
			}

			out_ret.l = a;
		} break;
		case ARG_ARRAY_BIT | ARG_TYPE_CALLABLE: {
			Array arr = in_variant;
			jclass cclass = jni_find_class(in_env, "org/orblitengine/orblit/variant/Callable");
			jobjectArray jarr = in_env->NewObjectArray(arr.size(), cclass, nullptr);
			in_env->DeleteLocalRef(cclass);
			for (int j = 0; j < arr.size(); j++) {
				Variant callable = arr[j];
				jobject jcallable = callable_to_jcallable(in_env, callable);
				in_env->SetObjectArrayElement(jarr, j, jcallable);
				in_env->DeleteLocalRef(jcallable);
			}

			out_ret.l = jarr;
		} break;
		case ARG_ARRAY_BIT | ARG_TYPE_CLASS: {
			String cn = in_strsig.string();
			if (cn.begins_with("[L") && cn.ends_with(";")) {
				cn = cn.substr(2, cn.length() - 3);
			}
			jclass c = jni_find_class(in_env, cn.utf8().get_data());
			if (c) {
				Array arr = in_variant;
				jobjectArray jarr = in_env->NewObjectArray(arr.size(), c, nullptr);
				for (int j = 0; j < arr.size(); j++) {
					Ref<JavaObject> jo = arr[j];
					in_env->SetObjectArrayElement(jarr, j, jo->instance);
				}

				out_ret.l = jarr;
				in_env->DeleteLocalRef(c);
			}
		} break;
	}

	return true;
}

bool JavaClass::_convert_object_to_variant(JNIEnv *env, jobject obj, Variant &var, uint32_t in_sig) {
	if (!obj) {
		var = Variant(); //seems null is just null...
		return true;
	}

	switch (in_sig) {
		case ARG_TYPE_VOID: {
			return Variant();
		} break;
		case ARG_TYPE_BOOLEAN | ARG_NUMBER_CLASS_BIT: {
			var = env->CallBooleanMethod(obj, JavaClassWrapper::singleton->Boolean_booleanValue);
			return true;
		} break;
		case ARG_TYPE_BYTE | ARG_NUMBER_CLASS_BIT: {
			var = env->CallByteMethod(obj, JavaClassWrapper::singleton->Byte_byteValue);
			return true;

		} break;
		case ARG_TYPE_CHAR | ARG_NUMBER_CLASS_BIT: {
			var = env->CallCharMethod(obj, JavaClassWrapper::singleton->Character_characterValue);
			return true;

		} break;
		case ARG_TYPE_SHORT | ARG_NUMBER_CLASS_BIT: {
			var = env->CallShortMethod(obj, JavaClassWrapper::singleton->Short_shortValue);
			return true;

		} break;
		case ARG_TYPE_INT | ARG_NUMBER_CLASS_BIT: {
			var = env->CallIntMethod(obj, JavaClassWrapper::singleton->Integer_integerValue);
			return true;

		} break;
		case ARG_TYPE_LONG | ARG_NUMBER_CLASS_BIT: {
			var = (int64_t)env->CallLongMethod(obj, JavaClassWrapper::singleton->Long_longValue);
			return true;

		} break;
		case ARG_TYPE_FLOAT | ARG_NUMBER_CLASS_BIT: {
			var = env->CallFloatMethod(obj, JavaClassWrapper::singleton->Float_floatValue);
			return true;

		} break;
		case ARG_TYPE_DOUBLE | ARG_NUMBER_CLASS_BIT: {
			var = env->CallDoubleMethod(obj, JavaClassWrapper::singleton->Double_doubleValue);
			return true;
		} break;
		case ARG_TYPE_STRING: {
			var = jstring_to_string((jstring)obj, env);
			return true;
		} break;
		case ARG_TYPE_CHARSEQUENCE: {
			var = charsequence_to_string(env, obj);
			return true;
		} break;
		case ARG_TYPE_CALLABLE: {
			var = jcallable_to_callable(env, obj);
			return true;
		} break;
		case ARG_TYPE_CLASS: {
			jclass java_class = env->GetObjectClass(obj);
			Ref<JavaClass> java_class_wrapped = JavaClassWrapper::singleton->wrap_jclass(java_class);
			env->DeleteLocalRef(java_class);

			if (java_class_wrapped.is_valid()) {
				String cn = java_class_wrapped->get_java_class_name();
				if (cn == "org.orblitengine.orblit.Dictionary") {
					var = _jobject_to_variant(env, obj);
				} else {
					Ref<JavaObject> ret = Ref<JavaObject>(heap_new(JavaObject(java_class_wrapped, obj)));
					var = ret;
				}
				return true;
			}

			return false;
		} break;
		case ARG_ARRAY_BIT | ARG_TYPE_VOID: {
			var = Array(); // ?
			return true;
		} break;
		case ARG_ARRAY_BIT | ARG_TYPE_BOOLEAN: {
			Array ret;
			jobjectArray arr = (jobjectArray)obj;

			int count = env->GetArrayLength(arr);
			ret.resize(count);

			for (int i = 0; i < count; i++) {
				jboolean val;
				env->GetBooleanArrayRegion((jbooleanArray)arr, i, 1, &val);
				ret[i] = (bool)val;
			}

			var = ret;
			return true;

		} break;
		case ARG_ARRAY_BIT | ARG_TYPE_BYTE: {
			PackedByteArray ret;
			jobjectArray arr = (jobjectArray)obj;

			int count = env->GetArrayLength(arr);
			ret.resize(count);
			env->GetByteArrayRegion((jbyteArray)arr, 0, count, (int8_t *)ret.ptrw());

			var = ret;
			return true;
		} break;
		case ARG_ARRAY_BIT | ARG_TYPE_CHAR: {
			PackedByteArray ret;
			jobjectArray arr = (jobjectArray)obj;

			int count = env->GetArrayLength(arr);
			// Char arrays are UTF-16 encoded, so it's double the length.
			ret.resize(count * 2);
			env->GetCharArrayRegion((jcharArray)arr, 0, count, (jchar *)ret.ptrw());

			var = ret;
			return true;
		} break;
		case ARG_ARRAY_BIT | ARG_TYPE_SHORT: {
			PackedInt32Array ret;
			jobjectArray arr = (jobjectArray)obj;

			int count = env->GetArrayLength(arr);
			ret.resize(count);

			int32_t *ptr = ret.ptrw();
			for (int i = 0; i < count; i++) {
				jshort val;
				env->GetShortArrayRegion((jshortArray)arr, i, 1, &val);
				ptr[i] = val;
			}

			var = ret;
			return true;
		} break;
		case ARG_ARRAY_BIT | ARG_TYPE_INT: {
			PackedInt32Array ret;
			jobjectArray arr = (jobjectArray)obj;

			int count = env->GetArrayLength(arr);
			ret.resize(count);
			env->GetIntArrayRegion((jintArray)arr, 0, count, ret.ptrw());

			var = ret;
			return true;
		} break;
		case ARG_ARRAY_BIT | ARG_TYPE_LONG: {
			PackedInt64Array ret;
			jobjectArray arr = (jobjectArray)obj;

			int count = env->GetArrayLength(arr);
			ret.resize(count);
			env->GetLongArrayRegion((jlongArray)arr, 0, count, ret.ptrw());

			var = ret;
			return true;
		} break;
		case ARG_ARRAY_BIT | ARG_TYPE_FLOAT: {
			PackedFloat32Array ret;
			jobjectArray arr = (jobjectArray)obj;

			int count = env->GetArrayLength(arr);
			ret.resize(count);
			env->GetFloatArrayRegion((jfloatArray)arr, 0, count, ret.ptrw());

			var = ret;
			return true;
		} break;
		case ARG_ARRAY_BIT | ARG_TYPE_DOUBLE: {
			PackedFloat64Array ret;
			jobjectArray arr = (jobjectArray)obj;

			int count = env->GetArrayLength(arr);
			ret.resize(count);
			env->GetDoubleArrayRegion((jdoubleArray)arr, 0, count, ret.ptrw());

			var = ret;
			return true;
		} break;
		case ARG_NUMBER_CLASS_BIT | ARG_ARRAY_BIT | ARG_TYPE_BOOLEAN: {
			Array ret;
			jobjectArray arr = (jobjectArray)obj;

			int count = env->GetArrayLength(arr);
			ret.resize(count);

			for (int i = 0; i < count; i++) {
				jobject o = env->GetObjectArrayElement(arr, i);
				if (o) {
					bool val = env->CallBooleanMethod(o, JavaClassWrapper::singleton->Boolean_booleanValue);
					ret[i] = val;
				}
				env->DeleteLocalRef(o);
			}

			var = ret;
			return true;

		} break;
		case ARG_NUMBER_CLASS_BIT | ARG_ARRAY_BIT | ARG_TYPE_BYTE: {
			PackedByteArray ret;
			jobjectArray arr = (jobjectArray)obj;

			int count = env->GetArrayLength(arr);
			ret.resize(count);

			uint8_t *ptr = ret.ptrw();
			for (int i = 0; i < count; i++) {
				jobject o = env->GetObjectArrayElement(arr, i);
				if (!o) {
					ptr[i] = 0;
				} else {
					int val = env->CallByteMethod(o, JavaClassWrapper::singleton->Byte_byteValue);
					ptr[i] = (uint8_t)val;
				}
				env->DeleteLocalRef(o);
			}

			var = ret;
			return true;
		} break;
		case ARG_NUMBER_CLASS_BIT | ARG_ARRAY_BIT | ARG_TYPE_CHAR: {
			PackedByteArray ret;
			jobjectArray arr = (jobjectArray)obj;

			int count = env->GetArrayLength(arr);
			// Char arrays are UTF-16 encoded, so it's double the length.
			ret.resize(count * 2);

			jchar *ptr = (jchar *)ret.ptrw();
			for (int i = 0; i < count; i++) {
				jobject o = env->GetObjectArrayElement(arr, i);
				if (!o) {
					count = i;
					break;
				} else {
					int val = env->CallCharMethod(o, JavaClassWrapper::singleton->Character_characterValue);
					ptr[i] = (jchar)val;
				}
				env->DeleteLocalRef(o);
			}

			var = ret;
			return true;
		} break;
		case ARG_NUMBER_CLASS_BIT | ARG_ARRAY_BIT | ARG_TYPE_SHORT: {
			PackedInt32Array ret;
			jobjectArray arr = (jobjectArray)obj;

			int count = env->GetArrayLength(arr);
			ret.resize(count);

			int32_t *ptr = ret.ptrw();
			for (int i = 0; i < count; i++) {
				jobject o = env->GetObjectArrayElement(arr, i);
				if (!o) {
					ptr[i] = 0;
				} else {
					int val = env->CallShortMethod(o, JavaClassWrapper::singleton->Short_shortValue);
					ptr[i] = val;
				}
				env->DeleteLocalRef(o);
			}

			var = ret;
			return true;
		} break;
		case ARG_NUMBER_CLASS_BIT | ARG_ARRAY_BIT | ARG_TYPE_INT: {
			PackedInt32Array ret;
			jobjectArray arr = (jobjectArray)obj;

			int count = env->GetArrayLength(arr);
			ret.resize(count);

			int32_t *ptr = ret.ptrw();
			for (int i = 0; i < count; i++) {
				jobject o = env->GetObjectArrayElement(arr, i);
				if (!o) {
					ptr[i] = 0;
				} else {
					int val = env->CallIntMethod(o, JavaClassWrapper::singleton->Integer_integerValue);
					ptr[i] = val;
				}
				env->DeleteLocalRef(o);
			}

			var = ret;
			return true;
		} break;
		case ARG_NUMBER_CLASS_BIT | ARG_ARRAY_BIT | ARG_TYPE_LONG: {
			PackedInt64Array ret;
			jobjectArray arr = (jobjectArray)obj;

			int count = env->GetArrayLength(arr);
			ret.resize(count);

			int64_t *ptr = ret.ptrw();
			for (int i = 0; i < count; i++) {
				jobject o = env->GetObjectArrayElement(arr, i);
				if (!o) {
					ptr[i] = 0;
				} else {
					int64_t val = env->CallLongMethod(o, JavaClassWrapper::singleton->Long_longValue);
					ptr[i] = val;
				}
				env->DeleteLocalRef(o);
			}

			var = ret;
			return true;
		} break;
		case ARG_NUMBER_CLASS_BIT | ARG_ARRAY_BIT | ARG_TYPE_FLOAT: {
			PackedFloat32Array ret;
			jobjectArray arr = (jobjectArray)obj;

			int count = env->GetArrayLength(arr);
			ret.resize(count);

			float *ptr = ret.ptrw();
			for (int i = 0; i < count; i++) {
				jobject o = env->GetObjectArrayElement(arr, i);
				if (!o) {
					ptr[i] = 0.0;
				} else {
					float val = env->CallFloatMethod(o, JavaClassWrapper::singleton->Float_floatValue);
					ptr[i] = val;
				}
				env->DeleteLocalRef(o);
			}

			var = ret;
			return true;
		} break;
		case ARG_NUMBER_CLASS_BIT | ARG_ARRAY_BIT | ARG_TYPE_DOUBLE: {
			PackedFloat64Array ret;
			jobjectArray arr = (jobjectArray)obj;

			int count = env->GetArrayLength(arr);
			ret.resize(count);

			double *ptr = ret.ptrw();
			for (int i = 0; i < count; i++) {
				jobject o = env->GetObjectArrayElement(arr, i);
				if (!o) {
					ptr[i] = 0.0;
				} else {
					double val = env->CallDoubleMethod(o, JavaClassWrapper::singleton->Double_doubleValue);
					ptr[i] = val;
				}
				env->DeleteLocalRef(o);
			}

			var = ret;
			return true;
		} break;

		case ARG_ARRAY_BIT | ARG_TYPE_STRING: {
			PackedStringArray ret;
			jobjectArray arr = (jobjectArray)obj;

			int count = env->GetArrayLength(arr);
			ret.resize(count);

			String *ptr = ret.ptrw();
			for (int i = 0; i < count; i++) {
				jobject o = env->GetObjectArrayElement(arr, i);
				if (o) {
					String val = jstring_to_string((jstring)o, env);
					ptr[i] = val;
				}
				env->DeleteLocalRef(o);
			}

			var = ret;
			return true;
		} break;
		case ARG_ARRAY_BIT | ARG_TYPE_CHARSEQUENCE: {
			PackedStringArray ret;
			jobjectArray arr = (jobjectArray)obj;

			int count = env->GetArrayLength(arr);
			ret.resize(count);

			String *ptr = ret.ptrw();
			for (int i = 0; i < count; i++) {
				jobject o = env->GetObjectArrayElement(arr, i);
				if (o) {
					String val = charsequence_to_string(env, o);
					ptr[i] = val;
				}
				env->DeleteLocalRef(o);
			}

			var = ret;
			return true;
		} break;
		case ARG_ARRAY_BIT | ARG_TYPE_CALLABLE: {
			Array ret;
			jobjectArray jarr = (jobjectArray)obj;
			int count = env->GetArrayLength(jarr);
			ret.resize(count);
			for (int i = 0; i < count; i++) {
				jobject o = env->GetObjectArrayElement(jarr, i);
				if (o) {
					Callable callable = jcallable_to_callable(env, o);
					ret[i] = callable;
				}
				env->DeleteLocalRef(o);
			}

			var = ret;
			return true;
		} break;
		case ARG_ARRAY_BIT | ARG_TYPE_CLASS: {
			Array ret;
			jobjectArray jarr = (jobjectArray)obj;
			int count = env->GetArrayLength(jarr);
			ret.resize(count);
			for (int i = 0; i < count; i++) {
				jobject obj = env->GetObjectArrayElement(jarr, i);
				if (obj) {
					jclass java_class = env->GetObjectClass(obj);
					Ref<JavaClass> java_class_wrapped = JavaClassWrapper::singleton->wrap_jclass(java_class);
					env->DeleteLocalRef(java_class);

					if (java_class_wrapped.is_valid()) {
						String cn = java_class_wrapped->get_java_class_name();
						if (cn == "org.orblitengine.orblit.Dictionary") {
							ret[i] = _jobject_to_variant(env, obj);
						} else {
							Ref<JavaObject> java_obj_wrapped = Ref<JavaObject>(heap_new(JavaObject(java_class_wrapped, obj)));
							ret[i] = java_obj_wrapped;
						}
					}
				}
				env->DeleteLocalRef(obj);
			}

			var = ret;
			return true;
		} break;
	}

	return false;
}

bool JavaClassWrapper::_wrap_class_components(JNIEnv *in_env, const Ref<JavaClass> &in_java_class, jclass in_class, bool in_allow_non_public_methods_access) {
	RETURN_VALUE_IF_NULL(in_class, false);

	jobjectArray constructors = (jobjectArray)in_env->CallObjectMethod(in_class, Class_getConstructors);
	if (in_env->ExceptionCheck()) {
		in_env->ExceptionDescribe();
		in_env->ExceptionClear();
	}
	RETURN_VALUE_IF_NULL(constructors, false);

	jobjectArray methods = (jobjectArray)in_env->CallObjectMethod(in_class, Class_getDeclaredMethods);
	if (in_env->ExceptionCheck()) {
		in_env->ExceptionDescribe();
		in_env->ExceptionClear();
	}
	RETURN_VALUE_IF_NULL(methods, false);

	int constructor_count = in_env->GetArrayLength(constructors);
	int method_count = in_env->GetArrayLength(methods);

	int methods_and_constructors_count = method_count + constructor_count;
	for (int i = 0; i < methods_and_constructors_count; i++) {
		bool is_constructor = i < constructor_count;
		jobject obj = is_constructor
				? in_env->GetObjectArrayElement(constructors, i)
				: in_env->GetObjectArrayElement(methods, i - constructor_count);
		CONTINUE_IF(!obj);

		String str_method;
		if (is_constructor) {
			str_method = "<init>";
		} else {
			jstring name = (jstring)in_env->CallObjectMethod(obj, Method_getName);
			str_method = jstring_to_string(name, in_env);
			in_env->DeleteLocalRef(name);
		}

		jint mods = in_env->CallIntMethod(obj, is_constructor ? Constructor_getModifiers : Method_getModifiers);
		bool is_public = (mods & 0x0001) != 0; // java.lang.reflect.Modifier.PUBLIC

		if (!is_public && (is_constructor || !in_allow_non_public_methods_access)) {
			in_env->DeleteLocalRef(obj);
			continue; //not public bye
		}

		jobjectArray param_types = (jobjectArray)in_env->CallObjectMethod(obj, is_constructor ? Constructor_getParameterTypes : Method_getParameterTypes);
		int count = in_env->GetArrayLength(param_types);

		if (!in_java_class->methods.has(str_method)) {
			in_java_class->methods[str_method] = List<JavaClass::MethodInfo>();
		}

		JavaClass::MethodInfo mi;
		mi._public = is_public;
		mi._static = (mods & 0x8) != 0;
		mi._constructor = is_constructor;
		bool valid = true;
		String signature = "(";

		for (int j = 0; j < count; j++) {
			jobject obj2 = in_env->GetObjectArrayElement(param_types, j);
			String strsig;
			uint32_t sig = 0;
			if (!_get_type_sig(in_env, obj2, sig, strsig)) {
				valid = false;
				in_env->DeleteLocalRef(obj2);
				break;
			}
			signature += strsig;
			mi.param_types.push_back(sig);
			mi.param_sigs.push_back(strsig);
			in_env->DeleteLocalRef(obj2);
		}

		if (!valid) {
			print_line("Method can't be bound (unsupported arguments): " + in_java_class->java_class_name + "::" + str_method);
			in_env->DeleteLocalRef(obj);
			in_env->DeleteLocalRef(param_types);
			continue;
		}

		signature += ")";

		if (is_constructor) {
			signature += "V";
			mi.return_type = JavaClass::ARG_TYPE_CLASS;
		} else {
			jobject return_type = (jobject)in_env->CallObjectMethod(obj, Method_getReturnType);

			String strsig;
			uint32_t sig = 0;
			if (!_get_type_sig(in_env, return_type, sig, strsig)) {
				print_line("Method can't be bound (unsupported return type): " + in_java_class->java_class_name + "::" + str_method);
				in_env->DeleteLocalRef(obj);
				in_env->DeleteLocalRef(param_types);
				in_env->DeleteLocalRef(return_type);
				continue;
			}

			signature += strsig;
			mi.return_type = sig;

			in_env->DeleteLocalRef(return_type);
		}

		bool discard = false;

		for (List<JavaClass::MethodInfo>::Element *E = in_java_class->methods[str_method].front(); E; E = E->next()) {
			float new_likeliness = 0;
			float existing_likeliness = 0;

			if (E->get().param_types.size() != mi.param_types.size()) {
				continue;
			}
			bool this_valid = true;
			for (int j = 0; j < E->get().param_types.size(); j++) {
				Variant::Type _new;
				float new_l;
				Variant::Type existing;
				float existing_l;
				JavaClass::_convert_to_variant_type(E->get().param_types[j], existing, existing_l);
				JavaClass::_convert_to_variant_type(mi.param_types[j], _new, new_l);
				if (_new != existing) {
					this_valid = false;
					break;
				} else if ((_new == Variant::OBJECT || _new == Variant::ARRAY) && E->get().param_sigs[j] != mi.param_sigs[j]) {
					this_valid = false;
					break;
				}
				new_likeliness += new_l;
				existing_likeliness += existing_l;
			}

			if (!this_valid) {
				continue;
			}

			if (new_likeliness > existing_likeliness) {
				in_java_class->methods[str_method].erase(E);
				break;
			} else {
				discard = true;
			}
		}

		if (!discard) {
			if (mi._static) {
				mi.method = in_env->GetStaticMethodID(in_class, str_method.utf8().get_data(), signature.utf8().get_data());
			} else {
				mi.method = in_env->GetMethodID(in_class, str_method.utf8().get_data(), signature.utf8().get_data());
			}

			if (in_env->ExceptionCheck()) {
				// Exceptions may be thrown when trying to access hidden methods; write the exception to the logs and continue.
				in_env->ExceptionDescribe();
				in_env->ExceptionClear();
			} else if (mi.method) {
				in_java_class->methods[str_method].push_back(mi);
			}
		}

		in_env->DeleteLocalRef(obj);
		in_env->DeleteLocalRef(param_types);
	}

	in_env->DeleteLocalRef(constructors);
	in_env->DeleteLocalRef(methods);

	jobjectArray fields = (jobjectArray)in_env->CallObjectMethod(in_class, Class_getDeclaredFields);

	int count = in_env->GetArrayLength(fields);

	for (int i = 0; i < count; i++) {
		jobject obj = in_env->GetObjectArrayElement(fields, i);
		CONTINUE_IF(!obj);

		jstring name = (jstring)in_env->CallObjectMethod(obj, Field_getName);
		String str_field = jstring_to_string(name, in_env);
		in_env->DeleteLocalRef(name);
		int mods = in_env->CallIntMethod(obj, Field_getModifiers);
		if (mods & 0x1) { // public
			jobject field_type = (jobject)in_env->CallObjectMethod(obj, Field_getType);
			String strsig;
			uint32_t sig = 0;
			if (_get_type_sig(in_env, field_type, sig, strsig)) {
				JavaClass::FieldInfo field_info;
				field_info._static = mods & 0x8;
				field_info._final = mods & 0x10;
				field_info.field_type = sig;
				field_info.field_sig = strsig;
				if (field_info._static) {
					field_info.field = in_env->GetStaticFieldID(
							in_class,
							str_field.utf8().get_data(),
							strsig.utf8().get_data());
					if (field_info._final) {
						// The field value won't change, so we cache it.
						if (!JavaClass::_get_field_value(in_env, nullptr, in_class, field_info, field_info.constant_value)) {
							print_line("Unable to retrieve value for constant: " + in_java_class->java_class_name + "::" + str_field);
						}
					}
				} else {
					field_info.field = in_env->GetFieldID(
							in_class,
							str_field.utf8().get_data(),
							strsig.utf8().get_data());
				}
				if (in_env->ExceptionCheck()) {
					// Exceptions may be thrown when trying to access hidden fields; write the exception to the logs and continue.
					in_env->ExceptionDescribe();
					in_env->ExceptionClear();
				} else if (field_info.field) {
					in_java_class->fields[str_field] = field_info;
				}
			} else {
				print_line("Field can't be bound (unsupported field type): " + in_java_class->java_class_name + "::" + str_field);
			}

			in_env->DeleteLocalRef(field_type);
		}
		in_env->DeleteLocalRef(obj);
	}

	in_env->DeleteLocalRef(fields);
	return true;
}

Ref<JavaClass> JavaClassWrapper::_wrap(const String &in_class, bool in_allow_non_public_methods_access) {
	String class_name_dots = in_class.replace_char('/', '.');
	if (class_cache.has(class_name_dots)) {
		return class_cache[class_name_dots];
	}

	JNIEnv *env = get_jni_env();
	RETURN_VALUE_IF_NULL(env, Ref<JavaClass>());

	jclass bclass = jni_find_class(env, class_name_dots.replace_char('.', '/').utf8().get_data());
	RETURN_VALUE_IF_NULL_MSG(bclass, Ref<JavaClass>(), vformat("Java class '%s' not found.", in_class));

	Ref<JavaClass> java_class;
	java_class.instantiate();
	java_class->java_class_name = class_name_dots;
	Vector<String> class_name_parts = class_name_dots.split(".");
	java_class->java_constructor_name = class_name_parts[class_name_parts.size() - 1];
	java_class->_class = (jclass)env->NewGlobalRef(bclass);
	java_class->is_interface = env->CallBooleanMethod(bclass, Class_isInterface);

	bool class_components_configured;
	if (_is_proxy_class(env, bclass)) {
		// Proxy class components must be setup using the interfaces they implement.
		jobjectArray interfaces = (jobjectArray)env->CallObjectMethod(bclass, Class_getInterfaces);
		if (env->ExceptionCheck()) {
			env->ExceptionDescribe();
			env->ExceptionClear();
		}
		int interfaces_count = interfaces == nullptr ? 0 : env->GetArrayLength(interfaces);
		for (int i = 0; i < interfaces_count; i++) {
			jclass interface = (jclass)env->GetObjectArrayElement(interfaces, i);
			CONTINUE_IF(!interface);

			jstring j_interface_name = (jstring)env->CallObjectMethod(interface, Class_getName);
			String interface_name = jstring_to_string(j_interface_name, env);
			env->DeleteLocalRef(j_interface_name);
			if (!_wrap_class_components(env, java_class, interface, in_allow_non_public_methods_access)) {
				PRINT_ERROR(vformat("Unable to set up components for proxy class interface %s.", interface_name));
				continue;
			}

			class_components_configured = true;
		}
	} else {
		class_components_configured = _wrap_class_components(env, java_class, bclass, in_allow_non_public_methods_access);
	}
	env->DeleteLocalRef(bclass);

	if (!class_components_configured) {
		java_class.unref();
		return Ref<JavaClass>();
	}

	// Cache the initialized JavaClass instance.
	class_cache[class_name_dots] = java_class;

	return java_class;
}

Ref<JavaObject> JavaClassWrapper::create_sam_callback(const String &in_sam_interface, const Callable &in_callable) {
	JNIEnv *env = get_jni_env();
	RETURN_VALUE_IF_NULL(env, Ref<JavaObject>());
	RETURN_VALUE_IF_NULL(android_runtime_class, Ref<JavaObject>());
	RETURN_VALUE_IF_NULL(ARP_create_proxy_from_orblit_callable, Ref<JavaObject>());

	Ref<JavaClass> interface_class = wrap(in_sam_interface);
	if (interface_class.is_null()) {
		PRINT_ERROR(vformat("Invalid java class: %s.", in_sam_interface));
		return Ref<JavaObject>();
	}
	if (!interface_class->is_interface) {
		PRINT_ERROR(vformat("Java class %s must be an interface.", in_sam_interface));
		return Ref<JavaObject>();
	}

	if (interface_class->methods.size() != 1) {
		PRINT_ERROR(vformat("%s must be a Single Abstract Method (SAM) interface.", in_sam_interface));
		return Ref<JavaObject>();
	}

	jobject j_callable = callable_to_jcallable(env, in_callable);
	jstring j_interface = env->NewStringUTF(in_sam_interface.utf8().get_data());

	jobject proxy = env->CallStaticObjectMethod(android_runtime_class, ARP_create_proxy_from_orblit_callable, j_interface, j_callable);
	Ref<JavaObject> result = _jobject_to_variant(env, proxy);

	env->DeleteLocalRef(j_callable);
	env->DeleteLocalRef(j_interface);
	env->DeleteLocalRef(proxy);

	return result;
}

Ref<JavaObject> JavaClassWrapper::create_proxy(const Object *in_object, const PackedStringArray &in_interfaces) {
	RETURN_VALUE_IF_NULL(in_object, Ref<JavaObject>());
	RETURN_VALUE_IF(in_interfaces.is_empty(), Ref<JavaObject>());

	JNIEnv *env = get_jni_env();
	RETURN_VALUE_IF_NULL(env, Ref<JavaObject>());
	RETURN_VALUE_IF_NULL(android_runtime_class, Ref<JavaObject>());
	RETURN_VALUE_IF_NULL(ARP_create_proxy_from_orblit_callable, Ref<JavaObject>());

	for (const String &interface_name : in_interfaces) {
		Ref<JavaClass> interface_class = wrap(interface_name);
		if (interface_class.is_null()) {
			PRINT_ERROR(vformat("Invalid java class: %s.", interface_name));
			return Ref<JavaObject>();
		}

		if (!interface_class->is_interface) {
			PRINT_ERROR(vformat("Java class %s must be an interface.", interface_name));
			return Ref<JavaObject>();
		}
	}

	jlong object_id = in_object->get_instance_id();
	jobjectArray j_interfaces = env->NewObjectArray(in_interfaces.size(), jni_find_class(env, "java/lang/String"), nullptr);
	for (int i = 0; i < in_interfaces.size(); i++) {
		jstring j_interface = env->NewStringUTF(in_interfaces[i].utf8().get_data());
		env->SetObjectArrayElement(j_interfaces, i, j_interface);
		env->DeleteLocalRef(j_interface);
	}

	jobject proxy = env->CallStaticObjectMethod(android_runtime_class, ARP_create_proxy_from_orblit_object_id, object_id, j_interfaces);
	Ref<JavaObject> result = _jobject_to_variant(env, proxy);

	env->DeleteLocalRef(j_interfaces);
	env->DeleteLocalRef(proxy);

	return result;
}

Ref<JavaClass> JavaClassWrapper::wrap_jclass(jclass in_class, bool in_allow_non_public_methods_access) {
	JNIEnv *env = get_jni_env();
	RETURN_VALUE_IF_NULL(env, Ref<JavaClass>());

	jstring class_name = (jstring)env->CallObjectMethod(in_class, Class_getName);
	String class_name_string = jstring_to_string(class_name, env);
	env->DeleteLocalRef(class_name);

	return _wrap(class_name_string, in_allow_non_public_methods_access);
}

bool JavaClassWrapper::_is_proxy_class(JNIEnv *env, jclass in_class) {
	RETURN_VALUE_IF_NULL(proxy_class, false);
	RETURN_VALUE_IF_NULL(Proxy_isProxyClass, false);
	RETURN_VALUE_IF_NULL(env, false);

	return env->CallStaticBooleanMethod(proxy_class, Proxy_isProxyClass, in_class);
}

JavaClassWrapper *JavaClassWrapper::singleton = nullptr;

JavaClassWrapper::JavaClassWrapper() {
	singleton = this;

	JNIEnv *env = get_jni_env();
	RETURN_IF_NULL(env);

	proxy_class = jni_find_class(env, "java/lang/reflect/Proxy");
	if (proxy_class) {
		proxy_class = (jclass)env->NewGlobalRef(proxy_class);
		Proxy_isProxyClass = env->GetStaticMethodID(proxy_class, "isProxyClass", "(Ljava/lang/Class;)Z");
	}

	android_runtime_class = jni_find_class(env, "org/orblitengine/orblit/plugin/AndroidRuntimePlugin");
	if (android_runtime_class) {
		android_runtime_class = (jclass)env->NewGlobalRef(android_runtime_class);
		ARP_create_proxy_from_orblit_callable = env->GetStaticMethodID(android_runtime_class, "createProxyFromOrblitCallable", "(Ljava/lang/String;Lorg/orblitengine/orblit/variant/Callable;)Ljava/lang/Object;");
		ARP_create_proxy_from_orblit_object_id = env->GetStaticMethodID(android_runtime_class, "createProxyFromOrblitObjectID", "(J[Ljava/lang/String;)Ljava/lang/Object;");
	}

	jclass bclass = jni_find_class(env, "java/lang/Class");
	Class_getConstructors = env->GetMethodID(bclass, "getConstructors", "()[Ljava/lang/reflect/Constructor;");
	Class_getDeclaredMethods = env->GetMethodID(bclass, "getDeclaredMethods", "()[Ljava/lang/reflect/Method;");
	Class_getDeclaredFields = env->GetMethodID(bclass, "getDeclaredFields", "()[Ljava/lang/reflect/Field;");
	Class_getInterfaces = env->GetMethodID(bclass, "getInterfaces", "()[Ljava/lang/Class;");
	Class_getName = env->GetMethodID(bclass, "getName", "()Ljava/lang/String;");
	Class_getSuperclass = env->GetMethodID(bclass, "getSuperclass", "()Ljava/lang/Class;");
	Class_isInterface = env->GetMethodID(bclass, "isInterface", "()Z");
	env->DeleteLocalRef(bclass);

	bclass = jni_find_class(env, "java/lang/reflect/Constructor");
	Constructor_getParameterTypes = env->GetMethodID(bclass, "getParameterTypes", "()[Ljava/lang/Class;");
	Constructor_getModifiers = env->GetMethodID(bclass, "getModifiers", "()I");
	env->DeleteLocalRef(bclass);

	bclass = jni_find_class(env, "java/lang/reflect/Method");
	Method_getParameterTypes = env->GetMethodID(bclass, "getParameterTypes", "()[Ljava/lang/Class;");
	Method_getReturnType = env->GetMethodID(bclass, "getReturnType", "()Ljava/lang/Class;");
	Method_getName = env->GetMethodID(bclass, "getName", "()Ljava/lang/String;");
	Method_getModifiers = env->GetMethodID(bclass, "getModifiers", "()I");
	env->DeleteLocalRef(bclass);

	bclass = jni_find_class(env, "java/lang/reflect/Field");
	Field_getName = env->GetMethodID(bclass, "getName", "()Ljava/lang/String;");
	Field_getModifiers = env->GetMethodID(bclass, "getModifiers", "()I");
	Field_get = env->GetMethodID(bclass, "get", "(Ljava/lang/Object;)Ljava/lang/Object;");
	Field_getType = env->GetMethodID(bclass, "getType", "()Ljava/lang/Class;");
	env->DeleteLocalRef(bclass);

	bclass = jni_find_class(env, "java/lang/Boolean");
	Boolean_booleanValue = env->GetMethodID(bclass, "booleanValue", "()Z");
	env->DeleteLocalRef(bclass);

	bclass = jni_find_class(env, "java/lang/Byte");
	Byte_byteValue = env->GetMethodID(bclass, "byteValue", "()B");
	env->DeleteLocalRef(bclass);

	bclass = jni_find_class(env, "java/lang/Character");
	Character_characterValue = env->GetMethodID(bclass, "charValue", "()C");
	env->DeleteLocalRef(bclass);

	bclass = jni_find_class(env, "java/lang/Short");
	Short_shortValue = env->GetMethodID(bclass, "shortValue", "()S");
	env->DeleteLocalRef(bclass);

	bclass = jni_find_class(env, "java/lang/Integer");
	Integer_integerValue = env->GetMethodID(bclass, "intValue", "()I");
	env->DeleteLocalRef(bclass);

	bclass = jni_find_class(env, "java/lang/Long");
	Long_longValue = env->GetMethodID(bclass, "longValue", "()J");
	env->DeleteLocalRef(bclass);

	bclass = jni_find_class(env, "java/lang/Float");
	Float_floatValue = env->GetMethodID(bclass, "floatValue", "()F");
	env->DeleteLocalRef(bclass);

	bclass = jni_find_class(env, "java/lang/Double");
	Double_doubleValue = env->GetMethodID(bclass, "doubleValue", "()D");
	env->DeleteLocalRef(bclass);
}
