// SPDX-License-Identifier: GPL-2.0-or-later
// Win32 menu, clipboard and setup dialog for the Windows ARM64 host.
// Kept apart from the guest headers: windows.h renames HWND and the GDI calls.
#pragma once
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

enum
{
    NEO98_WIN_RESTART = 1,
    NEO98_WIN_PAUSE,
    NEO98_WIN_SEAMLESS,
    NEO98_WIN_CLIP_TO_GUEST,
    NEO98_WIN_CLIP_FROM_GUEST,
    NEO98_WIN_SETUP,
    NEO98_WIN_QUIT,
    NEO98_WIN_SAVE_STATE,
    NEO98_WIN_LOAD_STATE,
    NEO98_WIN_FULLSCREEN,
    NEO98_WIN_MATCH_WINDOW,
    NEO98_WIN_DRIVE_D,
    NEO98_WIN_CD_IMAGE,
    NEO98_WIN_CD_FOLDER,
    NEO98_WIN_CD_EJECT,
    NEO98_WIN_COPY_FILE,
    NEO98_WIN_COPY_FOLDER,
    NEO98_WIN_OPEN_DRIVE_C,
    NEO98_WIN_OPEN_CRASH_REPORTS,
    NEO98_WIN_MIDI_SOUNDFONT,
    NEO98_WIN_MIDI_BUILTIN,
    NEO98_WIN_MOUSE_RELEASE,
    NEO98_WIN_AUDIO_OUT_BASE = 1000,
    NEO98_WIN_AUDIO_IN_BASE = 1100
};

void neo98_win_install_menu(void *sdl_window);
void neo98_win_set_menu_checks(void *sdl_window, int paused, int seamless, int fullscreen);
void neo98_win_set_audio_devices(const char *output_name, const char *input_name);
int neo98_win_take_command(void);
void neo98_win_setup_assistant(void);
// Asks for the ISO and the product key. The key stays in `key` only.
int neo98_win_setup_dialog(char *iso, unsigned iso_capacity, char *key, unsigned key_capacity);
// Runs setup with the key on the child's standard input. The key is not an argument.
int neo98_win_run_setup(const char *iso, const char *key);
// Folder or CD image chosen in the host menu. The path is UTF-8.
int neo98_win_pick_folder(void *sdl_window, char *path, unsigned capacity);
int neo98_win_pick_file(void *sdl_window, char *path, unsigned capacity);
int neo98_win_pick_files(void *sdl_window, char *paths, unsigned capacity);
int neo98_win_pick_cd(void *sdl_window, char *path, unsigned capacity);
int neo98_win_pick_soundfont(void *sdl_window, char *path, unsigned capacity);
int neo98_win_open_folder(const char *path);
int neo98_win_clipboard_get(uint16_t **units, unsigned *count);
void neo98_win_clipboard_set(const uint16_t *units, unsigned count);
void neo98_win_set_drive_c(const char *drive_c);
int neo98_win_clipboard_files(char **list, unsigned *bytes);
int neo98_win_clipboard_get_files_wide(wchar_t **list, unsigned *chars);
int neo98_win_clipboard_image(unsigned char **dib, unsigned *bytes);
void neo98_win_clipboard_put_guest(const uint16_t *units, unsigned count, const char *files,
                                   const unsigned char *dib, unsigned dib_bytes);
void neo98_win_clipboard_put_guest_wide(const uint16_t *units, unsigned count, const wchar_t *files_w,
                                        const unsigned char *dib, unsigned dib_bytes);
unsigned neo98_win_clipboard_kinds(void);
// Starts this host again as the game machine, optionally loading a state.
int neo98_win_relaunch_game(const char *folder, const char *drive_c, const char *state);
// Starts this host again with the same command line. The product key is never an argument.
int neo98_win_relaunch_self(const char *extra);

#ifdef __cplusplus
}
#endif
