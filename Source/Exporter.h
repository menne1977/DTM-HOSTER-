#pragma once
#include "Engine.h"

struct ExportItem
{
    String name;
    File file;
    int64 start = 0;
    float gain = 1.0f;
    bool mute = false;
    float pan = 0.0f;
};

inline File findLame()
{
    auto exe = File::getSpecialLocation (File::currentExecutableFile);
    auto app = File::getSpecialLocation (File::currentApplicationFile);
    Array<File> c;
   #if JUCE_WINDOWS
    c.add (exe.getParentDirectory().getChildFile ("lame.exe"));
    c.add (File ("C:\\Program Files (x86)\\Lame For Audacity\\lame.exe"));
    c.add (File ("C:\\Program Files\\Lame\\lame.exe"));
    c.add (File ("C:\\ProgramData\\chocolatey\\bin\\lame.exe"));
   #else
    c.add (exe.getParentDirectory().getChildFile ("lame"));
    c.add (app.getChildFile ("Contents/Resources/lame"));
    c.add (File ("/opt/homebrew/bin/lame"));
    c.add (File ("/usr/local/bin/lame"));
    c.add (File ("/usr/bin/lame"));
   #endif
    for (auto& f : c)
        if (f.existsAsFile()) return f;
    return {};
}

// Schreibt pro Spur eine Mono- und eine Stereo-Datei sowie einen Mixdown.
class ExportJob : public ThreadWithProgressWindow
{
public:
    ExportJob (Array<ExportItem> itemsIn, File outDirIn, bool wavIn, bool mp3In, File lameIn)
        : ThreadWithProgressWindow ("Export laeuft...", true, true),
          items (std::move (itemsIn)), outDir (outDirIn), wav (wavIn), mp3 (mp3In), lame (lameIn) {}

    String error;
    StringArray written;
    File outputDir() const { return outDir; }
    std::function<void (ExportJob&)> onDone;

    // laeuft ohne Modal-Schleife; das Objekt loescht sich danach selbst
    void threadComplete (bool cancelled) override
    {
        if (cancelled && error.isEmpty()) error = "Abgebrochen.";
        if (onDone) onDone (*this);
        delete this;
    }

    void run() override
    {
        outDir.createDirectory();
        WavAudioFormat wavFmt;
        std::unique_ptr<LAMEEncoderAudioFormat> lameFmt;
        int mp3Quality = 0;
        if (mp3)
        {
            lameFmt = std::make_unique<LAMEEncoderAudioFormat> (lame);
            auto q = lameFmt->getQualityOptions();
            for (int i = 0; i < q.size(); ++i)
                if (q[i].startsWith ("320")) mp3Quality = i;
        }

        struct Reader { ExportItem item; std::unique_ptr<AudioFormatReader> r; };
        OwnedArray<Reader> readers;
        double sr = 0.0;
        int64 total = 0;
        for (auto& it : items)
        {
            auto* rd = new Reader();
            rd->item = it;
            rd->r.reset (wavFmt.createReaderFor (it.file.createInputStream().release(), true));
            if (rd->r == nullptr) { delete rd; continue; }
            if (sr == 0.0) sr = rd->r->sampleRate;
            total = jmax (total, it.start + rd->r->lengthInSamples);
            readers.add (rd);
        }
        if (readers.isEmpty() || total <= 0) { error = "Keine Aufnahmen zum Exportieren."; return; }

        struct Out { std::unique_ptr<AudioFormatWriter> w; };
        // pro Spur: [mono wav, stereo wav, mono mp3, stereo mp3]
        OwnedArray<Out> outs; // index = reader*4 + k, plus 4 fuer Mixdown
        auto make = [&] (const String& base, bool mono, bool isMp3) -> std::unique_ptr<AudioFormatWriter>
        {
            auto f = outDir.getChildFile (base + (mono ? "_mono" : "_stereo") + (isMp3 ? ".mp3" : ".wav"));
            std::unique_ptr<FileOutputStream> os (f.createOutputStream());
            if (os == nullptr) return nullptr;
            AudioFormatWriter* w = isMp3
                ? lameFmt->createWriterFor (os.get(), sr, mono ? 1 : 2, 16, {}, mp3Quality)
                : wavFmt.createWriterFor (os.get(), sr, mono ? 1 : 2, 24, {}, 0);
            if (w == nullptr) return nullptr;
            os.release();
            written.add (f.getFileName());
            return std::unique_ptr<AudioFormatWriter> (w);
        };

        for (auto* rd : readers)
        {
            const String base = File::createLegalFileName (rd->item.name);
            for (int k = 0; k < 4; ++k)
            {
                auto* o = new Out();
                const bool mono = (k % 2 == 0);
                const bool isMp3 = (k >= 2);
                if ((isMp3 && mp3) || (! isMp3 && wav)) o->w = make (base, mono, isMp3);
                outs.add (o);
            }
        }
        // Mixdown (nur stereo)
        std::unique_ptr<AudioFormatWriter> mixWav, mixMp3;
        if (wav) mixWav = make ("Mixdown", false, false);
        if (mp3) mixMp3 = make ("Mixdown", false, true);

        const int chunk = 32768;
        AudioBuffer<float> in (2, chunk), mono (1, chunk), mix (2, chunk);
        for (int64 pos = 0; pos < total; pos += chunk)
        {
            if (threadShouldExit()) { error = "Abgebrochen."; return; }
            setProgress ((double) pos / (double) total);
            const int n = (int) jmin<int64> (chunk, total - pos);
            mix.clear();

            for (int ri = 0; ri < readers.size(); ++ri)
            {
                auto& rd = *readers[ri];
                in.clear();
                rd.r->read (&in, 0, n, pos - rd.item.start, true, true);

                mono.clear();
                mono.addFrom (0, 0, in, 0, 0, n, 0.5f);
                mono.addFrom (0, 0, in, 1, 0, n, 0.5f);

                if (auto* w = outs[ri * 4 + 0]->w.get()) w->writeFromAudioSampleBuffer (mono, 0, n);
                if (auto* w = outs[ri * 4 + 1]->w.get()) w->writeFromAudioSampleBuffer (in, 0, n);
                if (auto* w = outs[ri * 4 + 2]->w.get()) w->writeFromAudioSampleBuffer (mono, 0, n);
                if (auto* w = outs[ri * 4 + 3]->w.get()) w->writeFromAudioSampleBuffer (in, 0, n);

                if (! rd.item.mute)
                    for (int c = 0; c < 2; ++c)
                    {
                        const float pn = rd.item.pan;
                        const float pg = c == 0 ? (pn > 0.0f ? 1.0f - pn : 1.0f) : (pn < 0.0f ? 1.0f + pn : 1.0f);
                        mix.addFrom (c, 0, in, c, 0, n, rd.item.gain * pg);
                    }
            }
            if (mixWav != nullptr) mixWav->writeFromAudioSampleBuffer (mix, 0, n);
            if (mixMp3 != nullptr) mixMp3->writeFromAudioSampleBuffer (mix, 0, n);
        }

        setStatusMessage ("Schliesse Dateien (MP3 wird umgewandelt)...");
        outs.clear();
        mixWav.reset();
        mixMp3.reset();
    }

private:
    Array<ExportItem> items;
    File outDir;
    bool wav, mp3;
    File lame;
};
