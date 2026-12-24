#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
    const juce::StringArray presetNames { "Paradigm", "The Stage", "Angels", "Cosmic Clean" };

    float getParam(juce::AudioProcessorValueTreeState& state, const char* id)
    {
        return state.getRawParameterValue(id)->load();
    }

    juce::AudioProcessorValueTreeState::ParameterLayout makeLayout()
    {
        using APF = juce::AudioParameterFloat;
        using APChoice = juce::AudioParameterChoice;
        juce::AudioProcessorValueTreeState::ParameterLayout p;

        auto addFloat = [&p](const char* id, const char* name, float min, float max, float def)
        {
            p.add(std::make_unique<APF>(
                juce::ParameterID { id, 1 },
                name,
                juce::NormalisableRange<float>(min, max, 0.01f),
                def));
        };

        p.add(std::make_unique<APChoice>(
            juce::ParameterID { "channel", 1 },
            "Channel",
            juce::StringArray { "LEAD", "CRUNCH", "CLEAN" },
            0));

        addFloat("gain", "Gain", 0.0f, 10.0f, 6.5f);
        addFloat("bass", "Bass", 0.0f, 10.0f, 5.0f);
        addFloat("middle", "Middle", 0.0f, 10.0f, 5.0f);
        addFloat("treble", "Treble", 0.0f, 10.0f, 5.5f);
        addFloat("presence", "Presence", 0.0f, 10.0f, 5.5f);
        addFloat("master", "Master", 0.0f, 1.0f, 0.7f);
        addFloat("gate", "Gate", 0.0f, 1.0f, 0.18f);
        addFloat("overdrive", "Overdrive", 0.0f, 1.0f, 0.15f);
        addFloat("delay", "Delay", 0.0f, 1.0f, 0.12f);
        addFloat("chorus", "Chorus", 0.0f, 1.0f, 0.0f);
        addFloat("reverb", "Reverb", 0.0f, 1.0f, 0.12f);
        addFloat("cab", "Cabinet", 0.0f, 1.0f, 0.8f);
        return p;
    }
}

juce::AudioProcessorValueTreeState::ParameterLayout StageForgeAudioProcessor::createParameterLayout()
{
    return makeLayout();
}

StageForgeAudioProcessor::StageForgeAudioProcessor()
    : AudioProcessor(BusesProperties()
        .withInput("Input", juce::AudioChannelSet::stereo(), true)
        .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      parameters(*this, nullptr, "PARAMETERS", createParameterLayout())
{
}

bool StageForgeAudioProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const
{
    const auto& out = layouts.getMainOutputChannelSet();
    const auto& in  = layouts.getMainInputChannelSet();

    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo())
        return false;

    if (in != out)
        return false;

    return true;
}

void StageForgeAudioProcessor::prepareToPlay(double sr, int samplesPerBlock)
{
    currentSampleRate = (sr > 0.0) ? sr : 44100.0;
    const auto numCh = static_cast<juce::uint32>(juce::jmax(1, getTotalNumOutputChannels()));
    juce::dsp::ProcessSpec spec { currentSampleRate, static_cast<juce::uint32>(samplesPerBlock), numCh };

    lowShelf.prepare(spec);
    midPeak.prepare(spec);
    highShelf.prepare(spec);

    chorus.prepare(spec);
    chorus.setRate(0.25f);
    chorus.setDepth(0.2f);
    chorus.setCentreDelay(7.0f);
    chorus.setFeedback(0.08f);
    chorus.setMix(0.5f);

    delay.prepare(spec);
    delay.setMaximumDelayInSamples(static_cast<int>(currentSampleRate * 1.5));
    delay.reset();

    reverb.prepare(spec);
    reverb.reset();
    gateEnvelope = 0.0f;
}

void StageForgeAudioProcessor::releaseResources() {}

float StageForgeAudioProcessor::processAmpSample(float x, float gain, int mode, float drive) noexcept
{
    const float pre = x * (1.0f + drive * 5.0f) * (0.8f + gain * 1.2f);
    if (mode == 0) // LEAD - modern high gain
    {
        const float a = std::tanh(pre * 2.2f);
        return std::tanh(a * 1.75f);
    }
    if (mode == 1) // CRUNCH
        return std::tanh(pre * 1.35f) * 0.92f;

    // CLEAN
    return std::tanh(pre * 0.82f) * 0.9f;
}

void StageForgeAudioProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int inChannels  = getTotalNumInputChannels();
    const int outChannels = getTotalNumOutputChannels();
    const int samples     = buffer.getNumSamples();

    for (int ch = inChannels; ch < outChannels; ++ch)
        buffer.clear(ch, 0, samples);

    const int mode        = static_cast<int>(getParam(parameters, "channel"));
    const float gain      = getParam(parameters, "gain") / 10.0f;
    const float master    = getParam(parameters, "master");
    const float drive     = getParam(parameters, "overdrive");
    const float gate      = getParam(parameters, "gate");
    const float delayMix  = getParam(parameters, "delay");
    const float chorusMix = getParam(parameters, "chorus");
    const float reverbMix = getParam(parameters, "reverb");
    const float cab       = getParam(parameters, "cab");

    const float bass     = getParam(parameters, "bass") / 5.0f - 1.0f;
    const float mid      = getParam(parameters, "middle") / 5.0f - 1.0f;
    const float treble   = getParam(parameters, "treble") / 5.0f - 1.0f;
    const float presence = getParam(parameters, "presence") / 5.0f - 1.0f;

    *lowShelf.state = *Coeffs::makeLowShelf(currentSampleRate, 120.0f, 0.707f,
        juce::Decibels::decibelsToGain(bass * 9.0f));
    *midPeak.state = *Coeffs::makePeakFilter(currentSampleRate, 750.0f, 0.8f,
        juce::Decibels::decibelsToGain(mid * 8.0f));
    *highShelf.state = *Coeffs::makeHighShelf(currentSampleRate, 4200.0f, 0.707f,
        juce::Decibels::decibelsToGain(treble * 8.0f));

    const float threshold = 0.0005f + gate * 0.018f;
    for (int ch = 0; ch < inChannels; ++ch)
    {
        auto* data = buffer.getWritePointer(ch);
        for (int i = 0; i < samples; ++i)
        {
            const float input = data[i];
            gateEnvelope = std::max(std::abs(input), gateEnvelope * 0.9993f);
            const float gateGain = gateEnvelope < threshold
                ? 0.0f
                : juce::jlimit(0.0f, 1.0f, (gateEnvelope - threshold) / (threshold * 2.0f));

            float y = processAmpSample(input * gateGain, gain, mode, drive);
            y = (1.0f - cab) * y + cab * (0.82f * y - 0.12f * std::tanh(y * 5.0f));
            y *= (1.0f + presence * 0.16f);
            data[i] = y;
        }
    }

    juce::dsp::AudioBlock<float> block(buffer);
    juce::dsp::ProcessContextReplacing<float> context(block);
    lowShelf.process(context);
    midPeak.process(context);
    highShelf.process(context);

    chorus.setMix(chorusMix * 0.5f);
    chorus.process(context);

    const float delaySamples = static_cast<float>(currentSampleRate * (0.18 + delayMix * 0.42));
    delay.setDelay(delaySamples);
    for (int ch = 0; ch < inChannels; ++ch)
    {
        auto* d = buffer.getWritePointer(ch);
        for (int i = 0; i < samples; ++i)
        {
            const float in = d[i];
            const float delayed = delay.popSample(ch);
            delay.pushSample(ch, in + delayed * 0.28f);
            d[i] = in * (1.0f - delayMix * 0.55f) + delayed * delayMix * 0.55f;
        }
    }

    juce::dsp::Reverb::Parameters rp;
    rp.roomSize   = 0.35f;
    rp.damping    = 0.55f;
    rp.wetLevel   = reverbMix * 0.35f;
    rp.dryLevel   = 1.0f - reverbMix * 0.2f;
    rp.width      = 1.0f;
    rp.freezeMode = 0.0f;
    reverb.setParameters(rp);
    reverb.process(context);

    buffer.applyGain(juce::jlimit(0.0f, 1.0f, master));
}

void StageForgeAudioProcessor::setCurrentProgram(int index)
{
    currentProgram = juce::jlimit(0, 3, index);
    loadFactoryPreset(currentProgram);
}

const juce::String StageForgeAudioProcessor::getProgramName(int index)
{
    return presetNames[juce::jlimit(0, presetNames.size() - 1, index)];
}

void StageForgeAudioProcessor::loadFactoryPreset(int index)
{
    auto set = [this](const char* id, float value)
    {
        if (auto* p = parameters.getParameter(id))
            p->setValueNotifyingHost(p->convertTo0to1(value));
    };

    if (index == 0) { // Paradigm
        set("channel", 0); set("gain", 7.4f); set("bass", 4.2f); set("middle", 5.8f);
        set("treble", 6.2f); set("presence", 6.0f); set("master", 0.72f);
        set("gate", 0.30f); set("overdrive", 0.22f); set("delay", 0.16f);
        set("chorus", 0.0f); set("reverb", 0.10f); set("cab", 0.85f);
    } else if (index == 1) { // The Stage
        set("channel", 1); set("gain", 5.7f); set("bass", 5.0f); set("middle", 6.2f);
        set("treble", 5.8f); set("presence", 5.4f); set("master", 0.72f);
        set("gate", 0.12f); set("overdrive", 0.12f); set("delay", 0.08f);
        set("chorus", 0.0f); set("reverb", 0.14f); set("cab", 0.90f);
    } else if (index == 2) { // Angels
        set("channel", 0); set("gain", 6.6f); set("bass", 4.8f); set("middle", 6.8f);
        set("treble", 5.8f); set("presence", 5.2f); set("master", 0.68f);
        set("gate", 0.20f); set("overdrive", 0.12f); set("delay", 0.32f);
        set("chorus", 0.05f); set("reverb", 0.22f); set("cab", 0.85f);
    } else { // Cosmic Clean
        set("channel", 2); set("gain", 2.2f); set("bass", 5.4f); set("middle", 5.0f);
        set("treble", 6.4f); set("presence", 6.0f); set("master", 0.78f);
        set("gate", 0.04f); set("overdrive", 0.0f); set("delay", 0.18f);
        set("chorus", 0.38f); set("reverb", 0.32f); set("cab", 0.25f);
    }
}

void StageForgeAudioProcessor::getStateInformation(juce::MemoryBlock& dest)
{
    auto state = parameters.copyState();
    std::unique_ptr<juce::XmlElement> xml(state.createXml());
    if (xml != nullptr)
        copyXmlToBinary(*xml, dest);
}

void StageForgeAudioProcessor::setStateInformation(const void* data, int size)
{
    std::unique_ptr<juce::XmlElement> xml(getXmlFromBinary(data, size));
    if (xml != nullptr && xml->hasTagName(parameters.state.getType()))
        parameters.replaceState(juce::ValueTree::fromXml(*xml));
}

juce::AudioProcessorEditor* StageForgeAudioProcessor::createEditor()
{
    return new StageForgeAudioProcessorEditor(*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new StageForgeAudioProcessor();
}
```[cite: 15, 19, 20]

### 2. `Source/PluginEditor.cpp`

```cpp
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
```[cite: 13, 19, 20]
