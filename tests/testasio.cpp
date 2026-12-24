// Zwei nachgebaute ASIO-Treiber in einer DLL, nur fuer den automatischen Test auf Windows.
// Jeder hat seinen eigenen Takt. Was Treiber 1 ausgibt, "hoeren" beide an ihren Eingaengen.
#include <windows.h>
#include <atomic>
#include <cmath>
#include <vector>
#include <cstring>
#include "../asiosdk/common/asiosys.h"
#include "../asiosdk/common/asio.h"
#include "../asiosdk/common/iasiodrv.h"
#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "winmm.lib")

// {8E1B6A10-3C55-4C57-9A5E-0D7A11D50001} / ...0002
static const CLSID ids[2] = { { 0x8e1b6a10, 0x3c55, 0x4c57, { 0x9a, 0x5e, 0x0d, 0x7a, 0x11, 0xd5, 0x00, 0x01 } },
                              { 0x8e1b6a10, 0x3c55, 0x4c57, { 0x9a, 0x5e, 0x0d, 0x7a, 0x11, 0xd5, 0x00, 0x02 } } };

static double jetzt() { LARGE_INTEGER f, c; QueryPerformanceFrequency (&f); QueryPerformanceCounter (&c); return (double) c.QuadPart / (double) f.QuadPart; }

static constexpr int kRaum = 1 << 20;
static std::vector<float> raum ((size_t) kRaum, 0.0f);
static std::atomic<double> raumT0 { 0.0 }, raumFs { 48000.0 };
static float hoere (double t)
{
    const double p = (t - raumT0.load()) * raumFs.load(); if (p < 1.0) return 0.0f;
    const long long i = (long long) p; const float f = (float) (p - (double) i);
    return raum[(size_t) (i & (kRaum - 1))] * (1.0f - f) + raum[(size_t) ((i + 1) & (kRaum - 1))] * f;
}

class Treiber : public IASIO
{
public:
    explicit Treiber (int n) : nr (n) {}
    virtual ~Treiber() { stop(); }
    HRESULT STDMETHODCALLTYPE QueryInterface (REFIID riid, void** o) override { if (riid == ids[nr] || riid == IID_IUnknown) { *o = this; AddRef(); return S_OK; } *o = nullptr; return E_NOINTERFACE; }
    ULONG STDMETHODCALLTYPE AddRef() override { return (ULONG) ++refs; }
    ULONG STDMETHODCALLTYPE Release() override { const long r = --refs; if (r == 0) delete this; return (ULONG) r; }

    ASIOBool init (void*) override { return ASIOTrue; }
    void getDriverName (char* n) override { strcpy_s (n, 32, nr == 0 ? "DTM Test 1" : "DTM Test 2"); }
    long getDriverVersion() override { return 1; }
    void getErrorMessage (char* s) override { strcpy_s (s, 32, "kein Fehler"); }
    ASIOError start() override
    {
        if (cb == nullptr) return ASE_NotPresent;
        stop(); ende = false; th = CreateThread (nullptr, 0, [] (LPVOID p) -> DWORD { ((Treiber*) p)->schleife(); return 0; }, this, 0, nullptr);
        SetThreadPriority (th, THREAD_PRIORITY_TIME_CRITICAL); return ASE_OK;
    }
    ASIOError stop() override { ende = true; if (th) { WaitForSingleObject (th, 1000); CloseHandle (th); th = nullptr; } return ASE_OK; }
    ASIOError getChannels (long* i, long* o) override { *i = 2; *o = 2; return ASE_OK; }
    ASIOError getLatencies (long* i, long* o) override { *i = block + 60; *o = block + 80; return ASE_OK; }
    ASIOError getBufferSize (long* mn, long* mx, long* pr, long* g) override { *mn = 64; *mx = 1024; *pr = 128; *g = -1; return ASE_OK; }
    ASIOError canSampleRate (ASIOSampleRate r) override { return r == 44100.0 || r == 48000.0 ? ASE_OK : ASE_NoClock; }
    ASIOError getSampleRate (ASIOSampleRate* r) override { *r = rate; return ASE_OK; }
    ASIOError setSampleRate (ASIOSampleRate r) override { if (canSampleRate (r) != ASE_OK) return ASE_NoClock; rate = r; return ASE_OK; }
    ASIOError getClockSources (ASIOClockSource* c, long* n) override { memset (c, 0, sizeof (*c)); c->associatedChannel = c->associatedGroup = -1; c->isCurrentSource = ASIOTrue; strcpy_s (c->name, 32, "Intern"); *n = 1; return ASE_OK; }
    ASIOError setClockSource (long) override { return ASE_OK; }
    ASIOError getSamplePosition (ASIOSamples* s, ASIOTimeStamp* t) override { memset (s, 0, sizeof (*s)); memset (t, 0, sizeof (*t)); return ASE_OK; }
    ASIOError getChannelInfo (ASIOChannelInfo* i) override { i->isActive = ASIOTrue; i->channelGroup = 0; i->type = nr == 0 ? ASIOSTInt32LSB : ASIOSTInt24LSB; sprintf_s (i->name, 32, "%s %ld", i->isInput ? "Eingang" : "Ausgang", i->channel + 1); return ASE_OK; }
    ASIOError createBuffers (ASIOBufferInfo* b, long n, long size, ASIOCallbacks* c) override
    {
        disposeBuffers(); block = size; mem.assign ((size_t) n, std::vector<char> ((size_t) size * 8, 0));
        for (long k = 0; k < n; ++k) { b[k].buffers[0] = mem[(size_t) k].data(); b[k].buffers[1] = mem[(size_t) k].data() + size * 4; info.push_back (b[k]); }
        cb = c; return ASE_OK;
    }
    ASIOError disposeBuffers() override { stop(); cb = nullptr; info.clear(); mem.clear(); return ASE_OK; }
    ASIOError controlPanel() override { return ASE_NotPresent; }
    ASIOError future (long, void*) override { return ASE_NotPresent; }
    ASIOError outputReady() override { return ASE_NotPresent; }

private:
    void schleife()
    {
        timeBeginPeriod (1);
        const double fs = rate * (nr == 0 ? 1.0 : 1.0 + 90e-6), t0 = jetzt();
        if (nr == 0) { raumFs = fs; raumT0 = t0 + (block + 80) / fs; }
        for (long long k = 0; ! ende; ++k)
        {
            const double tcb = t0 + (double) ((k + 1) * block) / fs;
            while (jetzt() < tcb && ! ende) { if (tcb - jetzt() > 0.0025) Sleep (1); else YieldProcessor(); }
            const int half = (int) (k & 1);
            for (auto& b : info) if (b.isInput) for (long i = 0; i < block; ++i) schreib (b.buffers[half], i, hoere (tcb + (double) (i - (block + 60)) / fs));
            if (cb != nullptr) cb->bufferSwitch (half, ASIOTrue);
            if (nr == 0) for (auto& b : info) if (! b.isInput && b.channelNum == 0) for (long i = 0; i < block; ++i) raum[(size_t) (((k + 1) * block + i) & (kRaum - 1))] = lies (b.buffers[half], i);
        }
        timeEndPeriod (1);
    }
    void schreib (void* p, long i, float v) const
    {
        if (nr == 0) ((int*) p)[i] = (int) (v * 2147483000.0);
        else { const int x = (int) (v * 8388000.0f); auto* c = (unsigned char*) p + i * 3; c[0] = (unsigned char) x; c[1] = (unsigned char) (x >> 8); c[2] = (unsigned char) (x >> 16); }
    }
    float lies (void* p, long i) const { return (float) (((int*) p)[i] / 2147483648.0); }

    const int nr; std::atomic<long> refs { 0 }; double rate = 48000.0; long block = 128;
    ASIOCallbacks* cb = nullptr; std::vector<ASIOBufferInfo> info; std::vector<std::vector<char>> mem; HANDLE th = nullptr; std::atomic<bool> ende { false };
};

struct Fabrik : IClassFactory
{
    int nr = 0;
    HRESULT STDMETHODCALLTYPE QueryInterface (REFIID r, void** o) override { if (r == IID_IClassFactory || r == IID_IUnknown) { *o = this; return S_OK; } *o = nullptr; return E_NOINTERFACE; }
    ULONG STDMETHODCALLTYPE AddRef() override { return 2; }
    ULONG STDMETHODCALLTYPE Release() override { return 1; }
    HRESULT STDMETHODCALLTYPE CreateInstance (IUnknown* outer, REFIID r, void** o) override { if (outer) return CLASS_E_NOAGGREGATION; auto* t = new Treiber (nr); t->AddRef(); const HRESULT h = t->QueryInterface (r, o); t->Release(); return h; }
    HRESULT STDMETHODCALLTYPE LockServer (BOOL) override { return S_OK; }
};
static Fabrik fabrik[2];

extern "C" HRESULT __stdcall DllGetClassObject (REFCLSID c, REFIID r, void** o)
{
    for (int i = 0; i < 2; ++i) if (c == ids[i]) { fabrik[i].nr = i; return fabrik[i].QueryInterface (r, o); }
    return CLASS_E_CLASSNOTAVAILABLE;
}
extern "C" HRESULT __stdcall DllCanUnloadNow() { return S_FALSE; }
