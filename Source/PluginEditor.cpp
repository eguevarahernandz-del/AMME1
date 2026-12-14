#include "PluginEditor.h"

HyperModalAudioProcessorEditor::HyperModalAudioProcessorEditor (HyperModalAudioProcessor& p)
    : AudioProcessorEditor (&p), audioProcessor (p)
{
    struct ParamInfo { const char* id; const char* name; };
    const ParamInfo infos[numParams] = {
        { "drive",     "Drive (dB)" },
        { "svfFreq",   "Classic Freq" },
        { "svfRes",    "Classic Res" },
        { "svfMorph",  "LP-BP-HP" },
        { "modalFreq", "Modal Pitch" },
        { "model",     "Model" },
        { "xform",     "Xform" },
        { "decay",     "Decay" },
        { "damping",   "Damping" },
        { "partials",  "Partials" },
        { "blend",     "Blend" },
        { "mix",       "Dry / Wet" }
    };

    for (int i = 0; i < numParams; ++i)
    {
        sliders[i].setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        sliders[i].setTextBoxStyle (juce::Slider::TextBoxBelow, false, 64, 18);
        sliders[i].setColour (juce::Slider::rotarySliderFillColourId, juce::Colour (0xff00e5ff));
        sliders[i].setColour (juce::Slider::thumbColourId, juce::Colours::white);
        addAndMakeVisible (sliders[i]);

        labels[i].setText (infos[i].name, juce::dontSendNotification);
        labels[i].setJustificationType (juce::Justification::centred);
        labels[i].setColour (juce::Label::textColourId, juce::Colours::lightgrey);
        addAndMakeVisible (labels[i]);

        attachments[i] = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(
            audioProcessor.apvts, infos[i].id, sliders[i]);
    }

    setSize (640, 320);
}

void HyperModalAudioProcessorEditor::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (0xff14161d));
    g.setColour (juce::Colour (0xff00e5ff));
    g.setFont (juce::FontOptions (18.0f, juce::Font::bold));
    g.drawText ("HYPERMODAL  //  GuevaraAudio", 16, 10, getWidth() - 32, 26, juce::Justification::left);
}

void HyperModalAudioProcessorEditor::resized()
{
    auto area = getLocalBounds().reduced (14);
    area.removeFromTop (34);

    int cols = 6;
    int rows = 2;
    int cellW = area.getWidth() / cols;
    int cellH = area.getHeight() / rows;

    for (int i = 0; i < numParams; ++i)
    {
        int r = i / cols;
        int c = i % cols;
        auto cell = juce::Rectangle<int> (area.getX() + c * cellW, area.getY() + r * cellH, cellW, cellH).reduced (4);
        labels[i].setBounds (cell.removeFromTop (20));
        sliders[i].setBounds (cell);
    }
}
