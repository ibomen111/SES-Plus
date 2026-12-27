// SES+ — klavye düğmesiyle (knob) Windows ana ses kontrolü (Windows 10/11). Yazar: ibomen
// Taşınabilir: SES+.exe dışarıda; ayarlar, diller, çeviriler ve yazı tipleri yanındaki Build\ klasöründe.
#ifndef UNICODE
#define UNICODE
#define _UNICODE
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <windowsx.h>
#include <shellapi.h>
#include <shlwapi.h>
#include <objbase.h>
#include <objidl.h>
#include <mmdeviceapi.h>
#include <endpointvolume.h>
#include <algorithm>
#include <cmath>
#include <cwchar>
#include <map>
#include <set>
#include <string>
#include <vector>
namespace Gdiplus { using std::min; using std::max; }
#include <gdiplus.h>

using std::wstring;

static const wchar_t *MAIN_CLASS = L"SesPlusAna15";
static const wchar_t *OSD_CLASS = L"SesPlusGosterge";
static const wchar_t *SET_CLASS = L"SesPlusAyarlar";
static const wchar_t *MENU_CLASS = L"SesPlusMenu";
static const wchar_t *RUN_KEY = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
static const wchar_t *AUTHOR = L"ibomen111";
static const wchar_t *GITHUB = L"https://github.com/ibomen111";

enum { WM_TRAY = WM_APP + 1, WM_ACTION, WM_CAPTURED, WM_SHOWSETTINGS };
enum Action { ACT_DOWN = 0, ACT_UP, ACT_CLICK, ACT_COUNT, ACT_MUTE };   // ACT_MUTE atanmaz: sabit sessiz tuşu
static const ULONG_PTR OWN_INPUT = 0x5E5;   // kendi gönderdiğimiz tuş; kanca buna dokunmaz
enum { TIMER_POLL = 1, TIMER_FILES, TIMER_ANIM, TIMER_HIDE, TIMER_FLASH, TIMER_BLINK, TIMER_MEDIA };

// --------------------------------------------------------------------------- metinler (languages.ini anahtarları)
#define STRINGS(X) \
    X(language_name) X(app_title) X(tab_home) X(tab_settings) X(lower_volume) X(raise_volume) X(press_key) \
    X(volume_step) X(language) X(startup) X(position) X(hide_delay) X(theme) X(theme_light) X(theme_dark) X(shape) \
    X(shape_square) X(shape_round) X(font_title) X(default_font) X(open_folder) X(default_keys) X(author) \
    X(close_note) X(system_volume) X(no_device) X(muted) X(percent) X(menu_exit) X(key_volume_down) \
    X(key_volume_up) X(knob_click) X(play) X(pause) X(key_other) X(err_startup) X(err_hook) X(err_save) X(key_ctrl) X(key_alt) \
    X(key_shift) X(key_win)

#define AS_ENUM(k) S_##k,
#define AS_KEY(k) L"" #k,
enum Str { STRINGS(AS_ENUM) S_COUNT };
static const wchar_t *STR_KEY[] = {STRINGS(AS_KEY)};
static wstring g_text[S_COUNT];
static const wstring &T(Str s) { return g_text[s]; }
static wstring fmt(Str s, const wstring &n) {
    wstring r = g_text[s];
    size_t p = r.find(L"{n}");
    if (p == wstring::npos) p = r.find(L"{N}");
    if (p != wstring::npos) r.replace(p, 3, n);
    return r;
}

// --------------------------------------------------------------------------- dosyalar
static wstring exeDir() {
    wchar_t p[MAX_PATH];
    GetModuleFileNameW(nullptr, p, MAX_PATH);
    wstring s = p;
    return s.substr(0, s.find_last_of(L'\\') + 1);
}
// UTF-8 (BOM'lu/BOM'suz), UTF-16LE ya da eski ANSI dosyaları okur
static bool readText(const wstring &path, wstring &out) {
    HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    DWORD size = GetFileSize(h, nullptr), got = 0;
    if (size > 1 << 20) { CloseHandle(h); return false; }
    std::string b(size, 0);
    bool ok = !size || ReadFile(h, &b[0], size, &got, nullptr);
    CloseHandle(h);
    if (!ok) return false;
    out.clear();
    if (size >= 2 && (BYTE)b[0] == 0xFF && (BYTE)b[1] == 0xFE) {
        out.assign((const wchar_t *)(b.data() + 2), (size - 2) / 2);
        return true;
    }
    if (size >= 3 && b.compare(0, 3, "\xEF\xBB\xBF") == 0) b.erase(0, 3);
    if (b.empty()) return true;
    UINT cp = CP_UTF8;
    int n = MultiByteToWideChar(cp, MB_ERR_INVALID_CHARS, b.data(), (int)b.size(), nullptr, 0);
    if (!n) { cp = CP_ACP; n = MultiByteToWideChar(cp, 0, b.data(), (int)b.size(), nullptr, 0); }
    out.resize(n);
    if (n) MultiByteToWideChar(cp, 0, b.data(), (int)b.size(), &out[0], n);
    return true;
}
static bool writeText(const wstring &path, const wstring &s) {
    int n = WideCharToMultiByte(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0, nullptr, nullptr);
    std::string b = "\xEF\xBB\xBF";
    b.resize(3 + n);
    WideCharToMultiByte(CP_UTF8, 0, s.data(), (int)s.size(), &b[3], n, nullptr, nullptr);
    HANDLE h = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    DWORD put = 0;
    bool ok = WriteFile(h, b.data(), (DWORD)b.size(), &put, nullptr) && put == b.size();
    CloseHandle(h);
    return ok;
}
static wstring trim(const wstring &s) {
    size_t a = s.find_first_not_of(L" \t\r"), b = s.find_last_not_of(L" \t\r");
    return a == wstring::npos ? L"" : s.substr(a, b - a + 1);
}
static std::map<wstring, wstring> keyValues(const wstring &s) {
    std::map<wstring, wstring> m;
    for (size_t pos = 0; pos < s.size();) {
        size_t end = s.find(L'\n', pos);
        if (end == wstring::npos) end = s.size();
        wstring line = trim(s.substr(pos, end - pos));
        pos = end + 1;
        size_t eq = line.find(L'=');
        if (line.empty() || line[0] == L';' || line[0] == L'#' || eq == wstring::npos) continue;
        m[trim(line.substr(0, eq))] = trim(line.substr(eq + 1));
    }
    return m;
}

// her metin büyük harf: Türkçede i -> İ
static wstring upper(const wstring &s, bool turkish) {
    if (s.empty()) return s;
    wstring r = s;
    LCMapStringEx(turkish ? L"tr-TR" : L"en-US", LCMAP_UPPERCASE | LCMAP_LINGUISTIC_CASING, s.c_str(), (int)s.size(),
                  &r[0], (int)r.size(), nullptr, nullptr, 0);
    return r;
}

static wstring lower(wstring s) {   // yalnız A-Z: Türkçe Windows'ta da anahtar adları bozulmasın
    for (wchar_t &c : s)
        if (c >= L'A' && c <= L'Z') c += 32;
    return s;
}
// Kurulu ve taşınabilir kopya aynı düzeni kullanır: her şey exe'nin yanındaki Build klasöründe.
// Setup ile kurulan kopyada Build içinde ayrıca SES+.install dosyası bulunur.
static wstring buildDir() { return exeDir() + L"Build\\"; }
static wstring markerPath() { return buildDir() + L"SES+.install"; }
static wstring langDir() { return buildDir() + L"Language\\"; }
static wstring transDir() { return buildDir() + L"Translate\\"; }
static wstring fontDir() { return buildDir() + L"Font\\"; }

static std::string resourceBytes(const wstring &name) {
    HRSRC r = FindResourceW(nullptr, name.c_str(), MAKEINTRESOURCEW(10));   // RT_RCDATA
    if (!r) return "";
    return std::string((const char *)LockResource(LoadResource(nullptr, r)), SizeofResource(nullptr, r));
}
static std::string readBytes(const wstring &path) {
    HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) return "";
    DWORD size = GetFileSize(h, nullptr), got = 0;
    std::string b(size <= 1u << 20 ? size : 0, 0);
    if (!b.empty()) ReadFile(h, &b[0], size, &got, nullptr);
    CloseHandle(h);
    b.resize(got);
    return b;
}
static void writeIfMissing(const wstring &path, const wstring &resource) {
    HANDLE h = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return;
    std::string b = resourceBytes(resource);
    DWORD put = 0;
    WriteFile(h, b.data(), (DWORD)b.size(), &put, nullptr);
    CloseHandle(h);
}
static std::vector<wstring> filesIn(const wstring &dir, const wchar_t *mask) {
    std::vector<wstring> v;
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW((dir + mask).c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return v;
    do
        if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) v.push_back(fd.cFileName);
    while (FindNextFileW(h, &fd));
    FindClose(h);
    std::sort(v.begin(), v.end());
    return v;
}
// Build klasörünü ve eksik dosyalarını oluşturur
static const wchar_t *FLAGS[] = {L"en", L"tr", L"de", L"it", L"nl", L"sv", L"no", L"da", L"fi", L"pl",
                                 L"cs", L"sk", L"hu", L"ro", L"hr", L"es", L"fr", L"pt", L"id"};
static void writeFiles() {
    for (const wstring &d : {buildDir(), langDir(), transDir(), fontDir()}) CreateDirectoryW(d.c_str(), nullptr);
    const wchar_t *readme = L"OKUBENI - README.txt";
    writeIfMissing(buildDir() + readme, L"README_BUILD");
    writeIfMissing(langDir() + readme, L"README_LANGUAGE");
    writeIfMissing(transDir() + readme, L"README_TRANSLATE");
    writeIfMissing(fontDir() + readme, L"README_FONT");
    writeIfMissing(langDir() + L"languages.ini", L"LANGUAGES");
    writeIfMissing(transDir() + L"example.ini", L"EXAMPLE");
    writeIfMissing(buildDir() + L"exe.ico", L"EXE_ICO");
    for (const wchar_t *c : FLAGS) writeIfMissing(langDir() + c + L".png", wstring(L"FLAG_") + upper(c, false));
}

// --------------------------------------------------------------------------- diller
// Sırayla okunur, sonraki öncekini ezer: program içindeki liste, Language\languages.ini, Translate\*.ini
struct Ini {
    std::vector<wstring> order;
    std::map<wstring, std::map<wstring, wstring>> sections;
};
static void addSections(Ini &ini, const wstring &s) {
    wstring cur;
    for (size_t pos = 0; pos < s.size();) {
        size_t end = s.find(L'\n', pos);
        if (end == wstring::npos) end = s.size();
        wstring line = trim(s.substr(pos, end - pos));
        pos = end + 1;
        if (line.empty() || line[0] == L';' || line[0] == L'#') continue;
        if (line[0] == L'[' && line.back() == L']') {
            cur = lower(trim(line.substr(1, line.size() - 2)));
            if (!ini.sections.count(cur)) { ini.sections[cur]; ini.order.push_back(cur); }
            continue;
        }
        size_t eq = line.find(L'=');
        if (cur.empty() || eq == wstring::npos) continue;
        wstring value = trim(line.substr(eq + 1));
        if (!value.empty()) ini.sections[cur][lower(trim(line.substr(0, eq)))] = value;
    }
}
static wstring utf8(std::string b) {
    if (b.compare(0, 3, "\xEF\xBB\xBF") == 0) b.erase(0, 3);
    int n = MultiByteToWideChar(CP_UTF8, 0, b.data(), (int)b.size(), nullptr, 0);
    wstring s(n, 0);
    if (n) MultiByteToWideChar(CP_UTF8, 0, b.data(), (int)b.size(), &s[0], n);
    return s;
}
struct Language { wstring code, name; };
static std::vector<Language> g_languages;   // adı yazılmış bölümler
static wstring g_langFont;                  // seçili dilin istediği yazı tipi (font=)

static void loadLanguage(const wstring &code) {
    Ini ini;
    addSections(ini, utf8(resourceBytes(L"LANGUAGES")));
    wstring data;
    if (readText(langDir() + L"languages.ini", data)) addSections(ini, data);
    for (const wstring &f : filesIn(transDir(), L"*.ini"))
        if (readText(transDir() + f, data)) addSections(ini, data);
    g_languages.clear();
    for (const wstring &c : ini.order)
        if (ini.sections[c].count(L"language_name")) g_languages.push_back({c, ini.sections[c][L"language_name"]});
    bool turkish = code == L"tr" || code == L"az";
    auto &own = ini.sections[code];
    for (int i = 0; i < S_COUNT; i++) {
        g_text[i] = own.count(STR_KEY[i]) ? own[STR_KEY[i]] : ini.sections[L"en"][STR_KEY[i]];   // eksik satır: İngilizce
        g_text[i] = upper(g_text[i], turkish);
    }
    g_langFont = own.count(L"font") ? own[L"font"] : L"";
    wstring &m = g_text[S_tab_settings];   // menüde üç nokta istenmiyor
    while (!m.empty() && (m.back() == L'.' || m.back() == L'…')) m.pop_back();
}
// izlenen dosyalardan biri değişince değeri değişir
static ULONGLONG stamp() {
    ULONGLONG sum = 0;
    auto add = [&](const wstring &path) {
        WIN32_FILE_ATTRIBUTE_DATA a{};
        if (GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &a))
            sum = sum * 31 + ((ULONGLONG)a.ftLastWriteTime.dwHighDateTime << 32 | a.ftLastWriteTime.dwLowDateTime) + a.nFileSizeLow;
    };
    add(langDir() + L"languages.ini");
    for (const wstring &f : filesIn(transDir(), L"*.*")) add(transDir() + f);
    return sum;
}

// --------------------------------------------------------------------------- renkler (yalnız iki tema)
//    ad                koyu      açık
#define COLORS(X) \
    X(background,      0x000000, 0xFFFFFF) X(text,            0xFFFFFF, 0x000000) \
    X(border,          0xFFFFFF, 0x000000) X(selected,        0xFFFFFF, 0x000000) \
    X(selected_text,   0x000000, 0xFFFFFF) X(icon_up,         0x00FF00, 0x00FF00) \
    X(icon_down,       0xFF0000, 0xFF0000) X(switch_on,       0x00FF00, 0x00FF00) \
    X(switch_off,      0xFF0000, 0xFF0000) X(switch_knob,     0xFFFFFF, 0xFFFFFF)

#define AS_COLOR_ENUM(k, d, l) C_##k,
#define AS_COLOR_ROW(k, d, l) {d, l},
enum Color { COLORS(AS_COLOR_ENUM) C_COUNT };
static const struct { unsigned dark, light; } THEME[] = {COLORS(AS_COLOR_ROW)};

// --------------------------------------------------------------------------- ayarlar
struct Key { UINT vk; UINT mods; };
struct Config {
    Key keys[ACT_COUNT] = {{VK_VOLUME_DOWN, 0}, {VK_VOLUME_UP, 0}, {VK_VOLUME_MUTE, 0}};
    bool playPause = false;       // knob tıklaması: false = sessiz, true = oynat/duraklat
    int step = 5;                 // yüzde: 1, 5 ya da 10
    int position = 5;             // gösterge: 0 sol üst, 1 üst, 2 sağ üst, 3 orta, 4 sol alt, 5 alt, 6 sağ alt
    int delay = 1;                // göstergenin kaybolma süresi: 0 = 0.5 sn, 1 = 1 sn
    bool light = false;           // açık tema
    bool round = true;            // yuvarlak köşeler
    wstring task;                 // başlangıç görevi hangi bilgisayarda kayıtlı
    wstring installStamp;         // ayarları alınan son kurulum
    bool startupAsked = false;    // ilk açılıştaki başlangıç sorusu soruldu
    wstring language = L"en";
    wstring font;                 // Font\ içindeki dosya; boş = ilk dosya, "default" = varsayılan font
    bool fontPicked = false;      // font elle seçildi: dil dosyasındaki font= yerine o kullanılır
} cfg;

static COLORREF C(Color c) {
    unsigned v = cfg.light ? THEME[c].light : THEME[c].dark;
    return RGB(v >> 16 & 255, v >> 8 & 255, v & 255);
}

static HINSTANCE g_inst;
static HWND g_main, g_osd, g_settings;
static HHOOK g_hook;
static HICON g_icon;
static UINT g_taskbarMsg;
static bool g_saveFailed = false;
static int g_capture = -1;            // ana ekranda tuş bekleyen eylem
static std::set<UINT> g_swallowed;    // basılışını yuttuğumuz tuşlar; bırakılışı da yutulur

static wstring configPath() { return buildDir() + L"SES+.ini"; }

static void loadConfig() {
    wstring data;
    if (!readText(configPath(), data) && !readText(exeDir() + L"SES+.ini", data)) return;   // eski sürümün yeri
    auto kv = keyValues(data);
    auto num = [&](const wchar_t *k, int def) { return kv.count(k) ? _wtoi(kv[k].c_str()) : def; };
    cfg.keys[ACT_DOWN] = {(UINT)num(L"key_down", cfg.keys[0].vk), (UINT)num(L"key_down_mods", 0)};
    cfg.keys[ACT_UP] = {(UINT)num(L"key_up", cfg.keys[1].vk), (UINT)num(L"key_up_mods", 0)};
    cfg.keys[ACT_CLICK] = {(UINT)num(L"key_click", cfg.keys[2].vk), (UINT)num(L"key_click_mods", 0)};
    cfg.playPause = kv[L"click"] == L"play";
    int step = num(L"step", cfg.step);
    cfg.step = step <= 2 ? 1 : step <= 7 ? 5 : 10;
    cfg.position = std::max(0, std::min(6, num(L"position", cfg.position)));
    cfg.delay = num(L"delay_ms", 1000) <= 500 ? 0 : 1;
    cfg.light = kv[L"theme"] == L"light";
    cfg.round = kv[L"shape"] != L"square";
    cfg.task = kv[L"admin_task"];
    cfg.installStamp = kv[L"install_stamp"];
    cfg.startupAsked = num(L"startup_asked", 0) != 0;
    cfg.font = kv[L"font"];
    cfg.fontPicked = num(L"font_picked", 0) != 0;
    if (kv.count(L"language")) cfg.language = lower(kv[L"language"]);
}
static void saveConfig() {
    wstring s = L"; SES+ ayarları / settings\r\n";
    auto put = [&](const wchar_t *k, const wstring &v) { s += wstring(k) + L"=" + v + L"\r\n"; };
    put(L"language", cfg.language);
    put(L"step", std::to_wstring(cfg.step));
    put(L"position", std::to_wstring(cfg.position));
    put(L"delay_ms", cfg.delay ? L"1000" : L"500");
    put(L"theme", cfg.light ? L"light" : L"dark");
    put(L"shape", cfg.round ? L"round" : L"square");
    put(L"admin_task", cfg.task);
    if (!cfg.installStamp.empty()) put(L"install_stamp", cfg.installStamp);
    put(L"startup_asked", cfg.startupAsked ? L"1" : L"0");
    put(L"font", cfg.font);
    put(L"font_picked", cfg.fontPicked ? L"1" : L"0");
    put(L"key_down", std::to_wstring(cfg.keys[0].vk));
    put(L"key_down_mods", std::to_wstring(cfg.keys[0].mods));
    put(L"key_up", std::to_wstring(cfg.keys[1].vk));
    put(L"key_up_mods", std::to_wstring(cfg.keys[1].mods));
    put(L"key_click", std::to_wstring(cfg.keys[2].vk));
    put(L"key_click_mods", std::to_wstring(cfg.keys[2].mods));
    put(L"click", cfg.playPause ? L"play" : L"mute");
    g_saveFailed = !writeText(configPath(), s);
}

// Her yeni kurulumdan sonra bir kez: kurulumda seçilen dili ve oluşturulan başlangıç görevini ayarlara al
static void applyInstall() {
    wstring data;
    if (!readText(markerPath(), data)) return;
    auto kv = keyValues(data);
    if (kv[L"stamp"].empty() || kv[L"stamp"] == cfg.installStamp) return;
    cfg.installStamp = kv[L"stamp"];
    if (kv.count(L"language")) cfg.language = lower(kv[L"language"]);
    cfg.task = kv[L"computer"];
    cfg.startupAsked = true;
    CreateDirectoryW(buildDir().c_str(), nullptr);
    saveConfig();
}

// --------------------------------------------------------------------------- Windows başlangıcı
// "En yüksek ayrıcalıklarla" çalışan bir zamanlanmış görev (kurarken ve kaldırırken Windows onayı ister).
// Run girdisi yalnızca eski sürümlerden kalanı taşımak ve silmek için okunur.
static const wchar_t *RUN_NAME = L"SES+";

static wstring exePath() {
    wchar_t exe[MAX_PATH];
    GetModuleFileNameW(nullptr, exe, MAX_PATH);
    return exe;
}
static wstring env(const wchar_t *name) {
    wchar_t v[512] = L"";
    GetEnvironmentVariableW(name, v, 512);
    return v;
}
static bool runKeyEnabled() {
    return RegGetValueW(HKEY_CURRENT_USER, RUN_KEY, RUN_NAME, RRF_RT_REG_SZ, nullptr, nullptr, nullptr) == ERROR_SUCCESS;
}
static bool setRunKey(bool on) {
    HKEY k;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, RUN_KEY, 0, nullptr, 0, KEY_SET_VALUE, nullptr, &k, nullptr)) return false;
    RegDeleteValueW(k, L"SesDugmesi");   // önceki sürümün girdisi
    LONG r;
    if (on) {
        wstring cmd = L"\"" + exePath() + L"\" --tray";
        r = RegSetValueExW(k, RUN_NAME, 0, REG_SZ, (const BYTE *)cmd.c_str(), (DWORD)((cmd.size() + 1) * sizeof(wchar_t)));
    } else {
        r = RegDeleteValueW(k, RUN_NAME);
        if (r == ERROR_FILE_NOT_FOUND) r = ERROR_SUCCESS;
    }
    RegCloseKey(k);
    return r == ERROR_SUCCESS;
}
static wstring xml(const wstring &s) {
    wstring r;
    for (wchar_t c : s)
        if (c == L'&') r += L"&amp;";
        else if (c == L'<') r += L"&lt;";
        else if (c == L'>') r += L"&gt;";
        else r += c;
    return r;
}
// pilde de başlar, süre sınırı yok (varsayılan görevler 3 gün sonra kapatılır)
static wstring taskXml(const wstring &account) {
    wstring user = xml(account);
    return L"<?xml version=\"1.0\" encoding=\"UTF-16\"?>\r\n"
           L"<Task version=\"1.2\" xmlns=\"http://schemas.microsoft.com/windows/2004/02/mit/task\">\r\n"
           L"  <Triggers><LogonTrigger><Enabled>true</Enabled><UserId>" + user + L"</UserId></LogonTrigger></Triggers>\r\n"
           L"  <Principals><Principal id=\"Author\"><UserId>" + user + L"</UserId><LogonType>InteractiveToken</LogonType>"
           L"<RunLevel>HighestAvailable</RunLevel></Principal></Principals>\r\n"
           L"  <Settings><MultipleInstancesPolicy>IgnoreNew</MultipleInstancesPolicy>"
           L"<DisallowStartIfOnBatteries>false</DisallowStartIfOnBatteries><StopIfGoingOnBatteries>false</StopIfGoingOnBatteries>"
           L"<ExecutionTimeLimit>PT0S</ExecutionTimeLimit></Settings>\r\n"
           L"  <Actions Context=\"Author\"><Exec><Command>" + xml(exePath()) + L"</Command><Arguments>--tray</Arguments></Exec></Actions>\r\n"
           L"</Task>\r\n";
}
// Görevi SES+'ın yönetici olarak açtığı ikinci kopyası kurar/kaldırır; böylece Windows onay
// penceresinde görev aracının değil SES+'ın adı ve simgesi görünür.
static bool schtasks(const wstring &args) {   // yalnızca yönetici kopyada çağrılır
    wchar_t dir[MAX_PATH];
    GetSystemDirectoryW(dir, MAX_PATH);
    wstring exe = wstring(dir) + L"\\schtasks.exe", line = L"\"" + exe + L"\" " + args;
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};
    if (!CreateProcessW(exe.c_str(), &line[0], nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi))
        return false;
    CloseHandle(pi.hThread);
    DWORD code = 1;
    WaitForSingleObject(pi.hProcess, 30000);
    GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hProcess);
    return code == 0;
}
static bool createTask(const wstring &account) {
    wstring path = env(L"TEMP") + L"\\ses-plus-gorev-" + std::to_wstring(GetCurrentProcessId()) + L".xml";
    wstring data = L"\xFEFF" + taskXml(account);   // UTF-16
    DWORD bytes = (DWORD)(data.size() * sizeof(wchar_t)), done = 0;
    HANDLE h = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_TEMPORARY, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    WriteFile(h, data.data(), bytes, &done, nullptr);
    CloseHandle(h);
    // schtasks okurken dosya değiştirilemesin: yazmaya kapalı tut ve içeriğin bizim yazdığımız olduğuna bak
    h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    std::vector<char> back(bytes);
    bool ok = GetFileSize(h, nullptr) == bytes && ReadFile(h, back.data(), bytes, &done, nullptr) && done == bytes &&
              !memcmp(back.data(), data.data(), bytes);
    ok = ok && schtasks(L"/create /tn \"SES+\" /xml \"" + path + L"\" /f");
    CloseHandle(h);
    DeleteFileW(path.c_str());
    return ok;
}
// SES+'ı yönetici olarak yeniden çalıştırır (Windows onay penceresi açar); başarılıysa true
static bool elevate(HWND owner, const wstring &args) {
    wstring exe = exePath();
    SHELLEXECUTEINFOW e{};
    e.cbSize = sizeof(e);
    e.fMask = SEE_MASK_NOCLOSEPROCESS;
    e.hwnd = owner;
    e.lpVerb = L"runas";
    e.lpFile = exe.c_str();
    e.lpParameters = args.c_str();
    e.nShow = SW_HIDE;
    if (!ShellExecuteExW(&e) || !e.hProcess) return false;
    DWORD code = 1;
    WaitForSingleObject(e.hProcess, 60000);
    GetExitCodeProcess(e.hProcess, &code);
    CloseHandle(e.hProcess);
    return code == 0;
}
static bool setTask(HWND owner, bool on) {
    // görev, onayı kim verirse versin, programı kullanan hesabın oturum açışında çalışsın
    wstring account = env(L"USERDOMAIN") + L"\\" + env(L"USERNAME");
    if (!elevate(owner, on ? L"--gorev-kur \"" + account + L"\"" : wstring(L"--gorev-sil"))) return false;
    if (on) cfg.task = env(L"COMPUTERNAME");
    else cfg.task.clear();
    return true;
}
static bool taskEnabled() { return !cfg.task.empty() && cfg.task == env(L"COMPUTERNAME"); }
static bool startupEnabled() { return taskEnabled() || runKeyEnabled(); }
// Windows ile başlatmayı açar/kapatır; ikisinde de Windows yönetici onayı ister. Vazgeçilirse eski durum kalır
static bool setStartup(HWND owner, bool on) {
    bool ok = on ? setTask(owner, true) : !taskEnabled() || setTask(owner, false);
    ok = ok && setRunKey(false);
    saveConfig();
    return ok;
}
// klasör taşındıysa başlangıç kaydını yeni yere çevir
static void repairStartup() {
    // önceki sürümde başlangıç açıksa yeni ada taşı
    if (RegGetValueW(HKEY_CURRENT_USER, RUN_KEY, L"SesDugmesi", RRF_RT_REG_SZ, nullptr, nullptr, nullptr) == ERROR_SUCCESS) {
        setRunKey(true);
        return;
    }
    wchar_t v[MAX_PATH + 4] = L"";
    DWORD size = sizeof(v);
    if (RegGetValueW(HKEY_CURRENT_USER, RUN_KEY, RUN_NAME, RRF_RT_REG_SZ, nullptr, v, &size) != ERROR_SUCCESS) return;
    wstring old = v;
    if (old.size() > 1 && old[0] == L'"') old = old.substr(1, old.find(L'"', 1) - 1);
    if (GetFileAttributesW(old.c_str()) == INVALID_FILE_ATTRIBUTES || (old == exePath() && !wcsstr(v, L"--tray"))) setRunKey(true);
}

// --------------------------------------------------------------------------- ses
template <class T> struct Com {
    T *p = nullptr;
    Com() = default;
    Com(const Com &) = delete;
    ~Com() { if (p) p->Release(); }
    T *operator->() const { return p; }
    explicit operator bool() const { return p != nullptr; }
    void **out() { return reinterpret_cast<void **>(&p); }
};

static bool enumerator(Com<IMMDeviceEnumerator> &e) {
    return SUCCEEDED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, __uuidof(IMMDeviceEnumerator), e.out()));
}

struct Level { wstring title; int percent; bool muted; bool ok; };

// Windows ana sesine delta (yüzde) uygular; güncel durumu döndürür
static Level apply(int delta, bool toggleMute = false) {
    Com<IMMDeviceEnumerator> en;
    Com<IMMDevice> dev;
    Com<IAudioEndpointVolume> ep;
    if (!enumerator(en) || FAILED(en->GetDefaultAudioEndpoint(eRender, eMultimedia, &dev.p)) ||
        FAILED(dev->Activate(__uuidof(IAudioEndpointVolume), CLSCTX_ALL, nullptr, ep.out())))
        return {T(S_no_device), 0, false, false};
    float v = 0;
    BOOL m = FALSE;
    ep->GetMasterVolumeLevelScalar(&v);
    ep->GetMute(&m);
    if (toggleMute) {
        m = !m;
        ep->SetMute(m, nullptr);
    }
    if (delta) {
        v = std::max(0.f, std::min(1.f, v + delta / 100.f));
        ep->SetMasterVolumeLevelScalar(v, nullptr);
        ep->GetMasterVolumeLevelScalar(&v);
        if (delta > 0 && m) { m = FALSE; ep->SetMute(FALSE, nullptr); }
    }
    return {T(S_system_volume), (int)lroundf(v * 100), m != FALSE, true};
}
// --------------------------------------------------------------------------- yazı tipi
static double g_scale = 1;
static int px(int v) { return (int)lround(v * g_scale); }
static wstring g_face;       // kullanılan yazı tipinin adı (boş = varsayılan: Segoe UI)
static wstring g_fontFile;   // yüklü dosya (boş = varsayılan)
static std::map<int, HFONT> g_hfonts;

// TrueType/OpenType "name" tablosundan aile adı
static wstring fontFamily(const wstring &path) {
    HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) return L"";
    DWORD size = GetFileSize(h, nullptr), got = 0;
    std::vector<BYTE> d(size <= 32u << 20 ? size : 0);
    if (!d.empty()) ReadFile(h, d.data(), size, &got, nullptr);
    CloseHandle(h);
    if (got < 12) return L"";
    auto u16 = [&](size_t o) -> UINT { return o + 2 <= got ? (d[o] << 8) | d[o + 1] : 0; };
    auto u32 = [&](size_t o) -> size_t { return ((size_t)u16(o) << 16) | u16(o + 2); };
    for (UINT i = 0; i < u16(4); i++) {
        size_t rec = 12 + i * 16;
        if (u32(rec) != 0x6E616D65) continue;   // 'name'
        size_t t = u32(rec + 8), strings = t + u16(t + 4);
        for (UINT n = 0; n < u16(t + 2); n++) {
            size_t r = t + 6 + n * 12;
            if (u16(r) != 3 || u16(r + 6) != 1) continue;   // Windows, aile adı
            wstring name;
            for (UINT c = 0; c + 1 < u16(r + 8); c += 2) name += (wchar_t)u16(strings + u16(r + 10) + c);
            return name.substr(0, LF_FACESIZE - 1);
        }
    }
    return L"";
}
struct FontFile { wstring file, family; };
static std::vector<FontFile> g_fonts;
static void scanFonts() {
    g_fonts.clear();
    for (const wchar_t *mask : {L"*.ttf", L"*.otf"})
        for (const wstring &file : filesIn(fontDir(), mask)) {
            wstring family = fontFamily(fontDir() + file);
            if (!family.empty()) g_fonts.push_back({file, family});
        }
}
// dosya adı (uzantılı ya da uzantısız) veya yazı tipi adı
static const FontFile *findFont(const wstring &name) {
    wstring n = lower(name);
    if (n.empty()) return nullptr;
    for (const FontFile &f : g_fonts) {
        wstring file = lower(f.file);
        if (file == n || file.substr(0, file.find_last_of(L'.')) == n || lower(f.family) == n) return &f;
    }
    return nullptr;
}
static void applyFont() {
    scanFonts();
    const FontFile *f = cfg.fontPicked ? nullptr : findFont(g_langFont);
    if (!f && cfg.font != L"default") {
        f = findFont(cfg.font);
        if (!f && !g_fonts.empty()) f = &g_fonts[0];
    }
    wstring file = f ? f->file : L"";
    if (file == g_fontFile) return;
    for (auto &p : g_hfonts) DeleteObject(p.second);
    g_hfonts.clear();
    if (!g_fontFile.empty()) RemoveFontResourceExW((fontDir() + g_fontFile).c_str(), FR_PRIVATE, nullptr);
    g_face.clear();
    g_fontFile.clear();
    if (f && AddFontResourceExW((fontDir() + file).c_str(), FR_PRIVATE, nullptr)) {
        g_face = f->family;
        g_fontFile = file;
    }
}
static HFONT font(int size, bool custom) {
    HFONT &f = g_hfonts[px(size) * 2 + custom];
    if (!f)
        f = CreateFontW(-px(size), 0, 0, 0, custom ? FW_BOLD : FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0,
                        ANTIALIASED_QUALITY, 0, custom ? g_face.c_str() : L"Segoe UI");
    return f;
}
static wstring fontName() { return g_fontFile.empty() ? T(S_default_font) : upper(g_face, false); }

// --------------------------------------------------------------------------- çizim
// yazı tipi metindeki harfleri içermiyorsa (başka alfabe) Segoe UI'ya düşer
static bool covered(HDC dc, const wstring &s) {
    if (s.empty()) return true;
    std::vector<WORD> g(s.size());
    if (GetGlyphIndicesW(dc, s.c_str(), (int)s.size(), g.data(), GGI_MARK_NONEXISTING_GLYPHS) == GDI_ERROR) return true;
    return std::find(g.begin(), g.end(), 0xFFFF) == g.end();
}
// Harflerin yalnızca şeklini GDI'a çizdirir, rengi kendisi boyar: Windows'un (ya da araya giren bir
// programın) yazı rengini soluklaştırması sonucu değiştirmez; harf içi her zaman tam tema rengidir.
static void paintText(HDC dc, const wstring &s, RECT r, HFONT f, COLORREF color, UINT flags) {
    int w = r.right - r.left, h = r.bottom - r.top;
    if (w <= 0 || h <= 0 || s.empty()) return;
    BITMAPINFO bi{};
    bi.bmiHeader = {sizeof(BITMAPINFOHEADER), w, -h, 1, 32, BI_RGB};
    DWORD *pixels = nullptr;
    HBITMAP bmp = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, (void **)&pixels, nullptr, 0);
    if (!bmp) return;
    HDC mask = CreateCompatibleDC(dc);
    HGDIOBJ oldBmp = SelectObject(mask, bmp), oldFont = SelectObject(mask, f);
    SetTextColor(mask, RGB(255, 255, 255));
    SetBkMode(mask, TRANSPARENT);
    RECT in{0, 0, w, h};
    DrawTextW(mask, s.c_str(), -1, &in, flags);
    GdiFlush();
    unsigned top = 0;
    for (int i = 0; i < w * h; i++) top = std::max(top, (unsigned)(pixels[i] >> 8 & 255));
    for (int i = 0; i < w * h; i++) {
        unsigned a = top ? (pixels[i] >> 8 & 255) * 255 / top : 0;   // en parlak piksel = tam renk
        pixels[i] = a << 24 | (GetRValue(color) * a / 255) << 16 | (GetGValue(color) * a / 255) << 8 | (GetBValue(color) * a / 255);
    }
    AlphaBlend(dc, r.left, r.top, w, h, mask, 0, 0, w, h, BLENDFUNCTION{AC_SRC_OVER, 0, 255, AC_SRC_ALPHA});
    SelectObject(mask, oldFont);
    SelectObject(mask, oldBmp);
    DeleteDC(mask);
    DeleteObject(bmp);
}
// sığmayan metni önce küçültür, sonra "…" ile keser
static void text(HDC dc, const wstring &s, RECT r, int size, COLORREF color, UINT align = DT_LEFT) {
    bool custom = !g_face.empty();
    HGDIOBJ old = SelectObject(dc, font(size, custom));
    if (custom && !covered(dc, s)) { custom = false; SelectObject(dc, font(size, false)); }
    SIZE ext{};
    for (int z = size; z > 10; z--) {
        SelectObject(dc, font(z, custom));
        GetTextExtentPoint32W(dc, s.c_str(), (int)s.size(), &ext);
        if (ext.cx <= r.right - r.left) break;
    }
    paintText(dc, s, r, (HFONT)GetCurrentObject(dc, OBJ_FONT), color, align | DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS | DT_NOPREFIX);
    SelectObject(dc, old);
}
static void fill(HDC dc, RECT r, COLORREF c) {
    SetBkColor(dc, c);
    ExtTextOutW(dc, 0, 0, ETO_OPAQUE, &r, nullptr, 0, nullptr);
}
static void frame(HDC dc, RECT r, COLORREF c, int t = 1) {
    fill(dc, {r.left, r.top, r.right, r.top + t}, c);
    fill(dc, {r.left, r.bottom - t, r.right, r.bottom}, c);
    fill(dc, {r.left, r.top, r.left + t, r.bottom}, c);
    fill(dc, {r.right - t, r.top, r.right, r.bottom}, c);
}
// uzun metni satırlara böler; kutuya sığana kadar küçültür
static void paragraph(HDC dc, const wstring &s, RECT r, int size, COLORREF color) {
    bool custom = !g_face.empty();
    HGDIOBJ old = SelectObject(dc, font(size, custom));
    if (custom && !covered(dc, s)) custom = false;
    RECT need{};
    for (int z = size; z >= 9; z--) {
        SelectObject(dc, font(z, custom));
        need = {0, 0, r.right - r.left, 0};
        DrawTextW(dc, s.c_str(), -1, &need, DT_WORDBREAK | DT_CALCRECT | DT_NOPREFIX);
        if (need.bottom <= r.bottom - r.top) break;
    }
    r.top += std::max(0L, (r.bottom - r.top - need.bottom) / 2);
    paintText(dc, s, r, (HFONT)GetCurrentObject(dc, OBJ_FONT), color, DT_WORDBREAK | DT_CENTER | DT_NOPREFIX);
    SelectObject(dc, old);
}
// 4 kat sık örnekleyip kenarları yumuşatarak boyar; inside(x, y) r'nin sol üstüne göre piksel alır
template <class F> static void shape(HDC dc, RECT r, COLORREF color, F inside) {
    const int K = 4;
    int w = r.right - r.left, h = r.bottom - r.top;
    if (w <= 0 || h <= 0) return;
    BITMAPINFO bi{};
    bi.bmiHeader = {sizeof(BITMAPINFOHEADER), w, -h, 1, 32, BI_RGB};
    DWORD *pixels = nullptr;
    HBITMAP bmp = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, (void **)&pixels, nullptr, 0);
    if (!bmp) return;
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            int n = 0;
            for (int j = 0; j < K; j++)
                for (int i = 0; i < K; i++)
                    if (inside(x + (i + 0.5) / K, y + (j + 0.5) / K)) n++;
            unsigned a = n * 255 / (K * K);
            pixels[y * w + x] = a << 24 | (GetRValue(color) * a / 255) << 16 | (GetGValue(color) * a / 255) << 8 | (GetBValue(color) * a / 255);
        }
    HDC mem = CreateCompatibleDC(dc);
    HGDIOBJ old = SelectObject(mem, bmp);
    AlphaBlend(dc, r.left, r.top, w, h, mem, 0, 0, w, h, BLENDFUNCTION{AC_SRC_OVER, 0, 255, AC_SRC_ALPHA});
    SelectObject(mem, old);
    DeleteDC(mem);
    DeleteObject(bmp);
}
// program simgesi (ikon.py ile aynı ölçüler, 512'lik tuvalde). aim: ibrenin açısı; full: halka kalın mı
static void paintKnob(HDC dc, int cx, int cy, int size, COLORREF color, double aim, bool full) {
    const double RAD = 3.14159265358979 / 180;
    double ux = cos(aim * RAD), uy = sin(aim * RAD), k = 512.0 / size;
    RECT r{cx - size / 2, cy - size / 2, cx - size / 2 + size, cy - size / 2 + size};
    shape(dc, r, color, [=](double px_, double py_) {
        double X = px_ * k - 256, Y = py_ * k - 256, d0 = sqrt(X * X + Y * Y);
        double edge = cfg.round ? 110 : 0;
        double qx = fabs(X) - (248 - edge), qy = fabs(Y) - (248 - edge);
        double d = sqrt(std::max(qx, 0.0) * std::max(qx, 0.0) + std::max(qy, 0.0) * std::max(qy, 0.0)) +
                   std::min(std::max(qx, qy), 0.0) - edge;
        bool on = d <= 0 && d >= -16;                                                        // çerçeve
        if (d0 >= (full ? 140 : 152) && d0 <= (full ? 186 : 174))                            // halka
            on = on || fmod(atan2(Y, X) / RAD - 135 + 720, 360) <= 270;
        if (d0 <= 106) {                                                                     // düğme ve ibresi
            double along = X * ux + Y * uy, across = fabs(Y * ux - X * uy);
            on = !(along >= 22 && along <= 96 && across <= 19);
        }
        return on;
    });
}
static COLORREF mix(COLORREF a, COLORREF b, double t) {
    auto m = [t](int x, int y) { return (int)lround(x + (y - x) * t); };
    return RGB(m(GetRValue(a), GetRValue(b)), m(GetGValue(a), GetGValue(b)), m(GetBValue(a), GetBValue(b)));
}
static RECT box(int x, int y, int w, int h) { return {px(x), px(y), px(x + w), px(y + h)}; }
// yuvarlak arayüzde köşe yarıçapı, köşelide 0
static int corner(int units) { return cfg.round ? px(units) : 0; }
static void roundFill(HDC dc, RECT r, COLORREF c, int rad) {
    rad = std::min<int>(rad, std::min(r.right - r.left, r.bottom - r.top) / 2);
    if (rad <= 0) { fill(dc, r, c); return; }
    fill(dc, {r.left + rad, r.top, r.right - rad, r.bottom}, c);
    fill(dc, {r.left, r.top + rad, r.left + rad, r.bottom - rad}, c);
    fill(dc, {r.right - rad, r.top + rad, r.right, r.bottom - rad}, c);
    for (int i = 0; i < 4; i++) {
        bool right = i & 1, bottom = i & 2;
        RECT q{right ? r.right - rad : r.left, bottom ? r.bottom - rad : r.top, 0, 0};
        q.right = q.left + rad;
        q.bottom = q.top + rad;
        double cx = right ? 0 : rad, cy = bottom ? 0 : rad, rr = (double)rad * rad;
        shape(dc, q, c, [=](double x, double y) { return (x - cx) * (x - cx) + (y - cy) * (y - cy) <= rr; });
    }
}
// çerçeveli kutu
static void panel(HDC dc, RECT r, COLORREF inside, COLORREF edge, int t, int rad) {
    if (t > 0) roundFill(dc, r, edge, rad);
    roundFill(dc, {r.left + t, r.top + t, r.right - t, r.bottom - t}, inside, std::max(0, rad - t));
}
// pencereyi 32 bit görüntüye çizip köşelerini saydam yaparak ekrana verir
template <class F> static void present(HWND win, int w, int h, int rad, COLORREF background, F draw) {
    HDC screen = GetDC(nullptr), dc = CreateCompatibleDC(screen);
    BITMAPINFO bi{};
    bi.bmiHeader = {sizeof(BITMAPINFOHEADER), w, -h, 1, 32, BI_RGB};
    DWORD *pixels = nullptr;
    HBITMAP bmp = CreateDIBSection(screen, &bi, DIB_RGB_COLORS, (void **)&pixels, nullptr, 0);
    if (bmp) {
        HGDIOBJ old = SelectObject(dc, bmp);
        RECT rc{0, 0, w, h};
        fill(dc, rc, background);
        draw(dc, rc);
        GdiFlush();
        for (int i = 0; i < w * h; i++) pixels[i] |= 0xFF000000;
        rad = std::min(rad, std::min(w, h) / 2);
        for (int y = 0; y < rad; y++)
            for (int x = 0; x < rad; x++) {
                int n = 0;
                for (int j = 0; j < 4; j++)
                    for (int i = 0; i < 4; i++) {
                        double dx = rad - x - (i + 0.5) / 4, dy = rad - y - (j + 0.5) / 4;
                        if (dx * dx + dy * dy <= (double)rad * rad) n++;
                    }
                unsigned a = n * 255 / 16;
                if (a == 255) continue;
                for (int at : {y * w + x, y * w + w - 1 - x, (h - 1 - y) * w + x, (h - 1 - y) * w + w - 1 - x}) {
                    DWORD p = pixels[at];
                    pixels[at] = a << 24 | ((p >> 16 & 255) * a / 255) << 16 | ((p >> 8 & 255) * a / 255) << 8 | ((p & 255) * a / 255);
                }
            }
        POINT src{0, 0};
        SIZE size{w, h};
        BLENDFUNCTION blend{AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
        UpdateLayeredWindow(win, screen, nullptr, &size, dc, &src, 0, &blend, ULW_ALPHA);
        SelectObject(dc, old);
        DeleteObject(bmp);
    }
    DeleteDC(dc);
    ReleaseDC(nullptr, screen);
}
static wstring valueText(const Level &l) {
    return !l.ok ? L"" : l.muted ? T(S_muted) : fmt(S_percent, std::to_wstring(l.percent));
}

// --------------------------------------------------------------------------- ekran göstergesi
static Level g_level;
enum Flash { FLASH_NONE, FLASH_FULL, FLASH_MUTE };
static Flash g_flash = FLASH_NONE;   // %100'de yeşil, sessize alınca kırmızı: bir kez yanar
// hoparlör: waves ise üç dalga, değilse sessiz çarpısı (-1..1 birim kare)
static void speaker(HDC dc, RECT r, bool waves, COLORREF color) {
    double half = (r.right - r.left) / 2.0;
    shape(dc, r, color, [=](double x, double y) {
        double u = x / half - 1, v = y / half - 1;
        if (u >= -0.98 && u <= -0.62 && fabs(v) <= 0.3) return true;                        // gövde
        if (u > -0.62 && u <= -0.2 && fabs(v) <= 0.3 + (u + 0.62) / 0.42 * 0.48) return true;   // koni
        if (waves) {
            double du = u + 0.3, d = sqrt(du * du + v * v);
            if (du <= 0 || fabs(v) > du * 1.15) return false;
            for (double rad : {0.45, 0.82, 1.19})
                if (fabs(d - rad) <= 0.085) return true;
            return false;
        }
        double du = u - 0.45;
        return fabs(du) <= 0.36 && fabs(v) <= 0.36 && (fabs(du - v) <= 0.13 || fabs(du + v) <= 0.13);
    });
}
static const int OSD_SIZE = 160;   // gösterge kare
static int g_media = -1;           // -1: ses göstergesi, 1: oynat, 0: duraklat
static void playIcon(HDC dc, RECT r, COLORREF color) {
    double half = (r.right - r.left) / 2.0;
    shape(dc, r, color, [=](double x, double y) {
        double u = x / half - 1, v = y / half - 1;
        return u >= -0.6 && u <= 0.85 && fabs(v) <= 0.85 * (0.85 - u) / 1.45;
    });
}
static void pauseIcon(HDC dc, RECT r, COLORREF color) {
    double half = (r.right - r.left) / 2.0;
    shape(dc, r, color, [=](double x, double y) {
        double u = fabs(x / half - 1), v = y / half - 1;
        return u >= 0.18 && u <= 0.6 && fabs(v) <= 0.8;
    });
}
static void paintOsd() {
    present(g_osd, px(OSD_SIZE), px(OSD_SIZE), corner(20), C(C_background), [](HDC dc, RECT rc) {
        if (g_media >= 0) {   // oynat yeşil, duraklat kırmızı: simge, altında yazısı
            COLORREF lit = C(g_media ? C_icon_up : C_icon_down);
            panel(dc, rc, C(C_background), lit, px(4), corner(20));
            (g_media ? playIcon : pauseIcon)(dc, box(44, 22, 72, 72), lit);
            text(dc, T(g_media ? S_play : S_pause), box(10, 104, 140, 34), 24, lit, DT_CENTER);
            return;
        }
        COLORREF tint = C(g_flash == FLASH_MUTE ? C_icon_down : C_icon_up);
        COLORREF edge = g_flash ? tint : C(C_border), words = g_flash ? tint : C(C_text);
        panel(dc, rc, C(C_background), edge, g_flash ? px(4) : std::max(1, px(1)), corner(20));
        if (!g_level.ok) {
            paragraph(dc, g_level.title, box(14, 56, 132, 70), 15, words);
            return;
        }
        bool muted = g_level.muted, full = !muted && g_level.percent >= 100;
        if (muted || full) {   // simge yalnızca sessizde (kırmızı) ve %100'de (yeşil), yazı hemen altında
            speaker(dc, box(46, 16, 68, 68), full, C(full ? C_icon_up : C_icon_down));
            text(dc, valueText(g_level), box(10, 90, 140, 32), 24, muted ? C(C_icon_down) : words, DT_CENTER);
        } else {
            text(dc, g_level.title, box(10, 16, 140, 28), 16, words, DT_CENTER);
            text(dc, valueText(g_level), box(10, 54, 140, 56), 40, words, DT_CENTER);
        }
        RECT track = box(20, 130, 120, 12);
        panel(dc, track, C(C_background), edge, std::max(1, px(1)), corner(6));
        if ((!muted || g_flash == FLASH_MUTE) && g_level.percent > 0) {   // yanarken çubuk da kırmızı
            RECT f = track;
            f.right = f.left + MulDiv(track.right - track.left, g_level.percent, 100);
            roundFill(dc, f, g_flash ? tint : C(C_selected), corner(6));
        }
    });
}
// seçilen konuma yerleştirir (ana ekranın görev çubuğu dışındaki alanı) ve en üstte tutar
static void placeOsd() {
    MONITORINFO mi{sizeof(mi)};
    GetMonitorInfoW(MonitorFromPoint({0, 0}, MONITOR_DEFAULTTOPRIMARY), &mi);
    static const int CELL[7][2] = {{0, 0}, {1, 0}, {2, 0}, {1, 1}, {0, 2}, {1, 2}, {2, 2}};
    int w = px(OSD_SIZE), h = px(OSD_SIZE), m = px(12);
    const RECT &r = mi.rcWork;
    const int xs[3] = {r.left + m, (r.left + r.right - w) / 2, r.right - w - m};
    const int ys[3] = {r.top + m, (r.top + r.bottom - h) / 2, r.bottom - h - m};
    SetWindowPos(g_osd, HWND_TOPMOST, xs[CELL[cfg.position][0]], ys[CELL[cfg.position][1]], w, h,
                 SWP_NOACTIVATE | SWP_SHOWWINDOW);
}
// görev çubuğu ipucu: "SES+ | 100%"
static wstring trayTip() {
    if (!g_level.ok) return T(S_app_title);
    return T(S_app_title) + L" | " + (g_level.muted ? T(S_muted) : std::to_wstring(g_level.percent) + L"%");
}
static void trayIcon(DWORD op);
static const UINT DELAY_MS[] = {500, 1000};
static void hideLater(UINT ms) {
    KillTimer(g_osd, TIMER_HIDE);
    SetTimer(g_osd, TIMER_HIDE, ms, nullptr);
}
// durumu günceller; gösterge gizliyse yalnızca görev çubuğu ipucu değişir
static void setLevel(const Level &l) {
    g_level = l;
    if (IsWindowVisible(g_osd)) paintOsd();
    trayIcon(NIM_MODIFY);
}
// ses değişince: göstergeyi aç, seçilen süre sonunda kapat
static void showOsd(const Level &l) {
    bool known = g_level.ok && l.ok;
    bool reached = known && !l.muted && l.percent >= 100 && g_level.percent < 100;
    bool silenced = known && l.muted && !g_level.muted;
    if (reached || silenced) {
        g_flash = silenced ? FLASH_MUTE : FLASH_FULL;
        SetTimer(g_osd, TIMER_FLASH, 450, nullptr);
    } else if ((g_flash == FLASH_MUTE && !l.muted) || (g_flash == FLASH_FULL && (l.muted || l.percent < 100))) {
        g_flash = FLASH_NONE;   // durum değişti: eski renk kalmasın
        KillTimer(g_osd, TIMER_FLASH);
    }
    g_level = l;
    g_media = -1;
    paintOsd();
    placeOsd();
    trayIcon(NIM_MODIFY);
    hideLater(g_flash ? std::max<UINT>(DELAY_MS[cfg.delay], 800) : DELAY_MS[cfg.delay]);   // yanıp sönme görülsün
}
// konumu göstermek için bir kez açar, seçili süre sonunda kapatır
static void preview() {
    g_level = apply(0);
    g_media = -1;
    paintOsd();
    placeOsd();
    hideLater(DELAY_MS[cfg.delay]);
}
// ses başka yerden değişse de gösterge ve ipucu güncel kalır
static void pollVolume() {
    Level l = apply(0);
    if (l.percent != g_level.percent || l.muted != g_level.muted || l.ok != g_level.ok)
        showOsd(l);
    else if (l.title != g_level.title)
        setLevel(l);
    else if (IsWindowVisible(g_osd) && !FindWindowW(MENU_CLASS, nullptr))
        placeOsd();   // başka pencere üstüne çıktıysa
}
static LRESULT CALLBACK osdProc(HWND w, UINT m, WPARAM wp, LPARAM lp) {
    if (m == WM_TIMER) {
        KillTimer(w, wp);
        if (wp == TIMER_FLASH) {
            g_flash = FLASH_NONE;
            paintOsd();
        } else {
            ShowWindow(w, SW_HIDE);
        }
        return 0;
    }
    return DefWindowProcW(w, m, wp, lp);
}

// --------------------------------------------------------------------------- medya durumu
// Windows 10 1809+: etkin oynatıcının çalıyor mu duraklatılmış mı olduğunu okur (WinRT, elle tanımlı arayüz).
typedef HRESULT (WINAPI *CreateStringFn)(PCWSTR, UINT32, void **);
typedef HRESULT (WINAPI *DeleteStringFn)(void *);
typedef HRESULT (WINAPI *FactoryFn)(void *, REFIID, void **);
template <class... A> static HRESULT slot(void *object, int index, A... args) {
    auto f = reinterpret_cast<HRESULT (WINAPI *)(void *, A...)>((*static_cast<void ***>(object))[index]);
    return f(object, args...);
}
static void release(void *object) { if (object) static_cast<IUnknown *>(object)->Release(); }
static void *g_mediaRequest = nullptr, *g_mediaManager = nullptr;
static void requestMedia() {
    HMODULE combase = LoadLibraryExW(L"combase.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!combase) return;
    auto create = reinterpret_cast<CreateStringFn>(reinterpret_cast<void *>(GetProcAddress(combase, "WindowsCreateString")));
    auto destroy = reinterpret_cast<DeleteStringFn>(reinterpret_cast<void *>(GetProcAddress(combase, "WindowsDeleteString")));
    auto factory = reinterpret_cast<FactoryFn>(reinterpret_cast<void *>(GetProcAddress(combase, "RoGetActivationFactory")));
    if (!create || !destroy || !factory) return;
    static const wchar_t NAME[] = L"Windows.Media.Control.GlobalSystemMediaTransportControlsSessionManager";
    static const GUID STATICS = {0x2050C4EE, 0x11A0, 0x57DE, {0xAE, 0xD7, 0xC9, 0x7C, 0x70, 0x33, 0x82, 0x45}};
    void *name = nullptr, *statics = nullptr;
    if (FAILED(create(NAME, (UINT32)wcslen(NAME), &name))) return;
    if (SUCCEEDED(factory(name, STATICS, &statics)) && statics) {
        slot(statics, 6, &g_mediaRequest);   // RequestAsync
        release(statics);
    }
    destroy(name);
}
static void *mediaManager() {
    if (g_mediaManager || !g_mediaRequest) return g_mediaManager;
    static const GUID ASYNC_INFO = {0x00000036, 0x0000, 0x0000, {0xC0, 0, 0, 0, 0, 0, 0, 0x46}};
    void *info = nullptr;
    int status = 0;   // 0 sürüyor, 1 tamam
    if (FAILED(static_cast<IUnknown *>(g_mediaRequest)->QueryInterface(ASYNC_INFO, &info))) return nullptr;
    slot(info, 7, &status);
    release(info);
    if (status == 0) return nullptr;
    if (status == 1) slot(g_mediaRequest, 8, &g_mediaManager);   // GetResults
    release(g_mediaRequest);
    g_mediaRequest = nullptr;
    return g_mediaManager;
}
// 1: çalıyor, 0: duraklatıldı ya da durdu, -1: bilinmiyor
static int mediaState() {
    void *manager = mediaManager(), *session = nullptr, *info = nullptr;
    int status = -1;
    if (!manager || FAILED(slot(manager, 6, &session)) || !session) return -1;   // GetCurrentSession
    if (SUCCEEDED(slot(session, 9, &info)) && info) slot(info, 7, &status);      // GetPlaybackInfo, PlaybackStatus
    release(info);
    release(session);
    return status == 4 ? 1 : status == 3 || status == 5 ? 0 : -1;
}
static void showMedia(int state) {
    g_media = state;
    g_flash = FLASH_NONE;
    KillTimer(g_osd, TIMER_FLASH);
    paintOsd();
    placeOsd();
    hideLater(DELAY_MS[cfg.delay]);
}
static int g_mediaShown = -1, g_mediaTicks = 0;
// tuş gönderildikten sonra oynatıcının yeni durumunu bekler
static void watchMedia(int before) {
    g_mediaShown = before;
    g_mediaTicks = 0;
    SetTimer(g_main, TIMER_MEDIA, 60, nullptr);
}
static void mediaTick() {
    int now = mediaState();
    bool known = g_mediaShown >= 0;
    if (now >= 0 && now != g_mediaShown && (known || g_mediaTicks >= 5)) showMedia(g_mediaShown = now);
    if (++g_mediaTicks < 25) return;   // 1,5 sn
    KillTimer(g_main, TIMER_MEDIA);
    if (now >= 0 && g_media < 0) showMedia(now);
}

// --------------------------------------------------------------------------- klavye
static bool isModifier(UINT vk) {
    return vk == VK_SHIFT || vk == VK_CONTROL || vk == VK_MENU || vk == VK_LWIN || vk == VK_RWIN ||
           (vk >= VK_LSHIFT && vk <= VK_RMENU);
}
static UINT modifiers() {
    UINT m = 0;
    if (GetAsyncKeyState(VK_CONTROL) & 0x8000) m |= MOD_CONTROL;
    if (GetAsyncKeyState(VK_MENU) & 0x8000) m |= MOD_ALT;
    if (GetAsyncKeyState(VK_SHIFT) & 0x8000) m |= MOD_SHIFT;
    if ((GetAsyncKeyState(VK_LWIN) | GetAsyncKeyState(VK_RWIN)) & 0x8000) m |= MOD_WIN;
    return m;
}
// Kanca hızlı dönmeli: ses (COM) işleri ana pencereye postalanır.
static LRESULT CALLBACK keyboardHook(int code, WPARAM wp, LPARAM lp) {
    if (code != HC_ACTION) return CallNextHookEx(g_hook, code, wp, lp);
    if (((KBDLLHOOKSTRUCT *)lp)->dwExtraInfo == OWN_INPUT) return CallNextHookEx(g_hook, code, wp, lp);
    UINT vk = ((KBDLLHOOKSTRUCT *)lp)->vkCode;
    bool down = wp == WM_KEYDOWN || wp == WM_SYSKEYDOWN;
    if (!down) {
        if (g_swallowed.erase(vk)) return 1;
    } else if (g_capture >= 0) {
        if (!isModifier(vk)) {
            PostMessageW(g_main, WM_CAPTURED, vk, modifiers());
            g_swallowed.insert(vk);
            return 1;
        }
    } else {
        UINT mods = modifiers();
        for (int i = 0; i < ACT_COUNT; i++) {
            if (cfg.keys[i].vk != vk || cfg.keys[i].mods != mods) continue;
            bool first = g_swallowed.insert(vk).second;
            if (first || i != ACT_CLICK) PostMessageW(g_main, WM_ACTION, i, 0);   // tıklama basılı tutunca bir kez
            return 1;
        }
        if (vk == VK_VOLUME_MUTE && !mods) {
            if (g_swallowed.insert(vk).second) PostMessageW(g_main, WM_ACTION, ACT_MUTE, 0);   // basılı tutunca bir kez
            return 1;
        }
    }
    return CallNextHookEx(g_hook, code, wp, lp);
}

// --------------------------------------------------------------------------- bayraklar
// Translate\kod.png, yoksa Language\kod.png, yoksa programdaki; yalnız tam 150x100 piksel olanlar
struct Flag { Gdiplus::GpImage *image; IStream *stream; bool clear; };   // clear: saydam yeri var
static std::map<wstring, Flag> g_flags;
static const UINT FLAG_W = 150, FLAG_H = 100;
static Flag decodeFlag(const std::string &png) {
    Flag f{nullptr, nullptr, false};
    if (png.empty()) return f;
    f.stream = SHCreateMemStream((const BYTE *)png.data(), (UINT)png.size());
    UINT w = 0, h = 0;
    if (f.stream && Gdiplus::DllExports::GdipLoadImageFromStream(f.stream, &f.image) == Gdiplus::Ok) {
        Gdiplus::DllExports::GdipGetImageWidth(f.image, &w);
        Gdiplus::DllExports::GdipGetImageHeight(f.image, &h);
    }
    if (w != FLAG_W || h != FLAG_H) {
        if (f.image) Gdiplus::DllExports::GdipDisposeImage(f.image);
        if (f.stream) f.stream->Release();
        f = {nullptr, nullptr, false};
    }
    for (UINT y = 0; f.image && !f.clear && y < h; y++)
        for (UINT x = 0; x < w; x++) {
            Gdiplus::ARGB c = 0;
            Gdiplus::DllExports::GdipBitmapGetPixel((Gdiplus::GpBitmap *)f.image, x, y, &c);
            if (c >> 24 < 250) { f.clear = true; break; }
        }
    return f;
}
static void clearFlags() {
    for (auto &p : g_flags)
        if (p.second.image) {
            Gdiplus::DllExports::GdipDisposeImage(p.second.image);
            p.second.stream->Release();
        }
    g_flags.clear();
}
static Flag findFlag(const wstring &code) {
    auto it = g_flags.find(code);
    if (it != g_flags.end()) return it->second;
    Flag f{nullptr, nullptr, false};
    if (code.find_first_of(L"\\/:") == wstring::npos) {
        f = decodeFlag(readBytes(transDir() + code + L".png"));
        if (!f.image) f = decodeFlag(readBytes(langDir() + code + L".png"));
    }
    if (!f.image) f = decodeFlag(resourceBytes(L"FLAG_" + upper(code, false)));
    g_flags[code] = f;
    return f;
}
static void flag(HDC dc, const wstring &code, RECT r) {
    Flag f = findFlag(code);
    if (f.image) {
        Gdiplus::GpGraphics *g = nullptr;
        if (Gdiplus::DllExports::GdipCreateFromHDC(dc, &g) != Gdiplus::Ok) return;
        Gdiplus::DllExports::GdipSetInterpolationMode(g, Gdiplus::InterpolationModeHighQualityBicubic);
        Gdiplus::DllExports::GdipSetPixelOffsetMode(g, Gdiplus::PixelOffsetModeHighQuality);
        Gdiplus::DllExports::GdipDrawImageRectI(g, f.image, r.left, r.top, r.right - r.left, r.bottom - r.top);
        Gdiplus::DllExports::GdipDeleteGraphics(g);
    } else {   // bayrağı olmayan dil: kodu
        text(dc, upper(code.substr(0, 3), false), r, 11, C(C_text), DT_CENTER);
    }
    if (!f.clear) frame(dc, r, C(C_border), 1);   // Nepal gibi dikdörtgen olmayan bayraklar çerçevesiz
}

// --------------------------------------------------------------------------- simgeler (-1..1 birim kare)
enum Icon { I_SUN, I_MOON, I_SQUARE, I_ROUND, I_RESET };
static void icon(HDC dc, Icon kind, int cx, int cy, int size, COLORREF color) {
    RECT r{cx - size / 2, cy - size / 2, cx - size / 2 + size, cy - size / 2 + size};
    double half = size / 2.0;
    shape(dc, r, color, [=](double x, double y) {
        const double RAD = 3.14159265358979 / 180;
        double u = x / half - 1, v = y / half - 1, d = sqrt(u * u + v * v), big = std::max(fabs(u), fabs(v));
        switch (kind) {
        case I_SUN:
            if (d <= 0.45) return true;
            for (int k = 0; k < 8; k++) {
                double c = cos(k * 45 * RAD), s = sin(k * 45 * RAD), along = u * c + v * s;
                if (along >= 0.65 && along <= 1.0 && fabs(v * c - u * s) <= 0.11) return true;
            }
            return false;
        case I_MOON:
            return d <= 0.9 && (u - 0.45) * (u - 0.45) + (v + 0.35) * (v + 0.35) > 0.72 * 0.72;
        case I_SQUARE:
            return big <= 0.82 && big > 0.56;
        case I_ROUND: {   // yuvarlatılmış kare
            auto dist = [&](double hw, double rad) {
                double qx = fabs(u) - (hw - rad), qy = fabs(v) - (hw - rad);
                return sqrt(std::max(qx, 0.0) * std::max(qx, 0.0) + std::max(qy, 0.0) * std::max(qy, 0.0)) +
                       std::min(std::max(qx, qy), 0.0) - rad;
            };
            return dist(0.86, 0.6) <= 0 && dist(0.58, 0.34) > 0;
        }
        default: {   // geri dönüş oku
            double a = fmod(atan2(v, u) / RAD + 360, 360);
            if (d >= 0.56 && d <= 0.82 && !(a > 180 && a < 265)) return true;
            double px0 = cos(265 * RAD) * 0.69, py0 = sin(265 * RAD) * 0.69;   // ok ucu
            double tx = sin(265 * RAD), ty = -cos(265 * RAD), nx = cos(265 * RAD), ny = sin(265 * RAD);
            double along = (u - px0) * tx + (v - py0) * ty, across = fabs((u - px0) * nx + (v - py0) * ny);
            return along >= 0 && along <= 0.55 && across <= 0.4 * (1 - along / 0.55);
        }
        }
    });
}

// GitHub işareti: resmî Octicons "mark-github" simgesinin 128x128 saydamlık haritası (MIT)
static void github(HDC dc, RECT r, COLORREF color) {
    static const std::string mask = resourceBytes(L"GITHUB");
    if (mask.size() != 128 * 128) return;
    double k = 128.0 / (r.right - r.left);
    shape(dc, r, color, [=](double x, double y) {
        int u = std::min(127, std::max(0, (int)(x * k))), v = std::min(127, std::max(0, (int)(y * k)));
        return (BYTE)mask[v * 128 + u] > 127;
    });
}

// --------------------------------------------------------------------------- program penceresi
enum Page { P_HOME, P_SETTINGS };
enum Drawer { D_NONE, D_LANG, D_FONT };
enum { Z_CLOSE = 1, Z_TAB, Z_KEY, Z_STEP, Z_RESET, Z_LANGS, Z_FONTS, Z_STARTUP, Z_POSITION, Z_DELAY, Z_AUTHOR, Z_THEME, Z_SHAPE,
       Z_LANG, Z_FONT, Z_FOLDER, Z_SHUT, Z_CLICKMODE, Z_NOTHING };
struct Zone { RECT r; int id, arg; };
static std::vector<Zone> g_zones;
static int g_hover = -1, g_focus = -1, g_page = P_HOME;
static int g_drawer = D_NONE, g_scroll = 0;
static double g_open = 0;             // çekmecenin açıklığı 0..1
static bool g_closing = false;
static double g_anim;                 // anahtarın konumu: 0 kapalı, 1 açık
static const int WIN_W = 460, WIN_H = 600, DRAWER_H = 480, ROW = 43, LIST_H = 364;
static const int STEPS[] = {1, 5, 10};

static wstring keyName(Key k) {
    wstring s;
    if (k.mods & MOD_CONTROL) s += T(S_key_ctrl) + L" + ";
    if (k.mods & MOD_ALT) s += T(S_key_alt) + L" + ";
    if (k.mods & MOD_SHIFT) s += T(S_key_shift) + L" + ";
    if (k.mods & MOD_WIN) s += T(S_key_win) + L" + ";
    if (k.vk == VK_VOLUME_DOWN) return s + T(S_key_volume_down);
    if (k.vk == VK_VOLUME_UP) return s + T(S_key_volume_up);
    if (k.vk == VK_VOLUME_MUTE) return s + T(S_knob_click);
    if (k.vk >= VK_F1 && k.vk <= VK_F24) return s + L"F" + std::to_wstring(k.vk - VK_F1 + 1);
    UINT sc = MapVirtualKeyW(k.vk, MAPVK_VK_TO_VSC);
    bool extended = k.vk >= VK_PRIOR && k.vk <= VK_DELETE;
    wchar_t buf[64] = L"";
    if (sc && GetKeyNameTextW((LONG)((sc << 16) | (extended ? 1 << 24 : 0)), buf, 64)) {
        wstring name = buf;
        bool ascii = std::all_of(name.begin(), name.end(), [](wchar_t c) { return c < 128; });
        return s + upper(name, !ascii && cfg.language == L"tr");
    }
    return s + fmt(S_key_other, std::to_wstring(k.vk));
}
static void render();
static void redraw() { if (g_settings) render(); }

// tıklanabilir alan ekler; üzerindeyse/odaktaysa true
static bool zone(RECT r, int id, int arg = 0) {
    int i = (int)g_zones.size();
    g_zones.push_back({r, id, arg});
    return i == g_hover || i == g_focus;
}
static int thickness(bool hot) { return hot ? std::max(2, px(2)) : std::max(1, px(1)); }
static COLORREF box3(HDC dc, RECT r, bool hot, bool on) {   // düğme zemini; yazı rengini döndürür
    panel(dc, r, C(on ? C_selected : C_background), C(C_border), thickness(hot), corner(10));
    return C(on ? C_selected_text : C_text);
}
static void button(HDC dc, RECT r, const wstring &label, int id, int arg = 0, bool on = false) {
    COLORREF c = box3(dc, r, zone(r, id, arg), on);
    RECT in{r.left + px(6), r.top, r.right - px(6), r.bottom};
    text(dc, label, in, 15, c, DT_CENTER);
}
static void iconButton(HDC dc, RECT r, Icon kind, const wstring &label, int id, int arg, bool on) {
    COLORREF c = box3(dc, r, zone(r, id, arg), on);
    icon(dc, kind, r.left + px(19), (r.top + r.bottom) / 2, px(18), c);
    RECT in{r.left + px(32), r.top, r.right - px(5), r.bottom};
    text(dc, label, in, 14, c, DT_CENTER);
}
static void switchRow(HDC dc, int y, const wstring &label, int id, double t) {
    zone(box(24, y, 412, 44), id);
    if (g_focus == (int)g_zones.size() - 1) frame(dc, box(20, y, 420, 44), C(C_border), std::max(1, px(1)));
    text(dc, label, box(28, y, 340, 44), 15, C(C_text));
    RECT r = box(380, y + 7, 52, 30);
    int w = r.right - r.left, h = r.bottom - r.top, gap = std::max(2, px(2));
    double e = t * t * (3 - 2 * t), pi = 3.14159265358979;   // yumuşak hızlanıp yavaşlama
    COLORREF track = mix(C(C_switch_off), C(C_switch_on), e);
    roundFill(dc, r, track, cfg.round ? h / 2 : 0);
    int size = h - 2 * gap, stretch = (int)(sin(t * pi) * h * 0.3);   // iPhone'daki gibi uzayıp kayar
    int left = r.left + gap + (int)lround(e * (w - 2 * gap - size - stretch));
    roundFill(dc, {left, r.top + gap, left + size + stretch, r.top + gap + size}, C(C_switch_knob), cfg.round ? size / 2 : 0);
}
static bool g_blink = false;   // varsayılan tuşu yeşil yanıyor
static void playPauseIcon(HDC dc, RECT r, COLORREF color) {   // üçgen ve iki çubuk
    double half = (r.right - r.left) / 2.0;
    shape(dc, r, color, [=](double x, double y) {
        double u = x / half - 1, v = y / half - 1;
        if (u >= -0.95 && u <= 0.05) return fabs(v) <= 0.62 * (0.05 - u);
        return fabs(v) <= 0.6 && ((u >= 0.24 && u <= 0.48) || (u >= 0.68 && u <= 0.92));
    });
}
// ana ekrandaki tuş kutusu
static void keyButton(HDC dc, int y, int action) {
    bool waiting = g_capture == action;
    RECT r = box(212, y, 224, 42);
    COLORREF c = box3(dc, r, zone(r, Z_KEY, action), waiting);
    text(dc, waiting ? T(S_press_key) : keyName(cfg.keys[action]), box(218, y, 212, 42), 15, c, DT_CENTER);
}
static void paintHome(HDC dc) {
    paintKnob(dc, px(230), px(226), px(180), C(C_text), 315, true);
    const int order[2] = {ACT_UP, ACT_DOWN};   // üstte ses açma
    for (int row = 0; row < 2; row++) {
        int i = order[row], y = 332 + row * 50;
        bool up = i == ACT_UP;
        paintKnob(dc, px(41), px(y + 21), px(34), C(up ? C_icon_up : C_icon_down), up ? 45 : 135, up);
        text(dc, T(up ? S_raise_volume : S_lower_volume), box(68, y, 136, 42), 15, C(C_text));
        keyButton(dc, y, i);
    }
    // knob tıklaması: oynat/duraklat ya da sessiz; seçili yeşil, diğeri kırmızı
    for (int i = 0; i < 2; i++) {
        bool play = i == 0, on = play == cfg.playPause;
        RECT r = box(24 + i * 92, 432, 88, 42);
        bool hot = zone(r, Z_CLICKMODE, i);
        roundFill(dc, r, C(on ? C_icon_up : C_icon_down), corner(10));
        if (hot) frame(dc, r, C(C_text), std::max(2, px(2)));
        RECT sign = box(24 + i * 92 + 31, 432 + 8, 26, 26);
        if (play) playPauseIcon(dc, sign, RGB(0, 0, 0));
        else speaker(dc, sign, false, RGB(0, 0, 0));
    }
    keyButton(dc, 432, ACT_CLICK);
    // ses artırma düzeyi: küçük tuşlar, sağa dayalı
    text(dc, T(S_volume_step), box(24, 486, 248, 26), 15, C(C_text));
    for (int i = 0; i < 3; i++) {
        RECT r = box(280 + i * 54, 486, 48, 26);
        COLORREF c = box3(dc, r, zone(r, Z_STEP, STEPS[i]), cfg.step == STEPS[i]);
        text(dc, std::to_wstring(STEPS[i]) + L"%", r, 13, c, DT_CENTER);
    }
    // varsayılan tuşlar: sağ altta; üstüne gelince kırmızı, tıklayınca bir kez yeşil
    HGDIOBJ old = SelectObject(dc, font(14, !g_face.empty()));
    SIZE size{};
    GetTextExtentPoint32W(dc, T(S_default_keys).c_str(), (int)T(S_default_keys).size(), &size);
    SelectObject(dc, old);
    int width = std::min(412, (int)ceil(size.cx / g_scale) + 56), left = 436 - width;
    RECT r = box(left, 540, width, 36);
    bool hot = zone(r, Z_RESET);
    COLORREF tint = C(g_blink ? C_icon_up : hot ? C_icon_down : C_text);
    panel(dc, r, C(C_background), g_blink || hot ? tint : C(C_border), g_blink || hot ? std::max(2, px(2)) : std::max(1, px(1)), corner(10));
    icon(dc, I_RESET, px(left + 21), px(558), px(18), tint);
    text(dc, T(S_default_keys), box(left + 36, 540, width - 46, 36), 14, tint, DT_CENTER);
}
static wstring languageName(const Language &l) { return upper(l.name, l.code == L"tr" || l.code == L"az"); }
static void dot(HDC dc, int cx, int cy, int radius, COLORREF color) {
    RECT r = box(cx - radius, cy - radius, radius * 2, radius * 2);
    double half = (r.right - r.left) / 2.0;
    bool round = cfg.round;   // köşeli temada kare, yuvarlakta top
    shape(dc, r, color, [=](double x, double y) { return !round || (x - half) * (x - half) + (y - half) * (y - half) <= half * half; });
}
static void paintOptions(HDC dc) {
    text(dc, T(S_language), box(24, 106, 180, 36), 15, C(C_text));
    button(dc, box(212, 106, 224, 36), L"", Z_LANGS);
    flag(dc, cfg.language, box(222, 114, 30, 20));
    text(dc, T(S_language_name), box(258, 106, 146, 36), 15, C(C_text), DT_CENTER);
    text(dc, L"›", box(412, 105, 18, 36), 20, C(C_text), DT_CENTER);

    text(dc, T(S_font_title), box(24, 148, 180, 36), 15, C(C_text));
    button(dc, box(212, 148, 224, 36), fontName() + L"  ›", Z_FONTS);

    text(dc, T(S_theme), box(24, 194, 180, 36), 15, C(C_text));
    iconButton(dc, box(212, 194, 110, 36), I_SUN, T(S_theme_light), Z_THEME, 1, cfg.light);
    iconButton(dc, box(326, 194, 110, 36), I_MOON, T(S_theme_dark), Z_THEME, 0, !cfg.light);
    text(dc, T(S_shape), box(24, 236, 180, 36), 15, C(C_text));
    iconButton(dc, box(212, 236, 110, 36), I_SQUARE, T(S_shape_square), Z_SHAPE, 0, !cfg.round);
    iconButton(dc, box(326, 236, 110, 36), I_ROUND, T(S_shape_round), Z_SHAPE, 1, cfg.round);

    switchRow(dc, 276, T(S_startup), Z_STARTUP, g_anim);

    // konum: bir monitör; yuvarlak noktalar göstergenin durabileceği yedi yer (seçili yeşil, diğerleri kırmızı)
    text(dc, T(S_position), box(24, 322, 180, 84), 15, C(C_text));
    int edge = std::max(2, px(3));
    panel(dc, box(212, 322, 224, 84), C(C_background), C(C_border), edge, corner(10));
    fill(dc, box(312, 406, 24, 8), C(C_border));                       // monitör ayağı
    roundFill(dc, box(288, 414, 72, 5), C(C_border), corner(2));
    static const int CELL[7][2] = {{0, 0}, {1, 0}, {2, 0}, {1, 1}, {0, 2}, {1, 2}, {2, 2}};
    for (int i = 0; i < 7; i++) {
        int cx = 232 + CELL[i][0] * 92, cy = 340 + CELL[i][1] * 24;
        zone(box(cx - 16, cy - 11, 32, 22), Z_POSITION, i);
        if (g_focus == (int)g_zones.size() - 1) dot(dc, cx, cy, 11, C(C_border)), dot(dc, cx, cy, 9, C(C_background));
        dot(dc, cx, cy, 7, C(cfg.position == i ? C_icon_up : C_icon_down));
    }

    // kaybolma süresi: kaydırma çubuğu
    text(dc, T(S_hide_delay), box(24, 424, 182, 36), 15, C(C_text));
    const wchar_t *seconds[] = {L"0.5", L"1"};
    for (int i = 0; i < 2; i++) {   // seçili yeşil, diğeri kırmızı; yazı siyah
        RECT r = box(212 + i * 114, 424, 110, 36);
        bool hot = zone(r, Z_DELAY, i);
        panel(dc, r, C(cfg.delay == i ? C_icon_up : C_icon_down), C(C_border), hot ? std::max(2, px(2)) : 0, corner(10));
        text(dc, seconds[i], r, 16, RGB(0, 0, 0), DT_CENTER);
    }

    panel(dc, box(24, 474, 412, 100), C(C_background), C(C_border), std::max(1, px(1)), corner(10));
    paragraph(dc, T(S_close_note), box(40, 480, 380, 88), 14, C(C_icon_down));
}
static int rowCount() { return g_drawer == D_LANG ? (int)g_languages.size() : (int)g_fonts.size() + 1; }
static void clampScroll() { g_scroll = std::max(0, std::min(g_scroll, rowCount() * ROW - LIST_H)); }
// alttan kayarak açılan seçim çekmecesi
static void paintDrawer(HDC dc, RECT rc) {
    g_zones.clear();
    zone(rc, Z_SHUT);
    double e = 1 - (1 - g_open) * (1 - g_open) * (1 - g_open);

    HDC black = CreateCompatibleDC(dc);   // arkayı karart
    BITMAPINFO bi{};
    bi.bmiHeader = {sizeof(BITMAPINFOHEADER), 1, -1, 1, 32, BI_RGB};
    DWORD *dot = nullptr;
    HBITMAP bmp = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, (void **)&dot, nullptr, 0);
    HGDIOBJ old = SelectObject(black, bmp);
    *dot = 0;
    AlphaBlend(dc, 0, 0, rc.right, rc.bottom, black, 0, 0, 1, 1, BLENDFUNCTION{AC_SRC_OVER, 0, (BYTE)(170 * e), 0});
    SelectObject(black, old);
    DeleteObject(bmp);
    DeleteDC(black);

    int top = WIN_H - (int)lround(DRAWER_H * e);
    RECT sheet = box(0, top, WIN_W, WIN_H - top);   // alt kenarı pencereyle aynı: çerçeve kaybolmaz
    panel(dc, sheet, C(C_background), C(C_border), std::max(1, px(1)), corner(18));
    zone(sheet, Z_NOTHING);
    text(dc, T(g_drawer == D_LANG ? S_language : S_font_title), box(24, top + 12, 340, 34), 18, C(C_text));
    button(dc, box(400, top + 12, 36, 34), L"×", Z_SHUT);

    clampScroll();
    RECT list = box(24, top + 58, 412, LIST_H);
    int saved = SaveDC(dc);
    IntersectClipRect(dc, list.left, list.top, list.right, list.bottom);
    bool scrolls = rowCount() * ROW > LIST_H;
    int width = scrolls ? 400 : 412;
    for (int i = 0; i < rowCount(); i++) {
        int y = top + 58 + i * ROW - g_scroll;
        RECT r = box(24, y, width, ROW - 5), seen;
        if (!IntersectRect(&seen, &r, &list)) continue;
        int id = g_drawer == D_LANG ? Z_LANG : Z_FONT, arg = g_drawer == D_LANG ? i : i - 1;
        bool on = g_drawer == D_LANG ? g_languages[i].code == cfg.language : (i ? g_fonts[i - 1].file : L"") == g_fontFile;
        COLORREF c = box3(dc, r, zone(seen, id, arg), on);
        if (g_drawer == D_LANG) {
            flag(dc, g_languages[i].code, box(38, y + 9, 30, 20));
            text(dc, languageName(g_languages[i]), box(82, y, width - 72, ROW - 5), 15, c);
        } else {
            text(dc, i ? upper(g_fonts[i - 1].family, false) : T(S_default_font), box(38, y, width - 28, ROW - 5), 15, c);
        }
    }
    RestoreDC(dc, saved);
    if (scrolls) {
        int total = rowCount() * ROW, bar = std::max(30, LIST_H * LIST_H / total);
        int at = top + 58 + (LIST_H - bar) * g_scroll / (total - LIST_H);
        roundFill(dc, box(430, at, 6, bar), C(C_border), corner(3));
    }
    button(dc, box(24, top + DRAWER_H - 50, 412, 36), T(S_open_folder), Z_FOLDER);
}
static void render() {
    present(g_settings, px(WIN_W), px(WIN_H), corner(18), C(C_background), [](HDC dc, RECT rc) {
        g_zones.clear();
        int thin = std::max(1, px(1));
        panel(dc, rc, C(C_background), C(C_border), thin, corner(18));

        wstring who = T(S_author) + L": " + upper(AUTHOR, false);
        HGDIOBJ old = SelectObject(dc, font(12, !g_face.empty()));
        SIZE size{};
        GetTextExtentPoint32W(dc, who.c_str(), (int)who.size(), &size);
        SelectObject(dc, old);
        int width = std::min(212, (int)ceil(size.cx / g_scale) + 40), left = 406 - width;
        text(dc, T(S_app_title), box(24, 4, left - 32, 46), 22, C(C_text));
        RECT link = box(left, 10, width, 32);
        if (zone(link, Z_AUTHOR)) panel(dc, link, C(C_background), C(C_border), thin, corner(9));
        github(dc, box(left + 8, 17, 18, 18), C(C_text));
        text(dc, who, box(left + 31, 10, width - 36, 32), 12, C(C_text));
        RECT close = box(412, 8, 36, 36);
        bool closing = zone(close, Z_CLOSE);
        if (closing) roundFill(dc, close, C(C_icon_down), corner(9));
        text(dc, L"×", box(412, 7, 36, 36), 28, C(closing ? C_switch_knob : C_text), DT_CENTER);
        fill(dc, {thin, px(52), rc.right - thin, px(52) + thin}, C(C_border));

        button(dc, box(24, 64, 202, 34), T(S_tab_home), Z_TAB, P_HOME, g_page == P_HOME);
        button(dc, box(234, 64, 202, 34), T(S_tab_settings), Z_TAB, P_SETTINGS, g_page == P_SETTINGS);
        if (g_page == P_HOME) paintHome(dc);
        else paintOptions(dc);
        if (g_saveFailed) text(dc, T(S_err_save), box(24, 578, 412, 18), 11, C(C_text), DT_CENTER);
        if (g_drawer != D_NONE) paintDrawer(dc, rc);
    });
}
static void setDelay(int index) {
    index = std::max(0, std::min(2, index));
    if (index == cfg.delay) return;
    cfg.delay = index;
    saveConfig();
    redraw();
    preview();   // seçilen süreyi göster
}
static void goPage(int page) {
    g_page = page;
    g_capture = -1;
    g_hover = g_focus = -1;
    g_drawer = D_NONE;
    redraw();
}
static void openDrawer(int kind) {
    if (kind == D_FONT) scanFonts();   // yeni eklenen fontlar da görünsün
    g_drawer = kind;
    g_open = 0;
    g_closing = false;
    g_hover = g_focus = -1;
    g_scroll = 0;
    for (int i = 0; kind == D_LANG && i < (int)g_languages.size(); i++)
        if (g_languages[i].code == cfg.language) g_scroll = (i - 3) * ROW;   // seçili dil görünsün
    SetTimer(g_settings, TIMER_ANIM, 15, nullptr);
}
static void closeDrawer() {
    g_closing = true;
    g_hover = g_focus = -1;
    SetTimer(g_settings, TIMER_ANIM, 15, nullptr);
}
static void trayIcon(DWORD op);
static void openFolder(HWND w, const wstring &path) {   // explorer üzerinden: yönetici hakkı devretmez
    SetWindowPos(w, HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);   // açılan görünsün
    ShellExecuteW(w, L"open", L"explorer.exe", (L"\"" + path + L"\"").c_str(), nullptr, SW_SHOWNORMAL);
}
static void activate(HWND w, Zone z) {
    if (z.id != Z_KEY) g_capture = -1;
    const Config before = cfg;
    switch (z.id) {
    case Z_CLOSE: DestroyWindow(w); return;   // program tepside çalışmaya devam eder
    case Z_TAB: goPage(z.arg); return;
    case Z_KEY: g_capture = z.arg; break;
    case Z_CLICKMODE: cfg.playPause = z.arg == 0; saveConfig(); break;
    case Z_STEP: cfg.step = z.arg; saveConfig(); break;
    case Z_RESET: {
        g_blink = true;
        SetTimer(w, TIMER_BLINK, 450, nullptr);
        Config d;
        std::copy(d.keys, d.keys + ACT_COUNT, cfg.keys);
        saveConfig();
        break;
    }
    case Z_THEME: cfg.light = z.arg != 0; saveConfig(); break;
    case Z_SHAPE: cfg.round = z.arg != 0; saveConfig(); break;
    case Z_DELAY: setDelay(z.arg); return;
    case Z_POSITION:
        if (z.arg == cfg.position) return;
        cfg.position = z.arg; saveConfig(); redraw(); preview(); return;   // yeni yeri göster
    case Z_AUTHOR: openFolder(w, GITHUB); break;   // explorer adresi varsayılan tarayıcıda açar
    case Z_STARTUP:
        if (!setStartup(w, !startupEnabled())) MessageBoxW(w, T(S_err_startup).c_str(), T(S_app_title).c_str(), MB_ICONWARNING);
        SetTimer(w, TIMER_ANIM, 15, nullptr);
        break;
    case Z_LANGS: openDrawer(D_LANG); break;
    case Z_FONTS: openDrawer(D_FONT); break;
    case Z_SHUT: closeDrawer(); break;
    case Z_LANG:
        if (z.arg < (int)g_languages.size()) {
            cfg.language = g_languages[z.arg].code;
            cfg.fontPicked = false;   // dilin kendi fontu varsa o kullanılır
            loadLanguage(cfg.language);
            applyFont();
            saveConfig();
            SetWindowTextW(w, T(S_app_title).c_str());
            trayIcon(NIM_MODIFY);
            closeDrawer();
        }
        break;
    case Z_FONT:
        cfg.font = z.arg < 0 || z.arg >= (int)g_fonts.size() ? L"default" : g_fonts[z.arg].file;
        cfg.fontPicked = true;
        applyFont();
        saveConfig();
        closeDrawer();
        break;
    case Z_FOLDER: openFolder(w, g_drawer == D_LANG ? transDir().substr(0, transDir().size() - 1) : fontDir().substr(0, fontDir().size() - 1)); break;
    }
    redraw();
    // görünüm değiştiyse göstergeyi bir kez göster
    if (cfg.light != before.light || cfg.round != before.round || cfg.language != before.language || cfg.font != before.font)
        preview();
    else
        setLevel(apply(0));
}
static int zoneAt(LPARAM lp) {
    POINT p{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
    for (int i = (int)g_zones.size() - 1; i >= 0; i--)
        if (PtInRect(&g_zones[i].r, p)) return i;
    return -1;
}
// ekranın tam ortası; görev çubuğunun altında kalmaz
static void centerSettings() {
    RECT work{0, 0, 1024, 768};
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
    int w = px(WIN_W), h = px(WIN_H);
    int x = (GetSystemMetrics(SM_CXSCREEN) - w) / 2, y = (GetSystemMetrics(SM_CYSCREEN) - h) / 2;
    x = std::max((int)work.left, std::min(x, (int)work.right - w));
    y = std::max((int)work.top, std::min(y, (int)work.bottom - h));
    SetWindowPos(g_settings, HWND_TOPMOST, x, y, w, h, SWP_NOACTIVATE);
}
static void openSettings(int page) {
    if (g_settings) {
        ShowWindow(g_settings, SW_RESTORE);
        SetForegroundWindow(g_settings);
        goPage(page);
        return;
    }
    g_anim = startupEnabled();
    g_settings = CreateWindowExW(WS_EX_APPWINDOW | WS_EX_LAYERED | WS_EX_TOPMOST, SET_CLASS, T(S_app_title).c_str(),
                                 WS_POPUP | WS_SYSMENU, 0, 0, px(WIN_W), px(WIN_H), nullptr, nullptr, g_inst, nullptr);
    centerSettings();
    goPage(page);
    SetTimer(g_settings, TIMER_FILES, 700, nullptr);   // çeviri dosyası kaydedilince anında uygula
    ShowWindow(g_settings, SW_SHOW);
    SetForegroundWindow(g_settings);
}
static LRESULT CALLBACK settingsProc(HWND w, UINT m, WPARAM wp, LPARAM lp) {
    switch (m) {
    case WM_PAINT: ValidateRect(w, nullptr); return 0;
    case WM_TIMER:
        if (wp == TIMER_BLINK) {
            KillTimer(w, TIMER_BLINK);
            g_blink = false;
            redraw();
        } else if (wp == TIMER_ANIM) {
            double target = startupEnabled() ? 1.0 : 0.0, d = target - g_anim;
            g_anim = fabs(d) <= 0.085 ? target : g_anim + (d > 0 ? 0.085 : -0.085);
            bool moving = g_anim != target;
            if (g_drawer != D_NONE) {
                g_open = std::max(0.0, std::min(1.0, g_open + (g_closing ? -0.09 : 0.09)));
                if (g_closing && g_open <= 0) { g_drawer = D_NONE; g_closing = false; }
                else moving = moving || g_closing || g_open < 1;
            }
            if (!moving) KillTimer(w, TIMER_ANIM);
            redraw();
        } else {
            static ULONGLONG seen = stamp();
            ULONGLONG now = stamp();
            if (now != seen) {
                seen = now;
                clearFlags();
                loadLanguage(cfg.language);
                applyFont();
                redraw();
                setLevel(apply(0));
            }
        }
        return 0;
    case WM_ERASEBKGND: return 1;
    case WM_DISPLAYCHANGE: centerSettings(); return 0;
    case WM_MOUSEMOVE: {
        int i = zoneAt(lp);
        if (i != g_hover) { g_hover = i; redraw(); }
        TRACKMOUSEEVENT t{sizeof(t), TME_LEAVE, w, 0};
        TrackMouseEvent(&t);
        return 0;
    }
    case WM_MOUSELEAVE: g_hover = -1; redraw(); return 0;
    case WM_MOUSEWHEEL:
        if (g_drawer != D_NONE) {
            g_scroll -= GET_WHEEL_DELTA_WPARAM(wp) * ROW / WHEEL_DELTA;
            clampScroll();
            g_hover = -1;
            redraw();
        }
        return 0;
    case WM_LBUTTONUP: {
        int i = zoneAt(lp);
        g_focus = -1;
        if (i >= 0 && !g_closing) activate(w, g_zones[i]);
        return 0;
    }
    case WM_KEYDOWN: {
        int n = (int)g_zones.size();
        if (wp == VK_ESCAPE) {
            if (g_drawer != D_NONE) closeDrawer();
            else DestroyWindow(w);
        } else if (wp == VK_TAB && n) {
            g_focus = (g_focus + (GetKeyState(VK_SHIFT) < 0 ? n - 1 : 1)) % n;
            redraw();
        } else if ((wp == VK_RETURN || wp == VK_SPACE) && g_focus >= 0 && g_focus < n) {
            activate(w, g_zones[g_focus]);
        } else if (g_drawer != D_NONE && (wp == VK_UP || wp == VK_DOWN)) {
            g_scroll += wp == VK_UP ? -ROW : ROW;
            clampScroll();
            redraw();
        }
        return 0;
    }
    case WM_ACTIVATE:
        // bağlantı ya da klasör açtıktan sonra geri dönülünce yine en üste
        if (LOWORD(wp) != WA_INACTIVE) SetWindowPos(w, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
        if (LOWORD(wp) == WA_INACTIVE && g_capture >= 0) {
            g_capture = -1;
            redraw();
        }
        break;
    case WM_DESTROY:
        g_blink = false;
        g_settings = nullptr;
        g_capture = -1;
        g_drawer = D_NONE;
        g_closing = false;
        return 0;
    }
    return DefWindowProcW(w, m, wp, lp);
}

// --------------------------------------------------------------------------- tepsi ve menü
enum { ID_HOME = 1, ID_EXIT };
static HWND g_menu;
static int g_row = -1;                       // fare ya da ok tuşuyla seçili satır
static const int MENU_W = 170, ROW_H = 34;

static void trayIcon(DWORD op) {
    NOTIFYICONDATAW n{};
    n.cbSize = sizeof(n);
    n.hWnd = g_main;
    n.uID = 1;
    n.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
    n.uCallbackMessage = WM_TRAY;
    n.hIcon = g_icon;
    wcsncpy(n.szTip, trayTip().c_str(), 127);
    Shell_NotifyIconW(op, &n);
}
static void menuChoose(HWND w, int row) {
    if (row < 0 || row > 1) return;
    PostMessageW(g_main, WM_COMMAND, row == 0 ? ID_HOME : ID_EXIT, 0);
    DestroyWindow(w);
}
static void paintMenu(HWND w) {
    present(w, px(MENU_W), 2 * px(ROW_H) + 2 * px(1), corner(12), C(C_background), [](HDC dc, RECT rc) {
        panel(dc, rc, C(C_background), C(C_border), std::max(1, px(1)), corner(12));
        const Str rows[] = {S_tab_home, S_menu_exit};
        for (int i = 0; i < 2; i++) {
            RECT r{px(1), px(1) + i * px(ROW_H), rc.right - px(1), px(1) + (i + 1) * px(ROW_H)};
            if (i == g_row) {
                RECT in{r.left + px(3), r.top + px(3), r.right - px(3), r.bottom - px(3)};
                roundFill(dc, in, C(C_selected), corner(8));
            }
            RECT t{r.left + px(16), r.top, r.right - px(10), r.bottom};
            text(dc, T(rows[i]), t, 16, C(i == g_row ? C_selected_text : C_text));
        }
    });
}
static LRESULT CALLBACK menuProc(HWND w, UINT m, WPARAM wp, LPARAM lp) {
    switch (m) {
    case WM_PAINT: ValidateRect(w, nullptr); return 0;
    case WM_ERASEBKGND: return 1;
    case WM_MOUSEMOVE: {
        int y = GET_Y_LPARAM(lp) - px(1), row = y >= 0 ? y / px(ROW_H) : -1;
        if (row != g_row) { g_row = row; paintMenu(w); }
        return 0;
    }
    case WM_LBUTTONUP:
    case WM_RBUTTONUP: {
        int y = GET_Y_LPARAM(lp) - px(1);
        menuChoose(w, y >= 0 ? y / px(ROW_H) : -1);
        return 0;
    }
    case WM_KEYDOWN:
        if (wp == VK_ESCAPE) DestroyWindow(w);
        else if (wp == VK_UP || wp == VK_DOWN) { g_row = g_row == 0 ? 1 : 0; paintMenu(w); }
        else if (wp == VK_RETURN) menuChoose(w, g_row);
        return 0;
    case WM_ACTIVATE:
        if (LOWORD(wp) == WA_INACTIVE) PostMessageW(w, WM_CLOSE, 0, 0);   // dışarı tıklanınca kapan
        return 0;
    case WM_DESTROY:
        g_menu = nullptr;
        return 0;
    }
    return DefWindowProcW(w, m, wp, lp);
}
static void trayMenu() {
    if (g_menu) DestroyWindow(g_menu);
    g_row = -1;
    POINT p;
    GetCursorPos(&p);
    MONITORINFO mi{sizeof(mi)};
    GetMonitorInfoW(MonitorFromPoint(p, MONITOR_DEFAULTTONEAREST), &mi);
    int w = px(MENU_W), h = 2 * px(ROW_H) + 2 * px(1);
    int x = p.x + w > mi.rcWork.right ? p.x - w : p.x;
    int y = p.y + h > mi.rcWork.bottom ? p.y - h : p.y;
    g_menu = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_LAYERED, MENU_CLASS, L"", WS_POPUP, x, y, w, h,
                             g_main, nullptr, g_inst, nullptr);
    paintMenu(g_menu);
    ShowWindow(g_menu, SW_SHOW);
    SetForegroundWindow(g_menu);
}

// --------------------------------------------------------------------------- ana pencere
// Yalnızca bir kez: evet denirse Windows bir kez yönetici onayı ister, sonraki açılışlarda sormaz.
static void askStartupOnce() {
    if (cfg.startupAsked || g_saveFailed) return;
    wchar_t full[MAX_PATH] = L"";
    DWORD n = GetLongPathNameW(env(L"TEMP").c_str(), full, MAX_PATH);   // kısa (8.3) yazılmış olabilir
    wstring temp = lower(n && n < MAX_PATH ? wstring(full) : env(L"TEMP"));
    if (!temp.empty() && lower(exeDir()).compare(0, temp.size(), temp) == 0) return;   // zip içinden çalıştırılmış
    cfg.startupAsked = true;
    saveConfig();
    if (startupEnabled()) return;
    wstring question = T(S_startup) + L"?";
    if (MessageBoxW(g_settings, question.c_str(), T(S_app_title).c_str(), MB_YESNO | MB_ICONQUESTION) != IDYES) return;
    setStartup(g_settings, true);
    g_anim = startupEnabled() ? 1.0 : 0.0;
    redraw();
}
static void playPause() {   // etkin oynatıcıya medya tuşu gönderir
    INPUT in[2]{};
    for (int i = 0; i < 2; i++) {
        in[i].type = INPUT_KEYBOARD;
        in[i].ki.wVk = VK_MEDIA_PLAY_PAUSE;
        in[i].ki.dwFlags = KEYEVENTF_EXTENDEDKEY | (i ? KEYEVENTF_KEYUP : 0);
        in[i].ki.dwExtraInfo = OWN_INPUT;
    }
    SendInput(2, in, sizeof(INPUT));
}
static LRESULT CALLBACK mainProc(HWND w, UINT m, WPARAM wp, LPARAM lp) {
    if (m == g_taskbarMsg && g_taskbarMsg) { trayIcon(NIM_ADD); return 0; }   // Explorer yeniden başladı
    switch (m) {
    case WM_ACTION:
        if (wp == ACT_CLICK && cfg.playPause) {
            int before = mediaState();
            playPause();
            watchMedia(before);   // yeni durum gelince kare göstergede göster
        } else showOsd(wp == ACT_CLICK || wp == ACT_MUTE ? apply(0, true) : apply(wp == ACT_UP ? cfg.step : -cfg.step));
        return 0;
    case WM_TIMER:
        if (wp == TIMER_POLL) pollVolume();
        else if (wp == TIMER_MEDIA) mediaTick();
        return 0;
    case WM_CAPTURED:
        if (g_capture >= 0) {
            Key k{(UINT)wp, (UINT)lp};
            if (k.vk != VK_ESCAPE) {
                for (int other = 0; other < ACT_COUNT; other++)   // aynı tuş iki işe atanamaz: eskisiyle yer değiştir
                    if (other != g_capture && cfg.keys[other].vk == k.vk && cfg.keys[other].mods == k.mods)
                        cfg.keys[other] = cfg.keys[g_capture];
                cfg.keys[g_capture] = k;
                saveConfig();
            }
            g_capture = -1;
            redraw();
        }
        return 0;
    case WM_TRAY:
        if (lp == WM_RBUTTONUP) trayMenu();
        else if (lp == WM_LBUTTONUP) openSettings(P_HOME);
        return 0;
    case WM_SHOWSETTINGS: openSettings(P_HOME); return 0;
    case WM_COMMAND: {
        int id = LOWORD(wp);
        if (id == ID_HOME) openSettings(P_HOME);
        else if (id == ID_EXIT) DestroyWindow(w);
        return 0;
    }
    case WM_DESTROY:
        trayIcon(NIM_DELETE);
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(w, m, wp, lp);
}

static void registerClass(const wchar_t *name, WNDPROC proc) {
    WNDCLASSEXW c{};
    c.cbSize = sizeof(c);
    c.lpfnWndProc = proc;
    c.hInstance = g_inst;
    c.lpszClassName = name;
    c.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    c.hIcon = g_icon;
    RegisterClassExW(&c);
}

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, PWSTR cmd, int) {
    g_inst = inst;
    // yönetici kopya: yalnızca görevi kurar ya da kaldırır, sonra kapanır
    int argc = 0;
    if (wchar_t **argv = CommandLineToArgvW(GetCommandLineW(), &argc)) {
        if (argc == 3 && !wcscmp(argv[1], L"--gorev-kur")) return createTask(argv[2]) ? 0 : 1;
        if (argc == 2 && !wcscmp(argv[1], L"--build")) { writeFiles(); return 0; }   // kurulum Build klasörünü hazırlatır
        if (argc == 2 && !wcscmp(argv[1], L"--gorev-sil")) return schtasks(L"/delete /tn \"SES+\" /f") ? 0 : 1;
        LocalFree(argv);
    }
    bool tray = cmd && wcsstr(cmd, L"--tray");
    CreateMutexW(nullptr, TRUE, L"Local\\SesPlusTekKopya15");
    if (GetLastError() == ERROR_ALREADY_EXISTS || GetLastError() == ERROR_ACCESS_DENIED) {
        if (HWND other = FindWindowW(MAIN_CLASS, nullptr))
            if (!tray) PostMessageW(other, WM_SHOWSETTINGS, 0, 0);
        return 0;
    }
    for (const wchar_t *cls : {L"SesDugmesiAna", L"SesDugmesi2Ana", L"SesDugmesi3Ana", L"SesPlusAna", L"SesPlusAna5", L"SesPlusAna6", L"SesPlusAna7", L"SesPlusAna8", L"SesPlusAna9", L"SesPlusAna10", L"SesPlusAna11", L"SesPlusAna12", L"SesPlusAna13", L"SesPlusAna14"})
        if (HWND old = FindWindowW(cls, nullptr)) PostMessageW(old, WM_CLOSE, 0, 0);   // eski sürümleri kapat
    SetProcessDPIAware();
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    Gdiplus::GdiplusStartupInput gdiplus;
    ULONG_PTR token = 0;
    Gdiplus::GdiplusStartup(&token, &gdiplus, nullptr);

    // ölçek: ekran DPI'ı, ama pencere küçük ekrana sığsın
    HDC screen = GetDC(nullptr);
    g_scale = GetDeviceCaps(screen, LOGPIXELSX) / 96.0;
    ReleaseDC(nullptr, screen);
    RECT work{0, 0, 1024, 768};
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
    g_scale = std::min(g_scale, (work.bottom - work.top) / (double)WIN_H);

    CreateDirectoryW(buildDir().c_str(), nullptr);
    loadConfig();
    applyInstall();
    writeFiles();
    loadLanguage(cfg.language);
    applyFont();
    saveConfig();
    repairStartup();
    g_icon = (HICON)LoadImageW(nullptr, (buildDir() + L"exe.ico").c_str(), IMAGE_ICON, 0, 0, LR_LOADFROMFILE | LR_DEFAULTSIZE);
    if (!g_icon) g_icon = LoadIconW(inst, MAKEINTRESOURCEW(1));
    g_taskbarMsg = RegisterWindowMessageW(L"TaskbarCreated");

    registerClass(MAIN_CLASS, mainProc);
    registerClass(OSD_CLASS, osdProc);
    registerClass(SET_CLASS, settingsProc);
    registerClass(MENU_CLASS, menuProc);
    g_main = CreateWindowExW(0, MAIN_CLASS, L"SES+", WS_OVERLAPPED, 0, 0, 0, 0, nullptr, nullptr, inst, nullptr);
    ChangeWindowMessageFilterEx(g_main, WM_SHOWSETTINGS, MSGFLT_ALLOW, nullptr);
    g_osd = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_LAYERED | WS_EX_TRANSPARENT,
                            OSD_CLASS, L"", WS_POPUP, 0, 0, 10, 10, nullptr, nullptr, inst, nullptr);

    g_hook = SetWindowsHookExW(WH_KEYBOARD_LL, keyboardHook, inst, 0);
    if (!g_hook) {
        MessageBoxW(nullptr, T(S_err_hook).c_str(), T(S_app_title).c_str(), MB_ICONERROR);
        return 1;
    }
    g_level = apply(0);
    requestMedia();
    trayIcon(NIM_ADD);
    SetTimer(g_main, TIMER_POLL, 200, nullptr);
    if (!tray) {   // Windows ile açılışta yalnızca tepsiye
        openSettings(P_HOME);
        askStartupOnce();
    }

    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    UnhookWindowsHookEx(g_hook);
    CoUninitialize();
    return 0;
}
