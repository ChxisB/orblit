# Run-time loader for libspeechd.so.2.
name speechd
soname libspeechd.so.2
output platform/linuxbsd/speechd-so_wrap
include <plugins/linuxbsd_headers/speechd/libspeechd.h>
fn	void	SPDConnectionAddress__free	 SPDConnectionAddress*
fn	SPDConnectionAddress*	spd_get_default_address	 char**
fn	SPDConnection*	spd_open	const char*,const char*,const char*, SPDConnectionMode
fn	SPDConnection*	spd_open2	const char*,const char*,const char*, SPDConnectionMode, SPDConnectionAddress*, int, char**
fn	void	spd_close	 SPDConnection*
fn	int	spd_say	 SPDConnection*, SPDPriority,const char*
fn	int	spd_sayf	 SPDConnection*, SPDPriority,const char*,...
fn	int	spd_stop	 SPDConnection*
fn	int	spd_stop_all	 SPDConnection*
fn	int	spd_stop_uid	 SPDConnection*, int
fn	int	spd_cancel	 SPDConnection*
fn	int	spd_cancel_all	 SPDConnection*
fn	int	spd_cancel_uid	 SPDConnection*, int
fn	int	spd_pause	 SPDConnection*
fn	int	spd_pause_all	 SPDConnection*
fn	int	spd_pause_uid	 SPDConnection*, int
fn	int	spd_resume	 SPDConnection*
fn	int	spd_resume_all	 SPDConnection*
fn	int	spd_resume_uid	 SPDConnection*, int
fn	int	spd_key	 SPDConnection*, SPDPriority,const char*
fn	int	spd_char	 SPDConnection*, SPDPriority,const char*
fn	int	spd_wchar	 SPDConnection*, SPDPriority, wchar_t
fn	int	spd_sound_icon	 SPDConnection*, SPDPriority,const char*
fn	int	spd_set_voice_type	 SPDConnection*, SPDVoiceType
fn	int	spd_set_voice_type_all	 SPDConnection*, SPDVoiceType
fn	int	spd_set_voice_type_uid	 SPDConnection*, SPDVoiceType, unsigned int
fn	SPDVoiceType	spd_get_voice_type	 SPDConnection*
fn	int	spd_set_synthesis_voice	 SPDConnection*,const char*
fn	int	spd_set_synthesis_voice_all	 SPDConnection*,const char*
fn	int	spd_set_synthesis_voice_uid	 SPDConnection*,const char*, unsigned int
fn	int	spd_set_data_mode	 SPDConnection*, SPDDataMode
fn	int	spd_set_notification_on	 SPDConnection*, SPDNotification
fn	int	spd_set_notification_off	 SPDConnection*, SPDNotification
fn	int	spd_set_notification	 SPDConnection*, SPDNotification,const char*
fn	int	spd_set_voice_rate	 SPDConnection*, signed int
fn	int	spd_set_voice_rate_all	 SPDConnection*, signed int
fn	int	spd_set_voice_rate_uid	 SPDConnection*, signed int, unsigned int
fn	int	spd_get_voice_rate	 SPDConnection*
fn	int	spd_set_voice_pitch	 SPDConnection*, signed int
fn	int	spd_set_voice_pitch_all	 SPDConnection*, signed int
fn	int	spd_set_voice_pitch_uid	 SPDConnection*, signed int, unsigned int
fn	int	spd_get_voice_pitch	 SPDConnection*
fn	int	spd_set_volume	 SPDConnection*, signed int
fn	int	spd_set_volume_all	 SPDConnection*, signed int
fn	int	spd_set_volume_uid	 SPDConnection*, signed int, unsigned int
fn	int	spd_get_volume	 SPDConnection*
fn	int	spd_set_punctuation	 SPDConnection*, SPDPunctuation
fn	int	spd_set_punctuation_all	 SPDConnection*, SPDPunctuation
fn	int	spd_set_punctuation_uid	 SPDConnection*, SPDPunctuation, unsigned int
fn	int	spd_set_capital_letters	 SPDConnection*, SPDCapitalLetters
fn	int	spd_set_capital_letters_all	 SPDConnection*, SPDCapitalLetters
fn	int	spd_set_capital_letters_uid	 SPDConnection*, SPDCapitalLetters, unsigned int
fn	int	spd_set_spelling	 SPDConnection*, SPDSpelling
fn	int	spd_set_spelling_all	 SPDConnection*, SPDSpelling
fn	int	spd_set_spelling_uid	 SPDConnection*, SPDSpelling, unsigned int
fn	int	spd_set_language	 SPDConnection*,const char*
fn	int	spd_set_language_all	 SPDConnection*,const char*
fn	int	spd_set_language_uid	 SPDConnection*,const char*, unsigned int
fn	char*	spd_get_language	 SPDConnection*
fn	int	spd_set_output_module	 SPDConnection*,const char*
fn	int	spd_set_output_module_all	 SPDConnection*,const char*
fn	int	spd_set_output_module_uid	 SPDConnection*,const char*, unsigned int
fn	int	spd_get_message_list_fd	 SPDConnection*, int, int*, char**
fn	char**	spd_list_modules	 SPDConnection*
fn	void	free_spd_modules	 char**
fn	char*	spd_get_output_module	 SPDConnection*
fn	char**	spd_list_voices	 SPDConnection*
fn	SPDVoice**	spd_list_synthesis_voices	 SPDConnection*
fn	void	free_spd_voices	 SPDVoice**
fn	char**	spd_execute_command_with_list_reply	 SPDConnection*, char*
fn	int	spd_execute_command	 SPDConnection*, char*
fn	int	spd_execute_command_with_reply	 SPDConnection*, char*, char**
fn	int	spd_execute_command_wo_mutex	 SPDConnection*, char*
fn	char*	spd_send_data	 SPDConnection*,const char*, int
fn	char*	spd_send_data_wo_mutex	 SPDConnection*,const char*, int
