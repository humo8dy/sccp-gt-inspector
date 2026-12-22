// win32_common.hpp
//
// Shared Win32 header setup for the native GUI: Unicode build, a trimmed windows.h,
// and the minimum Windows version the GUI targets (Windows 10). Included first by
// every file under src/win32.

#ifndef SCCP_GT_INSPECTOR_WIN32_COMMON_HPP
#define SCCP_GT_INSPECTOR_WIN32_COMMON_HPP

#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WINVER
#define WINVER 0x0A00
#endif
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#endif

#include <windows.h>
#include <commctrl.h>
#include <commdlg.h>

#endif  // SCCP_GT_INSPECTOR_WIN32_COMMON_HPP
