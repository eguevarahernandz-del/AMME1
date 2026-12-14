#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"

class HyperModalAudioProcessorEditor : public juce::AudioProcessorEditor
{
public:
    explicit HyperModalAudioProcessorEditor (HyperModalAudioProcessor&);
    ~HyperModalAudioProcessorEditor() override = default;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    HyperModalAudioProcessor& audioProcessor;

    static constexpr int numParams = 12;
    std::array<juce::Slider, numParams> sliders;
    std::array<juce::Label, numParams> labels;
    std::array<std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>, numParams> attachments;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (HyperModalAudioProcessorEditor)
};
