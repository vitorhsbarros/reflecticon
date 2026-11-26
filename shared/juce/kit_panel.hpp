// kit::PanelView: draws a machine's hardware panel from its kit::PanelLayout (core/panel.hpp) and
// the PanelState the host caches, and plays it: momentary keys (held while the mouse is down;
// shift-click latches a key for chords; computer keys from PanelElement::hotkey, several at once),
// knobs and switches bound to host parameters or panel inputs. Nothing machine-specific here.
#pragma once
#include "kit_processor.hpp"
#include <juce_gui_basics/juce_gui_basics.h>

namespace kit {

class PanelView : public juce::Component, public juce::SettableTooltipClient {
public:
    explicit PanelView(Processor& p);
    ~PanelView() override;

    // Copy the host's cached panel state and repaint what changed (message thread, ~30 Hz).
    void refresh();
    // Release every key this view holds down (mouse, latch or computer key).
    void releaseAll();

    float pxPerMm() const { return getWidth() / std::max(1.0f, layout_.width); }
    juce::Rectangle<float> mm(float x, float y, float w, float h) const {
        const float s = pxPerMm();
        return {x * s, y * s, w * s, h * s};
    }

    void paint(juce::Graphics&) override;
    void resized() override;
    bool keyPressed(const juce::KeyPress&) override;
    bool keyStateChanged(bool isKeyDown) override;
    void focusLost(FocusChangeType) override;
    void visibilityChanged() override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseMove(const juce::MouseEvent&) override;

    // Typing into a readout (PanelLayout::fields): the text box, then the keys pressed for it.
    // Public for tools: type(field, "1.3") runs the keys as Return in the box does.
    void type(int field, const juce::String& text);
    bool typing() const { return run_.field >= 0; }
    // The number a field shows now (NaN when blank or not a number).
    double fieldValue(int field) const;

    // ---- for the child controls ----
    void press(int keyId, bool down);
    bool driverHolds(int keyId) const;
    bool holds(int keyId) const;
    uint8_t ledLevel(int ledId) const;
    Processor& processor() { return proc_; }
    const PanelLayout& layout() const { return layout_; }
    juce::Font legendFont(float capMm, bool printed = true) const;   // printed: the layout's legend weight; else key caps

private:
    void paintDigit(juce::Graphics&, const PanelElement&, uint8_t segs);
    void paintAlpha(juce::Graphics&, const PanelElement&);
    void paintLed(juce::Graphics&, const PanelElement&, uint8_t level);
    void paintDial(juce::Graphics&, const PanelElement&);

    int fieldAt(juce::Point<float> px) const;
    void openTyper(int field);
    void stepTyping();   // one tick (from refresh)

    struct Run {
        int field = -1;
        double target = 0;
        std::vector<int> keys;   // keypad: the keys still to press
        int phase = 0;           // 0 select down, 1 select up, 3 tap down, 4 tap up, 5 wait for the change; 10/11 keypad
        int wait = 0, taps = 0, ticks = 0, since = 0, dir = 0, key = -1;
        double before = 0, prev = 0;
        bool finishing = false;
    } run_;
    std::unique_ptr<juce::TextEditor> typer_;

    Processor& proc_;
    const PanelLayout& layout_;
    PanelState state_;
    std::unique_ptr<juce::LookAndFeel> knobLook_;   // outlives the knobs (declared before them)
    std::vector<std::unique_ptr<juce::Component>> controls_;
    std::vector<juce::Path> art_;                 // per element: a Path element's outline (mm)
    std::vector<bool> ledInKey_;                    // per element: an LED a key cap draws itself
    std::vector<int> down_;                       // key ids this view holds down (each once)
    std::vector<std::pair<int, int>> keyboard_;   // (juce key code, key id) held from the keyboard

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(PanelView)
};

}  // namespace kit
