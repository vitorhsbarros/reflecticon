// kit::Editor: a plain, software-native editor built from the machine's parameter table, the same
// for every machine. One row per parameter (slider, menu or switch) with the machine's own readout
// beside it; the front panel's display as a strip when the machine has one; factory presets; the
// ROM chooser (or drop files on the window) and a status line.
//
// A machine with a hardware panel (Info::panel) gets a toggle between that panel (kit::PanelView,
// photo-faithful, raw keys) and these easy controls; both play the same machine.
#pragma once
#include "kit_panel.hpp"
#include "kit_processor.hpp"
#include <juce_gui_basics/juce_gui_basics.h>

namespace kit {

// A button on the top rail (LOAD FIRMWARE, PROGRAMS): dark, outlined, bold italic capitals. A
// toggle (ANALOG) has a lamp at its left, lit while on.
class RailButton : public juce::Button {
public:
    explicit RailButton(const juce::String& text, bool fold = false, bool lamp = false)
        : juce::Button(text), fold_(fold), lamp_(lamp) {
        if (lamp_) setClickingTogglesState(true);
    }
    void setOpen(bool open) { open_ = open, repaint(); }
    void paintButton(juce::Graphics&, bool highlighted, bool down) override;

private:
    bool fold_ = false, open_ = false, lamp_ = false;
};

// The fold-out program list: every factory program in numbered columns; a click loads it.
class ProgramGrid : public juce::Component {
public:
    std::function<void(int)> onChoose;
    void setPrograms(std::vector<juce::String> names) { names_ = std::move(names), repaint(); }
    void setCurrent(int i) {
        if (i != current_) current_ = i, repaint();
    }
    int rowsFor(int width) const;
    static constexpr int kHead = 28, kRow = 24, kColW = 190;
    void paint(juce::Graphics&) override;
    void mouseMove(const juce::MouseEvent&) override;
    void mouseExit(const juce::MouseEvent&) override { setHover(-1); }
    void mouseUp(const juce::MouseEvent&) override;

private:
    int indexAt(juce::Point<int>) const;
    void setHover(int i) {
        if (i != hover_) hover_ = i, repaint();
    }
    juce::Rectangle<int> cell(int i) const;
    std::vector<juce::String> names_;
    int current_ = -1, hover_ = -1;
};

class Editor : public juce::AudioProcessorEditor, public juce::FileDragAndDropTarget, private juce::Timer {
public:
    explicit Editor(Processor& p);
    ~Editor() override;

    void paint(juce::Graphics&) override;
    void resized() override;
    bool isInterestedInFileDrag(const juce::StringArray&) override { return true; }
    void filesDropped(const juce::StringArray& files, int, int) override;

private:
    void timerCallback() override;
    void refreshPresets();
    void chooseRoms();
    void setMode(bool hardware);
    void layoutSize();
    void layoutNative();
    int easyHeight() const;   // the rows' part of the easy layout
    int columns() const { return std::min(2, int(groups_.size())); }
    std::vector<int> groupCounts(int& shared) const;

    struct Row {
        juce::Label name, readout;
        std::unique_ptr<juce::Slider> slider;
        std::unique_ptr<juce::ComboBox> combo;
        std::unique_ptr<juce::ToggleButton> toggle;
        std::unique_ptr<juce::TextButton> push;   // Param::momentary
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> sa;
        std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> ca;
        std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> ba;
        std::unique_ptr<juce::ComboBox> sync;   // Param::tempo_sync: off or a note value
        std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> syncA;
        int group = -1;   // index in groups_, or -1: the shared controls under the boxes
        int pos = 0;      // order in its box (Param::group_pos)
        juce::Component* control() const {
            return slider ? (juce::Component*)slider.get()
                   : combo ? (juce::Component*)combo.get()
                   : push  ? (juce::Component*)push.get()
                           : toggle.get();
        }
    };

    Processor& proc_;
    juce::Label title_, status_;
    juce::ComboBox presets_;
    juce::TextButton romsButton_{"Choose ROMs..."};
    juce::TextButton modeButton_;
    RailButton firmwareButton_{"LOAD FIRMWARE"}, programsButton_{"PROGRAMS", true};
    RailButton analogButton_{"ANALOG", false, true};   // the machine's "analog" parameter, if it has one
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> analogA_;
    bool hasAnalog_ = false;
    // SYNC on the rail, in hardware mode (Info::rail_sync): a menu per synced time
    struct RailSync {
        juce::Label label;
        juce::ComboBox menu;
        std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> attach;
    };
    juce::Label railSyncLabel_;
    std::vector<std::unique_ptr<RailSync>> railSync_;
    juce::Label firmwareInfo_;
    ProgramGrid programs_;
    void setProgramsShown(bool);
    int programsHeight() const;
    std::unique_ptr<PanelView> panelView_;
    juce::TooltipWindow tooltips_{this, 600};
    std::vector<std::unique_ptr<Row>> rows_;
    // the kit's Mix row (the last row, after the machine's), or null when the unit mixes itself
    Row* mixRow() const;
    std::vector<Preset> presetList_;
    std::unique_ptr<juce::FileChooser> chooser_;
    // the kit's Mix as a red knob on the rail (when the machine does not mix itself)
    std::unique_ptr<juce::LookAndFeel> railKnobLook_;
    juce::Slider mixKnob_{juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::NoTextBox};
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> mixKnobA_;
    juce::Label mixLabel_, mixValue_;
    bool panelHasMix_ = false;                  // the Mix knob is on the rail: no slider under the panel
    bool romsShown_ = true;                     // the ROM button, while the ROMs need attention
    static constexpr int kChooseRomsItem = 100000;   // the presets menu's last item
    std::vector<juce::String> groups_;          // Param::group names, in order
    std::vector<juce::Rectangle<int>> boxes_;   // their boxes, in the native layout
    int nativeW_ = 0, nativeH_ = 0;   // the layout's own size; the window shows it scaled
    uint64_t seenUpdates_ = ~0ull;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(Editor)
};

}  // namespace kit
