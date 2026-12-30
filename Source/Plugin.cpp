#include <juce_audio_processors/juce_audio_processors.h>
#include "ChoirEngine.h"
using APVTS = juce::AudioProcessorValueTreeState;

class ChoirPlugin : public juce::AudioProcessor {
public:
    ChoirPlugin() : AudioProcessor(BusesProperties()
        .withInput("Input", juce::AudioChannelSet::stereo(), true)
        .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
        state(*this, nullptr, "P", layout()) {}

    static APVTS::ParameterLayout layout() {
        using C = juce::AudioParameterChoice; using F = juce::AudioParameterFloat;
        APVTS::ParameterLayout l;
        l.add(std::make_unique<C>(juce::ParameterID{"mode",1}, "Chorale", juce::StringArray{"Hommes","Femmes","Enfants","Cri","Mixte"}, 4));
        l.add(std::make_unique<C>(juce::ParameterID{"lead",1}, "Voix du lead", juce::StringArray{"Grave (homme)","Aigue (femme)"}, 0));
        l.add(std::make_unique<juce::AudioParameterInt>(juce::ParameterID{"voices",1}, "Nombre de voix", 4, 16, 10));
        auto pct = [&](const char* id, const char* name, float def) {
            l.add(std::make_unique<F>(juce::ParameterID{id,1}, name, juce::NormalisableRange<float>(0.f,1.f,0.01f), def)); };
        pct("human","Humanisation",0.5f); pct("width","Largeur stereo",0.8f);
        pct("mix","Mix chorale",0.8f);    pct("reverb","Reverb",0.25f);
        l.add(std::make_unique<F>(juce::ParameterID{"out",1}, "Sortie (dB)", -24.f, 12.f, 0.f));
        return l;
    }
    void prepareToPlay(double sr, int) override { engine.prepare(sr); setLatencySamples(engine.latency()); }
    void releaseResources() override {}
    bool isBusesLayoutSupported(const BusesLayout& b) const override {
        auto i = b.getMainInputChannelSet(), o = b.getMainOutputChannelSet();
        return o == juce::AudioChannelSet::stereo() && (i == o || i == juce::AudioChannelSet::mono());
    }
    void processBlock(juce::AudioBuffer<float>& buf, juce::MidiBuffer&) override {
        juce::ScopedNoDenormals noDenormals;
        if (getTotalNumInputChannels() == 1) buf.copyFrom(1, 0, buf, 0, 0, buf.getNumSamples());
        auto get = [&](const char* id) { return state.getRawParameterValue(id)->load(); };
        ChoirParams p { (int)get("mode"), (int)get("lead"), (int)get("voices"),
                        get("human"), get("width"), get("mix"), get("reverb"), get("out") };
        engine.process(buf.getWritePointer(0), buf.getWritePointer(1), buf.getNumSamples(), p);
    }
    juce::AudioProcessorEditor* createEditor() override { return new juce::GenericAudioProcessorEditor(*this); }
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "ChoirLead"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 2.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}
    void getStateInformation(juce::MemoryBlock& d) override {
        if (auto xml = state.copyState().createXml()) copyXmlToBinary(*xml, d); }
    void setStateInformation(const void* d, int n) override {
        if (auto xml = getXmlFromBinary(d, n)) state.replaceState(juce::ValueTree::fromXml(*xml)); }
private:
    APVTS state;
    ChoirEngine engine;
};
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new ChoirPlugin(); }
