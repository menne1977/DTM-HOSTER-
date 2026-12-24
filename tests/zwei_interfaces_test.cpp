// Ganzer Weg mit zwei nachgebauten Interfaces: Klick aus dem Haupt-Interface wird von beiden Interfaces
// "gehoert" und aufgenommen. In beiden Aufnahmen muss er genau auf dem Schlag sitzen.
#include "geraete.h"
#include "messen.h"

int main()
{
    ScopedJuceInitialiser_GUI g;
    Raum raum; std::atomic<bool> stecker { true };
    StringArray da { "Haupt", "Zweit" };
    TestGeraet* haupt = nullptr; TestGeraet* zweit = nullptr;
    auto mach = [&] (const String& n) -> AudioIODevice*
    {
        auto* d = new TestGeraet (n); d->raum = &raum;
        if (n == "Haupt") { d->sendet = true; d->latI = 190; d->latO = 210; haupt = d; }
        else { d->ppm = 90.0; d->latI = 170; d->stecker = &stecker; zweit = d; }
        return d;
    };
    auto e = std::make_unique<Engine>();
    auto typ = [&] { auto t = std::make_unique<TestTyp>(); t->mach = mach; t->liste = [&] { return da; }; return t; };
    e->deviceManager.addAudioDeviceType (typ()); e->second.types.addAudioDeviceType (typ());
    e->deviceManager.initialise (32, 32, nullptr, false);
    e->deviceManager.setCurrentAudioDeviceType ("Test", true);
    AudioDeviceManager::AudioDeviceSetup st; st.inputDeviceName = st.outputDeviceName = "Haupt"; st.sampleRate = 48000; st.bufferSize = 128;
    chk (e->deviceManager.setAudioDeviceSetup (st, true).isEmpty(), "Haupt-Interface offen");
    e->deviceManager.addAudioCallback (e.get());

    printf ("Zweites Interface:\n");
    e->second.wantType = "Test"; e->second.wantName = "Haupt";
    chk (e->openSecond().isNotEmpty() && ! e->second.isOpen(), "dasselbe Geraet zweimal wird abgelehnt");
    e->second.wantName = "Zweit"; e->second.wantOutput = true;
    auto er = e->openSecond(); chk (er.isEmpty(), "Zweites Interface offen " + er);
    chk (e->second.getInputNames().size() == 2, "2 Eingaenge gemeldet");
    Thread::sleep (400);
    chk (e->second.isRunning(), "laeuft und ist eingerastet");

    e->activeTracks = 3;
    for (int i = 0; i < 3; ++i) { e->tracks[i]->instrument = false; e->tracks[i]->midiOn = false; e->tracks[i]->gain = 0.0f; }
    e->tracks[0]->inCh = 0; e->tracks[1]->inCh = kSecondIn; e->tracks[2]->inCh = kSecondIn + 1;
    e->metOn = true; e->bpm = 240; e->metVol = 0.8f; e->masterGain = 1.0f;
    const double beat = 48000.0 * 60.0 / 240.0;

    printf ("Aufnahme mit beiden Interfaces (8 s):\n");
    e->tracks[0]->arm = e->tracks[1]->arm = true;
    er = e->record(); chk (er.isEmpty(), "Aufnahme gestartet " + er);
    Thread::sleep (8000);
    chk (zweit->outPeak > 0.05f, "Master kommt auch am zweiten Interface heraus");
    e->stop();
    pruefeLage (*e, 0, beat, 20, 0.2, 0.2, "Haupt-Interface");
    pruefeLage (*e, 1, beat, 20, 1.0, 1.5, "Zweites Interface");
    printf ("  Zusatz-Verzoegerung %.1f ms, Takt %+.0f ppm (wahr +90), Aussetzer %d\n", 1000 * e->second.getExtraDelay() / 48000, e->second.getPpm(), e->second.getDropouts());

    printf ("Punch auf dem zweiten Interface:\n");
    e->tracks[0]->arm = false; e->punchOn = true; e->punchIn = 96000; e->punchOut = 192000; e->preRoll = 1.0f;
    er = e->record(); chk (er.isEmpty(), "Punch gestartet " + er);
    while (e->position < 192000 + 48000) Thread::sleep (10);
    e->stop(); e->punchOn = false;
    chk (e->tracks[1]->takeFile.getFileName().contains ("zusammen"), "eingefuegt");
    pruefeLage (*e, 1, beat, 20, 1.0, 2.0, "nach dem Punch");

    printf ("Punch vor dem In-Punkt abgebrochen:\n");
    const auto vorher = e->tracks[1]->takeFile; const int pk = e->tracks[1]->peakEnd;
    e->punchOn = true; e->record(); Thread::sleep (200); e->stop(); e->punchOn = false;
    chk (e->tracks[1]->takeFile == vorher && e->tracks[1]->hasTake, "alte Aufnahme bleibt");
    chk (e->tracks[1]->peakEnd == pk && e->tracks[1]->peaks[(size_t) (144000 >> kPeakShift) + 3] >= 0.0f, "Wellenform bleibt");
    chk (e->tracks[1]->dryFile.existsAsFile(), "trockene Datei bleibt");

    printf ("Kabel ab waehrend der Aufnahme:\n");
    e->tracks[1]->arm = false; e->tracks[2]->arm = true; er = e->record(); chk (er.isEmpty(), "Aufnahme gestartet " + er);
    Thread::sleep (2000); stecker = false; Thread::sleep (1000); stecker = true; Thread::sleep (3000); e->stop();
    pruefeLage (*e, 2, beat, 12, 1.0, 2.0, "nach 1 s Ausfall wieder im Takt");

    printf ("Laenger abgesteckt:\n");
    e->tracks[2]->arm = false; stecker = false; da = { "Haupt" };
    bool tot = false; for (int i = 0; i < 40 && ! tot; ++i) { Thread::sleep (100); tot = e->secondNeedsReopen(); }
    chk (tot, "Ausfall wird erkannt");
    chk (e->openSecond().isNotEmpty(), "Neu verbinden meldet Fehler solange abgesteckt");
    chk (e->second.getInputNames().size() == 2 && e->tracks[1]->inCh == kSecondIn, "Eingaenge der Spuren bleiben gemerkt");
    da = { "Haupt", "Zweit" }; stecker = true; chk (e->openSecond().isEmpty(), "wieder verbunden"); Thread::sleep (400); chk (e->second.isRunning(), "laeuft wieder");

    printf ("Haupt-Interface auf 44,1 kHz umgestellt:\n");
    st.sampleRate = 44100; e->deviceManager.setAudioDeviceSetup (st, true); Thread::sleep (500);
    chk (e->takeRateMismatch(), "Warnung: Aufnahmen haben eine andere Samplerate");
    chk (e->second.isRunning() && e->second.getDropouts() < 3, "Zweites Interface laeuft weiter (wird umgerechnet)");
    chk (e->openSecond().isEmpty() && std::abs (e->second.getRate() - 44100.0) < 1.0, "Zweites Interface auf 44,1 kHz nachgezogen");

    printf ("Schnelles Umschalten:\n");
    for (int i = 0; i < 30; ++i) { e->second.wantBuffer = (i % 3 == 0) ? 64 : (i % 3 == 1 ? 256 : 0); e->second.wantOutput = i % 2 == 0; chk (e->openSecond().isEmpty(), "Wechsel " + String (i)); Thread::sleep (30); }
    e->second.disable(); chk (e->second.getInputNames().isEmpty(), "abgeschaltet");
    ignoreUnused (haupt);
    e.reset();
    printf ("Fehler: %d\n", bad);
    return bad;
}
