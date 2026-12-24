#pragma once
#include "../Source/Engine.h"
#include <cstdio>

static int bad = 0;
static void chk (bool ok, const String& m) { printf ("%s %s\n", ok ? "  ok    " : "  FEHLER", m.toRawUTF8()); fflush (stdout); if (! ok) ++bad; }

// Lage der aufgenommenen Klicks gegenueber den Schlaegen in ms: Mittelwert und groesste Abweichung davon.
// Ein einzelner Ausreisser zaehlt nicht (Klick genau in einem Aussetzer).
static bool lage (Engine& e, int tr, double beat, double& mittel, double& streu, int& anzahl)
{
    mittel = streu = 0.0; anzahl = 0;
    auto& t = *e.tracks[tr]; auto r = Engine::openWav (t.takeFile); if (r == nullptr) return false;
    AudioBuffer<float> b (2, (int) r->lengthInSamples); r->read (&b, 0, b.getNumSamples(), 0, true, true);
    const float* x = b.getReadPointer (0); Array<double> off;
    for (int k = 1; ; ++k)
    {
        const int64 c = (int64) (k * beat) - t.takeStart; int at = -1;
        if (c + 2400 >= b.getNumSamples()) break;
        for (int64 i = jmax<int64> (0, c - 2400); i < c + 2400; ++i) if (std::abs (x[i]) > 0.02f) { at = (int) i; break; }
        if (at >= 0) off.add ((at - (double) c) * 1000.0 / e.sampleRate);
    }
    anzahl = off.size(); if (anzahl < 4) return false;
    off.sort(); const double med = off[anzahl / 2];
    if (std::abs (off.getLast() - med) > std::abs (off.getFirst() - med)) off.removeLast(); else off.remove (0);
    double s = 0; for (double o : off) { s += o; streu = jmax (streu, std::abs (o - med)); }
    mittel = s / off.size(); return true;
}

static void pruefeLage (Engine& e, int tr, double beat, int mind, double maxVersatz, double maxStreu, const String& text)
{
    double m = 0, s = 0; int n = 0; const bool da = lage (e, tr, beat, m, s, n);
    chk (da && n >= mind && std::abs (m) <= maxVersatz && s <= maxStreu,
         text + ": " + String (n) + " Klicks, Versatz " + String (m, 2) + " ms, groesste Abweichung " + String (s, 2) + " ms");
}
