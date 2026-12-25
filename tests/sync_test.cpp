// Prueft: Plugin (DTM Drumcomputer VST3) startet bei Aufnahme/Play gleichzeitig mit dem Hoster.
// Aufruf: sync_test "Pfad/DTM Drumcomputer.vst3"
#include "../Source/Engine.h"
#include <cstdio>

struct Dev : public AudioIODevice
{
    Dev() : AudioIODevice ("t", "t") {}
    StringArray getOutputChannelNames() override { return { "L", "R" }; }
    StringArray getInputChannelNames() override { return { "1" }; }
    Array<double> getAvailableSampleRates() override { return { 48000.0 }; }
    Array<int> getAvailableBufferSizes() override { return { 256 }; }
    int getDefaultBufferSize() override { return 256; }
    String open (const BigInteger&, const BigInteger&, double, int) override { return {}; }
    void close() override {}
    bool isOpen() override { return true; }
    void start (AudioIODeviceCallback*) override {}
    void stop() override {}
    bool isPlaying() override { return true; }
    String getLastError() override { return {}; }
    int getCurrentBufferSizeSamples() override { return 256; }
    double getCurrentSampleRate() override { return 48000.0; }
    int getCurrentBitDepth() override { return 24; }
    BigInteger getActiveOutputChannels() const override { return 3; }
    BigInteger getActiveInputChannels() const override { return 1; }
    int getOutputLatencyInSamples() override { return 600; }
    int getInputLatencyInSamples() override { return 600; }
};

static void pump (int ms) { MessageManager::getInstance()->runDispatchLoopUntil (ms); }

int main (int argc, char** argv)
{
    ScopedJuceInitialiser_GUI gui;
    if (argc < 2) return 2;
    int fails = 0;
    auto check = [&] (bool ok, const char* what) { printf ("%s  %s\n", ok ? "ok    " : "FEHLER", what); if (! ok) ++fails; };

    Engine e;
    Dev dev;
    e.audioDeviceAboutToStart (&dev);

    VST3PluginFormat vst3;
    OwnedArray<PluginDescription> found;
    vst3.findAllTypesForFile (found, argv[1]);
    if (found.isEmpty()) { printf ("Plugin nicht gefunden\n"); return 2; }
    bool loaded = false; String err;
    e.loadPlugin (3, *found[0], [&] (const String& s) { loaded = true; err = s; });
    for (int i = 0; i < 300 && ! loaded; ++i) pump (100);
    check (loaded && err.isEmpty(), "Plugin geladen");
    pump (5000);                                   // Sounds laden

    AudioBuffer<float> out (2, 256), in (1, 256); in.clear();
    auto block = [&]
    {
        e.audioDeviceIOCallbackWithContext (in.getArrayOfReadPointers(), 1, out.getArrayOfWritePointers(), 2, 256, {});
        return out.getMagnitude (0, 256);
    };
    auto run = [&] (double sec) { float m = 0; for (int i = 0; i < (int) (sec * 48000 / 256); ++i) m = jmax (m, block()); return m; };
    // erster hoerbarer Zeitpunkt (Position des Hosters in Samples)
    auto onset = [&] (double sec) -> int64
    {
        for (int i = 0; i < (int) (sec * 48000 / 256); ++i)
        {
            const int64 p = e.position.load();
            block();
            for (int s = 0; s < 256; ++s) if (std::abs (out.getSample (0, s)) > 0.002f) return p + s;
        }
        return -1000000;
    };

    check (run (2.0) < 1.0e-4f, "ohne Play bleibt es still");
    run (40.0);                                    // lange Ruhe: Plugin darf schlafen und muss wieder aufwachen
    e.position = 0; e.play();
    int64 on = onset (2.0);
    printf ("       erster Ton bei Play: %lld Samples\n", (long long) on);
    check (on >= 0 && on < 1200, "Play: Drums starten sofort");
    e.stop(); run (3.0);
    check (run (1.0) < 1.0e-3f, "Stop: Drums halten an");

    e.tracks[3]->arm = true;
    e.countInBars = 1; e.metOn = false; e.clickOutCh = -1; e.metVol = 0.0f;   // Klick stumm, nur Drums messen
    e.position = 0;
    check (e.record().isEmpty(), "Aufnahme gestartet");
    on = onset (6.0);
    printf ("       erster Ton bei Aufnahme (nach 1 Takt Vorzaehler): %lld Samples\n", (long long) on);
    check (on >= 0 && on < 1200, "Aufnahme: Drums starten genau auf der Eins nach dem Vorzaehler");
    run (4.0);
    e.stop(); pump (500);
    check (e.tracks[3]->hasTake.load() && e.tracks[3]->takeStart == 0, "Aufnahme liegt am Liedanfang");
    printf ("       Datei: %s\n", e.tracks[3]->takeFile.getFullPathName().toRawUTF8());
    AudioFormatManager fm; fm.registerBasicFormats();
    if (std::unique_ptr<AudioFormatReader> r { fm.createReaderFor (e.tracks[3]->takeFile) })
    {
        AudioBuffer<float> b (2, 4800); r->read (&b, 0, 4800, 0, true, true);
        int first = -1; for (int i = 0; i < 4800; ++i) if (std::abs (b.getSample (0, i)) > 0.002f) { first = i; break; }
        printf ("       erster Ton in der Datei: %d Samples\n", first);
        check (first >= 0 && first < 1200, "Drums in der Aufnahme sitzen auf der Eins");
    }
    else check (false, "Datei lesbar");

    printf (fails == 0 ? "ALLES OK\n" : "%d FEHLER\n", fails);
    return fails;
}
