// Windows: zwei echte ASIO-Treiber (testasio.dll) gleichzeitig im DTM Hoster
#include "messen.h"

int main()
{
    ScopedJuceInitialiser_GUI g;
    auto warte = [] (int ms) { MessageManager::getInstance()->runDispatchLoopUntil (ms); };
    const String A = "DTM Test 1", B = "DTM Test 2";
    auto e = std::make_unique<Engine>();
    e->deviceManager.initialise (32, 32, nullptr, false);
    AudioIODeviceType* asio = nullptr;
    for (auto* t : e->deviceManager.getAvailableDeviceTypes()) { printf ("  Treiber-Art: %s\n", t->getTypeName().toRawUTF8()); if (t->getTypeName() == "ASIO") asio = t; }
    chk (asio != nullptr, "ASIO ist eingebaut"); if (asio == nullptr) return 1;
    asio->scanForDevices(); chk (asio->getDeviceNames().contains (A) && asio->getDeviceNames().contains (B), "beide Treiber gefunden: " + asio->getDeviceNames().joinIntoString (", "));

    e->deviceManager.setCurrentAudioDeviceType ("ASIO", true);
    AudioDeviceManager::AudioDeviceSetup st; st.inputDeviceName = st.outputDeviceName = A; st.sampleRate = 48000; st.bufferSize = 128;
    auto er = e->deviceManager.setAudioDeviceSetup (st, true); chk (er.isEmpty(), "Haupt-Interface offen " + er);
    e->deviceManager.addAudioCallback (e.get()); e->preferredAudio = e->deviceManager.createStateXml();
    e->second.wantType = "ASIO"; e->second.wantName = A; chk (e->openSecond().isNotEmpty(), "derselbe Treiber zweimal wird abgelehnt");
    e->second.wantName = B; e->second.wantOutput = true; er = e->openSecond(); chk (er.isEmpty(), "Zweites Interface offen " + er);
    warte (600); chk (e->second.isRunning(), "beide ASIO-Treiber laufen gleichzeitig");
    chk (e->second.getInputNames().joinIntoString (",") == "Eingang 1,Eingang 2", "Eingangs-Namen: " + e->second.getInputNames().joinIntoString (", "));
    chk (e->second.isOutputActive(), "Master-Ausgang am zweiten Interface aktiv");

    e->activeTracks = 2;
    for (int i = 0; i < 2; ++i) { auto& t = *e->tracks[i]; t.instrument = false; t.midiOn = false; t.gain = 0.0f; t.arm = true; }
    e->tracks[0]->inCh = 0; e->tracks[1]->inCh = kSecondIn;
    e->metOn = true; e->bpm = 240; e->metVol = 0.8f; e->masterGain = 1.0f;
    er = e->record(); chk (er.isEmpty(), "Aufnahme gestartet " + er); warte (8000); e->stop();
    const double beat = e->sampleRate * 0.25;
    pruefeLage (*e, 0, beat, 20, 0.5, 0.5, "Aufnahme Haupt-Interface");
    pruefeLage (*e, 1, beat, 20, 3.0, 2.0, "Aufnahme zweites Interface");
    printf ("  Zusatz-Verzoegerung %.1f ms, Takt %+.0f ppm (wahr +90), Aussetzer %d, verlorene Schreib-Bloecke %d\n", 1000 * e->second.getExtraDelay() / e->sampleRate, e->second.getPpm(), e->second.getDropouts(), e->diskDrops.load());

    for (int bs : { 256, 64, 128 })
    {
        st.bufferSize = bs; chk (e->deviceManager.setAudioDeviceSetup (st, true).isEmpty() && e->blockSize == bs, "Haupt-Puffer " + String (bs));
        chk (e->openSecond().isEmpty(), "Zweites Interface neu verbunden"); warte (500);
        chk (e->second.isRunning() && e->second.getBlock() == bs, "laeuft mit Puffer " + String (e->second.getBlock()));
    }
    st.sampleRate = 44100; chk (e->deviceManager.setAudioDeviceSetup (st, true).isEmpty(), "Haupt-Interface 44,1 kHz"); warte (500);
    chk (e->second.isRunning(), "Zweites Interface laeuft bei anderer Rate weiter");
    chk (e->openSecond().isEmpty() && std::abs (e->second.getRate() - 44100.0) < 1.0, "Zweites Interface nachgezogen");
    for (int i = 0; i < 8; ++i) { e->second.wantOutput = i % 2 == 0; er = e->openSecond(); warte (150); if (er.isNotEmpty() || ! e->second.isRunning()) chk (false, "Wechsel " + String (i) + " " + er); }
    // Tausch: das zweite wird Haupt-Interface
    e->second.close(); st.inputDeviceName = st.outputDeviceName = B; chk (e->deviceManager.setAudioDeviceSetup (st, true).isEmpty(), "Tausch: Treiber 2 als Haupt-Interface");
    chk (e->preferredMissing() && e->tryReopenPreferred() && e->deviceManager.getAudioDeviceSetup().outputDeviceName == A, "Wunsch-Interface automatisch zurueck");
    chk (e->openSecond().isEmpty(), "Zweites Interface wieder da"); warte (400); chk (e->second.isRunning(), "beide laufen wieder");
    e.reset();
    printf ("Fehler: %d\n", bad);
    return bad;
}
