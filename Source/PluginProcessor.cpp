#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
    juce::StringArray presetNames { "Paradigm", "The Stage", "Angels", "Cosmic Clean" };
    float param(juce::AudioProcessorValueTreeState& state, const char* id)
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
            p.add(std::make_unique<APF>(juce::ParameterID { id, 1 }, name,
                juce::NormalisableRange<float>(min, max, 0.01f), def));
        };
        p.add(std::make_unique<APChoice>(juce::ParameterID { "channel", 1 }, "Channel",
            juce::StringArray { "LEAD", "CRUNCH", "CLEAN" }, 0));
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
        addFloat("cab", "Cabinet", 0.0f, 1.0f, 0.0f);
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

void StageForgeAudioProcessor::prepareToPlay(double sr, int samplesPerBlock)
{
    currentSampleRate = sr;
    juce::dsp::ProcessSpec spec { sr, (juce::uint32) samplesPerBlock,
        (juce::uint32) getTotalNumOutputChannels() };

    lowCut.prepare(spec); lowShelf.prepare(spec); midPeak.prepare(spec);
    highShelf.prepare(spec); highCut.prepare(spec);
    chorus.prepare(spec);
    chorus.setRate(0.25f);
    chorus.setDepth(0.2f);
    chorus.setCentreDelay(7.0f);
    chorus.setFeedback(0.08f);
    chorus.setMix(0.5f);
    delay.prepare(spec);
    delay.setMaximumDelayInSamples((int) (sr * 1.5));
    delay.reset();
    reverb.reset();
    gateEnvelope = 0.0f;
}

void StageForgeAudioProcessor::releaseResources() {}

float StageForgeAudioProcessor::processAmpSample(float x, float gain, int, int mode, float drive) noexcept
{
    const float pre = x * (1.0f + drive * 5.0f) * (0.8f + gain * 1.2f);
    float y = 0.0f;
    if (mode == 0) // modern high gain
    {
        const float a = std::tanh(pre * 2.2f);
        y = std::tanh(a * 1.75f);
    }
    else if (mode == 1) // crunchy, more dynamics
        y = std::tanh(pre * 1.35f) * 0.92f;
    else // clean with gentle saturation
        y = std::tanh(pre * 0.82f) * 0.9f;
    return y;
}

void StageForgeAudioProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int channels = getTotalNumInputChannels();
    const int samples = buffer.getNumSamples();
    for (int ch = getTotalNumInputChannels(); ch < getTotalNumOutputChannels(); ++ch)
        buffer.clear(ch, 0, samples);

    const int mode = (int) param(parameters, "channel");
    const float gain = param(parameters, "gain") / 10.0f;
    const float master = param(parameters, "master");
    const float drive = param(parameters, "overdrive");
    const float gate = param(parameters, "gate");
    const float delayMix = param(parameters, "delay");
    const float chorusMix = param(parameters, "chorus");
    const float reverbMix = param(parameters, "reverb");
    const float cab = param(parameters, "cab");

    const float bass = param(parameters, "bass") / 5.0f - 1.0f;
    const float mid = param(parameters, "middle") / 5.0f - 1.0f;
    const float treble = param(parameters, "treble") / 5.0f - 1.0f;
    const float presence = param(parameters, "presence") / 5.0f - 1.0f;

    lowShelf.state = juce::dsp::IIR::Coefficients<float>::makeLowShelf(currentSampleRate, 120.0, 0.707,
        juce::Decibels::decibelsToGain(bass * 9.0f));
    midPeak.state = juce::dsp::IIR::Coefficients<float>::makePeakFilter(currentSampleRate, 750.0, 0.8,
        juce::Decibels::decibelsToGain(mid * 8.0f));
    highShelf.state = juce::dsp::IIR::Coefficients<float>::makeHighShelf(currentSampleRate, 4200.0, 0.707,
        juce::Decibels::decibelsToGain(treble * 8.0f));

    const float threshold = 0.0005f + gate * 0.018f;
    for (int ch = 0; ch < channels; ++ch)
    {
        auto* data = buffer.getWritePointer(ch);
        for (int i = 0; i < samples; ++i)
        {
            const float input = data[i];
            gateEnvelope = std::max(std::abs(input), gateEnvelope * 0.9993f);
            const float gateGain = gateEnvelope < threshold ? 0.0f :
                juce::jlimit(0.0f, 1.0f, (gateEnvelope - threshold) / (threshold * 2.0f));
            float y = processAmpSample(input * gateGain, gain, ch, mode, drive);
            // Compact speaker/cabinet voicing approximation, with selectable voicing.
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

    // Time-based effects are kept subtle by default.
    chorus.setMix(chorusMix * 0.5f);
    chorus.process(context);

    const float delaySamples = (float) (currentSampleRate * (0.18 + delayMix * 0.42));
    for (int ch = 0; ch < channels; ++ch)
    {
        delay.setDelay(delaySamples);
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
    rp.roomSize = 0.35f; rp.damping = 0.55f; rp.wetLevel = reverbMix * 0.35f;
    rp.dryLevel = 1.0f - reverbMix * 0.2f; rp.width = 1.0f; rp.freezeMode = 0.0f;
    reverb.setParameters(rp);
    reverb.processStereo(buffer.getWritePointer(0),
        channels > 1 ? buffer.getWritePointer(1) : buffer.getWritePointer(0), samples);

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
    if (index == 0) { // Paradigm - tight modern lead
        set("channel", 0); set("gain", 7.4f); set("bass", 4.2f); set("middle", 5.8f);
        set("treble", 6.2f); set("presence", 6.0f); set("master", 0.72f);
        set("gate", 0.30f); set("overdrive", 0.22f); set("delay", 0.16f);
        set("chorus", 0.0f); set("reverb", 0.10f); set("cab", 0.85f);
    } else if (index == 1) { // The Stage - open crunch
        set("channel", 1); set("gain", 5.7f); set("bass", 5.0f); set("middle", 6.2f);
        set("treble", 5.8f); set("presence", 5.4f); set("master", 0.72f);
        set("gate", 0.12f); set("overdrive", 0.12f); set("delay", 0.08f);
        set("chorus", 0.0f); set("reverb", 0.14f); set("cab", 0.9f);
    } else if (index == 2) { // Angels - melodic lead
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
    copyXmlToBinary(*xml, dest);
}
void StageForgeAudioProcessor::setStateInformation(const void* data, int size)
{
    std::unique_ptr<juce::XmlElement> xml(getXmlFromBinary(data, size));
    if (xml && xml->hasTagName(parameters.state.getType()))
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
