#include "PluginEditor.h"
#include "FactoryPresets.h"
#include <algorithm>
#include <cstdlib>

namespace {
const juce::Colour bg=juce::Colour::fromRGB(48,55,59),panel=juce::Colour::fromRGB(42,50,54),edge=juce::Colour::fromRGB(91,106,112),ink=juce::Colour::fromRGB(215,223,225),muted=juce::Colour::fromRGB(153,167,171);
const std::array<juce::Colour,5> accents={juce::Colour::fromRGB(131,193,186),juce::Colour::fromRGB(170,168,207),juce::Colour::fromRGB(196,200,121),juce::Colour::fromRGB(214,155,117),juce::Colour::fromRGB(153,190,209)};
juce::Font interfaceFont(float height,int style=juce::Font::plain){return juce::Font("Arial",height,style);}
// Editor dimensions are logical pixels, independent of the Retina backing scale.
juce::Point<int> maximumEditorSize(const juce::Component* editor=nullptr){
    const auto& displays=juce::Desktop::getInstance().getDisplays();
    const auto* display=editor!=nullptr&&editor->isShowing()
        ? displays.getDisplayForRect(editor->getScreenBounds()) : displays.getPrimaryDisplay();
    if(display==nullptr)return {1638,1093};
    const auto area=display->userArea;
    const double scale=std::min(static_cast<double>(area.getWidth())*.98/2048.0,
                               static_cast<double>(std::max(1,area.getHeight()-36))/1366.0);
    return {std::max(1,static_cast<int>(std::floor(2048.0*scale))),
            std::max(1,static_cast<int>(std::floor(1366.0*scale)))};
}
juce::Point<int> fitEditorSize(int targetWidth,juce::Point<int> maximum){
    const double scale=std::min({static_cast<double>(targetWidth)/2048.0,
                                static_cast<double>(maximum.x)/2048.0,
                                static_cast<double>(maximum.y)/1366.0});
    return {std::max(1,juce::roundToInt(2048.0*scale)),
            std::max(1,juce::roundToInt(1366.0*scale))};
}
constexpr int defaultEditorWidth=1152;
juce::Point<int> initialEditorSize(){return fitEditorSize(defaultEditorWidth,maximumEditorSize());}
juce::String bandPrefix(int i){return "band"+juce::String(i+1)+"_";}
void setChoice(juce::AudioProcessorValueTreeState& state,const juce::String& id,int index){if(auto* p=state.getParameter(id))p->setValueNotifyingHost(p->convertTo0to1(static_cast<float>(index)));}
void resetParameter(juce::AudioProcessorValueTreeState& state,const juce::String& id,float value){if(auto* p=state.getParameter(id)){p->beginChangeGesture();p->setValueNotifyingHost(p->convertTo0to1(value));p->endChangeGesture();}}
float frequencyX(float hz,float x,float width){const float t=std::log(std::clamp(hz,20.0f,20000.0f)/20.0f)/std::log(1000.0f);return x+width*t;}
juce::String levelText(float linear){if(linear<1.0e-6f)return "-INF";return juce::String(20.0f*std::log10(linear),1);}
}

ForceLookAndFeel::ForceLookAndFeel(){
    setColour(juce::ComboBox::backgroundColourId,juce::Colour(0xff252e32));
    setColour(juce::ComboBox::textColourId,ink);
    setColour(juce::ComboBox::outlineColourId,edge);
    setColour(juce::PopupMenu::backgroundColourId,juce::Colour(0xff20282c));
    setColour(juce::PopupMenu::textColourId,ink);
    setColour(juce::PopupMenu::highlightedBackgroundColourId,juce::Colour(0xff354b4a));
    setColour(juce::PopupMenu::highlightedTextColourId,juce::Colour(0xffe6f4f1));
    setColour(juce::TextButton::buttonColourId,juce::Colour(0xff414d52));
    setColour(juce::TextButton::textColourOffId,ink);
    setColour(juce::TextButton::textColourOnId,juce::Colour(0xffe8f7f4));
    setColour(juce::TextEditor::backgroundColourId,juce::Colour(0xff192125));
    setColour(juce::TextEditor::textColourId,ink);
    setColour(juce::TextEditor::outlineColourId,edge);
    setColour(juce::TextEditor::focusedOutlineColourId,accents[0]);
    setColour(juce::ListBox::backgroundColourId,juce::Colour(0xff20282c));
}
juce::Font ForceLookAndFeel::getComboBoxFont(juce::ComboBox& box){return interfaceFont(std::clamp(static_cast<float>(box.getHeight())*.55f,9.0f,15.0f));}
void ForceLookAndFeel::drawComboBox(juce::Graphics& g,int w,int h,bool down,int,int,int,int,juce::ComboBox& box){
    if(w<2||h<2)return;
    const auto r=juce::Rectangle<float>(0,0,(float)w,(float)h).reduced(.75f);
    const auto base=juce::Colour(0xff252e32);
    juce::ColourGradient gradient(base.brighter(down?.18f:.10f),0,0,base.darker(.14f),0,(float)h,false);
    g.setGradientFill(gradient);g.fillRoundedRectangle(r,4.0f);
    g.setColour(box.isPopupActive()||box.hasKeyboardFocus(true)?accents[0]:edge.withAlpha(.8f));g.drawRoundedRectangle(r,4.0f,1.0f);
    const float x=w-std::min(12.0f,h*.38f),y=h*.49f,d=std::min(4.0f,h*.19f);
    juce::Path chevron;chevron.startNewSubPath(x-d,y-d*.5f);chevron.lineTo(x,y+d*.5f);chevron.lineTo(x+d,y-d*.5f);
    g.setColour(accents[0]);g.strokePath(chevron,juce::PathStrokeType(1.4f,juce::PathStrokeType::curved,juce::PathStrokeType::rounded));
}
void ForceLookAndFeel::positionComboBoxText(juce::ComboBox& b,juce::Label& l){
    l.setBounds(5,1,std::max(0,b.getWidth()-std::min(24,b.getHeight()+5)),std::max(0,b.getHeight()-2));
    l.setFont(getComboBoxFont(b));l.setJustificationType(juce::Justification::centredLeft);
}
juce::Font ForceLookAndFeel::getPopupMenuFont(){return interfaceFont(14.0f);}
void ForceLookAndFeel::getIdealPopupMenuItemSize(const juce::String& text,bool separator,int standard,int& width,int& height){
    height=separator?8:std::max(30,standard);
    width=separator?80:std::max(160,getPopupMenuFont().getStringWidth(text)+58);
}
void ForceLookAndFeel::drawPopupMenuBackground(juce::Graphics& g,int w,int h){
    g.fillAll(juce::Colour(0xff20282c));g.setColour(edge);g.drawRect(0,0,w,h,1);
}
void ForceLookAndFeel::drawPopupMenuItem(juce::Graphics& g,const juce::Rectangle<int>& area,bool separator,bool active,bool highlighted,bool ticked,bool submenu,const juce::String& text,const juce::String& shortcut,const juce::Drawable* icon,const juce::Colour* textColour){
    auto r=area.reduced(5,2);
    if(separator){g.setColour(edge.withAlpha(.5f));g.drawHorizontalLine(area.getCentreY(),(float)r.getX()+6,(float)r.getRight()-6);return;}
    if(active&&highlighted){g.setColour(juce::Colour(0xff354b4a));g.fillRoundedRectangle(r.toFloat(),4);}
    if(ticked){g.setColour(accents[0]);g.fillRoundedRectangle(juce::Rectangle<float>((float)r.getX()+3,(float)r.getY()+4,3.0f,(float)std::max(1,r.getHeight()-8)),1.5f);}
    const auto fg=(textColour!=nullptr?*textColour:(ticked?accents[0]:ink)).withMultipliedAlpha(active?1.0f:.42f);
    auto label=r.reduced(15,0);if(icon!=nullptr){auto iconBounds=label.removeFromLeft(18);icon->drawWithin(g,iconBounds.toFloat(),juce::RectanglePlacement::centred,active?1.0f:.4f);label.removeFromLeft(5);}
    if(submenu){auto a=label.removeFromRight(12);juce::Path p;p.startNewSubPath((float)a.getX()+3,(float)a.getCentreY()-4);p.lineTo((float)a.getX()+7,(float)a.getCentreY());p.lineTo((float)a.getX()+3,(float)a.getCentreY()+4);g.setColour(fg);g.strokePath(p,juce::PathStrokeType(1.2f));}
    if(shortcut.isNotEmpty()){auto k=label.removeFromRight(std::min(label.getWidth()/2,getPopupMenuFont().getStringWidth(shortcut)+12));g.setFont(interfaceFont(11));g.setColour(muted);g.drawFittedText(shortcut,k,juce::Justification::centredRight,1);}
    g.setColour(fg);g.setFont(interfaceFont(14,ticked?juce::Font::bold:juce::Font::plain));g.drawFittedText(text,label,juce::Justification::centredLeft,1);
}
void ForceLookAndFeel::drawButtonBackground(juce::Graphics& g,juce::Button& b,const juce::Colour& supplied,bool over,bool down){
    auto r=b.getLocalBounds().toFloat().reduced(.75f);if(r.isEmpty())return;
    auto colour=b.getToggleState()?juce::Colour(0xff354b4a):supplied;
    if(over)colour=colour.brighter(.13f);if(down)colour=colour.darker(.14f);if(!b.isEnabled())colour=colour.withMultipliedAlpha(.5f);
    juce::ColourGradient fill(colour.brighter(.08f),0,r.getY(),colour.darker(.18f),0,r.getBottom(),false);
    g.setGradientFill(fill);g.fillRoundedRectangle(r,4);g.setColour(b.getToggleState()?accents[0]:edge.withAlpha(.7f));g.drawRoundedRectangle(r,4,1);
}
juce::Font ForceLookAndFeel::getTextButtonFont(juce::TextButton&,int buttonHeight){return interfaceFont(std::clamp(buttonHeight*.32f,10.0f,16.0f),juce::Font::bold);}

void ForceLookAndFeel::drawRotarySlider(juce::Graphics& g,int x,int y,int w,int h,float pos,float start,float end,juce::Slider& slider){
    juce::ignoreUnused(slider);const float size=std::min(w,h),cx=x+w*.5f,cy=y+h*.5f,r=size*.43f;const auto bounds=juce::Rectangle<float>(cx-r,cy-r,2*r,2*r);
    const auto accent=slider.findColour(juce::Slider::rotarySliderOutlineColourId);g.setColour(juce::Colour::fromRGB(22,29,32));g.fillEllipse(bounds.expanded(2));
    juce::ColourGradient body(juce::Colour::fromRGB(89,101,106),cx-r*.5f,cy-r*.8f,juce::Colour::fromRGB(39,48,53),cx+r*.6f,cy+r*.8f,false);g.setGradientFill(body);g.fillEllipse(bounds.reduced(5));g.setColour(juce::Colour::fromRGB(114,128,133));g.drawEllipse(bounds.reduced(5),2.0f);
    juce::Path arc;arc.addCentredArc(cx,cy,r+1,r+1,0,start,start+(end-start)*pos,true);g.setColour(accent);g.strokePath(arc,juce::PathStrokeType(4.0f,juce::PathStrokeType::curved,juce::PathStrokeType::rounded));
    const float a=start+(end-start)*pos;g.setColour(ink);g.drawLine(cx,cy,cx+std::cos(a)*(r*.58f),cy+std::sin(a)*(r*.58f),2.4f);
}

ForceMultiCompressorAudioProcessorEditor::ForceMultiCompressorAudioProcessorEditor(ForceMultiCompressorAudioProcessor& p)
    :AudioProcessorEditor(&p),processor(p),graph(*this){
    inputSpectrumDb.fill(-72.0f);outputSpectrumDb.fill(-72.0f);
    setLookAndFeel(&look);const auto initialSize=initialEditorSize(),maximumSize=maximumEditorSize();setResizable(true,true);getConstrainer()->setSizeLimits(std::min(560,initialSize.x),std::min(373,initialSize.y),maximumSize.x,maximumSize.y);getConstrainer()->setFixedAspectRatio(2048.0/1366.0);
    addAndMakeVisible(graph);
    addLabel(versionLabel,"MK I / 3.0",14,true,juce::Justification::centredRight);addLabel(brandLabel,"LIBERTY",35,true);addLabel(titleLabel,"FORCE  MULTI COMPRESSOR",37,false);addLabel(subtitleLabel,"MULTIBAND DYNAMICS PROCESSOR",14,true);addLabel(sectionLabel,"FREQUENCY & DYNAMICS",18,true);addLabel(sectionNote,"COMPLEMENTARY CROSSOVERS",14,true);addLabel(phaseLabel,"MINIMUM PHASE | NO LOOKAHEAD",12,true);addLabel(masterLabel,"MASTER",18,true);addLabel(masterNote,"SIGNAL MANAGEMENT",11,true);addLabel(footerLeft,"LIBERTY ENGINE | STEREO DYNAMICS",12,true);addLabel(footerCenter,"SHIFT + DRAG: FINE   /   DOUBLE-CLICK: VALUE   /   CTRL / CMD + CLICK: RESET",12,true,juce::Justification::centred);addLabel(footerRight,"FORCE SERIES",12,true,juce::Justification::centredRight);addLabel(circuitLabel,"CIRCUIT",15,true,juce::Justification::centredRight);addLabel(bandsLabel,"BANDS",15,true,juce::Justification::centredRight);addLabel(slopeLabel,"SLOPE",15,true,juce::Justification::centredRight);addLabel(presetCaption,"PRESET",13,true);
    for(int i=0;i<5;++i){
        addLabel(bandTitles[static_cast<size_t>(i)],"0"+juce::String(i+1)+"  "+juce::String(i==0?"LOW":i==1?"LOW MID":i==2?"HIGH MID":i==3?"HIGH":"AIR"),16,true);
        addLabel(bandAlgorithms[static_cast<size_t>(i)],"GLOBAL",10,true);
        bandCircuits[static_cast<size_t>(i)].addItemList(juce::StringArray{"Clean Digital","Vintage VCA","FET","Opto","Vari-Mu","Adaptive"},1);addAndMakeVisible(bandCircuits[static_cast<size_t>(i)]);bandCircuitAttachments[static_cast<size_t>(i)]=std::make_unique<ComboAttachment>(processor.state,bandPrefix(i)+"circuit",bandCircuits[static_cast<size_t>(i)]);
        const char* names[]={"THRESHOLD","RATIO","ATTACK","RELEASE","KNEE","MAKEUP","MIX"};const char* ids[]={"threshold","ratio","attack","release","knee","makeup","mix"};
        for(int j=0;j<7;++j){const auto k=static_cast<size_t>(i*7+j);float min[]={-60,1,.1f,5,0,-24,0},max[]={0,20,200,1000,24,24,100},def[]={-18,2,20,150,6,0,100};
            addLabel(bandNames[k],names[j],12,true,juce::Justification::centred);bandSliders[k].setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);bandSliders[k].setTextBoxStyle(juce::Slider::NoTextBox,false,0,0);bandSliders[k].setRange(min[j],max[j],j==2?.1:j==3?1:.1);bandSliders[k].setDoubleClickReturnValue(true,def[j]);bandSliders[k].onModifierClick=[this,parameterId=bandPrefix(i)+ids[j],defaultValue=def[j]]{resetParameter(processor.state,parameterId,defaultValue);};bandSliders[k].setColour(juce::Slider::rotarySliderOutlineColourId,accents[static_cast<size_t>(i)]);bandSliders[k].setTooltip(names[j]);addAndMakeVisible(bandSliders[k]);bandAttachments[k]=std::make_unique<SliderAttachment>(processor.state,bandPrefix(i)+ids[j],bandSliders[k]);addLabel(bandValues[k],"",14,true,juce::Justification::centred);bandSliders[k].onValueChange=[this,k,j]{const char* units[]={" dB"," :1"," ms"," ms"," dB"," dB"," %"};const int dp=(j==0||j==4||j==5||j==1)?1:(j==6?0:0);juce::String displayedValue(bandSliders[k].getValue(),j==2?1:dp);if(j==2&&displayedValue.endsWith(".0"))displayedValue=displayedValue.dropLastCharacters(2);bandValues[k].setText(displayedValue+units[j],juce::dontSendNotification);};bandSliders[k].onValueChange();
        }
        const char* flags[]={"solo","mute","bypass"};const char* letters[]={"S","M","B"};for(int j=0;j<3;++j){auto& b=bandSwitches[static_cast<size_t>(i)][static_cast<size_t>(j)];b.setButtonText(letters[j]);b.setClickingTogglesState(true);b.setColour(juce::TextButton::buttonOnColourId,accents[static_cast<size_t>(i)].withAlpha(.25f));addAndMakeVisible(b);switchAttachments[static_cast<size_t>(i*3+j)]=std::make_unique<ButtonAttachment>(processor.state,bandPrefix(i)+flags[j],b);}
        sidechainButtons[static_cast<size_t>(i)].setButtonText("SC HP");sidechainButtons[static_cast<size_t>(i)].setClickingTogglesState(true);addAndMakeVisible(sidechainButtons[static_cast<size_t>(i)]);sidechainButtonAttachments[static_cast<size_t>(i)]=std::make_unique<ButtonAttachment>(processor.state,bandPrefix(i)+"scHPOn",sidechainButtons[static_cast<size_t>(i)]);sidechainAttachments[static_cast<size_t>(i)]=std::make_unique<SliderAttachment>(processor.state,bandPrefix(i)+"scHP",sidechainSliders[static_cast<size_t>(i)]);sidechainSliders[static_cast<size_t>(i)].setSliderStyle(juce::Slider::LinearHorizontal);sidechainSliders[static_cast<size_t>(i)].setTextBoxStyle(juce::Slider::TextBoxLeft,false,94,30);sidechainSliders[static_cast<size_t>(i)].setRange(20,1000,1);sidechainSliders[static_cast<size_t>(i)].setDoubleClickReturnValue(true,20.0);sidechainSliders[static_cast<size_t>(i)].setTooltip("Sidechain high-pass; double-click resets to 20 Hz");sidechainSliders[static_cast<size_t>(i)].onModifierClick=[this,i]{resetParameter(processor.state,bandPrefix(i)+"scHP",20.0f);};addAndMakeVisible(sidechainSliders[static_cast<size_t>(i)]);addLabel(sidechainUnits[static_cast<size_t>(i)],"Hz",13,false);
    }
    static constexpr float crossoverDefaults[]={120.0f,1000.0f,5000.0f,10000.0f};for(int i=0;i<4;++i){addLabel(crossoverLabels[static_cast<size_t>(i)],"X"+juce::String(i+1),13,true,juce::Justification::centredRight);auto& s=crossoverSliders[static_cast<size_t>(i)];s.setDoubleClickReturnValue(true,crossoverDefaults[i]);s.onModifierClick=[this,i]{resetParameter(processor.state,"cross"+juce::String(i+1),crossoverDefaults[i]);};s.setSliderStyle(juce::Slider::LinearBar);s.setTextBoxStyle(juce::Slider::TextBoxLeft,false,100,34);s.setRange(20,20000,1);s.setSkewFactorFromMidPoint(1000);s.setColour(juce::Slider::trackColourId,accents[static_cast<size_t>(i)]);s.textFromValueFunction=[](double v){return juce::String(static_cast<int>(std::round(v)))+" Hz";};addAndMakeVisible(s);crossoverAttachments[static_cast<size_t>(i)]=std::make_unique<SliderAttachment>(processor.state,"cross"+juce::String(i+1),s);}
    const char* masterIds[]={"input","output","wet","stereoLink"};const char* masterText[]={"INPUT","OUTPUT","DRY / WET","STEREO LINK"};float mmin[]={-24,-24,0,0},mmax[]={24,24,100,100},mdef[]={0,0,100,100};const char* units[]={" dB"," dB"," %"," %"};
    for(int i=0;i<4;++i){addLabel(masterNames[static_cast<size_t>(i)],masterText[i],12,true,juce::Justification::centred);auto& s=masterSliders[static_cast<size_t>(i)];s.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);s.setTextBoxStyle(juce::Slider::NoTextBox,false,0,0);s.setRange(mmin[i],mmax[i],.1);s.setDoubleClickReturnValue(true,mdef[i]);s.onModifierClick=[this,parameterId=juce::String(masterIds[i]),defaultValue=mdef[i]]{resetParameter(processor.state,parameterId,defaultValue);};s.setColour(juce::Slider::rotarySliderOutlineColourId,accents[0]);addAndMakeVisible(s);masterAttachments[static_cast<size_t>(i)]=std::make_unique<SliderAttachment>(processor.state,masterIds[i],s);addLabel(masterValues[static_cast<size_t>(i)],"",14,true,juce::Justification::centred);s.onValueChange=[this,i]{const char* u[]={" dB"," dB"," %"," %"};masterValues[static_cast<size_t>(i)].setText(juce::String(masterSliders[static_cast<size_t>(i)].getValue(),i<2?1:0)+u[i],juce::dontSendNotification);};s.onValueChange();juce::ignoreUnused(units);}
    const juce::StringArray items[]={juce::StringArray{"Clean Digital","Vintage VCA","FET","Opto","Vari-Mu","Adaptive"},juce::StringArray{"Global","Band 1 - Low","Band 2 - Low Mid","Band 3 - High Mid","Band 4 - High","Band 5 - Air"},juce::StringArray{"3","4","5"},juce::StringArray{"12 dB/oct","24 dB/oct","36 dB/oct","48 dB/oct"},juce::StringArray{"Stereo","Dual Mono","Mid / Side"},juce::StringArray{"1x","2x","4x"}};
    const juce::String parameterIds[]={"bands","slope","channelMode","oversampling"};
    for(int i=0;i<6;++i){auto& c=globalCombos[static_cast<size_t>(i)];c.addItemList(items[i],1);addAndMakeVisible(c);if(i<2)c.setSelectedId(1,juce::dontSendNotification);else globalComboAttachments[static_cast<size_t>(i-2)]=std::make_unique<ComboAttachment>(processor.state,parameterIds[i-2],c);}
    for(int i=0;i<6;++i)globalCombos[static_cast<size_t>(i)].setComponentID("force-global-menu-"+juce::String(i));
    globalCombos[0].onChange=[this]{int target=static_cast<int>(globalCombos[1].getSelectedId())-1;const int choice=globalCombos[0].getSelectedId()-1;if(target<=0){for(int i=0;i<5;++i)setChoice(processor.state,bandPrefix(i)+"circuit",choice);}else if(target<=5)setChoice(processor.state,bandPrefix(target-1)+"circuit",choice);};
    const auto presetNames=force::factoryPresetNames();for(int i=0;i<100;++i)presetBox.addItem(presetNames[static_cast<size_t>(i)],i+1);presetBox.addItem("Custom settings",101);
    auto presetFolder=juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory).getChildFile("Liberty Music Software").getChildFile("Force Multi Compressor").getChildFile("Presets");presetFolder.createDirectory();auto presetFiles=presetFolder.findChildFiles(juce::File::findFiles,false,"*.xml");presetFiles.sort();for(auto& file:presetFiles){const int id=200+static_cast<int>(userPresetFiles.size());userPresetFiles.push_back(file);presetBox.addItem(file.getFileNameWithoutExtension(),id);}
    loadFavoriteState();const int initialPresetId=processor.hasFactoryPresetSelection()?processor.getCurrentProgram()+1:101;presetBox.setSelectedId(initialPresetId,juce::dontSendNotification);lastObservedProgram=processor.getCurrentProgram();lastObservedFactorySelection=processor.hasFactoryPresetSelection();refreshFavoriteButton();presetBox.onChange=[this]{applyPresetId(presetBox.getSelectedId());};addChildComponent(presetBox);
    previousButton.setComponentID("force-preset-previous");nextButton.setComponentID("force-preset-next");previousButton.setTooltip("Previous preset");nextButton.setTooltip("Next preset");previousButton.onClick=[this]{stepPreset(-1);};nextButton.onClick=[this]{stepPreset(1);};favoriteButton.onClick=[this]{const auto key=selectedPresetKey();if(key.isEmpty())return;loadFavoriteState();if(favoriteKeys.contains(key))favoriteKeys.removeString(key);else favoriteKeys.add(key);saveFavoriteState();refreshFavoriteButton();};saveButton.onClick=[this]{auto* alert=new juce::AlertWindow("Enregistrer un preset","Choisis un nom pour ce preset.",juce::AlertWindow::NoIcon);alert->addTextEditor("presetName","Mon preset","Nom");alert->addButton("Enregistrer",1,juce::KeyPress(juce::KeyPress::returnKey));alert->addButton("Annuler",0,juce::KeyPress(juce::KeyPress::escapeKey));juce::Component::SafePointer<ForceMultiCompressorAudioProcessorEditor> safeThis(this);alert->enterModalState(true,juce::ModalCallbackFunction::create([safeThis,alert](int result){if(result==1&&safeThis!=nullptr)safeThis->saveUserPreset(alert->getTextEditorContents("presetName"));delete alert;}),false);};
    favoriteButton.setComponentID("force-header-favorite");saveButton.setComponentID("force-header-save");
    for(auto* b:{&previousButton,&nextButton,&favoriteButton,&saveButton})addAndMakeVisible(*b);
    browserButton.setComponentID("force-preset-browser");
    browserButton.setTooltip("Open the searchable preset library");
    browserButton.onClick=[this]{openPresetBrowser();};
    addAndMakeVisible(browserButton);
    addChildComponent(browserPanel);
    browserPanel.setComponentID("force-preset-panel");
    browserTitle.setText("PRESET LIBRARY",juce::dontSendNotification);
    browserTitle.setFont(interfaceFont(19,juce::Font::bold));browserTitle.setColour(juce::Label::textColourId,ink);
    browserCount.setFont(interfaceFont(11));browserCount.setColour(juce::Label::textColourId,muted);
    browserCount.setJustificationType(juce::Justification::centredRight);
    browserDetail.setFont(interfaceFont(12));browserDetail.setColour(juce::Label::textColourId,ink);
    browserSearch.setComponentID("force-preset-search");
    browserSearch.setTextToShowWhenEmpty("Search presets...",muted);browserSearch.setFont(interfaceFont(14));
    browserSearch.onTextChange=[this]{refreshPresetBrowser();};
    browserClear.setComponentID("force-preset-clear");
    browserClear.setTooltip("Clear search and category");
    browserClear.onClick=[this]{browserSearch.setText("",false);browserCategory.setSelectedId(1,juce::dontSendNotification);refreshPresetBrowser();};
    browserPanel.addAndMakeVisible(browserClear);
    browserCategory.setComponentID("force-preset-category");
    browserCategory.addItem("All categories",1);
    const char* categories[]={"Vocal","Drum Bus","Kick & Bass","Bass Guitar","Electric Guitar","Acoustic","Piano & Keys","Mix Bus","Mastering","Broadcast"};
    for(int i=0;i<10;++i)browserCategory.addItem(categories[i],i+2);
    browserCategory.setSelectedId(1,juce::dontSendNotification);
    browserCategory.onChange=[this]{refreshPresetBrowser();};
    browserPanel.addAndMakeVisible(browserCategory);
    browserSearch.onReturnKey=[this]{loadBrowserRow(browserList.getSelectedRow());};
    browserSearch.onEscapeKey=[this]{browserPanel.setVisible(false);};
    browserClose.onClick=[this]{browserPanel.setVisible(false);};
    browserLoad.onClick=[this]{loadBrowserRow(browserList.getSelectedRow());};
    browserStar.setComponentID("force-preset-favorite");
    browserStar.onClick=[this]{
        const int row=browserList.getSelectedRow();if(row<0||row>=getNumRows())return;
        const auto key=presetKeyForId(browserRows[(size_t)row]);if(key.isEmpty())return;
        loadFavoriteState();
        if(favoriteKeys.contains(key))favoriteKeys.removeString(key);else favoriteKeys.add(key);
        saveFavoriteState();refreshFavoriteButton();
    };
    const char* filterNames[]={"ALL","FACTORY","USER","FAVORITES"};
    for(int i=0;i<4;++i){
        auto& button=browserFilters[(size_t)i];button.setButtonText(filterNames[i]);
        button.setComponentID(juce::String("force-preset-filter-")+juce::String(i));
        button.onClick=[this,i]{browserFilter=i;if(i==2)browserCategory.setSelectedId(1,juce::dontSendNotification);refreshPresetBrowser();};
        browserPanel.addAndMakeVisible(button);
    }
    browserList.setComponentID("force-preset-list");
    browserList.setModel(this);browserList.setRowHeight(32);browserList.setMultipleSelectionEnabled(false);
    for(auto* child:std::array<juce::Component*,8>{&browserTitle,&browserCount,&browserDetail,&browserSearch,&browserClose,&browserLoad,&browserStar,&browserList})browserPanel.addAndMakeVisible(child);
    browserPanel.setVisible(false);
    refreshFavoriteButton();
    bypassButton.setClickingTogglesState(true);addAndMakeVisible(bypassButton);bypassAttachment=std::make_unique<ButtonAttachment>(processor.state,"bypass",bypassButton);addLabel(legendLabel,"INPUT -- OUTPUT      LIVE SPECTRUM",12,true);
    const juce::String headerText[]={"UNDO","REDO","?"};for(int i=0;i<3;++i){headerButtons[static_cast<size_t>(i)].setButtonText(headerText[i]);headerButtons[static_cast<size_t>(i)].setEnabled(i==2);headerButtons[static_cast<size_t>(i)].setTooltip(i==0?"Undo the last plug-in edit":i==1?"Redo the last undone plug-in edit":"About Force Multi Compressor");if(i==0)headerButtons[0].onClick=[this]{undoLastEdit();};else if(i==1)headerButtons[1].onClick=[this]{redoLastEdit();};else headerButtons[2].onClick=[this]{const auto target=initialEditorSize(),limit=maximumEditorSize();const auto dims=[](int w,int h){return juce::String(w)+" x "+juce::String(h);};juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::InfoIcon,"Force Multi Compressor - MK I / 3.0",juce::String("Liberty Music Software - multiband dynamics processor\nCurrent editor: ")+dims(getWidth(),getHeight())+"\nInitial target: "+dims(target.x,target.y)+"\nScreen limit: "+dims(limit.x,limit.y));};addAndMakeVisible(headerButtons[static_cast<size_t>(i)]);}
    addAndMakeVisible(sizeButton);
    sizeButton.setTooltip("Set window size; resize is limited to the current display");
    sizeButton.onClick=[this]{
        juce::PopupMenu menu;
        menu.addItem(1,"Compact (960 x 640)");
        menu.addItem(2,"Standard (1152 x 768)");
        menu.addItem(3,"Large (1344 x 896)");
        menu.addItem(4,"Fit current screen");
        menu.addSeparator();
        menu.addItem(5,juce::String("Current: ")+juce::String(getWidth())+" x "+juce::String(getHeight()),false);
        const juce::Component::SafePointer<ForceMultiCompressorAudioProcessorEditor> safe(this);
        menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&sizeButton),
            [safe](int choice){
                if(safe==nullptr||choice<1||choice>4)return;
                const auto maximum=maximumEditorSize(safe.getComponent());
                const int width=choice==1?960:choice==2?defaultEditorWidth:choice==3?1344:maximum.x;
                const auto size=fitEditorSize(width,maximum);
                auto* constrainer=safe->getConstrainer();
                constrainer->setSizeLimits(std::min(560,maximum.x),std::min(373,maximum.y),maximum.x,maximum.y);
                safe->setSize(size.x,size.y);
            });
    };
    addLabel(masterControlLabels[0],"CHANNEL MODE",12,true,juce::Justification::centred);addLabel(masterControlLabels[1],"OVERSAMPLING",12,true,juce::Justification::centred);
    addAndMakeVisible(addBandButton);addAndMakeVisible(removeBandButton);addBandButton.onClick=[this]{int i=std::clamp(globalCombos[2].getSelectedId(),1,3);globalCombos[2].setSelectedId(std::min(3,i+1));};removeBandButton.onClick=[this]{int i=std::clamp(globalCombos[2].getSelectedId(),1,3);globalCombos[2].setSelectedId(std::max(1,i-1));};globalCombos[2].onChange=[this]{resized();};
    lastObservedEditState=processor.state.copyState();
    lastCommittedEditState=lastObservedEditState.createCopy();
    refreshHistoryButtons();
    // Establish the requested host editor bounds only after every child is ready.
    setSize(initialSize.x,initialSize.y);
    resized();
    startTimerHz(30);
}

ForceMultiCompressorAudioProcessorEditor::~ForceMultiCompressorAudioProcessorEditor(){browserList.setModel(nullptr);setLookAndFeel(nullptr);}
void ForceMultiCompressorAudioProcessorEditor::addLabel(juce::Label& l,const juce::String& t,float size,bool bold,juce::Justification j){l.getProperties().set("forceBaseFontSize",size);l.setText(t,juce::dontSendNotification);l.setJustificationType(j);l.setColour(juce::Label::textColourId,ink);l.setFont(interfaceFont(size,bold?juce::Font::bold:juce::Font::plain));l.setInterceptsMouseClicks(false,false);addAndMakeVisible(l);}
void ForceMultiCompressorAudioProcessorEditor::attachKnob(juce::Slider& s,juce::Label& value,const juce::String& id,const juce::String& unit,float lo,float hi,float def,int decimals){juce::ignoreUnused(id,unit,lo,hi,def,decimals);addAndMakeVisible(s);addAndMakeVisible(value);}

void ForceMultiCompressorAudioProcessorEditor::paint(juce::Graphics& g){
    g.fillAll(bg);const float sx=getWidth()/2048.0f,sy=getHeight()/1366.0f;auto R=[&](float x,float y,float w,float h){return juce::Rectangle<float>(x*sx,y*sy,w*sx,h*sy);};
    juce::ColourGradient metal(juce::Colour::fromRGB(63,72,76),0,0,juce::Colour::fromRGB(43,51,55),0,getHeight(),false);g.setGradientFill(metal);g.fillRect(getLocalBounds());
    for(int y=2;y<getHeight();y+=4){g.setColour((y%8==0)?juce::Colour(0x14000000):juce::Colour(0x09ffffff));g.drawHorizontalLine(y,0.0f,static_cast<float>(getWidth()));}
    g.setColour(edge);g.drawHorizontalLine(static_cast<int>(150*sy),R(43,150,1960,1).getX(),R(43,150,1960,1).getRight());
    g.setColour(accents[0]);juce::Path libertyMark;auto addMarkBar=[&](float x1,float y1,float x2,float y2,float x3,float y3,float x4,float y4){libertyMark.startNewSubPath(x1*sx,y1*sy);libertyMark.lineTo(x2*sx,y2*sy);libertyMark.lineTo(x3*sx,y3*sy);libertyMark.lineTo(x4*sx,y4*sy);libertyMark.closeSubPath();};addMarkBar(39,80,48,40,56,40,47,80);addMarkBar(52,80,58,53,66,53,60,80);addMarkBar(64,80,68,66,76,66,72,80);g.fillPath(libertyMark);g.setColour(ink);g.setFont(interfaceFont(32*sy,juce::Font::bold));g.drawText("LIBERTY",R(100,33,315,48),juce::Justification::centredLeft);
    g.setColour(muted);g.setFont(interfaceFont(12*sy,juce::Font::bold));g.drawText("PRECISION AUDIO SYSTEMS",R(100,93,315,24),juce::Justification::centredLeft);
    g.setColour(edge);g.drawRoundedRectangle(R(43,261,40,34),5*sy,1.3f);g.setColour(muted);g.setFont(interfaceFont(14*sy,juce::Font::bold));g.drawText("01",R(43,261,40,34),juce::Justification::centred);
    g.setColour(edge);g.drawRoundedRectangle(R(43,303,1970,333),11*sy,2*sy);g.setColour(juce::Colour::fromRGB(19,27,31));g.fillRoundedRectangle(R(45,305,1966,329),10*sy);
    const int visibleBands=std::clamp(static_cast<int>(processor.state.getRawParameterValue("bands")->load())+3,3,5);
    std::array<float,4> requestedCrossovers{};for(int i=0;i<4;++i)requestedCrossovers[static_cast<size_t>(i)]=processor.state.getRawParameterValue("cross"+juce::String(i+1))->load();const auto crossoverFrequencies=force::constrainCrossovers(requestedCrossovers,visibleBands-1);
    const float gx=R(115,342,1830,236).getX(),gy=R(115,342,1830,236).getY(),gw=R(115,342,1830,236).getWidth(),gh=R(115,342,1830,236).getHeight();
    for(int i=0;i<5;++i){g.setColour(accents[static_cast<size_t>(i)].withAlpha(.09f));float left=i==0?gx:frequencyX(crossoverFrequencies[static_cast<size_t>(i-1)],gx,gw);float right=i==4?gx+gw:frequencyX(crossoverFrequencies[static_cast<size_t>(i)],gx,gw);g.fillRect(juce::Rectangle<float>(left,gy,right-left,gh));}
    g.setColour(juce::Colour::fromRGB(53,66,72));for(int i=0;i<=4;++i){const float y=gy+gh*i/4.0f;g.drawLine(gx,y,gx+gw,y,1.0f);g.setColour(muted);g.setFont(interfaceFont(13*sy));g.drawText(i==0?"0":juce::String(-18*i),juce::Rectangle<int>(static_cast<int>(gx-43*sx),static_cast<int>(y-9*sy),static_cast<int>(32*sx),static_cast<int>(18*sy)),juce::Justification::centredRight);g.setColour(juce::Colour::fromRGB(53,66,72));}const int ticks[]={20,50,100,200,500,1000,2000,5000,10000,20000};
    for(int f:ticks){const float x=frequencyX(static_cast<float>(f),gx,gw);g.setColour(juce::Colour::fromRGB(45,57,62));g.drawVerticalLine(static_cast<int>(x),gy,gy+gh);g.setColour(muted);g.setFont(interfaceFont(14*sy));g.drawText(f>=1000?juce::String(f/1000)+"k":juce::String(f),juce::Rectangle<int>(static_cast<int>(x-30*sx),static_cast<int>(gy+gh+9*sy),static_cast<int>(60*sx),static_cast<int>(22*sy)),juce::Justification::centred);}
    for(int i=0;i<visibleBands-1;++i){const float hz=crossoverFrequencies[static_cast<size_t>(i)];const float x=frequencyX(hz,gx,gw);g.setColour(accents[static_cast<size_t>(i)]);g.drawVerticalLine(static_cast<int>(x),gy,gy+gh);g.fillRoundedRectangle(x-14*sx,gy+gh*.45f,28*sx,52*sy,6*sy);g.setColour(ink);g.setFont(interfaceFont(16*sy,juce::Font::bold));g.drawText("||",juce::Rectangle<float>(x-11*sx,gy+gh*.45f,22*sx,52*sy),juce::Justification::centred);}
    for(int i=0;i<visibleBands;++i){const float left=i==0?gx:frequencyX(crossoverFrequencies[static_cast<size_t>(i-1)],gx,gw);const float right=i==visibleBands-1?gx+gw:frequencyX(crossoverFrequencies[static_cast<size_t>(i)],gx,gw);const float mid=(left+right)*.5f;g.setColour(accents[static_cast<size_t>(i)].withAlpha(.9f));g.setFont(interfaceFont(16*sy,juce::Font::bold));g.drawText("BAND "+juce::String(i+1),juce::Rectangle<float>(mid-70*sx,gy+14*sy,140*sx,24*sy),juce::Justification::centred);g.setColour(accents[static_cast<size_t>(i)].withAlpha(.9f));g.drawRoundedRectangle(juce::Rectangle<float>(mid-53*sx,gy+46*sy,106*sx,38*sy),6*sy,1.3f);const float reductionDb=std::max(0.0f,displayReductionDb[static_cast<size_t>(i)]);g.drawText(juce::String(reductionDb,1)+" dB",juce::Rectangle<float>(mid-53*sx,gy+46*sy,106*sx,38*sy),juce::Justification::centred);}
    g.setColour(accents[0]);g.fillRect(R(175,577,1770,3));
    const float gap=17.0f,cardWidth=(1970.0f-gap*(visibleBands-1))/visibleBands;for(int i=0;i<visibleBands;++i){const float cardx=43.0f+i*(cardWidth+gap);auto card=R(cardx,697,cardWidth,480);g.setColour(panel);g.fillRoundedRectangle(card,10*sy);g.setColour(edge);g.drawRoundedRectangle(card,10*sy,1.4*sy);g.setColour(accents[static_cast<size_t>(i)]);g.fillRoundedRectangle(R(cardx+2,697,cardWidth-4,4),2*sy);g.setColour(juce::Colour(0x1affffff));for(int y=static_cast<int>(card.getY()+4);y<card.getBottom();y+=4)g.drawHorizontalLine(y,card.getX()+2,card.getRight()-2);g.setColour(juce::Colour::fromRGB(70,84,90));g.drawHorizontalLine(static_cast<int>(1111*sy),card.getX()+17*sy,card.getRight()-17*sy);g.setFont(interfaceFont(10*sy,juce::Font::bold));for(int m=0;m<3;++m){const float my=1121.0f+m*20.0f;g.setColour(muted);g.drawText(m==0?"IN":m==1?"OUT":"GR",R(cardx+17,my,30,12),juce::Justification::centredLeft);g.setColour(juce::Colour::fromRGB(18,25,28));const float track=cardWidth-113;g.fillRoundedRectangle(R(cardx+55,my+3,track,6),3*sy);const float reductionDb=displayReductionDb[static_cast<size_t>(i)],bandLevel=m==0?displayBandInputMeters[static_cast<size_t>(i)]:displayBandOutputMeters[static_cast<size_t>(i)];float amount=m==2?std::clamp(reductionDb/24.0f,0.0f,1.0f):std::clamp(bandLevel,0.0f,1.0f);g.setColour(accents[static_cast<size_t>(i)]);g.fillRoundedRectangle(R(cardx+55,my+3,track*amount,6),3*sy);g.drawText(m==2?juce::String(reductionDb,1):levelText(bandLevel),R(cardx+cardWidth-54,my,48,13),juce::Justification::centredRight);}}
    const float meterIn=std::clamp(displayInputMeter,0.0f,1.0f),meterOut=std::clamp(displayOutputMeter,0.0f,1.0f);g.setColour(muted);g.setFont(interfaceFont(10*sy,juce::Font::bold));for(int m=0;m<2;++m){float y=1242.0f+m*37.0f;g.drawText(m==0?"IN":"OUT",R(1728,y,32,14),juce::Justification::centredLeft);g.setColour(juce::Colour::fromRGB(18,25,28));g.fillRoundedRectangle(R(1766,y+4,158,8),4*sy);g.setColour(accents[0]);g.fillRoundedRectangle(R(1766,y+4,158*(m==0?meterIn:meterOut),8),4*sy);g.setColour(muted);g.drawText(levelText(m==0?meterIn:meterOut),R(1932,y,42,14),juce::Justification::centredRight);}
    g.setColour(muted);g.setFont(interfaceFont(14*sy,juce::Font::bold));g.drawText("DRAG CROSSOVER NODES",R(43,646,287,28),juce::Justification::centredLeft);
    g.setColour(edge);g.drawRoundedRectangle(R(43,1198,1970,139),10*sy,1.4*sy);g.setColour(juce::Colour::fromRGB(49,59,63));g.fillRoundedRectangle(R(45,1200,1966,135),9*sy);
    g.setColour(edge);g.drawRoundedRectangle(R(72,1238,40,34),5*sy,1.3f);g.setColour(muted);g.setFont(interfaceFont(14*sy,juce::Font::bold));g.drawText("02",R(72,1238,40,34),juce::Justification::centred);
    for(int y=1202;y<1334;y+=4){g.setColour(juce::Colour(0x10ffffff));g.drawHorizontalLine(static_cast<int>(y*sy),43*sx,2013*sx);}
    g.setColour(edge);g.drawHorizontalLine(static_cast<int>(1350*sy),43*sx,2013*sx);g.setColour(accents[0]);g.fillEllipse(R(44,1354,8,8));
}

void ForceMultiCompressorAudioProcessorEditor::resized(){
    const float sx=static_cast<float>(getWidth())/2048.0f,sy=static_cast<float>(getHeight())/1366.0f;
    const float fontScale=std::min(sx,sy);
    for(int child=0;child<getNumChildComponents();++child)
        if(auto* label=dynamic_cast<juce::Label*>(getChildComponent(child))){
            const auto baseSize=label->getProperties()["forceBaseFontSize"];
            if(!baseSize.isVoid())
                label->setFont(interfaceFont(std::max(8.0f,static_cast<float>(baseSize)*fontScale),label->getFont().getStyleFlags()));
        }
    auto set=[&](juce::Component& c,float x,float y,float w,float h){c.setBounds(juce::roundToInt(x*sx),juce::roundToInt(y*sy),juce::roundToInt(w*sx),juce::roundToInt(h*sy));};
    set(versionLabel,1900,62,112,22);set(sizeButton,1470,52,180,47);set(titleLabel,476,34,710,52);set(subtitleLabel,476,94,690,27);set(footerLeft,63,1343,420,18);set(footerCenter,600,1343,880,18);set(footerRight,1805,1343,190,18);set(phaseLabel,1760,657,240,20);for(int i=0;i<3;++i)set(headerButtons[static_cast<size_t>(i)],1700+i*62,52,48,47);
    set(previousButton,43,175,52,55);set(presetCaption,110,178,72,26);set(browserButton,184,175,520,55);set(nextButton,712,175,52,55);set(favoriteButton,772,175,82,55);set(saveButton,862,175,126,55);layoutPresetBrowser();
    set(circuitLabel,1334,183,100,33);set(globalCombos[0],1444,187,198,30);set(globalCombos[1],1657,187,198,30);set(bypassButton,1886,174,128,56);
    set(sectionLabel,103,263,300,32);set(sectionNote,424,265,420,28);set(bandsLabel,1529,263,83,32);set(globalCombos[2],1622,261,64,35);set(removeBandButton,1695,261,40,36);set(addBandButton,1744,261,40,36);set(slopeLabel,1800,263,78,32);set(globalCombos[3],1887,261,126,35);
    set(graph,43,303,1970,333);set(legendLabel,1590,307,390,25);
    const int visibleBands=std::clamp(static_cast<int>(processor.state.getRawParameterValue("bands")->load())+3,3,5);const float cardGap=17.0f,cardW=(1970.0f-cardGap*(visibleBands-1))/visibleBands;
    for(int i=0;i<5;++i){const bool show=i<visibleBands;bandTitles[static_cast<size_t>(i)].setVisible(show);bandCircuits[static_cast<size_t>(i)].setVisible(show);bandAlgorithms[static_cast<size_t>(i)].setVisible(show);for(int j=0;j<3;++j)bandSwitches[static_cast<size_t>(i)][static_cast<size_t>(j)].setVisible(show);for(int j=0;j<7;++j){bandNames[static_cast<size_t>(i*7+j)].setVisible(show);bandValues[static_cast<size_t>(i*7+j)].setVisible(show);bandSliders[static_cast<size_t>(i*7+j)].setVisible(show);}sidechainButtons[static_cast<size_t>(i)].setVisible(show);sidechainSliders[static_cast<size_t>(i)].setVisible(show);sidechainUnits[static_cast<size_t>(i)].setVisible(show);const float x=43.0f+i*(cardW+cardGap);set(bandTitles[static_cast<size_t>(i)],x+18,716,std::max(100.0f,cardW-160),34);set(bandCircuits[static_cast<size_t>(i)],x+84,753,cardW-102,42);set(bandAlgorithms[static_cast<size_t>(i)],x+26,758,54,30);for(int j=0;j<3;++j)set(bandSwitches[static_cast<size_t>(i)][static_cast<size_t>(j)],x+cardW-136+j*40,714,36,35);
        const float knobW=std::min(60.0f,cardW*.16f);for(int j=0;j<4;++j){const float center=x+cardW*(j+.5f)/4.0f;const auto k=static_cast<size_t>(i*7+j);set(bandNames[k],center-42,800,84,20);set(bandSliders[k],center-knobW/2,824,knobW,61);set(bandValues[k],center-45,907,90,23);}
        const float bottomW=std::min(57.0f,cardW*.16f);for(int j=0;j<3;++j){const float center=x+cardW*(j+.5f)/3.0f;const auto k=static_cast<size_t>(i*7+4+j);set(bandNames[k],center-42,941,84,20);set(bandSliders[k],center-bottomW/2,964,bottomW,58);set(bandValues[k],center-45,1032,90,24);}
        const float scx=x+cardW*.5f-93;set(sidechainButtons[static_cast<size_t>(i)],scx,1065,60,34);set(sidechainSliders[static_cast<size_t>(i)],scx+77,1065,94,34);set(sidechainUnits[static_cast<size_t>(i)],scx+173,1067,32,28);
    }
    const float cx[]={351,531,711,891};for(int i=0;i<4;++i){const bool show=i<visibleBands-1;crossoverLabels[static_cast<size_t>(i)].setVisible(show);crossoverSliders[static_cast<size_t>(i)].setVisible(show);set(crossoverLabels[static_cast<size_t>(i)],cx[i]-35,648,31,36);set(crossoverSliders[static_cast<size_t>(i)],cx[i],648,101,36);}
    const float masterXs[]={486,617,751,1139};for(int i=0;i<4;++i){set(masterNames[static_cast<size_t>(i)],masterXs[i]-14,1206,86,20);set(masterSliders[static_cast<size_t>(i)],masterXs[i],1231,58,58);set(masterValues[static_cast<size_t>(i)],masterXs[i]-14,1294,86,24);}
    set(masterLabel,126,1216,200,30);set(masterNote,127,1250,250,22);set(masterControlLabels[0],918,1232,164,22);set(globalCombos[4],918,1261,164,42);set(masterControlLabels[1],1253,1232,164,22);set(globalCombos[5],1253,1261,164,42);set(masterNames[3],1118,1205,100,20);set(masterSliders[3],1138,1231,58,58);set(masterValues[3],1124,1294,86,24);
}

void ForceMultiCompressorAudioProcessorEditor::timerCallback(){
    observeParameterState();
    auto followPeak=[](float& shown,float peak,float decay){shown=peak>=shown?peak:shown*decay;if(shown<1.0e-5f)shown=0.0f;};
    followPeak(displayInputMeter,processor.inputMeter.exchange(0.0f,std::memory_order_relaxed),.82f);
    followPeak(displayOutputMeter,processor.outputMeter.exchange(0.0f,std::memory_order_relaxed),.82f);
    for(size_t band=0;band<displayBandInputMeters.size();++band){
        followPeak(displayBandInputMeters[band],processor.bandInputMeters[band].exchange(0.0f,std::memory_order_relaxed),.82f);
        followPeak(displayBandOutputMeters[band],processor.bandOutputMeters[band].exchange(0.0f,std::memory_order_relaxed),.82f);
        const float reduction=processor.reductionMeters[band].exchange(0.0f,std::memory_order_relaxed);
        if(reduction>=displayReductionDb[band])displayReductionDb[band]=reduction;
        else displayReductionDb[band]=std::max(0.0f,displayReductionDb[band]-.8f);
    }
    const int hostProgram=processor.getCurrentProgram();const bool factorySelected=processor.hasFactoryPresetSelection();
    if(hostProgram!=lastObservedProgram||factorySelected!=lastObservedFactorySelection){lastObservedProgram=hostProgram;lastObservedFactorySelection=factorySelected;if(factorySelected){const int presetId=hostProgram+1;if(presetBox.getSelectedId()!=presetId)presetBox.setSelectedId(presetId,juce::dontSendNotification);}else if(presetBox.getSelectedId()>=1&&presetBox.getSelectedId()<=100)presetBox.setSelectedId(101,juce::dontSendNotification);refreshFavoriteButton();}
    const auto analysisPosition=processor.getAnalysisSamplePosition();
    if(analysisPosition!=lastSpectrumSamplePosition){
        lastSpectrumSamplePosition=analysisPosition;
        std::array<float,spectrumSize> inputLeft{},inputRight{},outputLeft{},outputRight{};
        if(processor.copyRecentAnalysisBlock(inputLeft.data(),inputRight.data(),outputLeft.data(),outputRight.data(),spectrumSize)){
            inputLeftFftData.fill(0.0f);inputRightFftData.fill(0.0f);outputLeftFftData.fill(0.0f);outputRightFftData.fill(0.0f);
            std::copy(inputLeft.begin(),inputLeft.end(),inputLeftFftData.begin());std::copy(inputRight.begin(),inputRight.end(),inputRightFftData.begin());
            std::copy(outputLeft.begin(),outputLeft.end(),outputLeftFftData.begin());std::copy(outputRight.begin(),outputRight.end(),outputRightFftData.begin());
            spectrumWindow.multiplyWithWindowingTable(inputLeftFftData.data(),spectrumSize);spectrumWindow.multiplyWithWindowingTable(inputRightFftData.data(),spectrumSize);
            spectrumWindow.multiplyWithWindowingTable(outputLeftFftData.data(),spectrumSize);spectrumWindow.multiplyWithWindowingTable(outputRightFftData.data(),spectrumSize);
            spectrumFft.performFrequencyOnlyForwardTransform(inputLeftFftData.data());spectrumFft.performFrequencyOnlyForwardTransform(inputRightFftData.data());
            spectrumFft.performFrequencyOnlyForwardTransform(outputLeftFftData.data());spectrumFft.performFrequencyOnlyForwardTransform(outputRightFftData.data());
            const float sr=static_cast<float>(std::max(8000.0,processor.getSampleRate()));
            const float maxFrequency=std::min(20000.0f,sr*.48f);
            for(size_t i=0;i<spectrumBinCount;++i){
                const float proportion=static_cast<float>(i)/static_cast<float>(spectrumBinCount-1);
                const float frequency=20.0f*std::pow(maxFrequency/20.0f,proportion);
                const int bin=std::clamp(static_cast<int>(std::round(frequency*spectrumSize/sr)),1,spectrumSize/2-1);
                float inputLeftMagnitude=0.0f,inputRightMagnitude=0.0f,outputLeftMagnitude=0.0f,outputRightMagnitude=0.0f;int count=0;
                for(int offset=-1;offset<=1;++offset){const int k=std::clamp(bin+offset,1,spectrumSize/2-1);const auto index=static_cast<size_t>(k);inputLeftMagnitude+=inputLeftFftData[index];inputRightMagnitude+=inputRightFftData[index];outputLeftMagnitude+=outputLeftFftData[index];outputRightMagnitude+=outputRightFftData[index];++count;}
                const float scale=4.0f/(spectrumSize*count);
                inputLeftMagnitude*=scale;inputRightMagnitude*=scale;outputLeftMagnitude*=scale;outputRightMagnitude*=scale;
                const float inputMagnitude=std::sqrt((inputLeftMagnitude*inputLeftMagnitude+inputRightMagnitude*inputRightMagnitude)*.5f);
                const float outputMagnitude=std::sqrt((outputLeftMagnitude*outputLeftMagnitude+outputRightMagnitude*outputRightMagnitude)*.5f);
                const float inputDb=std::clamp(20.0f*std::log10(std::max(inputMagnitude,1.0e-6f)),-72.0f,0.0f);
                const float outputDb=std::clamp(20.0f*std::log10(std::max(outputMagnitude,1.0e-6f)),-72.0f,0.0f);
                inputSpectrumDb[i]=inputSpectrumDb[i]*.55f+inputDb*.45f;
                outputSpectrumDb[i]=outputSpectrumDb[i]*.55f+outputDb*.45f;
            }
        }
    }else{
        for(size_t i=0;i<spectrumBinCount;++i){inputSpectrumDb[i]=std::max(-72.0f,inputSpectrumDb[i]-2.0f);outputSpectrumDb[i]=std::max(-72.0f,outputSpectrumDb[i]-2.0f);}
    }
    repaint();
}
void ForceMultiCompressorAudioProcessorEditor::observeParameterState(){
    if(applyingHistory)return;
    const auto current=processor.state.copyState();
    if(!current.isEquivalentTo(lastObservedEditState)){
        lastObservedEditState=current.createCopy();
        editChangePending=true;
        lastEditChangeTimeMs=juce::Time::getMillisecondCounter();
    }
    const auto now=juce::Time::getMillisecondCounter();
    if(editChangePending&&static_cast<std::uint32_t>(now-lastEditChangeTimeMs)>=300){
        if(!current.isEquivalentTo(lastCommittedEditState)){
            undoHistory.push_back(lastCommittedEditState.createCopy());
            if(undoHistory.size()>100)undoHistory.erase(undoHistory.begin());
            redoHistory.clear();
            lastCommittedEditState=current.createCopy();
        }
        editChangePending=false;
        refreshHistoryButtons();
    }
}
void ForceMultiCompressorAudioProcessorEditor::undoLastEdit(){
    auto current=processor.state.copyState();
    if(!current.isEquivalentTo(lastCommittedEditState)){
        undoHistory.push_back(lastCommittedEditState.createCopy());
        if(undoHistory.size()>100)undoHistory.erase(undoHistory.begin());
        redoHistory.clear();
    }
    editChangePending=false;
    if(undoHistory.empty()){refreshHistoryButtons();return;}
    redoHistory.push_back(current.createCopy());
    const auto target=undoHistory.back();undoHistory.pop_back();
    applyingHistory=true;
    processor.state.replaceState(target);
    applyingHistory=false;
    lastObservedEditState=processor.state.copyState();
    lastCommittedEditState=lastObservedEditState.createCopy();
    refreshHistoryButtons();
}
void ForceMultiCompressorAudioProcessorEditor::redoLastEdit(){
    if(redoHistory.empty()){refreshHistoryButtons();return;}
    undoHistory.push_back(processor.state.copyState());
    if(undoHistory.size()>100)undoHistory.erase(undoHistory.begin());
    const auto target=redoHistory.back();redoHistory.pop_back();
    applyingHistory=true;
    processor.state.replaceState(target);
    applyingHistory=false;
    lastObservedEditState=processor.state.copyState();
    lastCommittedEditState=lastObservedEditState.createCopy();
    editChangePending=false;
    refreshHistoryButtons();
}
void ForceMultiCompressorAudioProcessorEditor::refreshHistoryButtons(){
    const bool hasPendingEdit=editChangePending;
    headerButtons[0].setEnabled(!undoHistory.empty()||hasPendingEdit);
    headerButtons[1].setEnabled(!redoHistory.empty());
}

juce::File ForceMultiCompressorAudioProcessorEditor::favoriteStateFile() const{
    return juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory).getChildFile("Liberty Music Software").getChildFile("Force Multi Compressor").getChildFile("Presets").getChildFile("Favorites.txt");
}
juce::String ForceMultiCompressorAudioProcessorEditor::selectedPresetKey() const{
    return presetKeyForId(presetBox.getSelectedId());
}
juce::String ForceMultiCompressorAudioProcessorEditor::presetKeyForId(int id) const{
    if(id>0&&id<=100)return "factory:"+juce::String(id-1);
    if(id==101)return "custom";
    if(id>=200&&static_cast<size_t>(id-200)<userPresetFiles.size())return "user:"+userPresetFiles[static_cast<size_t>(id-200)].getFileName();
    return {};
}
void ForceMultiCompressorAudioProcessorEditor::loadFavoriteState(){
    favoriteKeys.clear();const auto file=favoriteStateFile();
    if(file.existsAsFile())for(const auto& line:juce::StringArray::fromLines(file.loadFileAsString())){const auto key=line.trim();if(key.isNotEmpty()&&!favoriteKeys.contains(key))favoriteKeys.add(key);}
}
void ForceMultiCompressorAudioProcessorEditor::saveFavoriteState() const{
    const auto file=favoriteStateFile();file.getParentDirectory().createDirectory();file.replaceWithText(favoriteKeys.joinIntoString("\n"));
}
void ForceMultiCompressorAudioProcessorEditor::refreshFavoriteButton(){
    const auto key=selectedPresetKey();favorite=!key.isEmpty()&&favoriteKeys.contains(key);favoriteButton.setButtonText(favorite?"FAV*":"FAV");favoriteButton.setToggleState(favorite,juce::dontSendNotification);favoriteButton.setEnabled(key.isNotEmpty());
    browserButton.setButtonText(juce::String("PRESET  /  ")+presetBox.getText());
    if(browserPanel.isVisible())refreshPresetBrowser();
}

juce::String ForceMultiCompressorAudioProcessorEditor::presetNameForId(int id) const{for(int i=0;i<presetBox.getNumItems();++i)if(presetBox.getItemId(i)==id)return presetBox.getItemText(i);return {};}
void ForceMultiCompressorAudioProcessorEditor::openPresetBrowser(){
    loadFavoriteState();browserPanel.setVisible(true);browserPanel.toFront(false);
    refreshFavoriteButton();if(browserPanel.isShowing())browserSearch.grabKeyboardFocus();
}
int ForceMultiCompressorAudioProcessorEditor::getNumRows(){return (int)browserRows.size();}
void ForceMultiCompressorAudioProcessorEditor::refreshPresetBrowser(){
    const int oldRow=browserList.getSelectedRow();
    const int oldId=oldRow>=0&&oldRow<getNumRows()?browserRows[(size_t)oldRow]:presetBox.getSelectedId();
    browserRows.clear();
    juce::StringArray tokens;tokens.addTokens(browserSearch.getText().trim()," \t","");tokens.removeEmptyStrings();
    for(int i=0;i<presetBox.getNumItems();++i){
        const int id=presetBox.getItemId(i);if(id==101)continue;
        const int category=browserCategory.getSelectedId()-2;
        if(category>=0&&(id>100||(id-1)/10!=category))continue;
        if(browserFilter==1&&id>100)continue;

        if(browserFilter==2&&id<200)continue;
        if(browserFilter==3&&!favoriteKeys.contains(presetKeyForId(id)))continue;
        bool matches=true;const auto name=presetBox.getItemText(i);
        for(const auto& token:tokens)if(!name.containsIgnoreCase(token)){matches=false;break;}
        if(!matches)continue;
        browserRows.push_back(id);
    }
    for(int i=0;i<4;++i)browserFilters[(size_t)i].setToggleState(i==browserFilter,juce::dontSendNotification);
    browserList.updateContent();
    browserList.deselectAllRows();
    if(!browserRows.empty()){
        const auto it=std::find(browserRows.begin(),browserRows.end(),oldId);
        browserList.selectRow(it==browserRows.end()?0:(int)std::distance(browserRows.begin(),it));
    }
    browserCount.setText(juce::String(getNumRows())+" PRESETS",juce::dontSendNotification);
    selectedRowsChanged(browserList.getSelectedRow());browserList.repaint();
}
void ForceMultiCompressorAudioProcessorEditor::selectedRowsChanged(int row){
    const bool valid=row>=0&&row<getNumRows();
    browserLoad.setEnabled(valid);browserStar.setEnabled(valid);
    if(!valid){browserDetail.setText("No matching presets",juce::dontSendNotification);browserStar.setButtonText("FAVORITE");browserStar.setToggleState(false,juce::dontSendNotification);return;}
    const int id=browserRows[(size_t)row];
    browserDetail.setText(presetNameForId(id)+(id<=100?"  /  FACTORY":"  /  USER"),juce::dontSendNotification);
    const bool starred=favoriteKeys.contains(presetKeyForId(id));
    browserStar.setButtonText(starred?"REMOVE FAV":"ADD FAV");browserStar.setToggleState(starred,juce::dontSendNotification);
}
void ForceMultiCompressorAudioProcessorEditor::paintListBoxItem(int row,juce::Graphics& g,int width,int height,bool selected){
    if(row<0||row>=getNumRows())return;
    const int id=browserRows[(size_t)row];
    auto r=juce::Rectangle<int>(0,0,width,height).reduced(4,2);
    g.setColour(selected?juce::Colour(0xff354b4a):(row%2?juce::Colour(0xff263136):juce::Colour(0xff20282c)));
    g.fillRoundedRectangle(r.toFloat(),4);
    if(selected){g.setColour(accents[0]);g.fillRoundedRectangle(r.removeFromLeft(3).toFloat().reduced(0,4),1.5f);}
    r.reduce(9,0);
    auto type=r.removeFromRight(std::min(76,r.getWidth()/3));
    g.setColour(muted);g.setFont(interfaceFont(10,juce::Font::bold));
    g.drawFittedText(id<=100?"FACTORY":"USER",type,juce::Justification::centredRight,1);
    auto badge=r.removeFromRight(std::min(28,r.getWidth()/4));
    const bool starred=favoriteKeys.contains(presetKeyForId(id));
    juce::Path star;
    const float radius=std::min(7.0f,(float)badge.getHeight()*.36f);
    star.addStar(badge.toFloat().getCentre(),5,radius*.46f,radius);
    g.setColour(starred?accents[0]:muted.withAlpha(.65f));
    if(starred)g.fillPath(star);else g.strokePath(star,juce::PathStrokeType(1.0f));
    g.setColour(selected?juce::Colour(0xffe6f4f1):ink);g.setFont(interfaceFont(14,selected?juce::Font::bold:juce::Font::plain));
    g.drawFittedText(presetNameForId(id),r,juce::Justification::centredLeft,1);
}
void ForceMultiCompressorAudioProcessorEditor::loadBrowserRow(int row){
    if(row<0||row>=getNumRows())return;
    const int id=browserRows[(size_t)row];
    if(applyPresetId(id))browserPanel.setVisible(false);
}
bool ForceMultiCompressorAudioProcessorEditor::applyPresetId(int id){
    if(id>0&&id<=100)processor.setCurrentProgram(id-1);
    else if(id==101)processor.clearFactoryPresetSelection();
    else if(id>=200&&static_cast<size_t>(id-200)<userPresetFiles.size()){
        const auto xml=juce::XmlDocument::parse(userPresetFiles[static_cast<size_t>(id-200)]);
        if(!xml||!xml->hasTagName(processor.state.state.getType())){
            browserDetail.setText("Cannot read preset file",juce::dontSendNotification);return false;
        }
        const auto restored=juce::ValueTree::fromXml(*xml);
        const auto expected=processor.state.copyState();
        bool valid=restored.isValid();
        for(int i=0;valid&&i<expected.getNumChildren();++i){
            const auto schema=expected.getChild(i);
            const auto parameterId=schema.getProperty("id").toString();
            auto* parameter=processor.state.getParameter(parameterId);
            if(parameter==nullptr)continue;
            int matches=0;
            for(int j=0;j<restored.getNumChildren();++j){
                const auto child=restored.getChild(j);
                if(child.getProperty("id").toString()!=parameterId)continue;
                ++matches;
                if(child.getType()!=schema.getType()||!child.hasProperty("value")){valid=false;break;}
                const auto value=child.getProperty("value").toString().trim();
                const char* begin=value.toRawUTF8();char* end=nullptr;
                const double number=std::strtod(begin,&end);
                const auto range=parameter->getNormalisableRange();
                if(end==begin||*end!='\0'||!std::isfinite(number)||number<range.start-0.0001||number>range.end+0.0001){valid=false;break;}
            }
            if(matches!=1)valid=false;
        }
        if(!valid){browserDetail.setText("Invalid or incomplete preset",juce::dontSendNotification);return false;}
        processor.clearFactoryPresetSelection();processor.state.replaceState(restored);
    }else return false;
    presetBox.setSelectedId(id,juce::dontSendNotification);
    lastObservedProgram=processor.getCurrentProgram();
    lastObservedFactorySelection=processor.hasFactoryPresetSelection();
    refreshFavoriteButton();repaint();return true;
}
void ForceMultiCompressorAudioProcessorEditor::stepPreset(int direction){
    const int count=presetBox.getNumItems();if(count<1||direction==0)return;
    int index=presetBox.getSelectedItemIndex();
    if(presetBox.getSelectedId()==101){
        const int last=processor.getCurrentProgram()+1;
        for(int i=0;i<count;++i)if(presetBox.getItemId(i)==last){index=i;break;}
    }
    for(int i=index+direction;i>=0&&i<count;i+=direction){
        const int id=presetBox.getItemId(i);if(id==101)continue;
        if(applyPresetId(id))return;
    }
}
void ForceMultiCompressorAudioProcessorEditor::listBoxItemDoubleClicked(int row,const juce::MouseEvent&){loadBrowserRow(row);}
void ForceMultiCompressorAudioProcessorEditor::returnKeyPressed(int row){loadBrowserRow(row);}
void ForceMultiCompressorAudioProcessorEditor::layoutPresetBrowser(){
    const int w=std::min(760,std::max(1,getWidth()-32)),h=std::min(540,std::max(1,getHeight()-32));
    browserPanel.setBounds((getWidth()-w)/2,(getHeight()-h)/2,w,h);
    auto r=browserPanel.getLocalBounds().reduced(12);
    auto top=r.removeFromTop(30);browserClose.setBounds(top.removeFromRight(76));top.removeFromRight(8);browserCount.setBounds(top.removeFromRight(86));browserTitle.setBounds(top);
    r.removeFromTop(6);auto searchRow=r.removeFromTop(30);browserCategory.setBounds(searchRow.removeFromRight(std::min(180,searchRow.getWidth()/3)));searchRow.removeFromRight(6);browserClear.setBounds(searchRow.removeFromRight(std::min(62,searchRow.getWidth()/4)));searchRow.removeFromRight(6);browserSearch.setBounds(searchRow);r.removeFromTop(6);
    auto filters=r.removeFromTop(28);
    for(int i=0;i<4;++i){const int part=filters.getWidth()/(4-i);browserFilters[(size_t)i].setBounds(filters.removeFromLeft(part).reduced(2,0));}
    r.removeFromTop(7);auto bottom=r.removeFromBottom(32);browserLoad.setBounds(bottom.removeFromRight(76));bottom.removeFromRight(6);browserStar.setBounds(bottom.removeFromRight(102));browserDetail.setBounds(bottom.reduced(3,0));r.removeFromBottom(7);browserList.setBounds(r);
}

void ForceMultiCompressorAudioProcessorEditor::saveUserPreset(const juce::String& requestedName){
    const auto trimmed=requestedName.trim();juce::String name;
    for(int i=0;i<trimmed.length();++i){const auto c=trimmed[i];const bool invalid=c=='/'||c=='\\'||c==':'||c=='*'||c=='?'||c=='"'||c=='<'||c=='>'||c=='|';name+=invalid?'_':c;}
    while(name.isNotEmpty()&&(name[0]==' '||name[0]=='.'))name=name.substring(1);
    while(name.isNotEmpty()&&(name[name.length()-1]==' '||name[name.length()-1]=='.'))name=name.dropLastCharacters(1);
    if(name.isEmpty())return;
    if(name.length()>80)name=name.substring(0,80);
    auto folder=juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory).getChildFile("Liberty Music Software").getChildFile("Force Multi Compressor").getChildFile("Presets");folder.createDirectory();
    juce::String uniqueName=name;juce::File file=folder.getChildFile(uniqueName+".xml");for(int suffix=2;file.existsAsFile();++suffix){uniqueName=name+" ("+juce::String(suffix)+")";file=folder.getChildFile(uniqueName+".xml");}
    if(auto xml=processor.state.copyState().createXml();xml&&file.replaceWithText(xml->toString())){userPresetFiles.push_back(file);const int id=199+static_cast<int>(userPresetFiles.size());presetBox.addItem(uniqueName,id);processor.clearFactoryPresetSelection();presetBox.setSelectedId(id,juce::dontSendNotification);refreshFavoriteButton();}
}

void ForceMultiCompressorAudioProcessorEditor::setCrossoverFromX(int index,float x){const int visibleBands=std::clamp(static_cast<int>(processor.state.getRawParameterValue("bands")->load())+3,3,5);const int splitCount=visibleBands-1;if(index<0||index>=splitCount)return;const float w=static_cast<float>(graph.getWidth())*.93f;const float norm=std::clamp((x-static_cast<float>(graph.getX())-70.0f)/w,0.0f,1.0f);float hz=20.0f*std::pow(1000.0f,norm);std::array<float,4> requested{};for(int i=0;i<4;++i)requested[static_cast<size_t>(i)]=processor.state.getRawParameterValue("cross"+juce::String(i+1))->load();const auto effective=force::constrainCrossovers(requested,splitCount);const float lower=index==0?20.0f:effective[static_cast<size_t>(index-1)]+std::max(1.0f,effective[static_cast<size_t>(index-1)]*.01f);const float upper=index==splitCount-1?20000.0f:std::min(effective[static_cast<size_t>(index+1)]-1.0f,effective[static_cast<size_t>(index+1)]/1.01f);hz=std::clamp(hz,lower,upper);const auto id="cross"+juce::String(index+1);if(auto* parameter=processor.state.getParameter(id))parameter->setValueNotifyingHost(parameter->convertTo0to1(hz));}

void ForceMultiCompressorAudioProcessorEditor::FrequencyDisplay::paint(juce::Graphics& g){
    const float sx=static_cast<float>(getWidth())/1970.0f,sy=static_cast<float>(getHeight())/333.0f;
    const float x=72.0f*sx,y=39.0f*sy,w=1830.0f*sx,h=236.0f*sy;
    juce::Path inputPath,outputPath;
    for(size_t i=0;i<ForceMultiCompressorAudioProcessorEditor::spectrumBinCount;++i){
        const float px=x+w*static_cast<float>(i)/static_cast<float>(ForceMultiCompressorAudioProcessorEditor::spectrumBinCount-1);
        const float inputY=y+(-owner.inputSpectrumDb[i]/72.0f)*h;
        const float outputY=y+(-owner.outputSpectrumDb[i]/72.0f)*h;
        if(i==0){inputPath.startNewSubPath(px,inputY);outputPath.startNewSubPath(px,outputY);}
        else{inputPath.lineTo(px,inputY);outputPath.lineTo(px,outputY);}
    }
    g.setColour(juce::Colour::fromRGB(155,169,174).withAlpha(.85f));
    g.strokePath(inputPath,juce::PathStrokeType(2.0f*sx,juce::PathStrokeType::curved,juce::PathStrokeType::rounded));
    g.setColour(accents[0].withAlpha(.95f));
    g.strokePath(outputPath,juce::PathStrokeType(2.4f*sx,juce::PathStrokeType::curved,juce::PathStrokeType::rounded));
}
void ForceMultiCompressorAudioProcessorEditor::FrequencyDisplay::mouseDown(const juce::MouseEvent& e){const float x=static_cast<float>(e.x);float best=1.0e6f;selected=-1;const int visibleBands=std::clamp(static_cast<int>(owner.processor.state.getRawParameterValue("bands")->load())+3,3,5);std::array<float,4> requested{};for(int i=0;i<4;++i)requested[static_cast<size_t>(i)]=owner.processor.state.getRawParameterValue("cross"+juce::String(i+1))->load();const auto effective=force::constrainCrossovers(requested,visibleBands-1);for(int i=0;i<visibleBands-1;++i){const float px=frequencyX(effective[static_cast<size_t>(i)],70.0f,static_cast<float>(getWidth())*.93f);if(std::abs(px-x)<best){best=std::abs(px-x);selected=i;}}if(best>34.0f)selected=-1;if(selected>=0){if(e.mods.isCtrlDown()||e.mods.isCommandDown()){static constexpr float defaults[]={120.0f,1000.0f,5000.0f,10000.0f};const auto id="cross"+juce::String(selected+1);resetParameter(owner.processor.state,id,defaults[selected]);selected=-1;}else{if(auto* parameter=owner.processor.state.getParameter("cross"+juce::String(selected+1)))parameter->beginChangeGesture();mouseDrag(e);}}}
void ForceMultiCompressorAudioProcessorEditor::FrequencyDisplay::mouseDrag(const juce::MouseEvent& e){if(selected>=0)owner.setCrossoverFromX(selected,static_cast<float>(getX()+e.x));}
void ForceMultiCompressorAudioProcessorEditor::FrequencyDisplay::mouseUp(const juce::MouseEvent&){if(selected>=0){if(auto* parameter=owner.processor.state.getParameter("cross"+juce::String(selected+1)))parameter->endChangeGesture();selected=-1;}}
