# Run-time loader for libdbus-1.so.3.
name dbus
soname libdbus-1.so.3
output platform/linuxbsd/dbus-so_wrap
include <plugins/linuxbsd_headers/dbus/dbus.h>
fn	void	dbus_error_init	 DBusError*
fn	void	dbus_error_free	 DBusError*
fn	void	dbus_set_error	 DBusError*,const char*,const char*,...
fn	void	dbus_set_error_const	 DBusError*,const char*,const char*
fn	void	dbus_move_error	 DBusError*, DBusError*
fn	dbus_bool_t	dbus_error_has_name	const DBusError*,const char*
fn	dbus_bool_t	dbus_error_is_set	const DBusError*
fn	dbus_bool_t	dbus_parse_address	const char*, DBusAddressEntry***, int*, DBusError*
fn	const char*	dbus_address_entry_get_value	 DBusAddressEntry*,const char*
fn	const char*	dbus_address_entry_get_method	 DBusAddressEntry*
fn	void	dbus_address_entries_free	 DBusAddressEntry**
fn	char*	dbus_address_escape_value	const char*
fn	char*	dbus_address_unescape_value	const char*, DBusError*
fn	void*	dbus_malloc	 size_t
fn	void*	dbus_malloc0	 size_t
fn	void*	dbus_realloc	 void*, size_t
fn	void	dbus_free	 void*
fn	void	dbus_free_string_array	 char**
fn	void	dbus_shutdown	 void
fn	DBusMessage*	dbus_message_new	 int
fn	DBusMessage*	dbus_message_new_method_call	const char*,const char*,const char*,const char*
fn	DBusMessage*	dbus_message_new_method_return	 DBusMessage*
fn	DBusMessage*	dbus_message_new_signal	const char*,const char*,const char*
fn	DBusMessage*	dbus_message_new_error	 DBusMessage*,const char*,const char*
fn	DBusMessage*	dbus_message_new_error_printf	 DBusMessage*,const char*,const char*,...
fn	DBusMessage*	dbus_message_copy	const DBusMessage*
fn	DBusMessage*	dbus_message_ref	 DBusMessage*
fn	void	dbus_message_unref	 DBusMessage*
fn	int	dbus_message_get_type	 DBusMessage*
fn	dbus_bool_t	dbus_message_set_path	 DBusMessage*,const char*
fn	const char*	dbus_message_get_path	 DBusMessage*
fn	dbus_bool_t	dbus_message_has_path	 DBusMessage*,const char*
fn	dbus_bool_t	dbus_message_set_interface	 DBusMessage*,const char*
fn	const char*	dbus_message_get_interface	 DBusMessage*
fn	dbus_bool_t	dbus_message_has_interface	 DBusMessage*,const char*
fn	dbus_bool_t	dbus_message_set_member	 DBusMessage*,const char*
fn	const char*	dbus_message_get_member	 DBusMessage*
fn	dbus_bool_t	dbus_message_has_member	 DBusMessage*,const char*
fn	dbus_bool_t	dbus_message_set_error_name	 DBusMessage*,const char*
fn	const char*	dbus_message_get_error_name	 DBusMessage*
fn	dbus_bool_t	dbus_message_set_destination	 DBusMessage*,const char*
fn	const char*	dbus_message_get_destination	 DBusMessage*
fn	dbus_bool_t	dbus_message_set_sender	 DBusMessage*,const char*
fn	const char*	dbus_message_get_sender	 DBusMessage*
fn	const char*	dbus_message_get_signature	 DBusMessage*
fn	void	dbus_message_set_no_reply	 DBusMessage*, dbus_bool_t
fn	dbus_bool_t	dbus_message_get_no_reply	 DBusMessage*
fn	dbus_bool_t	dbus_message_is_method_call	 DBusMessage*,const char*,const char*
fn	dbus_bool_t	dbus_message_is_signal	 DBusMessage*,const char*,const char*
fn	dbus_bool_t	dbus_message_is_error	 DBusMessage*,const char*
fn	dbus_bool_t	dbus_message_has_destination	 DBusMessage*,const char*
fn	dbus_bool_t	dbus_message_has_sender	 DBusMessage*,const char*
fn	dbus_bool_t	dbus_message_has_signature	 DBusMessage*,const char*
fn	dbus_uint32_t	dbus_message_get_serial	 DBusMessage*
fn	void	dbus_message_set_serial	 DBusMessage*, dbus_uint32_t
fn	dbus_bool_t	dbus_message_set_reply_serial	 DBusMessage*, dbus_uint32_t
fn	dbus_uint32_t	dbus_message_get_reply_serial	 DBusMessage*
fn	void	dbus_message_set_auto_start	 DBusMessage*, dbus_bool_t
fn	dbus_bool_t	dbus_message_get_auto_start	 DBusMessage*
fn	dbus_bool_t	dbus_message_get_path_decomposed	 DBusMessage*, char***
fn	dbus_bool_t	dbus_message_append_args	 DBusMessage*, int,...
fn	dbus_bool_t	dbus_message_append_args_valist	 DBusMessage*, int, va_list
fn	dbus_bool_t	dbus_message_get_args	 DBusMessage*, DBusError*, int,...
fn	dbus_bool_t	dbus_message_get_args_valist	 DBusMessage*, DBusError*, int, va_list
fn	dbus_bool_t	dbus_message_contains_unix_fds	 DBusMessage*
fn	void	dbus_message_iter_init_closed	 DBusMessageIter*
fn	dbus_bool_t	dbus_message_iter_init	 DBusMessage*, DBusMessageIter*
fn	dbus_bool_t	dbus_message_iter_has_next	 DBusMessageIter*
fn	dbus_bool_t	dbus_message_iter_next	 DBusMessageIter*
fn	char*	dbus_message_iter_get_signature	 DBusMessageIter*
fn	int	dbus_message_iter_get_arg_type	 DBusMessageIter*
fn	int	dbus_message_iter_get_element_type	 DBusMessageIter*
fn	void	dbus_message_iter_recurse	 DBusMessageIter*, DBusMessageIter*
fn	void	dbus_message_iter_get_basic	 DBusMessageIter*, void*
fn	int	dbus_message_iter_get_element_count	 DBusMessageIter*
fn	int	dbus_message_iter_get_array_len	 DBusMessageIter*
fn	void	dbus_message_iter_get_fixed_array	 DBusMessageIter*, void*, int*
fn	void	dbus_message_iter_init_append	 DBusMessage*, DBusMessageIter*
fn	dbus_bool_t	dbus_message_iter_append_basic	 DBusMessageIter*, int,const void*
fn	dbus_bool_t	dbus_message_iter_append_fixed_array	 DBusMessageIter*, int,const void*, int
fn	dbus_bool_t	dbus_message_iter_open_container	 DBusMessageIter*, int,const char*, DBusMessageIter*
fn	dbus_bool_t	dbus_message_iter_close_container	 DBusMessageIter*, DBusMessageIter*
fn	void	dbus_message_iter_abandon_container	 DBusMessageIter*, DBusMessageIter*
fn	void	dbus_message_iter_abandon_container_if_open	 DBusMessageIter*, DBusMessageIter*
fn	void	dbus_message_lock	 DBusMessage*
fn	dbus_bool_t	dbus_set_error_from_message	 DBusError*, DBusMessage*
fn	dbus_bool_t	dbus_message_allocate_data_slot	 dbus_int32_t*
fn	void	dbus_message_free_data_slot	 dbus_int32_t*
fn	dbus_bool_t	dbus_message_set_data	 DBusMessage*, dbus_int32_t, void*, DBusFreeFunction
fn	void*	dbus_message_get_data	 DBusMessage*, dbus_int32_t
fn	int	dbus_message_type_from_string	const char*
fn	const char*	dbus_message_type_to_string	 int
fn	dbus_bool_t	dbus_message_marshal	 DBusMessage*, char**, int*
fn	DBusMessage*	dbus_message_demarshal	const char*, int, DBusError*
fn	int	dbus_message_demarshal_bytes_needed	const char*, int
fn	void	dbus_message_set_allow_interactive_authorization	 DBusMessage*, dbus_bool_t
fn	dbus_bool_t	dbus_message_get_allow_interactive_authorization	 DBusMessage*
fn	DBusConnection*	dbus_connection_open	const char*, DBusError*
fn	DBusConnection*	dbus_connection_open_private	const char*, DBusError*
fn	DBusConnection*	dbus_connection_ref	 DBusConnection*
fn	void	dbus_connection_unref	 DBusConnection*
fn	void	dbus_connection_close	 DBusConnection*
fn	dbus_bool_t	dbus_connection_get_is_connected	 DBusConnection*
fn	dbus_bool_t	dbus_connection_get_is_authenticated	 DBusConnection*
fn	dbus_bool_t	dbus_connection_get_is_anonymous	 DBusConnection*
fn	char*	dbus_connection_get_server_id	 DBusConnection*
fn	dbus_bool_t	dbus_connection_can_send_type	 DBusConnection*, int
fn	void	dbus_connection_set_exit_on_disconnect	 DBusConnection*, dbus_bool_t
fn	void	dbus_connection_flush	 DBusConnection*
fn	dbus_bool_t	dbus_connection_read_write_dispatch	 DBusConnection*, int
fn	dbus_bool_t	dbus_connection_read_write	 DBusConnection*, int
fn	DBusMessage*	dbus_connection_borrow_message	 DBusConnection*
fn	void	dbus_connection_return_message	 DBusConnection*, DBusMessage*
fn	void	dbus_connection_steal_borrowed_message	 DBusConnection*, DBusMessage*
fn	DBusMessage*	dbus_connection_pop_message	 DBusConnection*
fn	DBusDispatchStatus	dbus_connection_get_dispatch_status	 DBusConnection*
fn	DBusDispatchStatus	dbus_connection_dispatch	 DBusConnection*
fn	dbus_bool_t	dbus_connection_has_messages_to_send	 DBusConnection*
fn	dbus_bool_t	dbus_connection_send	 DBusConnection*, DBusMessage*, dbus_uint32_t*
fn	dbus_bool_t	dbus_connection_send_with_reply	 DBusConnection*, DBusMessage*, DBusPendingCall**, int
fn	DBusMessage*	dbus_connection_send_with_reply_and_block	 DBusConnection*, DBusMessage*, int, DBusError*
fn	dbus_bool_t	dbus_connection_set_watch_functions	 DBusConnection*, DBusAddWatchFunction, DBusRemoveWatchFunction, DBusWatchToggledFunction, void*, DBusFreeFunction
fn	dbus_bool_t	dbus_connection_set_timeout_functions	 DBusConnection*, DBusAddTimeoutFunction, DBusRemoveTimeoutFunction, DBusTimeoutToggledFunction, void*, DBusFreeFunction
fn	void	dbus_connection_set_wakeup_main_function	 DBusConnection*, DBusWakeupMainFunction, void*, DBusFreeFunction
fn	void	dbus_connection_set_dispatch_status_function	 DBusConnection*, DBusDispatchStatusFunction, void*, DBusFreeFunction
fn	dbus_bool_t	dbus_connection_get_unix_user	 DBusConnection*, unsigned long*
fn	dbus_bool_t	dbus_connection_get_unix_process_id	 DBusConnection*, unsigned long*
fn	dbus_bool_t	dbus_connection_get_adt_audit_session_data	 DBusConnection*, void**, dbus_int32_t*
fn	void	dbus_connection_set_unix_user_function	 DBusConnection*, DBusAllowUnixUserFunction, void*, DBusFreeFunction
fn	dbus_bool_t	dbus_connection_get_windows_user	 DBusConnection*, char**
fn	void	dbus_connection_set_windows_user_function	 DBusConnection*, DBusAllowWindowsUserFunction, void*, DBusFreeFunction
fn	void	dbus_connection_set_allow_anonymous	 DBusConnection*, dbus_bool_t
fn	void	dbus_connection_set_route_peer_messages	 DBusConnection*, dbus_bool_t
fn	dbus_bool_t	dbus_connection_add_filter	 DBusConnection*, DBusHandleMessageFunction, void*, DBusFreeFunction
fn	void	dbus_connection_remove_filter	 DBusConnection*, DBusHandleMessageFunction, void*
fn	dbus_bool_t	dbus_connection_allocate_data_slot	 dbus_int32_t*
fn	void	dbus_connection_free_data_slot	 dbus_int32_t*
fn	dbus_bool_t	dbus_connection_set_data	 DBusConnection*, dbus_int32_t, void*, DBusFreeFunction
fn	void*	dbus_connection_get_data	 DBusConnection*, dbus_int32_t
fn	void	dbus_connection_set_change_sigpipe	 dbus_bool_t
fn	void	dbus_connection_set_max_message_size	 DBusConnection*, long
fn	long	dbus_connection_get_max_message_size	 DBusConnection*
fn	void	dbus_connection_set_max_received_size	 DBusConnection*, long
fn	long	dbus_connection_get_max_received_size	 DBusConnection*
fn	void	dbus_connection_set_max_message_unix_fds	 DBusConnection*, long
fn	long	dbus_connection_get_max_message_unix_fds	 DBusConnection*
fn	void	dbus_connection_set_max_received_unix_fds	 DBusConnection*, long
fn	long	dbus_connection_get_max_received_unix_fds	 DBusConnection*
fn	long	dbus_connection_get_outgoing_size	 DBusConnection*
fn	long	dbus_connection_get_outgoing_unix_fds	 DBusConnection*
fn	DBusPreallocatedSend*	dbus_connection_preallocate_send	 DBusConnection*
fn	void	dbus_connection_free_preallocated_send	 DBusConnection*, DBusPreallocatedSend*
fn	void	dbus_connection_send_preallocated	 DBusConnection*, DBusPreallocatedSend*, DBusMessage*, dbus_uint32_t*
fn	dbus_bool_t	dbus_connection_try_register_object_path	 DBusConnection*,const char*,const DBusObjectPathVTable*, void*, DBusError*
fn	dbus_bool_t	dbus_connection_register_object_path	 DBusConnection*,const char*,const DBusObjectPathVTable*, void*
fn	dbus_bool_t	dbus_connection_try_register_fallback	 DBusConnection*,const char*,const DBusObjectPathVTable*, void*, DBusError*
fn	dbus_bool_t	dbus_connection_register_fallback	 DBusConnection*,const char*,const DBusObjectPathVTable*, void*
fn	dbus_bool_t	dbus_connection_unregister_object_path	 DBusConnection*,const char*
fn	dbus_bool_t	dbus_connection_get_object_path_data	 DBusConnection*,const char*, void**
fn	dbus_bool_t	dbus_connection_list_registered	 DBusConnection*,const char*, char***
fn	dbus_bool_t	dbus_connection_get_unix_fd	 DBusConnection*, int*
fn	dbus_bool_t	dbus_connection_get_socket	 DBusConnection*, int*
fn	int	dbus_watch_get_fd	 DBusWatch*
fn	int	dbus_watch_get_unix_fd	 DBusWatch*
fn	int	dbus_watch_get_socket	 DBusWatch*
fn	unsigned int	dbus_watch_get_flags	 DBusWatch*
fn	void*	dbus_watch_get_data	 DBusWatch*
fn	void	dbus_watch_set_data	 DBusWatch*, void*, DBusFreeFunction
fn	dbus_bool_t	dbus_watch_handle	 DBusWatch*, unsigned int
fn	dbus_bool_t	dbus_watch_get_enabled	 DBusWatch*
fn	int	dbus_timeout_get_interval	 DBusTimeout*
fn	void*	dbus_timeout_get_data	 DBusTimeout*
fn	void	dbus_timeout_set_data	 DBusTimeout*, void*, DBusFreeFunction
fn	dbus_bool_t	dbus_timeout_handle	 DBusTimeout*
fn	dbus_bool_t	dbus_timeout_get_enabled	 DBusTimeout*
fn	DBusConnection*	dbus_bus_get	 DBusBusType, DBusError*
fn	DBusConnection*	dbus_bus_get_private	 DBusBusType, DBusError*
fn	dbus_bool_t	dbus_bus_register	 DBusConnection*, DBusError*
fn	dbus_bool_t	dbus_bus_set_unique_name	 DBusConnection*,const char*
fn	const char*	dbus_bus_get_unique_name	 DBusConnection*
fn	unsigned long	dbus_bus_get_unix_user	 DBusConnection*,const char*, DBusError*
fn	char*	dbus_bus_get_id	 DBusConnection*, DBusError*
fn	int	dbus_bus_request_name	 DBusConnection*,const char*, unsigned int, DBusError*
fn	int	dbus_bus_release_name	 DBusConnection*,const char*, DBusError*
fn	dbus_bool_t	dbus_bus_name_has_owner	 DBusConnection*,const char*, DBusError*
fn	dbus_bool_t	dbus_bus_start_service_by_name	 DBusConnection*,const char*, dbus_uint32_t, dbus_uint32_t*, DBusError*
fn	void	dbus_bus_add_match	 DBusConnection*,const char*, DBusError*
fn	void	dbus_bus_remove_match	 DBusConnection*,const char*, DBusError*
fn	char*	dbus_get_local_machine_id	 void
fn	void	dbus_get_version	 int*, int*, int*
fn	dbus_bool_t	dbus_setenv	const char*,const char*
fn	char*	dbus_try_get_local_machine_id	 DBusError*
fn	DBusPendingCall*	dbus_pending_call_ref	 DBusPendingCall*
fn	void	dbus_pending_call_unref	 DBusPendingCall*
fn	dbus_bool_t	dbus_pending_call_set_notify	 DBusPendingCall*, DBusPendingCallNotifyFunction, void*, DBusFreeFunction
fn	void	dbus_pending_call_cancel	 DBusPendingCall*
fn	dbus_bool_t	dbus_pending_call_get_completed	 DBusPendingCall*
fn	DBusMessage*	dbus_pending_call_steal_reply	 DBusPendingCall*
fn	void	dbus_pending_call_block	 DBusPendingCall*
fn	dbus_bool_t	dbus_pending_call_allocate_data_slot	 dbus_int32_t*
fn	void	dbus_pending_call_free_data_slot	 dbus_int32_t*
fn	dbus_bool_t	dbus_pending_call_set_data	 DBusPendingCall*, dbus_int32_t, void*, DBusFreeFunction
fn	void*	dbus_pending_call_get_data	 DBusPendingCall*, dbus_int32_t
fn	DBusServer*	dbus_server_listen	const char*, DBusError*
fn	DBusServer*	dbus_server_ref	 DBusServer*
fn	void	dbus_server_unref	 DBusServer*
fn	void	dbus_server_disconnect	 DBusServer*
fn	dbus_bool_t	dbus_server_get_is_connected	 DBusServer*
fn	char*	dbus_server_get_address	 DBusServer*
fn	char*	dbus_server_get_id	 DBusServer*
fn	void	dbus_server_set_new_connection_function	 DBusServer*, DBusNewConnectionFunction, void*, DBusFreeFunction
fn	dbus_bool_t	dbus_server_set_watch_functions	 DBusServer*, DBusAddWatchFunction, DBusRemoveWatchFunction, DBusWatchToggledFunction, void*, DBusFreeFunction
fn	dbus_bool_t	dbus_server_set_timeout_functions	 DBusServer*, DBusAddTimeoutFunction, DBusRemoveTimeoutFunction, DBusTimeoutToggledFunction, void*, DBusFreeFunction
fn	dbus_bool_t	dbus_server_set_auth_mechanisms	 DBusServer*,const char**
fn	dbus_bool_t	dbus_server_allocate_data_slot	 dbus_int32_t*
fn	void	dbus_server_free_data_slot	 dbus_int32_t*
fn	dbus_bool_t	dbus_server_set_data	 DBusServer*, int, void*, DBusFreeFunction
fn	void*	dbus_server_get_data	 DBusServer*, int
fn	void	dbus_signature_iter_init	 DBusSignatureIter*,const char*
fn	int	dbus_signature_iter_get_current_type	const DBusSignatureIter*
fn	char*	dbus_signature_iter_get_signature	const DBusSignatureIter*
fn	int	dbus_signature_iter_get_element_type	const DBusSignatureIter*
fn	dbus_bool_t	dbus_signature_iter_next	 DBusSignatureIter*
fn	void	dbus_signature_iter_recurse	const DBusSignatureIter*, DBusSignatureIter*
fn	dbus_bool_t	dbus_signature_validate	const char*, DBusError*
fn	dbus_bool_t	dbus_signature_validate_single	const char*, DBusError*
fn	dbus_bool_t	dbus_type_is_valid	 int
fn	dbus_bool_t	dbus_type_is_basic	 int
fn	dbus_bool_t	dbus_type_is_container	 int
fn	dbus_bool_t	dbus_type_is_fixed	 int
fn	dbus_bool_t	dbus_validate_path	const char*, DBusError*
fn	dbus_bool_t	dbus_validate_interface	const char*, DBusError*
fn	dbus_bool_t	dbus_validate_member	const char*, DBusError*
fn	dbus_bool_t	dbus_validate_error_name	const char*, DBusError*
fn	dbus_bool_t	dbus_validate_bus_name	const char*, DBusError*
fn	dbus_bool_t	dbus_validate_utf8	const char*, DBusError*
fn	dbus_bool_t	dbus_threads_init	const DBusThreadFunctions*
fn	dbus_bool_t	dbus_threads_init_default	 void
