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
    REQUIRE(p->getParameters().size()==13);
    auto params=p->getParameters();
    REQUIRE(params[12]->getValue()==0.f);
    params[12]->setValueNotifyingHost(1.f);
    juce::MemoryBlock afterState;p->getStateInformation(afterState);
    params[12]->setValueNotifyingHost(0.f);
    p->setStateInformation(afterState.getData(),static_cast<int>(afterState.getSize()));
    REQUIRE(params[12]->getValue()==1.f);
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
    REQUIRE(editor && editor->getWidth()==820 && editor->getHeight()==628);
    REQUIRE(editor->getNumChildComponents()>=9);
    auto* route=dynamic_cast<juce::TextButton*>(editor->findChildWithID("reverbAfter"));
    REQUIRE(route && route->getButtonText()=="Before cab");
    route->setToggleState(true,juce::sendNotificationSync);
    REQUIRE(route->getButtonText()=="After cab" && params[12]->getValue()==1.f);
    route->setToggleState(false,juce::sendNotificationSync);
    REQUIRE(params[12]->getValue()==0.f);
    if(argc==2) {
        auto* menu=editor->findChildWithID("preset");
        REQUIRE(menu);
        static_cast<juce::ComboBox*>(menu)->setSelectedId(6,juce::sendNotificationSync);
        auto image=editor->createComponentSnapshot(editor->getLocalBounds(),true,2.f);
        juce::FileOutputStream stream(juce::File::getCurrentWorkingDirectory().getChildFile(argv[1]));
        REQUIRE(stream.openedOk() && stream.setPosition(0) && stream.truncate().wasOk());
        REQUIRE(juce::PNGImageFormat().writeImageToStream(image,stream));
    }
    // IR tests
    // Load a delayed stereo impulse through the same drop target used by the editor.
    auto* drop=dynamic_cast<juce::FileDragAndDropTarget*>(editor.get());
    auto* source=dynamic_cast<juce::ComboBox*>(editor->findChildWithID("cabSource"));
    REQUIRE(drop && source && source->getSelectedId()==1);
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
    REQUIRE(prev->isEnabled() && next->isEnabled());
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
    source->setSelectedId(1,juce::sendNotificationSync);
    const auto original=render(48000);
    REQUIRE(std::equal(original.getReadPointer(0),original.getReadPointer(0)+1024,builtIn.getReadPointer(0)));
    p->setStateInformation(saved.getData(),static_cast<int>(saved.getSize()));
    const auto recalled=render(48000);
    REQUIRE(std::equal(recalled.getReadPointer(0),recalled.getReadPointer(0)+1024,custom.getReadPointer(0)));
    REQUIRE(render(96000).getMagnitude(0,100,200)>.001f);
    p->setStateInformation(state.getData(),static_cast<int>(state.getSize()));
    std::cout<<"Plugin checks passed\n";
}
