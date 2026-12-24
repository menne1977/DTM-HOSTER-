// Prueft den Taktabgleich (ClockBridge) mit simulierten Geraeten: verschiedene Takte, Puffer und Zeit-Zittern.
#include "../Source/SecondInterface.h"
#include <random>
#include <cstdio>
#include <complex>

struct Fall { const char* name; double srcRate, dstRate, ppm; int srcBlock, dstBlock; double jitterMs; };

static bool lauf (const Fall& f, double freq, double sekunden)
{
    ClockBridge br;
    br.prepare (1, f.srcRate, f.dstRate, f.srcBlock);
    std::mt19937 rng (42);
    std::uniform_real_distribution<double> uni (0.0, 1.0);
    const double tps = (double) Time::getHighResolutionTicksPerSecond();
    const double realSrc = f.srcRate * (1.0 + f.ppm * 1e-6);     // wahrer Takt des zweiten Geraets
    std::vector<float> a ((size_t) f.srcBlock), b ((size_t) f.dstBlock);
    const float* in[1] = { a.data() }; float* out[1] = { b.data() };
    int64 ns = 0, nd = 0;
    auto jit = [&] { const double u = uni (rng); return f.jitterMs * 1e-3 * u * u * u; };   // meist puenktlich, selten spaet
    double tS = f.srcBlock / realSrc + 0.0013 + jit(), tD = f.dstBlock / f.dstRate + jit();
    std::vector<float> rec;
    std::vector<double> errs;
    double maxErr = 0;
    while (nd < (int64) (sekunden * f.dstRate))
    {
        if (tS <= tD)
        {
            for (int i = 0; i < f.srcBlock; ++i) a[(size_t) i] = 0.5f * (float) std::sin (2.0 * M_PI * freq * (double) (ns + i) / realSrc);
            br.push (in, 1, f.srcBlock, (int64) (tS * tps) + 1);
            ns += f.srcBlock;
            tS = (double) (ns + f.srcBlock) / realSrc + 0.0013 + jit();
        }
        else
        {
            br.pull (out, 1, f.dstBlock, (int64) (tD * tps) + 1);
            rec.insert (rec.end(), b.begin(), b.end());
            nd += f.dstBlock;
            tD = (double) (nd + f.dstBlock) / f.dstRate + jit();
            if (nd > (int64) (20 * f.dstRate)) maxErr = std::max (maxErr, std::abs (br.lagErrorSamples()));
        }
    }
    // Phasenlage der Sinus-Schwingung in 5-ms-Fenstern: zeigt Zeit-Wackeln und Abdriften.
    // Was danach uebrig bleibt, sind echte Stoerungen (Knackser, Rauschen des Umrechnens) = SNR
    const int W = (int) (0.005 * f.dstRate);
    const size_t s0 = (size_t) (20.0 * f.dstRate);
    double pMin = 1e9, pMax = -1e9, noise = 0, sig = 0, last = 0; bool first = true; float peakJump = 0;
    for (size_t p = s0; p + (size_t) W < rec.size(); p += (size_t) W)
    {
        double ss = 0, cc = 0, sc = 0, xs = 0, xc = 0;
        for (int i = 0; i < W; ++i)
        {
            const double ph = 2.0 * M_PI * freq * (double) (p + (size_t) i) / f.dstRate, s = std::sin (ph), c = std::cos (ph), x = rec[p + (size_t) i];
            ss += s * s; cc += c * c; sc += s * c; xs += x * s; xc += x * c;
        }
        const double det = ss * cc - sc * sc, A = (xs * cc - xc * sc) / det, B = (xc * ss - xs * sc) / det;
        double ph = std::atan2 (B, A);
        if (! first) { while (ph - last > M_PI) ph -= 2 * M_PI; while (ph - last < -M_PI) ph += 2 * M_PI; }
        last = ph; first = false;
        pMin = std::min (pMin, ph); pMax = std::max (pMax, ph);
        for (int i = 0; i < W; ++i)
        {
            const double q = 2.0 * M_PI * freq * (double) (p + (size_t) i) / f.dstRate, y = A * std::sin (q) + B * std::cos (q), e = rec[p + (size_t) i] - y;
            sig += y * y; noise += e * e;
        }
    }
    for (size_t i = s0 + 1; i < rec.size(); ++i) peakJump = std::max (peakJump, std::abs (rec[i] - rec[i - 1]));
    const double wackeln = (pMax - pMin) / (2.0 * M_PI * freq) * 1e6;           // Mikrosekunden Spitze-Spitze
    const double snr = 10.0 * std::log10 (sig / jmax (1e-30, noise));
    const double soll = 0.5 * 2.0 * M_PI * freq / f.dstRate;
    const bool ok = br.getDropouts() <= 3 && snr > (f.jitterMs >= 1.0 ? 55.0 : 60.0) && wackeln < 400.0 && peakJump < soll * 1.1 && std::abs (br.getPpm() - f.ppm) < 60.0;
    printf ("%-34s %5.0f Hz  Verzoegerung %5.2f ms  ppm %+6.1f (wahr %+4.0f)  Wackeln %6.1f us  SNR %5.1f dB  Aussetzer %d  %s\n",
            f.name, freq, 1000.0 * br.getLag() / f.dstRate, br.getPpm(), f.ppm, wackeln, snr, br.getDropouts(), ok ? "ok" : "FEHLER");
    return ok;
}

int main()
{
    const Fall faelle[] = {
        { "48k 128/128 gleich schnell",       48000, 48000,    0, 128, 128, 0.3 },
        { "48k 128/128 +80 ppm",              48000, 48000,   80, 128, 128, 0.3 },
        { "48k 128/128 -150 ppm, unruhig",    48000, 48000, -150, 128, 128, 1.5 },
        { "48k 64/64 +50 ppm",                48000, 48000,   50,  64,  64, 0.3 },
        { "48k 256/128 +50 ppm",              48000, 48000,   50, 256, 128, 0.3 },
        { "48k 128/256 -50 ppm",              48000, 48000,  -50, 128, 256, 0.3 },
        { "48k 480/128 (Windows Audio)",      48000, 48000,   30, 480, 128, 1.0 },
        { "44.1k -> 48k, 128/128",            44100, 48000,   40, 128, 128, 0.3 },
        { "48k -> 44.1k, 128/128",            48000, 44100,   40, 128, 128, 0.3 },
        { "96k -> 48k, 256/128",              96000, 48000,   40, 256, 128, 0.3 },
    };
    int bad = 0;
    for (auto& f : faelle) for (double fr : { 440.0, 5000.0 }) if (! lauf (f, fr, 60.0)) ++bad;
    if (! lauf ({ "48k 128/128 +80 ppm, 30 Minuten", 48000, 48000, 80, 128, 128, 0.3 }, 1000.0, 1800.0)) ++bad;
    printf ("Fehler: %d\n", bad);
    return bad;
}
