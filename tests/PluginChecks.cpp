#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include <cmath>
#include <iostream>
#include <memory>

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter();
#define REQUIRE(x) do { if(!(x)) { std::cerr<<"Failed: " #x "\n";return 1; } } while(false)

int main(int argc,char** argv) {
    juce::ScopedJuceInitialiser_GUI gui;
    std::unique_ptr<juce::AudioProcessor> p(createPluginFilter());
    REQUIRE(p && p->hasEditor() && p->getLatencySamples()==16);
    REQUIRE(p->getParameters().size()==33);
    auto params=p->getParameters();
    auto* amp=dynamic_cast<juce::AudioParameterChoice*>(params[32]);
    REQUIRE(amp && amp->getIndex()==0 && amp->choices.size()==2);
    REQUIRE(amp->choices[0]=="Original Reverb" && amp->choices[1]=="Princeton Spring");
    auto* choice=dynamic_cast<juce::AudioParameterChoice*>(params[14]);
    REQUIRE(choice && choice->choices.size()==4 && choice->getIndex()==0);
    REQUIRE(choice->choices[1]=="kWoodRoom" && choice->choices[2]=="kRockstar2" && choice->choices[3]=="kGuitarHall2");
    auto* levelParam=dynamic_cast<juce::RangedAudioParameter*>(params[13]);
    REQUIRE(levelParam);
    REQUIRE(std::abs(levelParam->convertFrom0to1(levelParam->getValue()))<.001f);
    REQUIRE(params[12]->getValue()==0.f);
    params[12]->setValueNotifyingHost(1.f);
    amp->setValueNotifyingHost(1.f);
    juce::MemoryBlock afterState;p->getStateInformation(afterState);
    params[12]->setValueNotifyingHost(0.f);
    amp->setValueNotifyingHost(0.f);
    p->setStateInformation(afterState.getData(),static_cast<int>(afterState.getSize()));
    REQUIRE(params[12]->getValue()==1.f && amp->getIndex()==1);
    params[12]->setValueNotifyingHost(0.f);
    REQUIRE(params[8]->getValue()==0.f);
    REQUIRE(params[11]->getValue()==0.f);
    params[11]->setValueNotifyingHost(.08f);
    params[8]->setValueNotifyingHost(1.f);
    params[1]->setValueNotifyingHost(.43f);
    juce::MemoryBlock state;p->getStateInformation(state);REQUIRE(state.getSize()>0);
    params[11]->setValueNotifyingHost(0.f);
    params[8]->setValueNotifyingHost(0.f);
    params[1]->setValueNotifyingHost(.9f);p->setStateInformation(state.getData(),static_cast<int>(state.getSize()));
    REQUIRE(params[8]->getValue()==1.f);
    REQUIRE(std::abs(params[11]->getValue()-.08f)<.001f);
    REQUIRE(std::abs(params[1]->getValue()-.43f)<.002f);
    auto* gainParam=dynamic_cast<juce::RangedAudioParameter*>(params[1]);
    REQUIRE(gainParam && std::abs(gainParam->convertFrom0to1(.15f)-4.f)<.01f);
    REQUIRE(std::abs(gainParam->convertTo0to1(4.f)-.15f)<.001f);
    // Construct a pre-v0.10 state. APVTS stores denormalised gain values;
    // old 1.5 must migrate to new 4.0, with its old normalised automation.
    auto legacyXml=juce::AudioProcessor::getXmlFromBinary(state.getData(),static_cast<int>(state.getSize()));
    REQUIRE(legacyXml);
    auto legacyTree=juce::ValueTree::fromXml(*legacyXml);
    legacyTree.removeProperty("gainTaperVersion",nullptr);
    for(int i=14;i<params.size();++i) {
        auto* identified=dynamic_cast<juce::AudioProcessorParameterWithID*>(params[i]);
        REQUIRE(identified);
        auto child=legacyTree.getChildWithProperty("id",identified->paramID);
        REQUIRE(child.isValid());
        legacyTree.removeChild(child,nullptr);
    }
    params[14]->setValueNotifyingHost(1.f);
    params[20]->setValueNotifyingHost(.9f);
    auto legacyGain=legacyTree.getChildWithProperty("id","gain");
    REQUIRE(legacyGain.isValid());
    legacyGain.setProperty("value",1.5f,nullptr);
    juce::MemoryBlock legacyState;
    auto legacyStateXml=legacyTree.createXml();
    REQUIRE(legacyStateXml);
    juce::AudioProcessor::copyXmlToBinary(*legacyStateXml,legacyState);
    p->setStateInformation(legacyState.getData(),static_cast<int>(legacyState.getSize()));
    REQUIRE(choice->getIndex()==0 && amp->getIndex()==0);
    REQUIRE(std::abs(params[20]->getValue()-.15f)<.001f);
    REQUIRE(std::abs(gainParam->convertFrom0to1(gainParam->getValue())-4.f)<.01f);
    REQUIRE(std::abs(gainParam->getValue()-.15f)<.001f);
    juce::MemoryBlock newGainState;
    p->getStateInformation(newGainState);
    params[1]->setValueNotifyingHost(.9f);
    p->setStateInformation(newGainState.getData(),static_cast<int>(newGainState.getSize()));
    REQUIRE(std::abs(gainParam->convertFrom0to1(gainParam->getValue())-4.f)<.01f);
    p->setStateInformation(state.getData(),static_cast<int>(state.getSize()));
    for(double sr:{44100.,48000.,96000.}) {
        p->prepareToPlay(sr,128);juce::AudioBuffer<float> buffer(2,128);juce::MidiBuffer midi;
        float peak=0.f;
        for(int block=0;block<16;++block) {
            for(int ch=0;ch<2;++ch)for(int i=0;i<128;++i)
                buffer.setSample(ch,i,.2f*std::sin(2.*3.141592653589793*440.*(block*128+i)/sr));
            p->processBlock(buffer,midi);
            for(int ch=0;ch<2;++ch)for(int i=0;i<128;++i) {
                REQUIRE(std::isfinite(buffer.getSample(ch,i)));
                peak=std::max(peak,std::abs(buffer.getSample(ch,i)));
            }
        }
        REQUIRE(peak>.005f);p->releaseResources();
    }
    // Editor creation and destruction on the JUCE message thread.
    auto editor=std::unique_ptr<juce::AudioProcessorEditor>(p->createEditor());
    REQUIRE(editor && editor->getWidth()==820 && editor->getHeight()==660);
    REQUIRE(editor->getNumChildComponents()>=9);
    auto* roomMenu=dynamic_cast<juce::ComboBox*>(editor->findChildWithID("roomAlgorithm"));
    REQUIRE(roomMenu && roomMenu->getNumItems()==4 && roomMenu->getSelectedId()==1);
    auto* chestSelect=editor->findChildWithID("woodSelect");
    auto* woodRoomMix=dynamic_cast<juce::Slider*>(editor->findChildWithID("woodRoomMix"));
    auto* rockMix=dynamic_cast<juce::Slider*>(editor->findChildWithID("rockstarMix"));
    auto* hallMix=dynamic_cast<juce::Slider*>(editor->findChildWithID("guitarHallMix"));
    REQUIRE(chestSelect && woodRoomMix && rockMix && hallMix);
    REQUIRE(chestSelect->isVisible() && !woodRoomMix->isVisible());
    roomMenu->setSelectedId(2,juce::sendNotificationSync);
    REQUIRE(choice->getIndex()==1 && woodRoomMix->isVisible() && !chestSelect->isVisible());
    woodRoomMix->setValue(23.,juce::sendNotificationSync);
    roomMenu->setSelectedId(3,juce::sendNotificationSync);
    REQUIRE(choice->getIndex()==2 && !woodRoomMix->isVisible() && rockMix->isVisible());
    rockMix->setValue(37.,juce::sendNotificationSync);
    roomMenu->setSelectedId(4,juce::sendNotificationSync);
    REQUIRE(choice->getIndex()==3 && hallMix->isVisible() && !rockMix->isVisible());
    hallMix->setValue(42.,juce::sendNotificationSync);
    juce::MemoryBlock roomState;p->getStateInformation(roomState);
    p->setStateInformation(state.getData(),static_cast<int>(state.getSize()));
    p->setStateInformation(roomState.getData(),static_cast<int>(roomState.getSize()));
    REQUIRE(choice->getIndex()==3);
    REQUIRE(std::abs(params[20]->getValue()-.23f)<.001f);
    REQUIRE(std::abs(params[25]->getValue()-.37f)<.001f);
    REQUIRE(std::abs(params[31]->getValue()-.42f)<.001f);
    p->setStateInformation(state.getData(),static_cast<int>(state.getSize()));
    auto* gainDial=dynamic_cast<juce::Slider*>(editor->findChildWithID("gain"));
    REQUIRE(gainDial);
    // Four really occupies 40% of the physical arc, not the legacy 15%.
    REQUIRE(std::abs(gainDial->valueToProportionOfLength(4.)-.4)<.001);
    REQUIRE(std::abs(gainDial->proportionOfLengthToValue(.4)-4.)<.01);
    gainDial->setValue(4.,juce::sendNotificationSync);
    REQUIRE(std::abs(gainParam->getValue()-.15f)<.001f);
    p->setStateInformation(state.getData(),static_cast<int>(state.getSize()));
    auto* route=dynamic_cast<juce::Button*>(editor->findChildWithID("reverbAfter"));
    REQUIRE(route && !route->getToggleState());
    route->setToggleState(true,juce::sendNotificationSync);
    REQUIRE(route->getToggleState() && params[12]->getValue()==1.f);
    route->setToggleState(false,juce::sendNotificationSync);
    REQUIRE(params[12]->getValue()==0.f);
    auto* ampMenu=dynamic_cast<juce::ComboBox*>(editor->findChildWithID("ampReverb"));
    REQUIRE(ampMenu && ampMenu->getNumItems()==2);
    ampMenu->setSelectedId(1,juce::sendNotificationSync);
    REQUIRE(amp->getIndex()==0);
    ampMenu->setSelectedId(2,juce::sendNotificationSync);
    REQUIRE(amp->getIndex()==1 && params[12]->getValue()==0.f);
    if(argc==2) {
        auto* menu=editor->findChildWithID("preset");
        REQUIRE(menu);
        static_cast<juce::ComboBox*>(menu)->setSelectedId(6,juce::sendNotificationSync);
        REQUIRE(amp->getIndex()==1);
        auto image=editor->createComponentSnapshot(editor->getLocalBounds(),true,2.f);
        juce::FileOutputStream stream(juce::File::getCurrentWorkingDirectory().getChildFile(argv[1]));
        REQUIRE(stream.openedOk() && stream.setPosition(0) && stream.truncate().wasOk());
        REQUIRE(juce::PNGImageFormat().writeImageToStream(image,stream));
    }
    ampMenu->setSelectedId(1,juce::sendNotificationSync);
    // IR tests
    // Load a delayed stereo impulse through the same drop target used by the editor.
    auto* drop=dynamic_cast<juce::FileDragAndDropTarget*>(editor.get());
    auto* source=dynamic_cast<juce::ComboBox*>(editor->findChildWithID("cabSource"));
    REQUIRE(drop && source && source->getSelectedId()==1);
    auto* irSlider=dynamic_cast<juce::Slider*>(editor->findChildWithID("irLevel"));
    REQUIRE(irSlider && !irSlider->isEnabled() && irSlider->getMinimum()==-18. && irSlider->getMaximum()==6.);
    // Turn off the separate room plug-in stage for the exact IR gain-ratio checks.
    params[11]->setValueNotifyingHost(0.f);
    auto render=[&](double rate) {
        p->prepareToPlay(rate,1024);
        juce::AudioBuffer<float> audio(2,1024);
        audio.clear();audio.setSample(0,0,.2f);audio.setSample(1,0,.2f);
        juce::MidiBuffer midi;
        p->processBlock(audio,midi);
        p->releaseResources();
        return audio;
    };
    auto* prev=dynamic_cast<juce::TextButton*>(editor->findChildWithID("previousIR"));
    auto* next=dynamic_cast<juce::TextButton*>(editor->findChildWithID("nextIR"));
    REQUIRE(prev && next && !prev->isEnabled() && !next->isEnabled());
    auto* tuner=dynamic_cast<juce::TextButton*>(editor->findChildWithID("tuner"));
    REQUIRE(tuner && tuner->getToggleState());
    const auto builtIn=render(48000);
    tuner->setToggleState(false,juce::sendNotificationSync);
    const auto disabled=render(48000);
    REQUIRE(!tuner->getToggleState() && p->getLatencySamples()==16);
    for(int ch=0;ch<2;++ch)
        REQUIRE(std::equal(disabled.getReadPointer(ch),disabled.getReadPointer(ch)+1024,builtIn.getReadPointer(ch)));
    tuner->setToggleState(true,juce::sendNotificationSync);
    juce::TemporaryFile impulse(juce::File::getCurrentWorkingDirectory().getChildFile("probe.wav"));
    {
        juce::FileOutputStream stream(impulse.getFile());
        REQUIRE(stream.openedOk());
        stream.write("RIFF",4);stream.writeInt(36+1024);stream.write("WAVEfmt ",8);
        stream.writeInt(16);stream.writeShort(1);stream.writeShort(2);
        stream.writeInt(48000);stream.writeInt(192000);stream.writeShort(4);stream.writeShort(16);
        stream.write("data",4);stream.writeInt(1024);
        for(int i=0;i<256;++i) {
            stream.writeShort(i==64?16384:0);
            stream.writeShort(i==128?16384:0);
        }
    }
    const auto folder=juce::File::getCurrentWorkingDirectory().getNonexistentChildFile("ir-test","",false);
    REQUIRE(folder.createDirectory().wasOk());
    for(auto filename:{"IR 1.wav","IR 2.WAV","IR 10.wav"})
        REQUIRE(impulse.getFile().copyFileTo(folder.getChildFile(filename)));
    REQUIRE(folder.getChildFile("IR 3.wav").replaceWithText("invalid"));
    drop->filesDropped({folder.getChildFile("IR 1.wav").getFullPathName()},0,0);
    REQUIRE(prev->isEnabled() && next->isEnabled() && irSlider->isEnabled());
    next->onClick();REQUIRE(source->getText()=="IR 2.WAV");
    next->onClick();REQUIRE(source->getText()=="IR 10.wav");
    next->onClick();REQUIRE(source->getText()=="IR 1.wav");
    prev->onClick();REQUIRE(source->getText()=="IR 10.wav");
    REQUIRE(source->getSelectedId()==2);
    juce::MemoryBlock saved;
    p->getStateInformation(saved);
    next->onClick();
    p->setStateInformation(saved.getData(),static_cast<int>(saved.getSize()));
    prev->onClick();REQUIRE(source->getText()=="IR 2.WAV");
    next->onClick();REQUIRE(source->getText()=="IR 10.wav");
    REQUIRE(folder.deleteRecursively());
    const auto custom=render(48000);
    REQUIRE(custom.getMagnitude(0,0,64)<1.e-6f && custom.getMagnitude(0,64,64)>.001f);
    REQUIRE(custom.getMagnitude(1,0,128)<1.e-6f && custom.getMagnitude(1,128,128)>.001f);
    irSlider->setValue(6.,juce::sendNotificationSync);
    REQUIRE(std::abs(levelParam->getValue()-1.f)<.001f);
    const auto boosted=render(48000);
    for(int ch=0;ch<2;++ch)for(int i=0;i<1024;++i)
        REQUIRE(std::abs(boosted.getSample(ch,i)-custom.getSample(ch,i)*std::pow(10.f,6.f/20.f))<3.e-6f);
    juce::MemoryBlock boostedState;
    p->getStateInformation(boostedState);
    source->setSelectedId(1,juce::sendNotificationSync);
    REQUIRE(!irSlider->isEnabled() && std::abs(irSlider->getValue()-6.)<.001);
    const auto original=render(48000);
    REQUIRE(std::equal(original.getReadPointer(0),original.getReadPointer(0)+1024,builtIn.getReadPointer(0)));
    p->setStateInformation(saved.getData(),static_cast<int>(saved.getSize()));
    const auto recalled=render(48000);
    REQUIRE(std::equal(recalled.getReadPointer(0),recalled.getReadPointer(0)+1024,custom.getReadPointer(0)));
    REQUIRE(std::abs(levelParam->convertFrom0to1(levelParam->getValue()))<.001f);
    p->setStateInformation(boostedState.getData(),static_cast<int>(boostedState.getSize()));
    REQUIRE(std::abs(levelParam->getValue()-1.f)<.001f);
    const auto recalledBoost=render(48000);
    REQUIRE(std::equal(recalledBoost.getReadPointer(0),recalledBoost.getReadPointer(0)+1024,boosted.getReadPointer(0)));
    // Old sessions did not contain the new IR level parameter: recall at unity.
    auto oldXml=juce::AudioProcessor::getXmlFromBinary(saved.getData(),static_cast<int>(saved.getSize()));
    REQUIRE(oldXml);
    auto oldTree=juce::ValueTree::fromXml(*oldXml);
    auto levelTree=oldTree.getChildWithProperty("id","irLevel");
    REQUIRE(levelTree.isValid());
    oldTree.removeChild(levelTree,nullptr);
    juce::MemoryBlock oldState;
    auto oldStateXml=oldTree.createXml();
    REQUIRE(oldStateXml);
    juce::AudioProcessor::copyXmlToBinary(*oldStateXml,oldState);
    p->setStateInformation(oldState.getData(),static_cast<int>(oldState.getSize()));
    REQUIRE(std::abs(levelParam->convertFrom0to1(levelParam->getValue()))<.001f);
    REQUIRE(render(96000).getMagnitude(0,100,200)>.001f);
    p->setStateInformation(state.getData(),static_cast<int>(state.getSize()));
    std::cout<<"Plugin checks passed\n";
}

