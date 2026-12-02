// MachoLike: formato dell'ora (12 o 24 ore), uguale per notch, barra e dock. 0 = come Windows (Impostazioni > Ora e
// lingua), 1 = 12 ore (AM/PM), 2 = 24 ore. L'ora e' sempre quella dell'orologio di Windows (GetLocalTime)
#pragma once
#include <windows.h>
#include <string>
#include <cwchar>

namespace orario {
inline int& modo() { static int m = 0; return m; }
inline bool dodici() {
    if (modo() == 1) return true;
    if (modo() == 2) return false;
    wchar_t f[80] = L"";
    if (GetLocaleInfoEx(LOCALE_NAME_USER_DEFAULT, LOCALE_STIMEFORMAT, f, 80)) return !wcschr(f, L'H');
    return false;
}
inline std::wstring testo(const SYSTEMTIME& st, bool secondi = false) {
    wchar_t b[40];
    if (dodici()) {
        int h = st.wHour % 12; if (!h) h = 12;
        if (secondi) swprintf(b, 40, L"%d:%02d:%02d %ls", h, st.wMinute, st.wSecond, st.wHour < 12 ? L"AM" : L"PM");
        else swprintf(b, 40, L"%d:%02d %ls", h, st.wMinute, st.wHour < 12 ? L"AM" : L"PM");
    } else if (secondi) swprintf(b, 40, L"%02d:%02d:%02d", st.wHour, st.wMinute, st.wSecond);
    else swprintf(b, 40, L"%02d:%02d", st.wHour, st.wMinute);
    return b;
}
}  // namespace orario
