#include "PluginEditor.h"

StageForgeAudioProcessorEditor::StageForgeAudioProcessorEditor(StageForgeAudioProcessor& p)
    : AudioProcessorEditor(&p), audioProcessor(p)
{
    channelBox.addItemList({ "LEAD", "CRUNCH", "CLEAN" }, 1);
    addAndMakeVisible(channelBox);
    channelAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(
        audioProcessor.parameters, "channel", channelBox);

    presetBox.addItem("Paradigm", 1);
    presetBox.addItem("The Stage", 2);
    presetBox.addItem("Angels", 3);
    presetBox.addItem("Cosmic Clean", 4);
    presetBox.setSelectedId(audioProcessor.getCurrentProgram() + 1, juce::dontSendNotification);
    presetBox.onChange = [this]
    {
        const int id = presetBox.getSelectedId();
        if (id > 0)
            audioProcessor.setCurrentProgram(id - 1);
    };
    addAndMakeVisible(presetBox);

    addKnob("gain", "GAIN", 0.0f, 10.0f);
    addKnob("bass", "BASS", 0.0f, 10.0f);
    addKnob("middle", "MIDDLE", 0.0f, 10.0f);
    addKnob("treble", "TREBLE", 0.0f, 10.0f);
    addKnob("presence", "PRESENCE", 0.0f, 10.0f);
    addKnob("master", "MASTER", 0.0f, 1.0f);
    addKnob("gate", "GATE", 0.0f, 1.0f);
    addKnob("overdrive", "OD", 0.0f, 1.0f);
    addKnob("delay", "DELAY", 0.0f, 1.0f);
    addKnob("chorus", "CHORUS", 0.0f, 1.0f);
    addKnob("reverb", "REVERB", 0.0f, 1.0f);
    addKnob("cab", "CAB", 0.0f, 1.0f);

    setSize(820, 520);
}

void StageForgeAudioProcessorEditor::addKnob(const juce::String& id, const juce::String& name,
                                             float min, float max)
{
    auto* s = sliders.add(new juce::Slider());
    s->setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
    s->setTextBoxStyle(juce::Slider::TextBoxBelow, false, 58, 18);
    s->setRange(min, max, 0.01);
    s->setColour(juce::Slider::rotarySliderFillColourId, juce::Colour(0xffd6ad55));
    s->setColour(juce::Slider::thumbColourId, juce::Colour(0xffffd47a));
    s->setColour(juce::Slider::textBoxTextColourId, juce::Colours::white);
    s->setColour(juce::Slider::textBoxBackgroundColourId, juce::Colour(0xff242424));
    addAndMakeVisible(s);

    auto* l = labels.add(new juce::Label());
    l->setText(name, juce::dontSendNotification);
    l->setJustificationType(juce::Justification::centred);
    l->setColour(juce::Label::textColourId, juce::Colour(0xffe0c17c));
    l->setFont(juce::Font(juce::FontOptions(12.0f, juce::Font::bold)));
    addAndMakeVisible(l);

    attachments.add(new juce::AudioProcessorValueTreeState::SliderAttachment(
        audioProcessor.parameters, id, *s));
}

void StageForgeAudioProcessorEditor::paint(juce::Graphics& g)
{
    g.fillAll(juce::Colour(0xff111111));
    g.setColour(juce::Colour(0xffc49a45));
    g.drawRoundedRectangle(getLocalBounds().toFloat().reduced(8.0f), 12.0f, 2.0f);

    g.setColour(juce::Colour(0xffe3c47c));
    g.setFont(juce::Font(juce::FontOptions(30.0f, juce::Font::bold)));
    g.drawText("STAGEFORGE", 22, 14, 330, 42, juce::Justification::left);

    g.setFont(juce::Font(juce::FontOptions(10.0f, juce::Font::plain)));
    g.setColour(juce::Colour(0xffa99a7d));
    g.drawText("THREE-CHANNEL MODERN ROCK AMPLIFIER", 25, 52, 400, 18, juce::Justification::left);

    g.setColour(juce::Colour(0xff292929));
    g.fillRoundedRectangle(18.0f, 88.0f, 784.0f, 410.0f, 9.0f);
    g.setColour(juce::Colour(0xffc49a45));
    g.drawRoundedRectangle(18.0f, 88.0f, 784.0f, 410.0f, 9.0f, 1.0f);
}

void StageForgeAudioProcessorEditor::resized()
{
    channelBox.setBounds(390, 25, 155, 30);
    presetBox.setBounds(590, 25, 190, 30);

    const int x0 = 32, y0 = 112, w = 124, h = 116, gap = 7;
    for (int i = 0; i < sliders.size(); ++i)
    {
        const int row = i / 6;
        const int col = i % 6;
        const int x = x0 + col * (w + gap);
        const int y = y0 + row * 184;
        labels[i]->setBounds(x, y, w, 20);
        sliders[i]->setBounds(x + 7, y + 22, w - 14, h);
    }
}
