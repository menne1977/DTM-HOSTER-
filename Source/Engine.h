#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_audio_devices/juce_audio_devices.h>
#include "SecondInterface.h"

using namespace juce;

static constexpr int kMaxTracks = 10;
static constexpr int kSecondIn = 1000;               // Eingaenge ab hier gehoeren zum zweiten Interface

//==============================================================================
// Eine Spur: Plugin (Instrument oder Effekt), Eingang, Aufnahme, Wiedergabe
static constexpr int kPeakShift = 8;                 // 256 Samples pro Wellenform-Balken
static constexpr int kPeakCap   = 48000 * 1800 / 256 + 64;   // ca. 30 Minuten bei 48 kHz

struct Track
{
    Track() { peaks.assign ((size_t) kPeakCap, 0.0f); }

    // --- Einstellungen (UI-Thread schreibt, Audio-Thread liest) ---
    String name;
    std::atomic<bool>  instrument { false };
    std::atomic<int>   inCh { -1 };          // erster Eingangskanal, -1 = keiner
    std::atomic<bool>  stereoIn { false };
    std::atomic<float> gain { 0.8f };
    std::atomic<bool>  mute { false };
    std::atomic<bool>  arm { false };
    std::atomic<bool>  midiOn { false };
    std::atomic<bool>  solo { false };
    std::atomic<float> pan { 0.0f };               // -1 links ... +1 rechts

    // --- Wellenform (Spitzenwerte pro 256 Samples, absolute Zeitachse) ---
    std::vector<float> peaks;
    std::atomic<int> peakStart { 0 }, peakEnd { 0 };

    // --- Plugin-Ruhe: ohne Signal wird das Plugin nicht gerechnet ---
    std::atomic<bool>  maySleep { true };          // pro Spur abschaltbar (Rechtsklick)
    std::atomic<bool>  editorOpen { false };       // offenes Fenster haelt das Plugin wach
    std::atomic<bool>  asleep { false };
    std::atomic<float> cpuLoad { 0.0f };           // Anteil dieses Plugins an der Block-Zeit (0..1)
    int64 silentSamples = 0;                       // nur Audio-Thread

    // --- Anzeige ---
    std::atomic<float> levelL { 0.0f }, levelR { 0.0f };

    // --- geschuetzt durch lock ---
    SpinLock lock;
    std::unique_ptr<AudioPluginInstance> plugin;
    PluginDescription pluginDesc;
    int pluginChannels = 2;
    AudioBuffer<float> work;

    std::unique_ptr<AudioFormatWriter::ThreadedWriter> wetWriter, dryWriter;
    std::atomic<int64> recStartPos { -1 };
    std::atomic<int> recShift { 0 };               // Latenz-Ausgleich dieser Aufnahme (Samples)

    // BufferingAudioSource besitzt den Datei-Leser selbst (sichere Freigabe-Reihenfolge)
    std::unique_ptr<BufferingAudioSource> takeSource;
    File takeFile, dryFile, recWetFile, prevDryFile;
    std::atomic<bool> punchRec { false };
    AudioBuffer<float> takeWork;
    MidiBuffer midiWork;
    int64 takeStart = 0;
    double takeRate = 0.0;                         // Samplerate der geladenen Aufnahme
    std::atomic<bool> hasTake { false };
    uint32 colourArgb = 0;                 // 0 = Standardfarbe

    // Hilfsfunktionen (nur UI-Thread)
    void clearTake()
    {
        std::unique_ptr<BufferingAudioSource> s;
        {
            const SpinLock::ScopedLockType sl (lock);
            hasTake = false;
            s = std::move (takeSource);
        }
        s.reset();
        const int e = jmin (peakEnd.load(), (int) peaks.size());
        std::fill (peaks.begin(), peaks.begin() + e, 0.0f);
        peakStart = 0; peakEnd = 0;
    }
};

//==============================================================================
// Sagt den Plugins Tempo, Takt, Position und ob gerade abgespielt / aufgenommen wird,
// damit z. B. der DTM Drumcomputer (Schalter "DAW-Sync") gleichzeitig mitstartet.
// Werte werden nur im Audio-Thread vor den Plugins gesetzt.
struct HostPlayHead : public AudioPlayHead
{
    std::atomic<int64> samples { 0 };
    std::atomic<double> rate { 44100.0 }, bpm { 100.0 };
    std::atomic<int> beats { 4 };
    std::atomic<bool> playing { false }, recording { false };

    Optional<PositionInfo> getPosition() const override
    {
        const int64 t = samples.load();
        const double sr = rate.load(), bp = bpm.load();
        const int bpb = beats.load();
        const double q = (double) t / sr * bp / 60.0;      // Viertelnoten ab Liedanfang
        PositionInfo p;
        p.setTimeInSamples (t);
        p.setTimeInSeconds ((double) t / sr);
        p.setBpm (bp);
        p.setTimeSignature (TimeSignature { bpb, 4 });
        p.setPpqPosition (q);
        p.setPpqPositionOfLastBarStart (std::floor (q / bpb) * bpb);
        p.setBarCount ((int64) std::floor (q / bpb));
        // im Vorzaehler (Position < 0) steht der Transport noch
        p.setIsPlaying (playing.load() && t >= 0);
        p.setIsRecording (recording.load() && t >= 0);
        return p;
    }
};

//==============================================================================
class Engine : public AudioIODeviceCallback
{
public:
    Engine()
    {
        for (int i = 0; i < kMaxTracks; ++i)
            tracks.add (new Track());

        formatManager.addDefaultFormats();
        diskThread.startThread (Thread::Priority::normal);
        writerThread.startThread (Thread::Priority::normal);

        tracks[0]->name = "Schlagzeug";
        tracks[0]->instrument = true;
        tracks[0]->midiOn = true;
        tracks[1]->name = "Gitarre";
        tracks[2]->name = "Bass";
        for (int i = 3; i < kMaxTracks; ++i)
            tracks[i]->name = "Spur " + String (i + 1);
    }

    ~Engine() override
    {
        second.close();
        deviceManager.removeAudioCallback (this);
        for (auto* t : tracks)
        {
            t->clearTake();
            std::unique_ptr<AudioPluginInstance> p;
            {
                const SpinLock::ScopedLockType sl (t->lock);
                p = std::move (t->plugin);
            }
        }
        diskThread.stopThread (2000);
        writerThread.stopThread (2000);
    }

    // ------------------------------------------------------------------
    HostPlayHead playHead;                    // muss vor den Spuren stehen (wird nach den Plugins zerstoert)
    OwnedArray<Track> tracks;
    AudioDeviceManager deviceManager;
    SecondInterface second;                   // zweites Interface (optional)
    AudioPluginFormatManager formatManager;
    KnownPluginList knownPlugins;
    MidiMessageCollector midiCollector;

    std::atomic<int>   activeTracks { 4 };
    std::atomic<int64> position { 0 };
    std::atomic<bool>  playing { false };
    std::atomic<bool>  recording { false };
    std::atomic<float> masterGain { 0.9f };
    std::atomic<int>   outCh { 0 };
    std::atomic<float> masterL { 0.0f }, masterR { 0.0f };

    // Punch In / Out (in Samples)
    std::atomic<bool>  punchOn { false };
    std::atomic<int64> punchIn { 0 }, punchOut { 0 };
    std::atomic<float> preRoll { 3.0f };      // Sekunden vor Punch-In

    // Metronom
    std::atomic<bool>  metOn { false };
    std::atomic<float> bpm { 100.0f };
    std::atomic<int>   beatsPerBar { 4 };
    std::atomic<int>   subdiv { 1 };          // 1 = Viertel, 2 = Achtel, 4 = Sechzehntel
    std::atomic<int>   clickType { 0 };       // 0 Klick, 1 Holzblock, 2 Cowbell, 3 Hi-Hat, 4 Piep
    std::atomic<int>   countInBars { 0 };
    std::atomic<int>   clickOutCh { -1 };     // -1 = gleicher Ausgang wie Master
    std::atomic<float> metVol { 0.6f };

    // Oberflaeche (wird mit dem Setup gespeichert)
    int uiTheme = 0;
    String uiCustomTheme;
    bool uiEco = false;

    // Latenz des Haupt-Interfaces (Samples) und verlorene Schreib-Bloecke
    std::atomic<int> latIn { 0 }, latOut { 0 };
    std::atomic<int> diskDrops { 0 };
    std::atomic<int> callbackCount { 0 };          // zaehlt Audio-Bloecke (Lebenszeichen des Interfaces)

    File sessionDir;
    double sampleRate = 44100.0;
    int blockSize = 512;

    //==============================================================================
    // vom Benutzer gewaehltes Interface (bleibt gespeichert, auch wenn es mal fehlt)
    std::unique_ptr<XmlElement> preferredAudio;

    void start (XmlElement* savedAudioState)
    {
        if (savedAudioState != nullptr) preferredAudio = std::make_unique<XmlElement> (*savedAudioState);
        auto err = deviceManager.initialise (32, 32, savedAudioState, true);
        if (err.isNotEmpty())
            DBG ("Audio: " + err);

        deviceManager.addAudioCallback (this);
        refreshMidiInputs();
    }

    void refreshMidiInputs()
    {
        for (auto& d : MidiInput::getAvailableDevices())
        {
            if (! deviceManager.isMidiInputDeviceEnabled (d.identifier))
                deviceManager.setMidiInputDeviceEnabled (d.identifier, true);
            deviceManager.removeMidiInputDeviceCallback (d.identifier, &midiCollector);
            deviceManager.addMidiInputDeviceCallback (d.identifier, &midiCollector);
        }
    }

    //==============================================================================
    void audioDeviceAboutToStart (AudioIODevice* device) override
    {
        sampleRate = device->getCurrentSampleRate();
        blockSize = device->getCurrentBufferSizeSamples();
        const int maxBlock = jmax (blockSize, 4096);   // nur eigene Puffer
        preparedBlock = blockSize;                     // Plugins bekommen die echte Puffergroesse
        latIn = jmax (blockSize, device->getInputLatencyInSamples());
        latOut = jmax (0, device->getOutputLatencyInSamples());
        second.mainFormatChanged (sampleRate, blockSize);

        master.setSize (2, maxBlock);
        liveMidi.ensureSize (8192);
        midiCollector.reset (sampleRate);

        for (auto* t : tracks)
        {
            const SpinLock::ScopedLockType sl (t->lock);
            t->work.setSize (jmax (2, t->pluginChannels), maxBlock, false, true, true);
            t->takeWork.setSize (2, maxBlock, false, true, true);
            t->midiWork.ensureSize (8192);
            if (t->plugin != nullptr)
                t->plugin->prepareToPlay (sampleRate, blockSize);
            if (t->takeSource != nullptr)
                t->takeSource->prepareToPlay (maxBlock, sampleRate);
        }
        deviceRunning = true;
    }

    void audioDeviceStopped() override { deviceRunning = false; }

    void audioDeviceIOCallbackWithContext (const float* const* in, int numIn,
                                           float* const* out, int numOut, int n,
                                           const AudioIODeviceCallbackContext&) override
    {
        ++callbackCount;
        const int64 now = Time::getHighResolutionTicks();
        ScopedNoDenormals noDenormals;    // wichtig auf Intel-CPUs: sehr kleine Zahlen bremsen sonst stark
        for (int c = 0; c < numOut; ++c)
            if (out[c] != nullptr) FloatVectorOperations::clear (out[c], n);

        // Plugins sind auf preparedBlock vorbereitet: groessere Bloecke in Stuecken rechnen
        const int maxN = preparedBlock.load();
        if (maxN <= 0) return;

        // Eingaenge des zweiten Interfaces, auf den Takt des Haupt-Interfaces umgerechnet
        const int numSecond = second.pullInputs (n, now);
        for (int c = 0; c < SecondInterface::kMaxCh; ++c)
            secondIn[c] = c < numSecond ? second.inputPointer (c) : nullptr;

        const float* ci[kMaxIo] = {};
        float* co[kMaxIo] = {};
        const int ni = jmin (numIn, kMaxIo), no = jmin (numOut, kMaxIo);
        for (int off = 0; off < n;)
        {
            for (int c = 0; c < ni; ++c) ci[c] = in[c]  != nullptr ? in[c]  + off : nullptr;
            for (int c = 0; c < no; ++c) co[c] = out[c] != nullptr ? out[c] + off : nullptr;
            int m = jmin (maxN, n - off);
            // Ende des Vorzaehlers: Block genau bei Position 0 teilen, damit die Plugins auf der Eins starten
            const int64 p = position.load();
            if (playing.load() && p < 0 && p + m > 0) m = (int) -p;
            processChunk (ci, ni, co, no, m);
            for (auto& s : secondIn) if (s != nullptr) s += m;
            off += m;
        }
        sendMasterToSecond (out, numOut, n);
    }

    void sendMasterToSecond (float* const* out, int numOut, int n)
    {
        const int oc = outCh.load();
        if (second.isOutputActive() && oc < numOut && out[oc] != nullptr)
            second.pushMaster (out[oc], oc + 1 < numOut ? out[oc + 1] : nullptr, n, Time::getHighResolutionTicks());
    }

    void processChunk (const float* const* in, int numIn, float* const* out, int numOut, int n)
    {
        if (n > master.getNumSamples())
            return;

        master.clear (0, n);

        liveMidi.clear();
        midiCollector.removeNextBlockOfMessages (liveMidi, n);

        const bool isPlaying = playing.load();
        const bool isRec = recording.load();
        const int64 pos = position.load();
        const int active = jmin (activeTracks.load(), kMaxTracks);

        playHead.samples = pos;
        playHead.rate = sampleRate;
        playHead.bpm = jmax (20.0, (double) bpm.load());
        playHead.beats = jmax (1, beatsPerBar.load());
        playHead.playing = isPlaying;
        playHead.recording = isRec;

        bool anySolo = false;
        for (int ti = 0; ti < active; ++ti)
            if (tracks[ti]->solo.load()) anySolo = true;

        for (int ti = 0; ti < active; ++ti)
        {
            auto& t = *tracks[ti];
            const SpinLock::ScopedTryLockType sl (t.lock);
            if (! sl.isLocked() || t.work.getNumSamples() < n)
                continue;

            const bool armed = t.arm.load();
            const bool take = t.hasTake.load() && t.takeSource != nullptr;
            const bool punchNow = isRec && t.punchRec.load();          // Aufnahme im Punch-Modus
            const bool recNow = isRec && t.wetWriter != nullptr;       // nimmt auf, auch wenn Rec an der Spur inzwischen aus ist
            const bool playTake = isPlaying && take && ((! armed && ! recNow) || punchNow);
            const bool live = ! playTake || punchNow;

            const int nch = t.work.getNumChannels();
            AudioBuffer<float> buf (t.work.getArrayOfWritePointers(), nch, n);
            buf.clear();

            const int ic = t.inCh.load();
            const bool st = t.stereoIn.load();
            const float* in1 = inputPointer (in, numIn, ic);
            const float* in2 = st ? inputPointer (in, numIn, ic + 1) : nullptr;
            if (in2 == nullptr) in2 = in1;
            const bool haveIn = in1 != nullptr;

            // Bereich in diesem Block, in dem aufgenommen wird.
            // recPos = wohin das Gespielte gehoert: um die Latenz frueher als die laufende Position
            const int64 recPos = pos - t.recShift.load();
            int recA = 0, recB = n;
            if (recPos < 0) recA = (int) jmin<int64> (-recPos, n);
            if (punchNow)
            {
                recA = jmax (recA, (int) jlimit<int64> (0, n, punchIn.load() - recPos));
                recB = (int) jlimit<int64> (0, n, punchOut.load() - recPos);
            }
            const int recCnt = jmax (0, recB - recA);

            if (live)
            {
                if (haveIn)
                {
                    FloatVectorOperations::copy (buf.getWritePointer (0), in1, n);
                    if (nch > 1)
                        FloatVectorOperations::copy (buf.getWritePointer (1), in2, n);
                }

                if (t.dryWriter != nullptr && isRec && recCnt > 0)
                {
                    // Eingang kurz weg? Stille schreiben, damit die Aufnahme nicht verrutscht
                    const float* z = t.takeWork.getReadPointer (0);
                    if (! haveIn) t.takeWork.clear (0, n);
                    const float* ch[2] = { (haveIn ? in1 : z) + recA, (haveIn ? in2 : z) + recA };
                    if (! t.dryWriter->write (ch, recCnt)) ++diskDrops;
                }

                if (t.plugin != nullptr)
                {
                    t.midiWork.clear();
                    if (t.midiOn.load()) t.midiWork.addEvents (liveMidi, 0, n, 0);

                    // Ruhe: Eingang still, kein MIDI, Fenster zu, keine Aufnahme UND Ausgang schon laenger still
                    const float quiet = 1.0e-4f;    // -80 dB
                    const bool idle = t.maySleep.load() && ! t.editorOpen.load() && ! (isRec && (armed || recNow))
                                      && ! (isPlaying && t.plugin->getTotalNumInputChannels() == 0)   // Sequencer-Plugins muessen Play mitbekommen
                                      && t.midiWork.isEmpty() && (! haveIn || buf.getMagnitude (0, n) < quiet);
                    if (! idle) t.silentSamples = 0;
                    const bool usesMidi = t.midiOn.load() || t.instrument.load();
                    const int64 hold = (int64) ((usesMidi ? 30.0 : 5.0) * sampleRate);

                    if (idle && t.silentSamples >= hold)
                    {
                        buf.clear();
                        t.asleep = true;
                        t.cpuLoad = 0.0f;
                    }
                    else
                    {
                        t.asleep = false;
                        const auto t0 = Time::getHighResolutionTicks();
                        t.plugin->processBlock (buf, t.midiWork);
                        const double used = Time::highResolutionTicksToSeconds (Time::getHighResolutionTicks() - t0);
                        const float now = (float) (used * sampleRate / n);
                        t.cpuLoad = t.cpuLoad.load() + (now - t.cpuLoad.load()) * 0.02f;
                        if (idle && buf.getMagnitude (0, n) < quiet) t.silentSamples += n;
                        else                                         t.silentSamples = 0;
                    }
                }
                else if (t.instrument.load())
                {
                    buf.clear();
                }
            }

            else
            {
                t.silentSamples = 0;
                t.cpuLoad = 0.0f;       // Aufnahme laeuft ab, Plugin wird nicht gerechnet
            }

            // Nass-Aufnahme (nach Plugin, vor Fader) + Wellenform.
            // Vor der Wiedergabe: beim Punch wird buf danach teilweise mit der alten Aufnahme ueberschrieben
            if (t.wetWriter != nullptr && isRec && live && recCnt > 0)
            {
                if (t.recStartPos.load() < 0)
                {
                    t.recStartPos = recPos + recA;
                    const int b0 = (int) ((recPos + recA) >> kPeakShift);
                    t.peakStart = (punchNow && take) ? jmin (t.peakStart.load(), b0) : b0;
                }
                const float* ch[2] = { buf.getReadPointer (0) + recA, buf.getReadPointer (jmin (1, nch - 1)) + recA };
                if (! t.wetWriter->write (ch, recCnt)) ++diskDrops;

                const float* l = ch[0];
                const float* r = ch[1];
                for (int i = 0; i < recCnt; ++i)
                {
                    const int64 bin = (recPos + recA + i) >> kPeakShift;
                    if (bin >= kPeakCap) break;
                    const float v = jmax (std::abs (l[i]), std::abs (r[i]));
                    if (v > t.peaks[(size_t) bin]) t.peaks[(size_t) bin] = v;
                    if (bin + 1 > t.peakEnd.load()) t.peakEnd = (int) bin + 1;
                }
            }

            if (playTake)
            {
                // Bei Punch-Aufnahme in einen Hilfspuffer, sonst direkt in die Spur
                AudioBuffer<float> tgt (punchNow ? t.takeWork.getArrayOfWritePointers() : buf.getArrayOfWritePointers(), 2, n);
                if (punchNow) tgt.clear();
                int64 rel = pos - t.takeStart;
                int dstOffset = 0;
                if (rel < 0) { dstOffset = (int) jmin<int64> (-rel, n); rel = 0; }
                const int cnt = n - dstOffset;
                if (cnt > 0)
                {
                    if (t.takeSource->getNextReadPosition() != rel)
                        t.takeSource->setNextReadPosition (rel);
                    AudioBuffer<float> tmp (tgt.getArrayOfWritePointers(), 2, dstOffset, cnt);
                    AudioSourceChannelInfo info (&tmp, 0, cnt);
                    t.takeSource->getNextAudioBlock (info);
                }

                if (punchNow)
                {
                    // ausserhalb von Punch-In/Out die alte Aufnahme hoeren, innen live
                    const int a = (int) jlimit<int64> (0, n, punchIn.load() - pos);
                    const int b = (int) jlimit<int64> (0, n, punchOut.load() - pos);
                    for (int c = 0; c < jmin (2, nch); ++c)
                    {
                        if (a > 0) FloatVectorOperations::copy (buf.getWritePointer (c), tgt.getReadPointer (c), a);
                        if (b < n) FloatVectorOperations::copy (buf.getWritePointer (c) + b, tgt.getReadPointer (c) + b, n - b);
                    }
                }
            }

            // Fader / Pan / Stumm / Solo -> Master
            const bool silent = t.mute.load() || (anySolo && ! t.solo.load());
            const float g = silent ? 0.0f : t.gain.load();
            const float pn = t.pan.load();
            const float gl = g * (pn > 0.0f ? 1.0f - pn : 1.0f);
            const float gr = g * (pn < 0.0f ? 1.0f + pn : 1.0f);
            float pl = 0.0f, pr = 0.0f;
            for (int c = 0; c < 2; ++c)
            {
                const int src = jmin (c, nch - 1);
                const float* sp = buf.getReadPointer (src);
                const float gg = c == 0 ? gl : gr;
                master.addFrom (c, 0, sp, n, gg);
                const float mag = buf.getMagnitude (src, 0, n) * gg;
                if (c == 0) pl = mag; else pr = mag;
            }
            t.levelL = jmax (pl, t.levelL.load() * 0.85f);
            t.levelR = jmax (pr, t.levelR.load() * 0.85f);
        }

        // Master -> Ausgang
        const float mg = masterGain.load();
        const int oc = outCh.load();
        for (int c = 0; c < 2; ++c)
        {
            master.applyGain (c, 0, n, mg);
            if (oc + c < numOut && out[oc + c] != nullptr)
                FloatVectorOperations::copy (out[oc + c], master.getReadPointer (c), n);
        }
        masterL = jmax (master.getMagnitude (0, 0, n), masterL.load() * 0.85f);
        masterR = jmax (master.getMagnitude (1, 0, n), masterR.load() * 0.85f);

        // Metronom (wird nie aufgenommen)
        if (isPlaying && (metOn.load() || pos < 0))
            renderMetronome (out, numOut, n, pos, oc);

        if (isPlaying)
            position += n;
    }

    // Eingang des Haupt-Interfaces (0..) oder des zweiten Interfaces (ab kSecondIn)
    const float* inputPointer (const float* const* in, int numIn, int ch) const
    {
        if (ch >= kSecondIn) return ch - kSecondIn < SecondInterface::kMaxCh ? secondIn[ch - kSecondIn] : nullptr;
        return ch >= 0 && ch < numIn ? in[ch] : nullptr;
    }

    // Wie viel spaeter kommt das Gespielte an, als die Musik im Kopfhoerer zu hoeren war?
    int recordingShift (const Track& t) const
    {
        // Drumcomputer ohne Eingang: spielt nach dem Transport und nicht "von Hand" zum Gehoerten,
        // darf also nicht um die Latenz des Interfaces vorgezogen werden
        if (t.plugin != nullptr && t.plugin->getTotalNumInputChannels() == 0
             && (! t.midiOn.load() || t.pluginDesc.name == "DTM Drumcomputer"))
            return jlimit (0, (int) (sampleRate * 0.5), t.plugin->getLatencySamples());

        int s = latOut.load();
        const int ic = t.inCh.load();
        if (ic >= kSecondIn)  s += second.getTotalInputLatency (blockSize);
        else if (ic >= 0)     s += latIn.load();
        if (t.plugin != nullptr) s += jmax (0, t.plugin->getLatencySamples());
        return jlimit (0, (int) (sampleRate * 0.5), s);
    }

    //==============================================================================
    // Metronom
    void renderMetronome (float* const* out, int numOut, int n, int64 pos, int masterOut)
    {
        const double bp = jmax (20.0, (double) bpm.load());
        const int sub = jmax (1, subdiv.load());
        const int bpb = jmax (1, beatsPerBar.load());
        const double step = sampleRate * 60.0 / bp / (double) sub;
        const float vol = metVol.load();
        const int type = clickType.load();
        int co = clickOutCh.load();
        if (co < 0) co = masterOut;

        int64 evIdx = (int64) std::ceil ((double) pos / step - 1.0e-9);
        double evPos = (double) evIdx * step;

        for (int i = 0; i < n; ++i)
        {
            while (evPos < (double) (pos + i + 1))
            {
                const int64 subIdx = ((evIdx % sub) + sub) % sub;
                const int64 beatIdx = (evIdx - subIdx) / sub;
                const int64 inBar = ((beatIdx % bpb) + bpb) % bpb;
                startClick (type, subIdx == 0 && inBar == 0, subIdx != 0);
                ++evIdx;
                evPos = (double) evIdx * step;
            }
            const float v = nextClick() * vol;
            if (v != 0.0f)
                for (int c = 0; c < 2; ++c)
                    if (co + c < numOut && out[co + c] != nullptr)
                        out[co + c][i] += v;
        }
    }

    void startClick (int type, bool accent, bool sub)
    {
        clkType = type; clkPos = 0; clkPh1 = clkPh2 = 0.0; clkPrevNoise = 0.0f;
        clkAmp = accent ? 1.0f : (sub ? 0.35f : 0.7f);
        switch (type)
        {
            case 0: clkF1 = accent ? 1600.0 : (sub ? 1000.0 : 1200.0); clkF2 = 0.0; clkLen = (int) (0.030 * sampleRate); break;
            case 1: clkF1 = accent ? 900.0 : 600.0; clkF2 = clkF1 * 1.5; clkLen = (int) (0.070 * sampleRate); break;
            case 2: clkF1 = accent ? 800.0 : 540.0; clkF2 = clkF1 * 1.48; clkLen = (int) (0.160 * sampleRate); break;
            case 3: clkF1 = 0.0; clkF2 = 0.0; clkLen = (int) ((accent ? 0.090 : 0.045) * sampleRate); break;
            default: clkF1 = accent ? 1320.0 : 880.0; clkF2 = 0.0; clkLen = (int) (0.080 * sampleRate); break;
        }
    }

    float nextClick()
    {
        if (clkPos >= clkLen) return 0.0f;
        const double t = (double) clkPos / (double) clkLen;
        const double twoPi = MathConstants<double>::twoPi;
        double v = 0.0;
        switch (clkType)
        {
            case 0: v = std::sin (clkPh1 * twoPi) * std::exp (-7.0 * t); break;
            case 1: v = (std::sin (clkPh1 * twoPi) + 0.6 * std::sin (clkPh2 * twoPi)) / 1.6 * std::exp (-8.0 * t); break;
            case 2: v = ((std::sin (clkPh1 * twoPi) > 0 ? 1.0 : -1.0) + (std::sin (clkPh2 * twoPi) > 0 ? 1.0 : -1.0)) * 0.35 * std::exp (-5.0 * t); break;
            case 3:
            {
                clkRng = clkRng * 1664525u + 1013904223u;
                const float nz = (float) ((clkRng >> 8) & 0xffff) / 32768.0f - 1.0f;
                v = (nz - clkPrevNoise) * 0.5 * std::exp (-6.0 * t);
                clkPrevNoise = nz;
                break;
            }
            default: v = std::sin (clkPh1 * twoPi) * std::exp (-3.0 * t) * (1.0 - t); break;
        }
        clkPh1 += clkF1 / sampleRate;
        clkPh2 += clkF2 / sampleRate;
        ++clkPos;
        return (float) (v * clkAmp);
    }

    //==============================================================================
    // Transport (UI-Thread)
    void play() { if (! playing.load()) playing = true; }

    void stop()
    {
        const bool wasRec = recording.load();
        playing = false;
        recording = false;
        if (position.load() < 0) position = 0;
        if (wasRec) finishRecording();
    }

    // waehrend der Aufnahme nicht springen: sonst sitzt die Aufnahme danach an der falschen Stelle
    void toStart() { if (! recording.load()) position = 0; }
    void skip (double seconds)
    {
        if (recording.load()) return;
        const int64 p = position.load() + (int64) (seconds * sampleRate);
        position = jmax<int64> (0, p);
    }

    bool anyArmed() const
    {
        for (int i = 0; i < jmin (activeTracks.load(), kMaxTracks); ++i)
            if (tracks[i]->arm.load()) return true;
        return false;
    }

    String record()
    {
        if (! anyArmed()) return "Keine Spur scharf (rote Taste an einer Spur druecken).";
        if (recording.load()) return {};

        if (sessionDir == File()) newSession();
        sessionDir.createDirectory();
        if (! sessionDir.isDirectory()) return "Ordner kann nicht angelegt werden: " + sessionDir.getFullPathName();

        WavAudioFormat wav;
        const String stamp = Time::getCurrentTime().formatted ("%H-%M-%S");
        const bool punch = punchOn.load() && punchOut.load() > punchIn.load();
        if (punchOn.load() && ! punch) return "Punch: Out muss nach In liegen (Positionen setzen).";

        for (int i = 0; i < jmin (activeTracks.load(), kMaxTracks); ++i)
        {
            auto& t = *tracks[i];
            if (! t.arm.load()) continue;

            const String base = String::formatted ("%02d_", i + 1) + File::createLegalFileName (t.name) + "_" + stamp;
            const bool dryStereo = t.stereoIn.load();

            const String tag = punch ? "_punch" : "";
            // nie an eine vorhandene Datei anhaengen (zwei Aufnahmen in derselben Sekunde / gleiche Uhrzeit am naechsten Tag)
            auto wetFile = sessionDir.getNonexistentChildFile (base + tag + "_nass", ".wav", false);
            auto dryFile = sessionDir.getNonexistentChildFile (base + tag + "_trocken", ".wav", false);

            std::unique_ptr<AudioFormatWriter::ThreadedWriter> wetW, dryW;
            if (auto os = wetFile.createOutputStream())
                if (auto* w = wav.createWriterFor (os.get(), sampleRate, 2, 24, {}, 0))
                { os.release(); wetW.reset (new AudioFormatWriter::ThreadedWriter (w, writerThread, 65536)); }
            if (t.inCh.load() >= 0)
                if (auto os = dryFile.createOutputStream())
                    if (auto* w = wav.createWriterFor (os.get(), sampleRate, dryStereo ? 2 : 1, 24, {}, 0))
                    { os.release(); dryW.reset (new AudioFormatWriter::ThreadedWriter (w, writerThread, 65536)); }

            if (wetW == nullptr) { finishRecording(); return "Aufnahmedatei kann nicht erstellt werden: " + wetFile.getFullPathName(); }

            if (! punch)
            {
                // alte Wellenform dieser Spur loeschen
                const int e = jmin (t.peakEnd.load(), (int) t.peaks.size());
                std::fill (t.peaks.begin(), t.peaks.begin() + e, 0.0f);
                t.peakStart = 0; t.peakEnd = 0;
            }
            else
            {
                // nur den Punch-Bereich der Wellenform loeschen
                const int b0 = (int) jmin<int64> (kPeakCap - 1, punchIn.load() >> kPeakShift);
                const int b1 = (int) jmin<int64> (kPeakCap - 1, (punchOut.load() >> kPeakShift) + 1);
                std::fill (t.peaks.begin() + b0, t.peaks.begin() + b1, 0.0f);
                if (! t.hasTake.load()) { t.peakStart = b0; t.peakEnd = 0; }
            }
            const SpinLock::ScopedLockType sl (t.lock);
            t.wetWriter = std::move (wetW);
            t.dryWriter = std::move (dryW);
            t.recStartPos = -1;            // setzt der Audio-Thread beim ersten geschriebenen Sample
            t.recShift = recordingShift (t);
            t.punchRec = punch;
            t.recWetFile = wetFile;
            t.prevDryFile = t.dryFile;
            t.dryFile = dryFile;
        }
        // Punch: Vorlauf vor Punch-In; sonst Vorzaehler
        if (punch && ! playing.load())
        {
            position = jmax<int64> (0, punchIn.load() - (int64) (preRoll.load() * sampleRate));
        }
        else if (! playing.load())
        {
            const int bars = countInBars.load();
            if (bars > 0)
            {
                const double beatLen = sampleRate * 60.0 / jmax (20.0, (double) bpm.load());
                position = -(int64) (bars * beatsPerBar.load() * beatLen);
            }
        }
        diskDrops = 0;
        recording = true;
        playing = true;
        return {};
    }

    void finishRecording()
    {
        for (int i = 0; i < kMaxTracks; ++i)
        {
            auto& t = *tracks[i];
            std::unique_ptr<AudioFormatWriter::ThreadedWriter> w1, w2;
            {
                const SpinLock::ScopedLockType sl (t.lock);
                w1 = std::move (t.wetWriter);
                w2 = std::move (t.dryWriter);
            }
            if (w1 == nullptr) continue;
            w1.reset();   // schreibt alles weg
            w2.reset();

            const int64 start = t.recStartPos.load();
            const bool wasPunch = t.punchRec.load();
            t.punchRec = false;

            if (start < 0)      // nie etwas geschrieben (z. B. waehrend Vorzaehler gestoppt)
            {
                t.recWetFile.deleteFile();
                t.dryFile.deleteFile();
                restoreOldTake (t);
                continue;
            }
            if (wasPunch) mergePunch (t, start);
            else          loadTake (t, t.recWetFile, start, false);
        }
        clearRecoveryMarker();
    }

    // Nichts Neues aufgenommen: alte Aufnahme samt Wellenform wieder zeigen
    void restoreOldTake (Track& t)
    {
        t.dryFile = t.prevDryFile;
        if (t.hasTake.load() && t.takeFile.existsAsFile())
            loadTake (t, File (t.takeFile), t.takeStart, true);
    }

    // Punch-Aufnahme in die vorhandene Aufnahme einfuegen (mit kurzen Ueberblendungen)
    void mergePunch (Track& t, int64 nStart)
    {
        WavAudioFormat wav;
        auto rn = openWav (t.recWetFile);
        if (rn == nullptr || rn->lengthInSamples <= 0) { rn.reset(); t.recWetFile.deleteFile(); t.dryFile.deleteFile(); restoreOldTake (t); return; }
        const int64 nLen = rn->lengthInSamples;

        const bool hadTake = t.hasTake.load() && t.takeFile.existsAsFile();
        if (! hadTake) { rn.reset(); loadTake (t, t.recWetFile, nStart, true); return; }

        auto ro = openWav (t.takeFile);
        if (ro == nullptr) { rn.reset(); loadTake (t, t.recWetFile, nStart, true); return; }

        const int64 oStart = t.takeStart, oLen = ro->lengthInSamples;
        const int64 tStart = jmin (oStart, nStart), tEnd = jmax (oStart + oLen, nStart + nLen);
        const String nm = t.recWetFile.getFileNameWithoutExtension().replace ("_punch_nass", "") + "_zusammen_nass";
        File merged = sessionDir.getNonexistentChildFile (nm, ".wav", false);

        std::unique_ptr<FileOutputStream> os (merged.createOutputStream());
        if (os == nullptr) { ro.reset(); rn.reset(); restoreOldTake (t); return; }
        std::unique_ptr<AudioFormatWriter> w (wav.createWriterFor (os.get(), sampleRate, 2, 24, {}, 0));
        if (w == nullptr) { ro.reset(); rn.reset(); restoreOldTake (t); return; }
        os.release();

        const int chunk = 32768;
        const int64 fade = jmax<int64> (1, jmin<int64> (256, nLen / 2));
        AudioBuffer<float> out (2, chunk), tmp (2, chunk);
        for (int64 p = tStart; p < tEnd; p += chunk)
        {
            const int n = (int) jmin<int64> (chunk, tEnd - p);
            out.clear();
            ro->read (&out, 0, n, p - oStart, true, true);

            const int64 a0 = jmax (p, nStart), a1 = jmin (p + n, nStart + nLen);
            if (a1 > a0)
            {
                tmp.clear();
                rn->read (&tmp, 0, n, p - nStart, true, true);
                for (int64 ap = a0; ap < a1; ++ap)
                {
                    const int64 j = ap - nStart;
                    const float wgt = jmin (1.0f, jmin ((float) j / (float) fade, (float) (nLen - 1 - j) / (float) fade));
                    const int i = (int) (ap - p);
                    for (int c = 0; c < 2; ++c)
                        out.setSample (c, i, out.getSample (c, i) * (1.0f - wgt) + tmp.getSample (c, i) * wgt);
                }
            }
            w->writeFromAudioSampleBuffer (out, 0, n);
        }
        w.reset();
        rn.reset(); ro.reset();

        loadTake (t, merged, tStart, true);
    }

    void loadTake (Track& t, const File& f, int64 startPos, bool computePeaks = true)
    {
        if (computePeaks) t.clearTake();
        else
        {
            // Wellenform bleibt (wurde live gefuellt); nur alte Wiedergabe-Quelle ersetzen
            std::unique_ptr<BufferingAudioSource> s0;
            {
                const SpinLock::ScopedLockType sl (t.lock);
                t.hasTake = false;
                s0 = std::move (t.takeSource);
            }
            s0.reset();
        }
        auto reader = openWav (f);
        if (reader == nullptr) return;

        if (computePeaks)
        {
            const int64 len = reader->lengthInSamples;
            AudioBuffer<float> tmp (2, 65536);
            t.peakStart = (int) jmin<int64> (kPeakCap - 1, startPos >> kPeakShift);
            for (int64 p = 0; p < len; p += 65536)
            {
                const int cnt = (int) jmin<int64> (65536, len - p);
                tmp.clear();
                reader->read (&tmp, 0, cnt, p, true, true);
                for (int i = 0; i < cnt; ++i)
                {
                    const int64 bin = (startPos + p + i) >> kPeakShift;
                    if (bin >= kPeakCap) break;
                    const float v = jmax (std::abs (tmp.getSample (0, i)), std::abs (tmp.getSample (1, i)));
                    if (v > t.peaks[(size_t) bin]) t.peaks[(size_t) bin] = v;
                    if (bin + 1 > t.peakEnd.load()) t.peakEnd = (int) bin + 1;
                }
            }
        }

        t.takeRate = reader->sampleRate;
        auto* rs = new AudioFormatReaderSource (reader.release(), true);
        auto bs = std::make_unique<BufferingAudioSource> (rs, diskThread, true, 65536, 2);
        bs->prepareToPlay (jmax (blockSize, 4096), sampleRate);

        const SpinLock::ScopedLockType sl (t.lock);
        t.takeStart = startPos;
        t.takeSource = std::move (bs);
        t.takeFile = f;
        t.hasTake = true;
    }

    static std::unique_ptr<AudioFormatReader> openWav (const File& f)
    {
        if (! f.existsAsFile()) return nullptr;
        std::unique_ptr<FileInputStream> in (f.createInputStream());
        if (in == nullptr) return nullptr;
        WavAudioFormat wav;
        std::unique_ptr<AudioFormatReader> r (wav.createReaderFor (in.get(), true));
        if (r != nullptr) in.release();
        return r;
    }

    // Aufnahme einer Spur entfernen; optional Dateien in den Papierkorb
    void deleteTake (int trackIndex, bool moveFilesToTrash)
    {
        if (recording.load()) return;
        auto& t = *tracks[trackIndex];
        const File wet = t.takeFile, dry = t.dryFile;
        t.clearTake();
        t.takeFile = File();
        if (moveFilesToTrash)
        {
            if (wet.existsAsFile()) wet.moveToTrash();
            if (dry.existsAsFile()) dry.moveToTrash();
        }
    }

    void newSession()
    {
        sessionDir = File::getSpecialLocation (File::userMusicDirectory)
                         .getChildFile ("DTM Hoster")
                         .getChildFile ("Session_" + Time::getCurrentTime().formatted ("%Y-%m-%d_%H-%M-%S"));
        sessionDir.createDirectory();
    }

    //==============================================================================
    // Plugins
    void loadPlugin (int trackIndex, const PluginDescription& desc,
                     std::function<void (const String&)> done, const MemoryBlock* state = nullptr)
    {
        MemoryBlock stateCopy;
        const bool haveState = state != nullptr;
        if (haveState) stateCopy = *state;

        formatManager.createPluginInstanceAsync (desc, sampleRate, blockSize,
            [this, trackIndex, desc, done, stateCopy, haveState] (std::unique_ptr<AudioPluginInstance> inst, const String& error)
            {
                if (inst == nullptr) { if (done) done (error); return; }

                // Busse: Hauptbus stereo, Nebenbusse aus (spart CPU)
                auto layout = inst->getBusesLayout();
                for (int b = 0; b < inst->getBusCount (true); ++b)
                    layout.getChannelSet (true, b) = (b == 0 && inst->getBus (true, 0)->isNumberOfChannelsSupported (2))
                                                      ? AudioChannelSet::stereo() : AudioChannelSet::disabled();
                for (int b = 0; b < inst->getBusCount (false); ++b)
                    layout.getChannelSet (false, b) = (b == 0) ? AudioChannelSet::stereo() : AudioChannelSet::disabled();
                if (! inst->setBusesLayout (layout))
                    inst->enableAllBuses();

                inst->setPlayConfigDetails (inst->getTotalNumInputChannels(), inst->getTotalNumOutputChannels(),
                                            sampleRate, blockSize);
                if (haveState && stateCopy.getSize() > 0)
                    inst->setStateInformation (stateCopy.getData(), (int) stateCopy.getSize());
                inst->setPlayHead (&playHead);
                inst->prepareToPlay (sampleRate, blockSize);

                auto& t = *tracks[trackIndex];
                std::unique_ptr<AudioPluginInstance> old;
                const int ch = jmax (2, inst->getTotalNumInputChannels(), inst->getTotalNumOutputChannels());
                {
                    const SpinLock::ScopedLockType sl (t.lock);
                    t.work.setSize (ch, jmax (blockSize, 4096), false, true, true);
                    t.pluginChannels = ch;
                    old = std::move (t.plugin);
                    t.plugin = std::move (inst);
                    t.silentSamples = 0;
                    t.asleep = false;
                    t.pluginDesc = desc;
                }
                if (done) done ({});
            });
    }

    void removePlugin (int trackIndex)
    {
        auto& t = *tracks[trackIndex];
        std::unique_ptr<AudioPluginInstance> old;
        {
            const SpinLock::ScopedLockType sl (t.lock);
            old = std::move (t.plugin);
            t.pluginDesc = PluginDescription();
        }
    }

    //==============================================================================
    // Liefert das Haupt-Interface seit 3 s nichts mehr? (Kabel ab, Treiber haengt)
    bool mainLooksDead()
    {
        const auto now = Time::getMillisecondCounter();
        const int c = callbackCount.load();
        if (c != seenCallbacks || seenAt == 0) { seenCallbacks = c; seenAt = now; }
        return now - seenAt > 3000u;
    }

    // Gewuenschtes Interface wieder oeffnen, sobald es verfuegbar ist
    bool preferredMissing() const
    {
        if (preferredAudio == nullptr) return false;
        const String wantOut = preferredAudio->getStringAttribute ("audioOutputDeviceName");
        const String wantIn  = preferredAudio->getStringAttribute ("audioInputDeviceName");
        if (wantOut.isEmpty()) return false;
        auto* dev = deviceManager.getCurrentAudioDevice();
        const String wantType = preferredAudio->getStringAttribute ("deviceType");
        const auto cur = deviceManager.getAudioDeviceSetup();
        return dev == nullptr || ! dev->isPlaying() || (seenAt != 0 && Time::getMillisecondCounter() - seenAt > 3000u)
               || (wantType.isNotEmpty() && dev->getTypeName() != wantType)
               || cur.outputDeviceName != wantOut || (wantIn.isNotEmpty() && cur.inputDeviceName != wantIn);
    }

    bool tryReopenPreferred()
    {
        if (! preferredMissing()) return false;
        const String wantOut = preferredAudio->getStringAttribute ("audioOutputDeviceName");
        const String wantIn  = preferredAudio->getStringAttribute ("audioInputDeviceName");
        const String oldType = deviceManager.getCurrentAudioDeviceType();
        const String wantType = preferredAudio->getStringAttribute ("deviceType", oldType);
        const auto old = deviceManager.getAudioDeviceSetup();
        const bool hadDevice = deviceManager.getCurrentAudioDevice() != nullptr;

        AudioIODeviceType* type = nullptr;
        for (auto* t : deviceManager.getAvailableDeviceTypes())
            if (t->getTypeName() == wantType) type = t;
        if (type == nullptr) return false;
        type->scanForDevices();
        if (! type->getDeviceNames (false).contains (wantOut)) return false;
        if (wantIn.isNotEmpty() && ! type->getDeviceNames (true).contains (wantIn)) return false;

        // nicht zweimal dasselbe Geraet oeffnen
        if (second.isOpen() && second.wantType == wantType && (second.wantName == wantOut || second.wantName == wantIn)) second.close();

        if (wantType != oldType) deviceManager.setCurrentAudioDeviceType (wantType, true);
        if (hadDevice && wantType == oldType && old.outputDeviceName == wantOut) deviceManager.closeAudioDevice();   // haengt: ganz neu oeffnen

        AudioDeviceManager::AudioDeviceSetup st;
        st.outputDeviceName = wantOut;
        st.inputDeviceName = wantIn;
        if (preferredAudio->hasAttribute ("audioDeviceRate"))       st.sampleRate = preferredAudio->getDoubleAttribute ("audioDeviceRate");
        if (preferredAudio->hasAttribute ("audioDeviceBufferSize")) st.bufferSize = preferredAudio->getIntAttribute ("audioDeviceBufferSize");
        st.useDefaultInputChannels = st.useDefaultOutputChannels = true;
        if (preferredAudio->hasAttribute ("audioDeviceInChans"))
        { st.inputChannels.parseString (preferredAudio->getStringAttribute ("audioDeviceInChans"), 2); st.useDefaultInputChannels = false; }
        if (preferredAudio->hasAttribute ("audioDeviceOutChans"))
        { st.outputChannels.parseString (preferredAudio->getStringAttribute ("audioDeviceOutChans"), 2); st.useDefaultOutputChannels = false; }
        const bool ok = deviceManager.setAudioDeviceSetup (st, true).isEmpty();
        seenAt = 0;

        if (! ok && old.outputDeviceName.isNotEmpty() && ! (oldType == wantType && old.outputDeviceName == wantOut))
        {
            // hat nicht geklappt: zurueck zum bisherigen Geraet, damit der Ton nicht wegbleibt
            if (wantType != oldType) deviceManager.setCurrentAudioDeviceType (oldType, true);
            deviceManager.setAudioDeviceSetup (old, true);
        }
        return ok;
    }

    //==============================================================================
    // Zweites Interface oeffnen bzw. neu verbinden (Oberflaechen-Thread)
    String openSecond()
    {
        if (! second.isEnabled()) { second.disable(); return {}; }
        if (auto* dev = deviceManager.getCurrentAudioDevice())
        {
            const auto cur = deviceManager.getAudioDeviceSetup();
            if (dev->getTypeName() == second.wantType && (cur.inputDeviceName == second.wantName || cur.outputDeviceName == second.wantName))
            {
                second.close();
                return second.lastError = "ist schon das Haupt-Interface";
            }
        }
        return second.open (sampleRate, blockSize);
    }

    // Muss neu verbunden werden? (Kabel war ab, Samplerate geaendert)
    bool secondNeedsReopen()
    {
        if (! second.isEnabled()) return false;
        return ! second.isOpen() || second.looksDead();
    }

    // Aufnahme mit anderer Samplerate als das Interface: wuerde zu schnell/langsam klingen
    bool takeRateMismatch() const
    {
        for (int i = 0; i < jmin (activeTracks.load(), kMaxTracks); ++i)
            if (tracks[i]->hasTake.load() && tracks[i]->takeRate > 0.0 && std::abs (tracks[i]->takeRate - sampleRate) > 1.0) return true;
        return false;
    }

    StringArray getInputNames() const
    {
        StringArray names;
        if (auto* dev = deviceManager.getCurrentAudioDevice())
        {
            auto all = dev->getInputChannelNames();
            auto act = dev->getActiveInputChannels();
            for (int i = 0; i < all.size(); ++i)
                if (act[i]) names.add (all[i]);
        }
        return names;
    }

    StringArray getOutputNames() const
    {
        StringArray names;
        if (auto* dev = deviceManager.getCurrentAudioDevice())
        {
            auto all = dev->getOutputChannelNames();
            auto act = dev->getActiveOutputChannels();
            for (int i = 0; i < all.size(); ++i)
                if (act[i]) names.add (all[i]);
        }
        return names;
    }

    //==============================================================================
    // Setup speichern / laden
    static File getSetupFile()
    {
        return File::getSpecialLocation (File::userApplicationDataDirectory)
                   .getChildFile ("DTM Hoster").getChildFile ("setup.xml");
    }

    static File getPluginListFile()
    {
        return File::getSpecialLocation (File::userApplicationDataDirectory)
                   .getChildFile ("DTM Hoster").getChildFile ("plugins.xml");
    }

    static File getDeadMansFile()
    {
        return File::getSpecialLocation (File::userApplicationDataDirectory)
                   .getChildFile ("DTM Hoster").getChildFile ("scan-crash.txt");
    }

    void savePluginList()
    {
        getPluginListFile().getParentDirectory().createDirectory();
        if (auto xml = knownPlugins.createXml())
            xml->writeTo (getPluginListFile());
    }

    void loadPluginList()
    {
        if (auto xml = parseXML (getPluginListFile()))
            knownPlugins.recreateFromXml (*xml);
    }

    //==============================================================================
    // Lieder und Vorlagen
    String songName;

    static File getBaseDir()     { return File::getSpecialLocation (File::userMusicDirectory).getChildFile ("DTM Hoster"); }
    static File getSongsDir()    { return getBaseDir().getChildFile ("Lieder"); }
    static File getTemplatesDir(){ return getBaseDir().getChildFile ("Vorlagen"); }
    static constexpr const char* songFileName = "lied.dtmlied";

    static Array<File> listSongs()
    {
        Array<File> r;
        for (auto& f : getSongsDir().findChildFiles (File::findDirectories, false))
            if (f.getChildFile (songFileName).existsAsFile()) r.add (f);
        std::sort (r.begin(), r.end(), [] (const File& x, const File& y)
                   { return x.getChildFile (songFileName).getLastModificationTime() > y.getChildFile (songFileName).getLastModificationTime(); });
        return r;
    }

    static Array<File> listTemplates()
    {
        auto r = getTemplatesDir().findChildFiles (File::findFiles, false, "*.dtmvorlage");
        std::sort (r.begin(), r.end(), [] (const File& x, const File& y) { return x.getFileName().compareIgnoreCase (y.getFileName()) < 0; });
        return r;
    }

    bool isSavedSong() const { return sessionDir.getParentDirectory() == getSongsDir() && songName.isNotEmpty(); }

    // Zustand ohne Geraete-Einstellungen; Pfade relativ zum Lied-Ordner, wenn moeglich
    std::unique_ptr<XmlElement> createState (bool includeTakes)
    {
        auto root = std::make_unique<XmlElement> ("DTMState");
        root->setAttribute ("active", activeTracks.load());
        root->setAttribute ("outCh", outCh.load());
        root->setAttribute ("master", (double) masterGain.load());
        root->setAttribute ("punchOn", punchOn.load());
        root->setAttribute ("punchIn", (String) punchIn.load());
        root->setAttribute ("punchOut", (String) punchOut.load());
        root->setAttribute ("preRoll", (double) preRoll.load());
        root->setAttribute ("metOn", metOn.load());
        root->setAttribute ("bpm", (double) bpm.load());
        root->setAttribute ("bpb", beatsPerBar.load());
        root->setAttribute ("subdiv", subdiv.load());
        root->setAttribute ("clickType", clickType.load());
        root->setAttribute ("countIn", countInBars.load());
        root->setAttribute ("clickOut", clickOutCh.load());
        root->setAttribute ("metVol", (double) metVol.load());

        auto pathFor = [this] (const File& f)
        {
            return f.getParentDirectory() == sessionDir ? f.getFileName() : f.getFullPathName();
        };

        for (int i = 0; i < kMaxTracks; ++i)
        {
            auto& t = *tracks[i];
            auto* e = root->createNewChildElement ("Track");
            e->setAttribute ("name", t.name);
            e->setAttribute ("instrument", t.instrument.load());
            e->setAttribute ("inCh", t.inCh.load());
            e->setAttribute ("stereo", t.stereoIn.load());
            e->setAttribute ("gain", (double) t.gain.load());
            e->setAttribute ("mute", t.mute.load());
            e->setAttribute ("midi", t.midiOn.load());
            e->setAttribute ("solo", t.solo.load());
            e->setAttribute ("pan", (double) t.pan.load());
            e->setAttribute ("maySleep", t.maySleep.load());
            if (t.colourArgb != 0) e->setAttribute ("colour", String::toHexString ((int) t.colourArgb));
            if (includeTakes && t.hasTake.load())
            {
                e->setAttribute ("take", pathFor (t.takeFile));
                if (t.dryFile.existsAsFile()) e->setAttribute ("dry", pathFor (t.dryFile));
                e->setAttribute ("takeStart", (String) t.takeStart);
            }
            if (t.plugin != nullptr)
            {
                if (auto d = t.pluginDesc.createXml())
                    e->addChildElement (d.release());
                MemoryBlock mb;
                t.plugin->getStateInformation (mb);
                e->setAttribute ("pluginState", mb.toBase64Encoding());
            }
        }
        return root;
    }

    // Vorsicht: Plugin-Fenster muessen vorher geschlossen sein (macht die Oberflaeche)
    void applyState (const XmlElement& root, bool loadTakes, const File& baseDir)
    {
        stop();
        activeTracks = jlimit (1, kMaxTracks, root.getIntAttribute ("active", 4));
        outCh = root.getIntAttribute ("outCh", outCh.load());
        masterGain = (float) root.getDoubleAttribute ("master", 0.9);
        punchOn = root.getBoolAttribute ("punchOn", false);
        punchIn = root.getStringAttribute ("punchIn").getLargeIntValue();
        punchOut = root.getStringAttribute ("punchOut").getLargeIntValue();
        preRoll = (float) root.getDoubleAttribute ("preRoll", 3.0);
        metOn = root.getBoolAttribute ("metOn", false);
        bpm = (float) root.getDoubleAttribute ("bpm", 100.0);
        beatsPerBar = root.getIntAttribute ("bpb", 4);
        subdiv = root.getIntAttribute ("subdiv", 1);
        clickType = root.getIntAttribute ("clickType", 0);
        countInBars = root.getIntAttribute ("countIn", 0);
        clickOutCh = root.getIntAttribute ("clickOut", -1);
        metVol = (float) root.getDoubleAttribute ("metVol", 0.6);

        auto resolve = [&baseDir] (const String& p) -> File
        {
            if (p.isEmpty()) return {};
            return File::isAbsolutePath (p) ? File (p) : baseDir.getChildFile (p);
        };

        int i = 0;
        for (auto* e : root.getChildWithTagNameIterator ("Track"))
        {
            if (i >= kMaxTracks) break;
            auto& t = *tracks[i];
            t.name = e->getStringAttribute ("name", "Spur " + String (i + 1));
            t.instrument = e->getBoolAttribute ("instrument");
            t.inCh = e->getIntAttribute ("inCh", -1);
            t.stereoIn = e->getBoolAttribute ("stereo");
            t.gain = (float) e->getDoubleAttribute ("gain", 0.8);
            t.mute = e->getBoolAttribute ("mute");
            t.midiOn = e->getBoolAttribute ("midi");
            t.solo = e->getBoolAttribute ("solo");
            t.pan = (float) e->getDoubleAttribute ("pan", 0.0);
            t.colourArgb = e->hasAttribute ("colour") ? (uint32) e->getStringAttribute ("colour").getHexValue64() : 0u;
            t.maySleep = e->getBoolAttribute ("maySleep", true);
            t.arm = false;

            t.clearTake();
            t.takeFile = File(); t.dryFile = File();
            if (loadTakes)
            {
                const File take = resolve (e->getStringAttribute ("take"));
                t.dryFile = resolve (e->getStringAttribute ("dry"));
                if (take.existsAsFile())
                    loadTake (t, take, e->getStringAttribute ("takeStart").getLargeIntValue());
            }

            PluginDescription desc;
            auto* d = e->getChildByName ("PLUGIN");
            if (d != nullptr && desc.loadFromXml (*d))
            {
                MemoryBlock mb;
                mb.fromBase64Encoding (e->getStringAttribute ("pluginState"));
                if (t.plugin != nullptr && t.pluginDesc.createIdentifierString() == desc.createIdentifierString())
                {
                    if (mb.getSize() > 0) t.plugin->setStateInformation (mb.getData(), (int) mb.getSize());
                }
                else
                {
                    removePlugin (i);
                    loadPlugin (i, desc, nullptr, &mb);
                }
            }
            else
            {
                removePlugin (i);
            }
            ++i;
        }
        position = 0;
    }

    bool writeSongFile()
    {
        if (! sessionDir.isDirectory()) sessionDir.createDirectory();
        auto st = createState (true);
        st->setTagName ("DTMLied");
        st->setAttribute ("name", songName);
        return st->writeTo (sessionDir.getChildFile (songFileName));
    }

    // Lied speichern (bei neuem Namen werden die Aufnahmen in den Lied-Ordner kopiert)
    String saveSongAs (const String& rawName)
    {
        const String name = File::createLegalFileName (rawName.trim());
        if (name.isEmpty()) return "Bitte einen Namen eingeben.";
        auto dir = getSongsDir().getChildFile (name);
        if (dir != sessionDir)
        {
            if (! dir.createDirectory()) return "Ordner kann nicht angelegt werden: " + dir.getFullPathName();
            for (auto* t : tracks)
            {
                auto copyIn = [&dir] (File& f)
                {
                    if (! f.existsAsFile() || f.getParentDirectory() == dir) return;
                    auto dst = dir.getChildFile (f.getFileName());
                    if (dst.existsAsFile() || f.copyFileTo (dst)) f = dst;
                };
                if (t->hasTake.load()) { copyIn (t->takeFile); copyIn (t->dryFile); }
            }
            sessionDir = dir;
        }
        songName = rawName.trim();
        return writeSongFile() ? String() : "Lied konnte nicht gespeichert werden.";
    }

    String loadSong (const File& dir)
    {
        auto xml = parseXML (dir.getChildFile (songFileName));
        if (xml == nullptr) return "Lied-Datei nicht lesbar: " + dir.getFullPathName();
        sessionDir = dir;
        songName = xml->getStringAttribute ("name", dir.getFileName());
        applyState (*xml, true, dir);
        return {};
    }

    void newSong (const String& rawName)
    {
        stop();
        for (auto* t : tracks) { t->clearTake(); t->takeFile = File(); t->dryFile = File(); t->arm = false; }
        const String name = File::createLegalFileName (rawName.trim());
        songName = rawName.trim();
        if (name.isNotEmpty())
        {
            auto dir = getSongsDir().getChildFile (name);
            if (dir.exists()) dir = dir.getNonexistentSibling (false);
            sessionDir = dir;
            sessionDir.createDirectory();
            writeSongFile();
        }
        else newSession();
        position = 0;
    }

    String saveTemplate (const String& rawName)
    {
        const String name = File::createLegalFileName (rawName.trim());
        if (name.isEmpty()) return "Bitte einen Namen eingeben.";
        getTemplatesDir().createDirectory();
        auto st = createState (false);
        st->setTagName ("DTMVorlage");
        st->setAttribute ("name", rawName.trim());
        return st->writeTo (getTemplatesDir().getChildFile (name + ".dtmvorlage")) ? String() : "Vorlage konnte nicht gespeichert werden.";
    }

    // Vorlage auf das aktuelle Lied anwenden (Aufnahmen bleiben, wenn keepTakes)
    String applyTemplate (const File& f, bool keepTakes)
    {
        auto xml = parseXML (f);
        if (xml == nullptr) return "Vorlage nicht lesbar.";
        if (keepTakes)
        {
            // Aufnahmen merken und nach dem Anwenden wiederherstellen
            struct Keep { File take, dry; int64 start; bool has; };
            Array<Keep> keep;
            for (auto* t : tracks) keep.add ({ t->takeFile, t->dryFile, t->takeStart, t->hasTake.load() });
            applyState (*xml, false, {});
            for (int i = 0; i < kMaxTracks; ++i)
                if (keep[i].has && keep[i].take.existsAsFile())
                {
                    tracks[i]->dryFile = keep[i].dry;
                    loadTake (*tracks[i], keep[i].take, keep[i].start);
                }
        }
        else applyState (*xml, false, {});
        return {};
    }

    //==============================================================================
    // Absturz-Schutz fuer laufende Aufnahmen
    bool recoveryWritten = false;
    File recoveryFile() const { return sessionDir.getChildFile (".dtm_aufnahme_laeuft.xml"); }

    // vom Timer waehrend der Aufnahme aufgerufen
    void updateRecoveryMarker()
    {
        if (! recording.load() || recoveryWritten) return;
        XmlElement x ("DTMRecovery");
        for (int i = 0; i < kMaxTracks; ++i)
        {
            auto& t = *tracks[i];
            if (t.wetWriter == nullptr) continue;
            const int64 st = t.recStartPos.load();
            if (st < 0) return;            // noch nicht alle Spuren gestartet
            auto* e = x.createNewChildElement ("Take");
            e->setAttribute ("track", i);
            e->setAttribute ("wet", t.recWetFile.getFullPathName());
            e->setAttribute ("dry", t.dryFile.getFullPathName());
            e->setAttribute ("start", (String) st);
            e->setAttribute ("punch", t.punchRec.load());
        }
        x.writeTo (recoveryFile());
        recoveryWritten = true;
    }

    void clearRecoveryMarker()
    {
        recoveryFile().deleteFile();
        recoveryWritten = false;
    }

    // WAV-Kopf nach Absturz reparieren (Groessenangaben aus der Dateilaenge)
    static bool repairWav (const File& f)
    {
        if (! f.existsAsFile()) return false;
        const int64 len = f.getSize();
        if (len < 44) return false;
        int64 dataPos = -1;
        {
            FileInputStream in (f);
            if (! in.openedOk()) return false;
            char id[5] = {};
            in.read (id, 4);
            if (String (id) != "RIFF") return false;
            in.readInt();
            in.read (id, 4);
            if (String (id) != "WAVE") return false;
            while (! in.isExhausted() && in.getPosition() + 8 <= len)
            {
                in.read (id, 4);
                const uint32 sz = (uint32) in.readInt();
                if (String (id) == "data") { dataPos = in.getPosition(); break; }
                in.setPosition (in.getPosition() + sz + (sz & 1));
            }
        }
        if (dataPos < 0) return false;
        const uint32 dataSize = (uint32) jmin<int64> (0xffffffffLL, len - dataPos);
        const uint32 riffSize = (uint32) jmin<int64> (0xffffffffLL, len - 8);
        FileOutputStream out (f);
        if (! out.openedOk()) return false;
        out.setPosition (4);
        out.writeInt ((int) riffSize);
        out.setPosition (dataPos - 4);
        out.writeInt ((int) dataSize);
        out.flush();
        return true;
    }

    // beim Start: Aufnahme nach Absturz wiederherstellen
    String recoverAfterCrash()
    {
        auto x = parseXML (recoveryFile());
        if (x == nullptr) return {};
        int restored = 0;
        for (auto* e : x->getChildWithTagNameIterator ("Take"))
        {
            const int i = e->getIntAttribute ("track", -1);
            const File wet (e->getStringAttribute ("wet")), dry (e->getStringAttribute ("dry"));
            repairWav (wet);
            repairWav (dry);
            if (i < 0 || i >= kMaxTracks || ! wet.existsAsFile()) continue;
            if (e->getBoolAttribute ("punch")) continue;   // Punch-Stueck bleibt als Datei im Ordner
            tracks[i]->dryFile = dry;
            loadTake (*tracks[i], wet, e->getStringAttribute ("start").getLargeIntValue());
            ++restored;
        }
        clearRecoveryMarker();
        return "Nach einem Absturz wiederhergestellt: " + String (restored) + " Aufnahme(n).";
    }

    //==============================================================================
    // Letzter Zustand (beim Beenden / nach jeder Aufnahme)
    void saveSetup()
    {
        auto root = createState (true);
        root->setTagName ("DTMHoster");
        if (preferredAudio != nullptr)
            root->addChildElement (new XmlElement (*preferredAudio));
        else if (auto st = deviceManager.createStateXml())
            root->addChildElement (st.release());
        root->setAttribute ("session", sessionDir.getFullPathName());
        root->setAttribute ("song", songName);
        root->setAttribute ("theme", uiTheme);
        root->setAttribute ("customTheme", uiCustomTheme);
        root->setAttribute ("eco", uiEco);
        root->setAttribute ("if2Type", second.wantType);
        root->setAttribute ("if2Name", second.wantName);
        root->setAttribute ("if2Buffer", second.wantBuffer);
        root->setAttribute ("if2Out", second.wantOutput);

        // Lied-Ordner immer mit aktualisieren
        if (isSavedSong()) writeSongFile();

        // relative Pfade im Setup als absolute speichern
        for (auto* e : root->getChildWithTagNameIterator ("Track"))
            for (auto* att : { "take", "dry" })
                if (e->hasAttribute (att) && ! File::isAbsolutePath (e->getStringAttribute (att)))
                    e->setAttribute (att, sessionDir.getChildFile (e->getStringAttribute (att)).getFullPathName());

        getSetupFile().getParentDirectory().createDirectory();
        root->writeTo (getSetupFile());
    }

    std::unique_ptr<XmlElement> readSetup() { return parseXML (getSetupFile()); }

    void applySetup (const XmlElement& root)
    {
        uiTheme = jlimit (0, 7, root.getIntAttribute ("theme", 0));
        uiCustomTheme = root.getStringAttribute ("customTheme");
        uiEco = root.getBoolAttribute ("eco", false);
        second.wantType = root.getStringAttribute ("if2Type");
        second.wantName = root.getStringAttribute ("if2Name");
        second.wantBuffer = root.getIntAttribute ("if2Buffer", 0);
        second.wantOutput = root.getBoolAttribute ("if2Out", false);
        const String s = root.getStringAttribute ("session");
        if (s.isNotEmpty()) sessionDir = File (s);
        songName = root.getStringAttribute ("song");
        applyState (root, true, sessionDir);
    }

private:
    TimeSliceThread diskThread { "DTM Disk" };
    TimeSliceThread writerThread { "DTM Writer" };
    static constexpr int kMaxIo = 64;
    std::atomic<int> preparedBlock { 0 };
    const float* secondIn[SecondInterface::kMaxCh] = {};      // nur Audio-Thread
    AudioBuffer<float> master;
    MidiBuffer liveMidi;
    bool deviceRunning = false;
    int seenCallbacks = 0;
    uint32 seenAt = 0;

    // Klick-Synthese (nur Audio-Thread)
    int clkPos = 0, clkLen = 0, clkType = 0;
    double clkF1 = 1000.0, clkF2 = 0.0, clkPh1 = 0.0, clkPh2 = 0.0;
    float clkAmp = 1.0f, clkPrevNoise = 0.0f;
    uint32 clkRng = 22222u;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Engine)
};
