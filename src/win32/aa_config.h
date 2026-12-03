// Windows client configuration header

#ifndef CONFIG_H_INCLUDED
#define CONFIG_H_INCLUDED

// include common Windows header
#include "config_common.h"

// we're using SDL_Mixer
#define HAVE_LIBSDL_MIXER 1

// winlibs FTGL is up to date (2.1.3_rc5)
#define HAVE_FTGL_H

// defines for data directories in Windows
#ifndef DEBUG
// custom client: the broadcast build keeps its own settings folder, so observer
// key binds and broadcast settings never touch the settings of the playing client
#define USER_DATA_DIR  "${APPDATA}/Armagetron Broadcast"
#define SCREENSHOT_DIR "${MYPICTURES}/Armagetron Broadcast"
#undef LEGACY_USER_DATA_DIR
#define LEGACY_USER_DATA_DIR "${APPDATA}/Armagetron Broadcast"
#else
#define USER_DATA_DIR  "."
#endif

#endif
