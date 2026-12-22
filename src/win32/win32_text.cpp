// win32_text.cpp
//
// Implementation of the text, file and clipboard helpers. Handles are released by
// RAII guards on every path, including error paths.

#include "win32_text.hpp"

#include <algorithm>
#include <cstring>
#include <vector>

namespace winui {

namespace {

constexpr std::size_t kIoChunkBytes = 1u << 20;

// Closes a file handle when it goes out of scope.
class FileHandle {
public:
    explicit FileHandle(HANDLE handle) : handle_(handle) {}
    ~FileHandle() {
        if (valid()) {
            CloseHandle(handle_);
        }
    }
    FileHandle(const FileHandle&) = delete;
    FileHandle& operator=(const FileHandle&) = delete;

    bool valid() const { return handle_ != INVALID_HANDLE_VALUE && handle_ != nullptr; }
    HANDLE get() const { return handle_; }

private:
    HANDLE handle_;
};

// Opens the clipboard for the lifetime of the object and closes it afterwards.
class ClipboardOpener {
public:
    explicit ClipboardOpener(HWND owner) : opened_(OpenClipboard(owner) != FALSE) {}
    ~ClipboardOpener() {
        if (opened_) {
            CloseClipboard();
        }
    }
    ClipboardOpener(const ClipboardOpener&) = delete;
    ClipboardOpener& operator=(const ClipboardOpener&) = delete;

    bool opened() const { return opened_; }

private:
    bool opened_;
};

// Decodes file bytes into text: UTF-16 LE with BOM, UTF-8 with or without BOM.
std::wstring decode_file_bytes(const std::string& bytes) {
    if (bytes.size() >= 2 && static_cast<unsigned char>(bytes[0]) == 0xFF &&
        static_cast<unsigned char>(bytes[1]) == 0xFE) {
        const std::size_t units = (bytes.size() - 2) / sizeof(wchar_t);
        std::wstring text(units, L'\0');
        if (units > 0) {
            std::memcpy(&text[0], bytes.data() + 2, units * sizeof(wchar_t));
        }
        return text;
    }
    std::size_t start = 0;
    if (bytes.size() >= 3 && static_cast<unsigned char>(bytes[0]) == 0xEF &&
        static_cast<unsigned char>(bytes[1]) == 0xBB && static_cast<unsigned char>(bytes[2]) == 0xBF) {
        start = 3;
    }
    return utf8_to_wide(bytes.substr(start));
}

}  // namespace

std::wstring utf8_to_wide(const std::string& text) {
    if (text.empty()) {
        return std::wstring();
    }
    const int needed = MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0);
    if (needed <= 0) {
        return std::wstring();
    }
    std::wstring wide(static_cast<std::size_t>(needed), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), &wide[0], needed);
    return wide;
}

std::string wide_to_utf8(const std::wstring& text) {
    if (text.empty()) {
        return std::string();
    }
    const int needed = WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0,
                                           nullptr, nullptr);
    if (needed <= 0) {
        return std::string();
    }
    std::string utf8(static_cast<std::size_t>(needed), '\0');
    WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), &utf8[0], needed, nullptr,
                        nullptr);
    return utf8;
}

std::wstring to_edit_text(const std::wstring& text) {
    std::wstring out;
    out.reserve(text.size() + text.size() / 16);
    for (wchar_t c : text) {
        if (c == L'\r') {
            continue;
        }
        if (c == L'\n') {
            out += L"\r\n";
        } else {
            out.push_back(c);
        }
    }
    return out;
}

std::wstring file_name_part(const std::wstring& path) {
    const std::size_t pos = path.find_last_of(L"\\/");
    return (pos == std::wstring::npos) ? path : path.substr(pos + 1);
}

std::wstring window_text(HWND hwnd) {
    const int length = GetWindowTextLengthW(hwnd);
    if (length <= 0) {
        return std::wstring();
    }
    std::vector<wchar_t> buffer(static_cast<std::size_t>(length) + 1, L'\0');
    const int copied = GetWindowTextW(hwnd, buffer.data(), length + 1);
    return std::wstring(buffer.data(), static_cast<std::size_t>(std::max(0, copied)));
}

std::string last_error_text(DWORD code) {
    LPWSTR buffer = nullptr;
    const DWORD length = FormatMessageW(FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM |
                                            FORMAT_MESSAGE_IGNORE_INSERTS,
                                        nullptr, code, MAKELANGID(LANG_NEUTRAL, SUBLANG_DEFAULT),
                                        reinterpret_cast<LPWSTR>(&buffer), 0, nullptr);
    std::string text;
    if (length > 0 && buffer != nullptr) {
        text = wide_to_utf8(std::wstring(buffer, length));
    } else {
        text = "Windows error " + std::to_string(static_cast<unsigned long>(code));
    }
    if (buffer != nullptr) {
        LocalFree(buffer);
    }
    while (!text.empty() && (text.back() == '\r' || text.back() == '\n' || text.back() == ' ' ||
                             text.back() == '.')) {
        text.pop_back();
    }
    return text;
}

bool read_text_file(const std::wstring& path, std::size_t max_bytes, std::wstring* out, std::string* err) {
    if (out == nullptr) {
        return false;
    }
    FileHandle file(CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
                                FILE_ATTRIBUTE_NORMAL, nullptr));
    if (!file.valid()) {
        if (err != nullptr) {
            *err = "Cannot open the file: " + last_error_text(GetLastError());
        }
        return false;
    }

    LARGE_INTEGER size{};
    if (!GetFileSizeEx(file.get(), &size) || size.QuadPart < 0) {
        if (err != nullptr) {
            *err = "Cannot read the file size: " + last_error_text(GetLastError());
        }
        return false;
    }
    if (static_cast<unsigned long long>(size.QuadPart) > static_cast<unsigned long long>(max_bytes)) {
        if (err != nullptr) {
            *err = "The file is larger than " + std::to_string(max_bytes / 1024) + " KiB.";
        }
        return false;
    }

    std::string bytes(static_cast<std::size_t>(size.QuadPart), '\0');
    std::size_t done = 0;
    while (done < bytes.size()) {
        const DWORD want = static_cast<DWORD>(std::min(bytes.size() - done, kIoChunkBytes));
        DWORD got = 0;
        if (!ReadFile(file.get(), &bytes[done], want, &got, nullptr)) {
            if (err != nullptr) {
                *err = "Read failed: " + last_error_text(GetLastError());
            }
            return false;
        }
        if (got == 0) {
            break;
        }
        done += got;
    }
    bytes.resize(done);

    *out = decode_file_bytes(bytes);
    return true;
}

bool write_bytes_file(const std::wstring& path, const std::string& data, std::string* err) {
    FileHandle file(CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL,
                                nullptr));
    if (!file.valid()) {
        if (err != nullptr) {
            *err = "Cannot create the file: " + last_error_text(GetLastError());
        }
        return false;
    }

    std::size_t done = 0;
    while (done < data.size()) {
        const DWORD chunk = static_cast<DWORD>(std::min(data.size() - done, kIoChunkBytes));
        DWORD written = 0;
        if (!WriteFile(file.get(), data.data() + done, chunk, &written, nullptr) || written == 0) {
            if (err != nullptr) {
                *err = "Write failed: " + last_error_text(GetLastError());
            }
            return false;
        }
        done += written;
    }
    return true;
}

bool set_clipboard_text(HWND owner, const std::wstring& text, std::string* err) {
    ClipboardOpener clipboard(owner);
    if (!clipboard.opened()) {
        if (err != nullptr) {
            *err = "Cannot open the clipboard: " + last_error_text(GetLastError());
        }
        return false;
    }

    const std::size_t bytes = (text.size() + 1) * sizeof(wchar_t);
    HGLOBAL memory = GlobalAlloc(GMEM_MOVEABLE, bytes);
    if (memory == nullptr) {
        if (err != nullptr) {
            *err = "Not enough memory to copy the report.";
        }
        return false;
    }
    void* destination = GlobalLock(memory);
    if (destination == nullptr) {
        GlobalFree(memory);
        if (err != nullptr) {
            *err = "Cannot lock clipboard memory.";
        }
        return false;
    }
    std::memcpy(destination, text.c_str(), bytes);
    GlobalUnlock(memory);

    EmptyClipboard();
    if (SetClipboardData(CF_UNICODETEXT, memory) == nullptr) {
        // The clipboard did not take ownership, so the memory is still ours to free.
        GlobalFree(memory);
        if (err != nullptr) {
            *err = "Cannot place the report on the clipboard: " + last_error_text(GetLastError());
        }
        return false;
    }
    return true;
}

}  // namespace winui
