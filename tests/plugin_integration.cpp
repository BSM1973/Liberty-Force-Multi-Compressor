#include "PluginProcessor.h"
#include <cmath>
#include <iostream>

namespace {
int fail(const char* message) {
    std::cerr << message << '\\n';
    return 1;
}

bool setParameter(ForceMultiCompressorAudioProcessor& processor, const juce::String& id, float value) {
    auto* parameter = processor.state.getParameter(id);
    if (parameter == nullptr)
        return false;
    parameter->setValueNotifyingHost(parameter->convertTo0to1(value));
    return true;
}

bool parameterNear(const ForceMultiCompressorAudioProcessor& processor, const juce::String& id,
                   float expected, float tolerance = 0.02f) {
    const auto* value = processor.state.getRawParameterValue(id);
    return value != nullptr && std::abs(value->load(std::memory_order_relaxed) - expected) <= tolerance;
}
}

int main() {
    ForceMultiCompressorAudioProcessor processor;
    if (processor.getNumPrograms() != 100)
        return fail("The host-facing program count is not 100");

    for (int index = 0; index < processor.getNumPrograms(); ++index) {
        processor.setCurrentProgram(index);
        if (processor.getCurrentProgram() != index || !processor.hasFactoryPresetSelection()
            || processor.getProgramName(index).isEmpty())
            return fail("Factory program selection failed through the AudioProcessor interface");
    }

    processor.setCurrentProgram(72);
    juce::MemoryBlock factoryState;
    processor.getStateInformation(factoryState);
    ForceMultiCompressorAudioProcessor factoryRestored;
    factoryRestored.setStateInformation(factoryState.getData(), static_cast<int>(factoryState.getSize()));
    if (factoryRestored.getCurrentProgram() != 72 || !factoryRestored.hasFactoryPresetSelection()
        || !parameterNear(factoryRestored, "bands", 2.0f, 0.01f))
        return fail("Factory program state did not survive a host state round-trip");

    if (!setParameter(processor, "input", 3.5f)
        || !setParameter(processor, "band2_attack", 2.5f)
        || !setParameter(processor, "band4_circuit", 4.0f))
        return fail("A host-automatable parameter could not be found");

    juce::MemoryBlock customState;
    processor.getStateInformation(customState);
    ForceMultiCompressorAudioProcessor customRestored;
    customRestored.setStateInformation(customState.getData(), static_cast<int>(customState.getSize()));
    if (customRestored.hasFactoryPresetSelection()
        || !parameterNear(customRestored, "input", 3.5f)
        || !parameterNear(customRestored, "band2_attack", 2.5f)
        || !parameterNear(customRestored, "band4_circuit", 4.0f, 0.01f))
        return fail("Custom parameter state did not survive a host state round-trip");

    constexpr double rates[] = {44100.0, 48000.0, 96000.0, 192000.0};
    for (double rate : rates) {
        ForceMultiCompressorAudioProcessor audioProcessor;
        audioProcessor.prepareToPlay(rate, 512);
        juce::AudioBuffer<float> buffer(2, 512);
        for (int channel = 0; channel < buffer.getNumChannels(); ++channel) {
            auto* data = buffer.getWritePointer(channel);
            for (int sample = 0; sample < buffer.getNumSamples(); ++sample)
                data[sample] = 0.25f * std::sin(2.0 * 3.141592653589793 * 997.0 * sample / rate);
        }
        juce::MidiBuffer midi;
        audioProcessor.processBlock(buffer, midi);
        double energy = 0.0;
        for (int channel = 0; channel < buffer.getNumChannels(); ++channel) {
            const auto* data = buffer.getReadPointer(channel);
            for (int sample = 0; sample < buffer.getNumSamples(); ++sample) {
                if (!std::isfinite(data[sample]))
                    return fail("AudioProcessor emitted a non-finite output sample");
                energy += static_cast<double>(data[sample]) * data[sample];
            }
        }
        if (energy <= 1.0e-8)
            return fail("AudioProcessor produced silence for a finite input signal");
    }

    std::cout << "AudioProcessor programs, state restore, and four sample rates passed\\n";
    return 0;
}
