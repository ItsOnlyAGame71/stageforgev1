#pragma once
#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_extra/juce_gui_extra.h>
#include "PluginProcessor.h"
#include "PluginProcessor.h"

class StageForgeAudioProcessorEditor : public juce::AudioProcessorEditor
{
public:
    explicit StageForgeAudioProcessorEditor(StageForgeAudioProcessor&);
    ~StageForgeAudioProcessorEditor() override = default;
    void paint(juce::Graphics&) override;
    void resized() override;

private:
    StageForgeAudioProcessor& audioProcessor;
    juce::ComboBox channelBox, presetBox;
    juce::OwnedArray<juce::Slider> sliders;
    juce::OwnedArray<juce::Label> labels;
    juce::OwnedArray<juce::AudioProcessorValueTreeState::SliderAttachment> attachments;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> channelAttachment;
    void addKnob(const juce::String& id, const juce::String& label, float min, float max);
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(StageForgeAudioProcessorEditor)
};
