#pragma once
#include "PluginProcessor.h"
#include <array>
#include <cstdint>
#include <functional>
#include <vector>
#include <juce_dsp/juce_dsp.h>

class ForceLookAndFeel final : public juce::LookAndFeel_V4 {
public:
    void drawRotarySlider(juce::Graphics&,int,int,int,int,float,float,float,juce::Slider&) override;
    juce::Font getComboBoxFont(juce::ComboBox&) override;
    juce::Font getTextButtonFont(juce::TextButton&,int buttonHeight) override;
    ForceLookAndFeel();
    void drawComboBox(juce::Graphics&,int,int,bool,int,int,int,int,juce::ComboBox&) override;
    void positionComboBoxText(juce::ComboBox&,juce::Label&) override;
    juce::Font getPopupMenuFont() override;
    void drawPopupMenuBackground(juce::Graphics&,int,int) override;
    void drawPopupMenuItem(juce::Graphics&,const juce::Rectangle<int>&,bool,bool,bool,bool,bool,const juce::String&,const juce::String&,const juce::Drawable*,const juce::Colour*) override;
    void getIdealPopupMenuItemSize(const juce::String&,bool,int,int&,int&) override;
    void drawButtonBackground(juce::Graphics&,juce::Button&,const juce::Colour&,bool,bool) override;
};

class ResettableSlider final : public juce::Slider {
public:
    std::function<void()> onModifierClick;
    void mouseDown(const juce::MouseEvent& event) override {
        if(event.mods.isCtrlDown()||event.mods.isCommandDown()){
            if(onModifierClick)onModifierClick();
            return;
        }
        juce::Slider::mouseDown(event);
    }
};

class ForceMultiCompressorAudioProcessorEditor final : public juce::AudioProcessorEditor, private juce::Timer {
public:
    explicit ForceMultiCompressorAudioProcessorEditor(ForceMultiCompressorAudioProcessor&);
    ~ForceMultiCompressorAudioProcessorEditor() override;
    void paint(juce::Graphics&) override;
    void resized() override;
private:
    class FrequencyDisplay final : public juce::Component {
    public:
        explicit FrequencyDisplay(ForceMultiCompressorAudioProcessorEditor& e):owner(e){}
        void paint(juce::Graphics&) override;
        void mouseDown(const juce::MouseEvent&) override;
        void mouseDrag(const juce::MouseEvent&) override;
        void mouseUp(const juce::MouseEvent&) override;
    private:
        ForceMultiCompressorAudioProcessorEditor& owner;
        int selected=-1;
    };
    using SliderAttachment=juce::AudioProcessorValueTreeState::SliderAttachment;
    using ButtonAttachment=juce::AudioProcessorValueTreeState::ButtonAttachment;
    using ComboAttachment=juce::AudioProcessorValueTreeState::ComboBoxAttachment;
    void addLabel(juce::Label&,const juce::String&,float size,bool bold=false,juce::Justification=juce::Justification::centredLeft);
    void attachKnob(juce::Slider&,juce::Label&,const juce::String&,const juce::String&,float,float,float,int);
    void setCrossoverFromX(int,float);
    juce::File favoriteStateFile() const;
    juce::String selectedPresetKey() const;
    void loadFavoriteState();
    void saveFavoriteState() const;
    void refreshFavoriteButton();
    void saveUserPreset(const juce::String&);
    void timerCallback() override;
    void observeParameterState();
    void undoLastEdit();
    void redoLastEdit();
    void refreshHistoryButtons();
    ForceMultiCompressorAudioProcessor& processor;
    std::vector<juce::ValueTree> undoHistory,redoHistory;
    juce::ValueTree lastObservedEditState,lastCommittedEditState;
    std::uint32_t lastEditChangeTimeMs=0;
    bool editChangePending=false,applyingHistory=false;
    static constexpr int spectrumSize=ForceMultiCompressorAudioProcessor::analysisFrameSize;
    static constexpr size_t spectrumBinCount=64;
    juce::dsp::FFT spectrumFft{11};
    juce::dsp::WindowingFunction<float> spectrumWindow{spectrumSize,juce::dsp::WindowingFunction<float>::hann,false};
    std::array<float,spectrumSize*2> inputLeftFftData{},inputRightFftData{},outputLeftFftData{},outputRightFftData{};
    std::array<float,spectrumBinCount> inputSpectrumDb{},outputSpectrumDb{};
    std::uint64_t lastSpectrumSamplePosition=0;
    float displayInputMeter=0.0f,displayOutputMeter=0.0f;
    std::array<float,5> displayBandInputMeters{},displayBandOutputMeters{},displayReductionDb{};
    ForceLookAndFeel look;
    FrequencyDisplay graph;
    std::array<ResettableSlider,5*7> bandSliders;
    std::array<juce::Label,5*7> bandNames,bandValues;
    std::array<std::unique_ptr<SliderAttachment>,5*7> bandAttachments;
    std::array<juce::ComboBox,5> bandCircuits;
    std::array<std::unique_ptr<ComboAttachment>,5> bandCircuitAttachments;
    std::array<std::array<juce::TextButton,3>,5> bandSwitches;
    std::array<std::unique_ptr<ButtonAttachment>,15> switchAttachments;
    std::array<ResettableSlider,4> crossoverSliders;
    std::array<juce::Label,4> crossoverLabels;
    std::array<std::unique_ptr<SliderAttachment>,4> crossoverAttachments;
    std::array<ResettableSlider,4> masterSliders;
    std::array<juce::Label,4> masterNames,masterValues;
    std::array<std::unique_ptr<SliderAttachment>,4> masterAttachments;
    std::array<juce::ComboBox,6> globalCombos;
    std::array<std::unique_ptr<ComboAttachment>,6> globalComboAttachments;
    juce::ComboBox presetBox;
    std::vector<juce::File> userPresetFiles;
    juce::StringArray favoriteKeys;
    std::array<juce::TextButton,3> headerButtons;
    juce::TextButton previousButton{"<"},nextButton{">"},saveButton{"SAVE +"},favoriteButton{"FAV"},bypassButton{"BYPASS"};
    std::unique_ptr<ButtonAttachment> bypassAttachment;
    std::array<juce::Label,5> bandTitles;
    std::array<juce::Label,5> bandAlgorithms;
    juce::Label versionLabel,brandLabel,titleLabel,subtitleLabel,sectionLabel,sectionNote,phaseLabel,masterLabel,masterNote,footerLeft,footerCenter,footerRight,legendLabel;
    std::array<juce::Label,4> masterControlLabels;
    std::array<juce::TextButton,5> sidechainButtons;
    std::array<ResettableSlider,5> sidechainSliders;
    std::array<std::unique_ptr<SliderAttachment>,5> sidechainAttachments;
    std::array<std::unique_ptr<ButtonAttachment>,5> sidechainButtonAttachments;
    std::array<juce::Label,5> sidechainUnits;
    juce::TextButton addBandButton{"+"},removeBandButton{"-"},sizeButton{"SIZE"};
    juce::Label circuitLabel,bandsLabel,slopeLabel;
    juce::Label presetCaption;
    bool favorite=false;
    int lastObservedProgram=-1;
    bool lastObservedFactorySelection=false;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(ForceMultiCompressorAudioProcessorEditor)
};
