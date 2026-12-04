#include "PluginProcessor.h"
#include "PluginEditor.h"

using namespace juce;

AudioProcessorValueTreeState::ParameterLayout SprayProcessor::createLayout()
{
    AudioProcessorValueTreeState::ParameterLayout l;

    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "chaos", 1 }, "Chaos", NormalisableRange<float> (0.f, 1.f), 0.5f));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "mix", 1 },   "Mix",   NormalisableRange<float> (0.f, 1.f), 1.0f));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "depth", 1 }, "Pan Depth", NormalisableRange<float> (0.f, 1.f), 0.7f));

    l.add (std::make_unique<AudioParameterBool> (ParameterID { "trigger", 1 }, "Trigger", false));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { "saturation", 1 }, "Saturation", false));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { "autopan", 1 },    "Auto Pan",   false));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { "ricochet", 1 },   "Ricochet",   false));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { "pitchdrop", 1 },  "Pitch Drop", false));

    l.add (std::make_unique<AudioParameterChoice> (ParameterID { "rate", 1 },     "Trigger Rate",  StringArray { "1/4", "1/8", "1/16", "1/32", "1/64" }, 3));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { "panrate", 1 },  "Auto Pan Rate", StringArray { "1/1", "1/2", "1/4", "1/8", "1/16" }, 2));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { "panshape", 1 }, "Pan Shape",     StringArray { "Smooth", "Hard" }, 0));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { "rictime", 1 },  "Ricochet Time", StringArray { "1/32", "1/16", "1/8", "1/4" }, 2));
    return l;
}

SprayProcessor::SprayProcessor()
    : AudioProcessor (BusesProperties().withInput  ("Input",  AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "SPRAY_STATE", createLayout())
{
    pChaos   = apvts.getRawParameterValue ("chaos");
    pMix     = apvts.getRawParameterValue ("mix");
    pDepth   = apvts.getRawParameterValue ("depth");
    pTrigger = apvts.getRawParameterValue ("trigger");
    pSat     = apvts.getRawParameterValue ("saturation");
    pPan     = apvts.getRawParameterValue ("autopan");
    pRic     = apvts.getRawParameterValue ("ricochet");
    pPitch   = apvts.getRawParameterValue ("pitchdrop");
    pRate    = apvts.getRawParameterValue ("rate");
    pPanRate = apvts.getRawParameterValue ("panrate");
    pShape   = apvts.getRawParameterValue ("panshape");
    pRicTime = apvts.getRawParameterValue ("rictime");
}

bool SprayProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    return layouts.getMainOutputChannelSet() == AudioChannelSet::stereo()
        && layouts.getMainInputChannelSet() == layouts.getMainOutputChannelSet();
}

void SprayProcessor::prepareToPlay (double sampleRate, int)
{
    sr = sampleRate;
    ringSize = (int) (sr * 4.0);
    dlySize  = (int) (sr * 3.0) + 8;

    ringL.assign ((size_t) ringSize, 0.f);  ringR.assign ((size_t) ringSize, 0.f);
    sliceL.assign ((size_t) ringSize, 0.f); sliceR.assign ((size_t) ringSize, 0.f);
    dlyL.assign ((size_t) dlySize, 0.f);    dlyR.assign ((size_t) dlySize, 0.f);

    ringPos = 0; dlyPos = 0; sliceLen = 0;
    stepPos = 1; stepLen = 1; stepIndex = 0;
    firingGain = 0.f; wasFiring = false; midiHeld = 0; panPhase = 0.0;
    shotLen = (int) (sr * 0.18);
    shotPos = 1 << 30;
    mixSm.reset (sr, 0.02);
    mixSm.setCurrentAndTargetValue (pMix->load());
}

// Called at the start of every stutter step while firing.
void SprayProcessor::beginStep (double newStepLen, float chaos, bool pitchDrop)
{
    stepLen = jmax (16, (int) newStepLen);

    // Grab a fresh slice of the live vocal every 4th step, or randomly with more CHAOS
    const bool recapture = (stepIndex % 4 == 0) || rng.nextFloat() < chaos * 0.35f;
    if (recapture || sliceLen == 0)
    {
        sliceLen = jmin (stepLen, ringSize - 2);
        int start = ringPos - sliceLen;
        if (start < 0) start += ringSize;
        for (int i = 0; i < sliceLen; ++i)
        {
            const int idx = (start + i) % ringSize;
            sliceL[(size_t) i] = ringL[(size_t) idx];
            sliceR[(size_t) i] = ringR[(size_t) idx];
        }
    }

    reverseSlice = rng.nextFloat() < chaos * 0.4f;

    stepRatio = 1.0f;
    if (pitchDrop)
    {
        const float semis = 12.0f * (float) jmin (1.0, firingTime / 1.2) * (0.4f + 0.6f * chaos);
        stepRatio = std::pow (2.0f, -semis / 12.0f);
    }

    shotPos = 0;                 // gunshot on every step
    shotCounter.fetch_add (1);   // tells the animation
}

void SprayProcessor::processBlock (AudioBuffer<float>& buffer, MidiBuffer& midi)
{
    ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    if (ringSize == 0 || buffer.getNumChannels() < 2) return;

    const float chaos  = pChaos->load();
    const float depth  = pDepth->load();
    const bool  sat    = pSat->load()   > 0.5f;
    const bool  pan    = pPan->load()   > 0.5f;
    const bool  ric    = pRic->load()   > 0.5f;
    const bool  pitch  = pPitch->load() > 0.5f;
    const bool  hardPan = pShape->load() > 0.5f;
    mixSm.setTargetValue (pMix->load());

    for (const auto meta : midi)
    {
        const auto m = meta.getMessage();
        if (m.isNoteOn())                         ++midiHeld;
        else if (m.isNoteOff())                   midiHeld = jmax (0, midiHeld - 1);
        else if (m.isAllNotesOff() || m.isAllSoundOff()) midiHeld = 0;
    }
    const bool firing = (pTrigger->load() > 0.5f) || midiHeld > 0;

    double bpm = 120.0;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
            if (auto b = pos->getBpm())
                bpm = *b;
    bpm = jlimit (20.0, 400.0, bpm);
    const double beat = 60.0 / bpm * sr;

    static const double rateDen[]  = { 4, 8, 16, 32, 64 };
    static const double panDen[]   = { 1, 2, 4, 8, 16 };
    static const double ricDen[]   = { 32, 16, 8, 4 };
    const double newStepLen = beat * 4.0 / rateDen[jlimit (0, 4, (int) pRate->load())];
    const double panFreq    = (bpm / 60.0) / (4.0 / panDen[jlimit (0, 4, (int) pPanRate->load())]);
    const int    dSamples   = jlimit (1, dlySize - 2, (int) (beat * 4.0 / ricDen[jlimit (0, 3, (int) pRicTime->load())]));
    const float  fb         = jmin (0.72f, 0.35f + 0.3f * chaos);
    const float  drive      = 1.0f + 2.0f + 6.0f * chaos;
    const float  gateCoef   = 1.0f - std::exp (-1.0f / (0.006f * (float) sr));

    float* l = buffer.getWritePointer (0);
    float* r = buffer.getWritePointer (1);

    for (int i = 0; i < n; ++i)
    {
        const float inL = l[i], inR = r[i];

        ringL[(size_t) ringPos] = inL;
        ringR[(size_t) ringPos] = inR;
        ringPos = (ringPos + 1) % ringSize;

        firingGain += ((firing ? 1.0f : 0.0f) - firingGain) * gateCoef;

        if (firing)
        {
            if (! wasFiring)           { stepPos = 0; stepIndex = 0; firingTime = 0.0; beginStep (newStepLen, chaos, pitch); }
            else if (stepPos >= stepLen) { stepPos = 0; ++stepIndex; beginStep (newStepLen, chaos, pitch); }
            firingTime += 1.0 / sr;
        }
        wasFiring = firing;

        // ---- stutter voice ----
        float wetL = 0.f, wetR = 0.f;
        if (stepPos < stepLen && sliceLen > 1 && (firing || firingGain > 0.001f))
        {
            const float env = jlimit (0.f, 1.f, jmin ((float) stepPos / 48.f, (float) (stepLen - stepPos) / 48.f));
            const float adv = (float) stepPos * stepRatio;
            const float p = reverseSlice ? (float) (sliceLen - 1) - adv : adv;
            if (p >= 0.f && p < (float) (sliceLen - 1))
            {
                const int i0 = (int) p;
                const float fr = p - (float) i0;
                wetL = (sliceL[(size_t) i0] + (sliceL[(size_t) i0 + 1] - sliceL[(size_t) i0]) * fr) * env;
                wetR = (sliceR[(size_t) i0] + (sliceR[(size_t) i0 + 1] - sliceR[(size_t) i0]) * fr) * env;
            }
        }
        if (stepPos < stepLen) ++stepPos;

        // ---- gunshot (synthesised) ----
        float shot = 0.f;
        if (shotPos < shotLen)
        {
            const float t = (float) shotPos / (float) sr;
            const float noise = (rng.nextFloat() * 2.f - 1.f) * std::exp (-t * 70.f);
            const float thump = std::sin (MathConstants<float>::twoPi * (60.f + 90.f * std::exp (-t * 40.f)) * t) * std::exp (-t * 28.f);
            shot = (noise + thump) * 0.5f;
            ++shotPos;
        }
        wetL += shot; wetR += shot;

        // ---- SATURATION ----
        if (sat)
        {
            wetL = std::tanh (wetL * drive) * 0.9f;
            wetR = std::tanh (wetR * drive) * 0.9f;
        }

        // ---- AUTO PAN ----
        if (pan)
        {
            panPhase += panFreq / sr;
            if (panPhase >= 1.0) panPhase -= 1.0;
            float lfo = (float) std::sin (MathConstants<double>::twoPi * panPhase);
            if (hardPan) lfo = std::tanh (lfo * 6.f);
            const float ang = (lfo * depth + 1.f) * MathConstants<float>::pi * 0.25f;
            wetL *= std::cos (ang) * 1.4142f;
            wetR *= std::sin (ang) * 1.4142f;
        }

        // ---- RICOCHET (ping-pong echoes, tails ring out after release) ----
        float echoL = 0.f, echoR = 0.f;
        int rp = dlyPos - dSamples; if (rp < 0) rp += dlySize;
        if (ric)
        {
            echoL = dlyL[(size_t) rp];
            echoR = dlyR[(size_t) rp];
            dlyL[(size_t) dlyPos] = (wetL + wetR) * 0.5f * firingGain + echoR * fb;
            dlyR[(size_t) dlyPos] = echoL * fb;
        }
        else
        {
            dlyL[(size_t) dlyPos] = 0.f;
            dlyR[(size_t) dlyPos] = 0.f;
        }
        dlyPos = (dlyPos + 1) % dlySize;

        // ---- mix ----
        const float m  = mixSm.getNextValue();
        const float wm = m * firingGain;
        l[i] = inL * (1.f - wm) + wetL * wm + echoL * 0.7f * m;
        r[i] = inR * (1.f - wm) + wetR * wm + echoR * 0.7f * m;
    }

    firingFlag.store (firing);
}

AudioProcessorEditor* SprayProcessor::createEditor() { return new SprayEditor (*this); }

void SprayProcessor::getStateInformation (MemoryBlock& dest)
{
    if (auto xml = apvts.copyState().createXml())
        copyXmlToBinary (*xml, dest);
}

void SprayProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType()))
            apvts.replaceState (ValueTree::fromXml (*xml));
    if (auto* t = apvts.getParameter ("trigger")) t->setValueNotifyingHost (0.f);
}

AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new SprayProcessor(); }
