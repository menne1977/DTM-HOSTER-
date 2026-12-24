#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_audio_devices/juce_audio_devices.h>

using namespace juce;

//==============================================================================
// ClockBridge: verbindet zwei Audio-Geraete mit eigenem Takt.
// Ein Thread schreibt (push), ein anderer liest (pull). Weil zwei Interfaces nie genau
// gleich schnell laufen, wird beim Lesen laufend minimal umgerechnet (Resampling), so dass
// der Abstand zwischen Schreiben und Lesen konstant bleibt - kein Knacksen, kein Auseinanderlaufen.
class ClockBridge
{
public:
    static constexpr int kTaps = 32, kPhases = 512;
    static constexpr int kCap = 1 << 16, kMask = kCap - 1;
    static constexpr double kMaxPull = 0.002;        // hoechstens 0,2 % Geschwindigkeit nachregeln

    // Nicht im Audio-Thread aufrufen
    void prepare (int numChannels, double sourceRate, double destRate, int sourceBlock)
    {
        const SpinLock::ScopedLockType a (pushLock);
        const SpinLock::ScopedLockType b (pullLock);
        channels = jmax (0, numChannels);
        srcRate = sourceRate; dstRate = destRate; srcBlock = jmax (1, sourceBlock);
        ready = channels > 0 && srcRate > 1000.0 && dstRate > 1000.0;
        if (! ready) return;
        ring.setSize (channels, kCap + kTaps, false, true, false);
        ring.clear();
        nominal = srcRate / dstRate;
        buildTable (jmin (1.0, dstRate / srcRate));
        margin = jmax (64, srcBlock / 2);
        written = 0; pubWritten = 0; pubTicks = 0;
        locked = false; underrunAt = 0; integral = 0.0; errFiltered = 0.0; fade = 0.0f;
        dropouts = 0; ppm = 0.0f; lagSamples = 0.0f;
        updateLag();
    }

    void release()
    {
        const SpinLock::ScopedLockType a (pushLock);
        const SpinLock::ScopedLockType b (pullLock);
        ready = false;
        lagSamples = 0.0f;
    }

    // --- Schreib-Thread ---
    void push (const float* const* src, int numCh, int n, int64 ticks)
    {
        const SpinLock::ScopedTryLockType sl (pushLock);
        if (! sl.isLocked() || ! ready || n <= 0 || n > kCap / 4) return;
        const int64 w = written;
        for (int c = 0; c < channels; ++c)
        {
            float* d = ring.getWritePointer (c);
            const float* s = c < numCh ? src[c] : nullptr;
            int pos = (int) (w & kMask), left = n, off = 0;
            while (left > 0)
            {
                const int m = jmin (left, kCap - pos);
                if (s != nullptr) FloatVectorOperations::copy (d + pos, s + off, m);
                else              FloatVectorOperations::clear (d + pos, m);
                if (pos < kTaps)      // Anfang hinter dem Ende spiegeln: Filter liest immer am Stueck
                    for (int i = pos; i < jmin (kTaps, pos + m); ++i) d[kCap + i] = d[i];
                pos = (pos + m) & kMask; off += m; left -= m;
            }
        }
        written = w + n;
        const auto s = seq.load (std::memory_order_relaxed);
        seq.store (s + 1, std::memory_order_relaxed);
        std::atomic_thread_fence (std::memory_order_release);
        pubWritten.store (written, std::memory_order_relaxed);
        pubTicks.store (ticks, std::memory_order_relaxed);
        seq.store (s + 2, std::memory_order_release);
    }

    // --- Lese-Thread --- liefert immer n Samples (Stille, wenn nichts da ist)
    void pull (float* const* dst, int numCh, int n, int64 ticks)
    {
        for (int c = 0; c < numCh; ++c) FloatVectorOperations::clear (dst[c], n);
        const SpinLock::ScopedTryLockType sl (pullLock);
        if (! sl.isLocked() || ! ready || n <= 0) return;

        int64 w = 0, wt = 0;
        readPublished (w, wt);
        const double perSec = (double) Time::getHighResolutionTicksPerSecond();
        const double since = (double) (ticks - wt) / perSec;           // Sekunden seit dem letzten Block
        const double dt = n / dstRate;

        const double blockSec = srcBlock / srcRate;
        const bool dead = w == 0 || since > jmax (0.1, 6.0 * blockSec);
        if (dead)
        {
            if (locked) { locked = false; ++dropouts; }
            return;
        }

        // wo steht das andere Geraet genau jetzt (zwischen zwei Bloecken geschaetzt)
        const double nowEst = (double) w + jmax (0.0, since) * srcRate;
        double step = nominal * (1.0 + jlimit (-kMaxPull, kMaxPull, kp() * errFiltered + integral));

        if (! locked)
        {
            if (since > 1.5 * blockSec) return;                        // erst wieder ansetzen, wenn frische Daten kommen
            if (underrunAt != 0)
            {
                // nur kurz verspaetet: Reserve vergroessern. Laenger weg (Kabel): Reserve lassen, wie sie war
                if ((double) (ticks - underrunAt) / perSec < 0.04)
                    margin = jmin ((int) (srcRate * 0.03), margin + jmax (32, margin / 2));
                underrunAt = 0;
                updateLag();
            }
            const double start = nowEst - lag - n * nominal;
            if (start < kTaps) return;                                // Puffer fuellt sich noch
            readPos = start;
            errFiltered = 0.0; fade = 0.0f; locked = true;
            step = nominal * (1.0 + jlimit (-kMaxPull, kMaxPull, integral));
        }

        // wie viele Samples sind sicher lesbar?
        const double lastNeeded = readPos + (n - 1) * step + kTaps / 2 + 1;
        int usable = n;
        if (lastNeeded >= (double) w)
            usable = jlimit (0, n, (int) std::floor (((double) w - kTaps / 2 - 2 - readPos) / step));
        const bool tooOld = readPos - kTaps < (double) w - (kCap - 8192);
        if (tooOld) usable = 0;

        render (dst, jmin (numCh, channels), n, usable, step);
        readPos += usable * step;

        if (usable < n)
        {
            locked = false;            // Aussetzer: ausgeblendet, setzt beim naechsten Block neu an
            ++dropouts;
            underrunAt = ticks;
            return;
        }

        // Regler: haelt den Abstand konstant, sehr langsam (unhoerbar)
        const double err = (nowEst - readPos) - lag;
        errFiltered += (err - errFiltered) * (dt / (0.7 + dt));
        integral = jlimit (-kMaxPull, kMaxPull, integral + ki() * errFiltered * dt);
        ppm = (float) (1.0e6 * (kp() * errFiltered + integral));
        if (std::abs (errFiltered) > lag + srcRate * 0.02) { locked = false; ++dropouts; }
    }

    // Zusatz-Verzoegerung in Ziel-Samples, die durch die Bruecke entsteht
    float  getLag() const        { return lagSamples.load(); }
    int    getDropouts() const   { return dropouts.load(); }
    float  getPpm() const        { return ppm.load(); }
    bool   isLocked() const      { return locked.load(); }
    double lagErrorSamples() const { return errFiltered; }

private:
    // Regelkreis: Eckfrequenz ca. 0,05 Hz, kritisch gedaempft
    double kp() const { return 2.0 * 0.314 / srcRate; }
    double ki() const { return 0.314 * 0.314 / srcRate; }

    void updateLag()
    {
        lag = srcBlock + margin + kTaps / 2 + 2;
        lagSamples = (float) (lag / nominal);
    }

    void readPublished (int64& w, int64& t) const
    {
        for (int tries = 0; tries < 64; ++tries)
        {
            const auto a = seq.load (std::memory_order_acquire);
            if ((a & 1u) != 0) continue;
            w = pubWritten.load (std::memory_order_relaxed);
            t = pubTicks.load (std::memory_order_relaxed);
            std::atomic_thread_fence (std::memory_order_acquire);
            if (seq.load (std::memory_order_relaxed) == a) return;
        }
        w = 0; t = 0;
    }

    static double bessel (double x)
    {
        double s = 1.0, t = 1.0;
        for (int k = 1; k < 40; ++k) { t *= (x / (2.0 * k)) * (x / (2.0 * k)); s += t; }
        return s;
    }

    void buildTable (double cutoffScale)
    {
        table.assign ((size_t) ((kPhases + 1) * kTaps), 0.0f);
        const double fc = 0.46 * cutoffScale, beta = 6.5;
        for (int p = 0; p <= kPhases; ++p)
        {
            const double frac = (double) p / kPhases;
            double sum = 0.0;
            std::array<double, kTaps> h {};
            for (int k = 0; k < kTaps; ++k)
            {
                const double x = (k - (kTaps / 2 - 1)) - frac;          // Abstand zum Lese-Punkt
                const double r = x / (kTaps / 2);
                const double win = std::abs (r) < 1.0 ? bessel (beta * std::sqrt (1.0 - r * r)) / bessel (beta) : 0.0;
                const double a = MathConstants<double>::twoPi * fc * x;
                h[(size_t) k] = win * (std::abs (x) < 1.0e-9 ? 2.0 * fc : std::sin (a) / (MathConstants<double>::pi * x));
                sum += h[(size_t) k];
            }
            for (int k = 0; k < kTaps; ++k) table[(size_t) (p * kTaps + k)] = (float) (h[(size_t) k] / sum);
        }
    }

    void render (float* const* dst, int numCh, int n, int usable, double step)
    {
        float coef[kTaps];
        const float fadeStep = 1.0f / 128.0f;
        for (int i = 0; i < usable; ++i)
        {
            const double p = readPos + i * step;
            const double fl = std::floor (p);
            const double ph = (p - fl) * kPhases;
            const int pi = jmin (kPhases - 1, (int) ph);
            const float pf = (float) (ph - pi);
            const float* t0 = table.data() + pi * kTaps;
            const float* t1 = t0 + kTaps;
            for (int k = 0; k < kTaps; ++k) coef[k] = t0[k] + pf * (t1[k] - t0[k]);

            const int first = (int) (((int64) fl - (kTaps / 2 - 1)) & kMask);
            if (fade < 1.0f) fade = jmin (1.0f, fade + fadeStep);
            // laeuft der Puffer leer, weich ausblenden statt abreissen
            const float g = usable < n ? fade * (float) (usable - i) / (float) usable : fade;
            for (int c = 0; c < numCh; ++c)
            {
                const float* s = ring.getReadPointer (c) + first;
                float v0 = 0, v1 = 0, v2 = 0, v3 = 0;
                for (int k = 0; k < kTaps; k += 4)
                {
                    v0 += s[k] * coef[k];         v1 += s[k + 1] * coef[k + 1];
                    v2 += s[k + 2] * coef[k + 2]; v3 += s[k + 3] * coef[k + 3];
                }
                dst[c][i] = g * (v0 + v1 + v2 + v3);
            }
        }
    }

    SpinLock pushLock, pullLock;
    bool ready = false;
    int channels = 0, srcBlock = 128, margin = 64;
    double srcRate = 48000.0, dstRate = 48000.0, nominal = 1.0, lag = 0.0;
    AudioBuffer<float> ring;
    std::vector<float> table;

    int64 written = 0;                                   // nur Schreib-Thread
    std::atomic<uint32> seq { 0 };
    std::atomic<int64> pubWritten { 0 }, pubTicks { 0 };

    std::atomic<bool> locked { false };                  // ab hier Lese-Thread
    int64 underrunAt = 0;
    double readPos = 0.0, integral = 0.0, errFiltered = 0.0;
    float fade = 0.0f;
    std::atomic<int> dropouts { 0 };
    std::atomic<float> ppm { 0.0f }, lagSamples { 0.0f };
};

//==============================================================================
// Zweites Interface: zusaetzliche Eingaenge (und auf Wunsch der Master als Kopfhoerer-Ausgang).
// Takt und Haupt-Ausgang bleiben beim Haupt-Interface.
class SecondInterface : private AudioIODeviceCallback
{
public:
    static constexpr int kMaxCh = 8;
    static constexpr int kMaxBlock = 8192;

    SecondInterface() { inBuf.setSize (kMaxCh, kMaxBlock); outBuf.setSize (2, kMaxBlock); inBuf.clear(); outBuf.clear(); }
    ~SecondInterface() override { close(); }

    // --- gewuenschte Einstellung (wird im Setup gespeichert) ---
    String wantType, wantName;
    int  wantBuffer = 0;                 // 0 = wie Haupt-Interface
    bool wantOutput = false;             // Master auch hier ausgeben

    bool isEnabled() const { return wantName.isNotEmpty(); }

    // Geraete-Liste (eigene Instanzen, unabhaengig vom Haupt-Interface)
    AudioDeviceManager types;

    struct Entry { String type, name; };
    Array<Entry> listDevices (const String& mainType, const String& mainIn, const String& mainOut)
    {
        Array<Entry> r;
        for (auto* t : types.getAvailableDeviceTypes())
        {
            t->scanForDevices();
            for (auto& n : t->getDeviceNames (true))
                if (! sameDevice (t->getTypeName(), n, mainType, mainIn) && ! sameDevice (t->getTypeName(), n, mainType, mainOut))
                    r.add ({ t->getTypeName(), n });
        }
        return r;
    }

    static bool sameDevice (const String& typeA, const String& a, const String& typeB, const String& b)
    {
        return typeA == typeB && a == b;
    }

    // Oeffnen (Oberflaechen-Thread). Leerer Text = ok
    String open (double mainRate, int mainBlockSize)
    {
        close();
        if (! isEnabled()) return {};
        AudioIODeviceType* type = nullptr;
        for (auto* t : types.getAvailableDeviceTypes())
            if (t->getTypeName() == wantType) type = t;
        if (type == nullptr) return lastError = "Treiber-Art \"" + wantType + "\" gibt es hier nicht.";
        type->scanForDevices();
        const auto ins = type->getDeviceNames (true);
        if (! ins.contains (wantName)) return lastError = "nicht angeschlossen";

        String outName;
        if (wantOutput) outName = findMatchingOutput (*type, wantName);
        std::unique_ptr<AudioIODevice> d (type->createDevice (outName, wantName));
        if (d == nullptr) return lastError = "kann nicht geoeffnet werden";
        if (d->getLastError().isNotEmpty() && d->getInputChannelNames().isEmpty()) return lastError = d->getLastError();

        dstRate = mainRate;
        mainBlock = mainBlockSize;
        const int nIn = jmin (kMaxCh, d->getInputChannelNames().size());
        if (nIn <= 0) return lastError = "hat keine Eingaenge";
        BigInteger inBits, outBits;
        inBits.setRange (0, nIn, true);
        const int nOut = outName.isNotEmpty() ? jmin (2, d->getOutputChannelNames().size()) : 0;
        if (nOut > 0) outBits.setRange (0, nOut, true);

        const int buf = nearestBuffer (*d, wantBuffer > 0 ? wantBuffer : mainBlockSize);
        String err = d->open (inBits, outBits, mainRate, buf);
        if (err.isNotEmpty() && nOut == 0 && ! type->hasSeparateInputsAndOutputs() && d->getOutputChannelNames().size() >= 2)
        {
            // manche ASIO-Treiber starten nur, wenn auch Ausgaenge offen sind (bleiben still)
            outBits.setRange (0, 2, true);
            err = d->open (inBits, outBits, mainRate, buf);
        }
        if (err.isNotEmpty()) return lastError = err;

        inNames.clear();
        const auto all = d->getInputChannelNames();
        const auto act = d->getActiveInputChannels();
        for (int i = 0; i < all.size() && inNames.size() < kMaxCh; ++i)
            if (act[i]) inNames.add (all[i]);
        numIn = inNames.size();
        outputActive = wantOutput && nOut > 0;
        outputMissing = wantOutput && nOut <= 0;
        lastError.clear();
        callbacks = 0;
        openedAt = Time::getMillisecondCounter();
        device = std::move (d);
        device->start (this);
        return {};
    }

    void close()
    {
        if (device != nullptr)
        {
            device->stop();
            device->close();
            device.reset();
        }
        running = false;
        outputActive = false;
        inBridge.release();
        outBridge.release();
    }

    // ganz abschalten (Eingaenge verschwinden aus der Auswahl)
    void disable()
    {
        close();
        wantName.clear(); wantType.clear(); lastError.clear();
        numIn = 0;
        inNames.clear();
    }

    // Haupt-Interface laeuft jetzt mit anderer Rate (kurz: Bruecken neu rechnen)
    void mainFormatChanged (double newRate, int newBlock)
    {
        mainBlock = newBlock;
        if (approximatelyEqual (newRate, dstRate)) { prepareOutBridge(); return; }
        dstRate = newRate;
        if (srcRate > 0 && running) { inBridge.prepare (numIn, srcRate, dstRate, srcBlock); prepareOutBridge(); }
    }

    // --- Haupt-Audio-Thread ---
    // liefert Zeiger auf die Eingaenge; ausgeschaltet = nullptr, verbunden aber stumm = Stille
    int pullInputs (int n, int64 ticks)
    {
        const int ch = numIn.load();
        if (ch <= 0 || n > kMaxBlock) return 0;
        inBridge.pull (inBuf.getArrayOfWritePointers(), ch, n, ticks);
        return ch;
    }
    const float* inputPointer (int c) const { return c >= 0 && c < numIn.load() ? inBuf.getReadPointer (c) : nullptr; }

    void pushMaster (const float* l, const float* r, int n, int64 ticks)
    {
        if (! outputActive.load() || l == nullptr) return;
        const float* s[2] = { l, r != nullptr ? r : l };
        outBridge.push (s, 2, n, ticks);
    }

    // --- Anzeige / Verwaltung (Oberflaechen-Thread) ---
    bool isOpen() const { return device != nullptr; }
    bool isRunning() const { return running.load() && inBridge.isLocked(); }
    AudioIODevice* getDevice() const { return device.get(); }
    StringArray getInputNames() const { return inNames; }
    double getRate() const { return srcRate; }
    int getBlock() const { return srcBlock; }
    int getDropouts() const { return inBridge.getDropouts() + (outputActive.load() ? outBridge.getDropouts() : 0); }
    float getPpm() const { return inBridge.getPpm(); }
    bool isOutputActive() const { return outputActive.load(); }
    bool isOutputMissing() const { return outputMissing; }
    String lastError;

    // zusaetzliche Verzoegerung gegenueber einem Eingang am Haupt-Interface (in Samples des Haupt-Interfaces)
    double getExtraDelay() const { return inBridge.getLag(); }

    // gesamte Eingangs-Latenz dieses Interfaces (Wandler + Puffer + Bruecke), in Samples des Haupt-Interfaces
    int getTotalInputLatency (int mainBlockSize) const
    {
        if (! running.load() || srcRate <= 0.0) return 0;
        const double conv = jmax (0, devInLatency.load() - srcBlock) * dstRate / srcRate;
        return roundToInt (mainBlockSize + inBridge.getLag() + conv);
    }

    // Kommt seit laengerem nichts mehr an? (Kabel ab, Treiber haengt)
    bool looksDead()
    {
        const auto now = Time::getMillisecondCounter();
        const int c = callbacks.load();
        if (c != lastSeen) { lastSeen = c; lastSeenAt = now; return false; }
        return now - jmax (lastSeenAt, openedAt) > 2500u;
    }

    ClockBridge inBridge, outBridge;

private:
    static String findMatchingOutput (AudioIODeviceType& t, const String& inName)
    {
        const auto outs = t.getDeviceNames (false);
        if (outs.contains (inName)) return inName;
        // Windows-Namen wie "Mikrofon (Neva Uno)" und "Lautsprecher (Neva Uno)"
        const String core = inName.fromLastOccurrenceOf ("(", false, false).upToLastOccurrenceOf (")", false, false).trim();
        if (core.isNotEmpty())
            for (auto& o : outs)
                if (o.fromLastOccurrenceOf ("(", false, false).upToLastOccurrenceOf (")", false, false).trim() == core) return o;
        return {};
    }

    static int nearestBuffer (AudioIODevice& d, int want)
    {
        const auto sizes = d.getAvailableBufferSizes();
        if (sizes.isEmpty()) return want;
        int best = sizes[0];
        for (int s : sizes)
            if (std::abs (s - want) < std::abs (best - want)) best = s;
        return best;
    }

    void prepareOutBridge()
    {
        if (outputActive.load()) outBridge.prepare (2, dstRate, srcRate, jmax (1, mainBlock));
        else                     outBridge.release();
    }

    void audioDeviceAboutToStart (AudioIODevice* d) override
    {
        srcRate = d->getCurrentSampleRate();
        srcBlock = d->getCurrentBufferSizeSamples();
        devInLatency = d->getInputLatencyInSamples();
        inBridge.prepare (numIn, srcRate, dstRate, srcBlock);
        prepareOutBridge();
        running = true;
    }

    void audioDeviceStopped() override { running = false; }
    void audioDeviceError (const String& e) override { ignoreUnused (e); running = false; }

    void audioDeviceIOCallbackWithContext (const float* const* in, int nIn, float* const* out, int nOut, int n,
                                           const AudioIODeviceCallbackContext&) override
    {
        const int64 now = Time::getHighResolutionTicks();
        ScopedNoDenormals noDenormals;
        for (int c = 0; c < nOut; ++c)
            if (out[c] != nullptr) FloatVectorOperations::clear (out[c], n);

        inBridge.push (in, nIn, n, now);

        if (outputActive.load() && nOut > 0 && n <= kMaxBlock)
        {
            outBridge.pull (outBuf.getArrayOfWritePointers(), 2, n, now);
            for (int c = 0; c < jmin (2, nOut); ++c)
                if (out[c] != nullptr) FloatVectorOperations::copy (out[c], outBuf.getReadPointer (c), n);
        }
        ++callbacks;
    }

    std::unique_ptr<AudioIODevice> device;
    StringArray inNames;
    AudioBuffer<float> inBuf, outBuf;
    std::atomic<int> numIn { 0 }, callbacks { 0 }, devInLatency { 0 };
    std::atomic<bool> running { false }, outputActive { false };
    bool outputMissing = false;
    double srcRate = 0.0, dstRate = 48000.0;
    int srcBlock = 0, mainBlock = 128;
    int lastSeen = -1;
    uint32 lastSeenAt = 0, openedAt = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SecondInterface)
};
