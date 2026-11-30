#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "Dsp.h"

class RmxProcessor : public juce::AudioProcessor
{
public:
    RmxProcessor();
    ~RmxProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "RMX 1000"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 4.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

    juce::AudioProcessorValueTreeState apvts;
    std::atomic<float> inPeak { 0.0f }, outPeak { 0.0f }, bpmShown { 120.0f };

private:
    void triggerVoice (int sound, float semis);

    double sr = 44100.0;
    rmx::IsoChannel iso[2];
    rmx::SceneChannel scene[2];
    rmx::ReleaseChannel rel[2];
    rmx::Stutter roll[2];
    juce::Reverb reverb;
    std::vector<float> samples[4];
    rmx::Voice voices[12];
    int nextVoice = 0;

    juce::SmoothedValue<float> isoSm[3], amtSm, inSm, outSm;
    double beatPos = 0.0;
    float dCur = 22050.0f;
    bool prevTouch = false, latched = false, armed = false;

    std::atomic<float> *pIn = nullptr, *pOut = nullptr, *pSrc = nullptr, *pIsoMode = nullptr,
        *pLow = nullptr, *pMid = nullptr, *pHigh = nullptr, *pScene = nullptr, *pAmt = nullptr,
        *pSub1 = nullptr, *pSub2 = nullptr, *pSound = nullptr, *pPadLvl = nullptr, *pPitch = nullptr,
        *pTouch = nullptr, *pPadX = nullptr, *pPadY = nullptr, *pHold = nullptr, *pQuant = nullptr,
        *pRelOn = nullptr, *pRelType = nullptr;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (RmxProcessor)
};
