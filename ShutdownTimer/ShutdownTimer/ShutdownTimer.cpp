#include "framework.h"
#include "ShutdownTimer.h"

#include <commctrl.h>
#include <string>
#include <sstream>
#include <vector>

#pragma comment(lib, "Comctl32.lib")

#define ID_DATE       1001
#define ID_TIME       1002
#define ID_START      1003
#define ID_CANCEL     1004
#define TIMER_ID      1

HINSTANCE g_hInst = nullptr;

HWND g_datePicker = nullptr;
HWND g_timePicker = nullptr;
HWND g_startButton = nullptr;
HWND g_cancelButton = nullptr;

HFONT g_labelFont = nullptr;
HFONT g_pickerFont = nullptr;
HFONT g_buttonFont = nullptr;
HFONT g_panelTitleFont = nullptr;
HFONT g_panelValueFont = nullptr;
HFONT g_footerFont = nullptr;

bool g_shutdownScheduled = false;
ULONGLONG g_deadlineUtc = 0;
SYSTEMTIME g_targetLocal{};

std::wstring g_statusText =
L"Няма активно планиране. Можеш да използваш „Отмени“ за проверка.";

const wchar_t CLASS_NAME[] = L"ShutdownTimerWindowClass";

const COLORREF APP_COLOR_BACKGROUND = RGB(248, 249, 252);
const COLORREF APP_COLOR_PANEL = RGB(232, 239, 250);
const COLORREF APP_COLOR_PANEL_BORDER = RGB(198, 210, 228);
const COLORREF APP_COLOR_TEXT = RGB(30, 42, 62);
const COLORREF APP_COLOR_MUTED = RGB(90, 100, 115);
const COLORREF APP_COLOR_BLUE = RGB(35, 112, 220);
const COLORREF APP_COLOR_BLUE_PRESSED = RGB(24, 91, 190);
const COLORREF APP_COLOR_GRAY = RGB(135, 145, 160);
const COLORREF APP_COLOR_GRAY_PRESSED = RGB(110, 120, 137);
const COLORREF APP_COLOR_GREEN = RGB(224, 245, 230);
const COLORREF APP_COLOR_GREEN_BORDER = RGB(160, 220, 175);
const COLORREF APP_COLOR_RED = RGB(250, 231, 231);
const COLORREF APP_COLOR_RED_BORDER = RGB(225, 175, 175);


ULONGLONG FileTimeToULL(const FILETIME& ft)
{
    ULARGE_INTEGER value{};
    value.LowPart = ft.dwLowDateTime;
    value.HighPart = ft.dwHighDateTime;
    return value.QuadPart;
}

std::wstring FormatRemaining(ULONGLONG seconds)
{
    ULONGLONG days = seconds / 86400;
    seconds %= 86400;

    ULONGLONG hours = seconds / 3600;
    seconds %= 3600;

    ULONGLONG minutes = seconds / 60;
    seconds %= 60;

    std::wostringstream output;

    if (days > 0)
        output << days << L" дни, ";

    output << hours << L" ч. "
        << minutes << L" мин. "
        << seconds << L" сек.";

    return output.str();
}

std::wstring FormatDateTime(const SYSTEMTIME& st)
{
    wchar_t buffer[100]{};

    swprintf_s(
        buffer,
        L"%02d.%02d.%04d г. в %02d:%02d ч.",
        st.wDay,
        st.wMonth,
        st.wYear,
        st.wHour,
        st.wMinute
    );

    return buffer;
}

bool RunShutdownCommand(const std::wstring& arguments)
{
    wchar_t systemDirectory[MAX_PATH]{};

    UINT length = GetSystemDirectoryW(systemDirectory, MAX_PATH);

    if (length == 0 || length >= MAX_PATH)
        return false;

    std::wstring application = systemDirectory;
    application += L"\\shutdown.exe";

    std::wstring command = L"\"" + application + L"\" " + arguments;

    std::vector<wchar_t> commandBuffer(command.begin(), command.end());
    commandBuffer.push_back(L'\0');

    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);

    PROCESS_INFORMATION process{};

    if (!CreateProcessW(
        application.c_str(),
        commandBuffer.data(),
        nullptr,
        nullptr,
        FALSE,
        CREATE_NO_WINDOW,
        nullptr,
        nullptr,
        &startup,
        &process))
    {
        return false;
    }

    DWORD waitResult = WaitForSingleObject(process.hProcess, 5000);
    DWORD exitCode = 1;

    if (waitResult == WAIT_OBJECT_0)
        GetExitCodeProcess(process.hProcess, &exitCode);

    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);

    return waitResult == WAIT_OBJECT_0 && exitCode == 0;
}

bool GetTargetTime(SYSTEMTIME& target, ULONGLONG& targetValue)
{
    SYSTEMTIME date{};
    SYSTEMTIME time{};

    if (DateTime_GetSystemtime(g_datePicker, &date) != GDT_VALID ||
        DateTime_GetSystemtime(g_timePicker, &time) != GDT_VALID)
    {
        return false;
    }

    target = {};
    target.wYear = date.wYear;
    target.wMonth = date.wMonth;
    target.wDay = date.wDay;
    target.wHour = time.wHour;
    target.wMinute = time.wMinute;

    SYSTEMTIME utc{};
    SYSTEMTIME roundTrip{};

    if (!TzSpecificLocalTimeToSystemTime(nullptr, &target, &utc))
        return false;

    if (!SystemTimeToTzSpecificLocalTime(nullptr, &utc, &roundTrip))
        return false;

    if (roundTrip.wYear != target.wYear ||
        roundTrip.wMonth != target.wMonth ||
        roundTrip.wDay != target.wDay ||
        roundTrip.wHour != target.wHour ||
        roundTrip.wMinute != target.wMinute)
    {
        return false;
    }

    FILETIME targetFileTime{};

    if (!SystemTimeToFileTime(&utc, &targetFileTime))
        return false;

    targetValue = FileTimeToULL(targetFileTime);
    return true;
}

void UpdateDisplay(HWND hwnd)
{
    if (!g_datePicker || !g_timePicker)
        return;

    if (g_shutdownScheduled)
    {
        FILETIME nowFileTime{};
        GetSystemTimeAsFileTime(&nowFileTime);

        ULONGLONG now = FileTimeToULL(nowFileTime);

        if (now >= g_deadlineUtc)
        {
            g_statusText = L"Windows трябва да изпълни изключването.";
            InvalidateRect(hwnd, nullptr, FALSE);
            return;
        }

        ULONGLONG remaining =
            (g_deadlineUtc - now + 9999999ULL) / 10000000ULL;

        InvalidateRect(hwnd, nullptr, FALSE);
        return;
    }

    SYSTEMTIME target{};
    ULONGLONG targetValue = 0;

    if (!GetTargetTime(target, targetValue))
    {
        InvalidateRect(hwnd, nullptr, FALSE);
        return;
    }

    FILETIME nowFileTime{};
    GetSystemTimeAsFileTime(&nowFileTime);

    ULONGLONG now = FileTimeToULL(nowFileTime);

    if (targetValue <= now)
    {
        InvalidateRect(hwnd, nullptr, FALSE);
        return;
    }

    InvalidateRect(hwnd, nullptr, FALSE);
}

void StartShutdown(HWND hwnd)
{
    SYSTEMTIME target{};
    ULONGLONG targetValue = 0;

    if (!GetTargetTime(target, targetValue))
    {
        MessageBoxW(
            hwnd,
            L"Избраната дата или час не е валиден. Провери избора си.",
            L"Shutdown Timer",
            MB_OK | MB_ICONWARNING
        );
        return;
    }

    FILETIME nowFileTime{};
    GetSystemTimeAsFileTime(&nowFileTime);

    ULONGLONG now = FileTimeToULL(nowFileTime);

    if (targetValue <= now)
    {
        MessageBoxW(
            hwnd,
            L"Избраната дата и час трябва да бъдат в бъдещето.",
            L"Shutdown Timer",
            MB_OK | MB_ICONWARNING
        );
        return;
    }

    ULONGLONG seconds =
        (targetValue - now + 9999999ULL) / 10000000ULL;

    if (seconds > 315360000ULL)
    {
        MessageBoxW(
            hwnd,
            L"Не може да се планира изключване толкова напред във времето.",
            L"Shutdown Timer",
            MB_OK | MB_ICONWARNING
        );
        return;
    }

    std::wstring confirmation =
        L"Компютърът ще бъде изключен на:\n\n" +
        FormatDateTime(target) +
        L"\n\nОставащо време: " +
        FormatRemaining(seconds) +
        L"\n\nДа стартирам ли планираното изключване?";

    int answer = MessageBoxW(
        hwnd,
        confirmation.c_str(),
        L"Потвърждение",
        MB_YESNO | MB_ICONQUESTION
    );

    if (answer != IDYES)
        return;

    std::wstring arguments = L"/s /t " + std::to_wstring(seconds);

    if (!RunShutdownCommand(arguments))
    {
        MessageBoxW(
            hwnd,
            L"Windows не успя да планира изключването.",
            L"Shutdown Timer",
            MB_OK | MB_ICONERROR
        );
        return;
    }

    g_shutdownScheduled = true;
    g_deadlineUtc = targetValue;
    g_targetLocal = target;
    g_statusText = L"Изключването е планирано успешно.";

    UpdateDisplay(hwnd);
}

void CancelScheduledShutdown(HWND hwnd)
{
    if (!RunShutdownCommand(L"/a"))
    {
        MessageBoxW(
            hwnd,
            L"Няма активно планирано изключване или Windows не успя да го отмени.",
            L"Shutdown Timer",
            MB_OK | MB_ICONINFORMATION
        );
        return;
    }

    g_shutdownScheduled = false;
    g_deadlineUtc = 0;
    g_statusText = L"Планираното изключване е отменено.";

    UpdateDisplay(hwnd);
}

void DrawRoundedPanel(
    HDC hdc,
    const RECT& rect,
    COLORREF fillColor,
    COLORREF borderColor)
{
    HBRUSH brush = CreateSolidBrush(fillColor);
    HPEN pen = CreatePen(PS_SOLID, 1, borderColor);

    HGDIOBJ oldBrush = SelectObject(hdc, brush);
    HGDIOBJ oldPen = SelectObject(hdc, pen);

    RoundRect(
        hdc,
        rect.left,
        rect.top,
        rect.right,
        rect.bottom,
        16,
        16
    );

    SelectObject(hdc, oldBrush);
    SelectObject(hdc, oldPen);

    DeleteObject(brush);
    DeleteObject(pen);
}

void DrawCenteredText(
    HDC hdc,
    const wchar_t* text,
    const RECT& rect,
    HFONT font,
    COLORREF color,
    UINT format)
{
    HGDIOBJ oldFont = SelectObject(hdc, font);
    SetBkMode(hdc, TRANSPARENT);
    SetTextColor(hdc, color);

    RECT textRect = rect;
    DrawTextW(hdc, text, -1, &textRect, format);

    SelectObject(hdc, oldFont);
}

void DrawPanelContent(
    HDC hdc,
    const RECT& panel,
    const wchar_t* title,
    const std::wstring& value)
{
    RECT titleRect = panel;
    titleRect.top += 5;
    titleRect.bottom = titleRect.top + 21;

    RECT valueRect = panel;
    valueRect.top += 25;
    valueRect.bottom -= 4;

    DrawCenteredText(
        hdc, title, titleRect,
        g_panelTitleFont, APP_COLOR_MUTED,
        DT_CENTER | DT_VCENTER | DT_SINGLELINE
    );

    DrawCenteredText(
        hdc, value.c_str(), valueRect,
        g_panelValueFont, APP_COLOR_TEXT,
        DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS
    );
}

LRESULT CALLBACK DateTimePickerSubclassProc(
    HWND hwnd,
    UINT message,
    WPARAM wParam,
    LPARAM lParam,
    UINT_PTR subclassId,
    DWORD_PTR referenceData)
{
    if (message == WM_PAINT)
    {
        // Let the native date/time picker draw its frame and drop-down button first.
        LRESULT result = DefSubclassProc(hwnd, message, wParam, lParam);

        if (g_pickerFont)
        {
            SYSTEMTIME value{};
            if (DateTime_GetSystemtime(hwnd, &value) == GDT_VALID)
            {
                wchar_t text[64]{};

                if (GetDlgCtrlID(hwnd) == ID_DATE)
                {
                    swprintf_s(
                        text, L"%02u.%02u.%04u",
                        value.wDay, value.wMonth, value.wYear
                    );
                }
                else if (GetDlgCtrlID(hwnd) == ID_TIME)
                {
                    swprintf_s(
                        text, L"%02u:%02u",
                        value.wHour, value.wMinute
                    );
                }

                RECT client{};
                GetClientRect(hwnd, &client);

                // Reserve the native button area, but center the value
                // relative to the complete control width.
                int buttonWidth = GetSystemMetrics(SM_CXVSCROLL);
                RECT textClip{
                    1,
                    1,
                    client.right - buttonWidth,
                    client.bottom - 1
                };

                RECT centeredRect = client;
                InflateRect(&centeredRect, -1, -1);

                HDC hdc = GetDC(hwnd);
                if (hdc)
                {
                    int saved = SaveDC(hdc);

                    IntersectClipRect(
                        hdc,
                        textClip.left,
                        textClip.top,
                        textClip.right,
                        textClip.bottom
                    );

                    SetBkMode(hdc, OPAQUE);
                    SetBkColor(hdc, GetSysColor(COLOR_WINDOW));
                    SetTextColor(hdc, GetSysColor(COLOR_WINDOWTEXT));

                    HGDIOBJ oldFont = SelectObject(hdc, g_pickerFont);

                    // Clear only the text portion, then draw it centered
                    // horizontally and vertically in the whole picker.
                    RECT clearRect = textClip;
                    FillRect(hdc, &clearRect, GetSysColorBrush(COLOR_WINDOW));

                    DrawTextW(
                        hdc,
                        text,
                        -1,
                        &centeredRect,
                        DT_CENTER | DT_VCENTER | DT_SINGLELINE
                    );

                    SelectObject(hdc, oldFont);
                    RestoreDC(hdc, saved);
                    ReleaseDC(hwnd, hdc);
                }
            }
        }

        return result;
    }

    if (message == WM_NCDESTROY)
        RemoveWindowSubclass(hwnd, DateTimePickerSubclassProc, subclassId);

    return DefSubclassProc(hwnd, message, wParam, lParam);
}

void DrawButton(const DRAWITEMSTRUCT* item)
{
    if (!item || !item->hDC)
        return;

    HDC hdc = item->hDC;
    RECT rect = item->rcItem;

    bool isStart = item->CtlID == ID_START;
    bool pressed = (item->itemState & ODS_SELECTED) != 0;
    bool disabled = (item->itemState & ODS_DISABLED) != 0;

    COLORREF fillColor;

    if (disabled)
        fillColor = RGB(175, 180, 190);
    else if (isStart)
        fillColor = pressed ? APP_COLOR_BLUE_PRESSED : APP_COLOR_BLUE;
    else
        fillColor = pressed ? APP_COLOR_GRAY_PRESSED : APP_COLOR_GRAY;

    HBRUSH brush = CreateSolidBrush(fillColor);
    HPEN pen = CreatePen(PS_SOLID, 1, fillColor);

    HGDIOBJ oldBrush = SelectObject(hdc, brush);
    HGDIOBJ oldPen = SelectObject(hdc, pen);

    RoundRect(
        hdc,
        rect.left + 1,
        rect.top + 1,
        rect.right - 1,
        rect.bottom - 1,
        12,
        12
    );

    SelectObject(hdc, oldBrush);
    SelectObject(hdc, oldPen);

    DeleteObject(brush);
    DeleteObject(pen);

    wchar_t text[100]{};
    GetWindowTextW(item->hwndItem, text, 100);

    DrawCenteredText(
        hdc,
        text,
        rect,
        g_buttonFont,
        RGB(255, 255, 255),
        DT_CENTER | DT_VCENTER | DT_SINGLELINE
    );
}

void LayoutControls(HWND hwnd)
{
    const int margin = 24;
    const int labelWidth = 165;
    const int gap = 12;

    RECT client{};
    GetClientRect(hwnd, &client);

    int width = client.right - client.left;
    int pickerX = margin + labelWidth + gap;
    int pickerWidth = width - pickerX - margin;

    MoveWindow(
        GetDlgItem(hwnd, 2001),
        margin, 25, labelWidth, 30, TRUE
    );

    MoveWindow(
        g_datePicker,
        pickerX, 25, pickerWidth, 30, TRUE
    );

    MoveWindow(
        GetDlgItem(hwnd, 2002),
        margin, 67, labelWidth, 30, TRUE
    );

    MoveWindow(
        g_timePicker,
        pickerX, 67, pickerWidth, 30, TRUE
    );

    int panelWidth = width - margin * 2;

    RECT summaryPanel{ margin, 116, margin + panelWidth, 174 };
    RECT countdownPanel{ margin, 188, margin + panelWidth, 246 };

    MoveWindow(
        g_startButton,
        margin, 264, (panelWidth - 14) / 2, 44, TRUE
    );

    MoveWindow(
        g_cancelButton,
        margin + (panelWidth - 14) / 2 + 14,
        264, (panelWidth - 14) / 2, 44, TRUE
    );

    InvalidateRect(hwnd, nullptr, FALSE);
}

LRESULT CALLBACK WndProc(
    HWND hwnd,
    UINT message,
    WPARAM wParam,
    LPARAM lParam)
{
    switch (message)
    {
    case WM_CREATE:
    {
        g_labelFont = CreateFontW(
            -17, 0, 0, 0, FW_NORMAL,
            FALSE, FALSE, FALSE, DEFAULT_CHARSET,
            OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
            CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE,
            L"Segoe UI"
        );

        // Slightly larger font for the date and time selectors.
        g_pickerFont = CreateFontW(
            -18, 0, 0, 0, FW_NORMAL,
            FALSE, FALSE, FALSE, DEFAULT_CHARSET,
            OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
            CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE,
            L"Segoe UI"
        );

        g_buttonFont = CreateFontW(
            -17, 0, 0, 0, FW_SEMIBOLD,
            FALSE, FALSE, FALSE, DEFAULT_CHARSET,
            OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
            CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE,
            L"Segoe UI"
        );

        g_panelTitleFont = CreateFontW(
            -15, 0, 0, 0, FW_NORMAL,
            FALSE, FALSE, FALSE, DEFAULT_CHARSET,
            OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
            CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE,
            L"Segoe UI"
        );

        g_panelValueFont = CreateFontW(
            -17, 0, 0, 0, FW_SEMIBOLD,
            FALSE, FALSE, FALSE, DEFAULT_CHARSET,
            OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
            CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE,
            L"Segoe UI"
        );

        g_footerFont = CreateFontW(
            -14, 0, 0, 0, FW_NORMAL,
            FALSE, FALSE, FALSE, DEFAULT_CHARSET,
            OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
            CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE,
            L"Segoe UI"
        );

        CreateWindowW(
            L"STATIC",
            L"Дата на изключване:",
            WS_CHILD | WS_VISIBLE | SS_RIGHT | SS_CENTERIMAGE,
            0, 0, 0, 0,
            hwnd, (HMENU)2001, g_hInst, nullptr
        );

        CreateWindowW(
            L"STATIC",
            L"Час на изключване:",
            WS_CHILD | WS_VISIBLE | SS_RIGHT | SS_CENTERIMAGE,
            0, 0, 0, 0,
            hwnd, (HMENU)2002, g_hInst, nullptr
        );

        g_datePicker = CreateWindowExW(
            0, DATETIMEPICK_CLASSW, L"",
            WS_CHILD | WS_VISIBLE | WS_TABSTOP | DTS_SHORTDATEFORMAT,
            0, 0, 0, 0,
            hwnd, (HMENU)ID_DATE, g_hInst, nullptr
        );

        g_timePicker = CreateWindowExW(
            0, DATETIMEPICK_CLASSW, L"",
            WS_CHILD | WS_VISIBLE | WS_TABSTOP | DTS_TIMEFORMAT,
            0, 0, 0, 0,
            hwnd, (HMENU)ID_TIME, g_hInst, nullptr
        );

        g_startButton = CreateWindowW(
            L"BUTTON", L"Стартирай",
            WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW,
            0, 0, 0, 0,
            hwnd, (HMENU)ID_START, g_hInst, nullptr
        );

        g_cancelButton = CreateWindowW(
            L"BUTTON", L"Отмени",
            WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW,
            0, 0, 0, 0,
            hwnd, (HMENU)ID_CANCEL, g_hInst, nullptr
        );

        SendMessageW(
            GetDlgItem(hwnd, 2001),
            WM_SETFONT, (WPARAM)g_labelFont, TRUE
        );

        SendMessageW(
            GetDlgItem(hwnd, 2002),
            WM_SETFONT, (WPARAM)g_labelFont, TRUE
        );

        // Apply the same larger font to both native date/time controls.
        SendMessageW(g_datePicker, WM_SETFONT, (WPARAM)g_pickerFont, TRUE);
        SendMessageW(g_timePicker, WM_SETFONT, (WPARAM)g_pickerFont, TRUE);

        // Subclass the native controls so their displayed values can be
        // painted in the exact center without changing their height or buttons.
        SetWindowSubclass(
            g_datePicker, DateTimePickerSubclassProc, ID_DATE, 0
        );
        SetWindowSubclass(
            g_timePicker, DateTimePickerSubclassProc, ID_TIME, 0
        );

        DateTime_SetFormat(g_datePicker, L"dd'.'MM'.'yyyy");
        DateTime_SetFormat(g_timePicker, L"HH':'mm");

        SYSTEMTIME now{};
        GetLocalTime(&now);

        DateTime_SetSystemtime(g_datePicker, GDT_VALID, &now);
        DateTime_SetSystemtime(g_timePicker, GDT_VALID, &now);


        LayoutControls(hwnd);
        SetTimer(hwnd, TIMER_ID, 1000, nullptr);

        return 0;
    }

    case WM_ERASEBKGND:
    {
        RECT rect{};
        GetClientRect(hwnd, &rect);

        HBRUSH brush = CreateSolidBrush(APP_COLOR_BACKGROUND);
        FillRect((HDC)wParam, &rect, brush);
        DeleteObject(brush);

        return 1;
    }

    case WM_PAINT:
    {
        PAINTSTRUCT ps{};
        HDC hdc = BeginPaint(hwnd, &ps);

        RECT client{};
        GetClientRect(hwnd, &client);

        HBRUSH background = CreateSolidBrush(APP_COLOR_BACKGROUND);
        FillRect(hdc, &client, background);
        DeleteObject(background);

        const int margin = 24;
        int width = client.right - client.left;
        int panelWidth = width - margin * 2;

        RECT summaryPanel{ margin, 116, margin + panelWidth, 174 };
        RECT countdownPanel{ margin, 188, margin + panelWidth, 246 };
        RECT statusPanel{ margin, 326, margin + panelWidth, 378 };

        DrawRoundedPanel(
            hdc, summaryPanel,
            APP_COLOR_PANEL, APP_COLOR_PANEL_BORDER
        );

        DrawRoundedPanel(
            hdc, countdownPanel,
            APP_COLOR_PANEL, APP_COLOR_PANEL_BORDER
        );

        COLORREF statusFill = g_shutdownScheduled
            ? APP_COLOR_GREEN : RGB(239, 243, 249);

        COLORREF statusBorder = g_shutdownScheduled
            ? APP_COLOR_GREEN_BORDER : APP_COLOR_PANEL_BORDER;

        if (g_statusText.find(L"не успя") != std::wstring::npos)
        {
            statusFill = APP_COLOR_RED;
            statusBorder = APP_COLOR_RED_BORDER;
        }

        DrawRoundedPanel(hdc, statusPanel, statusFill, statusBorder);

        std::wstring summaryValue;
        std::wstring countdownValue;

        if (g_shutdownScheduled)
        {
            FILETIME nowFileTime{};
            GetSystemTimeAsFileTime(&nowFileTime);

            ULONGLONG now = FileTimeToULL(nowFileTime);

            if (now < g_deadlineUtc)
            {
                ULONGLONG remaining =
                    (g_deadlineUtc - now + 9999999ULL) / 10000000ULL;

                summaryValue = FormatDateTime(g_targetLocal);
                countdownValue = FormatRemaining(remaining);
            }
            else
            {
                summaryValue = FormatDateTime(g_targetLocal);
                countdownValue = L"Изключването предстои.";
            }
        }
        else
        {
            SYSTEMTIME target{};
            ULONGLONG targetValue = 0;

            if (GetTargetTime(target, targetValue))
            {
                FILETIME nowFileTime{};
                GetSystemTimeAsFileTime(&nowFileTime);

                ULONGLONG now = FileTimeToULL(nowFileTime);

                if (targetValue > now)
                {
                    ULONGLONG remaining =
                        (targetValue - now + 9999999ULL) / 10000000ULL;

                    summaryValue = FormatDateTime(target);
                    countdownValue = FormatRemaining(remaining);
                }
                else
                {
                    summaryValue = L"Избери бъдеща дата и час.";
                    countdownValue = L"";
                }
            }
            else
            {
                summaryValue = L"Провери избраната дата и час.";
                countdownValue = L"";
            }
        }

        DrawPanelContent(
            hdc, summaryPanel,
            L"Изключване на:", summaryValue
        );

        DrawPanelContent(
            hdc, countdownPanel,
            L"Оставащо време:", countdownValue
        );

        RECT statusTextRect = statusPanel;
        InflateRect(&statusTextRect, -12, -5);

        DrawCenteredText(
            hdc,
            g_statusText.c_str(),
            statusTextRect,
            g_panelTitleFont,
            APP_COLOR_TEXT,
            DT_CENTER | DT_VCENTER | DT_WORDBREAK
        );

        RECT footerRect{ 0, 389, width, 414 };

        DrawCenteredText(
            hdc,
            L"Създадено от Acidlord",
            footerRect,
            g_footerFont,
            APP_COLOR_MUTED,
            DT_CENTER | DT_VCENTER | DT_SINGLELINE
        );

        EndPaint(hwnd, &ps);
        return 0;
    }

    case WM_CTLCOLORSTATIC:
    {
        HDC hdc = (HDC)wParam;
        SetBkMode(hdc, TRANSPARENT);
        SetTextColor(hdc, APP_COLOR_TEXT);
        return (LRESULT)GetStockObject(HOLLOW_BRUSH);
    }

    case WM_DRAWITEM:
    {
        DRAWITEMSTRUCT* item = (DRAWITEMSTRUCT*)lParam;

        if (item->CtlID == ID_START || item->CtlID == ID_CANCEL)
        {
            DrawButton(item);
            return TRUE;
        }

        break;
    }

    case WM_SIZE:
        LayoutControls(hwnd);
        return 0;

    case WM_COMMAND:
        switch (LOWORD(wParam))
        {
        case ID_START:
            StartShutdown(hwnd);
            return 0;

        case ID_CANCEL:
            CancelScheduledShutdown(hwnd);
            return 0;
        }
        break;

    case WM_NOTIFY:
    {
        LPNMHDR header = (LPNMHDR)lParam;

        if ((header->idFrom == ID_DATE || header->idFrom == ID_TIME) &&
            header->code == DTN_DATETIMECHANGE)
        {
            InvalidateRect((HWND)header->hwndFrom, nullptr, TRUE);
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }

        break;
    }

    case WM_TIMER:
        if (wParam == TIMER_ID)
            InvalidateRect(hwnd, nullptr, FALSE);
        return 0;

    case WM_DESTROY:
        KillTimer(hwnd, TIMER_ID);

        if (g_labelFont) DeleteObject(g_labelFont);
        if (g_pickerFont) DeleteObject(g_pickerFont);
        if (g_buttonFont) DeleteObject(g_buttonFont);
        if (g_panelTitleFont) DeleteObject(g_panelTitleFont);
        if (g_panelValueFont) DeleteObject(g_panelValueFont);
        if (g_footerFont) DeleteObject(g_footerFont);

        PostQuitMessage(0);
        return 0;
    }

    return DefWindowProcW(hwnd, message, wParam, lParam);
}

int WINAPI wWinMain(
    _In_ HINSTANCE hInstance,
    _In_opt_ HINSTANCE hPrevInstance,
    _In_ LPWSTR lpCmdLine,
    _In_ int nCmdShow)
{
    (void)hPrevInstance;
    (void)lpCmdLine;

    g_hInst = hInstance;

    INITCOMMONCONTROLSEX controls{};
    controls.dwSize = sizeof(controls);
    controls.dwICC = ICC_DATE_CLASSES;

    if (!InitCommonControlsEx(&controls))
        return 1;

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(WNDCLASSEXW);
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInstance;
    wc.hIcon = LoadIconW(
        hInstance, MAKEINTRESOURCE(IDI_SHUTDOWNTIMER)
    );
    wc.hIconSm = LoadIconW(
        hInstance, MAKEINTRESOURCE(IDI_SMALL)
    );
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    wc.lpszClassName = CLASS_NAME;

    if (!RegisterClassExW(&wc))
        return 1;

    RECT windowRect{ 0, 0, 520, 430 };

    AdjustWindowRect(
        &windowRect,
        WS_OVERLAPPED | WS_CAPTION |
        WS_SYSMENU | WS_MINIMIZEBOX,
        FALSE
    );

    HWND hwnd = CreateWindowExW(
        0,
        CLASS_NAME,
        L"Shutdown Timer v1.0.0",
        WS_OVERLAPPED | WS_CAPTION |
        WS_SYSMENU | WS_MINIMIZEBOX,
        CW_USEDEFAULT,
        CW_USEDEFAULT,
        windowRect.right - windowRect.left,
        windowRect.bottom - windowRect.top,
        nullptr,
        nullptr,
        hInstance,
        nullptr
    );

    if (!hwnd)
        return 1;

    ShowWindow(hwnd, nCmdShow);
    UpdateWindow(hwnd);

    MSG msg{};

    while (GetMessageW(&msg, nullptr, 0, 0) > 0)
    {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    return (int)msg.wParam;
}
