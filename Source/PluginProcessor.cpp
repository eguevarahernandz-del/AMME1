#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <cmath>

HyperModalAudioProcessor::HyperModalAudioProcessor()
    : AudioProcessor (BusesProperties()
                      .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                      .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "Parameters", createParameterLayout())
{
}

juce::AudioProcessorValueTreeState::ParameterLayout HyperModalAudioProcessor::createParameterLayout()
{
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> params;

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"drive", 1}, "Input Drive (dB)",
        juce::NormalisableRange<float>(0.0f, 24.0f, 0.1f), 0.0f));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"svfFreq", 1}, "Classic Cutoff (Hz)",
        juce::NormalisableRange<float>(20.0f, 20000.0f, 1.0f, 0.25f), 1200.0f));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"svfRes", 1}, "Classic Resonance",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f), 0.25f));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"svfMorph", 1}, "Classic Morph (LP-BP-HP)",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f), 0.0f));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"modalFreq", 1}, "Modal Pitch (Hz)",
        juce::NormalisableRange<float>(30.0f, 4000.0f, 0.5f, 0.3f), 110.0f));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"model", 1}, "Modal Model (Morph)",
        juce::NormalisableRange<float>(0.0f, 5.0f, 0.01f), 1.0f));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"xform", 1}, "Xform (Inharmonicity)",
        juce::NormalisableRange<float>(-1.0f, 1.0f, 0.01f), 0.0f));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"decay", 1}, "Modal Decay",
        juce::NormalisableRange<float>(0.05f, 1.0f, 0.01f), 0.5f));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"damping", 1}, "Modal Damping",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f), 0.4f));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"partials", 1}, "Partials Balance",
        juce::NormalisableRange<float>(-1.0f, 1.0f, 0.01f), 0.0f));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"blend", 1}, "Blend (Classic <-> Modal)",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f), 0.65f));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"mix", 1}, "Dry / Wet",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f), 1.0f));

    return { params.begin(), params.end() };
}

void HyperModalAudioProcessor::prepareToPlay (double sampleRate, int)
{
    currentSampleRate = (sampleRate > 8000.0) ? sampleRate : 44100.0;
    for (int ch = 0; ch < 2; ++ch)
    {
        svfFilters[ch][0].reset();
        svfFilters[ch][1].reset();
        for (int m = 0; m < numModes; ++m)
            modalBank[ch][m].reset();
    }
    updateModalCoefficients(110.0f, 1.0f, 0.0f, 0.5f, 0.4f, 0.0f);
}

void HyperModalAudioProcessor::releaseResources() {}

bool HyperModalAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto& mainIn  = layouts.getMainInputChannelSet();
    const auto& mainOut = layouts.getMainOutputChannelSet();
    if (mainIn != mainOut)
        return false;
    return (mainOut == juce::AudioChannelSet::mono() || mainOut == juce::AudioChannelSet::stereo());
}

float HyperModalAudioProcessor::getModalRatio(int modelIdx, int modeIdx) const noexcept
{
    float n = static_cast<float>(modeIdx + 1);
    switch (modelIdx)
    {
        case 0: return n;
        case 1: return std::pow(n, 1.42f) + 0.15f * std::sin(n * 2.1f);
        case 2:
        {
            static constexpr float formants[6] = { 1.0f, 2.8f, 6.2f, 9.5f, 12.1f, 15.8f };
            float base = formants[modeIdx % 6];
            return base * (1.0f + 0.04f * static_cast<float>(modeIdx / 6));
        }
        case 3: return (2.0f * n - 1.0f) * (1.0f + 0.002f * n * n);
        case 4: return n * std::sqrt(1.0f + 0.0008f * n * n);
        default: return std::pow(n, 1.18f) * (1.0f + 0.35f * std::cos(n * 1.618f));
    }
}

void HyperModalAudioProcessor::updateModalCoefficients(float baseFreq, float modelMorph, float xform, float decay, float damping, float partials)
{
    double sr = (currentSampleRate > 8000.0) ? currentSampleRate : 44100.0;
    int modelA = juce::jlimit(0, 4, static_cast<int>(std::floor(modelMorph)));
    int modelB = juce::jlimit(0, 5, modelA + 1);
    float frac = juce::jlimit(0.0f, 1.0f, modelMorph - static_cast<float>(modelA));

    float nyquist = static_cast<float>(sr) * 0.45f;
    float baseQ = 15.0f + std::pow(juce::jlimit(0.01f, 1.0f, decay), 2.2f) * 400.0f;

    for (int m = 0; m < numModes; ++m)
    {
        float ratioA = getModalRatio(modelA, m);
        float ratioB = getModalRatio(modelB, m);
        float ratio = ratioA + frac * (ratioB - ratioA);

        ratio = std::pow(std::max(0.1f, ratio), 1.0f + xform * 0.45f);
        float freq = baseFreq * ratio;

        float normIdx = static_cast<float>(m) / static_cast<float>(numModes);

        float partialGain = 1.0f;
        if (partials < 0.0f)
            partialGain = std::pow(normIdx + 0.05f, -partials * 2.5f);
        else if (partials > 0.0f)
            partialGain = std::pow(std::max(0.01f, 1.0f - normIdx * 0.95f), partials * 2.5f);

        if (!std::isfinite(freq) || freq >= nyquist || freq < 20.0f)
        {
            for (int ch = 0; ch < 2; ++ch)
            {
                modalBank[ch][m].b0 = 0.0f;
                modalBank[ch][m].a1 = 0.0f;
                modalBank[ch][m].a2 = 0.0f;
            }
            continue;
        }

        float dampFactor = 1.0f - damping * 0.85f * normIdx;
        float Q = std::max(4.0f, baseQ * dampFactor);

        float w0 = juce::MathConstants<float>::twoPi * freq / static_cast<float>(sr);
        float gainComp = (0.35f / std::sqrt(Q)) * partialGain;

        for (int ch = 0; ch < 2; ++ch)
        {
            float stereoDetune = (ch == 0) ? 1.0f : (1.0f + 0.0015f * std::sin(static_cast<float>(m)));
            float wCh = std::min(w0 * stereoDetune, 2.9f);
            float alphaCh = std::sin(wCh) / (2.0f * Q);
            float invA0Ch = 1.0f / (1.0f + alphaCh);

            modalBank[ch][m].b0 = alphaCh * invA0Ch * gainComp;
            modalBank[ch][m].a1 = (-2.0f * std::cos(wCh)) * invA0Ch;
            modalBank[ch][m].a2 = (1.0f - alphaCh) * invA0Ch;
        }
    }
}

void HyperModalAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    const int totalNumInputChannels  = getTotalNumInputChannels();
    const int totalNumOutputChannels = getTotalNumOutputChannels();
    for (int i = totalNumInputChannels; i < totalNumOutputChannels; ++i)
        buffer.clear (i, 0, buffer.getNumSamples());

    const int numSamples = buffer.getNumSamples();
    const int numChannels = std::min(2, std::min(totalNumInputChannels, totalNumOutputChannels));
    if (numSamples <= 0 || numChannels <= 0)
        return;

    double sr = (currentSampleRate > 8000.0) ? currentSampleRate : 44100.0;

    float driveDb   = apvts.getRawParameterValue("drive")->load();
    float svfFreq   = apvts.getRawParameterValue("svfFreq")->load();
    float svfRes    = apvts.getRawParameterValue("svfRes")->load();
    float svfMorph  = apvts.getRawParameterValue("svfMorph")->load();
    float modalFreq = apvts.getRawParameterValue("modalFreq")->load();
    float model     = apvts.getRawParameterValue("model")->load();
    float xform     = apvts.getRawParameterValue("xform")->load();
    float decay     = apvts.getRawParameterValue("decay")->load();
    float damping   = apvts.getRawParameterValue("damping")->load();
    float partials  = apvts.getRawParameterValue("partials")->load();
    float blend     = apvts.getRawParameterValue("blend")->load();
    float mix       = apvts.getRawParameterValue("mix")->load();

    static float lastParams[6] = { -999.0f, -999.0f, -999.0f, -999.0f, -999.0f, -999.0f };
    if (modalFreq != lastParams[0] || model != lastParams[1] || xform != lastParams[2] ||
        decay != lastParams[3] || damping != lastParams[4] || partials != lastParams[5])
    {
        updateModalCoefficients(modalFreq, model, xform, decay, damping, partials);
        lastParams[0] = modalFreq; lastParams[1] = model; lastParams[2] = xform;
        lastParams[3] = decay;     lastParams[4] = damping; lastParams[5] = partials;
    }

    float driveGain = juce::Decibels::decibelsToGain(driveDb);

    float safeFreq = juce::jlimit(20.0f, static_cast<float>(sr) * 0.42f, svfFreq);
    float g = std::tan(juce::MathConstants<float>::pi * safeFreq / static_cast<float>(sr));
    float k = 2.0f - 1.90f * juce::jlimit(0.0f, 1.0f, svfRes);
    float a1 = 1.0f / (1.0f + g * (g + k));
    float a2 = g * a1;
    float a3 = g * a2;

    float wLP = std::max(0.0f, 1.0f - svfMorph * 2.0f);
    float wBP = 1.0f - std::abs(svfMorph * 2.0f - 1.0f);
    float wHP = std::max(0.0f, svfMorph * 2.0f - 1.0f);

    for (int ch = 0; ch < numChannels; ++ch)
    {
        float* data = buffer.getWritePointer(ch);
        for (int i = 0; i < numSamples; ++i)
        {
            float dry = std::isfinite(data[i]) ? data[i] : 0.0f;
            float driven = std::tanh(dry * driveGain);

            float stageIn = driven;
            for (int st = 0; st < 2; ++st)
            {
                auto& s = svfFilters[ch][st];
                float v3 = stageIn - s.ic2eq;
                float v1 = a1 * s.ic1eq + a2 * v3;
                float v2 = s.ic2eq + a2 * s.ic1eq + a3 * v3;
                s.ic1eq = 2.0f * v1 - s.ic1eq;
                s.ic2eq = 2.0f * v2 - s.ic2eq;

                if (!std::isfinite(s.ic1eq)) s.ic1eq = 0.0f;
                if (!std::isfinite(s.ic2eq)) s.ic2eq = 0.0f;

                float lp = v2;
                float bp = v1;
                float hp = stageIn - k * v1 - v2;
                stageIn = std::tanh(wLP * lp + wBP * bp + wHP * hp);
            }
            float classicOut = stageIn;

            float modalSum = 0.0f;
            for (int m = 0; m < numModes; ++m)
                modalSum += modalBank[ch][m].process(driven);

            modalSum = std::tanh(modalSum * 1.4f);

            float wet = classicOut * (1.0f - blend) + modalSum * blend;
            float out = dry * (1.0f - mix) + wet * mix;
            data[i] = std::isfinite(out) ? out : 0.0f;
        }
    }
}

juce::AudioProcessorEditor* HyperModalAudioProcessor::createEditor()
{
    return new HyperModalAudioProcessorEditor (*this);
}

void HyperModalAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    std::unique_ptr<juce::XmlElement> xml (state.createXml());
    copyXmlToBinary (*xml, destData);
}

void HyperModalAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    std::unique_ptr<juce::XmlElement> xmlState (getXmlFromBinary (data, sizeInBytes));
    if (xmlState != nullptr && xmlState->hasTagName (apvts.state.getType()))
        apvts.replaceState (juce::ValueTree::fromXml (*xmlState));
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new HyperModalAudioProcessor();
}
