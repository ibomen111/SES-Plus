# Ortak çizim ve görev kodunu SES+.cpp'den ortak.h dosyasına alır: iki program aynı kodu kullanır.
import re
src = open('../SES+.cpp', encoding='utf-8').read().replace('\r\n', '\n')

def take(start):
    a = src.index('\n' + start) + 1
    b = src.index('\n}\n', a) + 3
    one = src.index('\n', a)
    if src[a:one].rstrip().endswith('}') and src[a:one].count('{') == src[a:one].count('}'):
        b = one + 1
    return src[a:b]

parts = []
for start in ['static void fill(HDC dc', 'static void frame(HDC dc', 'static void paintText(HDC dc',
              'template <class F> static void shape(HDC dc', 'static void roundFill(HDC dc', 'static void panel(HDC dc',
              'template <class F> static void present(HWND win', 'static void paintKnob(HDC dc',
              'static std::string resourceBytes(', 'static void github(HDC dc', 'static wstring env(const wchar_t *name)',
              'static wstring xml(const wstring &s)', 'static wstring taskXml(const wstring &account)',
              'static bool schtasks(const wstring &args)', 'static bool createTask(const wstring &account)']:
    parts.append(take(start))
code = ''.join(parts)
# resourceBytes github'dan önce gelsin
res = take('static std::string resourceBytes(')
code = res + code.replace(res, '')
code = code.replace('xml(exePath())', 'xml(g_target)').replace('cfg.round ? 110 : 0', '110')
open('ortak.h', 'w', encoding='utf-8').write('// ortak_uret.py ile SES+.cpp\'den üretildi; elle değiştirmeyin.\n' + code)
