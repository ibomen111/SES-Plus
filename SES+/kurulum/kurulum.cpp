// SES+ kurulumu (Setup SES+.exe) ve kaldırıcısı (Uninstall SES+.exe, -DUNINSTALL ile derlenir).
#ifndef UNICODE
#define UNICODE
#define _UNICODE
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <windowsx.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shlwapi.h>
#include <objbase.h>
#include <objidl.h>
#include <wtsapi32.h>
#include <aclapi.h>
#include <algorithm>
#include <cmath>
#include <cwchar>
#include <string>
#include <vector>
namespace Gdiplus { using std::min; using std::max; }
#include <gdiplus.h>

using std::wstring;

#ifdef UNINSTALL
static const bool UNINSTALLER = true;
static const wchar_t *CLASS_NAME = L"SesPlusKaldirici";
static const wchar_t *MUTEX_NAME = L"Local\\SesPlusKaldirici";
static const int WIN_H = 260;
#else
static const bool UNINSTALLER = false;
static const wchar_t *CLASS_NAME = L"SesPlusKurulum";
static const wchar_t *MUTEX_NAME = L"Local\\SesPlusKurulum";
static const int WIN_H = 600;
#endif
static const int WIN_W = 460;
static const wchar_t *UNINSTALL_KEY = L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\SES+";
static const wchar_t *RUN_KEY = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
static const wchar_t *GITHUB_URL = L"https://github.com/ibomen111";
static const wchar_t *APP_EXE = L"SES+.exe";
static const wchar_t *UNINSTALL_EXE = L"Uninstall SES+.exe";
static const wchar_t *MARKER = L"Build\\SES+.install";
static const wchar_t *LICENSE = L"Build\\GitHub icon license.txt";
static const wchar_t *VERSION = L"1.0";
// programın (bütün sürümlerinin) gizli ana pencere sınıfları
static const wchar_t *APP_CLASSES[] = {L"SesDugmesiAna", L"SesDugmesi2Ana", L"SesDugmesi3Ana", L"SesPlusAna",
    L"SesPlusAna5", L"SesPlusAna6", L"SesPlusAna7", L"SesPlusAna8", L"SesPlusAna9", L"SesPlusAna10",
    L"SesPlusAna11", L"SesPlusAna12", L"SesPlusAna13", L"SesPlusAna14",
    L"SesPlusAna15"};

enum { WM_SHAKE = WM_APP + 20 };
enum { TIMER_SHAKE = 1, TIMER_WORK, TIMER_TOGGLE, TIMER_CLOSE };

#include "metin.h"

static HINSTANCE g_inst;
static HWND g_win;
static double g_scale = 1;
static int px(int v) { return (int)lround(v * g_scale); }
static wstring g_target;   // zamanlanmış görevin çalıştıracağı exe

#include "ortak.h"

// --------------------------------------------------------------------------- metin ve renkler
static const COLORREF BLACK = RGB(0, 0, 0), WHITE = RGB(255, 255, 255), GREEN = RGB(0, 255, 0), RED = RGB(255, 0, 0);
static int g_lang = 0;
static wstring expand(wstring s) {
    size_t p;
    while ((p = s.find(L"{app}")) != wstring::npos) s.replace(p, 5, LANGS[g_lang].app);
    return s;
}
static wstring T(Str s) { return expand(LANGS[g_lang].text[s]); }
static int langIndex(const wstring &code) {
    for (int i = 0; i < LANG_COUNT; i++)
        if (code == LANGS[i].code) return i;
    return 0;
}
static RECT box(int x, int y, int w, int h) { return {px(x), px(y), px(x + w), px(y + h)}; }
static HFONT font(int size) {
    static HFONT cache[200] = {};
    int n = std::min(199, std::max(1, px(size)));
    if (!cache[n])
        cache[n] = CreateFontW(-n, 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, ANTIALIASED_QUALITY, 0, L"Segoe UI");
    return cache[n];
}
static int textWidth(HDC dc, const wstring &s, int size) {
    HGDIOBJ old = SelectObject(dc, font(size));
    SIZE e{};
    GetTextExtentPoint32W(dc, s.c_str(), (int)s.size(), &e);
    SelectObject(dc, old);
    return e.cx;
}
// sığmayan metni küçültür
static void text(HDC dc, const wstring &s, RECT r, int size, COLORREF color, UINT align = DT_CENTER) {
    while (size > 9 && textWidth(dc, s, size) > r.right - r.left) size--;
    paintText(dc, s, r, font(size), color, align | DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS | DT_NOPREFIX);
}
// satırlara bölünen ortalı metin
static void paragraph(HDC dc, const wstring &s, RECT r, int size, COLORREF color) {
    RECT need{};
    for (;; size--) {
        HGDIOBJ old = SelectObject(dc, font(size));
        need = {0, 0, r.right - r.left, 0};
        DrawTextW(dc, s.c_str(), -1, &need, DT_WORDBREAK | DT_CALCRECT | DT_NOPREFIX);
        SelectObject(dc, old);
        if (size <= 9 || (need.bottom <= r.bottom - r.top && need.right <= r.right - r.left)) break;
    }
    r.top += std::max(0L, (r.bottom - r.top - need.bottom) / 2);
    paintText(dc, s, r, font(size), color, DT_WORDBREAK | DT_CENTER | DT_NOPREFIX);
}

// --------------------------------------------------------------------------- dosya ve sistem yardımcıları
static wstring exeFile() {
    wchar_t p[MAX_PATH] = L"";
    GetModuleFileNameW(nullptr, p, MAX_PATH);
    return p;
}
static wstring parent(const wstring &p) { return p.substr(0, p.find_last_of(L'\\')); }
static bool exists(const wstring &p) { return GetFileAttributesW(p.c_str()) != INVALID_FILE_ATTRIBUTES; }
static wstring folder(int csidl) {
    wchar_t p[MAX_PATH] = L"";
    SHGetFolderPathW(nullptr, csidl, nullptr, SHGFP_TYPE_CURRENT, p);
    return p;
}
static std::string readBytes(const wstring &path) {
    HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) return "";
    DWORD size = GetFileSize(h, nullptr), got = 0;
    std::string b(size <= 1u << 16 ? size : 0, 0);
    if (!b.empty()) ReadFile(h, &b[0], size, &got, nullptr);
    CloseHandle(h);
    b.resize(got);
    return b;
}
// "anahtar=değer" satırı (ASCII)
static wstring value(const std::string &data, const std::string &key) {
    size_t p = data.find("\n" + key + "=");
    if (p == std::string::npos) return L"";
    p += key.size() + 2;
    wstring r;
    while (p < data.size() && data[p] != '\r' && data[p] != '\n') r += (wchar_t)(unsigned char)data[p++];
    return r;
}
static wstring regText(HKEY root, const wchar_t *key, const wchar_t *name) {
    wchar_t v[1024] = L"";
    DWORD size = sizeof(v);
    if (RegGetValueW(root, key, name, RRF_RT_REG_SZ, nullptr, v, &size) != ERROR_SUCCESS) return L"";
    return v;
}
// Kopyalama, görev ve kısayol için programın çalışan bütün kopyalarını kapatır
static void closeApp() {
    for (const wchar_t *cls : APP_CLASSES) {
        HWND w = FindWindowW(cls, nullptr);
        if (!w) continue;
        DWORD pid = 0;
        GetWindowThreadProcessId(w, &pid);
        HANDLE process = OpenProcess(SYNCHRONIZE | PROCESS_TERMINATE, FALSE, pid);
        PostMessageW(w, WM_CLOSE, 0, 0);
        if (process) {
            if (WaitForSingleObject(process, 4000) == WAIT_TIMEOUT) {
                TerminateProcess(process, 0);
                WaitForSingleObject(process, 2000);
            }
            CloseHandle(process);
        }
    }
}
// oturumu açık olan kullanıcı (onayı başka bir yönetici vermiş olabilir)
static wstring sessionUser() {
    wstring name, domain;
    wchar_t *p = nullptr;
    DWORD n = 0;
    if (WTSQuerySessionInformationW(WTS_CURRENT_SERVER_HANDLE, WTS_CURRENT_SESSION, WTSUserName, &p, &n) && p) {
        name = p;
        WTSFreeMemory(p);
    }
    p = nullptr;
    if (WTSQuerySessionInformationW(WTS_CURRENT_SERVER_HANDLE, WTS_CURRENT_SESSION, WTSDomainName, &p, &n) && p) {
        domain = p;
        WTSFreeMemory(p);
    }
    if (name.empty()) return env(L"USERDOMAIN") + L"\\" + env(L"USERNAME");
    return domain + L"\\" + name;
}
static wstring desktopLink() { return folder(CSIDL_COMMON_DESKTOPDIRECTORY) + L"\\SES+.lnk"; }
static void openLink() {   // explorer üzerinden: tarayıcı yönetici olarak açılmaz
    SetWindowPos(g_win, HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    ShellExecuteW(g_win, L"open", L"explorer.exe", (wstring(L"\"") + GITHUB_URL + L"\"").c_str(), nullptr, SW_SHOWNORMAL);
}

// --------------------------------------------------------------------------- pencere durumu
enum Page { P_LANG, P_WELCOME, P_OPTIONS, P_PROGRESS, P_DONE, P_FAILED, P_UNINSTALL, P_REMOVED };
static Page g_page = UNINSTALLER ? P_UNINSTALL : P_LANG;
static bool g_ask = false;          // "devam etmek istiyor musunuz"
static bool g_desktop = true, g_run = true, g_startupFailed = false, g_working = false;
static double g_anim = 1.0;         // iPhone tipi anahtarın konumu
static double g_percent = 0;
static wstring g_dir;               // kurulum klasörü
enum { Z_CLOSE = 1, Z_LANG, Z_LANGBUTTON, Z_INSTALL, Z_LINK, Z_CHANGE, Z_TOGGLE, Z_BACK, Z_GO, Z_CANCEL, Z_YES, Z_NO,
       Z_FINISH, Z_REMOVE };
struct Zone { RECT r; int id, arg; };
static std::vector<Zone> g_zones;
static int g_hover = -1, g_focus = -1;

static bool zone(RECT r, int id, int arg = 0) {
    int i = (int)g_zones.size();
    g_zones.push_back({r, id, arg});
    return i == g_hover || i == g_focus;
}
static int thickness(bool hot) { return hot ? std::max(2, px(3)) : std::max(1, px(1)); }
static void outline(HDC dc, RECT r, const wstring &label, int size, int id, int arg = 0, bool on = false) {
    bool hot = zone(r, id, arg);
    panel(dc, r, on ? WHITE : BLACK, WHITE, thickness(hot), px(10));
    text(dc, label, r, size, on ? BLACK : WHITE);
}
static void solid(HDC dc, RECT r, COLORREF fill_, const wstring &label, int size, int id) {
    bool hot = zone(r, id);
    panel(dc, r, fill_, WHITE, hot ? std::max(2, px(3)) : 0, px(12));
    text(dc, label, r, size, BLACK);
}
static void toggleRow(HDC dc, int y, const wstring &label, bool on) {
    bool hot = zone(box(24, y, 412, 44), Z_TOGGLE);
    if (hot) frame(dc, box(20, y, 420, 44), WHITE, std::max(1, px(1)));
    text(dc, label, box(28, y, 336, 44), 15, WHITE, DT_LEFT);
    (void)on;
    RECT r = box(380, y + 7, 52, 30);
    int w = r.right - r.left, h = r.bottom - r.top, gap = std::max(2, px(2));
    double e = g_anim * g_anim * (3 - 2 * g_anim);
    COLORREF track = RGB((int)lround(255 * (1 - e)), (int)lround(255 * e), 0);
    roundFill(dc, r, track, h / 2);
    int size = h - 2 * gap, stretch = (int)(sin(g_anim * 3.14159265358979) * h * 0.3);
    int left = r.left + gap + (int)lround(e * (w - 2 * gap - size - stretch));
    roundFill(dc, {left, r.top + gap, left + size + stretch, r.top + gap + size}, WHITE, size / 2);
}
static void header(HDC dc, RECT rc, const wstring &title, bool close) {
    text(dc, title, box(52, 4, 356, 46), 22, WHITE);
    if (close) {
        RECT r = box(412, 8, 36, 36);
        bool hot = zone(r, Z_CLOSE);
        if (hot) roundFill(dc, r, RED, px(9));
        text(dc, L"×", box(412, 7, 36, 36), 28, hot ? BLACK : WHITE);
    }
    fill(dc, {std::max(1, px(1)), px(52), rc.right - std::max(1, px(1)), px(52) + std::max(1, px(1))}, WHITE);
}
static void flagImage(HDC dc, int lang, RECT r) {
    static Gdiplus::GpImage *images[LANG_COUNT] = {};
    if (!images[lang]) {
        wstring name = L"FLAG_";
        for (const wchar_t *c = LANGS[lang].code; *c; c++) name += (wchar_t)towupper(*c);
        std::string png = resourceBytes(name);
        IStream *s = png.empty() ? nullptr : SHCreateMemStream((const BYTE *)png.data(), (UINT)png.size());
        if (s) Gdiplus::DllExports::GdipLoadImageFromStream(s, &images[lang]);
    }
    Gdiplus::GpGraphics *g = nullptr;
    if (images[lang] && Gdiplus::DllExports::GdipCreateFromHDC(dc, &g) == Gdiplus::Ok) {
        Gdiplus::DllExports::GdipSetInterpolationMode(g, Gdiplus::InterpolationModeHighQualityBicubic);
        Gdiplus::DllExports::GdipSetPixelOffsetMode(g, Gdiplus::PixelOffsetModeHighQuality);
        Gdiplus::DllExports::GdipDrawImageRectI(g, images[lang], r.left, r.top, r.right - r.left, r.bottom - r.top);
        Gdiplus::DllExports::GdipDeleteGraphics(g);
    }
}

// --------------------------------------------------------------------------- ekranlar
static void paintLanguages(HDC dc, RECT rc) {
    header(dc, rc, L"SES+ SETUP", true);
    for (int i = 0; i < LANG_COUNT; i++) {
        int x = 16 + (i % 2) * 217, y = 78 + (i / 2) * 50;
        RECT r = box(x, y, 211, 44);
        bool hot = zone(r, Z_LANG, i), on = i == g_lang;
        panel(dc, r, on ? WHITE : BLACK, WHITE, thickness(hot), px(10));
        RECT f = box(x + 10, y + 12, 30, 20);
        flagImage(dc, i, f);
        frame(dc, f, RGB(136, 136, 136), 1);
        text(dc, LANGS[i].name, box(x + 48, y, 156, 44), 13, on ? BLACK : WHITE, DT_LEFT);
    }
}
static void paintWelcome(HDC dc, RECT rc) {
    header(dc, rc, T(S_title), true);
    paintKnob(dc, px(230), px(154), px(160), WHITE, 315, true);
    text(dc, LANGS[g_lang].app, box(24, 244, 412, 52), 42, WHITE);
    wstring who = T(S_programmer) + L": IBOMEN111";
    int width = std::min(400, (int)ceil(textWidth(dc, who, 14) / g_scale) + 28), left = 230 - width / 2;
    RECT link = box(left - 8, 304, width + 16, 44);
    if (zone(link, Z_LINK)) panel(dc, link, BLACK, WHITE, std::max(1, px(1)), px(10));
    github(dc, box(left, 316, 20, 20), WHITE);
    text(dc, who, box(left + 28, 304, width - 28 + 4, 44), 14, WHITE, DT_LEFT);
    RECT lang = box(118, 360, 224, 44);
    bool hot = zone(lang, Z_LANGBUTTON);
    panel(dc, lang, BLACK, WHITE, thickness(hot), px(10));
    flagImage(dc, g_lang, box(130, 372, 30, 20));
    text(dc, LANGS[g_lang].name, box(166, 360, 144, 44), 15, WHITE);
    text(dc, L"›", box(314, 358, 20, 44), 20, WHITE);
    solid(dc, box(24, 517, 412, 60), GREEN, T(S_install), 24, Z_INSTALL);
}
static void paintOptions(HDC dc, RECT rc) {
    header(dc, rc, T(S_title), true);
    text(dc, T(S_folder), box(24, 76, 412, 22), 15, WHITE, DT_LEFT);
    RECT path = box(24, 108, 292, 44);
    panel(dc, path, BLACK, WHITE, std::max(1, px(1)), px(10));
    RECT in = box(36, 108, 268, 44);
    wstring shown = g_dir;
    CharUpperW(&shown[0]);
    paintText(dc, shown, in, font(14), WHITE, DT_SINGLELINE | DT_VCENTER | DT_PATH_ELLIPSIS | DT_NOPREFIX);
    outline(dc, box(324, 108, 112, 44), T(S_change), 14, Z_CHANGE);
    toggleRow(dc, 190, T(S_desktop), g_desktop);
    panel(dc, box(24, 252, 412, 84), BLACK, WHITE, std::max(1, px(1)), px(10));
    paragraph(dc, T(S_note), box(40, 258, 380, 72), 13, RED);
    RECT back = box(24, 519, 200, 56);
    bool hot = zone(back, Z_BACK);
    panel(dc, back, BLACK, WHITE, thickness(hot), px(12));
    text(dc, T(S_back), back, 22, WHITE);
    solid(dc, box(236, 519, 200, 56), GREEN, T(S_install), 22, Z_GO);
}
static void paintProgress(HDC dc, RECT rc) {
    header(dc, rc, T(S_title), false);
    if (g_ask) {
        panel(dc, box(24, 228, 412, 196), BLACK, WHITE, std::max(2, px(2)), px(14));
        paragraph(dc, T(S_ask), box(44, 250, 372, 68), 20, WHITE);
        solid(dc, box(44, 346, 180, 56), RED, T(S_no), 22, Z_NO);
        solid(dc, box(236, 346, 180, 56), GREEN, T(S_yes), 22, Z_YES);
        return;
    }
    paintKnob(dc, px(230), px(176), px(160), WHITE, 315, true);
    text(dc, T(S_installing), box(24, 270, 412, 26), 18, WHITE);
    text(dc, L"%" + std::to_wstring((int)g_percent), box(24, 306, 412, 66), 56, WHITE);
    RECT bar = box(24, 388, 412, 14);
    panel(dc, bar, BLACK, WHITE, std::max(1, px(1)), px(7));
    if (g_percent >= 3) {
        RECT f = bar;
        f.right = f.left + (int)((bar.right - bar.left) * g_percent / 100);
        roundFill(dc, f, WHITE, px(7));
    }
    text(dc, T(S_copying), box(24, 414, 412, 22), 13, WHITE);
    solid(dc, box(24, 519, 412, 56), RED, T(S_cancel), 22, Z_CANCEL);
}
static void paintDone(HDC dc, RECT rc) {
    header(dc, rc, T(S_title), false);
    RECT circle = box(155, 108, 150, 150);
    double half = (circle.right - circle.left) / 2.0;
    shape(dc, circle, GREEN, [=](double x, double y) {
        double u = x / half - 1, v = y / half - 1, d = sqrt(u * u + v * v);
        if (d <= 0.987 && d >= 0.88) return true;
        auto stroke = [&](double ax, double ay, double bx, double by) {   // kalın çizgi parçası
            double dx = bx - ax, dy = by - ay, t = std::max(0.0, std::min(1.0, ((u - ax) * dx + (v - ay) * dy) / (dx * dx + dy * dy)));
            double ex = u - ax - t * dx, ey = v - ay - t * dy;
            return ex * ex + ey * ey <= 0.093 * 0.093;
        };
        return stroke(-0.44, 0.04, -0.12, 0.36) || stroke(-0.12, 0.36, 0.47, -0.31);
    });
    text(dc, T(S_done), box(24, 282, 412, 40), 30, GREEN);
    paragraph(dc, T(S_tray), box(24, 332, 412, 40), 14, WHITE);
    if (g_startupFailed) paragraph(dc, T(S_nostart), box(24, 376, 412, 50), 13, RED);
    toggleRow(dc, 445, T(S_run), g_run);
    solid(dc, box(24, 515, 412, 60), GREEN, T(S_finish), 24, Z_FINISH);
}
static void paintFailed(HDC dc, RECT rc) {
    header(dc, rc, T(UNINSTALLER ? S_untitle : S_title), true);
    paragraph(dc, T(S_failed), box(24, UNINSTALLER ? 80 : 240, 412, 80), 20, RED);
}
static void paintUninstall(HDC dc, RECT rc) {
    header(dc, rc, T(S_untitle), false);
    if (g_page == P_REMOVED) {
        paragraph(dc, T(S_removed), box(24, 90, 412, 120), 20, WHITE);
        return;
    }
    paragraph(dc, T(S_warning), box(24, 74, 412, 82), 17, RED);
    RECT no = box(24, 179, 200, 56);
    bool hot = zone(no, Z_CLOSE);
    panel(dc, no, BLACK, WHITE, thickness(hot), px(12));
    text(dc, T(S_cancel), no, 22, WHITE);
    solid(dc, box(236, 179, 200, 56), RED, T(S_remove), 22, Z_REMOVE);
}
static void render() {
    present(g_win, px(WIN_W), px(WIN_H), px(16), BLACK, [](HDC dc, RECT rc) {
        g_zones.clear();
        panel(dc, rc, BLACK, WHITE, std::max(1, px(1)), px(16));
        switch (g_page) {
        case P_LANG: paintLanguages(dc, rc); break;
        case P_WELCOME: paintWelcome(dc, rc); break;
        case P_OPTIONS: paintOptions(dc, rc); break;
        case P_PROGRESS: paintProgress(dc, rc); break;
        case P_DONE: paintDone(dc, rc); break;
        case P_FAILED: paintFailed(dc, rc); break;
        case P_UNINSTALL: case P_REMOVED: paintUninstall(dc, rc); break;
        }
    });
}
static void go(Page p) {
    g_page = p;
    g_hover = g_focus = -1;
    SetWindowTextW(g_win, T(UNINSTALLER ? S_untitle : S_title).c_str());
    render();
}

// --------------------------------------------------------------------------- kurulum
#ifndef UNINSTALL
static bool writeResource(const wstring &path, const wchar_t *resource) {
    std::string b = resourceBytes(resource);
    DeleteFileW(path.c_str());   // var olan bir bağlantının üstüne yazılmasın
    HANDLE h = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (b.empty() || h == INVALID_HANDLE_VALUE) return false;
    DWORD put = 0;
    bool ok = WriteFile(h, b.data(), (DWORD)b.size(), &put, nullptr) && put == b.size();
    CloseHandle(h);
    return ok;
}
// program bu dosyayı görünce kurulu olduğunu anlar; ayarlarını %APPDATA%\SES+ içinde tutar
static bool writeMarker(const wstring &dir) {
    FILETIME now;
    GetSystemTimeAsFileTime(&now);
    wstring s = L"; SES+\r\nstamp=" + std::to_wstring(now.dwLowDateTime) + L"\r\nlanguage=" + LANGS[g_lang].code +
                L"\r\ncomputer=" + (g_startupFailed ? L"" : env(L"COMPUTERNAME")) + L"\r\n";
    int n = WideCharToMultiByte(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0, nullptr, nullptr);
    std::string b(n, 0);
    WideCharToMultiByte(CP_UTF8, 0, s.data(), (int)s.size(), &b[0], n, nullptr, nullptr);
    DeleteFileW((dir + L"\\" + MARKER).c_str());
    HANDLE h = CreateFileW((dir + L"\\" + MARKER).c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    DWORD put = 0;
    bool ok = WriteFile(h, b.data(), (DWORD)b.size(), &put, nullptr) && put == b.size();
    CloseHandle(h);
    return ok;
}
static bool createShortcut(const wstring &link, const wstring &target) {
    IShellLinkW *s = nullptr;
    if (FAILED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_IShellLinkW, (void **)&s))) return false;
    s->SetPath(target.c_str());
    s->SetWorkingDirectory(parent(target).c_str());
    s->SetDescription(L"SES+");
    IPersistFile *f = nullptr;
    bool ok = SUCCEEDED(s->QueryInterface(IID_IPersistFile, (void **)&f)) && SUCCEEDED(f->Save(link.c_str(), TRUE));
    if (f) f->Release();
    s->Release();
    return ok;
}
// Windows'un "Uygulamalar" listesindeki kayıt
static bool registerUninstall(const wstring &dir) {
    HKEY k;
    if (RegCreateKeyExW(HKEY_LOCAL_MACHINE, UNINSTALL_KEY, 0, nullptr, 0, KEY_SET_VALUE, nullptr, &k, nullptr)) return false;
    auto put = [&](const wchar_t *name, const wstring &v) {
        return RegSetValueExW(k, name, 0, REG_SZ, (const BYTE *)v.c_str(), (DWORD)((v.size() + 1) * sizeof(wchar_t))) == ERROR_SUCCESS;
    };
    auto number = [&](const wchar_t *name, DWORD v) { RegSetValueExW(k, name, 0, REG_DWORD, (const BYTE *)&v, sizeof(v)); };
    bool ok = put(L"DisplayName", L"SES+") && put(L"DisplayVersion", VERSION) && put(L"Publisher", L"ibomen111") &&
              put(L"InstallLocation", dir) && put(L"DisplayIcon", dir + L"\\" + APP_EXE) &&
              put(L"UninstallString", L"\"" + dir + L"\\" + UNINSTALL_EXE + L"\"") && put(L"URLInfoAbout", GITHUB_URL);
    number(L"NoModify", 1);
    number(L"NoRepair", 1);
    number(L"EstimatedSize", 1100);
    RegCloseKey(k);
    return ok;
}
// Program ayarlarını, yazı tiplerini ve çevirileri Build içinde tutar: yalnız bu klasöre, kurulumu yapan
// kullanıcıya yazma izni verilir. Exe'lerin bulunduğu klasör korumalı kalır.
static bool allowUserWrite(const wstring &dir) {
    // bağlantı (junction) ise izin başka klasöre gitmesin: tutamaç üzerinden bakılıp öyle yazılır
    HANDLE h = CreateFileW(dir.c_str(), READ_CONTROL | WRITE_DAC, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
                           FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    BY_HANDLE_FILE_INFORMATION info{};
    BYTE sid[SECURITY_MAX_SID_SIZE];
    wchar_t domain[256];
    DWORD sidSize = sizeof(sid), domainSize = 256;
    SID_NAME_USE use;
    PACL old = nullptr, acl = nullptr;
    PSECURITY_DESCRIPTOR sd = nullptr;
    bool ok = GetFileInformationByHandle(h, &info) && (info.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) &&
              !(info.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) &&
              LookupAccountNameW(nullptr, sessionUser().c_str(), sid, &sidSize, domain, &domainSize, &use) &&
              GetSecurityInfo(h, SE_FILE_OBJECT, DACL_SECURITY_INFORMATION, nullptr, nullptr, &old, nullptr, &sd) == ERROR_SUCCESS;
    if (ok) {
        EXPLICIT_ACCESSW ea{};
        ea.grfAccessPermissions = FILE_GENERIC_READ | FILE_GENERIC_WRITE | FILE_GENERIC_EXECUTE | DELETE;
        ea.grfAccessMode = GRANT_ACCESS;
        ea.grfInheritance = SUB_CONTAINERS_AND_OBJECTS_INHERIT;
        BuildTrusteeWithSidW(&ea.Trustee, sid);
        ok = SetEntriesInAclW(1, &ea, old, &acl) == ERROR_SUCCESS &&
             SetSecurityInfo(h, SE_FILE_OBJECT, DACL_SECURITY_INFORMATION, nullptr, nullptr, acl, nullptr) == ERROR_SUCCESS;
    }
    if (acl) LocalFree(acl);
    if (sd) LocalFree(sd);
    CloseHandle(h);
    return ok;
}
// Build klasörünü taşınabilir sürümdekiyle aynı dosyalarla hazırlar (programın kendisine yazdırır)
static bool makeBuild(const wstring &app) {
    wstring build = g_dir + L"\\Build";
    DWORD a = GetFileAttributesW(build.c_str());
    if (a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_REPARSE_POINT)) RemoveDirectoryW(build.c_str());
    CreateDirectoryW(build.c_str(), nullptr);
    if (!allowUserWrite(build)) return false;
    wstring line = L"\"" + app + L"\" --build";
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};
    if (!CreateProcessW(app.c_str(), &line[0], nullptr, nullptr, FALSE, 0, nullptr, g_dir.c_str(), &si, &pi)) return false;
    DWORD code = 1;
    WaitForSingleObject(pi.hProcess, 30000);
    GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return code == 0 && exists(build + L"\\Language\\languages.ini");
}
static bool install() {
    closeApp();
    int r = SHCreateDirectoryExW(nullptr, g_dir.c_str(), nullptr);
    if (r != ERROR_SUCCESS && r != ERROR_ALREADY_EXISTS && r != ERROR_FILE_EXISTS) return false;
    wstring app = g_dir + L"\\" + APP_EXE;
    if (!writeResource(app, L"APP") || !writeResource(g_dir + L"\\" + UNINSTALL_EXE, L"UNINSTALLER")) return false;
    if (!makeBuild(app) || !writeResource(g_dir + L"\\" + LICENSE, L"LICENSE")) return false;
    for (const wchar_t *f : {L"SES+.install", L"GitHub icon license.txt"})   // 6.8 kurulumundan kalanlar
        DeleteFileW((g_dir + L"\\" + f).c_str());
    g_target = app;
    g_startupFailed = !createTask(sessionUser());   // Windows ile başlat (yönetici, sonradan onay istemez)
    if (!writeMarker(g_dir) || !registerUninstall(g_dir)) return false;
    if (g_desktop) createShortcut(desktopLink(), app);
    else DeleteFileW(desktopLink().c_str());
    return true;
}
static void runApp() {
    wstring app = g_dir + L"\\" + APP_EXE;
    wstring me = env(L"USERDOMAIN") + L"\\" + env(L"USERNAME");
    if (_wcsicmp(me.c_str(), sessionUser().c_str()) == 0)
        ShellExecuteW(g_win, L"open", app.c_str(), nullptr, g_dir.c_str(), SW_SHOWNORMAL);
    else   // onayı başka hesap verdiyse programı oturum sahibi olarak aç
        ShellExecuteW(g_win, L"open", L"explorer.exe", (L"\"" + app + L"\"").c_str(), nullptr, SW_SHOWNORMAL);
}
static void chooseFolder() {
    IFileOpenDialog *d = nullptr;
    if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_IFileOpenDialog, (void **)&d))) return;
    DWORD options = 0;
    d->GetOptions(&options);
    d->SetOptions(options | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM);
    IShellItem *item = nullptr;
    if (SUCCEEDED(d->Show(g_win)) && SUCCEEDED(d->GetResult(&item))) {
        wchar_t *p = nullptr;
        if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &p))) {
            wstring s = p;
            while (!s.empty() && s.back() == L'\\') s.pop_back();
            // seçilen klasörün içine ayrı bir SES+ klasörü: kaldırırken başka dosyalara dokunulmasın
            size_t slash = s.find_last_of(L'\\');
            if (slash == wstring::npos || _wcsicmp(s.c_str() + slash + 1, L"SES+")) s += L"\\SES+";
            g_dir = s;
            CoTaskMemFree(p);
        }
        item->Release();
    }
    d->Release();
}
#else
// --------------------------------------------------------------------------- kaldırma
// bağlantı noktalarının (junction) içine girmeden siler
static void removeTree(const wstring &dir) {
    DWORD a = GetFileAttributesW(dir.c_str());
    if (a == INVALID_FILE_ATTRIBUTES) return;
    if (!(a & FILE_ATTRIBUTE_REPARSE_POINT)) {
        WIN32_FIND_DATAW fd;
        HANDLE h = FindFirstFileW((dir + L"\\*").c_str(), &fd);
        if (h != INVALID_HANDLE_VALUE) {
            do {
                if (!wcscmp(fd.cFileName, L".") || !wcscmp(fd.cFileName, L"..")) continue;
                wstring p = dir + L"\\" + fd.cFileName;
                if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) removeTree(p);
                else {
                    SetFileAttributesW(p.c_str(), FILE_ATTRIBUTE_NORMAL);
                    DeleteFileW(p.c_str());
                }
            } while (FindNextFileW(h, &fd));
            FindClose(h);
        }
    }
    RemoveDirectoryW(dir.c_str());
}
// Kurulum klasörü: yalnız yöneticinin değiştirebildiği kayıttaki klasör, yoksa bu exe'nin klasörü
static wstring installDir() {
    wstring reg = regText(HKEY_LOCAL_MACHINE, UNINSTALL_KEY, L"InstallLocation");
    if (!reg.empty() && exists(reg + L"\\" + APP_EXE)) return reg;
    wstring own = parent(exeFile());
    return exists(own + L"\\" + MARKER) ? own : L"";
}
static bool uninstall() {
    wstring dir = installDir();
    if (dir.empty()) return false;
    closeApp();
    schtasks(L"/delete /tn \"SES+\" /f");
    HKEY k;
    if (!RegOpenKeyExW(HKEY_CURRENT_USER, RUN_KEY, 0, KEY_SET_VALUE, &k)) {
        RegDeleteValueW(k, L"SES+");
        RegDeleteValueW(k, L"SesDugmesi");
        RegCloseKey(k);
    }
    DeleteFileW(desktopLink().c_str());
    removeTree(dir + L"\\Build");                     // ayarlar, diller, çeviriler, yazı tipleri
    removeTree(folder(CSIDL_APPDATA) + L"\\SES+");   // 6.8 kurulumunun ayar klasörü
    RegDeleteKeyW(HKEY_LOCAL_MACHINE, UNINSTALL_KEY);
    // yalnız kurulumun koyduğu dosyalar; klasörde başka bir şey varsa klasör kalır
    DeleteFileW((dir + L"\\" + APP_EXE).c_str());
    return true;
}
// çalışan exe kendini silemez: kapandıktan sonra komut satırı siler
static void removeSelf() {
    wstring dir = installDir().empty() ? parent(exeFile()) : installDir();
    wchar_t sys[MAX_PATH];
    GetSystemDirectoryW(sys, MAX_PATH);
    wstring cmd = wstring(sys) + L"\\cmd.exe";
    wstring line = L"\"" + cmd + L"\" /d /c ping -n 3 127.0.0.1 >nul & del /f /q \"" + dir + L"\\" + UNINSTALL_EXE +
                   L"\" & rmdir \"" + dir + L"\"";
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};
    if (CreateProcessW(cmd.c_str(), &line[0], nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, sys, &si, &pi)) {
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
    }
}
#endif

// --------------------------------------------------------------------------- etkileşim
static void center() {
    RECT work{0, 0, 1024, 768};
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
    int w = px(WIN_W), h = px(WIN_H);
    int x = (GetSystemMetrics(SM_CXSCREEN) - w) / 2, y = (GetSystemMetrics(SM_CYSCREEN) - h) / 2;
    x = std::max((int)work.left, std::min(x, (int)work.right - w));
    y = std::max((int)work.top, std::min(y, (int)work.bottom - h));
    SetWindowPos(g_win, HWND_TOPMOST, x, y, w, h, SWP_NOACTIVATE);
}
static int g_shake = 0;
static void shake() {
    ShowWindow(g_win, SW_RESTORE);
    center();
    SetForegroundWindow(g_win);
    MessageBeep(MB_ICONASTERISK);
    g_shake = 14;
    SetTimer(g_win, TIMER_SHAKE, 25, nullptr);
}
static void setToggle(bool on) {
    (g_page == P_DONE ? g_run : g_desktop) = on;
    SetTimer(g_win, TIMER_TOGGLE, 15, nullptr);
}
static void showToggle() { g_anim = (g_page == P_DONE ? g_run : g_desktop) ? 1.0 : 0.0; }
static void cancelAsk() {
    if (g_working) return;
    g_ask = true;
    g_hover = g_focus = -1;
    render();
}
static void activate(Zone z) {
    switch (z.id) {
    case Z_CLOSE: DestroyWindow(g_win); return;
    case Z_LANG: g_lang = z.arg; go(P_WELCOME); return;
    case Z_LANGBUTTON: go(P_LANG); return;
    case Z_LINK: openLink(); return;
    case Z_INSTALL: g_page = P_OPTIONS; showToggle(); go(P_OPTIONS); return;
    case Z_BACK: go(P_WELCOME); return;
    case Z_TOGGLE: setToggle(!(g_page == P_DONE ? g_run : g_desktop)); return;
#ifndef UNINSTALL
    case Z_CHANGE: chooseFolder(); render(); return;
    case Z_GO:
        g_percent = 0;
        g_ask = false;
        go(P_PROGRESS);
        SetTimer(g_win, TIMER_WORK, 30, nullptr);
        return;
    case Z_CANCEL: cancelAsk(); return;
    case Z_YES: g_ask = false; g_hover = g_focus = -1; render(); return;
    case Z_NO:   // henüz hiçbir şey yazılmadı: karşılamaya döner
        KillTimer(g_win, TIMER_WORK);
        g_ask = false;
        go(P_WELCOME);
        return;
    case Z_FINISH:
        ShowWindow(g_win, SW_HIDE);
        if (g_run) runApp();
        DestroyWindow(g_win);
        return;
#else
    case Z_REMOVE:
        if (uninstall()) {
            go(P_REMOVED);
            SetTimer(g_win, TIMER_CLOSE, 1800, nullptr);
        } else {
            go(P_FAILED);
        }
        return;
#endif
    }
}
static int zoneAt(LPARAM lp) {
    POINT p{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
    for (int i = (int)g_zones.size() - 1; i >= 0; i--)
        if (PtInRect(&g_zones[i].r, p)) return i;
    return -1;
}
static LRESULT CALLBACK proc(HWND w, UINT m, WPARAM wp, LPARAM lp) {
    switch (m) {
    case WM_PAINT: ValidateRect(w, nullptr); return 0;
    case WM_ERASEBKGND: return 1;
    case WM_SHAKE: shake(); return 0;
    case WM_DISPLAYCHANGE: center(); return 0;
    case WM_ACTIVATE:   // bağlantı açıldıktan sonra geri dönülünce yine en üste
        if (LOWORD(wp) != WA_INACTIVE) SetWindowPos(w, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
        break;
    case WM_TIMER:
        if (wp == TIMER_SHAKE) {
            center();
            if (--g_shake <= 0) {
                KillTimer(w, TIMER_SHAKE);
            } else {
                RECT r;
                GetWindowRect(w, &r);
                SetWindowPos(w, HWND_TOPMOST, r.left + (g_shake % 2 ? px(14) : -px(14)), r.top, 0, 0, SWP_NOSIZE);
            }
        } else if (wp == TIMER_TOGGLE) {
            double target = (g_page == P_DONE ? g_run : g_desktop) ? 1.0 : 0.0, d = target - g_anim;
            g_anim = fabs(d) <= 0.085 ? target : g_anim + (d > 0 ? 0.085 : -0.085);
            if (g_anim == target) KillTimer(w, TIMER_TOGGLE);
            render();
        } else if (wp == TIMER_CLOSE) {
            KillTimer(w, TIMER_CLOSE);
            DestroyWindow(w);
        }
#ifndef UNINSTALL
        else if (wp == TIMER_WORK && !g_ask) {
            // Çubuk %90'a kadar ilerlerken hiçbir şey değişmez; "vazgeç" bu yüzden iz bırakmaz.
            g_percent = std::min(90.0, g_percent + 1.2);
            render();
            if (g_percent >= 90) {
                KillTimer(w, TIMER_WORK);
                g_working = true;
                bool ok = install();
                g_working = false;
                SetWindowPos(w, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE);
                if (!ok) {
                    go(P_FAILED);
                } else {
                    g_percent = 100;
                    render();
                    Sleep(350);
                    g_page = P_DONE;
                    showToggle();
                    go(P_DONE);
                }
            }
        }
#endif
        return 0;
    case WM_MOUSEMOVE: {
        int i = zoneAt(lp);
        if (i != g_hover) { g_hover = i; render(); }
        TRACKMOUSEEVENT t{sizeof(t), TME_LEAVE, w, 0};
        TrackMouseEvent(&t);
        return 0;
    }
    case WM_MOUSELEAVE: g_hover = -1; render(); return 0;
    case WM_LBUTTONUP: {
        int i = zoneAt(lp);
        g_focus = -1;
        if (i >= 0) activate(g_zones[i]);
        return 0;
    }
    case WM_KEYDOWN: {
        int n = (int)g_zones.size();
        if (wp == VK_ESCAPE) {
            if (g_page == P_PROGRESS) cancelAsk();
            else if (g_page != P_REMOVED && g_page != P_DONE) DestroyWindow(w);
        } else if (wp == VK_TAB && n) {
            g_focus = (g_focus + (GetKeyState(VK_SHIFT) < 0 ? n - 1 : 1)) % n;
            render();
        } else if ((wp == VK_RETURN || wp == VK_SPACE) && g_focus >= 0 && g_focus < n) {
            activate(g_zones[g_focus]);
        }
        return 0;
    }
    case WM_CLOSE:   // Alt+F4
        if (g_page == P_PROGRESS) cancelAsk();
        else if (g_page != P_REMOVED) DestroyWindow(w);
        return 0;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(w, m, wp, lp);
}

static bool elevated() {
    HANDLE token = nullptr;
    TOKEN_ELEVATION e{};
    DWORD n = 0;
    bool yes = OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token) &&
               GetTokenInformation(token, TokenElevation, &e, sizeof(e), &n) && e.TokenIsElevated;
    if (token) CloseHandle(token);
    return yes;
}
// açık bir kurulum/kaldırma penceresi varsa onu titretir
static bool wakeExisting() {
    HWND other = FindWindowW(CLASS_NAME, nullptr);
    if (!other) return false;
    AllowSetForegroundWindow(ASFW_ANY);
    PostMessageW(other, WM_SHAKE, 0, 0);
    return true;
}

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, PWSTR cmd, int) {
    g_inst = inst;
    if (wakeExisting()) return 0;   // onay penceresi açmadan önce
    if (!elevated() && !(cmd && wcsstr(cmd, L"--elevated"))) {
        wstring self = exeFile();
        ShellExecuteW(nullptr, L"runas", self.c_str(), L"--elevated", parent(self).c_str(), SW_SHOWNORMAL);
        return 0;
    }
    CreateMutexW(nullptr, TRUE, MUTEX_NAME);
    if (GetLastError() == ERROR_ALREADY_EXISTS) {   // ilki penceresini henüz açıyor olabilir
        for (int i = 0; i < 20 && !wakeExisting(); i++) Sleep(100);
        return 0;
    }
    SetProcessDPIAware();
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    Gdiplus::GdiplusStartupInput gdiplus;
    ULONG_PTR token = 0;
    Gdiplus::GdiplusStartup(&token, &gdiplus, nullptr);

    HDC screen = GetDC(nullptr);
    g_scale = GetDeviceCaps(screen, LOGPIXELSX) / 96.0;
    ReleaseDC(nullptr, screen);
    RECT work{0, 0, 1024, 768};
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
    g_scale = std::min(g_scale, (work.bottom - work.top) / 600.0);

#ifdef UNINSTALL
    // dil: programda seçili olan, yoksa kurulumda seçilen
    std::string ini = "\n" + readBytes(installDir() + L"\\Build\\SES+.ini");
    wstring code = value(ini, "language");
    if (code.empty()) code = value("\n" + readBytes(installDir() + L"\\" + MARKER), "language");
    g_lang = langIndex(code);
#else
    g_dir = regText(HKEY_LOCAL_MACHINE, UNINSTALL_KEY, L"InstallLocation");
    if (g_dir.empty()) {
        wstring base = env(L"ProgramW6432");
        if (base.empty()) base = folder(CSIDL_PROGRAM_FILES);
        g_dir = base + L"\\SES+";
    }
#endif

    WNDCLASSEXW c{};
    c.cbSize = sizeof(c);
    c.lpfnWndProc = proc;
    c.hInstance = inst;
    c.lpszClassName = CLASS_NAME;
    c.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    c.hIcon = LoadIconW(inst, MAKEINTRESOURCEW(1));
    RegisterClassExW(&c);
    g_win = CreateWindowExW(WS_EX_APPWINDOW | WS_EX_LAYERED | WS_EX_TOPMOST, CLASS_NAME, L"SES+", WS_POPUP | WS_SYSMENU,
                            0, 0, px(WIN_W), px(WIN_H), nullptr, nullptr, inst, nullptr);
    ChangeWindowMessageFilterEx(g_win, WM_SHAKE, MSGFLT_ALLOW, nullptr);
    center();
    go(g_page);
    ShowWindow(g_win, SW_SHOW);
    SetForegroundWindow(g_win);

    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
#ifdef UNINSTALL
    if (g_page == P_REMOVED) removeSelf();
#endif
    CoUninitialize();
    return 0;
}
