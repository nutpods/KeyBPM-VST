#include <JuceHeader.h>
#include <atomic>
#include <cmath>
#include <vector>

// Passes audio through untouched and hands a mono copy to the window.
class KeyBpmProcessor : public juce::AudioProcessor
{
public:
    KeyBpmProcessor() : AudioProcessor (BusesProperties()
        .withInput ("In", juce::AudioChannelSet::stereo())
        .withOutput ("Out", juce::AudioChannelSet::stereo())) {}

    juce::AbstractFifo fifo { 1 << 20 };
    std::vector<float> ring = std::vector<float> (1 << 20);
    std::atomic<double> rate { 44100.0 };

    void prepareToPlay (double sr, int) override { rate = sr; }
    void releaseResources() override {}
    void processBlock (juce::AudioBuffer<float>& b, juce::MidiBuffer&) override
    {
        const int chans = b.getNumChannels();
        if (chans == 0) return;
        auto scope = fifo.write (b.getNumSamples());
        int n = 0;
        scope.forEach ([&] (int i)
        {
            float s = 0;
            for (int c = 0; c < chans; ++c) s += b.getSample (c, n);
            ring[(size_t) i] = s / (float) chans;
            ++n;
        });
    }

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "KeyBpm"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override {}
    void setStateInformation (const void*, int) override {}
};

class KeyBpmEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit KeyBpmEditor (KeyBpmProcessor& p) : AudioProcessorEditor (p), proc (p)
    {
        addAndMakeVisible (reset);
        reset.onClick = [this] { clear(); };
        clear();
        setSize (360, 260);
        startTimerHz (20);
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (juce::Colour (0xff1e1e24));
        g.setColour (juce::Colours::white);
        g.setFont (30.0f);
        g.drawText ("Key: " + keyText, 0, 20, getWidth(), 40, juce::Justification::centred);
        g.drawText ("BPM: " + bpmText, 0, 70, getWidth(), 40, juce::Justification::centred);
        g.setFont (14.0f);
        g.drawText ("Play the song. Press Reset before a new one.", 0, 120, getWidth(), 20, juce::Justification::centred);
        g.drawText (tempoAltText, 0, 195, getWidth(), 20, juce::Justification::centred);
        g.drawText (altText, 0, 150, getWidth(), 20, juce::Justification::centred);
        g.drawText (sharedText, 0, 175, getWidth(), 20, juce::Justification::centred);
    }

    void resized() override { reset.setBounds (130, 225, 100, 30); }

private:
    static constexpr int size = 8192, hop = 512, onsetSize = 1024;

    void clear()
    {
        proc.fifo.read (proc.fifo.getNumReady()); // discard queued audio
        window.assign (size, 0.0f);
        previous.assign (onsetSize / 2, 0.0f);
        onsets.clear();
        std::fill (std::begin (chroma), std::end (chroma), 0.0);
        count = 0;
        sr = proc.rate;
        keyText = bpmText = "--";
        altText = sharedText = tempoAltText = juce::String();
        repaint();
    }

    void timerCallback() override
    {
        if (std::abs (sr - proc.rate.load()) > 1.0) clear();
        {
            auto scope = proc.fifo.read (proc.fifo.getNumReady());
            scope.forEach ([this] (int i) { push (proc.ring[(size_t) i]); });
        }
        if (++ticks % 20 == 0) { estimateKey(); estimateTempo(); repaint(); }
    }

    void push (float s)
    {
        window[(size_t) (count % size)] = s;
        ++count;
        if (count % hop == 0) addOnset();
        if (count % 4096 == 0 && count >= size) addChroma();
    }

    // Copies the newest n samples, applies a Hann window and runs an FFT.
    std::vector<float> spectrum (juce::dsp::FFT& fft, int n)
    {
        std::vector<float> d ((size_t) n * 2, 0.0f);
        for (int i = 0; i < n; ++i)
        {
            const auto w = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * i / n);
            d[(size_t) i] = w * window[(size_t) ((count - n + i + size) % size)];
        }
        fft.performFrequencyOnlyForwardTransform (d.data());
        return d;
    }

    void addOnset()
    {
        auto d = spectrum (smallFft, onsetSize);
        float flux = 0;
        for (int k = 0; k < onsetSize / 2; ++k)
        {
            const float m = std::log1p (d[(size_t) k]);
            flux += juce::jmax (0.0f, m - previous[(size_t) k]);
            previous[(size_t) k] = m;
        }
        onsets.push_back (flux);
        if ((double) onsets.size() > 90.0 * sr / hop) onsets.erase (onsets.begin()); // last 90 s
    }

    void addChroma()
    {
        auto d = spectrum (bigFft, size);
        double frame[12] = {}, total = 0;
        for (int k = 1; k < size / 2; ++k)
        {
            const double f = k * sr / size;
            if (f < 65.0 || f > 2100.0) continue;
            const int note = (int) std::lround (69.0 + 12.0 * std::log2 (f / 440.0));
            frame[note % 12] += d[(size_t) k];
            total += d[(size_t) k];
        }
        if (total > 1.0) // skip silence
            for (int i = 0; i < 12; ++i) chroma[i] += frame[i] / total;
    }

    void estimateKey()
    {
        static const double profiles[2][12] = {
            { 6.35,2.23,3.48,2.33,4.38,4.09,2.52,5.19,2.39,3.66,2.29,2.88 },
            { 6.33,2.68,3.52,5.38,2.60,3.53,2.54,4.75,3.98,2.69,3.34,3.17 } };
        static const char* names[] = { "C","C#","D","D#","E","F","F#","G","G#","A","A#","B" };

        double mean = 0;
        for (double c : chroma) mean += c / 12.0;
        if (mean <= 0) return;

        double best = -2, second = -2;
        int bestKey = 0, secondKey = 0; // 0-11 major, 12-23 minor
        for (int mode = 0; mode < 2; ++mode)
        {
            double pm = 0;
            for (double v : profiles[mode]) pm += v / 12.0;
            for (int root = 0; root < 12; ++root)
            {
                double xy = 0, xx = 0, yy = 0;
                for (int i = 0; i < 12; ++i)
                {
                    const double x = chroma[i] - mean, y = profiles[mode][(i - root + 12) % 12] - pm;
                    xy += x * y; xx += x * x; yy += y * y;
                }
                const double r = xy / std::sqrt (xx * yy + 1e-12);
                const int key = mode * 12 + root;
                if (r > best) { second = best; secondKey = bestKey; best = r; bestKey = key; }
                else if (r > second) { second = r; secondKey = key; }
            }
        }

        auto name = [] (int key) { return juce::String (names[key % 12]) + (key < 12 ? " major" : " minor"); };
        // one bit per note in the key's scale (natural minor for minor keys)
        auto scale = [] (int key)
        {
            static const int steps[2][7] = { { 0,2,4,5,7,9,11 }, { 0,2,3,5,7,8,10 } };
            int mask = 0;
            for (int step : steps[key / 12]) mask |= 1 << ((key % 12 + step) % 12);
            return mask;
        };

        keyText = name (bestKey);
        altText = sharedText = juce::String();
        if (best - second > 0.1) return; // clear winner

        juce::String notes;
        int shared = 0;
        for (int i = 0; i < 12; ++i)
            if (scale (bestKey) & scale (secondKey) & (1 << i))
            {
                notes << names[i] << " ";
                ++shared;
            }
        altText = "Close second: " + name (secondKey);
        sharedText = juce::String (shared) + " shared notes: " + notes;
    }

    void estimateTempo()
    {
        const double fps = sr / hop;
        const int n = (int) onsets.size();
        if (n < fps * 16) return; // need 16 s

        double mean = 0;
        for (float v : onsets) mean += v / (double) n;

        auto corr = [&] (int lag)
        {
            double sum = 0;
            for (int i = lag; i < n; ++i) sum += (onsets[(size_t) i] - mean) * (onsets[(size_t) (i - lag)] - mean);
            return sum / (n - lag);
        };

        const int lo = (int) (fps * 60.0 / 300.0), hi = (int) (fps * 60.0 / 30.0);
        int bestLag = 0;
        double best = 0;
        for (int lag = lo; lag <= hi; ++lag)
        {
            // also score four beats later, which sharpens the estimate
            // gently favour common tempos, to limit half/double mistakes
            const double octaves = std::log2 (60.0 * fps / lag / 120.0);
            const double s = (corr (lag) + corr (lag * 4)) * std::exp (-0.5 * octaves * octaves);
            if (s > best) { best = s; bestLag = lag; }
        }
        if (bestLag == 0) return;

        // refine using the peak near four beats
        int peak = bestLag * 4;
        for (int l = bestLag * 4 - 3; l <= bestLag * 4 + 3; ++l)
            if (corr (l) > corr (peak)) peak = l;
        const double a = corr (peak - 1), b = corr (peak), c = corr (peak + 1);
        const double den = a - 2 * b + c;
        const double shift = den < 0 ? juce::jlimit (-0.5, 0.5, 0.5 * (a - c) / den) : 0.0;
        const double bpm = 240.0 * fps / (peak + shift);
        bpmText = juce::String (bpm, 1);
        tempoAltText = "Half: " + juce::String (bpm / 2, 1) + "   Double: " + juce::String (bpm * 2, 1);
    }

    KeyBpmProcessor& proc;
    juce::TextButton reset { "Reset" };
    juce::dsp::FFT bigFft { 13 }, smallFft { 10 };
    std::vector<float> window, previous, onsets;
    double chroma[12] = {}, sr = 44100.0;
    juce::int64 count = 0;
    int ticks = 0;
    juce::String keyText, bpmText, altText, sharedText, tempoAltText;
};

juce::AudioProcessorEditor* KeyBpmProcessor::createEditor() { return new KeyBpmEditor (*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new KeyBpmProcessor(); }
