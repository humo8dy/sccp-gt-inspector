// win32_text.hpp
//
// Text, file and clipboard helpers for the native Win32 GUI. The core library works
// in UTF-8 std::string; Win32 controls use UTF-16 std::wstring. Conversions happen
// here, at the boundary, and nowhere else.

#ifndef SCCP_GT_INSPECTOR_WIN32_TEXT_HPP
#define SCCP_GT_INSPECTOR_WIN32_TEXT_HPP

#include "win32_common.hpp"

#include <cstddef>
#include <string>

namespace winui {

// UTF-8 to UTF-16. Invalid byte sequences become U+FFFD instead of failing.
std::wstring utf8_to_wide(const std::string& text);

// UTF-16 to UTF-8.
std::string wide_to_utf8(const std::wstring& text);

// Edit controls and static text expect CRLF line breaks. Converts LF and CRLF to CRLF.
std::wstring to_edit_text(const std::wstring& text);

// Last path component, for status messages ("C:\\data\\dump.txt" -> "dump.txt").
std::wstring file_name_part(const std::wstring& path);

// Current text of any window or control, without a fixed-size buffer.
std::wstring window_text(HWND hwnd);

// FormatMessageW text for a Win32 error code, as UTF-8, without trailing newlines.
std::string last_error_text(DWORD code);

// Reads a text file of at most max_bytes. Accepts UTF-8 (with or without BOM) and
// UTF-16 LE (with BOM). On failure, *err holds a message and the result is false.
bool read_text_file(const std::wstring& path, std::size_t max_bytes, std::wstring* out, std::string* err);

// Writes raw bytes, creating or replacing the file.
bool write_bytes_file(const std::wstring& path, const std::string& data, std::string* err);

// Copies Unicode text to the clipboard. The clipboard owns the memory on success.
bool set_clipboard_text(HWND owner, const std::wstring& text, std::string* err);

}  // namespace winui

#endif  // SCCP_GT_INSPECTOR_WIN32_TEXT_HPP
