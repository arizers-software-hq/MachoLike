// MachoLike: il logo. Quello dentro l'exe (risorsa 300) o uno scelto dall'utente (Impostazioni > Generale > Logo),
// copiato in %LOCALAPPDATA%\MachoLike\logo-personale.png. versione() cambia quando si sceglie o si toglie: barra e
// dock ricaricano il loro
#pragma once
#include <windows.h>
#include <string>

namespace logo {
inline std::wstring percorso() {
    wchar_t p[MAX_PATH];
    if (!GetEnvironmentVariableW(L"LOCALAPPDATA", p, MAX_PATH)) return L"";
    return std::wstring(p) + L"\\MachoLike\\logo-personale.png";
}
inline std::wstring personale() {
    const std::wstring f = percorso();
    return (!f.empty() && GetFileAttributesW(f.c_str()) != INVALID_FILE_ATTRIBUTES) ? f : L"";
}
inline unsigned& versione() { static unsigned v = 1; return v; }
}  // namespace logo
