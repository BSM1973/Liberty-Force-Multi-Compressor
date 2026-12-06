#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <cmath>
#include <iostream>
#include <limits>
#include <thread>

// Drive the same observation callback explicitly in the headless test, without depending on message-loop scheduling.
struct ForceEditorHistoryTestAccess {
    static void observe(ForceMultiCompressorAudioProcessorEditor& editor){editor.observeParameterState();}
};

namespace {
int fail(const char* message) {
    std::cerr << message << '\n';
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

bool parameterStateMatches(const ForceMultiCompressorAudioProcessor& source,
                           const ForceMultiCompressorAudioProcessor& restored) {
    juce::StringArray ids{"input", "output", "wet", "stereoLink", "channelMode", "oversampling",
                          "bands", "slope", "bypass"};
    for (int crossover = 1; crossover <= 4; ++crossover)
        ids.add("cross" + juce::String(crossover));
    for (int band = 1; band <= 5; ++band) {
        const auto prefix = "band" + juce::String(band) + "_";
        for (const auto* suffix : {"enabled", "solo", "mute", "bypass", "scHPOn", "circuit",
                                   "threshold", "ratio", "attack", "release", "knee", "makeup",
                                   "mix", "scHP"})
            ids.add(prefix + suffix);
    }
    for (const auto& id : ids) {
        const auto* sourceValue = source.state.getRawParameterValue(id);
        const auto* restoredValue = restored.state.getRawParameterValue(id);
        if (sourceValue == nullptr || restoredValue == nullptr
            || std::abs(sourceValue->load(std::memory_order_relaxed)
                        - restoredValue->load(std::memory_order_relaxed)) > 1.0e-4f)
            return false;
    }
    return true;
}

}

int main() {
    // Every boolean remains a two-step host parameter, including after fractional host writes and state recall.
    {
        auto source=std::make_unique<ForceMultiCompressorAudioProcessor>();
        auto restored=std::make_unique<ForceMultiCompressorAudioProcessor>();
        int boolCount=0;
        for(auto* param:source->getParameters()){
            if(!param->isBoolean())continue;
            ++boolCount;
            if(!param->isDiscrete()||param->getNumSteps()!=2)return fail("Boolean metadata changed");
            for(float value:{0.0f,.17f,.49f,std::nextafter(.5f,0.0f),.5f,std::nextafter(.5f,1.0f),.74f,1.0f}){
                const float expected=value>=.5f?1.0f:0.0f;
                param->setValueNotifyingHost(value);
                if(param->getValue()!=expected){
                    std::cerr<<"Boolean "<<param->getName(80)<<" input "<<value<<" expected "<<expected<<" actual "<<param->getValue()<<std::endl;
                    return fail("Fractional boolean was not snapped");
                }
                auto* ranged=dynamic_cast<juce::RangedAudioParameter*>(param);
                if(!ranged||!parameterNear(*source,ranged->paramID,expected,1.0e-6f))
                    return fail("Boolean APVTS value was not snapped");
                juce::MemoryBlock state;
                source->getStateInformation(state);
                restored->setStateInformation(state.getData(),(int)state.getSize());
                if(!parameterStateMatches(*source,*restored)
                   ||!parameterNear(*restored,ranged->paramID,expected,1.0e-6f)
                   ||restored->state.getParameter(ranged->paramID)->getValue()!=expected){
                    std::cerr<<"Boolean recall mismatch: "<<param->getName(80)<<" input "<<value<<std::endl;
                    return fail("Boolean state recall mismatch");
                }
            }
        }
        if(boolCount!=26)return fail("Boolean parameter count changed");
        std::cout<<"26 boolean parameters and 208 fractional host value / state recall scenarios qualified"<<std::endl;
    }
    // Legacy host states used the same IDs and could contain fractional boolean values.
    {
        auto source=std::make_unique<ForceMultiCompressorAudioProcessor>();
        auto restored=std::make_unique<ForceMultiCompressorAudioProcessor>();
        source->setCurrentProgram(53);
        if(!setParameter(*source,"input",3.0f)||!setParameter(*source,"band1_threshold",-34.0f))
            return fail("Cannot configure legacy state fixture");
        auto fixture=source->state.copyState();
        fixture.setProperty("currentProgram",53,nullptr);
        fixture.setProperty("factoryPresetSelected",false,nullptr);
        juce::StringArray ids;
        for(auto* param:source->getParameters())
            if(param->isBoolean()){
                auto* ranged=dynamic_cast<juce::RangedAudioParameter*>(param);
                if(!ranged)return fail("Legacy boolean ID missing");
                ids.add(ranged->paramID);
            }
        if(ids.size()!=26)return fail("Legacy boolean count mismatch");
        for(float value:{0.0f,.17f,.49f,.5f,.74f,1.0f}){
            auto old=fixture.createCopy();int changed=0;
            for(int i=0;i<old.getNumChildren();++i){
                auto child=old.getChild(i);
                if(ids.contains(child.getProperty("id").toString())){
                    child.setProperty("value",value,nullptr);++changed;
                }
            }
            if(changed!=26)return fail("Legacy parameter schema mismatch");
            auto xml=old.createXml();if(!xml)return fail("Cannot create legacy XML");
            juce::MemoryBlock data;
            juce::AudioProcessor::copyXmlToBinary(*xml,data);
            restored->setStateInformation(data.getData(),(int)data.getSize());
            const float expected=value>=.5f?1.0f:0.0f;
            for(const auto& id:ids){
                auto* param=restored->state.getParameter(id);
                if(!param||param->getValue()!=expected||!parameterNear(*restored,id,expected,1.0e-6f)){
                    std::cerr<<"Legacy boolean mismatch: "<<id<<" input "<<value<<std::endl;
                    return fail("Legacy project boolean migration failed");
                }
            }
            if(!parameterNear(*restored,"input",3.0f)||!parameterNear(*restored,"band1_threshold",-34.0f)
               ||restored->getCurrentProgram()!=53||restored->hasFactoryPresetSelection())
                return fail("Legacy project nonboolean state changed");
        }
        std::cout<<"156 legacy-format boolean state migration checks qualified"<<std::endl;
    }
    // Exercise the real JUCE editor, not just DSP or the archive.
    {
        juce::ScopedJuceInitialiser_GUI gui;
        ForceMultiCompressorAudioProcessor uiProcessor;
        const auto presetFolder=juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory).getChildFile("Liberty Music Software").getChildFile("Force Multi Compressor").getChildFile("Presets");
        if(presetFolder.createDirectory().failed())return fail("Cannot create preset fixture folder");
        struct FixtureCleanup {juce::File valid,invalid;~FixtureCleanup(){valid.deleteFile();invalid.deleteFile();}};
        const auto fixtureName=juce::String("QA User ")+juce::Uuid().toString();
        FixtureCleanup fixture{presetFolder.getChildFile(fixtureName+".xml"),presetFolder.getChildFile(fixtureName+" Invalid.xml")};
        ForceMultiCompressorAudioProcessor fixtureProcessor;
        fixtureProcessor.setCurrentProgram(53);
        if(!setParameter(fixtureProcessor,"input",4.0f)||!setParameter(fixtureProcessor,"band1_threshold",-35.0f))return fail("Cannot configure user fixture");
        const auto fixtureXml=fixtureProcessor.state.copyState().createXml();
        if(!fixtureXml||!fixture.valid.replaceWithText(fixtureXml->toString())||!fixture.invalid.replaceWithText("<invalid/>"))
            return fail("Cannot write user preset fixtures");
        std::unique_ptr<juce::AudioProcessorEditor> editor(uiProcessor.createEditorIfNeeded());
        if (!editor || !editor->isResizable() || editor->getConstrainer()==nullptr)
            return fail("Editor missing or not resizable");
        const auto* limits=editor->getConstrainer();
        const int expectedWidth=juce::roundToInt(std::min({1152.0,static_cast<double>(limits->getMaximumWidth()),
            static_cast<double>(limits->getMaximumHeight())*2048.0/1366.0}));
        const int expectedHeight=juce::roundToInt(expectedWidth*1366.0/2048.0);
        std::cout << "Editor initial " << editor->getWidth() << " x " << editor->getHeight()
                  << "; screen limit " << limits->getMaximumWidth() << " x " << limits->getMaximumHeight() << '\n';
        if (std::abs(editor->getWidth()-expectedWidth)>1 || std::abs(editor->getHeight()-expectedHeight)>1)
            return fail("Unexpected initial editor size");
        if (editor->getWidth()>limits->getMaximumWidth() || editor->getHeight()>limits->getMaximumHeight())
            return fail("Editor exceeds screen limit");
        bool sizeControlFound=false;
        for(int i=0;i<editor->getNumChildComponents();++i)
            if(auto* button=dynamic_cast<juce::TextButton*>(editor->getChildComponent(i)))
                if(button->getButtonText()=="SIZE"&&!button->getBounds().isEmpty())sizeControlFound=true;
        if(!sizeControlFound)return fail("Window size control missing");
        auto* browser=dynamic_cast<juce::TextButton*>(editor->findChildWithID("force-preset-browser"));
        auto* panel=editor->findChildWithID("force-preset-panel");
        if(!browser||!panel||!browser->onClick)return fail("Preset browser controls missing");
        browser->onClick();
        auto* filter=dynamic_cast<juce::TextButton*>(panel->findChildWithID("force-preset-filter-1"));
        auto* search=dynamic_cast<juce::TextEditor*>(panel->findChildWithID("force-preset-search"));
        auto* list=dynamic_cast<juce::ListBox*>(panel->findChildWithID("force-preset-list"));
        if(!panel->isVisible()||!filter||!search||!list||!list->getModel())return fail("Preset browser did not open");
        filter->onClick();
        if(list->getModel()->getNumRows()!=100)return fail("Factory browser count incorrect");
        auto* category=dynamic_cast<juce::ComboBox*>(panel->findChildWithID("force-preset-category"));
        if(!category)return fail("Category selector missing");
        for(int id=2;id<=11;++id){category->setSelectedId(id,juce::sendNotificationSync);if(list->getModel()->getNumRows()!=10)return fail("Factory category count incorrect");}
        auto* clear=dynamic_cast<juce::TextButton*>(panel->findChildWithID("force-preset-clear"));
        if(!clear||!clear->onClick)return fail("Clear search control missing");
        search->setText("no match zzz",false);search->onTextChange();
        clear->onClick();
        if(search->getText().isNotEmpty()||category->getSelectedId()!=1||list->getModel()->getNumRows()!=100)return fail("Category and search reset failed");
        search->setText("zzzz-no-preset-zzzz",false);search->onTextChange();
        if(list->getModel()->getNumRows()!=0)return fail("Preset search empty state failed");
        search->setText(uiProcessor.getProgramName(0),false);search->onTextChange();
        if(list->getModel()->getNumRows()<1)return fail("Preset search failed");
        list->getModel()->returnKeyPressed(0);
        if(panel->isVisible()||uiProcessor.getCurrentProgram()!=0||!uiProcessor.hasFactoryPresetSelection())
            return fail("Preset browser load failed");
        auto* prev=dynamic_cast<juce::TextButton*>(editor->findChildWithID("force-preset-previous"));
        auto* next=dynamic_cast<juce::TextButton*>(editor->findChildWithID("force-preset-next"));
        if(!prev||!next)return fail("Preset navigation missing");
        next->onClick();if(uiProcessor.getCurrentProgram()!=1||!uiProcessor.hasFactoryPresetSelection())return fail("Next preset failed");
        prev->onClick();if(uiProcessor.getCurrentProgram()!=0||!uiProcessor.hasFactoryPresetSelection())return fail("Previous preset failed");
        prev->onClick();if(uiProcessor.getCurrentProgram()!=0)return fail("First preset boundary failed");
        ForceMultiCompressorAudioProcessor expected;
        expected.setCurrentProgram(0);
        // Factory presets own the band parameters, not the global input/output trim.
        const float threshold=expected.state.getRawParameterValue("band1_threshold")->load();
        if(!setParameter(uiProcessor,"band1_threshold",threshold>-40.0f?-48.0f:-12.0f)
           ||!setParameter(uiProcessor,"input",6.0f)||!setParameter(expected,"input",6.0f))
            return fail("Cannot edit preset for reload test");
        browser->onClick();search->setText(uiProcessor.getProgramName(0),false);search->onTextChange();
        list->getModel()->returnKeyPressed(0);
        if(!parameterStateMatches(uiProcessor,expected)||!parameterNear(uiProcessor,"input",6.0f))return fail("Preset reload or global trim preservation failed");
        browser->onClick();
        auto* star=dynamic_cast<juce::TextButton*>(panel->findChildWithID("force-preset-favorite"));
        auto* favorites=dynamic_cast<juce::TextButton*>(panel->findChildWithID("force-preset-filter-3"));
        auto* user=dynamic_cast<juce::TextButton*>(panel->findChildWithID("force-preset-filter-2"));
        if(!star||!favorites||!user)return fail("Favorite or user control missing");
        filter->onClick();search->setText(uiProcessor.getProgramName(0),false);search->onTextChange();
        if(list->getModel()->getNumRows()!=1)return fail("Favorite fixture ambiguous");
        const bool original=star->getToggleState();
        star->onClick();
        if(star->getToggleState()==original)return fail("Favorite toggle did not change");
        // Verify a fresh instance reads the saved favorite from disk, rather than sharing UI state.
        const auto readFavoriteInFreshEditor=[&](){
            ForceMultiCompressorAudioProcessor freshProcessor;
            freshProcessor.setCurrentProgram(0);
            std::unique_ptr<juce::AudioProcessorEditor> fresh(freshProcessor.createEditorIfNeeded());
            auto* open=dynamic_cast<juce::TextButton*>(fresh->findChildWithID("force-preset-browser"));
            auto* freshPanel=fresh->findChildWithID("force-preset-panel");
            if(!open||!freshPanel)return -1;
            open->onClick();
            auto* freshFilter=dynamic_cast<juce::TextButton*>(freshPanel->findChildWithID("force-preset-filter-1"));
            auto* freshSearch=dynamic_cast<juce::TextEditor*>(freshPanel->findChildWithID("force-preset-search"));
            auto* freshStar=dynamic_cast<juce::TextButton*>(freshPanel->findChildWithID("force-preset-favorite"));
            if(!freshFilter||!freshSearch||!freshStar)return -1;
            freshFilter->onClick();freshSearch->setText(freshProcessor.getProgramName(0),false);freshSearch->onTextChange();
            return freshStar->getToggleState()?1:0;
        };
        const int persisted=readFavoriteInFreshEditor();
        favorites->onClick();
        if(list->getModel()->getNumRows()!=(original?0:1))return fail("Favorite filter failed");
        filter->onClick();star->onClick();
        if(star->getToggleState()!=original)return fail("Favorite restoration failed");
        const int restoredFavorite=readFavoriteInFreshEditor();
        if(persisted!=(original?0:1)||restoredFavorite!=(original?1:0))
            return fail("Favorite persistence across editor recreation failed");
        std::cout<<"Favorite persistence and restoration qualified\n";
        category->setSelectedId(2,juce::sendNotificationSync);
        user->onClick();
        if(category->getSelectedId()!=1)return fail("User filter retains a factory-only category");
        filter->onClick();panel->setVisible(false);
        browser->onClick();user->onClick();
        search->setText(fixtureName,false);search->onTextChange();
        if(list->getModel()->getNumRows()!=2)return fail("User fixture discovery failed");
        search->setText(fixtureName+" Invalid",false);search->onTextChange();
        juce::MemoryBlock beforeInvalid,afterInvalid;
        uiProcessor.getStateInformation(beforeInvalid);
        list->getModel()->returnKeyPressed(0);
        uiProcessor.getStateInformation(afterInvalid);
        if(!panel->isVisible()||beforeInvalid!=afterInvalid)return fail("Invalid preset changed audio state or closed browser");
        auto partial=fixtureProcessor.state.copyState();
        if(partial.getNumChildren()<2)return fail("Preset schema unavailable");
        partial.removeChild(0,nullptr);
        auto partialXml=partial.createXml();
        if(!partialXml||!fixture.invalid.replaceWithText(partialXml->toString()))return fail("Cannot write incomplete fixture");
        list->getModel()->returnKeyPressed(0);
        uiProcessor.getStateInformation(afterInvalid);
        if(!panel->isVisible()||beforeInvalid!=afterInvalid)return fail("Incomplete preset changed audio state");
        auto malformed=fixtureProcessor.state.copyState();
        malformed.getChild(0).setProperty("value","NaN",nullptr);
        auto malformedXml=malformed.createXml();
        if(!malformedXml||!fixture.invalid.replaceWithText(malformedXml->toString()))return fail("Cannot write nonfinite fixture");
        list->getModel()->returnKeyPressed(0);
        uiProcessor.getStateInformation(afterInvalid);
        if(!panel->isVisible()||beforeInvalid!=afterInvalid)return fail("Nonfinite preset changed audio state");
        search->setText(fixtureName,false);search->onTextChange();
        // Files are sorted lexically on discovery; choose the valid row by comparing names through search.
        // The valid filename sorts before the variant only when the extension sorts first; use exact index via two attempts.
        bool validLoaded=false;
        for(int row=0;row<2&&!validLoaded;++row){
            list->getModel()->returnKeyPressed(row);
            validLoaded=!panel->isVisible();
        }
        if(!validLoaded||!parameterStateMatches(uiProcessor,fixtureProcessor)||uiProcessor.hasFactoryPresetSelection())
            return fail("User preset did not restore full parameter state");
        // Last factory program -> first user preset must not land on Custom settings.
        browser->onClick();filter->onClick();search->setText(uiProcessor.getProgramName(99),false);search->onTextChange();
        list->getModel()->returnKeyPressed(0);
        if(uiProcessor.getCurrentProgram()!=99||!uiProcessor.hasFactoryPresetSelection())return fail("Cannot select last factory preset");
        next->onClick();
        if(uiProcessor.hasFactoryPresetSelection()||!parameterStateMatches(uiProcessor,fixtureProcessor))return fail("Navigation did not skip custom row to user preset");
        prev->onClick();
        if(uiProcessor.getCurrentProgram()!=99||!uiProcessor.hasFactoryPresetSelection())return fail("Navigation back to factory failed");
        browser->onClick();filter->onClick();search->setText("",false);search->onTextChange();panel->setVisible(false);
        // Verify actual menu controls and their processor connections in a separate editor.
        {
            ForceMultiCompressorAudioProcessor menuProcessor;
            std::unique_ptr<juce::AudioProcessorEditor> menuEditor(menuProcessor.createEditorIfNeeded());
            std::array<juce::ComboBox*,6> menus{};
            for(int i=0;i<6;++i){
                menus[(size_t)i]=dynamic_cast<juce::ComboBox*>(menuEditor->findChildWithID("force-global-menu-"+juce::String(i)));
                if(!menus[(size_t)i]||menus[(size_t)i]->getBounds().isEmpty())return fail("Global menu missing");
            }
            menus[1]->setSelectedId(1,juce::sendNotificationSync);
            for(int choice=1;choice<=6;++choice){
                menus[0]->setSelectedId(choice,juce::sendNotificationSync);
                for(int band=1;band<=5;++band)
                    if(!parameterNear(menuProcessor,"band"+juce::String(band)+"_circuit",(float)(choice-1)))
                        return fail("Global circuit menu failed to reach all bands");
            }
            for(int band=1;band<=5;++band){
                menus[1]->setSelectedId(band+1,juce::sendNotificationSync);
                const int nextChoice=menus[0]->getSelectedId()==1?2:1;
                std::array<float,5> before{};
                for(int n=1;n<=5;++n)before[(size_t)(n-1)]=menuProcessor.state.getRawParameterValue("band"+juce::String(n)+"_circuit")->load();
                menus[0]->setSelectedId(nextChoice,juce::sendNotificationSync);
                for(int n=1;n<=5;++n)if(!parameterNear(menuProcessor,"band"+juce::String(n)+"_circuit",n==band?(float)(nextChoice-1):before[(size_t)(n-1)]))
                    return fail("Targeted circuit menu changed wrong band");
            }
            const char* ids[]={"bands","slope","channelMode","oversampling"};
            for(int m=2;m<6;++m){
                for(int choice=1;choice<=menus[(size_t)m]->getNumItems();++choice){
                    menus[(size_t)m]->setSelectedId(choice,juce::sendNotificationSync);
                    if(!parameterNear(menuProcessor,ids[m-2],(float)(choice-1)))return fail("Global menu parameter attachment failed");
                }
            }
            std::cout<<"Six global menus and targeted circuit routing qualified\n";
        }
        // Exercise all factory presets through the actual editor browser, in category and search mode.
        ForceMultiCompressorAudioProcessor browserExpected;
        for(int index=0;index<100;++index){
            browser->onClick();filter->onClick();
            category->setSelectedId(2+index/10,juce::sendNotificationSync);
            search->setText(uiProcessor.getProgramName(index),false);search->onTextChange();
            if(list->getModel()->getNumRows()!=1)return fail("Factory browser exact search failed");
            list->getModel()->returnKeyPressed(0);
            if(panel->isVisible()||!uiProcessor.hasFactoryPresetSelection()||uiProcessor.getCurrentProgram()!=index)
                return fail("Factory browser selection mismatch");
            // Factory presets deliberately preserve input/output, channel mode, oversampling and bypass.
            for(const auto* id:{"input","output","channelMode","oversampling","bypass"})
                if(!setParameter(browserExpected,id,uiProcessor.state.getRawParameterValue(id)->load()))
                    return fail("Cannot match global parameter for browser audit");
            browserExpected.setCurrentProgram(index);
            if(!parameterStateMatches(uiProcessor,browserExpected))return fail("Factory browser parameter mismatch");
        }
        browser->onClick();clear->onClick();panel->setVisible(false);
        std::cout<<"100 factory presets selected and compared through native browser\n";
        const auto reportFolder=juce::File::getCurrentWorkingDirectory().getChildFile("reports");
        if(reportFolder.createDirectory().failed())return fail("Cannot create UI report folder");
        // Render the actual custom menu drawing functions in every relevant state.
        {
            ForceLookAndFeel skin;
            juce::Image image(juce::Image::ARGB,340,220,true);
            {
            juce::Graphics g(image);
            skin.drawPopupMenuBackground(g,340,220);
            skin.drawPopupMenuItem(g,{8,8,324,34},false,true,false,false,false,"Clean Digital","",nullptr,nullptr);
            skin.drawPopupMenuItem(g,{8,44,324,34},false,true,true,true,false,"Vintage VCA","",nullptr,nullptr);
            skin.drawPopupMenuItem(g,{8,80,324,34},false,false,false,false,false,"Disabled","",nullptr,nullptr);
            skin.drawPopupMenuItem(g,{8,116,324,8},true,true,false,false,false,"","",nullptr,nullptr);
            skin.drawPopupMenuItem(g,{8,126,324,34},false,true,false,false,true,"Categories","",nullptr,nullptr);
            juce::ComboBox combo;
            combo.setSize(300,32);
            {juce::Graphics::ScopedSaveState save(g);g.setOrigin(20,174);skin.drawComboBox(g,300,32,false,0,0,0,0,combo);}
            } // Release the graphics context before reading pixels (deferred Windows rendering).
            int distinct=0;
            // Sample matching interior patches away from text, edges and the tick accent.
            for(int y=15;y<35;++y)for(int x=240;x<300;++x){
                const auto normal=image.getPixelAt(x,y);
                const auto highlighted=image.getPixelAt(x,y+36);
                const int difference=std::abs((int)normal.getRed()-(int)highlighted.getRed())
                    +std::abs((int)normal.getGreen()-(int)highlighted.getGreen())
                    +std::abs((int)normal.getBlue()-(int)highlighted.getBlue());
                if(difference>=30)++distinct;
            }
            std::cout<<"Distinct menu highlight pixels: "<<distinct<<" / 1200\n";
            if(distinct<1080)return fail("Menu highlight not visually distinct across interior patch");
            const auto png=reportFolder.getChildFile("force-premium-menu-states.png");
            if(png.existsAsFile()&&!png.deleteFile())return fail("Cannot replace menu snapshot");
            juce::FileOutputStream stream(png);juce::PNGImageFormat format;
            if(!stream.openedOk()||!format.writeImageToStream(image,stream))return fail("Cannot write menu snapshot");
            stream.flush();
        }
        const int widths[]={560,960,1152,1344};
        for(int requested:widths){
            const int width=std::min(requested,limits->getMaximumWidth());
            const int height=std::min(juce::roundToInt(width*1366.0/2048.0),limits->getMaximumHeight());
            editor->setBoundsConstrained({0,0,width,height});
            // Check the entire preset toolbar and the two primary menus at each achievable editor size.
            const char* toolbarIds[]={"force-preset-previous","force-preset-browser","force-preset-next","force-header-favorite","force-header-save","force-global-menu-0","force-global-menu-1"};
            std::array<juce::Component*,7> toolbar{};
            for(size_t i=0;i<toolbar.size();++i){
                toolbar[i]=editor->findChildWithID(toolbarIds[i]);
                if(!toolbar[i]||!toolbar[i]->isVisible()||toolbar[i]->getBounds().isEmpty()||!editor->getLocalBounds().contains(toolbar[i]->getBounds()))
                    return fail("Preset toolbar component outside editor");
                for(size_t j=0;j<i;++j)if(toolbar[i]->getBounds().intersects(toolbar[j]->getBounds()))
                    return fail("Preset toolbar or primary menus overlap");
            }
            const auto closedImage=editor->createComponentSnapshot(editor->getLocalBounds(),true,1.0f);
            if(!closedImage.isValid())return fail("Closed editor snapshot failed");
            const auto closedPng=reportFolder.getChildFile("force-toolbar-"+juce::String(requested)+".png");
            if(closedPng.existsAsFile()&&!closedPng.deleteFile())return fail("Cannot replace toolbar snapshot");
            {juce::FileOutputStream stream(closedPng);juce::PNGImageFormat format;
            if(!stream.openedOk()||!format.writeImageToStream(closedImage,stream))return fail("Cannot write toolbar snapshot");
            stream.flush();}
            browser->onClick();
            if(!panel->isVisible()||!editor->getLocalBounds().contains(panel->getBounds()))return fail("Browser extends outside editor");
            for(int i=0;i<panel->getNumChildComponents();++i){
                auto* child=panel->getChildComponent(i);
                if(child->isVisible()&&(child->getBounds().isEmpty()||!panel->getLocalBounds().contains(child->getBounds())))return fail("Browser child extends outside panel");
                for(int j=i+1;j<panel->getNumChildComponents();++j){
                    auto* other=panel->getChildComponent(j);
                    if(child->isVisible()&&other->isVisible()&&child->getBounds().intersects(other->getBounds()))return fail("Browser controls overlap");
                }
            }
            const auto snapshot=editor->createComponentSnapshot(editor->getLocalBounds(),true,1.0f);
            if(!snapshot.isValid())return fail("Editor snapshot failed");
            const auto png=reportFolder.getChildFile("force-browser-"+juce::String(requested)+".png");
            if(png.existsAsFile()&&!png.deleteFile())return fail("Cannot replace previous snapshot");
            juce::FileOutputStream stream(png);juce::PNGImageFormat format;
            if(!stream.openedOk()||!format.writeImageToStream(snapshot,stream))return fail("Cannot write editor snapshot");
            stream.flush();
            std::cout<<"Browser snapshot "<<editor->getWidth()<<" x "<<editor->getHeight()<<'\n';
            panel->setVisible(false);
        }
        editor->setBoundsConstrained({0,0,limits->getMaximumWidth(),limits->getMaximumHeight()});
        if(editor->getWidth()>limits->getMaximumWidth()||editor->getHeight()>limits->getMaximumHeight()
           ||std::abs(editor->getHeight()-editor->getWidth()*1366.0/2048.0)>2.0)
            return fail("Constrained resize failed");
        // Two editors may have loaded the same favorites snapshot before either makes an edit.
        {
            const auto file=presetFolder.getChildFile("Favorites.txt");
            struct RestoreFavoriteFile {
                juce::File file;bool existed;juce::String original;
                ~RestoreFavoriteFile(){if(existed)file.replaceWithText(original);else file.deleteFile();}
            } restore{file,file.existsAsFile(),file.loadFileAsString()};
            const auto originalKeys=juce::StringArray::fromLines(restore.original);
            auto first=std::make_unique<ForceMultiCompressorAudioProcessor>();
            auto second=std::make_unique<ForceMultiCompressorAudioProcessor>();
            first->setCurrentProgram(0);second->setCurrentProgram(1);
            std::unique_ptr<juce::AudioProcessorEditor> editorA(first->createEditorIfNeeded());
            std::unique_ptr<juce::AudioProcessorEditor> editorB(second->createEditorIfNeeded());
            auto* favA=dynamic_cast<juce::TextButton*>(editorA->findChildWithID("force-header-favorite"));
            auto* favB=dynamic_cast<juce::TextButton*>(editorB->findChildWithID("force-header-favorite"));
            auto* browserA=dynamic_cast<juce::TextButton*>(editorA->findChildWithID("force-preset-browser"));
            if(!favA||!favB||!browserA)return fail("Multi-editor favorite controls missing");
            const bool beforeA=originalKeys.contains("factory:0"),beforeB=originalKeys.contains("factory:1");
            favA->onClick();favB->onClick();
            auto keys=juce::StringArray::fromLines(file.loadFileAsString());
            if(keys.contains("factory:0")==beforeA||keys.contains("factory:1")==beforeB)
                return fail("A stale editor overwrote another favorite edit");
            browserA->onClick();
            favA->onClick();favB->onClick();
            keys=juce::StringArray::fromLines(file.loadFileAsString());
            if(keys.contains("factory:0")!=beforeA||keys.contains("factory:1")!=beforeB)
                return fail("Multi-editor favorite restoration failed");
            std::cout<<"Two simultaneous editors preserved both favorite updates"<<std::endl;
        }
        // Exercise the existing header history controls in an isolated editor.
        {
            auto historyProcessor=std::make_unique<ForceMultiCompressorAudioProcessor>();
            historyProcessor->setCurrentProgram(17);
            std::unique_ptr<juce::AudioProcessorEditor> historyEditor(historyProcessor->createEditorIfNeeded());
            juce::TextButton* undo=nullptr;juce::TextButton* redo=nullptr;
            for(int i=0;i<historyEditor->getNumChildComponents();++i)
                if(auto* button=dynamic_cast<juce::TextButton*>(historyEditor->getChildComponent(i))){
                    if(button->getButtonText()=="UNDO")undo=button;
                    if(button->getButtonText()=="REDO")redo=button;
                }
            if(!undo||!redo||!undo->onClick||!redo->onClick)return fail("History controls missing");
            const float initial=historyProcessor->state.getRawParameterValue("input")->load();
            auto* concrete=dynamic_cast<ForceMultiCompressorAudioProcessorEditor*>(historyEditor.get());
            if(!concrete)return fail("History editor type mismatch");
            auto settle=[&](){
                ForceEditorHistoryTestAccess::observe(*concrete);
                juce::Thread::sleep(350);
                ForceEditorHistoryTestAccess::observe(*concrete);
            };
            const float edit=initial>0?-4.0f:4.0f;
            if(!setParameter(*historyProcessor,"input",edit))return fail("Cannot make history edit");
            settle();
            if(!undo->isEnabled()||redo->isEnabled())return fail("History buttons did not reflect committed edit");
            undo->onClick();
            if(!parameterNear(*historyProcessor,"input",initial)||!redo->isEnabled())return fail("Undo failed");
            redo->onClick();
            if(!parameterNear(*historyProcessor,"input",edit)||!undo->isEnabled())return fail("Redo failed");
            undo->onClick();
            const float branchEdit=edit>0?7.0f:-7.0f;
            if(!setParameter(*historyProcessor,"input",branchEdit))return fail("Cannot make branched history edit");
            settle();
            if(redo->isEnabled()||!undo->isEnabled()||!parameterNear(*historyProcessor,"input",branchEdit))
                return fail("New edit did not invalidate redo history");
            undo->onClick();
            if(!parameterNear(*historyProcessor,"input",initial))return fail("Branched undo failed");
            std::cout<<"Undo, redo and history branch invalidation qualified"<<std::endl;
        }
        // Host repeatedly destroys and recreates the editor without destroying processor state.
        editor.reset();
        uiProcessor.setCurrentProgram(53);
        auto reference=std::make_unique<ForceMultiCompressorAudioProcessor>();
        reference->setCurrentProgram(53);
        for(const auto* id:{"input","output","channelMode","oversampling","bypass"})
            if(!setParameter(*reference,id,uiProcessor.state.getRawParameterValue(id)->load()))
                return fail("Cannot configure editor lifecycle reference");
        reference->setCurrentProgram(53);
        uiProcessor.prepareToPlay(48000.0,128);
        juce::MidiBuffer lifecycleMidi;
        for(int cycle=0;cycle<16;++cycle){
            std::unique_ptr<juce::AudioProcessorEditor> reopened(uiProcessor.createEditorIfNeeded());
            if(!reopened||uiProcessor.getActiveEditor()!=reopened.get())return fail("Editor recreation failed");
            auto* open=dynamic_cast<juce::TextButton*>(reopened->findChildWithID("force-preset-browser"));
            auto* overlay=reopened->findChildWithID("force-preset-panel");
            if(!open||!overlay)return fail("Reopened browser controls missing");
            open->onClick();
            if(!overlay->isVisible())return fail("Reopened browser did not open");
            reopened.reset();
            if(uiProcessor.getActiveEditor()!=nullptr)return fail("Destroyed editor still registered");
            juce::AudioBuffer<float> signal(2,128);
            for(int ch=0;ch<2;++ch)for(int i=0;i<128;++i)
                signal.setSample(ch,i,.2f*std::sin((float)(cycle*128+i)*.031f+ch*.2f));
            uiProcessor.processBlock(signal,lifecycleMidi);
            for(int ch=0;ch<2;++ch)for(int i=0;i<128;++i)
                if(!std::isfinite(signal.getSample(ch,i)))return fail("Audio failed after editor destruction");
            if(!parameterStateMatches(uiProcessor,*reference)||uiProcessor.getCurrentProgram()!=53)
                return fail("Editor recreation changed processor state");
        }
        uiProcessor.releaseResources();
        std::cout<<"16 editor recreation cycles with intervening audio callbacks qualified"<<std::endl;
    }
    ForceMultiCompressorAudioProcessor processor;
    if (processor.getNumPrograms() != 100)
        return fail("The host-facing program count is not 100");

    for (int index = 0; index < processor.getNumPrograms(); ++index) {
        processor.setCurrentProgram(index);
        if (processor.getCurrentProgram() != index || !processor.hasFactoryPresetSelection()
            || processor.getProgramName(index).isEmpty())
            return fail("Factory program selection failed through the AudioProcessor interface");

        juce::MemoryBlock presetState;
        processor.getStateInformation(presetState);
        ForceMultiCompressorAudioProcessor restoredPreset;
        restoredPreset.setStateInformation(presetState.getData(), static_cast<int>(presetState.getSize()));
        if (restoredPreset.getCurrentProgram() != index || !restoredPreset.hasFactoryPresetSelection()
            || !parameterStateMatches(processor, restoredPreset))
            return fail("A factory preset did not survive a complete host state round-trip");
    }

    juce::StringArray uniqueProgramNames;
    for (int index = 0; index < processor.getNumPrograms(); ++index) {
        const auto name = processor.getProgramName(index);
        if (uniqueProgramNames.contains(name))
            return fail("Factory program names are not unique");
        uniqueProgramNames.add(name);
    }

    constexpr double presetRenderRates[] = {44100.0, 48000.0, 96000.0, 192000.0};
    for(int oversamplingMode=0;oversamplingMode<3;++oversamplingMode){
      for (double rate : presetRenderRates) {
        ForceMultiCompressorAudioProcessor presetProcessor;
        if(!setParameter(presetProcessor,"oversampling",static_cast<float>(oversamplingMode)))
            return fail("Oversampling control missing from factory bank qualification");
        presetProcessor.prepareToPlay(rate, 256);
        juce::AudioBuffer<float> presetBuffer(2, 256);
        juce::MidiBuffer presetMidi;
        for (int presetIndex = 0; presetIndex < presetProcessor.getNumPrograms(); ++presetIndex) {
            presetProcessor.setCurrentProgram(presetIndex);
            for (int channel = 0; channel < presetBuffer.getNumChannels(); ++channel) {
                auto* data = presetBuffer.getWritePointer(channel);
                for (int sample = 0; sample < presetBuffer.getNumSamples(); ++sample) {
                    const double time = static_cast<double>(presetIndex * presetBuffer.getNumSamples() + sample) / rate;
                    data[sample] = 0.3f * std::sin(2.0 * 3.141592653589793 * (110.0 + presetIndex * 17.0) * time)
                                 + 0.08f * std::sin(2.0 * 3.141592653589793 * 997.0 * time);
                }
            }
            presetProcessor.processBlock(presetBuffer, presetMidi);
            double energy = 0.0;
            for (int channel = 0; channel < presetBuffer.getNumChannels(); ++channel) {
                const auto* data = presetBuffer.getReadPointer(channel);
                for (int sample = 0; sample < presetBuffer.getNumSamples(); ++sample) {
                    if (!std::isfinite(data[sample]))
                        return fail("A factory preset emitted a non-finite sample");
                    energy += static_cast<double>(data[sample]) * data[sample];
                }
            }
            if (energy <= 1.0e-8)
                return fail("A factory preset rendered silence");
        }
      }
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

    constexpr double oversamplingRates[] = {44100.0, 48000.0, 96000.0, 192000.0};
    int oversamplingLatencyReference=0;
    for (int oversampling = 0; oversampling < 3; ++oversampling) {
        for (double rate : oversamplingRates) {
            ForceMultiCompressorAudioProcessor oversampledProcessor;
            if (!setParameter(oversampledProcessor, "oversampling", static_cast<float>(oversampling)))
                return fail("Oversampling control is missing from host parameters");
            oversampledProcessor.prepareToPlay(rate, 512);
            const int reportedLatency=oversampledProcessor.getLatencySamples();
            if(reportedLatency<=0)
                return fail("Fixed oversampling latency was not reported");
            if(oversamplingLatencyReference==0)
                oversamplingLatencyReference=reportedLatency;
            else if(reportedLatency!=oversamplingLatencyReference)
                return fail("Host-reported latency changed across oversampling modes or sample rates");
            juce::AudioBuffer<float> oversampledBuffer(2, 512);
            for (int channel = 0; channel < 2; ++channel)
                for (int sample = 0; sample < 512; ++sample)
                    oversampledBuffer.setSample(channel, sample, 0.3f * std::sin(2.0 * 3.141592653589793 * 997.0 * sample / rate));
            juce::MidiBuffer oversampledMidi;
            oversampledProcessor.processBlock(oversampledBuffer, oversampledMidi);
            for (int channel = 0; channel < 2; ++channel)
                for (int sample = 0; sample < 512; ++sample)
                    if (!std::isfinite(oversampledBuffer.getSample(channel, sample)))
                        return fail("Oversampling emitted a non-finite output sample");
        }
    }

    for(int oversamplingMode=0;oversamplingMode<3;++oversamplingMode){
        ForceMultiCompressorAudioProcessor hostileInputProcessor;
        if(!setParameter(hostileInputProcessor,"oversampling",static_cast<float>(oversamplingMode)))
            return fail("Oversampling control missing from non-finite input recovery test");
        hostileInputProcessor.prepareToPlay(48000.0,256);
        juce::MidiBuffer hostileInputMidi;
        for(int blockIndex=0;blockIndex<2;++blockIndex){
            juce::AudioBuffer<float> hostileInputBuffer(2,256);
            for(int channel=0;channel<2;++channel)
                for(int sample=0;sample<256;++sample)
                    hostileInputBuffer.setSample(channel,sample,.2f*std::sin(.03f*static_cast<float>(sample+channel)));
            if(blockIndex==0){
                hostileInputBuffer.setSample(0,77,std::numeric_limits<float>::quiet_NaN());
                hostileInputBuffer.setSample(1,151,std::numeric_limits<float>::infinity());
            }
            hostileInputProcessor.processBlock(hostileInputBuffer,hostileInputMidi);
            double blockEnergy=0.0;
            for(int channel=0;channel<2;++channel)
                for(int sample=0;sample<256;++sample){
                    const float output=hostileInputBuffer.getSample(channel,sample);
                    if(!std::isfinite(output))
                        return fail("Non-finite input contaminated the oversampling pipeline");
                    if(blockIndex==1)blockEnergy+=static_cast<double>(output)*output;
                }
            if(blockIndex==1&&blockEnergy<=1.0e-8)
                return fail("Audio processing did not recover after a non-finite input sample");
        }
    }

    for(int oversamplingMode=0;oversamplingMode<3;++oversamplingMode){
        ForceMultiCompressorAudioProcessor extremeInputProcessor;
        if(!setParameter(extremeInputProcessor,"oversampling",static_cast<float>(oversamplingMode)))
            return fail("Oversampling control missing from extreme input safety test");
        extremeInputProcessor.prepareToPlay(48000.0,256);
        juce::AudioBuffer<float> extremeInputBuffer(2,256);
        for(int channel=0;channel<2;++channel)
            for(int sample=0;sample<256;++sample)
                extremeInputBuffer.setSample(channel,sample,.2f*std::sin(.03f*static_cast<float>(sample+channel)));
        extremeInputBuffer.setSample(0,201,std::numeric_limits<float>::max());
        extremeInputBuffer.setSample(1,202,-std::numeric_limits<float>::max());
        juce::MidiBuffer extremeInputMidi;
        extremeInputProcessor.processBlock(extremeInputBuffer,extremeInputMidi);
        for(int channel=0;channel<2;++channel)
            for(int sample=0;sample<256;++sample)
                if(!std::isfinite(extremeInputBuffer.getSample(channel,sample)))
                    return fail("Extreme finite input emitted a non-finite output");
    }

    int monoLatencyReference=0;
    for(int oversamplingMode=0;oversamplingMode<3;++oversamplingMode){
        for(double rate:oversamplingRates){
            ForceMultiCompressorAudioProcessor monoProcessor;
            if(!setParameter(monoProcessor,"oversampling",static_cast<float>(oversamplingMode)))
                return fail("Oversampling control missing from mono layout test");
            auto monoLayout=monoProcessor.getBusesLayout();
            monoLayout.inputBuses.set(0,juce::AudioChannelSet::mono());
            monoLayout.outputBuses.set(0,juce::AudioChannelSet::mono());
            if(!monoProcessor.setBusesLayout(monoLayout))
                return fail("Processor rejected the supported mono bus layout");
            monoProcessor.prepareToPlay(rate,256);
            const int reportedMonoLatency=monoProcessor.getLatencySamples();
            if(reportedMonoLatency<=0)
                return fail("Mono mode did not report fixed oversampling latency");
            if(monoLatencyReference==0)
                monoLatencyReference=reportedMonoLatency;
            else if(reportedMonoLatency!=monoLatencyReference)
                return fail("Mono host latency changed across sample rates or oversampling modes");
            juce::AudioBuffer<float> monoBuffer(1,256);
            for(int sample=0;sample<monoBuffer.getNumSamples();++sample)
                monoBuffer.setSample(0,sample,.25f*std::sin(.037f*static_cast<float>(sample)));
            juce::MidiBuffer monoMidi;
            monoProcessor.processBlock(monoBuffer,monoMidi);
            double monoEnergy=0.0;
            for(int sample=0;sample<monoBuffer.getNumSamples();++sample){
                const float output=monoBuffer.getSample(0,sample);
                if(!std::isfinite(output))
                    return fail("Mono processing emitted a non-finite sample");
                monoEnergy+=static_cast<double>(output)*output;
            }
            if(monoEnergy<=1.0e-8)
                return fail("Mono processing produced silence");
        }
    }

    ForceMultiCompressorAudioProcessor switchingProcessor;
    if(!setParameter(switchingProcessor,"bypass",1.0f))
        return fail("Bypass control missing from oversampling transition test");
    switchingProcessor.prepareToPlay(48000.0, 256);
    const int fixedReportedLatency=switchingProcessor.getLatencySamples();
    if(fixedReportedLatency<=0)
        return fail("Fixed oversampling latency was not reported during setup");
    juce::AudioBuffer<float> switchingBuffer(2, 256);
    juce::MidiBuffer switchingMidi;
    constexpr int oversamplingSequence[] = {1, 2, 0, 2, 1, 0};
    int transitionBlock=0;
    for (int mode : oversamplingSequence) {
        if (!setParameter(switchingProcessor, "oversampling", static_cast<float>(mode)))
            return fail("Oversampling mode could not be changed while processing");
        for (int channel = 0; channel < 2; ++channel)
            for (int sample = 0; sample < switchingBuffer.getNumSamples(); ++sample) {
                const int sourceIndex=transitionBlock*switchingBuffer.getNumSamples()+sample;
                switchingBuffer.setSample(channel, sample, 0.25f * std::sin(0.031f * static_cast<float>(sourceIndex+channel)));
            }
        switchingProcessor.processBlock(switchingBuffer, switchingMidi);
        if (switchingProcessor.getLatencySamples() != fixedReportedLatency)
            return fail("Host-reported latency changed while switching oversampling modes");
        const float tolerance=mode==0?1.0e-7f:5.0e-3f;
        for (int channel = 0; channel < 2; ++channel)
            for (int sample = 0; sample < switchingBuffer.getNumSamples(); ++sample) {
                const float output=switchingBuffer.getSample(channel,sample);
                if (!std::isfinite(output))
                    return fail("Switching oversampling mode emitted a non-finite sample");
                if(sample>=128){
                    const int sourceIndex=transitionBlock*switchingBuffer.getNumSamples()+sample-fixedReportedLatency;
                    const float expected=sourceIndex>=0?0.25f*std::sin(0.031f*static_cast<float>(sourceIndex+channel)):0.0f;
                    if(std::abs(output-expected)>tolerance)
                        return fail("Oversampling transition misaligned the latency-compensated bypass signal");
                }
            }
        ++transitionBlock;
    }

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

    // Final release regression: exercise real DSP at low-latency and standard buffer sizes.
    int qualifiedConfigurations=0;
    for(double rate:rates)for(int blockSize:{32,64,128,256,512})for(int mode=0;mode<3;++mode){
        ForceMultiCompressorAudioProcessor smallBufferProcessor;
        smallBufferProcessor.setCurrentProgram(17);
        if(!setParameter(smallBufferProcessor,"oversampling",(float)mode))
            return fail("Cannot configure small buffer oversampling");
        smallBufferProcessor.prepareToPlay(rate,blockSize);
        juce::AudioBuffer<float> signal(2,blockSize);
        juce::MidiBuffer midi;
        double energy=0.0;
        for(int block=0;block<32;++block){
            for(int channel=0;channel<2;++channel)for(int sample=0;sample<blockSize;++sample){
                const double time=(block*blockSize+sample)/rate;
                signal.setSample(channel,sample,(float)(.17*std::sin(6.283185307179586*997.0*time+channel*.2)+.09*std::sin(6.283185307179586*89.0*time)));
            }
            smallBufferProcessor.processBlock(signal,midi);
            for(int channel=0;channel<2;++channel)for(int sample=0;sample<blockSize;++sample){
                const auto output=signal.getSample(channel,sample);
                if(!std::isfinite(output))return fail("Small buffer regression: nonfinite audio");
                if(block>=16)energy+=(double)output*output;
            }
        }
        if(energy<=1.0e-8)return fail("Small buffer regression: silent output");
        ++qualifiedConfigurations;
    }
    std::cout<<"Small buffer DSP configurations qualified: "<<qualifiedConfigurations<<"\n";
    // Reuse a single instance as hosts do when changing audio devices or project rates.
    {
        ForceMultiCompressorAudioProcessor reused;
        reused.setCurrentProgram(17);
        ForceMultiCompressorAudioProcessor reference;
        reference.setCurrentProgram(17);
        int cycles=0;
        for(double rate:rates)for(int blockSize:{32,128,512}){
            const int mode=cycles%3;
            if(!setParameter(reused,"oversampling",(float)mode)||!setParameter(reference,"oversampling",(float)mode))
                return fail("Cannot configure lifecycle test");
            reused.prepareToPlay(rate,blockSize);
            juce::AudioBuffer<float> signal(2,blockSize);
            juce::MidiBuffer midi;
            double energy=0.0;
            for(int block=0;block<32;++block){
                for(int channel=0;channel<2;++channel)for(int sample=0;sample<blockSize;++sample){
                    const double time=(block*blockSize+sample)/rate;
                    signal.setSample(channel,sample,(float)(.2*std::sin(6.283185307179586*997.0*time+channel*.2)));
                }
                reused.processBlock(signal,midi);
                for(int channel=0;channel<2;++channel)for(int sample=0;sample<blockSize;++sample){
                    const auto output=signal.getSample(channel,sample);
                    if(!std::isfinite(output))return fail("Lifecycle test produced nonfinite audio");
                    if(block>=16)energy+=(double)output*output;
                }
            }
            if(energy<=1.0e-8||!parameterStateMatches(reused,reference))return fail("Lifecycle audio or parameter preservation failed");
            reused.releaseResources();
            ++cycles;
        }
        std::cout<<"Audio device reconfiguration cycles qualified: "<<cycles<<"\n";
    }
    // Host blocks can vary between callbacks, while remaining within the prepared maximum.
    int variableBlockCases=0;
    for(double rate:rates)for(int mode=0;mode<3;++mode){
        ForceMultiCompressorAudioProcessor variable;
        variable.setCurrentProgram(17);
        if(!setParameter(variable,"oversampling",(float)mode))return fail("Cannot configure variable blocks");
        variable.prepareToPlay(rate,512);
        const int latency=variable.getLatencySamples();
        juce::MidiBuffer midi;
        int offset=0;
        double energy=0;
        constexpr int sequence[]={32,64,127,256,511,128,512,1,16,63,255};
        for(int repeat=0;repeat<4;++repeat)for(int count:sequence){
            juce::AudioBuffer<float> signal(2,count);
            for(int ch=0;ch<2;++ch)for(int i=0;i<count;++i)
                signal.setSample(ch,i,(float)(.2*std::sin(6.283185307179586*997.0*(offset+i)/rate+ch*.2)));
            variable.processBlock(signal,midi);
            if(variable.getLatencySamples()!=latency)return fail("Variable block size changed reported latency");
            for(int ch=0;ch<2;++ch)for(int i=0;i<count;++i){
                const float sample=signal.getSample(ch,i);
                if(!std::isfinite(sample))return fail("Variable block emitted nonfinite audio");
                if(repeat>0)energy+=(double)sample*sample;
            }
            offset+=count;
        }
        if(energy<=1.0e-8)return fail("Variable blocks produced silence");
        ++variableBlockCases;
    }
    std::cout<<"Variable block configurations qualified: "<<variableBlockCases<<"\n";
    // Verify independent processors against equivalent instances running the same signal.
    {
        // The Windows test executable has a limited thread stack; keep large processor instances on the heap.
        auto aStorage=std::make_unique<ForceMultiCompressorAudioProcessor>();
        auto bStorage=std::make_unique<ForceMultiCompressorAudioProcessor>();
        auto refAStorage=std::make_unique<ForceMultiCompressorAudioProcessor>();
        auto refBStorage=std::make_unique<ForceMultiCompressorAudioProcessor>();
        auto& a=*aStorage;auto& b=*bStorage;auto& refA=*refAStorage;auto& refB=*refBStorage;
        std::cout<<"Heap-allocated instance isolation test; processor bytes: "<<sizeof(ForceMultiCompressorAudioProcessor)<<std::endl;
        a.setCurrentProgram(17);refA.setCurrentProgram(17);
        b.setCurrentProgram(83);refB.setCurrentProgram(83);
        for(auto* processor:{&a,&refA}){
            if(!setParameter(*processor,"oversampling",1.0f))return fail("Instance A oversampling setup failed");
            processor->prepareToPlay(48000.0,128);
        }
        for(auto* processor:{&b,&refB}){
            if(!setParameter(*processor,"oversampling",2.0f))return fail("Instance B oversampling setup failed");
            processor->prepareToPlay(48000.0,128);
        }
        juce::MidiBuffer midiA,midiB,midiRefA,midiRefB;
        for(int block=0;block<64;++block){
            if(block==24){
                if(!setParameter(a,"band1_threshold",-35.0f)||!setParameter(refA,"band1_threshold",-35.0f))
                    return fail("Instance A parameter change failed");
            }
            juce::AudioBuffer<float> signalA(2,128),signalB(2,128),expectedA(2,128),expectedB(2,128);
            for(int ch=0;ch<2;++ch)for(int i=0;i<128;++i){
                const float position=(float)(block*128+i);
                signalA.setSample(ch,i,.2f*std::sin(position*.031f+ch*.2f));
                signalB.setSample(ch,i,.14f*std::cos(position*.087f+ch*.3f));
            }
            expectedA.makeCopyOf(signalA);expectedB.makeCopyOf(signalB);
            a.processBlock(signalA,midiA);b.processBlock(signalB,midiB);
            refB.processBlock(expectedB,midiRefB);refA.processBlock(expectedA,midiRefA);
            for(int ch=0;ch<2;++ch)for(int i=0;i<128;++i){
                const float outA=signalA.getSample(ch,i),outB=signalB.getSample(ch,i);
                if(!std::isfinite(outA)||!std::isfinite(outB)
                   ||std::abs(outA-expectedA.getSample(ch,i))>1.0e-6f
                   ||std::abs(outB-expectedB.getSample(ch,i))>1.0e-6f)
                    return fail("Independent instance output mismatch");
            }
            if(!parameterStateMatches(a,refA)||!parameterStateMatches(b,refB))
                return fail("Independent instance parameter mismatch");
        }
        std::cout<<"Independent processor instances qualified across 64 blocks\n";
    }
    // Identical sample stream, distinct host callback partitions, settled settings.
    for(int mode=0;mode<3;++mode){
        auto fixed=std::make_unique<ForceMultiCompressorAudioProcessor>();
        auto varied=std::make_unique<ForceMultiCompressorAudioProcessor>();
        for(auto* proc:{fixed.get(),varied.get()}){
            proc->setCurrentProgram(17);
            if(!setParameter(*proc,"oversampling",(float)mode))return fail("Cannot configure partition audit");
            proc->prepareToPlay(48000.0,512);
        }
        constexpr int total=8192;
        juce::AudioBuffer<float> fixedOutput(2,total),variedOutput(2,total);
        auto render=[&](ForceMultiCompressorAudioProcessor& proc,juce::AudioBuffer<float>& result,bool variable){
            constexpr int sizes[]={1,63,128,255,511,32,512,127};
            int offset=0,index=0;juce::MidiBuffer midi;
            while(offset<total){
                int count=std::min(total-offset,variable?sizes[index++%8]:256);
                juce::AudioBuffer<float> block(2,count);
                for(int ch=0;ch<2;++ch)for(int i=0;i<count;++i){
                    const double time=(offset+i)/48000.0;
                    block.setSample(ch,i,(float)(.17*std::sin(6.283185307179586*997.0*time+ch*.2)+.09*std::sin(6.283185307179586*89.0*time)));
                }
                proc.processBlock(block,midi);
                for(int ch=0;ch<2;++ch)result.copyFrom(ch,offset,block,ch,0,count);
                offset+=count;
            }
        };
        render(*fixed,fixedOutput,false);render(*varied,variedOutput,true);
        double squaredError=0,squaredReference=0;float peakDifference=0;
        for(int ch=0;ch<2;++ch)for(int i=2048;i<total;++i){
            const auto x=fixedOutput.getSample(ch,i),y=variedOutput.getSample(ch,i);
            if(!std::isfinite(x)||!std::isfinite(y))return fail("Nonfinite partition audit output");
            const auto difference=x-y;peakDifference=std::max(peakDifference,std::abs(difference));
            squaredError+=(double)difference*difference;squaredReference+=(double)x*x;
        }
        const double relativeRms=std::sqrt(squaredError/std::max(1.0e-12,squaredReference));
        std::cout<<"Partition audit mode "<<mode<<": peak "<<peakDifference<<", relative RMS "<<relativeRms<<std::endl;
        if(squaredReference<=1.0e-8||relativeRms>1.0e-3||peakDifference>1.0e-3f)
            return fail("Host block partition changes settled audio beyond tolerance");
    }
    // Compare true concurrent DSP callbacks against independent sequential reference renders.
    {
        constexpr int instances=4,blocks=64,blockSize=128;
        std::array<std::unique_ptr<ForceMultiCompressorAudioProcessor>,instances> parallel,serial;
        std::array<juce::AudioBuffer<float>,instances> actual,expected;
        for(int n=0;n<instances;++n){
            parallel[n]=std::make_unique<ForceMultiCompressorAudioProcessor>();
            serial[n]=std::make_unique<ForceMultiCompressorAudioProcessor>();
            for(auto* proc:{parallel[n].get(),serial[n].get()}){
                proc->setCurrentProgram(n*23);
                if(!setParameter(*proc,"oversampling",(float)(n%3)))return fail("Cannot configure concurrent processor");
                proc->prepareToPlay(48000.0,blockSize);
            }
            actual[n].setSize(2,blocks*blockSize);
            expected[n].setSize(2,blocks*blockSize);
        }
        auto render=[&](int n,ForceMultiCompressorAudioProcessor& proc,juce::AudioBuffer<float>& result){
            juce::MidiBuffer midi;juce::AudioBuffer<float> signal(2,blockSize);
            for(int block=0;block<blocks;++block){
                for(int ch=0;ch<2;++ch)for(int i=0;i<blockSize;++i)
                    signal.setSample(ch,i,.17f*std::sin((float)(block*blockSize+i)*(.025f+.013f*n)+ch*.2f));
                proc.processBlock(signal,midi);
                for(int ch=0;ch<2;++ch)result.copyFrom(ch,block*blockSize,signal,ch,0,blockSize);
            }
        };
        for(int n=0;n<instances;++n)render(n,*serial[n],expected[n]);
        std::array<std::thread,instances> workers;
        std::atomic<int> ready{0};std::atomic<bool> start{false};
        for(int n=0;n<instances;++n)workers[n]=std::thread([&,n]{
            ready.fetch_add(1,std::memory_order_release);
            while(!start.load(std::memory_order_acquire))std::this_thread::yield();
            render(n,*parallel[n],actual[n]);
        });
        while(ready.load(std::memory_order_acquire)!=instances)std::this_thread::yield();
        start.store(true,std::memory_order_release);
        for(auto& worker:workers)worker.join();
        for(int n=0;n<instances;++n){
            double energy=0;
            for(int ch=0;ch<2;++ch)for(int i=0;i<blocks*blockSize;++i){
                const auto x=actual[n].getSample(ch,i),y=expected[n].getSample(ch,i);
                if(!std::isfinite(x)||!std::isfinite(y)||std::abs(x-y)>1.0e-6f)
                    return fail("Concurrent instance output differs from serial reference");
                energy+=(double)x*x;
            }
            if(energy<=1.0e-8||!parameterStateMatches(*parallel[n],*serial[n]))
                return fail("Concurrent instance state or energy mismatch");
        }
        std::cout<<"Four concurrent processors compared against serial references across 256 callbacks"<<std::endl;
    }
    // Host project reload: serialized settings must reproduce the same freshly prepared audio.
    int restoredRenderCases=0;
    for(int program:{0,17,53,99})for(int mode=0;mode<3;++mode){
        auto original=std::make_unique<ForceMultiCompressorAudioProcessor>();
        auto restored=std::make_unique<ForceMultiCompressorAudioProcessor>();
        original->setCurrentProgram(program);
        if(!setParameter(*original,"oversampling",(float)mode)
           ||!setParameter(*original,"input",2.0f)
           ||!setParameter(*original,"band1_threshold",-32.0f))
            return fail("Cannot configure project reload render");
        juce::MemoryBlock state;
        original->getStateInformation(state);
        restored->setStateInformation(state.getData(),(int)state.getSize());
        if(!parameterStateMatches(*original,*restored))return fail("Project reload state mismatch");
        original->prepareToPlay(48000.0,128);restored->prepareToPlay(48000.0,128);
        juce::MidiBuffer midiA,midiB;
        double energy=0;
        for(int block=0;block<32;++block){
            juce::AudioBuffer<float> a(2,128),b(2,128);
            for(int ch=0;ch<2;++ch)for(int i=0;i<128;++i){
                const float pos=(float)(block*128+i);
                a.setSample(ch,i,.18f*std::sin(pos*.031f+ch*.1f)+.07f*std::sin(pos*.009f));
            }
            b.makeCopyOf(a);
            original->processBlock(a,midiA);restored->processBlock(b,midiB);
            for(int ch=0;ch<2;++ch)for(int i=0;i<128;++i){
                const float x=a.getSample(ch,i),y=b.getSample(ch,i);
                if(!std::isfinite(x)||!std::isfinite(y)||std::abs(x-y)>1.0e-6f)
                    return fail("Project reload changed rendered audio");
                energy+=(double)x*x;
            }
        }
        if(energy<=1.0e-8)return fail("Project reload render was silent");
        ++restoredRenderCases;
    }
    std::cout<<"Project reload audio equivalence configurations: "<<restoredRenderCases<<std::endl;
    // Extend variable callback qualification to the supported mono host layout.
    int monoVariableCases=0;
    for(double rate:rates)for(int mode=0;mode<3;++mode){
        auto proc=std::make_unique<ForceMultiCompressorAudioProcessor>();
        auto layout=proc->getBusesLayout();
        layout.inputBuses.set(0,juce::AudioChannelSet::mono());
        layout.outputBuses.set(0,juce::AudioChannelSet::mono());
        if(!proc->setBusesLayout(layout))return fail("Mono variable layout rejected");
        proc->setCurrentProgram(17);
        if(!setParameter(*proc,"oversampling",(float)mode))return fail("Cannot configure mono variable oversampling");
        proc->prepareToPlay(rate,512);
        const int latency=proc->getLatencySamples();
        juce::MidiBuffer midi;
        constexpr int sequence[]={1,32,63,128,255,512,127,16,511};
        int offset=0;double energy=0;
        for(int repeat=0;repeat<4;++repeat)for(int count:sequence){
            juce::AudioBuffer<float> signal(1,count);
            for(int i=0;i<count;++i)
                signal.setSample(0,i,(float)(.2*std::sin(6.283185307179586*997.0*(offset+i)/rate)));
            proc->processBlock(signal,midi);
            if(proc->getLatencySamples()!=latency)return fail("Mono variable callback changed latency");
            for(int i=0;i<count;++i){
                const auto x=signal.getSample(0,i);
                if(!std::isfinite(x))return fail("Mono variable callback produced nonfinite audio");
                if(repeat>0)energy+=(double)x*x;
            }
            offset+=count;
        }
        if(energy<=1.0e-8)return fail("Mono variable callback produced silence");
        ++monoVariableCases;
    }
    std::cout<<"Mono variable callback configurations: "<<monoVariableCases<<std::endl;
    // Long offline stream with ordinary automated parameter changes; not a wall-clock real-time benchmark.
    {
        constexpr int blockSize=256;
        constexpr int seconds=10;
        int cases=0;
        double totalSeconds=0.0;
        for(double rate:{48000.0,96000.0})for(int mode=0;mode<3;++mode){
            auto proc=std::make_unique<ForceMultiCompressorAudioProcessor>();
            proc->setCurrentProgram(17);
            if(!setParameter(*proc,"oversampling",(float)mode))return fail("Cannot configure endurance mode");
            proc->prepareToPlay(rate,blockSize);
            const int latency=proc->getLatencySamples();
            const int blocks=(int)(seconds*rate/blockSize);
            const int interval=(int)(2.0*rate/blockSize);
            juce::AudioBuffer<float> audio(2,blockSize);
            juce::MidiBuffer midi;
            double energy=0.0;
            for(int block=0;block<blocks;++block){
                if(block%interval==0){
                    const int phase=block/interval;
                    if(!setParameter(*proc,"bypass",(float)(phase%2))
                       ||!setParameter(*proc,"band1_threshold",-18.0f-3.0f*phase)
                       ||!setParameter(*proc,"wet",100.0f-10.0f*phase))
                        return fail("Cannot automate endurance parameters");
                }
                for(int ch=0;ch<2;++ch)for(int i=0;i<blockSize;++i){
                    const double time=(block*blockSize+i)/rate;
                    audio.setSample(ch,i,(float)(.15*std::sin(6.283185307179586*997.0*time+ch*.1)
                                  +.08*std::sin(6.283185307179586*83.0*time)));
                }
                proc->processBlock(audio,midi);
                if(proc->getLatencySamples()!=latency)return fail("Endurance stream latency changed");
                double blockEnergy=0.0;
                for(int ch=0;ch<2;++ch)for(int i=0;i<blockSize;++i){
                    const float x=audio.getSample(ch,i);
                    if(!std::isfinite(x))return fail("Endurance stream nonfinite sample");
                    blockEnergy+=(double)x*x;
                }
                if(block>16&&blockEnergy<=1.0e-12)return fail("Endurance stream unexpected silent block");
                energy+=blockEnergy;
            }
            if(energy<=1.0e-8)return fail("Endurance stream silent");
            proc->releaseResources();
            totalSeconds+=blocks*blockSize/rate;++cases;
        }
        std::cout<<"Offline endurance: "<<cases<<" configurations; "<<totalSeconds<<" seconds of audio processed"<<std::endl;
    }
    auto runTransparentCheck = [](int oversamplingMode, bool useBypass) {
        ForceMultiCompressorAudioProcessor audioProcessor;
        if (!setParameter(audioProcessor, "input", 0.0f)
            || !setParameter(audioProcessor, "output", 0.0f)
            || !setParameter(audioProcessor, "wet", useBypass ? 100.0f : 0.0f)
            || !setParameter(audioProcessor, "bypass", useBypass ? 1.0f : 0.0f)
            || !setParameter(audioProcessor, "oversampling", static_cast<float>(oversamplingMode)))
            return false;
        constexpr int blockSize = 1024;
        audioProcessor.prepareToPlay(48000.0, blockSize);
        const int reportedLatency=audioProcessor.getLatencySamples();
        if(reportedLatency<=0)
            return false;
        juce::MidiBuffer midi;
        for (int blockIndex = 0; blockIndex < 3; ++blockIndex) {
            juce::AudioBuffer<float> buffer(2, blockSize);
            float expected[2][blockSize]{};
            for (int channel = 0; channel < 2; ++channel) {
                auto* data = buffer.getWritePointer(channel);
                for (int sample = 0; sample < blockSize; ++sample) {
                    const float phase = static_cast<float>(blockIndex * blockSize + sample) * .013f;
                    expected[channel][sample] = .2f * std::sin(phase) + .05f * std::cos(phase * .37f);
                    data[sample] = expected[channel][sample];
                }
            }
            audioProcessor.processBlock(buffer, midi);
            const bool verifyThisBlock=useBypass?blockIndex>=static_cast<int>(oversamplingMode>0):blockIndex==2;
            if (verifyThisBlock) {
                const float tolerance=oversamplingMode==0?1.0e-7f:5.0e-3f;
                for (int channel = 0; channel < 2; ++channel) {
                    const auto* data = buffer.getReadPointer(channel);
                    for (int sample = 0; sample < blockSize; ++sample) {
                        const int sourceIndex=blockIndex*blockSize+sample-reportedLatency;
                        float delayedExpected=0.0f;
                        if(sourceIndex>=0){
                            const float phase=static_cast<float>(sourceIndex)*.013f;
                            delayedExpected=.2f*std::sin(phase)+.05f*std::cos(phase*.37f);
                        }
                        if (std::abs(data[sample] - delayedExpected) > tolerance)
                            return false;
                    }
                }
                if (useBypass)
                    return true;
            }
        }
        return true;
    };
    for(int oversamplingMode=0;oversamplingMode<3;++oversamplingMode){
        if (!runTransparentCheck(oversamplingMode,true))
            return fail("Host bypass changed the latency-aligned dry signal");
        if (!runTransparentCheck(oversamplingMode,false))
            return fail("A settled 0 percent dry/wet setting changed the latency-aligned input");
    }
    std::cout << "AudioProcessor program/state, audio, bypass and dry/wet checks passed\\n";
    return 0;
}
