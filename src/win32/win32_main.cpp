// win32_main.cpp
//
// Native Win32 front end for sccp-gt-inspector. It uses only Win32 system libraries
// (user32, gdi32, comctl32, comdlg32, shell32, kernel32) and no web view, HTTP server, or
// third-party GUI framework.
//
// Decoding, BCD and MTP3/SCCP slicing, longest-prefix routing, duplicate detection
// and Markdown/Mermaid generation all come from the shared core through gti::model.
// This file creates windows and controls, reads and writes files, and talks to the
// clipboard. Inputs should be synthetic or sanitized.

#include "win32_common.hpp"

#include "gt_model.hpp"
#include "win32_text.hpp"

#include <shellapi.h>

#include <algorithm>
#include <cstddef>
#include <string>
#include <vector>

#if defined(_MSC_VER)
#pragma comment(lib, "comctl32.lib")
#pragma comment(lib, "comdlg32.lib")
#pragma comment(lib, "gdi32.lib")
#pragma comment(lib, "user32.lib")
#pragma comment(lib, "kernel32.lib")
#pragma comment(lib, "shell32.lib")
#endif

namespace {

namespace model = gti::model;
using winui::to_edit_text;
using winui::utf8_to_wide;
using winui::wide_to_utf8;

constexpr wchar_t kWindowClass[] = L"SccpGtInspectorWin32";
constexpr wchar_t kAppTitle[] = L"sccp-gt-inspector 1.0.2";
constexpr std::size_t kMaxHexFileBytes = 8u * 1024u * 1024u;
constexpr std::size_t kMaxPrefixFileBytes = 256u * 1024u;
constexpr WPARAM kEditLimitChars = 16u * 1024u * 1024u;

const wchar_t kTextFilter[] = L"Hex dumps (*.txt;*.hex)\0*.txt;*.hex\0All files (*.*)\0*.*\0\0";
const wchar_t kCsvFilter[] = L"Prefix tables (*.csv)\0*.csv\0Text files (*.txt)\0*.txt\0All files (*.*)\0*.*\0\0";
const wchar_t kMarkdownFilter[] = L"Markdown (*.md)\0*.md\0All files (*.*)\0*.*\0\0";

// Column widths at 96 DPI, in the order of model::record_column_titles().
const int kColumnWidths[] = {52, 56, 64, 140, 64, 64, 48, 48, 90, 150, 260, 420};

enum ControlId : int {
    ID_OFFSET_EDIT = 1001,
    ID_OFFSET_BYTES,
    ID_OFFSET_NIBBLES,
    ID_MTP3_COMBO,
    ID_STRICT,
    ID_MASK_IDENTIFIERS,
    ID_LOAD_HEX,
    ID_LOAD_PREFIX,
    ID_ANALYZE,
    ID_HEX_EDIT,
    ID_KPI,
    ID_FILTER,
    ID_RECORDS,
    ID_REPORT,
    ID_COPY_REPORT,
    ID_SAVE_MD,
    ID_STATUS,
    ID_SUPPORT_KOFI
};

// Everything the window needs between messages. It lives on wWinMain's stack and is
// reached through GWLP_USERDATA, so it outlives every message.
struct AppState {
    HWND hwnd = nullptr;
    int dpi = 96;
    HFONT ui_font = nullptr;
    HFONT mono_font = nullptr;

    HWND offset_label = nullptr;
    HWND offset_edit = nullptr;
    HWND offset_bytes = nullptr;
    HWND offset_nibbles = nullptr;
    HWND mtp3_label = nullptr;
    HWND mtp3_combo = nullptr;
    HWND strict_check = nullptr;
    HWND mask_check = nullptr;
    HWND load_hex = nullptr;
    HWND load_prefix = nullptr;
    HWND analyze = nullptr;
    HWND hex_label = nullptr;
    HWND hex_edit = nullptr;
    HWND summary_label = nullptr;
    HWND kpi = nullptr;
    HWND filter_label = nullptr;
    HWND filter_combo = nullptr;
    HWND records = nullptr;
    HWND report_label = nullptr;
    HWND report_edit = nullptr;
    HWND copy_report = nullptr;
    HWND save_md = nullptr;
    HWND status = nullptr;
    HWND support_link = nullptr;

    std::vector<HWND> children;          // every control created, so fonts can be applied to all
    std::string prefix_text;             // UTF-8 CSV, empty when no table is loaded
    std::wstring prefix_name;
    model::AnalysisResult result;
    std::vector<std::size_t> visible;    // record indices shown in the list, in row order
    std::wstring report_text;            // report with CRLF line breaks, for the edit box and the clipboard
};

// ---------------------------------------------------------------------------
// Small helpers
// ---------------------------------------------------------------------------

int px(int value_at_96_dpi, int dpi) {
    return MulDiv(value_at_96_dpi, dpi, 96);
}

int query_screen_dpi() {
    HDC dc = GetDC(nullptr);
    const int dpi = (dc != nullptr) ? GetDeviceCaps(dc, LOGPIXELSX) : 96;
    if (dc != nullptr) {
        ReleaseDC(nullptr, dc);
    }
    return dpi > 0 ? dpi : 96;
}

void set_status(AppState& st, const std::wstring& text) {
    if (st.status != nullptr) {
        SetWindowTextW(st.status, text.c_str());
    }
}

void show_message(HWND owner, const std::wstring& text, UINT icon) {
    MessageBoxW(owner, text.c_str(), kAppTitle, MB_OK | icon);
}

model::RecordFilter current_filter(const AppState& st) {
    int choice = static_cast<int>(SendMessageW(st.filter_combo, CB_GETCURSEL, 0, 0));
    if (choice < 0 || choice > static_cast<int>(model::RecordFilter::Duplicates)) {
        choice = 0;
    }
    return static_cast<model::RecordFilter>(choice);
}

// ---------------------------------------------------------------------------
// Fonts and handles
// ---------------------------------------------------------------------------

void destroy_fonts(AppState& st) {
    if (st.ui_font != nullptr) {
        DeleteObject(st.ui_font);
        st.ui_font = nullptr;
    }
    if (st.mono_font != nullptr) {
        DeleteObject(st.mono_font);
        st.mono_font = nullptr;
    }
}

void create_fonts(AppState& st) {
    destroy_fonts(st);
    st.ui_font = CreateFontW(-MulDiv(9, st.dpi, 72), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                             OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                             DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");
    st.mono_font = CreateFontW(-MulDiv(10, st.dpi, 72), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                               OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                               FIXED_PITCH | FF_MODERN, L"Consolas");
}

void apply_fonts(AppState& st) {
    for (HWND child : st.children) {
        const bool monospace = (child == st.hex_edit || child == st.report_edit);
        HFONT font = monospace ? st.mono_font : st.ui_font;
        SendMessageW(child, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);
    }
}

void apply_column_widths(AppState& st) {
    for (std::size_t i = 0; i < sizeof(kColumnWidths) / sizeof(kColumnWidths[0]); ++i) {
        SendMessageW(st.records, LVM_SETCOLUMNWIDTH, static_cast<WPARAM>(i),
                     MAKELPARAM(px(kColumnWidths[i], st.dpi), 0));
    }
}

// ---------------------------------------------------------------------------
// Controls
// ---------------------------------------------------------------------------

HWND add_child(AppState& st, const wchar_t* class_name, const wchar_t* text, DWORD style, DWORD ex_style, int id) {
    HWND child = CreateWindowExW(ex_style, class_name, text, WS_CHILD | WS_VISIBLE | style, 0, 0, 10, 10, st.hwnd,
                                 reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), GetModuleHandleW(nullptr),
                                 nullptr);
    if (child != nullptr) {
        st.children.push_back(child);
    }
    return child;
}

void build_controls(AppState& st) {
    st.offset_label = add_child(st, L"STATIC", L"Header offset:", SS_LEFT | SS_CENTERIMAGE, 0, 0);
    st.offset_edit = add_child(st, L"EDIT", L"0", WS_BORDER | WS_TABSTOP | ES_AUTOHSCROLL | ES_NUMBER,
                               WS_EX_CLIENTEDGE, ID_OFFSET_EDIT);
    st.offset_bytes = add_child(st, L"BUTTON", L"bytes", BS_AUTORADIOBUTTON | WS_GROUP | WS_TABSTOP, 0,
                                ID_OFFSET_BYTES);
    st.offset_nibbles = add_child(st, L"BUTTON", L"nibbles", BS_AUTORADIOBUTTON | WS_TABSTOP, 0, ID_OFFSET_NIBBLES);
    st.mtp3_label = add_child(st, L"STATIC", L"Framing:", SS_LEFT | SS_CENTERIMAGE, 0, 0);
    st.mtp3_combo = add_child(st, L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP, 0, ID_MTP3_COMBO);
    st.strict_check = add_child(st, L"BUTTON", L"Strict", BS_AUTOCHECKBOX | WS_TABSTOP, 0, ID_STRICT);
    st.mask_check = add_child(st, L"BUTTON", L"Mask GT digits", BS_AUTOCHECKBOX | WS_TABSTOP, 0, ID_MASK_IDENTIFIERS);
    st.load_hex = add_child(st, L"BUTTON", L"Load File...", BS_PUSHBUTTON | WS_TABSTOP, 0, ID_LOAD_HEX);
    st.load_prefix = add_child(st, L"BUTTON", L"Load Prefixes CSV...", BS_PUSHBUTTON | WS_TABSTOP, 0, ID_LOAD_PREFIX);
    st.analyze = add_child(st, L"BUTTON", L"Analyze", BS_DEFPUSHBUTTON | WS_TABSTOP, 0, ID_ANALYZE);

    st.hex_label = add_child(st, L"STATIC", L"Hex input (one record per line):", SS_LEFT, 0, 0);
    st.hex_edit = add_child(st, L"EDIT", L"",
                            WS_BORDER | WS_TABSTOP | WS_VSCROLL | WS_HSCROLL | ES_MULTILINE | ES_AUTOVSCROLL |
                                ES_AUTOHSCROLL | ES_WANTRETURN | ES_NOHIDESEL,
                            WS_EX_CLIENTEDGE, ID_HEX_EDIT);
    st.summary_label = add_child(st, L"STATIC", L"Summary", SS_LEFT, 0, 0);
    st.kpi = add_child(st, L"STATIC", L"No analysis yet.", SS_LEFT | SS_NOPREFIX, 0, ID_KPI);

    st.filter_label = add_child(st, L"STATIC", L"Show:", SS_LEFT | SS_CENTERIMAGE, 0, 0);
    st.filter_combo = add_child(st, L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP, 0, ID_FILTER);
    st.records = add_child(st, L"SysListView32", L"", LVS_REPORT | LVS_SHOWSELALWAYS | WS_BORDER | WS_TABSTOP,
                           WS_EX_CLIENTEDGE, ID_RECORDS);

    st.report_label = add_child(st, L"STATIC", L"Markdown report (includes the Mermaid block):",
                                SS_LEFT | SS_CENTERIMAGE, 0, 0);
    st.copy_report = add_child(st, L"BUTTON", L"Copy Report", BS_PUSHBUTTON | WS_TABSTOP, 0, ID_COPY_REPORT);
    st.save_md = add_child(st, L"BUTTON", L"Save .md...", BS_PUSHBUTTON | WS_TABSTOP, 0, ID_SAVE_MD);
    st.report_edit = add_child(st, L"EDIT", L"",
                               WS_BORDER | WS_TABSTOP | WS_VSCROLL | WS_HSCROLL | ES_MULTILINE | ES_READONLY |
                                   ES_AUTOVSCROLL | ES_AUTOHSCROLL | ES_NOHIDESEL,
                               WS_EX_CLIENTEDGE, ID_REPORT);
    st.status = add_child(
        st, L"STATIC",
        L"Choose bytes or exact nibbles; Strict rejects odd nibble offsets. Use synthetic or sanitized data only.",
        SS_LEFT | SS_NOPREFIX | SS_CENTERIMAGE, 0, ID_STATUS);
    st.support_link = add_child(
        st, WC_LINK, L"<a href=\"https://ko-fi.com/humo8dy\">Support on Ko-fi</a>", LWS_TRANSPARENT | WS_TABSTOP, 0,
        ID_SUPPORT_KOFI);

    if (st.hex_edit != nullptr) {
        SendMessageW(st.hex_edit, EM_SETLIMITTEXT, kEditLimitChars, 0);
    }
    if (st.report_edit != nullptr) {
        SendMessageW(st.report_edit, EM_SETLIMITTEXT, kEditLimitChars, 0);
    }

    if (st.mtp3_combo != nullptr) {
        // Order must match kFramingChoices in on_analyze.
        SendMessageW(st.mtp3_combo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"auto"));
        SendMessageW(st.mtp3_combo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"raw SCCP address"));
        SendMessageW(st.mtp3_combo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"mtp3-itu"));
        SendMessageW(st.mtp3_combo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"mtp3-ansi"));
        SendMessageW(st.mtp3_combo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"legacy"));
        SendMessageW(st.mtp3_combo, CB_SETCURSEL, 0, 0);
    }
    if (st.filter_combo != nullptr) {
        for (int i = 0; i <= static_cast<int>(model::RecordFilter::Duplicates); ++i) {
            const std::wstring label = utf8_to_wide(model::filter_label(static_cast<model::RecordFilter>(i)));
            SendMessageW(st.filter_combo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(label.c_str()));
        }
        SendMessageW(st.filter_combo, CB_SETCURSEL, 0, 0);
    }
    if (st.offset_bytes != nullptr) {
        SendMessageW(st.offset_bytes, BM_SETCHECK, BST_CHECKED, 0);
    }
    if (st.strict_check != nullptr) {
        SendMessageW(st.strict_check, BM_SETCHECK, BST_UNCHECKED, 0);
    }
    if (st.mask_check != nullptr) {
        SendMessageW(st.mask_check, BM_SETCHECK, BST_UNCHECKED, 0);
    }
}

void setup_columns(AppState& st) {
    if (st.records == nullptr) {
        return;
    }
    SendMessageW(st.records, LVM_SETEXTENDEDLISTVIEWSTYLE, 0,
                 LVS_EX_FULLROWSELECT | LVS_EX_GRIDLINES | LVS_EX_DOUBLEBUFFER);
    const std::vector<std::string> titles = model::record_column_titles();
    for (std::size_t i = 0; i < titles.size() && i < sizeof(kColumnWidths) / sizeof(kColumnWidths[0]); ++i) {
        std::wstring title = utf8_to_wide(titles[i]);
        LVCOLUMNW column{};
        column.mask = LVCF_TEXT | LVCF_WIDTH | LVCF_SUBITEM;
        column.fmt = LVCFMT_LEFT;
        column.cx = px(kColumnWidths[i], st.dpi);
        column.pszText = title.data();
        column.iSubItem = static_cast<int>(i);
        SendMessageW(st.records, LVM_INSERTCOLUMNW, static_cast<WPARAM>(i), reinterpret_cast<LPARAM>(&column));
    }
}

// Positions every control from the client size and DPI. Runs on WM_SIZE and
// WM_DPICHANGED; all coordinates are derived from the current client rectangle.
void layout(AppState& st) {
    if (st.hwnd == nullptr) {
        return;
    }
    RECT rc{};
    GetClientRect(st.hwnd, &rc);
    const int width = rc.right - rc.left;
    const int height = rc.bottom - rc.top;
    const int dpi = st.dpi;

    const int m = px(8, dpi);
    const int gap = px(6, dpi);
    const int row = px(26, dpi);
    const int label = px(18, dpi);

    // Toolbar: one row across the top.
    int tx = m;
    auto place_tool = [&tx, m, gap, row](HWND control, int control_width, int control_height) {
        if (control != nullptr) {
            MoveWindow(control, tx, m, control_width, control_height, TRUE);
        }
        tx += control_width + gap;
    };
    place_tool(st.offset_label, px(76, dpi), row);
    place_tool(st.offset_edit, px(50, dpi), row);
    place_tool(st.offset_bytes, px(50, dpi), row);
    place_tool(st.offset_nibbles, px(72, dpi), row);
    place_tool(st.mtp3_label, px(54, dpi), row);
    place_tool(st.mtp3_combo, px(112, dpi), px(140, dpi));
    place_tool(st.strict_check, px(56, dpi), row);
    place_tool(st.mask_check, px(90, dpi), row);
    place_tool(st.load_hex, px(100, dpi), row);
    place_tool(st.load_prefix, px(150, dpi), row);
    place_tool(st.analyze, px(80, dpi), row);

    // Body: input and summary, record list, then report. Heights share the space left
    // between the toolbar and the status line.
    const int ty = m + row + gap;
    const int status_y = height - m - row;
    const int body_bottom = status_y - gap;
    const int body_h = std::max(0, body_bottom - ty);
    const int upper_h = body_h * 38 / 100;
    const int records_h = body_h * 36 / 100;
    const int bottom_h = std::max(0, body_h - upper_h - records_h - 2 * gap);

    const int content_w = std::max(0, width - 2 * m);
    const int half_w = std::max(0, (content_w - gap) / 2);
    const int right_x = m + half_w + gap;
    const int right_w = std::max(0, width - m - right_x);

    if (st.hex_label != nullptr) MoveWindow(st.hex_label, m, ty, half_w, label, TRUE);
    if (st.hex_edit != nullptr) MoveWindow(st.hex_edit, m, ty + label, half_w, std::max(0, upper_h - label), TRUE);
    if (st.summary_label != nullptr) MoveWindow(st.summary_label, right_x, ty, right_w, label, TRUE);
    if (st.kpi != nullptr) MoveWindow(st.kpi, right_x, ty + label, right_w, std::max(0, upper_h - label), TRUE);

    const int records_y = ty + upper_h + gap;
    if (st.filter_label != nullptr) MoveWindow(st.filter_label, m, records_y, px(46, dpi), row, TRUE);
    if (st.filter_combo != nullptr) {
        MoveWindow(st.filter_combo, m + px(50, dpi), records_y, px(180, dpi), px(140, dpi), TRUE);
    }
    const int list_y = records_y + row + gap / 2;
    if (st.records != nullptr) {
        MoveWindow(st.records, m, list_y, content_w, std::max(0, records_h - row - gap / 2), TRUE);
    }

    const int report_y = records_y + records_h + gap;
    const int save_w = px(104, dpi);
    const int copy_w = px(124, dpi);
    const int save_x = width - m - save_w;
    const int copy_x = save_x - gap - copy_w;
    if (st.report_label != nullptr) {
        MoveWindow(st.report_label, m, report_y, std::max(0, copy_x - gap - m), row, TRUE);
    }
    if (st.copy_report != nullptr) MoveWindow(st.copy_report, copy_x, report_y, copy_w, row, TRUE);
    if (st.save_md != nullptr) MoveWindow(st.save_md, save_x, report_y, save_w, row, TRUE);
    if (st.report_edit != nullptr) {
        MoveWindow(st.report_edit, m, report_y + row + gap / 2, content_w, std::max(0, bottom_h - row - gap / 2),
                   TRUE);
    }

    const int support_w = px(136, dpi);
    const int support_x = width - m - support_w;
    const int status_w = std::max(0, support_x - gap - m);
    if (st.status != nullptr) MoveWindow(st.status, m, status_y, status_w, row, TRUE);
    if (st.support_link != nullptr) MoveWindow(st.support_link, support_x, status_y, support_w, row, TRUE);
}

// ---------------------------------------------------------------------------
// Views: summary, report, record list
// ---------------------------------------------------------------------------

void fill_records(AppState& st) {
    SendMessageW(st.records, WM_SETREDRAW, FALSE, 0);
    SendMessageW(st.records, LVM_DELETEALLITEMS, 0, 0);
    st.visible.clear();

    if (st.result.ok) {
        st.visible = model::visible_records(st.result, current_filter(st));
        for (std::size_t row = 0; row < st.visible.size(); ++row) {
            const std::vector<std::string> cells = model::record_columns(st.result, st.visible[row]);
            for (std::size_t c = 0; c < cells.size(); ++c) {
                std::wstring text = utf8_to_wide(cells[c]);
                if (c == 0) {
                    LVITEMW item{};
                    item.mask = LVIF_TEXT;
                    item.iItem = static_cast<int>(row);
                    item.iSubItem = 0;
                    item.pszText = text.data();
                    SendMessageW(st.records, LVM_INSERTITEMW, 0, reinterpret_cast<LPARAM>(&item));
                } else {
                    LVITEMW sub{};
                    sub.iSubItem = static_cast<int>(c);
                    sub.pszText = text.data();
                    SendMessageW(st.records, LVM_SETITEMTEXTW, static_cast<WPARAM>(row),
                                 reinterpret_cast<LPARAM>(&sub));
                }
            }
        }
    }

    SendMessageW(st.records, WM_SETREDRAW, TRUE, 0);
    InvalidateRect(st.records, nullptr, TRUE);
}

void refresh_views(AppState& st) {
    if (st.result.ok) {
        const std::wstring kpi = to_edit_text(utf8_to_wide(model::kpi_summary(st.result.report.stats)));
        SetWindowTextW(st.kpi, kpi.c_str());
        st.report_text = to_edit_text(utf8_to_wide(st.result.markdown));
    } else {
        SetWindowTextW(st.kpi, L"No analysis yet.");
        st.report_text.clear();
    }
    SetWindowTextW(st.report_edit, st.report_text.c_str());
    fill_records(st);
}

void apply_filter_status(AppState& st) {
    if (!st.result.ok) {
        return;
    }
    const std::string text = "Showing " + std::to_string(st.visible.size()) + " of " +
                             std::to_string(st.result.report.records.size()) + " record(s): " +
                             model::filter_label(current_filter(st)) + ".";
    set_status(st, utf8_to_wide(text));
}

// ---------------------------------------------------------------------------
// Dialogs and file actions
// ---------------------------------------------------------------------------

bool open_file_dialog(HWND owner, const wchar_t* filter, std::wstring* path) {
    wchar_t buffer[1024] = {};
    OPENFILENAMEW ofn{};
    ofn.lStructSize = static_cast<DWORD>(sizeof(ofn));
    ofn.hwndOwner = owner;
    ofn.lpstrFilter = filter;
    ofn.nFilterIndex = 1;
    ofn.lpstrFile = buffer;
    ofn.nMaxFile = static_cast<DWORD>(sizeof(buffer) / sizeof(buffer[0]));
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_HIDEREADONLY | OFN_NOCHANGEDIR;
    if (!GetOpenFileNameW(&ofn)) {
        return false;
    }
    *path = buffer;
    return true;
}

bool save_markdown_dialog(HWND owner, std::wstring* path) {
    wchar_t buffer[1024] = L"sccp-gt-report.md";
    OPENFILENAMEW ofn{};
    ofn.lStructSize = static_cast<DWORD>(sizeof(ofn));
    ofn.hwndOwner = owner;
    ofn.lpstrFilter = kMarkdownFilter;
    ofn.nFilterIndex = 1;
    ofn.lpstrFile = buffer;
    ofn.nMaxFile = static_cast<DWORD>(sizeof(buffer) / sizeof(buffer[0]));
    ofn.lpstrDefExt = L"md";
    ofn.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
    if (!GetSaveFileNameW(&ofn)) {
        return false;
    }
    *path = buffer;
    return true;
}

void on_load_hex(AppState& st) {
    std::wstring path;
    if (!open_file_dialog(st.hwnd, kTextFilter, &path)) {
        return;
    }
    std::wstring text;
    std::string err;
    if (!winui::read_text_file(path, kMaxHexFileBytes, &text, &err)) {
        show_message(st.hwnd, utf8_to_wide(err), MB_ICONWARNING);
        return;
    }
    SetWindowTextW(st.hex_edit, to_edit_text(text).c_str());
    set_status(st, L"Loaded " + winui::file_name_part(path) + L". Press Analyze to decode it.");
}

void on_load_prefix(AppState& st) {
    std::wstring path;
    if (!open_file_dialog(st.hwnd, kCsvFilter, &path)) {
        return;
    }
    std::wstring text;
    std::string err;
    if (!winui::read_text_file(path, kMaxPrefixFileBytes, &text, &err)) {
        show_message(st.hwnd, utf8_to_wide(err), MB_ICONWARNING);
        return;
    }
    const std::string csv = wide_to_utf8(text);
    std::size_t rules = 0;
    if (!model::validate_prefix_csv(csv, &rules, &err)) {
        show_message(st.hwnd, utf8_to_wide(err), MB_ICONWARNING);
        return;
    }
    st.prefix_text = csv;
    st.prefix_name = winui::file_name_part(path);
    set_status(st, L"Loaded " + std::to_wstring(rules) + L" prefix rule(s) from " + st.prefix_name +
                       L". Press Analyze to apply them.");
}

void on_analyze(AppState& st) {
    const bool nibble_unit = SendMessageW(st.offset_nibbles, BM_GETCHECK, 0, 0) == BST_CHECKED;
    const bool strict = SendMessageW(st.strict_check, BM_GETCHECK, 0, 0) == BST_CHECKED;
    // Combo order: auto, raw SCCP address, mtp3-itu, mtp3-ansi, legacy.
    static const gti::FramingMode kFramingChoices[] = {gti::FramingMode::Auto, gti::FramingMode::Raw,
                                                       gti::FramingMode::Mtp3Itu, gti::FramingMode::Mtp3Ansi,
                                                       gti::FramingMode::Legacy};
    int framing_choice = static_cast<int>(SendMessageW(st.mtp3_combo, CB_GETCURSEL, 0, 0));
    if (framing_choice < 0 || framing_choice > 4) {
        framing_choice = 0;
    }
    const gti::FramingMode framing = kFramingChoices[framing_choice];
    const bool extract_mtp3 = (framing == gti::FramingMode::Legacy);
    const gti::Mtp3Variant variant = (framing == gti::FramingMode::Mtp3Ansi) ? gti::Mtp3Variant::Ansi
                                                                             : gti::Mtp3Variant::Itu;

    gti::HeaderOffsetConfig offset;
    std::string err;
    if (!model::make_offset_config(wide_to_utf8(winui::window_text(st.offset_edit)), nibble_unit, strict,
                                   extract_mtp3, variant, &offset, &err, framing)) {
        show_message(st.hwnd, utf8_to_wide(err), MB_ICONWARNING);
        set_status(st, L"Fix the header offset and press Analyze again.");
        return;
    }

    model::AnalysisRequest request;
    request.hex_text = wide_to_utf8(winui::window_text(st.hex_edit));
    request.prefix_text = st.prefix_text;
    request.input_label = "Win32 GUI hex input";
    request.prefix_label = st.prefix_text.empty() ? std::string("none") : wide_to_utf8(st.prefix_name);
    request.offset = offset;
    request.mermaid.style = gti::MermaidStyle::Both;
    request.mask_identifiers = SendMessageW(st.mask_check, BM_GETCHECK, 0, 0) == BST_CHECKED;

    st.result = model::run_analysis(request);
    if (!st.result.ok) {
        const std::wstring error = utf8_to_wide(st.result.error);
        refresh_views(st);
        show_message(st.hwnd, error, MB_ICONWARNING);
        set_status(st, error);
        return;
    }

    refresh_views(st);
    const gti::InspectorStats& stats = st.result.report.stats;
    std::string text = "Analyzed " + std::to_string(stats.total) + " record(s): " + std::to_string(stats.valid) +
                       " valid, " + std::to_string(stats.invalid) + " invalid.";
    if (strict && stats.invalid > 0) {
        text += " Strict mode is on; non-byte-aligned nibble offsets are rejected.";
    }
    set_status(st, utf8_to_wide(text));
}

void on_filter_changed(AppState& st) {
    fill_records(st);
    apply_filter_status(st);
}

void on_copy_report(AppState& st) {
    if (!st.result.ok) {
        set_status(st, L"Nothing to copy yet. Run Analyze first.");
        return;
    }
    std::string err;
    if (!winui::set_clipboard_text(st.hwnd, st.report_text, &err)) {
        show_message(st.hwnd, utf8_to_wide(err), MB_ICONWARNING);
        return;
    }
    set_status(st, L"Report copied to the clipboard.");
}

void on_save_markdown(AppState& st) {
    if (!st.result.ok) {
        set_status(st, L"Nothing to save yet. Run Analyze first.");
        return;
    }
    std::wstring path;
    if (!save_markdown_dialog(st.hwnd, &path)) {
        return;
    }
    std::string err;
    if (!winui::write_bytes_file(path, st.result.markdown, &err)) {
        show_message(st.hwnd, utf8_to_wide(err), MB_ICONERROR);
        return;
    }
    set_status(st, L"Saved " + winui::file_name_part(path) + L".");
}

// ---------------------------------------------------------------------------
// Window procedure
// ---------------------------------------------------------------------------

bool on_create(HWND hwnd, AppState& st) {
    st.hwnd = hwnd;
    st.dpi = query_screen_dpi();
    create_fonts(st);
    build_controls(st);
    apply_fonts(st);
    setup_columns(st);
    layout(st);
    refresh_views(st);
    return true;
}

LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam) {
    if (msg == WM_CREATE) {
        const auto* create = reinterpret_cast<const CREATESTRUCTW*>(lparam);
        AppState* created = static_cast<AppState*>(create->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(created));
        return on_create(hwnd, *created) ? 0 : -1;
    }

    AppState* st = reinterpret_cast<AppState*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (st == nullptr) {
        return DefWindowProcW(hwnd, msg, wparam, lparam);
    }

    switch (msg) {
        case WM_GETMINMAXINFO: {
            auto* limits = reinterpret_cast<MINMAXINFO*>(lparam);
            limits->ptMinTrackSize.x = px(1000, st->dpi);
            limits->ptMinTrackSize.y = px(600, st->dpi);
            return 0;
        }
        case WM_SIZE:
            if (wparam != SIZE_MINIMIZED) {
                layout(*st);
            }
            return 0;
        case WM_DPICHANGED: {
            const int new_dpi = static_cast<int>(LOWORD(wparam));
            st->dpi = (new_dpi > 0) ? new_dpi : 96;
            create_fonts(*st);
            apply_fonts(*st);
            apply_column_widths(*st);
            const auto* suggested = reinterpret_cast<const RECT*>(lparam);
            SetWindowPos(hwnd, nullptr, suggested->left, suggested->top, suggested->right - suggested->left,
                         suggested->bottom - suggested->top, SWP_NOZORDER | SWP_NOACTIVATE);
            layout(*st);
            return 0;
        }
        case WM_NOTIFY: {
            const auto* header = reinterpret_cast<const NMHDR*>(lparam);
            if (header != nullptr && header->idFrom == static_cast<UINT_PTR>(ID_SUPPORT_KOFI) && header->code == NM_CLICK) {
                ShellExecuteW(hwnd, L"open", L"https://ko-fi.com/humo8dy", nullptr, nullptr, SW_SHOWNORMAL);
                return 0;
            }
            break;
        }
        case WM_COMMAND: {
            const int id = static_cast<int>(LOWORD(wparam));
            const int code = static_cast<int>(HIWORD(wparam));
            switch (id) {
                case ID_LOAD_HEX:
                    if (code == BN_CLICKED) on_load_hex(*st);
                    return 0;
                case ID_LOAD_PREFIX:
                    if (code == BN_CLICKED) on_load_prefix(*st);
                    return 0;
                case ID_ANALYZE:
                    if (code == BN_CLICKED) on_analyze(*st);
                    return 0;
                case ID_FILTER:
                    if (code == CBN_SELCHANGE) on_filter_changed(*st);
                    return 0;
                case ID_COPY_REPORT:
                    if (code == BN_CLICKED) on_copy_report(*st);
                    return 0;
                case ID_SAVE_MD:
                    if (code == BN_CLICKED) on_save_markdown(*st);
                    return 0;
                default:
                    break;
            }
            break;
        }
        case WM_DESTROY:
            destroy_fonts(*st);
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, 0);
            PostQuitMessage(0);
            return 0;
        default:
            break;
    }
    return DefWindowProcW(hwnd, msg, wparam, lparam);
}

}  // namespace

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE /*previous*/, LPWSTR /*command_line*/, int show_command) {
    INITCOMMONCONTROLSEX controls{};
    controls.dwSize = sizeof(controls);
    controls.dwICC = ICC_LISTVIEW_CLASSES | ICC_STANDARD_CLASSES | ICC_LINK_CLASS;
    InitCommonControlsEx(&controls);

    WNDCLASSEXW window_class{};
    window_class.cbSize = sizeof(window_class);
    window_class.style = CS_HREDRAW | CS_VREDRAW;
    window_class.lpfnWndProc = WndProc;
    window_class.hInstance = instance;
    window_class.hIcon = LoadIconW(nullptr, IDI_APPLICATION);
    window_class.hIconSm = LoadIconW(nullptr, IDI_APPLICATION);
    window_class.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    window_class.hbrBackground = reinterpret_cast<HBRUSH>(static_cast<INT_PTR>(COLOR_BTNFACE + 1));
    window_class.lpszClassName = kWindowClass;
    if (!RegisterClassExW(&window_class)) {
        show_message(nullptr, L"The window class could not be registered.", MB_ICONERROR);
        return 1;
    }

    AppState app;
    HWND window = CreateWindowExW(0, kWindowClass, kAppTitle, WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT,
                                  1180, 780, nullptr, nullptr, instance, &app);
    if (window == nullptr) {
        show_message(nullptr, L"The main window could not be created.", MB_ICONERROR);
        return 1;
    }

    ShowWindow(window, show_command);
    UpdateWindow(window);

    MSG msg{};
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        if (!IsDialogMessageW(window, &msg)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }
    return static_cast<int>(msg.wParam);
}
