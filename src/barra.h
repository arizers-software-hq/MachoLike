// MachoLike - barra dei menu in alto, come su macOS (alpha v1.0). Costruita sopra FluidWin di Clooudy (licenza MIT).
//
// Una barra per schermo (impostazione "Su tutti gli schermi"; spenta: solo sullo schermo del dock). Da sinistra:
//  - il simbolo di MachoLike: informazioni, impostazioni, Store, uscita forzata, sospendi/riavvia/spegni, blocca;
//  - il nome dell'app in primo piano in grassetto (nascondi, chiudi, chiusura forzata);
//  - i menu veri dell'app (File, Modifica...) quando l'app ha un HMENU classico (impostazione "Menu delle app");
//  - Vai (con Esplora file e il desktop) e Finestra (riduci, ingrandisci, le finestre dell'app).
// Al centro, sullo schermo del dock, resta libero il posto del notch di FluidWin. A destra: le app in background
// (icone dell'area di notifica: clic apre, tasto destro chiude), batteria, rete, volume, ricerca, centro di controllo,
// data e ora. I pannelli di FluidWin (centro di controllo, notifiche, Wi-Fi, volume) scendono sotto la voce cliccata.
//
// Leggerezza: la barra non disegna mai a ogni fotogramma. Ridisegna solo quando cambia qualcosa che mostra: l'app in
// primo piano (evento di Windows, non un controllo continuo), il volume (notifica dell'audio), la batteria (messaggio
// di alimentazione), l'ora (un timer che scatta al cambio del minuto). Le app in background e la rete si leggono in un
// thread a parte ogni pochi secondi. Sopra un'app a schermo intero (giochi, video) la barra di quello schermo sparisce.
#pragma once
#include "logo.h"
#include "traycap.h"
#include "vetro.h"
#include "menu.h"
#include "impostazioni.h"
#include "testi.h"
#include <mmdeviceapi.h>
#include <endpointvolume.h>
#include <iphlpapi.h>
#include <wincodec.h>
#include <powrprof.h>
#include <shlwapi.h>
#include <shlobj.h>
#include <functional>
#include <memory>
#include <string>
#include <vector>
#include <unordered_map>
#include <unordered_set>
#include <atomic>
#include <cmath>
#include <cwctype>

namespace barra {

using TrayApp = dock::Motore::TrayApp;

static const UINT WM_B_DATI = WM_APP + 70, WM_B_VOLUME = WM_APP + 71, WM_B_FG = WM_APP + 72, WM_B_APPBAR = WM_APP + 73,
                  WM_B_DISPOSITIVO = WM_APP + 74, WM_B_APPLICA = WM_APP + 75;

// ---------------------------------------------------------------------------------------------
// piccoli aiuti

inline std::wstring minuscola(std::wstring s) { for (auto& c : s) c = (wchar_t)towlower(c); return s; }

inline std::wstring exeDiPid(DWORD pid) {
    std::wstring r;
    if (HANDLE p = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid)) {
        wchar_t b[MAX_PATH * 2]; DWORD n = MAX_PATH * 2;
        if (QueryFullProcessImageNameW(p, 0, b, &n)) r.assign(b, n);
        CloseHandle(p);
    }
    return minuscola(r);
}

inline std::wstring nomeFileSenzaEstensione(const std::wstring& exe) {
    const size_t s = exe.find_last_of(L"\\/");
    std::wstring n = s == std::wstring::npos ? exe : exe.substr(s + 1);
    if (n.size() > 4 && !_wcsicmp(n.c_str() + n.size() - 4, L".exe")) n.resize(n.size() - 4);
    if (!n.empty()) n[0] = (wchar_t)towupper(n[0]);
    return n;
}

// "Descrizione file" dalle informazioni di versione dell'exe (Google Chrome, Discord, DaVinci Resolve...)
inline std::wstring descrizioneExe(const std::wstring& exe) {
    DWORD z = 0; const DWORD n = GetFileVersionInfoSizeW(exe.c_str(), &z);
    if (!n || n > 4 * 1024 * 1024) return L"";
    std::vector<BYTE> b(n);
    if (!GetFileVersionInfoW(exe.c_str(), 0, n, b.data())) return L"";
    struct LC { WORD l, c; };
    LC* tr = nullptr; UINT tl = 0;
    std::vector<LC> lingue;
    if (VerQueryValueW(b.data(), L"\\VarFileInfo\\Translation", (void**)&tr, &tl) && tr)
        for (UINT i = 0; i < tl / sizeof(LC); i++) lingue.push_back(tr[i]);
    lingue.push_back({0x0409, 0x04B0}); lingue.push_back({0x0409, 0x04E4});
    for (const wchar_t* campo : {L"FileDescription", L"ProductName"})
        for (const LC& x : lingue) {
            wchar_t q[96]; swprintf(q, 96, L"\\StringFileInfo\\%04x%04x\\%ls", x.l, x.c, campo);
            wchar_t* v = nullptr; UINT vl = 0;
            if (VerQueryValueW(b.data(), q, (void**)&v, &vl) && v && vl > 1 && *v) {
                std::wstring s(v);
                while (!s.empty() && iswspace(s.back())) s.pop_back();
                while (!s.empty() && iswspace(s.front())) s.erase(s.begin());
                if (!s.empty() && minuscola(s) != L"electron") return s;
            }
        }
    return L"";
}

// ---------------------------------------------------------------------------------------------
// volume: notifiche dell'audio (niente controlli continui)

class Audio : public IAudioEndpointVolumeCallback, public IMMNotificationClient {
public:
    IMMDeviceEnumerator* en = nullptr;
    IAudioEndpointVolume* vol = nullptr;
    HWND dest = nullptr;

    void avvia(HWND d) {
        dest = d;
        if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, __uuidof(IMMDeviceEnumerator), (void**)&en)) || !en) { en = nullptr; return; }
        en->RegisterEndpointNotificationCallback(this);
        collega();
    }
    void collega() {
        if (vol) { vol->UnregisterControlChangeNotify(this); vol->Release(); vol = nullptr; }
        IMMDevice* d = nullptr;
        if (en && SUCCEEDED(en->GetDefaultAudioEndpoint(eRender, eMultimedia, &d)) && d) {
            if (SUCCEEDED(d->Activate(__uuidof(IAudioEndpointVolume), CLSCTX_ALL, nullptr, (void**)&vol)) && vol) vol->RegisterControlChangeNotify(this);
            else vol = nullptr;
            d->Release();
        }
    }
    bool leggi(float& livello, bool& muto) {
        if (!vol) return false;
        BOOL m = FALSE;
        if (FAILED(vol->GetMasterVolumeLevelScalar(&livello)) || FAILED(vol->GetMute(&m))) return false;
        muto = m != FALSE;
        return true;
    }
    void ferma() {
        if (vol) { vol->UnregisterControlChangeNotify(this); vol->Release(); vol = nullptr; }
        if (en) { en->UnregisterEndpointNotificationCallback(this); en->Release(); en = nullptr; }
        dest = nullptr;
    }
    // (oggetto con vita fissa: il conteggio dei riferimenti non lo distrugge)
    ULONG STDMETHODCALLTYPE AddRef() override { return 2; }
    ULONG STDMETHODCALLTYPE Release() override { return 1; }
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID i, void** p) override {
        if (i == IID_IUnknown || i == __uuidof(IAudioEndpointVolumeCallback)) *p = static_cast<IAudioEndpointVolumeCallback*>(this);
        else if (i == __uuidof(IMMNotificationClient)) *p = static_cast<IMMNotificationClient*>(this);
        else { *p = nullptr; return E_NOINTERFACE; }
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE OnNotify(PAUDIO_VOLUME_NOTIFICATION_DATA d) override {
        if (d && dest) PostMessageW(dest, WM_B_VOLUME, (WPARAM)std::lround(d->fMasterVolume * 1000), d->bMuted ? 1 : 0);
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE OnDefaultDeviceChanged(EDataFlow f, ERole r, LPCWSTR) override {
        if (f == eRender && r == eMultimedia && dest) PostMessageW(dest, WM_B_DISPOSITIVO, 0, 0);
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE OnDeviceStateChanged(LPCWSTR, DWORD) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE OnDeviceAdded(LPCWSTR) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE OnDeviceRemoved(LPCWSTR) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE OnPropertyValueChanged(LPCWSTR, const PROPERTYKEY) override { return S_OK; }
};

// rete: 0 niente, 1 Wi-Fi, 2 cavo (dal thread di lavoro)
inline int statoRete() {
    ULONG n = 16 * 1024;
    std::vector<BYTE> buf(n);
    ULONG r = GetAdaptersAddresses(AF_UNSPEC, GAA_FLAG_INCLUDE_GATEWAYS | GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST | GAA_FLAG_SKIP_DNS_SERVER,
                                   nullptr, (PIP_ADAPTER_ADDRESSES)buf.data(), &n);
    if (r == ERROR_BUFFER_OVERFLOW) { buf.resize(n); r = GetAdaptersAddresses(AF_UNSPEC, GAA_FLAG_INCLUDE_GATEWAYS | GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST | GAA_FLAG_SKIP_DNS_SERVER, nullptr, (PIP_ADAPTER_ADDRESSES)buf.data(), &n); }
    if (r != NO_ERROR) return 0;
    int esito = 0;
    for (auto a = (PIP_ADAPTER_ADDRESSES)buf.data(); a; a = a->Next) {
        if (a->OperStatus != IfOperStatusUp || !a->FirstGatewayAddress) continue;
        if (a->IfType == IF_TYPE_IEEE80211) return 1;
        if (a->IfType == IF_TYPE_ETHERNET_CSMACD) esito = 2;
    }
    return esito;
}

struct Dati {
    std::vector<TrayApp> tray;
    int rete = 0;
    int batteria = -1;      // -1: niente batteria
    bool carica = false;
};

class Barre;

// ---------------------------------------------------------------------------------------------
// Strato: finestra a strati con trasparenza per pixel (Direct2D software in un DIB e UpdateLayeredWindow, come il
// notch). La barra ridisegna di rado (alta 28 px): costa poco e la trasparenza e' esatta sopra il vetro sfocato
class Strato {
public:
    HWND fin = nullptr;
    ID2D1Factory* f2d = nullptr;
    ID2D1RenderTarget* rt = nullptr;
    ID2D1SolidColorBrush* pen = nullptr;
    IDWriteFactory* fdw = nullptr;
    const wchar_t* fam = L"Segoe UI Variable Text";
    int W = 0, H = 0, X = 0, Y = 0;
    float dpi = 1;
    bool scuro = false;
    unsigned giroRt = 0;
    BYTE alfaByte = 255;

    bool crea(const wchar_t* classe, WNDPROC proc, void* io) {
        WNDCLASSW wc{};
        if (!GetClassInfoW(GetModuleHandleW(nullptr), classe, &wc)) {
            wc = {}; wc.lpfnWndProc = proc; wc.hInstance = GetModuleHandleW(nullptr); wc.lpszClassName = classe;
            wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
            RegisterClassW(&wc);
        }
        fin = CreateWindowExW(WS_EX_LAYERED | WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_NOACTIVATE, classe, L"MachoLike", WS_POPUP,
                              0, 0, 10, 10, nullptr, nullptr, GetModuleHandleW(nullptr), io);
        if (!fin) return false;
        BOOL niente = TRUE; DwmSetWindowAttribute(fin, DWMWA_TRANSITIONS_FORCEDISABLED, &niente, sizeof(niente));
        f2d = fabbriche::d2d(); fdw = fabbriche::testo();
        if (!f2d || !fdw) { DestroyWindow(fin); fin = nullptr; return false; }
        fam = vetro::famiglia(fdw);
        scuro = vetro::temaScuro();
        return true;
    }
    void aggiornaTema() { scuro = vetro::temaScuro(); }

    void posiziona(int x, int y, int w, int h, HWND dopo = HWND_TOPMOST, UINT extra = 0) {
        X = x; Y = y;
        SetWindowPos(fin, dopo, x, y, w, h, SWP_NOACTIVATE | extra);
        dpi = vetro::dpiMonitor(MonitorFromWindow(fin, MONITOR_DEFAULTTONEAREST));
        if (w != W || h != H || !rt) superficie(w, h);
    }
    void sposta(int x, int y) {   // solo la posizione (a scomparsa): la stessa immagine, senza ridisegnare
        X = x; Y = y;
        mostra();
    }
    void alfa(double k) { alfaByte = (BYTE)std::lround(std::clamp(k, 0.0, 1.0) * 255); mostra(); }

    IDWriteTextFormat* formato(float pt, DWRITE_FONT_WEIGHT peso = DWRITE_FONT_WEIGHT_NORMAL, DWRITE_TEXT_ALIGNMENT al = DWRITE_TEXT_ALIGNMENT_LEADING) {
        IDWriteTextFormat* f = nullptr;
        fdw->CreateTextFormat(fam, nullptr, peso, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, pt, L"it-it", &f);
        if (!f) return nullptr;
        testi::allinea(f, al);
        f->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        f->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
        IDWriteInlineObject* puntini = nullptr; fdw->CreateEllipsisTrimmingSign(f, &puntini);
        DWRITE_TRIMMING tr{DWRITE_TRIMMING_GRANULARITY_CHARACTER, 0, 0};
        f->SetTrimming(&tr, puntini);
        if (puntini) puntini->Release();
        return f;
    }
    float larghezza(const std::wstring& s, IDWriteTextFormat* f) {
        IDWriteTextLayout* l = nullptr; float w = 0;
        if (f && SUCCEEDED(fdw->CreateTextLayout(s.c_str(), (UINT32)s.size(), f, 4000, 200, &l))) {
            DWRITE_TEXT_METRICS tm{}; l->GetMetrics(&tm); w = tm.widthIncludingTrailingWhitespace; l->Release();
        }
        return w;
    }
    void testo(const std::wstring& s, IDWriteTextFormat* f, const D2D1_RECT_F& r, D2D1_COLOR_F c) {
        if (!f || s.empty() || !rt) return;
        pen->SetColor(c);
        rt->DrawText(s.c_str(), (UINT32)s.size(), f, r, pen, D2D1_DRAW_TEXT_OPTIONS_CLIP);
    }
    D2D1_COLOR_F inchiostro(float a = 1) const {
        return scuro ? D2D1::ColorF(1, 1, 1, 0.94f * a) : D2D1::ColorF(0.06f, 0.06f, 0.08f, 0.9f * a);
    }
    void finisci() {
        if (!rt) return;
        if (rt->EndDraw() == (HRESULT)D2DERR_RECREATE_TARGET) { superficie(W, H); return; }
        mostra();
    }
    void mostra() {
        if (!mem || !fin) return;
        GdiFlush();
        POINT pos{X, Y}, zero{0, 0}; SIZE sz{W, H};
        BLENDFUNCTION bl{AC_SRC_OVER, 0, alfaByte, AC_SRC_ALPHA};
        UpdateLayeredWindow(fin, nullptr, &pos, &sz, mem, &zero, 0, &bl, ULW_ALPHA);
    }
    void chiudi() {
        libera();
        if (fin) DestroyWindow(fin);
        fin = nullptr;
    }

private:
    HDC mem = nullptr; HBITMAP dib = nullptr; HGDIOBJ vecchio = nullptr;
    ID2D1DCRenderTarget* dcrt = nullptr;
    void libera() {
        if (pen) pen->Release();
        if (dcrt) dcrt->Release();
        pen = nullptr; dcrt = nullptr; rt = nullptr;
        if (mem && vecchio) SelectObject(mem, vecchio);
        if (dib) DeleteObject(dib);
        if (mem) DeleteDC(mem);
        mem = nullptr; dib = nullptr; vecchio = nullptr;
    }
    void superficie(int w, int h) {
        libera();
        W = std::max(1, w); H = std::max(1, h);
        BITMAPINFO bi{}; bi.bmiHeader = {sizeof(BITMAPINFOHEADER), W, -H, 1, 32, BI_RGB, 0, 0, 0, 0, 0};
        void* bits = nullptr;
        HDC scr = GetDC(nullptr);
        mem = CreateCompatibleDC(scr);
        dib = CreateDIBSection(scr, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
        ReleaseDC(nullptr, scr);
        if (!mem || !dib) { libera(); return; }
        vecchio = SelectObject(mem, dib);
        const D2D1_RENDER_TARGET_PROPERTIES p = D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_SOFTWARE,
            D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED), 96, 96);
        if (FAILED(f2d->CreateDCRenderTarget(&p, &dcrt)) || !dcrt) { dcrt = nullptr; libera(); return; }
        RECT rr{0, 0, W, H};
        dcrt->BindDC(mem, &rr);
        dcrt->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
        rt = dcrt;
        if (FAILED(rt->CreateSolidColorBrush(D2D1::ColorF(0, 0, 0, 1), &pen))) pen = nullptr;
        giroRt++;
    }
};

// colori della barra (impostazioni): 0 = automatico, dal tema
inline D2D1_COLOR_F coloreDa(DWORD c, bool scuro, int quale) {
    if (c & impostazioni::COLORE_SCELTO) { const DWORD x = c & 0xFFFFFF; return D2D1::ColorF(((x >> 16) & 255) / 255.0f, ((x >> 8) & 255) / 255.0f, (x & 255) / 255.0f, 1); }
    if (quale == 2) return scuro ? D2D1::ColorF(0.24f, 0.13f, 0.38f, 1) : D2D1::ColorF(0.86f, 0.80f, 0.98f, 1);   // (fine del gradiente: viola)
    return scuro ? D2D1::ColorF(0.11f, 0.11f, 0.13f, 1) : D2D1::ColorF(0.96f, 0.96f, 0.98f, 1);
}

// ---------------------------------------------------------------------------------------------
// una barra (uno schermo)

class Barra {
public:
    Barre* g = nullptr;
    HMONITOR mon = nullptr;
    RECT schermo{};
    bool principale = false;   // lo schermo del dock (e del notch)
    Strato v;                  // i contenuti (testo, simboli, icone)
    std::unique_ptr<notch::Notch> notchAltro;   // il notch di questo schermo (gli schermi senza il dock)
    void togliNotch();
    HWND vetroH = nullptr;     // sotto: il vetro sfocato (lo stesso del dock, nel compositor di Windows)
    vetrodock::Sfondo sf;
    bool vetroOk = false;
    void aggiornaVetro();

    bool crea(Barre* gestore, bool acrilico);
    void posiziona();
    void disponi();
    void disegna();
    void chiudi();
    void aggiornaAppbar();
    void togliAppbar();
    void correggiArea();
    ULONGLONG ultimaArea = 0, primaArea = 0; int correzioniArea = 0;
    void mostra(bool si);
    void animaAuto(bool fuori);
    bool messaggio(HWND h, UINT m, WPARAM w, LPARAM l, LRESULT& r);

    struct Zona { D2D1_RECT_F r; int azione; int indice; std::wstring testo; };
    std::vector<Zona> zone;
    int sopra = -1, aperta = -1;
    bool tracciato = false;
    bool appbarOk = false, nascostaPieno = false, visibile = false;
    // a scomparsa: y della barra rispetto al bordo (0 giu', -H su), verso cui va
    double yAuto = 0, yAutoVel = 0; bool fuoriAuto = false; ULONGLONG lontanaDa = 0;
    int H = 0;
    // H: altezza disegnata. Hbase: quella delle impostazioni (la sola prenotata). Hextra: i pixel che restano tra la
    // barra e l'area di lavoro (prenotati da qualcun altro o arrotondati da Windows): la barra li copre, niente fessura
    int Hbase = 0, Hextra = 0;
    RECT fasciaPrima{};   // l'ultima fascia passata a ABM_SETPOS
    void adattaAlLavoro();
    float fDpi = 0, notchPrima = 0;
    RECT voluto{};   // dove deve stare la barra: nessuno la sposta, la ridimensiona o la riduce a icona
    IDWriteTextFormat *fGrassetto = nullptr, *fVoce = nullptr, *fLogo = nullptr, *fPiccolo = nullptr;
    std::unordered_map<std::wstring, ID2D1Bitmap*> icone;   // exe -> icona (di questo render target)
    ID2D1Bitmap* logo = nullptr;
    unsigned giroIcone = 0;

private:
    void formati();
    void liberaIcone();
    ID2D1Bitmap* icona(const std::wstring& exe);
    int zonaIn(float x, float y) const;
    void azione(int i);
    void tastoDestro(int i, POINT pt);
    D2D1_COLOR_F ink(float a = 1) const;
    // simboli disegnati (niente font di icone: uguali su Windows 10 e 11, nitidi a ogni scala)
    void linea(float x1, float y1, float x2, float y2, float sp);
    void arco(float cx, float cy, float r, float a0, float a1, float sp);
    void simboloLogo(float cx, float cy);
    void simboloWifi(float cx, float cy, bool acceso);
    void simboloCavo(float cx, float cy);
    void simboloVolume(float cx, float cy, float livello, bool muto);
    void simboloBatteria(float cx, float cy, int pct, bool carica);
    void simboloRicerca(float cx, float cy);
    void simboloCentro(float cx, float cy);
    void simboloAltre(float cx, float cy);
    // bitmap rimpicciolita bene (cubica ad alta qualita' se c'e' il device context di Direct2D 1.1)
    void bitmap(ID2D1Bitmap* b, D2D1_RECT_F r) {
        ID2D1DeviceContext* dc = nullptr;
        if (SUCCEEDED(v.rt->QueryInterface(__uuidof(ID2D1DeviceContext), (void**)&dc)) && dc) {
            dc->DrawBitmap(b, &r, 1.0f, D2D1_INTERPOLATION_MODE_HIGH_QUALITY_CUBIC, nullptr, nullptr);
            dc->Release();
        } else v.rt->DrawBitmap(b, r, 1.0f, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);
    }
};

// ---------------------------------------------------------------------------------------------
// il gestore: stato comune a tutte le barre (app in primo piano, volume, batteria, rete, app in background)

class Barre {
public:
    // ---- da FluidWin (fluidwin.cpp) ----
    std::function<RECT()> schermoDock;                       // schermo del dock (vuoto: il principale)
    std::function<float()> larghezzaNotch;                   // px, 0 = niente notch
    std::function<HWND()> finestraNotch;
    std::function<void()> chiudiPannelli;
    // notch sugli altri schermi: le notifiche e i font del dock
    std::function<std::vector<notch::Notch::NotaHub>()> noteNotch;
    std::function<const wchar_t*()> fontNotchTesto, fontNotchTitoli;
    std::function<void(UINT32, const std::wstring&)> apriNota;
    std::function<void(UINT32)> togliNota;          // (MachoLike) la X su una notifica di un notch di un altro schermo
    std::function<void()> notificaFinitaAltro;      // (MachoLike) quel notch ha preso la notifica: si passa alla prossima
    std::function<bool(HWND, int, std::vector<UINT>&, int&, int&)> fotoFinestra;                   // chiude i pannelli del centro (una voce che non e' un pannello)
    std::function<void(int, const RECT&)> apriPannello;      // 0 controllo, 1 notifiche, 2 background, 3 Wi-Fi, 4 volume
    std::function<void(const TrayApp&)> apriTray;
    std::function<void()> iconeWindows, apriRicerca, apriImpostazioni, esci, impostazioniCambiate;
    std::function<void(const char*)> registro;
    std::function<void(const char*)> diagnosi;   // registro sempre acceso, piccolo (%LOCALAPPDATA%\MachoLike\diagnostica.log)

    // ---- stato mostrato ----
    std::wstring appNome = L"MachoLike", appExe;
    HWND appFinestra = nullptr;     // finestra radice dell'app in primo piano (nullptr: desktop)
    DWORD appPid = 0;
    bool appDesktop = true, appEsplora = false;
    HMENU appMenu = nullptr;
    struct TitoloMenu { std::wstring testo; int pos; };
    std::vector<TitoloMenu> titoli;
    Dati dati;
    float volume = -1; bool muto = false;
    std::wstring testoOra;
    std::unordered_set<std::wstring> nascoste;   // exe tolti dalla barra (tasto destro > Nascondi)
    std::unordered_map<std::wstring, IWICBitmapSource*> iconeWic;   // exe -> icona (indipendente dal render target)
    unsigned versioneTray = 0;
    RECT schermoDockPrima{};

    HWND msg = nullptr;
    std::vector<std::unique_ptr<Barra>> barre;
    bool attiva = false;

    bool avvia(HINSTANCE inst) {
        WNDCLASSW wc{}; wc.lpfnWndProc = procMsg; wc.hInstance = inst; wc.lpszClassName = L"MachoLike.BarreMessaggi";
        RegisterClassW(&wc);
        // (finestra normale mai mostrata, non "solo messaggi": riceve i messaggi a tutte le finestre, come
        // WM_POWERBROADCAST, WM_DISPLAYCHANGE e WM_SETTINGCHANGE)
        msg = CreateWindowExW(WS_EX_TOOLWINDOW, wc.lpszClassName, L"MachoLike", WS_POPUP, 0, 0, 0, 0, nullptr, nullptr, inst, this);
        if (!msg) return false;
        SetWindowLongPtrW(msg, GWLP_USERDATA, (LONG_PTR)this);
        CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic));
        leggiNascoste();
        caricaLogo(inst);
        return true;
    }

    void applicaVetro() { for (auto& b : barre) b->aggiornaVetro(); }
    void notchCambiati() { for (auto& b : barre) if (b->notchAltro) b->notchAltro->aggiornaStile(); }
    // Explorer riavviato: le prenotazioni dello spazio in alto non ci sono piu', si rifanno
    void explorerRiavviato() {
        // (MachoLike: anche le barre che non erano riuscite a prenotare lo spazio, per esempio partite all'accesso
        // prima di Explorer: prima si saltavano, e le finestre ingrandite finivano sotto la barra)
        for (auto& b : barre) {
            if (b->appbarOk) {
                APPBARDATA ab{}; ab.cbSize = sizeof(ab); ab.hWnd = b->v.fin;
                SHAppBarMessage(ABM_REMOVE, &ab);
            }
            b->appbarOk = false; b->fasciaPrima = {};
            b->posiziona();
        }
    }
    // spazio in alto riservato da altri oltre la barra (px, il piu' grande fra gli schermi): una prenotazione rimasta da
    // un MachoLike o FluidWin chiuso male lascia un vuoto fra la barra e le finestre ingrandite
    int spazioInPiu() const {
        int massimo = 0;
        if (impostazioni::valori().barraAuto) return 0;
        for (auto& b : barre) {
            if (!b->appbarOk) continue;
            MONITORINFO mi{}; mi.cbSize = sizeof(mi);
            if (!GetMonitorInfoW(b->mon, &mi)) continue;
            massimo = std::max(massimo, (int)(mi.rcWork.top - (b->schermo.top + b->H)));
        }
        return massimo;
    }
    // impostazioni lette (o cambiate): accende, spegne, rifa' le barre
    void applica() {
        const auto& s = impostazioni::valori();
        if (!s.barra) { spegni(); return; }
        if (!attiva) accendi();
        ricreaBarre();
        if (registro) { char b[120]; snprintf(b, sizeof(b), "barre: %d (tutti gli schermi %d)", (int)barre.size(), (int)s.barraTutti); registro(b); }
        for (auto& b : barre) {
            b->v.aggiornaTema();
            b->posiziona(); b->disponi(); b->disegna();
        }
        orologio();
        SetEvent(sveglia);
        if (s.barraAuto) SetTimer(msg, T_AUTO, 90, nullptr); else KillTimer(msg, T_AUTO);
    }

    void chiudi() {
        spegni();
        for (auto& [k, b] : iconeWic) if (b) b->Release();
        iconeWic.clear();
        if (logoWic) { logoWic->Release(); logoWic = nullptr; }
        if (wic) { wic->Release(); wic = nullptr; }
        if (msg) { DestroyWindow(msg); msg = nullptr; }
    }

    // ---- usate dalle barre ----
    void ridisegnaTutte(bool disponi = true) { for (auto& b : barre) { if (disponi) b->disponi(); b->disegna(); } }
    void rileggiApp(bool forza = false);
    void menuLogo(Barra& b, POINT pt);
    void menuApp(Barra& b, POINT pt);
    void menuDellApp(Barra& b, int pos, POINT pt);
    void menuVai(Barra& b, POINT pt);
    void menuFinestra(Barra& b, POINT pt);
    void menuBatteria(Barra& b, POINT pt);
    void menuTray(Barra& b, int i, POINT pt);
    void menuTrayMio(Barra& b, const TrayApp& a, POINT pt);
    void menuBarra(Barra& b, POINT pt);
    IWICBitmapSource* iconaWic(const TrayApp& a);
    IWICBitmapSource* logoWic = nullptr;   // il logo di MachoLike (risorsa 300), per il menu in alto a sinistra
    unsigned versioneLogo = 0;
    void caricaLogo(HINSTANCE inst) {
        if (!wic) return;
        versioneLogo = logo::versione();
        if (logoWic) { logoWic->Release(); logoWic = nullptr; }
        {   // il logo scelto dall'utente, se c'e'
            const std::wstring f = logo::personale();
            IWICBitmapDecoder* dec = nullptr; IWICBitmapFrameDecode* fr = nullptr; IWICFormatConverter* cv = nullptr;
            bool ok = false;
            if (!f.empty() && SUCCEEDED(wic->CreateDecoderFromFilename(f.c_str(), nullptr, GENERIC_READ, WICDecodeMetadataCacheOnLoad, &dec)) && dec &&
                SUCCEEDED(dec->GetFrame(0, &fr)) && fr && SUCCEEDED(wic->CreateFormatConverter(&cv)) && cv &&
                SUCCEEDED(cv->Initialize(fr, GUID_WICPixelFormat32bppPBGRA, WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeMedianCut))) {
                IWICBitmap* b = nullptr;
                if (SUCCEEDED(wic->CreateBitmapFromSource(cv, WICBitmapCacheOnLoad, &b))) { logoWic = b; ok = true; }
            }
            if (cv) cv->Release(); if (fr) fr->Release(); if (dec) dec->Release();
            if (ok) return;
        }
        HRSRC r = FindResourceW(inst, MAKEINTRESOURCEW(300), MAKEINTRESOURCEW(10) /* RT_RCDATA */);
        HGLOBAL g = r ? LoadResource(inst, r) : nullptr;
        const BYTE* dati = g ? (const BYTE*)LockResource(g) : nullptr;
        const DWORD n = r ? SizeofResource(inst, r) : 0;
        if (!dati || !n) return;
        IStream* st = SHCreateMemStream(dati, n);
        if (!st) return;
        IWICBitmapDecoder* dec = nullptr; IWICBitmapFrameDecode* fr = nullptr; IWICFormatConverter* cv = nullptr;
        if (SUCCEEDED(wic->CreateDecoderFromStream(st, nullptr, WICDecodeMetadataCacheOnLoad, &dec)) && dec && SUCCEEDED(dec->GetFrame(0, &fr)) && fr &&
            SUCCEEDED(wic->CreateFormatConverter(&cv)) && cv &&
            SUCCEEDED(cv->Initialize(fr, GUID_WICPixelFormat32bppPBGRA, WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeMedianCut))) {
            IWICBitmap* b = nullptr;
            if (SUCCEEDED(wic->CreateBitmapFromSource(cv, WICBitmapCacheOnLoad, &b))) logoWic = b;
        }
        if (cv) cv->Release(); if (fr) fr->Release(); if (dec) dec->Release();
        st->Release();
    }
    bool menuAperto = false;
    bool qualcunoSopra() const { for (auto& b : barre) if (b->sopra >= 0 || b->aperta >= 0) return true; return false; }

private:
    IWICImagingFactory* wic = nullptr;
    Audio audio;
    HWINEVENTHOOK gancio = nullptr;
    HANDLE thread = nullptr, sveglia = nullptr;
    std::atomic<bool> fermo{false};
public:
    std::atomic<bool> rileggiTray{false};   // (chiusa un'app dalla barra: la lista si rilegge subito)
private:
    std::wstring uscitaInAttesa;   // exe di cui si e' chiesta la chiusura: dopo qualche secondo si controlla
    enum { T_ORA = 1, T_AUTO = 2, T_USCITA = 3, T_GUARDIA = 4 };

    void accendi() {
        attiva = true;
        audio.avvia(msg);
        leggiVolume();
        leggiBatteria();
        // app in primo piano: un evento di Windows (fuori dal processo delle app), non un controllo continuo
        gancio = SetWinEventHook(EVENT_SYSTEM_FOREGROUND, EVENT_SYSTEM_FOREGROUND, nullptr, suFg, 0, 0,
                                 WINEVENT_OUTOFCONTEXT | WINEVENT_SKIPOWNPROCESS);
        fermo = false;
        sveglia = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        thread = CreateThread(nullptr, 0, lavoro, this, 0, nullptr);
        SetTimer(msg, T_GUARDIA, 2000, nullptr);
        rileggiApp(true);
    }

    void spegni() {
        if (!attiva) return;
        attiva = false;
        KillTimer(msg, T_ORA); KillTimer(msg, T_AUTO); KillTimer(msg, T_GUARDIA); KillTimer(msg, T_USCITA);
        if (gancio) { UnhookWinEvent(gancio); gancio = nullptr; }
        fermo = true;
        if (sveglia) SetEvent(sveglia);
        if (thread) { WaitForSingleObject(thread, 3000); CloseHandle(thread); thread = nullptr; }
        if (sveglia) { CloseHandle(sveglia); sveglia = nullptr; }
        audio.ferma();
        for (auto& b : barre) b->chiudi();
        barre.clear();
    }

    void ricreaBarre() {
        const bool tutti = impostazioni::valori().barraTutti;
        RECT sd = schermoDock ? schermoDock() : RECT{};
        HMONITOR principale = IsRectEmpty(&sd) ? MonitorFromPoint({0, 0}, MONITOR_DEFAULTTOPRIMARY) : MonitorFromRect(&sd, MONITOR_DEFAULTTOPRIMARY);
        std::vector<HMONITOR> schermi;
        if (tutti) EnumDisplayMonitors(nullptr, nullptr, [](HMONITOR m, HDC, LPRECT, LPARAM p) -> BOOL { ((std::vector<HMONITOR>*)p)->push_back(m); return TRUE; }, (LPARAM)&schermi);
        if (std::find(schermi.begin(), schermi.end(), principale) == schermi.end()) schermi.push_back(principale);
        // via le barre di schermi che non ci sono piu' (o con l'opzione spenta)
        for (size_t i = 0; i < barre.size();) {
            if (std::find(schermi.begin(), schermi.end(), barre[i]->mon) == schermi.end()) { barre[i]->chiudi(); barre.erase(barre.begin() + i); }
            else i++;
        }
        for (HMONITOR m : schermi) {
            Barra* b = nullptr;
            for (auto& x : barre) if (x->mon == m) b = x.get();
            if (!b) {
                auto n = std::make_unique<Barra>();
                if (!n->crea(this, true)) continue;
                b = n.get(); barre.push_back(std::move(n));
            }
            b->mon = m;
            MONITORINFO mi{}; mi.cbSize = sizeof(mi); GetMonitorInfoW(m, &mi);
            b->schermo = mi.rcMonitor;
            b->principale = m == principale;
        }
        aggiornaNotchAltri();
    }

    // MachoLike: un notch su ogni schermo (quello del dock ha il suo); spento col notch spento nelle impostazioni
    void aggiornaNotchAltri() {
        const auto& s = impostazioni::valori();
        for (auto& b : barre) {
            const bool vuole = !b->principale && s.notch;
            if (!vuole) { b->togliNotch(); continue; }
            if (!b->notchAltro) {
                auto n = std::make_unique<notch::Notch>();
                if (!n->crea(GetModuleHandleW(nullptr))) continue;
                Barra* bb = b.get();
                n->clic = [this, bb] {   // un clic sull'ora: le notifiche, sotto il notch di questo schermo
                    const LONG cx = (bb->schermo.left + bb->schermo.right) / 2;
                    if (apriPannello) apriPannello(1, RECT{cx - 60, bb->schermo.top, cx + 60, bb->schermo.top + bb->H});
                };
                n->leggiNote = [this] { return noteNotch ? noteNotch() : std::vector<notch::Notch::NotaHub>{}; };
                n->apriNota = [this](UINT32 id, const std::wstring& a) { if (apriNota) apriNota(id, a); };
                n->togliNota = [this](UINT32 id) { if (togliNota) togliNota(id); };
                n->notificaFinita = [this] { if (notificaFinitaAltro) notificaFinitaAltro(); };
                n->fotoFinestra = [this](HWND h, int l, std::vector<UINT>& px, int& w, int& hh) { return fotoFinestra && fotoFinestra(h, l, px, w, hh); };
                if (fontNotchTesto && fontNotchTitoli) n->font(fontNotchTesto(), fontNotchTitoli());
                b->notchAltro = std::move(n);
            }
            notch::Notch& n = *b->notchAltro;
            n.inBasso(false);
            n.abilita(true);
            n.posto(b->schermo, vetro::dpiMonitor(b->mon));
            n.testi(oraNotch, giornoNotch);
            n.mostra(true);
        }
    }
public:
    std::wstring oraNotch, giornoNotch;
    // (MachoLike) una notifica nel notch dello schermo m (dove sta il mouse), se quello schermo ha un notch suo
    bool bannerSuSchermo(HMONITOR m, UINT32 id, const std::wstring& aumid, const std::wstring& app, const std::wstring& titolo,
                         const std::wstring& testo, const std::vector<UINT>& px, int w, int h) {
        for (auto& b : barre) if (b->mon == m && b->notchAltro) return b->notchAltro->bannerNuovo(id, aumid, app, titolo, testo, px, w, h);
        return false;
    }
    void noteNuoveNotch(const std::vector<notch::Notch::NotaHub>& v) {
        for (auto& b : barre) if (b->notchAltro) b->notchAltro->noteNuove(v);
    }
private:

    void leggiVolume() {
        float l = 0; bool m = false;
        if (audio.leggi(l, m)) { volume = l; muto = m; } else volume = -1;
    }

    void leggiBatteria() {
        SYSTEM_POWER_STATUS ps{};
        if (!GetSystemPowerStatus(&ps) || ps.BatteryFlag == 128 || ps.BatteryFlag == 255 || ps.BatteryLifePercent > 100) { dati.batteria = -1; return; }
        dati.batteria = ps.BatteryLifePercent; dati.carica = ps.ACLineStatus == 1;
    }

    // ora: il prossimo aggiornamento al cambio del minuto (o del secondo), non a ogni istante
    void orologio() {
        if (!attiva) return;
        const auto& s = impostazioni::valori();
        SYSTEMTIME st; GetLocalTime(&st);
        wchar_t d[64] = L"", t[64] = L"";
        GetDateFormatEx(LOCALE_NAME_USER_DEFAULT, 0, &st, L"ddd d MMM", d, 64, nullptr);
        if (orario::modo() == 0) GetTimeFormatEx(LOCALE_NAME_USER_DEFAULT, s.barraSecondi ? 0 : TIME_NOSECONDS, &st, nullptr, t, 64);
        else wcsncpy(t, orario::testo(st, s.barraSecondi).c_str(), 63);
        std::wstring nuovo = s.barraData ? std::wstring(d) + L"   " + t : std::wstring(t);
        if (nuovo != testoOra) { testoOra = nuovo; ridisegnaTutte(); }
        {   // ora e giorno dei notch degli altri schermi (come quelli del notch del dock)
            wchar_t b[96];
            swprintf(b, 96, L"%ls", orario::testo(st).c_str());
            std::wstring o = b, gn;
            if (GetDateFormatEx(testi::locale(), 0, &st, testi::t(L"dddd d MMMM", L"dddd, MMMM d"), b, 96, nullptr)) { gn = b; if (!gn.empty()) gn[0] = (wchar_t)towupper(gn[0]); }
            if (o != oraNotch || gn != giornoNotch) {
                oraNotch = o; giornoNotch = gn;
                for (auto& x : barre) if (x->notchAltro) x->notchAltro->testi(oraNotch, giornoNotch);
            }
        }
        const UINT attesa = s.barraSecondi ? 1000 - st.wMilliseconds : (60 - st.wSecond) * 1000 - st.wMilliseconds;
        SetTimer(msg, T_ORA, std::max(50u, attesa + 20), nullptr);
    }

    void leggiNascoste() {
        nascoste.clear();
        DWORD n = 0;
        if (RegGetValueW(HKEY_CURRENT_USER, impostazioni::CHIAVE, L"BarraNascoste", RRF_RT_REG_SZ, nullptr, nullptr, &n) != ERROR_SUCCESS || n < 4) return;
        std::wstring s(n / sizeof(wchar_t), L'\0');
        if (RegGetValueW(HKEY_CURRENT_USER, impostazioni::CHIAVE, L"BarraNascoste", RRF_RT_REG_SZ, nullptr, &s[0], &n) != ERROR_SUCCESS) return;
        s.resize(wcslen(s.c_str()));
        size_t a = 0;
        while (a < s.size()) {
            size_t b = s.find(L'|', a); if (b == std::wstring::npos) b = s.size();
            if (b > a) nascoste.insert(s.substr(a, b - a));
            a = b + 1;
        }
    }
public:
    void scriviNascoste() {
        std::wstring s;
        for (auto& x : nascoste) { if (!s.empty()) s += L'|'; s += x; }
        impostazioni::scriviTesto(L"BarraNascoste", s);
    }
    void chiudiApp(const std::wstring& exe, bool forza);
    void controllaSchermoIntero();
    void controllaOrdine();

private:
    static DWORD WINAPI lavoro(LPVOID p) {
        Barre* g = (Barre*)p;
        CoInitializeEx(nullptr, COINIT_MULTITHREADED);   // (le app dello Store: l'AppUserModelID puo' passare dalla shell)
        unsigned long long firmaPrima = 0;
        std::vector<TrayApp> trayPrima;
        int giro = 0;
        while (!g->fermo) {
            auto* d = new Dati;
            // Leggere le app in background costa (tutti i processi, il registro, le app dello Store): si rifa' solo se
            // sono cambiati i processi in esecuzione (un'istantanea dei PID costa poco) o al massimo ogni minuto
            if (impostazioni::valori().barraTray) {
                unsigned long long firma = 1469598103934665603ull;
                HANDLE sn = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
                PROCESSENTRY32W pe{}; pe.dwSize = sizeof(pe);
                if (sn != INVALID_HANDLE_VALUE && Process32FirstW(sn, &pe)) do { firma = (firma ^ pe.th32ProcessID) * 1099511628211ull; } while (Process32NextW(sn, &pe));
                if (sn != INVALID_HANDLE_VALUE) CloseHandle(sn);
                if (firma != firmaPrima || ++giro >= 15 || g->rileggiTray.exchange(false)) { trayPrima = dock::Motore::elencoTray(); firmaPrima = firma; giro = 0; }
                d->tray = trayPrima;
            }
            d->rete = statoRete();
            SYSTEM_POWER_STATUS ps{};
            if (GetSystemPowerStatus(&ps) && ps.BatteryFlag != 128 && ps.BatteryFlag != 255 && ps.BatteryLifePercent <= 100) {
                d->batteria = ps.BatteryLifePercent; d->carica = ps.ACLineStatus == 1;
            }
            if (g->fermo || !PostMessageW(g->msg, WM_B_DATI, 0, (LPARAM)d)) delete d;
            WaitForSingleObject(g->sveglia, 4000);
        }
        CoUninitialize();
        return 0;
    }

    static void CALLBACK suFg(HWINEVENTHOOK, DWORD, HWND, LONG, LONG, DWORD, DWORD);

    void datiArrivati(Dati* d) {
        bool cambia = d->rete != dati.rete || d->batteria != dati.batteria || d->carica != dati.carica;
        bool trayCambia = d->tray.size() != dati.tray.size();
        if (!trayCambia) for (size_t i = 0; i < d->tray.size(); i++) if (d->tray[i].exe != dati.tray[i].exe || d->tray[i].nome != dati.tray[i].nome) { trayCambia = true; break; }
        if (trayCambia) { dati.tray = std::move(d->tray); versioneTray++; }
        dati.rete = d->rete; dati.batteria = d->batteria; dati.carica = d->carica;
        if (cambia || trayCambia) ridisegnaTutte();
    }

    static LRESULT CALLBACK procMsg(HWND h, UINT m, WPARAM w, LPARAM l) {
        Barre* g = (Barre*)GetWindowLongPtrW(h, GWLP_USERDATA);
        if (!g) return DefWindowProcW(h, m, w, l);
        switch (m) {
            case WM_B_DATI: { Dati* d = (Dati*)l; if (g->attiva) g->datiArrivati(d); delete d; return 0; }
            case WM_B_VOLUME: {
                const float v = (float)w / 1000.0f; const bool mu = l != 0;
                if (std::abs(v - g->volume) > 0.004f || mu != g->muto) { g->volume = v; g->muto = mu; g->ridisegnaTutte(false); }
                return 0;
            }
            case WM_B_DISPOSITIVO: g->audio.collega(); g->leggiVolume(); g->ridisegnaTutte(false); return 0;
            case WM_B_APPLICA: if (g->impostazioniCambiate) g->impostazioniCambiate(); return 0;
            case WM_B_FG: g->rileggiApp(); g->controllaSchermoIntero(); return 0;
            case WM_POWERBROADCAST:
                if (w == PBT_APMPOWERSTATUSCHANGE && g->attiva) { const Dati p = g->dati; g->leggiBatteria(); if (p.batteria != g->dati.batteria || p.carica != g->dati.carica) g->ridisegnaTutte(); }
                return TRUE;
            case WM_DISPLAYCHANGE: if (g->attiva) g->applica(); return 0;
            case WM_SETTINGCHANGE:
                if (g->attiva && l && !wcscmp((const wchar_t*)l, L"ImmersiveColorSet")) for (auto& b : g->barre) { b->v.aggiornaTema(); b->disegna(); }
                if (g->attiva && w == SPI_SETWORKAREA) for (auto& b : g->barre) SetTimer(b->v.fin, 7, 300, nullptr);
                return 0;
            case WM_TIMER:
                if (!g->attiva) { KillTimer(h, w); return 0; }
                if (w == T_ORA) g->orologio();
                else if (w == T_AUTO) for (auto& b : g->barre) b->animaAuto(false);
                else if (w == T_GUARDIA) {
                    g->controllaSchermoIntero(); g->controllaOrdine();
                    for (auto& b : g->barre) if (IsIconic(b->v.fin) || (b->visibile && !IsWindowVisible(b->v.fin))) { b->visibile = false; b->posiziona(); }
                    for (auto& b : g->barre) b->adattaAlLavoro();
                    // il dock (e con lui il notch) e' passato su un altro schermo: la barra "principale" cambia
                    RECT sd = g->schermoDock ? g->schermoDock() : RECT{};
                    if (!EqualRect(&sd, &g->schermoDockPrima)) { g->schermoDockPrima = sd; g->applica(); }
                    else for (auto& b : g->barre) {   // larghezza del notch cambiata (ora, grandezza)
                        const float n = b->principale ? (g->larghezzaNotch ? g->larghezzaNotch() : 0) : (b->notchAltro ? b->notchAltro->larghezzaRiposo() : 0);
                        if (std::abs(n - b->notchPrima) > 0.5f) { b->notchPrima = n; b->disponi(); b->disegna(); }
                    }
                }
                else if (w == T_USCITA) {
                    KillTimer(h, T_USCITA);
                    const std::wstring exe = g->uscitaInAttesa; g->uscitaInAttesa.clear();
                    bool vivo = false;
                    for (auto& t : g->dati.tray) if (t.exe == exe) vivo = true;
                    // ancora nell'area di notifica (molte app si chiudono "nella barra" invece di uscire): si chiede
                    if (vivo && !g->barre.empty()) {
                        Barra& b = *g->barre.front();
                        POINT pt{(LONG)(b.schermo.right - 320 * b.v.dpi), (LONG)(b.schermo.top + b.H)};
                        const std::wstring n = nomeFileSenzaEstensione(exe);
                        const UINT s = menu::mostra({menu::titolo(n + testi::t(L" e' ancora aperta in background", L" is still running in the background")),
                                                     menu::voce(testi::t(L"Forza la chiusura", L"Force Quit"), 1),
                                                     menu::voce(testi::t(L"Lasciala aperta", L"Keep It Running"), 2)}, pt, b.v.fin);
                        if (s == 1) g->chiudiApp(exe, true);
                    }
                }
                return 0;
        }
        return DefWindowProcW(h, m, w, l);
    }
    friend class Barra;
public:
    void chiediControlloUscita(const std::wstring& exe) { uscitaInAttesa = exe; SetTimer(msg, T_USCITA, 3500, nullptr); svegliaLavoro(); }
    void svegliaLavoro() { rileggiTray = true; if (sveglia) SetEvent(sveglia); }
};

inline Barre*& istanza() { static Barre* g = nullptr; return g; }

inline void CALLBACK Barre::suFg(HWINEVENTHOOK, DWORD, HWND, LONG, LONG, DWORD, DWORD) {
    if (Barre* g = istanza()) PostMessageW(g->msg, WM_B_FG, 0, 0);   // (si legge dal ciclo dei messaggi)
}

// ---------------------------------------------------------------------------------------------
// app in primo piano

inline void Barre::rileggiApp(bool forza) {
    if (!attiva) return;
    HWND fg = GetForegroundWindow();
    if (!fg) return;
    DWORD pid = 0; GetWindowThreadProcessId(fg, &pid);
    if (pid == GetCurrentProcessId() && !forza) return;   // menu, pannelli e dock di MachoLike: resta l'app di prima
    wchar_t cls[64] = L""; GetClassNameW(fg, cls, 64);
    if (!wcscmp(cls, L"Shell_TrayWnd") || !wcscmp(cls, L"Shell_SecondaryTrayWnd") || !wcscmp(cls, L"XamlExplorerHostIslandWindow") ||
        !wcscmp(cls, L"ForegroundStaging") || !wcscmp(cls, L"MultitaskingViewFrame") || !wcscmp(cls, L"TaskSwitcherWnd")) return;
    std::wstring nome, exe; HWND radice = nullptr; HMENU menuApp = nullptr;
    bool desktop = false, esplora = false;
    if (pid == GetCurrentProcessId() || !wcscmp(cls, L"Progman") || !wcscmp(cls, L"WorkerW")) {
        desktop = true; esplora = true; nome = testi::t(L"Esplora", L"Explorer");
    } else {
        radice = GetAncestor(fg, GA_ROOTOWNER);
        if (!radice) radice = GetAncestor(fg, GA_ROOT);
        if (!radice) radice = fg;
        exe = exeDiPid(pid);
        static std::unordered_map<std::wstring, std::wstring> nomi;   // exe -> nome (la descrizione si legge una volta)
        const size_t s = exe.find_last_of(L'\\');
        const std::wstring file = s == std::wstring::npos ? exe : exe.substr(s + 1);
        if (file == L"applicationframehost.exe") {   // app UWP: il nome e' il titolo della cornice
            wchar_t t[256] = L""; GetWindowTextW(radice, t, 256); nome = t;
        } else if (file == L"explorer.exe") {
            nome = testi::t(L"Esplora file", L"File Explorer"); esplora = true;
        } else {
            auto it = nomi.find(exe);
            if (it != nomi.end()) nome = it->second;
            else { nome = descrizioneExe(exe); if (nome.empty()) nome = nomeFileSenzaEstensione(exe); nomi[exe] = nome; }
        }
        if (nome.empty()) nome = nomeFileSenzaEstensione(exe);
        if (nome.size() > 40) nome = nome.substr(0, 38) + L"…";
        HMENU m = GetMenu(radice);
        if (m && IsMenu(m)) menuApp = m;
    }
    // i titoli dei menu dell'app (solo testo: niente voci disegnate dall'app o pulsanti MDI)
    std::vector<TitoloMenu> nuovi;
    if (menuApp) {
        const int n = std::min(GetMenuItemCount(menuApp), 24);
        for (int i = 0; i < n; i++) {
            wchar_t b[128] = L"";
            MENUITEMINFOW mi{}; mi.cbSize = sizeof(mi); mi.fMask = MIIM_FTYPE | MIIM_STRING | MIIM_STATE; mi.dwTypeData = b; mi.cch = 127;
            if (!GetMenuItemInfoW(menuApp, i, TRUE, &mi)) continue;
            if (mi.fType & (MFT_BITMAP | MFT_OWNERDRAW | MFT_SEPARATOR)) continue;
            std::wstring t;
            for (const wchar_t* p = b; *p && *p != L'\t'; p++) { if (*p == L'&' && p[1] != L'&') continue; t += *p; }
            if (!t.empty()) nuovi.push_back({t, i});
        }
    }
    bool cambia = nome != appNome || radice != appFinestra || nuovi.size() != titoli.size() || desktop != appDesktop;
    if (!cambia) for (size_t i = 0; i < nuovi.size(); i++) if (nuovi[i].testo != titoli[i].testo) { cambia = true; break; }
    appNome = nome; appExe = exe; appFinestra = radice; appPid = desktop ? 0 : pid; appDesktop = desktop; appEsplora = esplora;
    appMenu = menuApp; titoli = std::move(nuovi);
    if (cambia || forza) ridisegnaTutte();
}

// finestre principali (visibili, con titolo) di un exe
inline std::vector<HWND> finestreDi(const std::wstring& exe) {
    struct P { std::wstring exe; std::vector<HWND> v; std::unordered_map<DWORD, bool> pids; } p{exe, {}, {}};
    EnumWindows([](HWND h, LPARAM l) -> BOOL {
        P& p = *(P*)l;
        if (!IsWindowVisible(h) || GetWindow(h, GW_OWNER) || (GetWindowLongPtrW(h, GWL_EXSTYLE) & WS_EX_TOOLWINDOW)) return TRUE;
        if (GetWindowTextLengthW(h) == 0) return TRUE;
        BOOL cloak = FALSE; DwmGetWindowAttribute(h, DWMWA_CLOAKED, &cloak, sizeof(cloak));
        if (cloak) return TRUE;
        DWORD pid = 0; GetWindowThreadProcessId(h, &pid);
        auto it = p.pids.find(pid);
        if (it == p.pids.end()) it = p.pids.emplace(pid, exeDiPid(pid) == p.exe).first;
        if (it->second) p.v.push_back(h);
        return TRUE;
    }, (LPARAM)&p);
    return p.v;
}

inline bool protetta(const std::wstring& exe) {
    wchar_t w[MAX_PATH]; GetWindowsDirectoryW(w, MAX_PATH);
    const std::wstring dirWin = minuscola(w) + L"\\";
    return exe.empty() || exe.rfind(dirWin, 0) == 0 || exe == exeDiPid(GetCurrentProcessId());
}

// Chiudi: WM_CLOSE a tutte le finestre dell'app (come il suo pulsante x). Forzata: si termina il processo (come
// "Termina attivita'" di Gestione attivita'): mai per i componenti di Windows e per MachoLike stesso
inline void Barre::chiudiApp(const std::wstring& exe, bool forza) {
    if (protetta(exe)) return;
    if (!forza) {
        struct P { std::wstring exe; std::unordered_map<DWORD, bool> pids; } p{exe, {}};
        EnumWindows([](HWND h, LPARAM l) -> BOOL {
            P& p = *(P*)l;
            if (GetWindow(h, GW_OWNER)) return TRUE;
            DWORD pid = 0; GetWindowThreadProcessId(h, &pid);
            auto it = p.pids.find(pid);
            if (it == p.pids.end()) it = p.pids.emplace(pid, exeDiPid(pid) == p.exe).first;
            if (it->second && (IsWindowVisible(h) || GetWindowTextLengthW(h) > 0)) PostMessageW(h, WM_CLOSE, 0, 0);
            return TRUE;
        }, (LPARAM)&p);
        return;
    }
    HANDLE sn = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    PROCESSENTRY32W pe{}; pe.dwSize = sizeof(pe);
    if (sn != INVALID_HANDLE_VALUE && Process32FirstW(sn, &pe)) do {
        if (pe.th32ProcessID == GetCurrentProcessId()) continue;
        if (exeDiPid(pe.th32ProcessID) != exe) continue;
        if (HANDLE t = OpenProcess(PROCESS_TERMINATE, FALSE, pe.th32ProcessID)) { TerminateProcess(t, 1); CloseHandle(t); }
    } while (Process32NextW(sn, &pe));
    if (sn != INVALID_HANDLE_VALUE) CloseHandle(sn);
    svegliaLavoro();
}

// Schermo intero: la finestra in primo piano copre tutto il suo schermo e non e' solo ingrandita (giochi, video,
// presentazioni). Si nasconde solo la barra di quello schermo
inline void Barre::controllaSchermoIntero() {
    if (!attiva) return;
    HWND fg = GetForegroundWindow();
    if (dock::sovrapposizioneSistema(fg)) return;   // (ritaglio dello schermo, Start: niente cambia)
    HMONITOR monPieno = nullptr;
    if (fg) {
        DWORD pid = 0; GetWindowThreadProcessId(fg, &pid);
        wchar_t c[64] = L""; GetClassNameW(fg, c, 64);
        if (pid != GetCurrentProcessId() && wcscmp(c, L"Progman") && wcscmp(c, L"WorkerW") && !IsZoomed(fg)) {
            RECT r{}; GetWindowRect(fg, &r);
            HMONITOR m = MonitorFromWindow(fg, MONITOR_DEFAULTTONULL);
            MONITORINFO mi{}; mi.cbSize = sizeof(mi);
            if (m && GetMonitorInfoW(m, &mi) && r.left <= mi.rcMonitor.left && r.top <= mi.rcMonitor.top &&
                r.right >= mi.rcMonitor.right && r.bottom >= mi.rcMonitor.bottom) monPieno = m;
        }
    }
    for (auto& b : barre) {
        const bool pieno = b->mon == monPieno;
        if (pieno != b->nascostaPieno) { b->nascostaPieno = pieno; b->mostra(!pieno); }
        if (b->notchAltro) b->notchAltro->modo(pieno ? notch::NASCOSTO : notch::NORMALE);
    }
}

// la barra sta sotto il notch (il notch e' "dentro" la barra, come sul Mac)
inline void Barre::controllaOrdine() {
    for (auto& b : barre) {
        HWND n = b->principale ? (finestraNotch ? finestraNotch() : nullptr) : (b->notchAltro ? b->notchAltro->finestra() : nullptr);
        if (!n || !IsWindowVisible(n) || !b->visibile) continue;
        for (HWND x = GetWindow(n, GW_HWNDPREV); x; x = GetWindow(x, GW_HWNDPREV))
            if (x == b->v.fin) { SetWindowPos(b->v.fin, n, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE); break; }
    }
}

// icona di un'app in background: la foto che Windows salva per l'area di notifica, altrimenti l'icona dell'exe
inline IWICBitmapSource* Barre::iconaWic(const TrayApp& a) {
    auto it = iconeWic.find(a.exe);
    if (it != iconeWic.end()) return it->second;
    IWICBitmapSource* esito = nullptr;
    if (wic) {
        IWICBitmapSource* sorgente = nullptr;
        // 1. la foto dell'icona di notifica (PNG nel registro)
        HKEY k = nullptr;
        if (!a.chiaveReg.empty() && RegOpenKeyExW(HKEY_CURRENT_USER, L"Control Panel\\NotifyIconSettings", 0, KEY_READ, &k) == ERROR_SUCCESS) {
            DWORD n = 0;
            if (RegGetValueW(k, a.chiaveReg.c_str(), L"IconSnapshot", RRF_RT_REG_BINARY, nullptr, nullptr, &n) == ERROR_SUCCESS && n && n < 1024 * 1024) {
                std::vector<BYTE> png(n);
                if (RegGetValueW(k, a.chiaveReg.c_str(), L"IconSnapshot", RRF_RT_REG_BINARY, nullptr, png.data(), &n) == ERROR_SUCCESS) {
                    if (IStream* st = SHCreateMemStream(png.data(), n)) {
                        IWICBitmapDecoder* dec = nullptr;
                        if (SUCCEEDED(wic->CreateDecoderFromStream(st, nullptr, WICDecodeMetadataCacheOnLoad, &dec)) && dec) {
                            IWICBitmapFrameDecode* fr = nullptr;
                            if (SUCCEEDED(dec->GetFrame(0, &fr)) && fr) sorgente = fr;
                            dec->Release();
                        }
                        st->Release();
                    }
                }
            }
            RegCloseKey(k);
        }
        // 2. l'icona dell'exe
        if (!sorgente) {
            HICON ic = nullptr;
            PrivateExtractIconsW(a.exe.c_str(), 0, 32, 32, &ic, nullptr, 1, 0);
            if (!ic) { SHFILEINFOW fi{}; if (SHGetFileInfoW(a.exe.c_str(), 0, &fi, sizeof(fi), SHGFI_ICON | SHGFI_LARGEICON)) ic = fi.hIcon; }
            if (ic) {
                IWICBitmap* bm = nullptr;
                if (SUCCEEDED(wic->CreateBitmapFromHICON(ic, &bm)) && bm) sorgente = bm;
                DestroyIcon(ic);
            }
        }
        // in memoria, gia' nel formato di Direct2D (BGRA premoltiplicato)
        if (sorgente) {
            IWICFormatConverter* cv = nullptr;
            if (SUCCEEDED(wic->CreateFormatConverter(&cv)) && cv &&
                SUCCEEDED(cv->Initialize(sorgente, GUID_WICPixelFormat32bppPBGRA, WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeMedianCut))) {
                IWICBitmap* fermo = nullptr;
                if (SUCCEEDED(wic->CreateBitmapFromSource(cv, WICBitmapCacheOnLoad, &fermo)) && fermo) esito = fermo;
            }
            if (cv) cv->Release();
            sorgente->Release();
        }
    }
    iconeWic[a.exe] = esito;   // (anche nullptr: non si riprova a ogni disegno)
    return esito;
}

// ---------------------------------------------------------------------------------------------
// i menu

inline bool privilegioSpegnimento() {
    HANDLE t = nullptr;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_ADJUST_PRIVILEGES | TOKEN_QUERY, &t)) return false;
    TOKEN_PRIVILEGES tp{}; tp.PrivilegeCount = 1; tp.Privileges[0].Attributes = SE_PRIVILEGE_ENABLED;
    LookupPrivilegeValueW(nullptr, SE_SHUTDOWN_NAME, &tp.Privileges[0].Luid);
    AdjustTokenPrivileges(t, FALSE, &tp, 0, nullptr, nullptr);
    const bool ok = GetLastError() == ERROR_SUCCESS;
    CloseHandle(t);
    return ok;
}

inline bool conferma(HWND proprietario, POINT pt, const std::wstring& domanda, const std::wstring& si) {
    return menu::mostra({menu::titolo(domanda), menu::voce(si, 1), menu::voce(testi::t(L"Annulla", L"Cancel"), 2)}, pt, proprietario) == 1;
}

inline void apri(const wchar_t* cosa, const wchar_t* argomenti = nullptr) { ShellExecuteW(nullptr, L"open", cosa, argomenti, nullptr, SW_SHOWNORMAL); }

inline void Barre::menuLogo(Barra& b, POINT pt) {
    wchar_t utente[128] = L""; DWORD nu = 128; GetUserNameW(utente, &nu);
    enum { INFO = 1, IMPOST_SIS, IMPOST_ML, STORE, FORZA, SOSPENDI, RIAVVIA, SPEGNI, BLOCCA, ESCI_UTENTE, ESCI_ML };
    std::vector<menu::Voce> v = {
        menu::voce(testi::t(L"Informazioni su questo PC", L"About This PC"), INFO),
        menu::separatore(),
        menu::voce(testi::t(L"Impostazioni di sistema…", L"System Settings…"), IMPOST_SIS),
        menu::voce(testi::t(L"Impostazioni di MachoLike…", L"MachoLike Settings…"), IMPOST_ML),
        menu::voce(L"Microsoft Store…", STORE),
        menu::separatore(),
        menu::voce(std::wstring(testi::t(L"Gestione attivita'", L"Task Manager")) + L"  (Ctrl+Shift+Esc)", FORZA),
        menu::separatore(),
        menu::voce(testi::t(L"Sospendi", L"Sleep"), SOSPENDI),
        menu::voce(testi::t(L"Riavvia…", L"Restart…"), RIAVVIA),
        menu::voce(testi::t(L"Spegni…", L"Shut Down…"), SPEGNI),
        menu::separatore(),
        menu::voce(testi::t(L"Blocca schermo", L"Lock Screen"), BLOCCA),
        menu::voce(testi::t(L"Esci da ", L"Log Out ") + std::wstring(utente) + L"…", ESCI_UTENTE),
        menu::separatore(),
        menu::voce(testi::t(L"Esci da MachoLike", L"Quit MachoLike"), ESCI_ML),
    };
    const UINT s = menu::mostra(v, pt, b.v.fin);
    switch (s) {
        case INFO: apri(L"ms-settings:about"); break;
        case IMPOST_SIS: apri(L"ms-settings:"); break;
        case IMPOST_ML: if (apriImpostazioni) apriImpostazioni(); break;
        case STORE: apri(L"ms-windows-store:"); break;
        case FORZA: apri(L"taskmgr.exe"); break;
        case SOSPENDI: SetSuspendState(FALSE, FALSE, FALSE); break;
        case RIAVVIA:
            if (conferma(b.v.fin, pt, testi::t(L"Riavviare il computer adesso?", L"Restart your computer now?"), testi::t(L"Riavvia", L"Restart")) && privilegioSpegnimento())
                ExitWindowsEx(EWX_REBOOT, SHTDN_REASON_MAJOR_OTHER | SHTDN_REASON_FLAG_PLANNED);
            break;
        case SPEGNI:
            if (conferma(b.v.fin, pt, testi::t(L"Spegnere il computer adesso?", L"Shut down your computer now?"), testi::t(L"Spegni", L"Shut Down")) && privilegioSpegnimento())
                ExitWindowsEx(EWX_POWEROFF | EWX_SHUTDOWN, SHTDN_REASON_MAJOR_OTHER | SHTDN_REASON_FLAG_PLANNED);
            break;
        case BLOCCA: LockWorkStation(); break;
        case ESCI_UTENTE:
            if (conferma(b.v.fin, pt, testi::t(L"Uscire dall'account? Le app aperte si chiudono.", L"Log out? Open apps will be closed."), testi::t(L"Esci", L"Log Out")))
                ExitWindowsEx(EWX_LOGOFF, SHTDN_REASON_MAJOR_OTHER | SHTDN_REASON_FLAG_PLANNED);
            break;
        case ESCI_ML: if (esci) esci(); break;
    }
}

inline void Barre::menuApp(Barra& b, POINT pt) {
    if (appDesktop) {   // desktop: come il Finder
        const UINT s = menu::mostra({menu::voce(testi::t(L"Nuova finestra di Esplora file", L"New File Explorer Window"), 1),
                                     menu::separatore(),
                                     menu::voce(testi::t(L"Svuota il Cestino…", L"Empty Recycle Bin…"), 2)}, pt, b.v.fin);
        if (s == 1) apri(L"explorer.exe");
        else if (s == 2) SHEmptyRecycleBinW(nullptr, nullptr, 0);   // (Windows chiede conferma)
        return;
    }
    enum { NASCONDI = 1, NASCONDI_ALTRE, MOSTRA_TUTTE, CARTELLA, ESCI, FORZA };
    const bool prot = protetta(appExe);
    std::vector<menu::Voce> v = {
        menu::voce(testi::t(L"Nascondi ", L"Hide ") + appNome, NASCONDI),
        menu::voce(testi::t(L"Nascondi le altre", L"Hide Others"), NASCONDI_ALTRE),
        menu::voce(testi::t(L"Mostra tutte", L"Show All"), MOSTRA_TUTTE),
        menu::separatore(),
        menu::voce(testi::t(L"Mostra in Esplora file", L"Show in File Explorer"), CARTELLA),
        menu::separatore(),
        menu::voce(testi::t(L"Esci da ", L"Quit ") + appNome, ESCI),
    };
    if (!prot) v.push_back(menu::voce(testi::t(L"Forza la chiusura di ", L"Force Quit ") + appNome, FORZA));
    const std::wstring exe = appExe, nome = appNome;
    const UINT s = menu::mostra(v, pt, b.v.fin);
    if (s == NASCONDI) for (HWND h : finestreDi(exe)) PostMessageW(h, WM_SYSCOMMAND, SC_MINIMIZE, 0);
    else if (s == NASCONDI_ALTRE || s == MOSTRA_TUTTE) {
        struct P { std::wstring exe; bool nascondi; std::unordered_map<DWORD, bool> pids; } p{exe, s == NASCONDI_ALTRE, {}};
        EnumWindows([](HWND h, LPARAM l) -> BOOL {
            P& p = *(P*)l;
            if (!IsWindowVisible(h) || GetWindow(h, GW_OWNER) || (GetWindowLongPtrW(h, GWL_EXSTYLE) & WS_EX_TOOLWINDOW) || !GetWindowTextLengthW(h)) return TRUE;
            if (!(GetWindowLongPtrW(h, GWL_STYLE) & WS_MINIMIZEBOX)) return TRUE;
            DWORD pid = 0; GetWindowThreadProcessId(h, &pid);
            if (pid == GetCurrentProcessId()) return TRUE;
            auto it = p.pids.find(pid);
            if (it == p.pids.end()) it = p.pids.emplace(pid, exeDiPid(pid) == p.exe).first;
            if (p.nascondi && !it->second && !IsIconic(h)) PostMessageW(h, WM_SYSCOMMAND, SC_MINIMIZE, 0);
            if (!p.nascondi && IsIconic(h)) PostMessageW(h, WM_SYSCOMMAND, SC_RESTORE, 0);
            return TRUE;
        }, (LPARAM)&p);
    }
    else if (s == CARTELLA && !exe.empty()) apri(L"explorer.exe", (L"/select,\"" + exe + L"\"").c_str());
    else if (s == ESCI) chiudiApp(exe, false);
    else if (s == FORZA && conferma(b.v.fin, pt, testi::t(L"Forzare la chiusura di ", L"Force quit ") + nome + L"?" + testi::t(L" Le modifiche non salvate si perdono.", L" Unsaved changes will be lost."), testi::t(L"Forza la chiusura", L"Force Quit")))
        chiudiApp(exe, true);
}

// un menu vero dell'app (HMENU classico): l'app lo prepara (WM_INITMENUPOPUP) e riceve la voce scelta (WM_COMMAND)
inline void Barre::menuDellApp(Barra& b, int pos, POINT pt) {
    HWND f = appFinestra; HMENU m = appMenu;
    if (!f || !IsWindow(f) || !m || !IsMenu(m) || GetMenu(f) != m) { rileggiApp(true); return; }
    DWORD_PTR r = 0;
    SendMessageTimeoutW(f, WM_INITMENU, (WPARAM)m, 0, SMTO_ABORTIFHUNG, 300, &r);
    HMENU sotto = GetSubMenu(m, pos);
    if (!sotto) {   // voce in cima senza sottomenu: e' gia' un comando
        const UINT id = GetMenuItemID(m, pos);
        if (id != (UINT)-1) { SetForegroundWindow(f); PostMessageW(f, WM_COMMAND, MAKEWPARAM(id, 0), 0); }
        return;
    }
    SendMessageTimeoutW(f, WM_INITMENUPOPUP, (WPARAM)sotto, MAKELPARAM(pos, FALSE), SMTO_ABORTIFHUNG, 300, &r);
    std::vector<menu::Voce> voci = menu::daHmenu(sotto);
    if (voci.empty()) return;
    const UINT id = menu::mostra(voci, pt, b.v.fin, false, [f](HMENU s) {
        DWORD_PTR rr = 0; SendMessageTimeoutW(f, WM_INITMENUPOPUP, (WPARAM)s, 0, SMTO_ABORTIFHUNG, 300, &rr);
    });
    if (id && IsWindow(f)) { SetForegroundWindow(f); PostMessageW(f, WM_COMMAND, MAKEWPARAM(id, 0), 0); }
}

inline void Barre::menuVai(Barra& b, POINT pt) {
    struct C { const wchar_t *it, *en, *dove; };
    static const C cartelle[] = {
        {L"Desktop", L"Desktop", L"shell:Desktop"}, {L"Documenti", L"Documents", L"shell:Personal"},
        {L"Download", L"Downloads", L"shell:Downloads"}, {L"Immagini", L"Pictures", L"shell:My Pictures"},
        {L"Musica", L"Music", L"shell:My Music"}, {L"Video", L"Videos", L"shell:My Video"},
        {L"Cartella Home", L"Home", L"shell:UsersFilesFolder"}, {L"Questo PC", L"This PC", L"shell:MyComputerFolder"},
        {L"Rete", L"Network", L"shell:NetworkPlacesFolder"}, {L"Cestino", L"Recycle Bin", L"shell:RecycleBinFolder"},
    };
    std::vector<menu::Voce> v;
    for (int i = 0; i < 10; i++) { if (i == 7 || i == 9) v.push_back(menu::separatore()); v.push_back(menu::voce(testi::t(cartelle[i].it, cartelle[i].en), 1 + i)); }
    v.push_back(menu::separatore());
    v.push_back(menu::voce(testi::t(L"Cerca…", L"Search…"), 50));
    const UINT s = menu::mostra(v, pt, b.v.fin);
    if (s >= 1 && s <= 10) apri(cartelle[s - 1].dove);
    else if (s == 50 && apriRicerca) apriRicerca();
}

inline void Barre::menuFinestra(Barra& b, POINT pt) {
    HWND f = appFinestra;
    const std::vector<HWND> fin = appDesktop ? std::vector<HWND>{} : finestreDi(appExe);
    enum { RIDUCI = 1, INGRANDISCI, CENTRA, DAVANTI, PRIMA = 100 };
    std::vector<menu::Voce> v;
    menu::Voce r = menu::voce(testi::t(L"Riduci a icona", L"Minimize"), RIDUCI); r.disattivata = !f; v.push_back(r);
    menu::Voce z = menu::voce(f && IsZoomed(f) ? testi::t(L"Ripristina", L"Restore") : testi::t(L"Ingrandisci", L"Zoom"), INGRANDISCI); z.disattivata = !f; v.push_back(z);
    menu::Voce c = menu::voce(testi::t(L"Al centro", L"Center"), CENTRA); c.disattivata = !f || IsZoomed(f); v.push_back(c);
    v.push_back(menu::separatore());
    menu::Voce d = menu::voce(testi::t(L"Porta tutto in primo piano", L"Bring All to Front"), DAVANTI); d.disattivata = fin.empty(); v.push_back(d);
    if (!fin.empty()) v.push_back(menu::separatore());
    for (size_t i = 0; i < fin.size() && i < 12; i++) {
        wchar_t t[200] = L""; GetWindowTextW(fin[i], t, 200);
        menu::Voce x = menu::voce(t, (UINT)(PRIMA + i)); x.spuntata = fin[i] == f; v.push_back(x);
    }
    const UINT s = menu::mostra(v, pt, b.v.fin);
    if (s == RIDUCI && f) PostMessageW(f, WM_SYSCOMMAND, SC_MINIMIZE, 0);
    else if (s == INGRANDISCI && f) PostMessageW(f, WM_SYSCOMMAND, IsZoomed(f) ? SC_RESTORE : SC_MAXIMIZE, 0);
    else if (s == CENTRA && f) {
        RECT w{}; GetWindowRect(f, &w);
        MONITORINFO mi{}; mi.cbSize = sizeof(mi); GetMonitorInfoW(MonitorFromWindow(f, MONITOR_DEFAULTTONEAREST), &mi);
        const RECT& a = mi.rcWork;
        SetWindowPos(f, nullptr, a.left + ((a.right - a.left) - (w.right - w.left)) / 2, a.top + ((a.bottom - a.top) - (w.bottom - w.top)) / 2, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    }
    else if (s == DAVANTI) { for (auto it = fin.rbegin(); it != fin.rend(); ++it) { if (IsIconic(*it)) ShowWindowAsync(*it, SW_RESTORE); } if (f) SetForegroundWindow(f); }
    else if (s >= PRIMA && s < PRIMA + fin.size()) { HWND h = fin[s - PRIMA]; if (IsIconic(h)) ShowWindowAsync(h, SW_RESTORE); SetForegroundWindow(h); }
}

inline void Barre::menuBatteria(Barra& b, POINT pt) {
    std::wstring t = testi::t(L"Batteria: ", L"Battery: ") + std::to_wstring(dati.batteria) + L"%";
    if (dati.carica) t += testi::t(L" (alimentatore)", L" (power adapter)");
    const UINT s = menu::mostra({menu::titolo(t), menu::voce(testi::t(L"Impostazioni della batteria…", L"Battery Settings…"), 1),
                                 menu::voce(testi::t(L"Alimentazione e sospensione…", L"Power & Sleep…"), 2)}, pt, b.v.fin);
    if (s == 1) apri(L"ms-settings:batterysaver");
    else if (s == 2) apri(L"ms-settings:powersleep");
}

inline void Barre::menuTray(Barra& b, int i, POINT pt) {
    if (i < 0 || i >= (int)dati.tray.size()) return;
    const TrayApp a = dati.tray[i];
    // MachoLike: il menu vero dell'app, quello che apre Windows col tasto destro sulla sua icona (vedi traycap.h).
    // Col tasto Maiusc premuto, o se l'app non ha un menu da aprire, quello di MachoLike (Nascondi, Esci...)
    if (!(GetKeyState(VK_SHIFT) & 0x8000) && a.avvio != L"*fluidwin") {
        Barra* bb = &b;
        // se l'app non risponde: il pannello delle icone di Windows (li' il suo menu vero), MAI le voci di MachoLike al
        // posto delle sue (chi cerca "Clean memory" non deve trovare "Nascondi dalla barra")
        traycap::azioneOLeggi(a.exe, true, pt, [this] {
            if (diagnosi) diagnosi("icona della barra: menu dell'app non raggiungibile, pannello delle icone di Windows");
            if (iconeWindows) iconeWindows();
        });
        (void)bb;
        return;
    }
    menuTrayMio(b, a, pt);
}

inline void Barre::menuTrayMio(Barra& b, const TrayApp& a, POINT pt) {
    const bool prot = protetta(a.exe);
    enum { APRI = 1, ALTRE, NASCONDI, ESCI, FORZA };
    std::vector<menu::Voce> v = {menu::titolo(a.nome), menu::voce(testi::t(L"Apri", L"Open"), APRI),
                                 menu::voce(testi::t(L"Altre opzioni (pannello di Windows)", L"More Options (Windows panel)"), ALTRE),
                                 menu::separatore(), menu::voce(testi::t(L"Nascondi dalla barra", L"Hide from Menu Bar"), NASCONDI)};
    if (!prot) {
        v.push_back(menu::separatore());
        v.push_back(menu::voce(testi::t(L"Esci", L"Quit"), ESCI));
        v.push_back(menu::voce(testi::t(L"Forza la chiusura", L"Force Quit"), FORZA));
    }
    const UINT s = menu::mostra(v, pt, b.v.fin);
    if (s == APRI && apriTray) apriTray(a);
    else if (s == ALTRE && iconeWindows) iconeWindows();
    else if (s == NASCONDI) { nascoste.insert(a.exe); scriviNascoste(); ridisegnaTutte(); }
    else if (s == ESCI) { chiudiApp(a.exe, false); chiediControlloUscita(a.exe); }
    else if (s == FORZA && conferma(b.v.fin, pt, testi::t(L"Forzare la chiusura di ", L"Force quit ") + a.nome + L"?", testi::t(L"Forza la chiusura", L"Force Quit")))
        chiudiApp(a.exe, true);
}

inline void Barre::menuBarra(Barra& b, POINT pt) {
    auto& s = impostazioni::valori();
    enum { IMPOST = 1, AUTO, MENU_APP, TUTTI, MOSTRA_NASCOSTE, SPEGNI_BARRA };
    std::vector<menu::Voce> v = {menu::voce(testi::t(L"Impostazioni della barra…", L"Menu Bar Settings…"), IMPOST), menu::separatore()};
    menu::Voce a = menu::voce(testi::t(L"Nascondi automaticamente", L"Automatically Hide"), AUTO); a.spuntata = s.barraAuto; v.push_back(a);
    menu::Voce m = menu::voce(testi::t(L"Menu delle app", L"App Menus"), MENU_APP); m.spuntata = s.barraMenuApp; v.push_back(m);
    menu::Voce t = menu::voce(testi::t(L"Su tutti gli schermi", L"On All Displays"), TUTTI); t.spuntata = s.barraTutti; v.push_back(t);
    if (!nascoste.empty()) v.push_back(menu::voce(testi::t(L"Mostra le icone nascoste", L"Show Hidden Icons"), MOSTRA_NASCOSTE));
    v.push_back(menu::separatore());
    v.push_back(menu::voce(testi::t(L"Togli la barra dei menu", L"Turn Off Menu Bar"), SPEGNI_BARRA));
    const UINT x = menu::mostra(v, pt, b.v.fin);
    bool cambia = true;
    if (x == IMPOST) { cambia = false; if (apriImpostazioni) apriImpostazioni(); }
    else if (x == AUTO) s.barraAuto = !s.barraAuto;
    else if (x == MENU_APP) s.barraMenuApp = !s.barraMenuApp;
    else if (x == TUTTI) s.barraTutti = !s.barraTutti;
    else if (x == MOSTRA_NASCOSTE) { nascoste.clear(); scriviNascoste(); ridisegnaTutte(); cambia = false; }
    else if (x == SPEGNI_BARRA) s.barra = false;
    else cambia = false;
    // (applicate dopo, dal ciclo dei messaggi: possono togliere proprio la barra da cui arriva questo menu)
    if (cambia) { impostazioni::salva(); PostMessageW(msg, WM_B_APPLICA, 0, 0); }
}

// ---------------------------------------------------------------------------------------------
// Barra: finestra, posto sullo schermo, disegno

inline LRESULT CALLBACK procVetroBarra(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == WM_NCHITTEST) return HTTRANSPARENT;
    if (m == WM_MOUSEACTIVATE) return MA_NOACTIVATE;
    if (m == WM_SYSCOMMAND && ((w & 0xFFF0) == SC_MINIMIZE || (w & 0xFFF0) == SC_MOVE)) return 0;
    return DefWindowProcW(h, m, w, l);
}

inline bool Barra::crea(Barre* gestore, bool) {
    g = gestore;
    if (!v.crea(L"MachoLike.Barra", vetro::procedura<Barra>, this)) return false;
    // il vetro: una finestra senza contenuti propri, sotto la barra, che campiona quello che c'e' dietro
    WNDCLASSW wv{};
    if (!GetClassInfoW(GetModuleHandleW(nullptr), L"MachoLike.BarraVetro", &wv)) {
        wv = {}; wv.lpfnWndProc = procVetroBarra; wv.hInstance = GetModuleHandleW(nullptr); wv.lpszClassName = L"MachoLike.BarraVetro";
        RegisterClassW(&wv);
    }
    vetroH = CreateWindowExW(WS_EX_NOREDIRECTIONBITMAP | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_TOPMOST | WS_EX_TRANSPARENT,
                             L"MachoLike.BarraVetro", L"", WS_POPUP, 0, 0, 10, 10, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
    if (vetroH && sf.avvia(vetroH)) {
        BOOL niente = TRUE; DwmSetWindowAttribute(vetroH, DWMWA_TRANSITIONS_FORCEDISABLED, &niente, sizeof(niente));
        int angoli = 1; DwmSetWindowAttribute(vetroH, DWMWA_WINDOW_CORNER_PREFERENCE, &angoli, sizeof(angoli));
        vetroOk = true;
    } else {
        sf.chiudi();
        if (vetroH) DestroyWindow(vetroH);
        vetroH = nullptr;
        if (g->registro) g->registro("vetro della barra non disponibile: barra a tinta piena");
    }
    return true;
}

// vetro sfocato (stili Vetro e Gradiente), con la tinta e la sfocatura delle impostazioni; Pieno: niente vetro
inline void Barra::aggiornaVetro() {
    if (!vetroOk) return;
    const auto& s = impostazioni::valori();
    const bool vuole = s.barraStile != 1 && visibile && v.W > 1;
    if (!vuole) { ShowWindow(vetroH, SW_HIDE); return; }
    const impostazioni::Materiale m = impostazioni::materiale();
    sf.imposta((float)s.barraSfocatura * m.sfocatura, std::max(1.0f, s.dockSaturazione / 100.0f) * 1.15f * m.saturazione, v.dpi, 0, v.W, v.H);   // (come il vetro del dock, un po' piu' vivo)
    // la tinta del vetro: nello stile Vetro il colore scelto; nel Gradiente la tinta la disegna la barra (piu' leggera qui)
    const float op = s.barraOpacita / 100.0f;
    sf.tintaCentro(true, coloreDa(s.barraColore1, v.scuro, 1), s.barraStile == 2 ? op * 0.25f : op, v.W, v.H);
    SetWindowPos(vetroH, v.fin, v.X, v.Y, v.W, v.H, SWP_NOACTIVATE | SWP_SHOWWINDOW);
}

inline void Barra::togliNotch() {
    if (!notchAltro) return;
    const HWND f = notchAltro->finestra();
    notchAltro->mostra(false);
    if (f) { vetro::fermaBattito(f, 1); KillTimer(f, 2); SetWindowLongPtrW(f, 0, 0); }
    notchAltro.reset();   // (prima l'oggetto: toglie il trascinamento dei file e ferma il lettore della musica)
    if (f) DestroyWindow(f);
}

inline void Barra::chiudi() {
    togliNotch();
    togliAppbar();
    liberaIcone();
    for (IDWriteTextFormat** f : {&fGrassetto, &fVoce, &fLogo, &fPiccolo}) if (*f) { (*f)->Release(); *f = nullptr; }
    if (v.fin) vetro::fermaBattito(v.fin, 1);
    v.chiudi();
    sf.chiudi();
    if (vetroH) DestroyWindow(vetroH);
    vetroH = nullptr; vetroOk = false;
}

inline void Barra::liberaIcone() { for (auto& [k, b] : icone) if (b) b->Release(); icone.clear(); if (logo) { logo->Release(); logo = nullptr; } }

inline void Barra::formati() {
    if (fDpi == v.dpi && fVoce) return;
    for (IDWriteTextFormat** f : {&fGrassetto, &fVoce, &fLogo, &fPiccolo}) if (*f) { (*f)->Release(); *f = nullptr; }
    const float d = v.dpi;
    fGrassetto = v.formato(13.5f * d, DWRITE_FONT_WEIGHT_BOLD);
    fVoce = v.formato(13.5f * d);
    fLogo = v.formato(15.5f * d, DWRITE_FONT_WEIGHT_HEAVY, DWRITE_TEXT_ALIGNMENT_CENTER);
    fPiccolo = v.formato(11.5f * d, DWRITE_FONT_WEIGHT_SEMI_BOLD, DWRITE_TEXT_ALIGNMENT_TRAILING);
    fDpi = d;
}

inline void Barra::togliAppbar() {
    if (!appbarOk) return;
    APPBARDATA ab{}; ab.cbSize = sizeof(ab); ab.hWnd = v.fin;
    SHAppBarMessage(ABM_REMOVE, &ab);
    appbarOk = false; fasciaPrima = {};
    wchar_t nome[48]; swprintf(nome, 48, L"AppbarBarra_%llx", (unsigned long long)(ULONG_PTR)v.fin);
    RegDeleteKeyValueW(HKEY_CURRENT_USER, L"Software\\MachoLike", nome);
}

// Area di lavoro: le finestre ingrandite devono cominciare subito sotto la barra. Una prenotazione rimasta da un
// MachoLike chiuso male (crash, processo terminato: Windows la tiene finche' Explorer non riparte) o il bordo della
// barra di Windows a scomparsa in alto lasciavano uno spazio vuoto fra la barra e la finestra. Qui l'alto dell'area di
// lavoro si rimette dov'e' il fondo della barra (gli altri lati restano: dock con spazio riservato, barra di Windows)
inline void Barra::correggiArea() {
    // (non piu' usata: cambiare l'area di lavoro a mano faceva ricomparire la barra di Windows e ridimensionare le
    // finestre ingrandite a ogni giro, perche' Explorer la ricalcola. Lo spazio rimasto lo toglie lo spazioRimasto
    // all'avvio, vedi fluidwin.cpp)
    return;
    MONITORINFO mi{}; mi.cbSize = sizeof(mi);
    if (!GetMonitorInfoW(mon, &mi)) return;
    const LONG voluta = schermo.top + H;
    if (mi.rcWork.top == voluta) return;
    const ULONGLONG ora = GetTickCount64();
    if (ora - ultimaArea < 3000) return;
    if (ora - primaArea > 60000) { primaArea = ora; correzioniArea = 0; }
    if (++correzioniArea > 6) return;   // (qualcun altro la rimette ogni volta: non si fa a gara)
    ultimaArea = ora;
    RECT r = mi.rcWork; r.top = voluta;
    if (r.bottom - r.top < 200) return;
    SystemParametersInfoW(SPI_SETWORKAREA, 0, &r, SPIF_SENDCHANGE);
    if (g->registro) { char b[120]; snprintf(b, 120, "area di lavoro: alto %ld -> %ld (spazio sotto la barra tolto)", mi.rcWork.top, voluta); g->registro(b); }
}

// lo spazio in alto riservato come la barra di Windows: le finestre ingrandite si fermano sotto (non a scomparsa)
inline void Barra::aggiornaAppbar() {
    const bool vuole = !impostazioni::valori().barraAuto && v.fin;
    if (!vuole) { togliAppbar(); return; }
    APPBARDATA ab{}; ab.cbSize = sizeof(ab); ab.hWnd = v.fin;
    if (!appbarOk) {
        ab.uCallbackMessage = WM_B_APPBAR;
        if (!SHAppBarMessage(ABM_NEW, &ab)) return;
        appbarOk = true;
        {   // (ogni barra: se MachoLike si chiude male, al prossimo avvio la sua prenotazione si toglie)
            const DWORD hv = (DWORD)(ULONG_PTR)v.fin; wchar_t nome[48]; swprintf(nome, 48, L"AppbarBarra_%llx", (unsigned long long)(ULONG_PTR)v.fin);
            RegSetKeyValueW(HKEY_CURRENT_USER, L"Software\\MachoLike", nome, REG_DWORD, &hv, sizeof(hv));
        }
    }
    ab.uEdge = ABE_TOP;
    ab.rc = {schermo.left, schermo.top, schermo.right, schermo.top + Hbase};
    SHAppBarMessage(ABM_QUERYPOS, &ab);
    // Windows sposta la nostra fascia sotto quello che e' gia' prenotato in alto (la barra di Windows nascosta, una barra
    // di un altro schermo, una prenotazione rimasta). Prima la barra prenotava H in piu' sotto quella fascia: le
    // finestre ingrandite partivano 2 volte piu' in basso, con un vuoto. Ora si prenota solo la parte della barra che
    // non e' gia' prenotata: in tutto, dall'alto, al massimo l'altezza della barra
    const LONG gia = ab.rc.top - schermo.top;
    ab.rc.top = std::max(ab.rc.top, schermo.top);
    // La barra di Windows nascosta (a scomparsa) sullo stesso bordo in alto: le app ingrandite lasciano 1-2 px liberi
    // sotto l'area di lavoro per poterla far uscire (Chrome, Esplora file). Con la barra sopra restava una riga vuota:
    // si prenota quella riga in meno, cosi' la finestra arriva al bordo della barra
    LONG rientro = 0;
    {
        APPBARDATA ah{}; ah.cbSize = sizeof(ah); ah.uEdge = ABE_TOP; ah.rc = schermo;
        if ((HWND)SHAppBarMessage(ABM_GETAUTOHIDEBAREX, &ah)) rientro = std::max(1L, std::lround(2 * vetro::dpiMonitor(mon)));
    }
    ab.rc.bottom = std::max(ab.rc.top, schermo.top + Hbase - rientro);
    // (MachoLike) stessa fascia di prima: niente ABM_SETPOS. Ogni SETPOS fa arrivare ABN_POSCHANGED alle altre barre,
    // che rifacevano il loro: decine di giri al secondo fra le barre dei due schermi (visti nella diagnostica)
    if (EqualRect(&ab.rc, &fasciaPrima)) { SetTimer(v.fin, 7, 450, nullptr); return; }
    fasciaPrima = ab.rc;
    SHAppBarMessage(ABM_SETPOS, &ab);
    if (g->diagnosi) {
        MONITORINFO mi{}; mi.cbSize = sizeof(mi); GetMonitorInfoW(mon, &mi);
        char b[200]; snprintf(b, 200, "barra %s: schermo %ld,%ld-%ld,%ld H %d, gia' prenotato %ld, fascia %ld-%ld, area di lavoro alto %ld",
                              principale ? "principale" : "altra", schermo.left, schermo.top, schermo.right, schermo.bottom, H, gia, ab.rc.top, ab.rc.bottom, mi.rcWork.top);
        g->diagnosi(b);
    }
    SetTimer(v.fin, 7, 450, nullptr);   // (Explorer aggiorna l'area di lavoro dopo: si controlla tra poco)
}

// Dopo la prenotazione: se le finestre ingrandite partono piu' in basso della barra (area di lavoro piu' alta di
// Hbase), la barra si allunga fino a toccarle. La prenotazione resta Hbase: nessun giro (niente SPI_SETWORKAREA,
// che faceva lampeggiare la barra di Windows)
inline void Barra::adattaAlLavoro() {
    const auto& s = impostazioni::valori();
    int ex = 0;
    if (!s.barraAuto && appbarOk) {
        MONITORINFO mi{}; mi.cbSize = sizeof(mi);
        if (GetMonitorInfoW(mon, &mi)) ex = mi.rcWork.top - (schermo.top + Hbase);
        if (ex < 0 || ex > std::lround(24 * vetro::dpiMonitor(mon))) ex = 0;   // (sopra c'e' altro, grande: non e' una fessura)
    }
    if (ex == Hextra) return;
    if (g->diagnosi) { char b[120]; snprintf(b, 120, "barra: fessura di %d px sotto la barra, la barra si allunga", ex); g->diagnosi(b); }
    Hextra = ex;
    posiziona(); disponi(); disegna();
}

inline void Barra::posiziona() {
    const auto& s = impostazioni::valori();
    const float d = vetro::dpiMonitor(mon);
    Hbase = std::max(16, (int)std::lround(s.barraAltezza * d));
    if (s.barraAuto) Hextra = 0;
    H = Hbase + Hextra;
    if (!s.barraAuto) { yAuto = 0; yAutoVel = 0; fuoriAuto = false; }
    else if (!fuoriAuto && yAutoVel == 0) yAuto = -H;   // a scomparsa: parte nascosta sopra il bordo
    HWND dopo = HWND_TOPMOST;
    if (principale && g->finestraNotch) { if (HWND n = g->finestraNotch()) if (IsWindowVisible(n)) dopo = n; }   // (sotto il notch)
    else if (notchAltro) { if (HWND n = notchAltro->finestra()) if (IsWindowVisible(n)) dopo = n; }
    voluto = {schermo.left, schermo.top + (int)std::lround(yAuto), schermo.right, schermo.top + (int)std::lround(yAuto) + H};
    if (IsIconic(v.fin)) ShowWindow(v.fin, SW_SHOWNOACTIVATE);   // (ridotta a icona da qualcuno: torna su)
    v.posiziona(voluto.left, voluto.top, voluto.right - voluto.left, H, dopo);
    aggiornaVetro();
    aggiornaAppbar();
    if (!nascostaPieno) mostra(true);
}

inline void Barra::mostra(bool si) {
    if (si == visibile) return;
    visibile = si;
    if (si) { ShowWindow(v.fin, SW_SHOWNOACTIVATE); disegna(); v.alfa(1); aggiornaVetro(); }
    else { v.alfa(0); ShowWindow(v.fin, SW_HIDE); if (vetroH) ShowWindow(vetroH, SW_HIDE); sopra = -1; }
}

// a scomparsa: col mouse sul bordo in alto la barra scende; lontano (e senza menu aperti) risale
inline void Barra::animaAuto(bool) {
    if (!impostazioni::valori().barraAuto || nascostaPieno) return;
    POINT p; GetCursorPos(&p);
    const bool suSchermo = p.x >= schermo.left && p.x < schermo.right;
    const ULONGLONG ora = GetTickCount64();
    bool vuole = fuoriAuto;
    if (suSchermo && p.y <= schermo.top + 1) vuole = true;
    else if (fuoriAuto) {
        const bool vicino = suSchermo && p.y < schermo.top + H + 8 * v.dpi;
        if (vicino || aperta >= 0 || g->menuAperto) lontanaDa = 0;
        else if (!lontanaDa) lontanaDa = ora;
        else if (ora - lontanaDa > 450) vuole = false;
    }
    if (vuole != fuoriAuto) { fuoriAuto = vuole; lontanaDa = 0; vetro::battito(v.fin, 1); }
}

inline D2D1_COLOR_F Barra::ink(float a) const { return v.inchiostro(a); }

inline int Barra::zonaIn(float x, float y) const {
    for (size_t i = 0; i < zone.size(); i++) { const auto& r = zone[i].r; if (x >= r.left && x < r.right && y >= 0 && y < H) return (int)i; }
    return -1;
}

enum Azione { A_LOGO = 1, A_APP, A_MENU, A_VAI, A_FINESTRA, A_TRAY, A_ALTRE, A_BATTERIA, A_RETE, A_VOLUME, A_RICERCA, A_CENTRO, A_ORA };

inline ID2D1Bitmap* Barra::icona(const std::wstring& exe) {
    if (giroIcone != v.giroRt) { liberaIcone(); giroIcone = v.giroRt; }
    auto it = icone.find(exe);
    if (it != icone.end()) return it->second;
    ID2D1Bitmap* b = nullptr;
    for (auto& a : g->dati.tray) if (a.exe == exe) {
        if (IWICBitmapSource* w = g->iconaWic(a)) v.rt->CreateBitmapFromWicBitmap(w, nullptr, &b);
        break;
    }
    icone[exe] = b;
    return b;
}

// Le zone: a destra prima (da destra verso sinistra), poi a sinistra fino al notch o alle zone di destra
inline void Barra::disponi() {
    if (!v.rt) return;
    formati();
    zone.clear();
    const auto& s = impostazioni::valori();
    const float d = v.dpi, W = (float)v.W, Hf = (float)H, pad = 9 * d;
    // centro libero per il notch (solo sullo schermo del dock)
    float nl = W, nr = 0;
    {
        const float n = principale ? (g->larghezzaNotch ? g->larghezzaNotch() : 0) : (notchAltro ? notchAltro->larghezzaRiposo() : 0);
        if (n > 0) { nl = W / 2 - n / 2 - 14 * d; nr = W / 2 + n / 2 + 14 * d; }
    }
    // destra
    std::vector<Zona> destra;
    float x = W - 8 * d;
    auto aDestra = [&](float w, int az, int idx, std::wstring t = L"") -> bool {
        if (x - w < std::max(nr, 0.0f) + 4 * d && nr > 0) return false;
        if (x - w < 0) return false;
        destra.push_back({{x - w, 0, x, Hf}, az, idx, std::move(t)});
        x -= w;
        return true;
    };
    // ora e data: di solito stanno nel notch (al centro); qui solo se scelto, o col notch spento
    if (s.barraOra || !s.notch) aDestra(v.larghezza(g->testoOra, fVoce) + 2 * pad, A_ORA, 0, g->testoOra);
    aDestra(30 * d, A_CENTRO, 0);
    if (s.barraRicerca) aDestra(30 * d, A_RICERCA, 0);
    if (g->volume >= 0) aDestra(30 * d, A_VOLUME, 0);
    aDestra(30 * d, A_RETE, 0);
    if (g->dati.batteria >= 0) {
        const std::wstring pct = s.barraBatteria ? std::to_wstring(g->dati.batteria) + L"%" : L"";
        aDestra((s.barraBatteria ? v.larghezza(pct, fPiccolo) + 6 * d : 0) + 38 * d, A_BATTERIA, 0, pct);
    }
    if (s.barraTray) {
        std::vector<int> vis;
        for (int i = 0; i < (int)g->dati.tray.size(); i++) if (!g->nascoste.count(g->dati.tray[i].exe)) vis.push_back(i);
        // posto: fino al notch, altrimenti fino a meta' schermo (i menu delle app hanno la precedenza a sinistra)
        const float limite = nr > 0 ? nr + 4 * d : W * 0.55f;
        const float lato = 26 * d;
        int entrano = (int)std::floor((x - limite) / lato);
        if (entrano < (int)vis.size()) entrano = std::max(0, entrano - 1);   // posto per la freccia "altre"
        for (int k = 0; k < (int)vis.size() && k < entrano; k++) aDestra(lato, A_TRAY, vis[k]);
        if (entrano < (int)vis.size()) aDestra(22 * d, A_ALTRE, 0);
    }
    const float inizioDestra = x;
    // sinistra
    x = 6 * d;
    const float fine = std::min(nl, inizioDestra) - 6 * d;
    auto aSinistra = [&](float w, int az, int idx, std::wstring t) -> bool {
        if (x + w > fine) return false;
        zone.push_back({{x, 0, x + w, Hf}, az, idx, std::move(t)});
        x += w;
        return true;
    };
    aSinistra(34 * d, A_LOGO, 0, L"");
    aSinistra(v.larghezza(g->appNome, fGrassetto) + 2 * pad + 2 * d, A_APP, 0, g->appNome);
    bool ok = true;
    if (s.barraMenuApp) for (size_t i = 0; i < g->titoli.size() && ok; i++)
        ok = aSinistra(v.larghezza(g->titoli[i].testo, fVoce) + 2 * pad, A_MENU, (int)i, g->titoli[i].testo);
    if (ok && g->appEsplora) { const std::wstring t = testi::t(L"Vai", L"Go"); ok = aSinistra(v.larghezza(t, fVoce) + 2 * pad, A_VAI, 0, t); }
    if (ok) { const std::wstring t = testi::t(L"Finestra", L"Window"); aSinistra(v.larghezza(t, fVoce) + 2 * pad, A_FINESTRA, 0, t); }
    for (auto& z : destra) zone.push_back(std::move(z));
    if (sopra >= (int)zone.size()) sopra = -1;
}

inline void Barra::linea(float x1, float y1, float x2, float y2, float sp) { v.rt->DrawLine({x1, y1}, {x2, y2}, v.pen, sp, nullptr); }

inline void Barra::arco(float cx, float cy, float r, float a0, float a1, float sp) {
    ID2D1PathGeometry* pg = nullptr;
    if (FAILED(v.f2d->CreatePathGeometry(&pg)) || !pg) return;
    ID2D1GeometrySink* sk = nullptr;
    if (SUCCEEDED(pg->Open(&sk)) && sk) {
        const float r0 = a0 * 3.14159265f / 180, r1 = a1 * 3.14159265f / 180;
        sk->BeginFigure({cx + r * std::cos(r0), cy + r * std::sin(r0)}, D2D1_FIGURE_BEGIN_HOLLOW);
        sk->AddArc(D2D1::ArcSegment({cx + r * std::cos(r1), cy + r * std::sin(r1)}, {r, r}, 0, D2D1_SWEEP_DIRECTION_CLOCKWISE,
                                    (a1 - a0) > 180 ? D2D1_ARC_SIZE_LARGE : D2D1_ARC_SIZE_SMALL));
        sk->EndFigure(D2D1_FIGURE_END_OPEN);
        sk->Close(); sk->Release();
        ID2D1StrokeStyle* st = nullptr;
        D2D1_STROKE_STYLE_PROPERTIES p = D2D1::StrokeStyleProperties(D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND);
        v.f2d->CreateStrokeStyle(p, nullptr, 0, &st);
        v.rt->DrawGeometry(pg, v.pen, sp, st);
        if (st) st->Release();
    }
    pg->Release();
}

// il simbolo di MachoLike: una "M" piena dentro una goccia arrotondata
inline void Barra::simboloLogo(float cx, float cy) {
    const float d = v.dpi;
    // il logo vero (vetro lucido, risorsa 300); se manca, la "M" disegnata qui sotto
    if (g->versioneLogo != logo::versione()) { g->caricaLogo(GetModuleHandleW(nullptr)); for (auto& b : g->barre) if (b->logo) { b->logo->Release(); b->logo = nullptr; } }
    if (giroIcone != v.giroRt) { liberaIcone(); giroIcone = v.giroRt; }
    if (!logo && g->logoWic) v.rt->CreateBitmapFromWicBitmap(g->logoWic, nullptr, &logo);
    if (logo) {
        const float l = 9.5f * d;
        bitmap(logo, {cx - l, cy - l, cx + l, cy + l});
        return;
    }
    v.pen->SetColor(ink());
    v.rt->FillRoundedRectangle({{cx - 8 * d, cy - 8 * d, cx + 8 * d, cy + 8 * d}, 4.5f * d, 4.5f * d}, v.pen);
    v.pen->SetColor(v.scuro ? D2D1::ColorF(0.12f, 0.12f, 0.14f, 1) : D2D1::ColorF(1, 1, 1, 1));
    const float sp = 1.9f * d;
    ID2D1StrokeStyle* st = nullptr;
    v.f2d->CreateStrokeStyle(D2D1::StrokeStyleProperties(D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND, D2D1_LINE_JOIN_ROUND), nullptr, 0, &st);
    const D2D1_POINT_2F p[5] = {{cx - 4.3f * d, cy + 4 * d}, {cx - 4.3f * d, cy - 3.8f * d}, {cx, cy + 1.2f * d}, {cx + 4.3f * d, cy - 3.8f * d}, {cx + 4.3f * d, cy + 4 * d}};
    for (int i = 0; i < 4; i++) v.rt->DrawLine(p[i], p[i + 1], v.pen, sp, st);
    if (st) st->Release();
}

inline void Barra::simboloWifi(float cx, float cy, bool acceso) {
    const float d = v.dpi, sp = 1.8f * d, by = cy + 5.5f * d;
    v.pen->SetColor(ink(acceso ? 1 : 0.3f));
    for (int i = 1; i <= 3; i++) arco(cx, by, (3.6f * i) * d, 225, 315, sp);
    v.rt->FillEllipse({{cx, by - 0.2f * d}, 1.5f * d, 1.5f * d}, v.pen);
    if (!acceso) { v.pen->SetColor(ink()); linea(cx - 6 * d, cy + 5 * d, cx + 6 * d, cy - 6 * d, 1.6f * d); }
}

inline void Barra::simboloCavo(float cx, float cy) {
    const float d = v.dpi, sp = 1.6f * d;
    v.pen->SetColor(ink());
    v.rt->DrawRoundedRectangle({{cx - 6 * d, cy - 4 * d, cx + 6 * d, cy + 3 * d}, 1.5f * d, 1.5f * d}, v.pen, sp);
    linea(cx - 2.5f * d, cy + 3 * d, cx - 2.5f * d, cy + 6 * d, sp); linea(cx + 2.5f * d, cy + 3 * d, cx + 2.5f * d, cy + 6 * d, sp);
    for (int i = -1; i <= 1; i++) linea(cx + i * 2.8f * d, cy - 1.5f * d, cx + i * 2.8f * d, cy + 0.5f * d, 1.2f * d);
}

inline void Barra::simboloVolume(float cx, float cy, float livello, bool muto) {
    const float d = v.dpi;
    v.pen->SetColor(ink());
    // cassa: rettangolo + tromba
    ID2D1PathGeometry* pg = nullptr;
    if (SUCCEEDED(v.f2d->CreatePathGeometry(&pg)) && pg) {
        ID2D1GeometrySink* sk = nullptr;
        if (SUCCEEDED(pg->Open(&sk)) && sk) {
            const float x0 = cx - 7 * d;
            sk->BeginFigure({x0, cy - 2.5f * d}, D2D1_FIGURE_BEGIN_FILLED);
            const D2D1_POINT_2F pts[] = {{x0 + 3 * d, cy - 2.5f * d}, {x0 + 7 * d, cy - 6 * d}, {x0 + 7 * d, cy + 6 * d}, {x0 + 3 * d, cy + 2.5f * d}, {x0, cy + 2.5f * d}};
            sk->AddLines(pts, 5);
            sk->EndFigure(D2D1_FIGURE_END_CLOSED);
            sk->Close(); sk->Release();
            v.rt->FillGeometry(pg, v.pen);
        }
        pg->Release();
    }
    const float sp = 1.5f * d, ox = cx + 1 * d;
    if (muto || livello <= 0.001f) {
        linea(ox + 2 * d, cy - 3 * d, ox + 7 * d, cy + 3 * d, sp); linea(ox + 7 * d, cy - 3 * d, ox + 2 * d, cy + 3 * d, sp);
        return;
    }
    const int onde = livello < 0.34f ? 1 : livello < 0.67f ? 2 : 3;
    for (int i = 1; i <= 3; i++) { v.pen->SetColor(ink(i <= onde ? 1 : 0.28f)); arco(ox, cy, 2.6f * i * d, -45, 45, sp); }
}

inline void Barra::simboloBatteria(float cx, float cy, int pct, bool carica) {
    const float d = v.dpi, w = 23 * d, h = 11.5f * d, l = cx - w / 2, t = cy - h / 2;
    v.pen->SetColor(ink(0.5f));
    v.rt->DrawRoundedRectangle({{l, t, l + w, t + h}, 3.2f * d, 3.2f * d}, v.pen, 1.1f * d);
    v.rt->FillRoundedRectangle({{l + w + 1.2f * d, cy - 2 * d, l + w + 2.6f * d, cy + 2 * d}, 0.8f * d, 0.8f * d}, v.pen);
    const float k = std::clamp(pct / 100.0f, 0.04f, 1.0f);
    const bool bassa = pct <= 20 && !carica;
    v.pen->SetColor(bassa ? D2D1::ColorF(1.0f, 0.23f, 0.19f, 1) : carica ? D2D1::ColorF(0.2f, 0.78f, 0.35f, 1) : ink());
    v.rt->FillRoundedRectangle({{l + 2 * d, t + 2 * d, l + 2 * d + (w - 4 * d) * k, t + h - 2 * d}, 1.6f * d, 1.6f * d}, v.pen);
    if (carica) {   // fulmine
        ID2D1PathGeometry* pg = nullptr;
        if (SUCCEEDED(v.f2d->CreatePathGeometry(&pg)) && pg) {
            ID2D1GeometrySink* sk = nullptr;
            if (SUCCEEDED(pg->Open(&sk)) && sk) {
                sk->BeginFigure({cx + 1.5f * d, cy - 5.5f * d}, D2D1_FIGURE_BEGIN_FILLED);
                const D2D1_POINT_2F pts[] = {{cx - 3.5f * d, cy + 0.8f * d}, {cx - 0.2f * d, cy + 0.8f * d}, {cx - 1.5f * d, cy + 5.5f * d},
                                             {cx + 3.5f * d, cy - 0.8f * d}, {cx + 0.2f * d, cy - 0.8f * d}};
                sk->AddLines(pts, 5);
                sk->EndFigure(D2D1_FIGURE_END_CLOSED);
                sk->Close(); sk->Release();
                v.pen->SetColor(v.scuro ? D2D1::ColorF(1, 1, 1, 1) : D2D1::ColorF(0.1f, 0.1f, 0.1f, 1));
                v.rt->FillGeometry(pg, v.pen);
            }
            pg->Release();
        }
    }
}

inline void Barra::simboloRicerca(float cx, float cy) {
    const float d = v.dpi;
    v.pen->SetColor(ink());
    v.rt->DrawEllipse({{cx - 1.2f * d, cy - 1.2f * d}, 4.8f * d, 4.8f * d}, v.pen, 1.7f * d);
    linea(cx + 2.4f * d, cy + 2.4f * d, cx + 6 * d, cy + 6 * d, 2 * d);
}

// centro di controllo: due interruttori uno sopra l'altro (come quello del Mac)
inline void Barra::simboloCentro(float cx, float cy) {
    const float d = v.dpi, w = 15 * d, h = 6.4f * d, l = cx - w / 2;
    v.pen->SetColor(ink());
    for (int i = 0; i < 2; i++) {
        const float t = cy - 7.4f * d + i * 8.4f * d;
        v.rt->DrawRoundedRectangle({{l, t, l + w, t + h}, h / 2, h / 2}, v.pen, 1.3f * d);
        const float kx = i == 0 ? l + h / 2 : l + w - h / 2;
        v.rt->FillEllipse({{kx, t + h / 2}, h / 2 - 0.2f * d, h / 2 - 0.2f * d}, v.pen);
    }
}

inline void Barra::simboloAltre(float cx, float cy) {
    const float d = v.dpi, sp = 1.6f * d;
    v.pen->SetColor(ink(0.85f));
    for (int i = 0; i < 2; i++) { const float o = (i * 4.5f - 2.5f) * d; linea(cx + o - 2 * d, cy - 4 * d, cx + o + 2 * d, cy, sp); linea(cx + o + 2 * d, cy, cx + o - 2 * d, cy + 4 * d, sp); }
}

inline void Barra::disegna() {
    if (!v.rt || !visibile) return;
    if (zone.empty()) disponi();
    const auto& s = impostazioni::valori();
    const float d = v.dpi, Hf = (float)H;
    v.rt->BeginDraw();
    v.rt->SetTransform(D2D1::Matrix3x2F::Identity());
    v.rt->Clear(D2D1::ColorF(0, 0, 0, 0));
    // fondo: Vetro (sfocatura e tinta nel compositor, qui niente), Pieno (tinta piena), Gradiente (due colori sul vetro)
    const float op = s.barraOpacita / 100.0f;
    const D2D1_COLOR_F c1 = coloreDa(s.barraColore1, v.scuro, 1), c2 = coloreDa(s.barraColore2, v.scuro, 2);
    const float Wf = (float)v.W;
    if (s.barraStile == 1 || !vetroOk) {
        v.pen->SetColor({c1.r, c1.g, c1.b, s.barraStile == 1 ? std::max(op, 0.35f) : op});
        v.rt->FillRectangle({0, 0, Wf, Hf}, v.pen);
    } else if (s.barraStile == 2) {
        D2D1_GRADIENT_STOP st[2] = {{0, {c1.r, c1.g, c1.b, op}}, {1, {c2.r, c2.g, c2.b, op}}};
        ID2D1GradientStopCollection* sc = nullptr; ID2D1LinearGradientBrush* gb = nullptr;
        if (SUCCEEDED(v.rt->CreateGradientStopCollection(st, 2, &sc)) && SUCCEEDED(v.rt->CreateLinearGradientBrush({{0, 0}, {Wf, 0}}, sc, &gb))) {
            v.rt->FillRectangle({0, 0, Wf, Hf}, gb); gb->Release();
        }
        if (sc) sc->Release();
    }
    // lucido: un riflesso chiaro che sfuma dall'alto, e una linea sottile sul bordo in basso
    {
        const float lu = s.lucido / 70.0f * impostazioni::materiale().lucido;   // (70% = il riflesso di base)
        D2D1_GRADIENT_STOP st[2] = {{0, D2D1::ColorF(1, 1, 1, std::min(0.5f, (v.scuro ? 0.10f : 0.24f) * lu))}, {1, D2D1::ColorF(1, 1, 1, 0)}};
        ID2D1GradientStopCollection* sc = nullptr; ID2D1LinearGradientBrush* gb = nullptr;
        if (SUCCEEDED(v.rt->CreateGradientStopCollection(st, 2, &sc)) && SUCCEEDED(v.rt->CreateLinearGradientBrush({{0, 0}, {0, Hf * 0.6f}}, sc, &gb))) {
            v.rt->FillRectangle({0, 0, Wf, Hf * 0.6f}, gb); gb->Release();
        }
        if (sc) sc->Release();
        v.pen->SetColor(v.scuro ? D2D1::ColorF(1, 1, 1, 0.10f) : D2D1::ColorF(0, 0, 0, 0.08f));
        v.rt->FillRectangle({0, Hf - 1, Wf, Hf}, v.pen);
    }
    const bool ombra = s.barraStile != 1 && op < 0.25f;   // vetro molto chiaro: un'ombra leggera tiene leggibile il testo
    auto scrivi = [&](const std::wstring& t, IDWriteTextFormat* f, D2D1_RECT_F r, D2D1_COLOR_F c) {
        if (ombra) v.testo(t, f, {r.left, r.top + 1 * d, r.right, r.bottom + 1 * d}, v.scuro ? D2D1::ColorF(0, 0, 0, 0.55f) : D2D1::ColorF(1, 1, 1, 0.6f));
        v.testo(t, f, r, c);
    };
    for (int i = 0; i < (int)zone.size(); i++) {
        const Zona& z = zone[i];
        // evidenziata col mouse o con il suo menu aperto: pillola arrotondata, come sul Mac
        if (i == sopra || i == aperta) {
            v.pen->SetColor(ink(i == aperta ? (v.scuro ? 0.24f : 0.16f) : (v.scuro ? 0.14f : 0.09f)));
            v.rt->FillRoundedRectangle({{z.r.left + 1 * d, 3 * d, z.r.right - 1 * d, Hf - 3 * d}, 5 * d, 5 * d}, v.pen);
        }
        const float cx = (z.r.left + z.r.right) / 2, cy = Hf / 2;
        switch (z.azione) {
            case A_LOGO: simboloLogo(cx, cy); break;
            case A_APP: scrivi(z.testo, fGrassetto, {z.r.left + 9 * d, 0, z.r.right, Hf}, ink()); break;
            case A_MENU: case A_VAI: case A_FINESTRA: scrivi(z.testo, fVoce, {z.r.left + 9 * d, 0, z.r.right, Hf}, ink()); break;
            case A_ORA: scrivi(z.testo, fVoce, {z.r.left + 9 * d, 0, z.r.right, Hf}, ink()); break;
            case A_CENTRO: simboloCentro(cx, cy); break;
            case A_RICERCA: simboloRicerca(cx, cy); break;
            case A_VOLUME: simboloVolume(cx, cy, g->volume, g->muto); break;
            case A_RETE: if (g->dati.rete == 2) simboloCavo(cx, cy); else simboloWifi(cx, cy, g->dati.rete == 1); break;
            case A_BATTERIA: {
                if (!z.testo.empty()) v.testo(z.testo, fPiccolo, {z.r.left, 0, z.r.right - 36 * d, Hf}, ink(0.9f));
                simboloBatteria(z.r.right - 19 * d, cy, g->dati.batteria, g->dati.carica);
                break;
            }
            case A_TRAY: {
                if (z.indice < (int)g->dati.tray.size())
                    if (ID2D1Bitmap* b = icona(g->dati.tray[z.indice].exe)) {
                        const float l = 8.5f * d;
                        bitmap(b, {cx - l, cy - l, cx + l, cy + l});
                        break;
                    }
                v.pen->SetColor(ink(0.5f));   // icona non ancora pronta: un segnaposto
                v.rt->FillEllipse({{cx, cy}, 3 * d, 3 * d}, v.pen);
                break;
            }
            case A_ALTRE: simboloAltre(cx, cy); break;
        }
    }
    v.finisci();
}

inline void Barra::azione(int i) {
    if (i < 0 || i >= (int)zone.size()) return;
    const Zona z = zone[i];
    RECT wr{}; GetWindowRect(v.fin, &wr);
    const POINT pt{wr.left + (LONG)std::lround(z.r.left), wr.top + H};   // i menu scendono dal bordo sinistro della voce
    // ancora per i pannelli di FluidWin: la voce cliccata, sullo schermo
    const RECT ancora{wr.left + (LONG)z.r.left, wr.top, wr.left + (LONG)z.r.right, wr.top + H};
    const bool pannello = z.azione == A_ALTRE || z.azione == A_RETE || z.azione == A_VOLUME || z.azione == A_CENTRO || z.azione == A_ORA;
    if (!pannello && g->chiudiPannelli) g->chiudiPannelli();
    auto conMenu = [&](auto f) { aperta = i; disegna(); g->menuAperto = true; f(); g->menuAperto = false; aperta = -1; sopra = -1; g->ridisegnaTutte(); };
    switch (z.azione) {
        case A_LOGO: conMenu([&] { g->menuLogo(*this, pt); }); break;
        case A_APP: conMenu([&] { g->menuApp(*this, pt); }); break;
        case A_MENU: if (z.indice < (int)g->titoli.size()) { const int pos = g->titoli[z.indice].pos; conMenu([&] { g->menuDellApp(*this, pos, pt); }); } break;
        case A_VAI: conMenu([&] { g->menuVai(*this, pt); }); break;
        case A_FINESTRA: conMenu([&] { g->menuFinestra(*this, pt); }); break;
        case A_BATTERIA: conMenu([&] { g->menuBatteria(*this, pt); }); break;
        case A_TRAY: if (z.indice < (int)g->dati.tray.size() && g->apriTray) { const TrayApp a = g->dati.tray[z.indice]; g->apriTray(a); } break;
        case A_ALTRE: if (g->apriPannello) g->apriPannello(2, ancora); break;
        case A_RETE: if (g->apriPannello) g->apriPannello(3, ancora); break;
        case A_VOLUME: if (g->apriPannello) g->apriPannello(4, ancora); break;
        case A_CENTRO: if (g->apriPannello) g->apriPannello(0, ancora); break;
        case A_ORA: if (g->apriPannello) g->apriPannello(1, ancora); break;
        case A_RICERCA: if (g->apriRicerca) g->apriRicerca(); break;
    }
}

inline void Barra::tastoDestro(int i, POINT pt) {
    RECT wr{}; GetWindowRect(v.fin, &wr);
    if (i >= 0 && zone[i].azione == A_TRAY) {
        const int idx = zone[i].indice;
        POINT p{wr.left + (LONG)zone[i].r.left, wr.top + H};
        aperta = i; disegna(); g->menuAperto = true;
        g->menuTray(*this, idx, p);
        g->menuAperto = false; aperta = -1; sopra = -1; disegna();
        return;
    }
    g->menuAperto = true;
    g->menuBarra(*this, pt);
    g->menuAperto = false;
}

inline bool Barra::messaggio(HWND h, UINT m, WPARAM w, LPARAM l, LRESULT& r) {
    switch (m) {
        case WM_MOUSEACTIVATE: r = MA_NOACTIVATE; return true;
        // la barra non si trascina, non si ridimensiona e non si riduce a icona (ne' dall'utente ne' da altri programmi)
        case WM_NCHITTEST: r = HTCLIENT; return true;
        case WM_SYSCOMMAND: {
            const UINT c = (UINT)(w & 0xFFF0);
            if (c == SC_MINIMIZE || c == SC_MAXIMIZE || c == SC_MOVE || c == SC_SIZE || c == SC_RESTORE) { r = 0; return true; }
            return false;
        }
        case WM_WINDOWPOSCHANGING: {
            WINDOWPOS* p = (WINDOWPOS*)l;
            if (!IsRectEmpty(&voluto)) {
                if (!(p->flags & SWP_NOMOVE)) { p->x = voluto.left; p->y = voluto.top; }
                if (!(p->flags & SWP_NOSIZE)) { p->cx = voluto.right - voluto.left; p->cy = voluto.bottom - voluto.top; }
            }
            return false;
        }
        case WM_MOUSEMOVE: {
            if (!tracciato) {
                TRACKMOUSEEVENT t{sizeof(t), TME_LEAVE, h, 0}; TrackMouseEvent(&t); tracciato = true;
                g->rileggiApp();   // (un menu dell'app nato dopo l'evento di primo piano: lo si vede appena si arriva qui)
            }
            const int z = zonaIn((float)GET_X_LPARAM(l), (float)GET_Y_LPARAM(l));
            if (z != sopra) { sopra = z; disegna(); }
            return true;
        }
        case WM_MOUSELEAVE: tracciato = false; if (sopra != -1) { sopra = -1; disegna(); } return true;
        case WM_LBUTTONDOWN: azione(zonaIn((float)GET_X_LPARAM(l), (float)GET_Y_LPARAM(l))); return true;
        case WM_RBUTTONUP: { POINT p{GET_X_LPARAM(l), GET_Y_LPARAM(l)}; ClientToScreen(h, &p); tastoDestro(zonaIn((float)GET_X_LPARAM(l), (float)GET_Y_LPARAM(l)), p); return true; }
        case WM_PAINT: disegna(); return true;
        case WM_DPICHANGED: posiziona(); disponi(); disegna(); return true;
        case WM_CLOSE: return true;   // (la barra si chiude solo con MachoLike)
        case WM_B_APPBAR:
            if (w == ABN_POSCHANGED && appbarOk) aggiornaAppbar();
            else if (w == ABN_FULLSCREENAPP) g->controllaSchermoIntero();
            return true;
        case WM_TIMER:
            if (w == 7) { KillTimer(h, 7); adattaAlLavoro(); return true; }
            if (w == 1) {   // battito: la barra a scomparsa scende o risale con una molla
                const double meta = fuoriAuto ? 0.0 : -(double)H;
                const double dt = 1.0 / 60.0;
                yAutoVel += ((meta - yAuto) * 260.0 - yAutoVel * 30.0) * dt;
                yAuto += yAutoVel * dt;
                if (std::abs(meta - yAuto) < 0.5 && std::abs(yAutoVel) < 5) { yAuto = meta; yAutoVel = 0; vetro::fermaBattito(v.fin, 1); }
                voluto.top = schermo.top + (int)std::lround(yAuto); voluto.bottom = voluto.top + H;
                v.sposta(schermo.left, voluto.top);
                if (vetroH && IsWindowVisible(vetroH)) SetWindowPos(vetroH, nullptr, schermo.left, voluto.top, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
                return true;
            }
            return false;
    }
    return false;
}

}  // namespace barra
