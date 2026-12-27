// ortak_uret.py ile SES+.cpp'den üretildi; elle değiştirmeyin.
static std::string resourceBytes(const wstring &name) {
    HRSRC r = FindResourceW(nullptr, name.c_str(), MAKEINTRESOURCEW(10));   // RT_RCDATA
    if (!r) return "";
    return std::string((const char *)LockResource(LoadResource(nullptr, r)), SizeofResource(nullptr, r));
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
static void panel(HDC dc, RECT r, COLORREF inside, COLORREF edge, int t, int rad) {
    if (t > 0) roundFill(dc, r, edge, rad);
    roundFill(dc, {r.left + t, r.top + t, r.right - t, r.bottom - t}, inside, std::max(0, rad - t));
}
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
static void paintKnob(HDC dc, int cx, int cy, int size, COLORREF color, double aim, bool full) {
    const double RAD = 3.14159265358979 / 180;
    double ux = cos(aim * RAD), uy = sin(aim * RAD), k = 512.0 / size;
    RECT r{cx - size / 2, cy - size / 2, cx - size / 2 + size, cy - size / 2 + size};
    shape(dc, r, color, [=](double px_, double py_) {
        double X = px_ * k - 256, Y = py_ * k - 256, d0 = sqrt(X * X + Y * Y);
        double edge = 110;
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
static void github(HDC dc, RECT r, COLORREF color) {
    static const std::string mask = resourceBytes(L"GITHUB");
    if (mask.size() != 128 * 128) return;
    double k = 128.0 / (r.right - r.left);
    shape(dc, r, color, [=](double x, double y) {
        int u = std::min(127, std::max(0, (int)(x * k))), v = std::min(127, std::max(0, (int)(y * k)));
        return (BYTE)mask[v * 128 + u] > 127;
    });
}
static wstring env(const wchar_t *name) {
    wchar_t v[512] = L"";
    GetEnvironmentVariableW(name, v, 512);
    return v;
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
           L"  <Actions Context=\"Author\"><Exec><Command>" + xml(g_target) + L"</Command><Arguments>--tray</Arguments></Exec></Actions>\r\n"
           L"</Task>\r\n";
}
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
