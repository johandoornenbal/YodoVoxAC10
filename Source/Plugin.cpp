#include <JuceHeader.h>
#include "AmpEngine.h"
#include "GuitarTuner.h"
#include "CabinetIR.h"
#include "RoomBank.h"
#include <atomic>
#include <array>
#include <memory>

namespace {
using juce::AudioProcessorValueTreeState;
using juce::Colour;
using juce::String;

struct KnobSpec { const char* id; const char* name; float min, max, initial; const char* suffix; };
constexpr std::array<KnobSpec,7> knobs {{
    {"input","INPUT",-18.f,18.f,0.f," dB"},
    {"gain","GAIN",0.f,10.f,yodo::defaultGain,""},
    {"bass","BASS",0.f,10.f,4.5f,""},
    {"treble","TREBLE",0.f,10.f,5.5f,""},
    {"master","MASTER",0.f,10.f,4.5f,""},
    {"reverb","REVERB",0.f,10.f,1.5f,""},
    {"output","OUTPUT",-24.f,6.f,-6.f," dB"}
}};
AudioProcessorValueTreeState::ParameterLayout makeLayout() {
    AudioProcessorValueTreeState::ParameterLayout l;
    for(const auto& k:knobs) {
        // Preserve the host-normalised gain value used by existing automation.
        // Our editor presents the new, linear 0..10 dial independently.
        auto range=juce::NormalisableRange<float>(k.min,k.max,.01f);
        if(String(k.id)=="gain") range.skew=yodo::gainTaperExponent;
        l.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{k.id,1},k.name,
             range,k.initial,juce::AudioParameterFloatAttributes().withLabel(k.suffix)));
    }
    l.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{"cabinet",1},"Cabinet",true));
    l.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{"tight",2},"Tight edge",false));
    l.add(std::make_unique<juce::AudioParameterInt>(juce::ParameterID{"woodSelect",3},"WoodenChest Select",0,16,0));
    for(auto id:{"woodReso","woodMix"}) {
        const bool mix=String(id)=="woodMix";
        l.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{id,3},
            mix?"WoodenChest Mix":"WoodenChest Resonance",
            juce::NormalisableRange<float>(0.f,100.f,.1f),mix?0.f:50.f,
            juce::AudioParameterFloatAttributes().withLabel("%")));
    }
    l.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{"reverbAfter",4},"Reverb after cabinet",false));
    l.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{"irLevel",5},"IR Level",
        juce::NormalisableRange<float>(-18.f,6.f,.1f),0.f,
        juce::AudioParameterFloatAttributes().withLabel("dB")));
    juce::StringArray roomChoices;
    for(auto name:yodo::roomNames) roomChoices.add(name);
    l.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID{"roomAlgorithm",6},
        "Airwindows Reverb",roomChoices,0));
    for(int m=0;m<3;++m) for(int i=0;i<yodo::roomCounts[m];++i) {
        const auto& spec=yodo::roomParameters[m][i];
        l.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{spec.id,6},
            String(yodo::roomNames[m+1])+" "+spec.label,
            juce::NormalisableRange<float>(0.f,100.f,.1f),spec.initial,
            juce::AudioParameterFloatAttributes().withLabel("%")));
    }
    l.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID{"ampReverb",7},
        "Amp Reverb",juce::StringArray{"Original Reverb","Princeton Spring"},0));
    return l;
}

class Processor final : public juce::AudioProcessor {
public:
    Processor(): AudioProcessor(BusesProperties().withInput("Input",juce::AudioChannelSet::stereo(),true)
                          .withOutput("Output",juce::AudioChannelSet::stereo(),true)),
                 state(*this,nullptr,"YodoVoxAC10",makeLayout()) {
        for(std::size_t i=0;i<knobs.size();++i)values[i]=state.getRawParameterValue(knobs[i].id);
        woodSelect=state.getRawParameterValue("woodSelect");
        woodMix=state.getRawParameterValue("woodMix");
        woodReso=state.getRawParameterValue("woodReso");
        ampReverb=state.getRawParameterValue("ampReverb");
        reverbAfter=state.getRawParameterValue("reverbAfter");
        irLevel=state.getRawParameterValue("irLevel");
        tight=state.getRawParameterValue("tight");
        cabinet=state.getRawParameterValue("cabinet");
        roomAlgorithm=state.getRawParameterValue("roomAlgorithm");
        for(int m=0;m<3;++m) for(int i=0;i<yodo::roomCounts[m];++i)
            roomValues[m][i]=state.getRawParameterValue(yodo::roomParameters[m][i].id);
        setLatencySamples(yodo::AmpEngine::latencySamples);
    }
    const String getName() const override { return "YodoVoxAC10"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 30.; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const String getProgramName(int) override { return {}; }
    void changeProgramName(int,const String&) override {}
    bool hasEditor() const override { return true; }
    juce::AudioProcessorEditor* createEditor() override;
    bool isBusesLayoutSupported(const BusesLayout& l) const override {
        const auto in=l.getMainInputChannelSet(),out=l.getMainOutputChannelSet();
        return (in==juce::AudioChannelSet::mono() && (out==in || out==juce::AudioChannelSet::stereo()))
              || (in==juce::AudioChannelSet::stereo() && out==in);
    }
    yodo::Controls controls() const noexcept {
        return {values[0]->load(),values[1]->load(),values[2]->load(),values[3]->load(),
                values[4]->load(),values[5]->load(),values[6]->load(),cabinet->load()>.5f,tight->load()>.5f,reverbAfter->load()>.5f,irLevel->load(),ampReverb->load()>.5f};
    }
    yodo::RoomSettings roomSettings() const noexcept {
        yodo::RoomSettings s;
        s.selected=static_cast<int>(roomAlgorithm->load());
        s.woodSelect=static_cast<int>(woodSelect->load());
        s.woodMix=woodMix->load()/100.;
        s.woodReso=woodReso->load()/100.;
        for(int m=0;m<3;++m) for(int i=0;i<yodo::roomCounts[m];++i)
            s.params[m][i]=roomValues[m][i]->load()/100.f;
        return s;
    }
    void prepareToPlay(double rate,int) override {
        tuner.prepare(rate);
        amp.prepare(rate,controls());
        ir.prepare(rate,getTotalNumOutputChannels());
        rooms.prepare(rate,roomSettings());
        inputPeak.store(0);outputPeak.store(0);
    }
    void releaseResources() override {}
    void processBlock(juce::AudioBuffer<float>& buffer,juce::MidiBuffer& midi) override {
        juce::ScopedNoDenormals noDenormals;
        midi.clear();
        const int in=getTotalNumInputChannels(),out=getTotalNumOutputChannels(),n=buffer.getNumSamples();
        if(n==0||in==0||out==0)return;
        for(int ch=in;ch<out;++ch)buffer.clear(ch,0,n);
        float peak=0.f;
        for(int ch=0;ch<in;++ch)peak=std::max(peak,buffer.getMagnitude(ch,0,n));
        inputPeak.store(peak,std::memory_order_relaxed);
        tuner.capture(buffer.getReadPointer(0),in>1?buffer.getReadPointer(1):nullptr,n);
        amp.setControls(controls());
        amp.processWithCabinet(buffer.getArrayOfWritePointers(),out,in,n,
            [this](float** audio,int count,int size,float* mix){ ir.process(audio,count,size,mix); });
        rooms.process(buffer.getWritePointer(0),out>1?buffer.getWritePointer(1):nullptr,n,roomSettings());
        peak=0.f;
        for(int ch=0;ch<out;++ch)peak=std::max(peak,buffer.getMagnitude(ch,0,n));
        outputPeak.store(peak,std::memory_order_relaxed);
    }
    void getStateInformation(juce::MemoryBlock& b) override {
        auto tree=state.copyState();
        tree.setProperty("gainTaperVersion",2,nullptr);
        ir.save(tree);
        if(auto xml=tree.createXml())copyXmlToBinary(*xml,b);
    }
    void setStateInformation(const void* data,int size) override {
        if(auto xml=getXmlFromBinary(data,size))
            if(xml->hasTagName(state.state.getType())) {
                auto tree=juce::ValueTree::fromXml(*xml);
                ir.restore(tree);
                for(auto key:{"irAudio","irName","irSelected","irPath"}) tree.removeProperty(key,nullptr);
                if(!tree.getChildWithProperty("id","irLevel").isValid()) {
                    // Sessions saved before v0.9 always used unity IR level.
                    juce::ValueTree level("PARAM");
                    level.setProperty("id","irLevel",nullptr);
                    level.setProperty("value",0.f,nullptr);
                    tree.appendChild(level,nullptr);
                }
                // Missing parameters in older sessions must restore their
                // original WoodenChest algorithm and new room defaults.
                auto ensureRoomParam=[&tree](const char* id,float value) {
                    if(tree.getChildWithProperty("id",id).isValid())return;
                    juce::ValueTree param("PARAM");
                    param.setProperty("id",id,nullptr);
                    param.setProperty("value",value,nullptr);
                    tree.appendChild(param,nullptr);
                };
                ensureRoomParam("roomAlgorithm",0.f);
                ensureRoomParam("ampReverb",0.f);
                for(int m=0;m<3;++m) for(int i=0;i<yodo::roomCounts[m];++i) {
                    const auto& spec=yodo::roomParameters[m][i];
                    ensureRoomParam(spec.id,spec.initial);
                }
                // APVTS stores denormalised values. Translate pre-v0.10
                // states once; new saves are explicitly marked above.
                if(int(tree.getProperty("gainTaperVersion",1))<2) {
                    auto gain=tree.getChildWithProperty("id","gain");
                    if(gain.isValid() && gain.hasProperty("value"))
                        gain.setProperty("value",yodo::gainDialFromLegacy(float(gain["value"])),nullptr);
                }
                tree.setProperty("gainTaperVersion",2,nullptr);
                state.replaceState(tree);
            }
    }
    void applyPreset(const yodo::Preset& p) {
        const auto& c=p.controls;
        std::array<float,7> vs{c.input,c.gain,c.bass,c.treble,c.master,c.reverb,c.output};
        for(std::size_t i=0;i<knobs.size();++i) {
            if(auto* param=state.getParameter(knobs[i].id)) {
                param->beginChangeGesture();param->setValueNotifyingHost(param->convertTo0to1(vs[i]));param->endChangeGesture();
            }
        }
        if(auto* param=state.getParameter("tight")) {
            param->beginChangeGesture();param->setValueNotifyingHost(c.tight?1.f:0.f);param->endChangeGesture();
        }
        if(auto* param=state.getParameter("cabinet")) {
            param->beginChangeGesture();param->setValueNotifyingHost(c.cabinet?1.f:0.f);param->endChangeGesture();
        }
    }
    yodo::GuitarTuner tuner;
    CabinetIR ir;
    AudioProcessorValueTreeState state;
    std::atomic<float> inputPeak{0},outputPeak{0};
private:
    yodo::AmpEngine amp;
    yodo::RoomBank rooms;
    std::atomic<float>* roomAlgorithm{};
    std::array<std::array<std::atomic<float>*,6>,3> roomValues{};
    std::atomic<float> *woodSelect{}, *woodMix{}, *woodReso{};
    std::array<std::atomic<float>*,7> values{};
    std::atomic<float>* cabinet{};
    std::atomic<float>* tight{};
    std::atomic<float>* reverbAfter{}, *ampReverb{};
    std::atomic<float>* irLevel{};
};

constexpr auto bg=0xff171b1b;
constexpr auto panel=0xff222a29;
constexpr auto pale=0xffeee5cf;
constexpr auto accent=0xffdba968;
constexpr auto muted=0xffa4ada5;
constexpr auto teal=0xff79bfb0;

class DialLook final : public juce::LookAndFeel_V4 {
public:
    DialLook() {
        setColour(juce::Slider::textBoxTextColourId,Colour(pale));
        setColour(juce::Slider::textBoxBackgroundColourId,Colour(bg));
        setColour(juce::Slider::textBoxOutlineColourId,Colour(0xff49534c));
        setColour(juce::ComboBox::backgroundColourId,Colour(bg));
        setColour(juce::ComboBox::outlineColourId,Colour(0xff69766c));
        setColour(juce::ComboBox::textColourId,Colour(pale));
        setColour(juce::ComboBox::arrowColourId,Colour(accent));
        setColour(juce::PopupMenu::backgroundColourId,Colour(bg));
        setColour(juce::PopupMenu::textColourId,Colour(pale));
        setColour(juce::PopupMenu::highlightedBackgroundColourId,Colour(0xff45564f));
        setColour(juce::ToggleButton::textColourId,Colour(pale));
        setColour(juce::ToggleButton::tickColourId,Colour(teal));
        setColour(juce::ToggleButton::tickDisabledColourId,Colour(muted));
    }
    void drawRotarySlider(juce::Graphics& g,int x,int y,int w,int h,float pos,float start,float end,juce::Slider& slider) override {
        const bool compact=slider.getComponentID()=="irLevel";
        const float scale=compact?std::min(w,h)/90.f:1.f;
        const float r=std::min(w,h)*(compact?.34f:.42f), cx=x+w*.5f, cy=y+h*.5f, angle=start+pos*(end-start);
        auto arc=[&](float a,float b,float radius,Colour c,float thickness) {
            if(b<=a)return;
            juce::Path p;p.addCentredArc(cx,cy,radius,radius,0.f,a,b,true);
            g.setColour(c);g.strokePath(p,juce::PathStrokeType(thickness,juce::PathStrokeType::curved,juce::PathStrokeType::rounded));
        };
        arc(start,end,r+5.f*scale,Colour(0xff56635a),3.f*scale);
        arc(start,angle,r+5.f*scale,Colour(accent),3.f*scale);
        for(int i=0;i<=10;++i) {
            float a=start+(end-start)*i/10.f;
            const float s=std::sin(a),c=-std::cos(a);
            g.setColour(Colour(0xff778175));
            g.drawLine(cx+s*(r+10*scale),cy+c*(r+10*scale),cx+s*(r+13*scale),cy+c*(r+13*scale),(i%5==0?1.6f:.8f)*scale);
        }
        g.setColour(Colour(0xff0a100f)); g.fillEllipse(cx-r+1,cy-r+3,r*2,r*2);
        g.setGradientFill(juce::ColourGradient(Colour(0xff626c60),cx,cy-r,Colour(0xff252c28),cx,cy+r,false));
        g.fillEllipse(cx-r,cy-r,2*r,2*r);
        g.setColour(Colour(0xff9a9e85));g.drawEllipse(cx-r,cy-r,r*2,r*2,1.2f);
        g.setColour(Colour(0xff333c35));g.drawEllipse(cx-r+4,cy-r+4,r*2-8,r*2-8,1.1f);
        g.setColour(Colour(pale));
        g.drawLine(cx+std::sin(angle)*r*.35f,cy-std::cos(angle)*r*.35f,
                   cx+std::sin(angle)*r*.76f,cy-std::cos(angle)*r*.76f,3.8f*scale);
    }
};

// A two-position mechanical-style tumbler; the existing bool remains the
// source of truth for automation and session recall (false=left, true=right).
class RouteSwitch final : public juce::Button {
public:
    RouteSwitch():juce::Button("Reverb routing") {
        setClickingTogglesState(true);
        setTooltip("Reverb routing: left = before cabinet, right = after cabinet");
    }
    void paintButton(juce::Graphics& g,bool hovered,bool pressed) override {
        const bool after=getToggleState();
        const auto bounds=getLocalBounds().toFloat();
        const float cx=bounds.getCentreX(),cy=bounds.getCentreY();
        g.setFont(juce::FontOptions(10.5f,juce::Font::bold));
        g.setColour(Colour(after?muted:accent));
        g.drawText("BEFORE",bounds.withRight(cx-22.f),juce::Justification::centred);
        g.setColour(Colour(after?accent:muted));
        g.drawText("AFTER",bounds.withLeft(cx+22.f),juce::Justification::centred);
        juce::Rectangle<float> housing(cx-20.f,cy-9.f,40.f,18.f);
        g.setColour(Colour(0xff0a100f));g.fillRoundedRectangle(housing,8.f);
        g.setColour(Colour(hovered||hasKeyboardFocus(true)?accent:0xff68756a));
        g.drawRoundedRectangle(housing,8.f,1.f);
        g.setColour(Colour(0xff737d71));g.fillEllipse(cx-6.f,cy-6.f,12.f,12.f);
        const float end=cx+(after?13.f:-13.f);
        g.setColour(Colour(0xff0a100f));
        g.drawLine(cx,cy+1.f,end,cy+1.f,8.f);
        g.setColour(Colour(pressed?0xffa4ada5:0xffd5d9c8));
        g.drawLine(cx,cy-1.f,end,cy-1.f,6.f);
        g.setColour(Colour(pale));g.fillEllipse(end-4.f,cy-5.f,8.f,8.f);
    }
};

class Editor final : public juce::AudioProcessorEditor, public juce::FileDragAndDropTarget, private juce::Timer {
public:
    explicit Editor(Processor& p):AudioProcessorEditor(p),proc(p) {
        setLookAndFeel(&look);
        for(std::size_t i=0;i<knobs.size();++i) {
            auto& s=dials[i];
            s.setName(knobs[i].name);
            s.setComponentID(knobs[i].id);
            s.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
            s.setRotaryParameters(juce::MathConstants<float>::pi*1.25f,juce::MathConstants<float>::pi*2.75f,true);
            s.setTextBoxStyle(juce::Slider::TextBoxBelow,false,78,25);
            s.setTextValueSuffix(knobs[i].suffix);
            s.setNumDecimalPlacesToDisplay(1);
            s.setDoubleClickReturnValue(true,knobs[i].initial);
            addAndMakeVisible(s);
            dialAttachments[i]=std::make_unique<AudioProcessorValueTreeState::SliderAttachment>(proc.state,knobs[i].id,s);
            // The attachment copies the host-oriented skew. Deliberately
            // restore a linear physical arc, while the attachment continues
            // to send the compatible host-normalised automation values.
            if(String(knobs[i].id)=="gain")
                s.setNormalisableRange(juce::NormalisableRange<double>(0.,10.,.01));
        }
        preset.setComponentID("preset");
        addAndMakeVisible(preset);
        preset.setTextWhenNothingSelected("Choose a factory tone");
        for(std::size_t i=0;i<yodo::presets.size();++i)preset.addItem(yodo::presets[i].name,static_cast<int>(i)+1);
        preset.onChange=[this]{
            const int index=preset.getSelectedId()-1;
            if(index>=0&&index<static_cast<int>(yodo::presets.size())) {
                proc.applyPreset(yodo::presets[static_cast<std::size_t>(index)]);
                // A preset is an action, not an always-accurate label after edits.
                preset.setSelectedId(0,juce::dontSendNotification);
            }
        };
        addAndMakeVisible(route);
        ampMenu.setComponentID("ampReverb");
        ampMenu.addItemList(proc.state.getParameter("ampReverb")->getAllValueStrings(),1);
        ampMenu.setTooltip("Amp reverb model. Use Reverb for level and Before / After for cabinet routing.");
        addAndMakeVisible(ampMenu);
        ampAttachment=std::make_unique<AudioProcessorValueTreeState::ComboBoxAttachment>(proc.state,"ampReverb",ampMenu);
        route.setComponentID("reverbAfter");
        routeAttachment=std::make_unique<AudioProcessorValueTreeState::ButtonAttachment>(proc.state,"reverbAfter",route);
        addAndMakeVisible(tight);
        tight.setButtonText("Tight edge");
        tightAttachment=std::make_unique<AudioProcessorValueTreeState::ButtonAttachment>(proc.state,"tight",tight);
        addAndMakeVisible(cabinet);
        cabinet.setButtonText("Cabinet");
        cabAttachment=std::make_unique<AudioProcessorValueTreeState::ButtonAttachment>(proc.state,"cabinet",cabinet);
        constexpr std::array ids{"woodSelect","woodReso","woodMix"};
        for(size_t i=0;i<wood.size();++i) {
            auto& dial=wood[i];
            dial.setName(ids[i]);
            dial.setComponentID(ids[i]);
            dial.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
            dial.setTextBoxStyle(juce::Slider::TextBoxBelow,false,78,22);
            if(i) dial.setTextValueSuffix(" %");
            addAndMakeVisible(dial);
            woodAttachments[i]=std::make_unique<AudioProcessorValueTreeState::SliderAttachment>(proc.state,ids[i],dial);
        }
        roomMenu.setComponentID("roomAlgorithm");
        roomMenu.setTooltip("Select the post-amp Airwindows reverb");
        for(int i=0;i<static_cast<int>(yodo::roomNames.size());++i)
            roomMenu.addItem(yodo::roomNames[i],i+1);
        addAndMakeVisible(roomMenu);
        for(int m=0;m<3;++m) for(int i=0;i<yodo::roomCounts[m];++i) {
            const auto& spec=yodo::roomParameters[m][i];
            auto& dial=roomDials[m][i];
            dial.setName(spec.label);
            dial.setComponentID(spec.id);
            dial.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
            dial.setRotaryParameters(juce::MathConstants<float>::pi*1.25f,juce::MathConstants<float>::pi*2.75f,true);
            dial.setTextBoxStyle(juce::Slider::TextBoxBelow,false,78,22);
            dial.setNumDecimalPlacesToDisplay(1);
            dial.setTextValueSuffix(" %");
            dial.setDoubleClickReturnValue(true,spec.initial);
            addChildComponent(dial);
            roomAttachments[m][i]=std::make_unique<AudioProcessorValueTreeState::SliderAttachment>(proc.state,spec.id,dial);
        }
        roomMenuAttachment=std::make_unique<AudioProcessorValueTreeState::ComboBoxAttachment>(proc.state,"roomAlgorithm",roomMenu);
        roomMenu.onChange=[this]{refreshRoomControls();};
        refreshRoomControls();
        addAndMakeVisible(source);
        addAndMakeVisible(loadIR);
        irLevel.setName("IR Level");
        irLevel.setComponentID("irLevel");
        irLevel.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
        irLevel.setTextBoxStyle(juce::Slider::TextBoxRight,false,57,20);
        irLevel.setRotaryParameters(juce::MathConstants<float>::pi*1.25f,juce::MathConstants<float>::pi*2.75f,true);
        irLevel.setTextValueSuffix(" dB");
        irLevel.setNumDecimalPlacesToDisplay(1);
        irLevel.setDoubleClickReturnValue(true,0.f);
        irLevel.setTooltip("Loaded IR level only: -18 to +6 dB. Double-click for unity.");
        addAndMakeVisible(irLevel);
        irLevelAttachment=std::make_unique<AudioProcessorValueTreeState::SliderAttachment>(proc.state,"irLevel",irLevel);
        addAndMakeVisible(previousIR);addAndMakeVisible(nextIR);
        previousIR.setComponentID("previousIR");nextIR.setComponentID("nextIR");
        previousIR.onClick=[this]{browse(-1);};
        nextIR.onClick=[this]{browse(1);};
        source.setComponentID("cabSource");
        source.onChange=[this] {
            proc.ir.select(source.getSelectedId()==2);
            refreshCabinet();
            enableCabinet();
            proc.updateHostDisplay(juce::AudioProcessorListener::ChangeDetails().withNonParameterStateChanged(true));
        };
        loadIR.onClick=[this] {
            chooser=std::make_unique<juce::FileChooser>("Choose a cabinet impulse response",juce::File{},"*.wav;*.aif;*.aiff;*.flac");
            chooser->launchAsync(juce::FileBrowserComponent::openMode|juce::FileBrowserComponent::canSelectFiles,
                [safe=juce::Component::SafePointer<Editor>(this)](const juce::FileChooser& dialog) {
                    if(safe && dialog.getResult()!=juce::File{}) safe->loadFile(dialog.getResult());
                });
        };
        refreshCabinet();
        addAndMakeVisible(tune);
        tune.setComponentID("tuner");
        tune.setClickingTogglesState(true);
        tune.setColour(juce::TextButton::buttonOnColourId,Colour(teal));
        tune.setColour(juce::TextButton::textColourOnId,Colour(bg));
        tune.onClick=[this] {
            proc.tuner.enabled.store(tune.getToggleState());
            lastFrame=proc.tuner.position();pitch=0.;idleTicks=0;
            repaint(240,26,276,60);
        };
        tune.setToggleState(true,juce::dontSendNotification);
        proc.tuner.enabled.store(true);
        setSize(820,660);startTimerHz(30);
    }
    bool isInterestedInFileDrag(const juce::StringArray& files) override {
        return files.size()==1 && juce::File(files[0]).hasFileExtension("wav;aif;aiff;flac");
    }
    void filesDropped(const juce::StringArray& files,int,int) override {
        if(isInterestedInFileDrag(files)) loadFile(juce::File(files[0]));
    }
    ~Editor() override { stopTimer();proc.tuner.enabled.store(false);setLookAndFeel(nullptr); }
    void resized() override {
        ampMenu.setBounds(365,252,190,26);
        route.setBounds(563,253,129,24);
        source.setBounds(144,297,260,32);
        previousIR.setBounds(412,297,79,32);nextIR.setBounds(497,297,61,32);
        loadIR.setBounds(564,297,111,32);
        irLevel.setBounds(684,300,103,43);
        tune.setBounds(248,40,59,25);
        preset.setBounds(535,29,253,34);
        const int left=28, step=109;
        for(std::size_t i=0;i<knobs.size();++i)dials[i].setBounds(left+static_cast<int>(i)*step,133,109,117);
        roomMenu.setBounds(240,459,241,28);
        for(int i=0;i<3;++i)wood[i].setBounds(roomDialX(i,3),514,116,100);
        for(int m=0;m<3;++m) for(int i=0;i<yodo::roomCounts[m];++i)
            roomDials[m][i].setBounds(roomDialX(i,yodo::roomCounts[m]),514,116,100);
        tight.setBounds(644,348,144,26);
        cabinet.setBounds(644,374,144,26);
    }
    void paint(juce::Graphics& g) override {
        g.fillAll(Colour(bg));
        g.setColour(Colour(0xff303b35));g.fillRoundedRectangle(15,14,790,631,12);
        g.setColour(Colour(panel));g.fillRoundedRectangle(17,16,786,627,11);
        g.setColour(Colour(teal));g.fillRoundedRectangle(32,26,4,43,2);
        g.setColour(Colour(pale));g.setFont(juce::FontOptions(32.f,juce::Font::bold));g.drawText("Yodo AC10",46,22,360,40,juce::Justification::centredLeft);
        g.setColour(Colour(muted));g.setFont(juce::FontOptions(12.5f));g.drawText("TEN-WATT BRITISH VOICING",47,62,400,19,juce::Justification::centredLeft);
        drawTuner(g);
        g.setColour(Colour(0xff121917));g.fillRoundedRectangle(30,99,760,185,8);
        g.setColour(Colour(0xff68756a));g.drawRoundedRectangle(30,99,760,185,8,1);
        for(std::size_t i=0;i<knobs.size();++i) {
            g.setColour(Colour(i==1?accent:pale));g.setFont(juce::FontOptions(13.f,juce::Font::bold));
            g.drawText(knobs[i].name,28+static_cast<int>(i)*109,111,109,20,juce::Justification::centred);
        }
        g.setColour(Colour(teal));g.setFont(juce::FontOptions(13.f,juce::Font::bold));
        g.drawText("CABINET IR",48,297,115,32,juce::Justification::centredLeft);
        g.setColour(Colour(irLevel.isEnabled()?pale:muted));
        g.setFont(juce::FontOptions(11.f,juce::Font::bold));
        g.drawText("IR LEVEL",684,286,103,15,juce::Justification::centred);
        g.addTransform(juce::AffineTransform::translation(0.f,74.f));
        g.setColour(Colour(0xff121917));g.fillRoundedRectangle(30,376,760,172,8);
        g.setColour(Colour(teal));g.setFont(juce::FontOptions(13.f,juce::Font::bold));
        g.drawText("AIRWINDOWS REVERB",49,386,185,26,juce::Justification::centredLeft);
        g.setColour(Colour(muted));g.setFont(juce::FontOptions(12.5f));
        g.drawText("Post-amp / cabinet",500,386,265,26,juce::Justification::centredRight);
        constexpr std::array labels{"SELECT","RESONANCE","MIX"};
        const int count=visibleRoom>0?yodo::roomCounts[visibleRoom-1]:3;
        g.setFont(juce::FontOptions(13.f,juce::Font::bold));
        for(int i=0;i<count;++i) {
            g.setColour(Colour(i==count-1?accent:pale));
            auto label=visibleRoom>0?String(yodo::roomParameters[visibleRoom-1][i].label).toUpperCase():String(labels[i]);
            g.drawText(label,roomDialX(i,count),419,116,20,juce::Justification::centred);
        }
        meter(g,45,290,"IN",shownIn);meter(g,45,330,"OUT",shownOut);
        g.setColour(Colour(0xff405048));g.drawVerticalLine(616,284.f,369.f);
        g.setColour(Colour(muted));g.setFont(juce::FontOptions(12.f));g.drawText("4x oversampling",650,324,140,21,juce::Justification::centredLeft);
        g.drawText("DSP prototype  v0.12",650,348,140,21,juce::Justification::centredLeft);
        g.setColour(Colour(0xff101613));g.fillRoundedRectangle(30,556,760,5,2);
        g.setColour(Colour(accent));g.fillRoundedRectangle(30,556,134,5,2);
    }
private:
    static int roomDialX(int i,int count) {return (820-count*122)/2+i*122+3;}
    void refreshRoomControls() {
        const int selected=juce::jlimit(0,3,roomMenu.getSelectedId()-1);
        if(visibleRoom==selected)return;
        visibleRoom=selected;
        for(auto& dial:wood)dial.setVisible(selected==0);
        for(int m=0;m<3;++m) for(int i=0;i<yodo::roomCounts[m];++i)
            roomDials[m][i].setVisible(selected==m+1);
        repaint(30,450,760,172);
    }
    void enableCabinet() {
        if(auto* param=proc.state.getParameter("cabinet");param && param->getValue()<.5f) {
            param->beginChangeGesture();param->setValueNotifyingHost(1.f);param->endChangeGesture();
        }
    }
    void refreshCabinet() {
        bool use=false,canBrowse=false;
        const auto label=proc.ir.status(use,canBrowse);
        previousIR.setEnabled(canBrowse);nextIR.setEnabled(canBrowse);
        source.setTooltip(label);
        if(label!=lastIR || source.getNumItems()==0) {
            lastIR=label;
            source.clear(juce::dontSendNotification);
            source.addItem("Built-in cabinet",1);
            if(label.isNotEmpty()) source.addItem(label,2);
        }
        source.setSelectedId(use?2:1,juce::dontSendNotification);
        const bool wasEnabled=irLevel.isEnabled();
        irLevel.setEnabled(use);
        if(wasEnabled!=use) repaint(684,286,103,15);
    }
    void browse(int direction) {
        if(proc.ir.stepFile(direction)) { cabinetChanged(); return; }
        juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::InfoIcon,"No other cabinet found",
            "Use Load IR to choose a file in a folder with more compatible impulses. Your current cabinet is unchanged.");
    }
    void loadFile(const juce::File& file) {
        if(!proc.ir.load(file)) {
            juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon,"Cannot load cabinet",
                "Choose a non-silent mono or stereo WAV, AIFF or FLAC up to 2 seconds and 8 MB. Your current cabinet is unchanged.");
            return;
        }
        cabinetChanged();
    }
    void cabinetChanged() {
        refreshCabinet();enableCabinet();
        proc.updateHostDisplay(juce::AudioProcessorListener::ChangeDetails().withNonParameterStateChanged(true));
    }
    void drawTuner(juce::Graphics& g) {
        if(!tune.getToggleState()) return;
        g.setColour(Colour(0xff121917));g.fillRoundedRectangle(315,26,201,56,7);
        g.setColour(Colour(muted));g.setFont(juce::FontOptions(11.f));
        g.drawText("A 440",326,58,50,16,juce::Justification::centredLeft);
        const double note=pitch>0?69.+12.*std::log2(pitch/440.):0.;
        const int midi=juce::roundToInt(note),cents=juce::roundToInt((note-midi)*100.);
        constexpr std::array names{"C","C#","D","D#","E","F","F#","G","G#","A","A#","B"};
        g.setFont(juce::FontOptions(21.f,juce::Font::bold));g.setColour(Colour(pale));
        g.drawText(pitch>0?String(names[static_cast<size_t>(midi%12)])+String(midi/12-1):String("--"),
                   325,31,53,25,juce::Justification::centredLeft);
        const auto colour=Colour(std::abs(cents)<=3?teal:accent);
        g.setFont(juce::FontOptions(12.f));g.setColour(pitch>0?colour:Colour(muted));
        g.drawText(pitch>0?(cents>0?String("+"):String())+String(cents)+" cents":String("Play one string"),
                   378,32,126,18,juce::Justification::centred);
        for(int i=-5;i<=5;++i) {
            g.setColour(Colour(i==0?teal:0xff68756a));
            g.drawVerticalLine(441+i*11,i==0?52.f:56.f,68.f);
        }
        if(pitch>0) {g.setColour(colour);g.fillRoundedRectangle(439.f+1.1f*cents,51.f,5.f,20.f,2.f);}
    }
    void timerCallback() override {
        if(tune.getToggleState()) {
            const auto frame=proc.tuner.position();
            if(frame!=lastFrame) {
                lastFrame=frame;idleTicks=0;
                pitch=proc.tuner.frequency();
            } else if(++idleTicks>=6) pitch=0.;
            repaint(315,26,201,56);
        }
        shownIn=std::max(proc.inputPeak.exchange(0.f),shownIn*.84f);
        shownOut=std::max(proc.outputPeak.exchange(0.f),shownOut*.84f);
        refreshCabinet();
        refreshRoomControls();
        repaint(30,352,580,89);
    }
    static void meter(juce::Graphics& g,int x,int y,const char* name,float peak) {
        constexpr int width=454;
        const float db=juce::Decibels::gainToDecibels(peak,-60.f);
        const float frac=juce::jlimit(0.f,1.f,(db+60.f)/60.f);
        g.setFont(juce::FontOptions(12.f,juce::Font::bold));g.setColour(Colour(pale));g.drawText(name,x,y,40,17,juce::Justification::centredLeft);
        g.setColour(Colour(0xff131b17));g.fillRoundedRectangle(static_cast<float>(x+43),static_cast<float>(y+2),static_cast<float>(width),13,3);
        for(int i=0;i<48;++i) {
            bool lit=(i+1)/48.f<=frac;
            g.setColour(lit?Colour(i>44?0xffde715a:i>39?accent:teal):Colour(0xff36453e));
            g.fillRoundedRectangle(static_cast<float>(x+45+i*9.4f),static_cast<float>(y+4),7.4f,9,1);
        }
        g.setColour(Colour(muted));g.setFont(juce::FontOptions(10.5f));
        g.drawText(db<=-60.f?"-inf":String(db,1)+" dB",x+502,y,59,17,juce::Justification::centredRight);
    }
    Processor& proc;
    DialLook look;
    std::array<juce::Slider,7> dials;
    std::array<std::unique_ptr<AudioProcessorValueTreeState::SliderAttachment>,7> dialAttachments;
    std::array<juce::Slider,3> wood;
    std::array<std::unique_ptr<AudioProcessorValueTreeState::SliderAttachment>,3> woodAttachments;
    juce::ComboBox ampMenu,roomMenu;
    std::array<std::array<juce::Slider,6>,3> roomDials;
    std::array<std::array<std::unique_ptr<AudioProcessorValueTreeState::SliderAttachment>,6>,3> roomAttachments;
    std::unique_ptr<AudioProcessorValueTreeState::ComboBoxAttachment> ampAttachment,roomMenuAttachment;
    int visibleRoom=-1;
    juce::ComboBox source;
    juce::TextButton previousIR{"Previous"},nextIR{"Next"};
    juce::TextButton loadIR{"Load IR..."};
    juce::Slider irLevel;
    std::unique_ptr<AudioProcessorValueTreeState::SliderAttachment> irLevelAttachment;
    juce::String lastIR;
    std::unique_ptr<juce::FileChooser> chooser;
    juce::TextButton tune{"Tuner"};
    unsigned lastFrame=0,idleTicks=0;
    double pitch=0.;
    juce::ComboBox preset;
    RouteSwitch route;
    std::unique_ptr<AudioProcessorValueTreeState::ButtonAttachment> routeAttachment;
    juce::ToggleButton cabinet,tight;
    std::unique_ptr<AudioProcessorValueTreeState::ButtonAttachment> cabAttachment,tightAttachment;
    float shownIn=0.f,shownOut=0.f;
};
juce::AudioProcessorEditor* Processor::createEditor(){return new Editor(*this);}
} // namespace

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter(){return new Processor();}

