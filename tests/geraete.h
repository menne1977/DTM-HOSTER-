#pragma once
// Nachgebaute Audio-Geraete mit eigenem Takt fuer die Tests (laufen in Echtzeit in eigenen Threads)
#include "../Source/Engine.h"
#include <thread>
#include <functional>

static double jetzt() { return Time::highResolutionTicksToSeconds (Time::getHighResolutionTicks()); }

// Ausgang des Haupt-Geraets ueber die absolute Zeit: "Lautsprecher im Raum"
struct Raum
{
    std::vector<float> buf = std::vector<float> (1 << 20, 0.0f);
    std::atomic<double> t0 { 0.0 }; double rate = 48000.0;
    void schreibe (int64 idx, const float* s, int n) { for (int i = 0; i < n; ++i) buf[(size_t) ((idx + i) & ((1 << 20) - 1))] = s[i]; }
    float hoere (double t) const
    {
        const double p = (t - t0.load()) * rate; if (p < 1.0) return 0.0f;
        const int64 i = (int64) p; const float f = (float) (p - (double) i);
        return buf[(size_t) (i & ((1 << 20) - 1))] * (1.0f - f) + buf[(size_t) ((i + 1) & ((1 << 20) - 1))] * f;
    }
};

struct TestGeraet : AudioIODevice
{
    double nominal = 48000.0, ppm = 0.0; int block = 128, latI = 180, latO = 200, nIn = 2, nOut = 2;
    Raum* raum = nullptr; bool sendet = false;                // sendet = Haupt-Geraet, das den Raum beschallt
    std::atomic<bool>* stecker = nullptr;                     // false = Kabel ab
    std::thread th; std::atomic<bool> laeuft { false }; std::atomic<AudioIODeviceCallback*> cb { nullptr }; bool offen = false;
    std::atomic<float> outPeak { 0.0f };

    TestGeraet (const String& n) : AudioIODevice (n, "Test") {}
    ~TestGeraet() override { close(); }
    StringArray getOutputChannelNames() override { StringArray r; for (int i = 0; i < nOut; ++i) r.add ("Out " + String (i + 1)); return r; }
    StringArray getInputChannelNames() override { StringArray r; for (int i = 0; i < nIn; ++i) r.add ("In " + String (i + 1)); return r; }
    Array<double> getAvailableSampleRates() override { return { 44100.0, 48000.0 }; }
    Array<int> getAvailableBufferSizes() override { return { 64, 128, 256 }; }
    int getDefaultBufferSize() override { return 128; }
    String open (const BigInteger& in, const BigInteger& out, double sr, int bs) override
    { if (stecker != nullptr && ! *stecker) return "nicht da"; actI = in; actO = out; if (sr > 0) nominal = sr; if (bs > 0) block = bs; offen = true; return {}; }
    void close() override { stop(); offen = false; }
    bool isOpen() override { return offen; }
    bool isPlaying() override { return cb.load() != nullptr; }
    void start (AudioIODeviceCallback* c) override
    {
        stop(); c->audioDeviceAboutToStart (this); cb = c; laeuft = true;
        th = std::thread ([this] { schleife(); });
    }
    void stop() override { laeuft = false; if (th.joinable()) th.join(); if (auto* c = cb.exchange (nullptr)) c->audioDeviceStopped(); }
    void schleife()
    {
        const double fs = nominal * (1.0 + ppm * 1e-6); const double t0 = jetzt();
        const int ni = jmax (1, nIn), no = nOut;
        std::vector<std::vector<float>> bi ((size_t) ni, std::vector<float> ((size_t) block)), bo ((size_t) jmax (1, no), std::vector<float> ((size_t) block));
        std::vector<const float*> pi; std::vector<float*> po; for (auto& b : bi) pi.push_back (b.data()); for (auto& b : bo) po.push_back (b.data());
        if (sendet && raum) { raum->rate = fs; raum->t0 = t0 + latO / fs; }
        for (int64 k = 0; laeuft; ++k)
        {
            const double tcb = t0 + (double) ((k + 1) * block) / fs;
            while (jetzt() < tcb) { if (tcb - jetzt() > 0.0006) std::this_thread::sleep_for (std::chrono::microseconds (200)); else std::this_thread::yield(); }
            if (stecker != nullptr && ! *stecker) continue;
            for (int i = 0; i < block; ++i)
            { const float v = raum ? raum->hoere (tcb + (double) (i - latI) / fs) : 0.0f; for (auto& b : bi) b[(size_t) i] = v; }
            if (auto* c = cb.load()) c->audioDeviceIOCallbackWithContext (pi.data(), nIn, po.data(), no, block, {});
            if (no > 0) { float m = 0; for (float x : bo[0]) m = jmax (m, std::abs (x)); outPeak = jmax (outPeak.load() * 0.99f, m); }
            if (sendet && raum) raum->schreibe ((k + 1) * block, bo[0].data(), block);
        }
    }
    String getLastError() override { return {}; }
    int getCurrentBufferSizeSamples() override { return block; }
    double getCurrentSampleRate() override { return nominal; }
    int getCurrentBitDepth() override { return 24; }
    BigInteger actI, actO;
    BigInteger getActiveOutputChannels() const override { return actO; }
    BigInteger getActiveInputChannels() const override { return actI; }
    int getOutputLatencyInSamples() override { return latO; }
    int getInputLatencyInSamples() override { return latI; }
};

struct TestTyp : AudioIODeviceType
{
    std::function<AudioIODevice* (const String&)> mach; std::function<StringArray()> liste;
    TestTyp() : AudioIODeviceType ("Test") {}
    void scanForDevices() override {}
    StringArray getDeviceNames (bool) const override { return liste(); }
    int getDefaultDeviceIndex (bool) const override { return 0; }
    int getIndexOfDevice (AudioIODevice* d, bool) const override { return d ? liste().indexOf (d->getName()) : -1; }
    bool hasSeparateInputsAndOutputs() const override { return false; }
    AudioIODevice* createDevice (const String& o, const String& i) override { return mach (o.isNotEmpty() ? o : i); }
};
