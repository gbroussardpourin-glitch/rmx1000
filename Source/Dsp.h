#pragma once
#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_dsp/juce_dsp.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

// Briques DSP de RMX 1000 (tout est en C++ simple, sans dépendance externe).
namespace rmx
{
constexpr float kTwoPi = 6.28318530718f;

// Potard Isolate : 0 = coupé, 0.5 = neutre, 1 = +6 dB
inline float knobGain (float v)
{
    if (v < 0.5f) { const float t = v / 0.5f; return t * t * t; }
    return 1.0f + (v - 0.5f) * 2.0f;
}

//==============================================================================
struct Ring
{
    std::vector<float> buf;
    int size = 0, w = 0;

    void init (int n) { size = std::max (n, 8); buf.assign ((size_t) size, 0.0f); w = 0; }
    void write (float x) { buf[(size_t) w] = x; if (++w >= size) w = 0; }

    // lit d échantillons en arrière (d >= 1)
    float read (float d) const
    {
        float p = (float) w - d;
        while (p < 0.0f) p += (float) size;
        int i0 = (int) p;
        const float f = p - (float) i0;
        if (i0 >= size) i0 -= size;
        int i1 = i0 + 1; if (i1 >= size) i1 = 0;
        return buf[(size_t) i0] * (1.0f - f) + buf[(size_t) i1] * f;
    }
};

//==============================================================================
// Répétition (roll) : fige les derniers échantillons et les boucle.
struct Stutter
{
    Ring ring;
    bool frozen = false;
    int freezeStart = 0, len = 1, counter = 0;

    void init (int n) { ring.init (n); frozen = false; }

    float process (float x, bool active, int sliceLen)
    {
        if (! active) { ring.write (x); frozen = false; return x; }
        if (! frozen)
        {
            frozen = true;
            len = std::max (32, std::min (sliceLen, ring.size - 2));
            counter = 0;
            freezeStart = ring.w;
        }
        int idx = freezeStart - len + counter;
        while (idx < 0) idx += ring.size;
        const float y = ring.buf[(size_t) (idx % ring.size)];
        if (++counter >= len) counter = 0;
        return y;
    }
};

//==============================================================================
// Transposeur simple à deux têtes de lecture (pour Spiral Up / Spiral Down)
struct PitchShift
{
    Ring r;
    int grain = 2048;
    float phase = 0.0f;

    void init (double sr) { grain = (int) (sr * 0.06); r.init (grain * 2 + 16); phase = 0.0f; }

    float process (float x, float ratio)
    {
        r.write (x);
        phase += (1.0f - ratio) / (float) grain;
        phase -= std::floor (phase);
        float p2 = phase + 0.5f; p2 -= std::floor (p2);
        const float d1 = 1.0f + phase * (float) grain;
        const float d2 = 1.0f + p2 * (float) grain;
        const float w1 = 0.5f - 0.5f * std::cos (kTwoPi * phase);
        return r.read (d1) * w1 + r.read (d2) * (1.0f - w1);
    }
};

//==============================================================================
// ISOLATE FX : 3 bandes (Low < 300 Hz < Mid < 3 kHz < High)
struct IsoChannel
{
    juce::dsp::LinkwitzRileyFilter<float> lp, hp;
    Stutter st[3];
    float env[3] { 0.0f, 0.0f, 0.0f };
    float gate[3] { 1.0f, 1.0f, 1.0f };

    void prepare (double sr)
    {
        juce::dsp::ProcessSpec spec;
        spec.sampleRate = sr; spec.maximumBlockSize = 512; spec.numChannels = 1;
        lp.prepare (spec); hp.prepare (spec);
        lp.setType (juce::dsp::LinkwitzRileyFilterType::lowpass);
        hp.setType (juce::dsp::LinkwitzRileyFilterType::highpass);
        lp.setCutoffFrequency (300.0f);
        hp.setCutoffFrequency (3000.0f);
        lp.reset(); hp.reset();
        for (auto& s : st) s.init ((int) (sr * 2.5));
    }

    float process (float x, int mode, const float* k, float phase8, float beatSamples)
    {
        const float low = lp.processSample (0, x);
        const float high = hp.processSample (0, x);
        const float bands[3] { low, x - low - high, high };
        float out = 0.0f;
        for (int b = 0; b < 3; ++b)
            out += band (b, bands[b], mode, k[b], phase8, beatSamples);
        return out;
    }

private:
    float band (int b, float x, int mode, float k, float phase8, float beatSamples)
    {
        switch (mode)
        {
            case 0: // Isolator : coupe / booste chaque bande
                return x * knobGain (k);

            case 1: // Cut/Add : à gauche on coupe, à droite on ajoute (boost + harmoniques)
            {
                if (k <= 0.5f) return x * knobGain (k);
                const float a = (k - 0.5f) * 2.0f;
                return x * (1.0f + a) + a * 0.5f * std::tanh (3.0f * x);
            }

            case 2: // Trans/Roll : à gauche "transformer" (hachage), à droite "roll" (répétition)
            {
                if (k <= 0.5f)
                {
                    const float d = (0.5f - k) * 2.0f;
                    st[b].process (x, false, 0);
                    return x * (phase8 < 0.5f ? 1.0f : 1.0f - d);
                }
                const float r = (k - 0.5f) * 2.0f;
                const bool active = r > 0.06f;
                const float slice = beatSamples * (r < 0.5f ? 0.5f : (r < 0.85f ? 0.25f : 0.125f));
                const float y = st[b].process (x, active, (int) slice);
                if (! active) return x;
                return x + (y - x) * std::min (1.0f, r * 2.0f);
            }

            default: // Gate/Drive : à gauche "gate" (coupe sous un seuil), à droite "drive" (saturation)
            {
                if (k <= 0.5f)
                {
                    const float thr = (0.5f - k) * 2.0f * 0.15f;
                    const float ax = std::fabs (x);
                    env[b] += (ax - env[b]) * (ax > env[b] ? 0.01f : 0.0005f);
                    const float target = env[b] > thr ? 1.0f : 0.0f;
                    gate[b] += (target - gate[b]) * 0.01f;
                    return x * gate[b];
                }
                const float d = 1.0f + (k - 0.5f) * 2.0f * 14.0f;
                return std::tanh (x * d) / (1.0f + (d - 1.0f) * 0.25f);
            }
        }
    }
};

//==============================================================================
// SCENE FX (types 1..10, sauf 5 et 10 = reverbs, gérées par juce::Reverb)
//  1 BPF Echo  2 Echo  3 Noise  4 Spiral Up  5 Reverb Up
//  6 HPF Echo  7 LPF Echo  8 Crush Echo  9 Spiral Down  10 Reverb Down
struct SceneChannel
{
    Ring delay;
    juce::dsp::StateVariableTPTFilter<float> f;
    PitchShift ps;
    juce::Random rnd;
    float crushHold = 0.0f, crushQ = 1024.0f;
    int crushCount = 0, crushN = 1;

    void prepare (double sr)
    {
        delay.init ((int) (sr * 4.6));
        juce::dsp::ProcessSpec spec;
        spec.sampleRate = sr; spec.maximumBlockSize = 512; spec.numChannels = 1;
        f.prepare (spec); f.reset();
        ps.init (sr);
        crushHold = 0.0f; crushCount = 0;
    }

    void setup (int type, float a)
    {
        using T = juce::dsp::StateVariableTPTFilterType;
        switch (type)
        {
            case 1: f.setType (T::bandpass); f.setCutoffFrequency (300.0f * std::pow (20.0f, a));  f.setResonance (1.4f); break;
            case 3: f.setType (T::highpass); f.setCutoffFrequency (300.0f * std::pow (25.0f, a));  f.setResonance (0.9f); break;
            case 6: f.setType (T::highpass); f.setCutoffFrequency (100.0f * std::pow (60.0f, a));  f.setResonance (0.8f); break;
            case 7: f.setType (T::lowpass);  f.setCutoffFrequency (12000.0f * std::pow (0.03f, a)); f.setResonance (0.8f); break;
            default: break;
        }
        crushN = 1 + (int) (a * 10.0f);
        crushQ = std::pow (2.0f, 10.0f - 6.0f * a);
    }

    // renvoie le signal "effet" déjà dosé (à ajouter au signal sec)
    float process (float x, int type, float a, float dSamp, float depth)
    {
        if (type == 3) // Noise : bruit blanc filtré qui monte
        {
            const float nz = rnd.nextFloat() * 2.0f - 1.0f;
            return f.processSample (0, nz) * a * (0.25f + 0.6f * depth);
        }

        const float d = delay.read (dSamp);
        float s = d;
        switch (type)
        {
            case 1: case 6: case 7: s = f.processSample (0, s); break;
            case 8:
                if (++crushCount >= crushN) { crushCount = 0; crushHold = std::round (s * crushQ) / crushQ; }
                s = crushHold;
                break;
            case 4: s = ps.process (s, 2.0f); break;
            case 9: s = ps.process (s, 0.5f); break;
            default: break;
        }
        const float fb = 0.3f + 0.55f * depth;
        delay.write (x + s * fb);
        return d * a;
    }
};

//==============================================================================
// RELEASE FX : 0 Vinyl Brake, 1 Echo, 2 Back Spin
struct ReleaseChannel
{
    Ring rb, echo;
    double sr = 44100.0, tcount = 0.0;
    float lag = 1.0f, w = 0.0f, eDelay = 22050.0f, atkC = 0.01f, relC = 0.001f;
    bool was = false;

    void prepare (double s)
    {
        sr = s;
        rb.init ((int) (s * 5.0));
        echo.init ((int) (s * 4.6));
        lag = 1.0f; w = 0.0f; tcount = 0.0; was = false;
        atkC = 1.0f - std::exp (-1.0f / (float) (0.004 * s));
        relC = 1.0f - std::exp (-1.0f / (float) (0.04 * s));
    }

    float process (float x, bool active, int type, float spb)
    {
        rb.write (x);
        if (active && ! was) { tcount = 0.0; lag = 1.0f; }
        was = active;

        if (! active) eDelay = std::min (spb * 0.5f, (float) echo.size - 4.0f);
        const float e = echo.read (std::max (eDelay, 32.0f));
        echo.write (active && type == 1 ? e * 0.8f : x);

        const float tt = (float) (tcount / sr);
        if (active) tcount += 1.0;

        float fx = 0.0f;
        if (active || w > 0.0005f)
        {
            const float maxLag = (float) rb.size - 4.0f;
            if (type == 0) // Vinyl Brake : ralentit jusqu'à l'arrêt
            {
                const float s = std::max (0.0f, 1.0f - tt / 1.0f);
                if (active) lag = std::min (maxLag, lag + (1.0f - s));
                fx = rb.read (lag) * s;
            }
            else if (type == 2) // Back Spin : rembobinage rapide
            {
                const float s = tt < 0.15f ? 1.0f - (tt / 0.15f) * 3.5f : -2.5f;
                const float g = tt < 0.7f ? 1.0f : std::max (0.0f, 1.0f - (tt - 0.7f) / 0.25f);
                if (active) lag = std::min (maxLag, lag + (1.0f - s));
                fx = rb.read (lag) * g;
            }
            else // Echo : la musique est coupée, seul l'écho continue
            {
                fx = e;
            }
        }

        w += ((active ? 1.0f : 0.0f) - w) * (active ? atkC : relC);
        return x * (1.0f - w) + fx * w;
    }
};

//==============================================================================
// X-PAD : sons intégrés générés par le plugin (0 Kick, 1 Snare, 2 Clap, 3 Hi-Hat)
struct Voice
{
    const std::vector<float>* s = nullptr;
    double pos = 0.0, rate = 1.0;
    bool on = false;

    float next()
    {
        if (! on || s == nullptr) return 0.0f;
        const int i = (int) pos;
        if (i + 1 >= (int) s->size()) { on = false; return 0.0f; }
        const float f = (float) (pos - (double) i);
        const float y = (*s)[(size_t) i] * (1.0f - f) + (*s)[(size_t) i + 1] * f;
        pos += rate;
        return y;
    }
};

inline std::vector<float> makeSample (int which, double sr)
{
    uint32_t seed = 12345u + (uint32_t) which * 777u;
    auto noise = [&seed]() { seed = seed * 1664525u + 1013904223u; return (float) (int32_t) seed / 2147483648.0f; };

    const double len = which == 0 ? 0.45 : which == 1 ? 0.30 : which == 2 ? 0.35 : 0.14;
    const int n = (int) (len * sr);
    std::vector<float> o ((size_t) n, 0.0f);
    double ph = 0.0;
    float l1 = 0.0f, l2 = 0.0f;
    const double tp = 6.283185307179586;

    for (int i = 0; i < n; ++i)
    {
        const double t = (double) i / sr;
        float y = 0.0f;

        if (which == 0) // Kick
        {
            const double f = 45.0 + 150.0 * std::exp (-t * 28.0);
            ph += tp * f / sr;
            y = (float) (std::sin (ph) * std::exp (-t * 7.5));
            if (t < 0.003) y += noise() * 0.4f * (float) (1.0 - t / 0.003);
            y = std::tanh (y * 1.7f);
        }
        else if (which == 1) // Snare
        {
            const float nz = noise(); const float hp = nz - l1; l1 = nz;
            y = (float) (std::sin (tp * 185.0 * t) * std::exp (-t * 28.0) * 0.55
                       + std::sin (tp * 330.0 * t) * std::exp (-t * 35.0) * 0.25)
                + hp * 0.45f * (float) std::exp (-t * 16.0);
        }
        else if (which == 2) // Clap : 3 salves rapprochées puis une queue
        {
            const float nz = noise();
            l1 += (nz - l1) * 0.35f; l2 += (l1 - l2) * 0.05f;
            const float bp = l1 - l2;
            double e;
            if (t < 0.033) { const double k = std::floor (t / 0.011); e = std::exp (-(t - k * 0.011) * 220.0); }
            else e = 0.9 * std::exp (-(t - 0.033) * 14.0);
            y = bp * (float) e * 2.6f;
        }
        else // Hi-Hat fermé
        {
            const float nz = noise(); const float h1 = nz - l1; l1 = nz;
            const float h2 = h1 - l2; l2 = h1;
            y = h2 * 0.7f * (float) std::exp (-t * 50.0);
        }
        o[(size_t) i] = y;
    }

    float peak = 0.0001f;
    for (auto v : o) peak = std::max (peak, std::fabs (v));
    const int fade = (int) (0.005 * sr);
    for (int i = 0; i < n; ++i)
    {
        float g = 0.9f / peak;
        if (i > n - fade) g *= (float) (n - i) / (float) fade;
        o[(size_t) i] *= g;
    }
    return o;
}
} // namespace rmx
