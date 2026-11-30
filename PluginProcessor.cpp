#include "PluginProcessor.h"
#include "PluginEditor.h"

using namespace juce;

static const double kDiv[5]   = { 1.0, 2.0, 4.0, 8.0, 16.0 };          // répétitions par temps (zones du X-PAD)
static const float  kTimes[6] = { 0.25f, 0.5f, 0.75f, 1.0f, 1.5f, 2.0f }; // temps d'écho (en temps) via Sub Parameter 1

AudioProcessorValueTreeState::ParameterLayout RmxProcessor::createLayout()
{
    AudioProcessorValueTreeState::ParameterLayout l;

    auto f01 = [] (const char* id, const char* name, float def)
    {
        return std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name, NormalisableRange<float> (0.0f, 1.0f, 0.001f), def);
    };

    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "inLevel", 1 },  "Input Level",  NormalisableRange<float> (-24.0f, 12.0f, 0.1f), 0.0f));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "outLevel", 1 }, "Output Level", NormalisableRange<float> (-24.0f, 12.0f, 0.1f), 0.0f));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { "fxSource", 1 }, "FX Source", StringArray { "Input", "X-PAD" }, 0));

    l.add (std::make_unique<AudioParameterChoice> (ParameterID { "isoMode", 1 }, "Isolate FX",
                                                   StringArray { "Isolator", "Cut/Add", "Trans/Roll", "Gate/Drive" }, 0));
    l.add (f01 ("isoLow",  "Isolate Low",  0.5f));
    l.add (f01 ("isoMid",  "Isolate Mid",  0.5f));
    l.add (f01 ("isoHigh", "Isolate High", 0.5f));

    l.add (std::make_unique<AudioParameterChoice> (ParameterID { "scene", 1 }, "Scene FX",
                                                   StringArray { "Off", "BPF Echo", "Echo", "Noise", "Spiral Up", "Reverb Up",
                                                                 "HPF Echo", "LPF Echo", "Crush Echo", "Spiral Down", "Reverb Down" }, 0));
    l.add (f01 ("sceneAmt", "Scene FX Level", 0.5f));
    l.add (f01 ("sub1", "Sub Parameter 1 (Time)", 0.5f));
    l.add (f01 ("sub2", "Sub Parameter 2 (Depth)", 0.5f));

    l.add (std::make_unique<AudioParameterChoice> (ParameterID { "xpadSound", 1 }, "X-PAD FX",
                                                   StringArray { "Roll", "Kick", "Snare", "Clap", "Hi-Hat" }, 1));
    l.add (f01 ("xpadLevel", "X-PAD Level", 0.7f));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "xpadPitch", 1 }, "X-PAD Pitch", NormalisableRange<float> (-12.0f, 12.0f, 0.01f), 0.0f));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { "padTouch", 1 }, "X-PAD Touch", false));
    l.add (f01 ("padX", "X-PAD Position X (Roll)", 0.5f));
    l.add (f01 ("padY", "X-PAD Position Y (Pitch)", 0.5f));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { "xpadHold", 1 }, "X-PAD Hold", false));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { "quantize", 1 }, "Quantize", true));

    l.add (std::make_unique<AudioParameterBool> (ParameterID { "relOn", 1 }, "Release FX", false));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { "relType", 1 }, "Release FX Type",
                                                   StringArray { "Vinyl Brake", "Echo", "Back Spin" }, 0));
    return l;
}

RmxProcessor::RmxProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "RMX1000", createLayout())
{
    auto g = [this] (const char* id) { return apvts.getRawParameterValue (id); };
    pIn = g ("inLevel"); pOut = g ("outLevel"); pSrc = g ("fxSource"); pIsoMode = g ("isoMode");
    pLow = g ("isoLow"); pMid = g ("isoMid"); pHigh = g ("isoHigh");
    pScene = g ("scene"); pAmt = g ("sceneAmt"); pSub1 = g ("sub1"); pSub2 = g ("sub2");
    pSound = g ("xpadSound"); pPadLvl = g ("xpadLevel"); pPitch = g ("xpadPitch");
    pTouch = g ("padTouch"); pPadX = g ("padX"); pPadY = g ("padY"); pHold = g ("xpadHold"); pQuant = g ("quantize");
    pRelOn = g ("relOn"); pRelType = g ("relType");
}

bool RmxProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    return l.getMainInputChannelSet() == AudioChannelSet::stereo()
        && l.getMainOutputChannelSet() == AudioChannelSet::stereo();
}

void RmxProcessor::prepareToPlay (double sampleRate, int)
{
    sr = sampleRate;
    for (int c = 0; c < 2; ++c)
    {
        iso[c].prepare (sr); scene[c].prepare (sr); rel[c].prepare (sr);
        roll[c].init ((int) (sr * 2.5));
    }
    reverb.setSampleRate (sr); reverb.reset();
    for (int w = 0; w < 4; ++w) samples[w] = rmx::makeSample (w, sr);
    for (auto& v : voices) v.on = false;

    for (auto& s : isoSm) s.reset (sr, 0.03);
    amtSm.reset (sr, 0.03); inSm.reset (sr, 0.03); outSm.reset (sr, 0.03);
    isoSm[0].setCurrentAndTargetValue (pLow->load());
    isoSm[1].setCurrentAndTargetValue (pMid->load());
    isoSm[2].setCurrentAndTargetValue (pHigh->load());
    amtSm.setCurrentAndTargetValue (pAmt->load());
    inSm.setCurrentAndTargetValue (Decibels::decibelsToGain (pIn->load()));
    outSm.setCurrentAndTargetValue (Decibels::decibelsToGain (pOut->load()));
    dCur = kTimes[3] * (float) (sr * 0.5);
    prevTouch = latched = armed = false;
}

void RmxProcessor::triggerVoice (int sound, float semis)
{
    auto& v = voices[nextVoice];
    nextVoice = (nextVoice + 1) % 12;
    v.s = &samples[sound - 1];
    v.pos = 0.0;
    v.rate = std::pow (2.0, (double) semis / 12.0);
    v.on = true;
}

void RmxProcessor::processBlock (AudioBuffer<float>& buffer, MidiBuffer&)
{
    ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    if (buffer.getNumChannels() < 2 || n == 0) return;

    // ---- Tempo d'Ableton ----
    double bpm = 120.0, ppq = 0.0;
    bool playing = false, hasPpq = false;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
        {
            if (auto b = pos->getBpm()) bpm = *b;
            if (auto p = pos->getPpqPosition()) { ppq = *p; hasPpq = true; }
            playing = pos->getIsPlaying();
        }
    bpm = jlimit (40.0, 300.0, bpm);
    bpmShown.store ((float) bpm);
    if (playing && hasPpq) beatPos = ppq;
    const double beatInc = bpm / (60.0 * sr);
    const float spb = (float) (sr * 60.0 / bpm);

    // ---- Paramètres ----
    const int src = (int) pSrc->load();
    const int isoMode = (int) pIsoMode->load();
    const int sceneType = (int) pScene->load();
    const int sound = (int) pSound->load();            // 0 Roll, 1 Kick, 2 Snare, 3 Clap, 4 Hi-Hat
    const int relType = (int) pRelType->load();
    const bool relOn = pRelOn->load() > 0.5f;
    const float depth = pSub2->load();
    const float padLvl = pPadLvl->load();
    const float padX = pPadX->load(), padY = pPadY->load();
    const float semis = pPitch->load() + (padY - 0.5f) * 24.0f;

    isoSm[0].setTargetValue (pLow->load());
    isoSm[1].setTargetValue (pMid->load());
    isoSm[2].setTargetValue (pHigh->load());
    amtSm.setTargetValue (pAmt->load());
    inSm.setTargetValue (Decibels::decibelsToGain (pIn->load()));
    outSm.setTargetValue (Decibels::decibelsToGain (pOut->load()));

    const float aBlock = pAmt->load();
    for (int c = 0; c < 2; ++c) scene[c].setup (sceneType, aBlock);
    const float dTarget = kTimes[jlimit (0, 5, (int) (pSub1->load() * 5.999f))] * spb;

    // ---- X-PAD : état du doigt ----
    const bool touch = pTouch->load() > 0.5f, hold = pHold->load() > 0.5f, quant = pQuant->load() > 0.5f;
    bool fireNow = false;
    if (touch && ! prevTouch)
    {
        if (hold) latched = true;
        if (quant) armed = true; else fireNow = true;
    }
    if (! hold) latched = false;
    prevTouch = touch;
    const bool touched = touch || latched;
    const int zone = jlimit (0, 4, (int) (padX * 5.0f));
    const double div = kDiv[zone];
    const bool rollActive = touched && sound == 0;
    const int rollSlice = (int) jmax (64.0f, spb / (float) div);

    float* L = buffer.getWritePointer (0);
    float* R = buffer.getWritePointer (1);
    float inPk = 0.0f;

    // ---- Passe 1 : X-PAD + Isolate FX + Scene FX ----
    for (int i = 0; i < n; ++i)
    {
        const float g = inSm.getNextValue();
        const float xl = L[i] * g, xr = R[i] * g;
        inPk = jmax (inPk, jmax (std::fabs (xl), std::fabs (xr)));

        const double prev = beatPos;
        beatPos += beatInc;
        const bool tick = std::floor (beatPos * div) != std::floor (prev * div);

        if (sound >= 1)
        {
            if (fireNow) { triggerVoice (sound, semis); fireNow = false; }
            if (tick && (touched || armed)) { triggerVoice (sound, semis); armed = false; }
        }

        float pad = 0.0f;
        for (auto& v : voices) pad += v.next();
        pad *= padLvl;

        const float k[3] { isoSm[0].getNextValue(), isoSm[1].getNextValue(), isoSm[2].getNextValue() };
        const float phase8 = (float) (beatPos * 2.0 - std::floor (beatPos * 2.0));

        float mL, mR;
        if (src == 0) // Isolate FX sur l'entrée audio
        {
            mL = iso[0].process (xl, isoMode, k, phase8, spb) + pad;
            mR = iso[1].process (xr, isoMode, k, phase8, spb) + pad;
        }
        else          // Isolate FX sur le X-PAD
        {
            mL = xl + iso[0].process (pad, isoMode, k, phase8, spb);
            mR = xr + iso[1].process (pad, isoMode, k, phase8, spb);
        }

        mL = roll[0].process (mL, rollActive, rollSlice);
        mR = roll[1].process (mR, rollActive, rollSlice);

        const float a = amtSm.getNextValue();
        dCur += (dTarget - dCur) * 0.0007f;

        float oL = mL, oR = mR;
        if (sceneType >= 1 && sceneType != 5 && sceneType != 10)
        {
            const bool up = sceneType <= 5;
            const float dry = sceneType == 3 ? 1.0f : (up ? 1.0f - 0.2f * a : 1.0f - 0.7f * a);
            oL = mL * dry + scene[0].process (mL, sceneType, a, dCur, depth);
            oR = mR * dry + scene[1].process (mR, sceneType, a, dCur, depth);
        }
        L[i] = oL; R[i] = oR;
    }

    if (sceneType == 5 || sceneType == 10)
    {
        const bool up = sceneType == 5;
        Reverb::Parameters rp;
        rp.roomSize = up ? 0.55f + 0.35f * aBlock : 0.80f + 0.19f * aBlock;
        rp.damping = 0.5f;
        rp.wetLevel = 0.30f * aBlock;
        rp.dryLevel = 0.5f * (up ? 1.0f - 0.2f * aBlock : 1.0f - 0.85f * aBlock);
        rp.width = 1.0f;
        rp.freezeMode = 0.0f;
        reverb.setParameters (rp);
        reverb.processStereo (L, R, n);
    }

    // ---- Passe 2 : Release FX + niveau de sortie ----
    float outPk = 0.0f;
    for (int i = 0; i < n; ++i)
    {
        const float g = outSm.getNextValue();
        const float yl = rel[0].process (L[i], relOn, relType, spb) * g;
        const float yr = rel[1].process (R[i], relOn, relType, spb) * g;
        L[i] = yl; R[i] = yr;
        outPk = jmax (outPk, jmax (std::fabs (yl), std::fabs (yr)));
    }

    inPeak.store (jmax (inPk, inPeak.load() * 0.92f));
    outPeak.store (jmax (outPk, outPeak.load() * 0.92f));
}

AudioProcessorEditor* RmxProcessor::createEditor() { return new RmxEditor (*this); }

void RmxProcessor::getStateInformation (MemoryBlock& dest)
{
    if (auto xml = apvts.copyState().createXml())
        copyXmlToBinary (*xml, dest);
}

void RmxProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType()))
            apvts.replaceState (ValueTree::fromXml (*xml));
}

AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new RmxProcessor(); }
