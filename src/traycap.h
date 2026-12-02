// MachoLike: il menu VERO delle app nell'area di notifica (tasto destro sull'icona nella barra dei menu).
//
// Windows non dice a nessuno quali icone ci sono e come parlare con loro (finestra, numero, messaggio): lo sa solo la
// barra di Explorer, perche' le app glielo mandano con Shell_NotifyIcon. Shell_NotifyIcon spedisce i dati (WM_COPYDATA)
// alla prima finestra di classe "Shell_TrayWnd" che trova. Come fanno le barre alternative (RetroBar/ManagedShell),
// per pochi secondi MachoLike mette una sua finestra "Shell_TrayWnd" invisibile davanti a quella di Explorer e manda
// "TaskbarCreated": le app rimandano le loro icone, MachoLike si segna finestra, numero e messaggio di ognuna e passa
// TUTTO subito a Explorer (che non perde niente). Poi la finestra sparisce e tutto torna come prima.
// Nessun codice dentro altri processi (niente iniezione: sicuro con gli anti-cheat come Vanguard).
// Col tasto destro sull'icona nella barra, all'app arrivano gli stessi messaggi che le manda Explorer: apre il suo
// menu dove sta il mouse.
#pragma once
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <shellapi.h>
#include <string>
#include <vector>
#include <functional>
#include <cwctype>
#include <cstddef>

namespace traycap {

// i dati che Shell_NotifyIcon manda alla barra (handle a 32 bit, uguali per app a 32 e 64 bit)
struct NID32 {
    DWORD cbSize, hWnd, uID, uFlags, uCallbackMessage, hIcon;
    WCHAR szTip[128];
    DWORD dwState, dwStateMask;
    WCHAR szInfo[256];
    DWORD uVersion;
    WCHAR szInfoTitle[64];
    DWORD dwInfoFlags;
    GUID guidItem;
    DWORD hBalloonIcon;
};
struct DatiTray { DWORD firma; DWORD messaggio; NID32 nid; };

struct Icona { HWND h = nullptr; UINT id = 0, cb = 0, ver = 0; DWORD pid = 0; std::wstring exe; };

inline std::vector<Icona>& icone() { static std::vector<Icona> v; return v; }
inline HWND& finta() { static HWND h = nullptr; return h; }
inline bool attiva() { return finta() != nullptr; }
inline std::function<void(const char*)>& registro() { static std::function<void(const char*)> f; return f; }
inline std::vector<std::function<void()>>& dopo() { static std::vector<std::function<void()>> v; return v; }
inline ULONGLONG& ultimaCattura() { static ULONGLONG t = 0; return t; }

inline std::wstring basso(std::wstring s) { for (auto& c : s) c = (wchar_t)towlower(c); return s; }

// la barra vera di Explorer (non la nostra)
inline HWND vera() {
    HWND t = nullptr;
    while ((t = FindWindowExW(nullptr, t, L"Shell_TrayWnd", nullptr)) != nullptr) if (t != finta()) return t;
    return nullptr;
}

inline std::wstring exeDi(DWORD pid) {
    std::wstring r;
    if (HANDLE p = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid)) {
        wchar_t b[MAX_PATH]; DWORD n = MAX_PATH;
        if (QueryFullProcessImageNameW(p, 0, b, &n)) r = basso(b);
        CloseHandle(p);
    }
    return r;
}

inline void segna(const DatiTray& d) {
    const NID32& n = d.nid;
    const HWND h = (HWND)(ULONG_PTR)n.hWnd;
    if (!h) return;
    auto& v = icone();
    Icona* q = nullptr;
    for (auto& i : v) if (i.h == h && i.id == n.uID) { q = &i; break; }
    if (d.messaggio == NIM_DELETE) {
        for (size_t i = 0; i < v.size(); i++) if (v[i].h == h && v[i].id == n.uID) { v.erase(v.begin() + (long)i); break; }
        return;
    }
    if (!q) {
        Icona nuova; nuova.h = h; nuova.id = n.uID;
        GetWindowThreadProcessId(h, &nuova.pid);
        nuova.exe = exeDi(nuova.pid);
        v.push_back(nuova); q = &v.back();
    }
    if ((d.messaggio == NIM_ADD || d.messaggio == NIM_MODIFY) && (n.uFlags & NIF_MESSAGE)) q->cb = n.uCallbackMessage;
    if (d.messaggio == NIM_SETVERSION) q->ver = n.uVersion;
}

inline LRESULT CALLBACK proc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == WM_COPYDATA) {
        const COPYDATASTRUCT* cds = (const COPYDATASTRUCT*)l;
        bool aggiungi = false;
        if (cds && cds->dwData == 1 && cds->cbData >= offsetof(DatiTray, nid) + offsetof(NID32, szTip) && cds->lpData) {
            DatiTray d{};
            memcpy(&d, cds->lpData, std::min<size_t>(cds->cbData, sizeof(d)));
            segna(d);
            aggiungi = d.messaggio == NIM_ADD;
        }
        // tutto passa subito alla barra vera: Explorer non deve perdere niente
        LRESULT r = 0; DWORD_PTR rr = 0;
        if (HWND t = vera()) { if (SendMessageTimeoutW(t, WM_COPYDATA, w, l, SMTO_ABORTIFHUNG, 3000, &rr)) r = (LRESULT)rr; }
        // (l'icona c'e' gia' in Explorer, che dice di no: all'app si dice di si', se no riproverebbe)
        if (aggiungi) r = TRUE;
        return r;
    }
    if (m == WM_TIMER) {
        if (w == 2) { SetWindowPos(h, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE); return 0; }   // (resta davanti)
        if (w == 1) {
            KillTimer(h, 1); KillTimer(h, 2);
            finta() = nullptr;
            DestroyWindow(h);
            if (registro()) { char t[120]; snprintf(t, sizeof t, "icone della barra: lette %zu icone di app", icone().size()); registro()(t); }
            auto f = std::move(dopo()); dopo().clear();
            for (auto& x : f) if (x) x();
            return 0;
        }
    }
    return DefWindowProcW(h, m, w, l);
}

// legge le icone (2,5 s, senza bloccare); 'poi' parte alla fine
inline void cattura(std::function<void()> poi = nullptr) {
    if (poi) dopo().push_back(std::move(poi));
    if (attiva()) return;
    if (!vera()) { if (registro()) registro()("icone della barra: barra di Explorer non trovata"); auto f = std::move(dopo()); dopo().clear(); for (auto& x : f) if (x) x(); return; }
    HINSTANCE inst = GetModuleHandleW(nullptr);
    WNDCLASSW wc{};
    if (!GetClassInfoW(inst, L"Shell_TrayWnd", &wc)) { wc = {}; wc.lpfnWndProc = proc; wc.hInstance = inst; wc.lpszClassName = L"Shell_TrayWnd"; RegisterClassW(&wc); }
    HWND h = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_NOACTIVATE, L"Shell_TrayWnd", L"", WS_POPUP, 0, 0, 0, 0, nullptr, nullptr, inst, nullptr);
    if (!h) { auto f = std::move(dopo()); dopo().clear(); for (auto& x : f) if (x) x(); return; }
    ChangeWindowMessageFilterEx(h, WM_COPYDATA, MSGFLT_ALLOW, nullptr);
    finta() = h;
    ultimaCattura() = GetTickCount64();
    SetWindowPos(h, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    SetTimer(h, 2, 100, nullptr);
    SetTimer(h, 1, 2500, nullptr);
    static const UINT creata = RegisterWindowMessageW(L"TaskbarCreated");
    SendNotifyMessageW(HWND_BROADCAST, creata, 0, 0);
}

inline const Icona* trova(const std::wstring& exe) {
    const std::wstring e = basso(exe);
    std::wstring nomeE = e; if (auto p = nomeE.find_last_of(L'\\'); p != std::wstring::npos) nomeE = nomeE.substr(p + 1);
    const Icona* migliore = nullptr;
    for (const auto& i : icone()) {
        if (!i.cb || !IsWindow(i.h)) continue;
        std::wstring n = i.exe; if (auto p = n.find_last_of(L'\\'); p != std::wstring::npos) n = n.substr(p + 1);
        if (i.exe == e) return &i;
        if (!migliore && !n.empty() && n == nomeE) migliore = &i;
    }
    return migliore;
}

// manda all'app i messaggi del clic (sinistro) o del tasto destro, come fa Explorer. false se l'icona non si conosce
inline bool azione(const std::wstring& exe, bool destro, POINT pt) {
    const Icona* i = trova(exe);
    if (!i) return false;
    AllowSetForegroundWindow(i->pid ? i->pid : ASFW_ANY);
    const HWND h = i->h; const UINT cb = i->cb, id = i->id;
    if (i->ver >= 4) {
        const WPARAM wp = MAKEWPARAM((WORD)(SHORT)pt.x, (WORD)(SHORT)pt.y);
        auto ev = [&](UINT e) { PostMessageW(h, cb, wp, MAKELPARAM(e, id)); };
        if (destro) { ev(WM_RBUTTONDOWN); ev(WM_RBUTTONUP); ev(WM_CONTEXTMENU); }
        else { ev(WM_LBUTTONDOWN); ev(WM_LBUTTONUP); ev(NIN_SELECT); }
    } else {
        if (destro) { PostMessageW(h, cb, id, WM_RBUTTONDOWN); PostMessageW(h, cb, id, WM_RBUTTONUP); if (i->ver == 3) PostMessageW(h, cb, id, WM_CONTEXTMENU); }
        else { PostMessageW(h, cb, id, WM_LBUTTONDOWN); PostMessageW(h, cb, id, WM_LBUTTONUP); if (i->ver == 3) PostMessageW(h, cb, id, NIN_SELECT); }
    }
    return true;
}

// subito se l'icona si conosce; se no prima la si legge (2,5 s) e poi si riprova; 'altrimenti' se non c'e' proprio
inline void azioneOLeggi(const std::wstring& exe, bool destro, POINT pt, std::function<void()> altrimenti) {
    if (azione(exe, destro, pt)) return;
    // (letta da poco e non c'e': l'app non ha un'icona di quelle che si possono aprire)
    if (!attiva() && GetTickCount64() - ultimaCattura() < 15000 && ultimaCattura()) { if (altrimenti) altrimenti(); return; }
    cattura([exe, destro, altrimenti] {
        POINT c; GetCursorPos(&c);
        if (!azione(exe, destro, c) && altrimenti) altrimenti();
    });
}

} // namespace traycap
