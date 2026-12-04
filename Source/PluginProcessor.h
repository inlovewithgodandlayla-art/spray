#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <atomic>
#include <vector>

class SprayProcessor : public juce::AudioProcessor
{
public:
    SprayProcessor();
    ~SprayProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "SPRAY"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 3.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

    juce::AudioProcessorValueTreeState apvts;

    // read by the editor (animation)
    std::atomic<int>  shotCounter { 0 };
    std::atomic<bool> firingFlag  { false };

private:
    void beginStep (double newStepLen, float chaos, bool pitchDrop);

    double sr = 44100.0;

    std::vector<float> ringL, ringR, sliceL, sliceR, dlyL, dlyR;
    int ringSize = 0, ringPos = 0, sliceLen = 0, dlySize = 0, dlyPos = 0;

    int  stepPos = 1, stepLen = 1, stepIndex = 0;
    bool reverseSlice = false;
    float stepRatio = 1.0f;
    double firingTime = 0.0;
    float firingGain = 0.0f;
    bool wasFiring = false;
    int midiHeld = 0;
    double panPhase = 0.0;

    int shotPos = 1 << 30, shotLen = 1;
    juce::Random rng;
    juce::SmoothedValue<float> mixSm;

    std::atomic<float> *pChaos, *pMix, *pDepth, *pTrigger, *pSat, *pPan, *pRic, *pPitch,
                       *pRate, *pPanRate, *pShape, *pRicTime;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SprayProcessor)
};
