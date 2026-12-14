#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include <array>

class HyperModalAudioProcessor : public juce::AudioProcessor
{
public:
    HyperModalAudioProcessor();
    ~HyperModalAudioProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 2.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState apvts;

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

    static constexpr int numModes = 48;
    double currentSampleRate = 44100.0;

    // SVF 24dB/oct (2 etapas en cascada por canal)
    struct SVFStage {
        float ic1eq = 0.0f, ic2eq = 0.0f;
        void reset() { ic1eq = ic2eq = 0.0f; }
    };
    std::array<std::array<SVFStage, 2>, 2> svfFilters;

    // Resonador modal de 2 polos (Biquad Bandpass optimizado)
    struct ModalBiquad {
        float b0 = 0.0f, a1 = 0.0f, a2 = 0.0f;
        float z1 = 0.0f, z2 = 0.0f;
        void reset() { z1 = z2 = 0.0f; }
        inline float process(float x) noexcept {
            float y = b0 * x + z1;
            z1 = -a1 * y + z2;
            z2 = -b0 * x - a2 * y;
            return y;
        }
    };
    std::array<std::array<ModalBiquad, numModes>, 2> modalBank;

    float getModalRatio(int modelIdx, int modeIdx) const noexcept;
    void updateModalCoefficients(float baseFreq, float modelMorph, float xform, float decay, float damping, float partials);

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (HyperModalAudioProcessor)
};
