#include "kit_editor.hpp"

namespace kit {

namespace {
// the rail's Mix knob: a red cap on a fluted black body, as the VT Reverb knobs
class RailKnobLook : public juce::LookAndFeel_V4 {
public:
    void drawRotarySlider(juce::Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, juce::Slider&) override {
        auto r = juce::Rectangle<float>(float(x), float(y), float(w), float(h)).reduced(1.0f);
        const float d = std::min(r.getWidth(), r.getHeight());
        r = r.withSizeKeepingCentre(d, d);
        const auto c = r.getCentre();
        const float ang = a0 + pos * (a1 - a0);
        g.setColour(juce::Colours::black.withAlpha(0.4f));
        g.fillEllipse(r.translated(0.0f, d * 0.04f));
        juce::ColourGradient body(juce::Colour(0xff2a2a2a), c.x, r.getY(), juce::Colour(0xff0c0c0c), c.x, r.getBottom(), false);
        g.setGradientFill(body);
        g.fillEllipse(r);
        auto cap = r.reduced(d * 0.13f);
        const juce::Colour red(0xffbf2a22);
        juce::ColourGradient cg(red.brighter(0.25f), cap.getX(), cap.getY(), red.darker(0.25f), cap.getX(), cap.getBottom(), false);
        g.setGradientFill(cg);
        g.fillEllipse(cap);
        g.setColour(juce::Colour(0xfff4f4f0));
        const float s = std::sin(ang), co = -std::cos(ang);
        g.drawLine(c.x + s * d * 0.08f, c.y + co * d * 0.08f, c.x + s * d * 0.36f, c.y + co * d * 0.36f, std::max(1.5f, d * 0.06f));
    }
};

const juce::Colour kBg{0xff1d1f22}, kText{0xffe6e6e6}, kDim{0xff7a7d82},
    kAccent{0xffd9a441};
constexpr int kW = 560, kRowH = 30, kPad = 16, kNameW = 150, kReadW = 130;
// grouped controls: boxes kBoxW wide, kGap apart; the shared controls in columns as wide below
constexpr int kBoxW = 520, kGap = 16, kBoxHead = 28, kBoxFoot = 8, kBoxNameW = 104, kBoxInset = 10;
constexpr float kPanelPxPerMm = 2.4f;   // the hardware panel's scale (a 19" face is ~1160 px)
}  // namespace

Editor::Editor(Processor& p) : AudioProcessorEditor(p), proc_(p) {
    const auto& info = proc_.info();
    auto& lf = getLookAndFeel();
    lf.setColour(juce::Slider::thumbColourId, kAccent);
    lf.setColour(juce::Slider::trackColourId, kAccent.withAlpha(0.6f));
    lf.setColour(juce::Slider::backgroundColourId, juce::Colour(0xff34373c));
    lf.setColour(juce::ComboBox::backgroundColourId, juce::Colour(0xff2a2d31));
    lf.setColour(juce::ComboBox::outlineColourId, juce::Colour(0xff3c4045));
    lf.setColour(juce::TextButton::buttonColourId, juce::Colour(0xff2a2d31));

    title_.setText(juce::String(info.name).toUpperCase(), juce::dontSendNotification);
    title_.setFont(juce::FontOptions(15.0f));
    title_.setColour(juce::Label::textColourId, kDim);
    title_.setJustificationType(juce::Justification::centredRight);
    addAndMakeVisible(title_);

    // the rail: LOAD FIRMWARE, the PROGRAMS fold, what is loaded
    firmwareButton_.setTooltip("Choose the firmware (ROM) files or their folder, or drop them on the window");
    firmwareButton_.onClick = [this] { chooseRoms(); };
    addAndMakeVisible(firmwareButton_);
    programsButton_.setTooltip("Show or hide the program list");
    programsButton_.onClick = [this] { setProgramsShown(!proc_.programsShown); };
    addAndMakeVisible(programsButton_);
    firmwareInfo_.setColour(juce::Label::textColourId, juce::Colour(0xffb9bcc0));
    firmwareInfo_.setFont(juce::FontOptions(14.0f));
    addAndMakeVisible(firmwareInfo_);
    programs_.onChoose = [this](int i) {
        if (i < 0 || i >= int(presetList_.size())) return;
        proc_.programIndex = i;
        programs_.setCurrent(i);
        proc_.applyPreset(presetList_[size_t(i)]);
    };
    programs_.setCurrent(proc_.programIndex);
    addChildComponent(programs_);
    programsButton_.setOpen(proc_.programsShown);
    programs_.setVisible(proc_.programsShown);


    for (auto& g : info.groups) groups_.push_back(juce::String(g));
    for (auto& prm : info.params) {
        auto r = std::make_unique<Row>();
        if (!prm.group.empty()) {
            const juce::String g(prm.group);
            auto at = std::find(groups_.begin(), groups_.end(), g);
            r->group = int(at - groups_.begin());
            r->pos = prm.group_pos;
            if (at == groups_.end()) groups_.push_back(g);
        }
        r->name.setText(r->group >= 0 && !prm.short_name.empty() ? prm.short_name : prm.name, juce::dontSendNotification);
        r->name.setColour(juce::Label::textColourId, kText);
        r->readout.setColour(juce::Label::textColourId, kAccent);
        r->readout.setJustificationType(juce::Justification::centredRight);
        r->readout.setFont(juce::FontOptions(15.0f, juce::Font::bold));
        addAndMakeVisible(r->name);
        addAndMakeVisible(r->readout);
        if (prm.kind == Param::Choice) {
            r->combo = std::make_unique<juce::ComboBox>();
            for (size_t i = 0; i < prm.choices.size(); i++) r->combo->addItem(prm.choices[i], int(i) + 1);
            r->ca = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(proc_.params, prm.id, *r->combo);
        } else if (prm.kind == Param::Bool && prm.momentary) {
            // on while held, and for at least half a second (a click still does the job)
            r->push = std::make_unique<juce::TextButton>(prm.button.empty() ? prm.name : prm.button);
            auto* param = proc_.params.getParameter(prm.id);
            auto pressedAt = std::make_shared<juce::uint32>(0);
            r->push->onStateChange = [b = r->push.get(), param, pressedAt] {
                const bool down = b->isDown();
                if (down && param->getValue() < 0.5f) {
                    *pressedAt = juce::Time::getMillisecondCounter();
                    param->beginChangeGesture();
                    param->setValueNotifyingHost(1.0f);
                } else if (!down && param->getValue() > 0.5f && *pressedAt) {
                    const auto held = juce::Time::getMillisecondCounter() - *pressedAt;
                    *pressedAt = 0;
                    auto release = [param] {
                        param->setValueNotifyingHost(0.0f);
                        param->endChangeGesture();
                    };
                    if (held >= 500) release();
                    else juce::Timer::callAfterDelay(int(500 - held), release);
                }
            };
        } else if (prm.kind == Param::Bool) {
            r->toggle = std::make_unique<juce::ToggleButton>();
            r->ba = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(proc_.params, prm.id, *r->toggle);
        } else {
            r->slider = std::make_unique<juce::Slider>(juce::Slider::LinearHorizontal, juce::Slider::NoTextBox);
            r->sa = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(proc_.params, prm.id, *r->slider);
        }
        addAndMakeVisible(r->control());
        if (prm.tempo_sync) {
            r->sync = std::make_unique<juce::ComboBox>();
            r->sync->addItemList(Processor::syncChoices(), 1);
            r->syncA = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(proc_.params, Processor::syncId(prm), *r->sync);
            r->sync->setTooltip(prm.unit == "Hz"
                                    ? "Follow the host tempo: one cycle per this note value (T triplet, D dotted), within "
                                      "the control's range. Off: the control sets it."
                                    : "Follow the host tempo: the time is this note value (T triplet, D dotted), within the "
                                      "control's range. Off: the control sets it.");
            addAndMakeVisible(*r->sync);
        }
        r->name.setTooltip(prm.help);
        if (auto* tc = dynamic_cast<juce::SettableTooltipClient*>(r->control())) tc->setTooltip(prm.help);
        rows_.push_back(std::move(r));
    }
    if (!info.own_mix) {   // the kit's wet/dry, after the machine's own controls
        auto r = std::make_unique<Row>();
        r->name.setText("Mix", juce::dontSendNotification);
        r->name.setColour(juce::Label::textColourId, kText);
        r->readout.setColour(juce::Label::textColourId, kAccent);
        r->readout.setJustificationType(juce::Justification::centredRight);
        r->readout.setFont(juce::FontOptions(15.0f, juce::Font::bold));
        r->slider = std::make_unique<juce::Slider>(juce::Slider::LinearHorizontal, juce::Slider::NoTextBox);
        r->sa = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(proc_.params, "mix", *r->slider);
        if (!info.mix_group.empty()) {
            auto at = std::find(groups_.begin(), groups_.end(), juce::String(info.mix_group));
            r->group = int(at - groups_.begin());
            r->pos = 1 << 20;   // last in its box
            if (at == groups_.end()) groups_.push_back(juce::String(info.mix_group));
        }
        const char* help = "Dry signal against the effect, after the machine: 100 % is the effect alone, as the hardware gives it.";
        r->name.setTooltip(help);
        r->slider->setTooltip(help);
        addAndMakeVisible(r->name);
        addAndMakeVisible(r->readout);
        addAndMakeVisible(r->control());
        rows_.push_back(std::move(r));
    }

    presets_.setTextWhenNothingSelected("Presets");
    presets_.setTextWhenNoChoicesAvailable("(load the ROMs first)");
    presets_.onChange = [this] {
        const int id = presets_.getSelectedId();
        presets_.setSelectedId(0, juce::dontSendNotification);
        if (id == kChooseRomsItem) {
            chooseRoms();
            return;
        }
        if (id >= 1 && id <= int(presetList_.size())) proc_.applyPreset(presetList_[size_t(id - 1)]);
    };
    addAndMakeVisible(presets_);
    romsButton_.onClick = [this] { chooseRoms(); };
    addAndMakeVisible(romsButton_);
    status_.setColour(juce::Label::textColourId, kDim);
    status_.setFont(juce::FontOptions(12.0f));
    addAndMakeVisible(status_);

    // ANALOG on the rail: the machine's analog stages on / off (the parameter "analog")
    for (auto& prm : info.params)
        if (prm.id == "analog") hasAnalog_ = true;
    if (hasAnalog_) {
        analogA_ = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(proc_.params, "analog", analogButton_);
        analogButton_.setTooltip("The unit's analog stages (filters, hold, converters) on or off. Off: the digital path alone.");
        addAndMakeVisible(analogButton_);
    }

    // SYNC on the rail: the hardware panel has no place for the Sync menus, so the times the
    // machine names (Info::rail_sync) get theirs here; the easy controls keep theirs on the rows
    if (proc_.hasPanel())
        for (auto& [id, label] : info.rail_sync)
            for (auto& prm : info.params) {
                if (prm.id != id || !prm.tempo_sync) continue;
                auto rs = std::make_unique<RailSync>();
                rs->menu.addItemList(Processor::syncChoices(), 1);
                rs->attach = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(proc_.params, Processor::syncId(prm), rs->menu);
                rs->menu.setTooltip(juce::String::fromUTF8(prm.name.c_str()) +
                                    " follows the host tempo: this note value (T triplet, D dotted). Off: the panel sets it.");
                rs->label.setText(juce::String::fromUTF8(label.c_str()), juce::dontSendNotification);
                rs->label.setFont(juce::FontOptions(15.0f, juce::Font::bold));
                rs->label.setColour(juce::Label::textColourId, juce::Colour(0xffdcdcd8));
                rs->label.setJustificationType(juce::Justification::centredRight);
                rs->label.setTooltip(rs->menu.getTooltip());
                addChildComponent(rs->label);
                addChildComponent(rs->menu);
                railSync_.push_back(std::move(rs));
            }
    if (!railSync_.empty()) {
        railSyncLabel_.setText("SYNC", juce::dontSendNotification);
        railSyncLabel_.setFont(juce::FontOptions(16.0f, juce::Font::bold | juce::Font::italic));
        railSyncLabel_.setColour(juce::Label::textColourId, juce::Colour(0xffdcdcd8));
        railSyncLabel_.setJustificationType(juce::Justification::centredLeft);
        railSyncLabel_.setTooltip("Delay times that follow the host tempo (T triplet, D dotted). Off: the panel sets them.");
        addChildComponent(railSyncLabel_);
    }

    if (!info.own_mix) {   // the Mix knob on the rail
        panelHasMix_ = true;
        railKnobLook_ = std::make_unique<RailKnobLook>();
        mixKnob_.setLookAndFeel(railKnobLook_.get());
        mixKnob_.setRotaryParameters(juce::MathConstants<float>::pi * 1.2f, juce::MathConstants<float>::pi * 2.8f, true);
        mixKnob_.setMouseDragSensitivity(200);
        mixKnobA_ = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(proc_.params, "mix", mixKnob_);
        mixKnob_.setDoubleClickReturnValue(true, 100.0);
        mixKnob_.setTooltip("Dry signal against the effect: fully right is the effect alone, as the hardware gives it. Double-click: 100 % wet.");
        mixLabel_.setText("MIX", juce::dontSendNotification);
        mixLabel_.setFont(juce::FontOptions(16.0f, juce::Font::bold | juce::Font::italic));
        mixLabel_.setColour(juce::Label::textColourId, juce::Colour(0xffdcdcd8));
        mixLabel_.setJustificationType(juce::Justification::centredRight);
        mixValue_.setFont(juce::FontOptions(14.0f, juce::Font::bold));
        mixValue_.setColour(juce::Label::textColourId, kAccent);
        addAndMakeVisible(mixKnob_);
        addAndMakeVisible(mixLabel_);
        addAndMakeVisible(mixValue_);
    }
    if (proc_.hasPanel()) {
        panelView_ = std::make_unique<PanelView>(proc_);
        panelView_->setTooltip(juce::String::fromUTF8(info.panel.notes.c_str()));
        addChildComponent(*panelView_);
        modeButton_.onClick = [this] { setMode(!proc_.hardwareMode()); };
        modeButton_.setTooltip("Switch between the hardware panel (the real keys, displays and LEDs) and the easy controls");
        addAndMakeVisible(modeButton_);
    }
    timerCallback();
    setResizable(true, true);   // scaled as a whole, its proportions kept (layoutSize)
    setMode(proc_.hardwareMode());
    startTimerHz(30);
}

void Editor::setMode(bool hardware) {
    proc_.setHardwareMode(hardware);
    hardware = proc_.hardwareMode();
    modeButton_.setButtonText(hardware ? "Easy controls" : "Hardware panel");
    if (panelView_) {
        panelView_->setVisible(hardware);
        if (!hardware) panelView_->releaseAll();
    }
    for (auto& r : rows_) {
        // the kit's Mix stays under a panel that has no knob for it
        const bool show = !hardware || (r.get() == mixRow() && !panelHasMix_);
        r->name.setVisible(show);
        r->readout.setVisible(show);
        r->control()->setVisible(show);
        if (r->sync) r->sync->setVisible(!hardware);
    }
    railSyncLabel_.setVisible(hardware && !railSync_.empty());
    for (auto& rs : railSync_) {
        rs->label.setVisible(hardware);
        rs->menu.setVisible(hardware);
    }
    layoutSize();
}

// The layout is made at a native size (one per mode) and drawn scaled to the window: the window
// keeps the native proportions, between half and three times the native size.
void Editor::layoutSize() {
    if (proc_.hardwareMode()) {
        const auto& L = proc_.info().panel;
        const int w = int(std::lround(L.width * kPanelPxPerMm)), h = int(std::lround(L.height * kPanelPxPerMm));
        nativeW_ = w + 2 * kPad;
        nativeH_ = kPad + 40 + programsHeight() + 8 + h + (panelHasMix_ ? 0 : 12 + 28) + 8 + 20 + kPad;
    } else {
        const int g = int(groups_.size());
        nativeW_ = g ? 2 * kPad + columns() * kBoxW + (columns() - 1) * kGap : kW;
        nativeH_ = kPad + 40 + programsHeight() + 12 + easyHeight() + 12 + 28 + 8 + 20 + kPad;
    }
    const float scale = std::clamp(proc_.editorScale, 0.5f, 3.0f);
    setResizeLimits(nativeW_ / 2, nativeH_ / 2, nativeW_ * 3, nativeH_ * 3);
    if (auto* c = getConstrainer()) c->setFixedAspectRatio(double(nativeW_) / double(nativeH_));
    setSize(int(std::lround(nativeW_ * scale)), int(std::lround(nativeH_ * scale)));
    resized();
}

std::vector<int> Editor::groupCounts(int& shared) const {
    std::vector<int> n(groups_.size(), 0);
    shared = 0;
    for (auto& r : rows_) r->group >= 0 ? n[size_t(r->group)]++ : shared++;
    return n;
}

// Boxes two to a row (each row as tall as its tallest box), then the shared controls in as many
// columns.
int Editor::easyHeight() const {
    if (groups_.empty()) return int(rows_.size()) * kRowH;
    int shared = 0;
    auto n = groupCounts(shared);
    const int cols = columns();
    int h = 0;
    for (size_t k = 0; k < n.size(); k += size_t(cols)) {
        int most = 0;
        for (size_t j = k; j < std::min(n.size(), k + size_t(cols)); j++) most = std::max(most, n[j]);
        h += (k ? kGap : 0) + kBoxHead + most * kRowH + kBoxFoot;
    }
    if (shared) h += 12 + (shared + cols - 1) / cols * kRowH;
    return h;
}

Editor::~Editor() {
    stopTimer();
    mixKnob_.setLookAndFeel(nullptr);
}

void Editor::paint(juce::Graphics& g) {
    g.fillAll(kBg);
    if (proc_.hardwareMode() || boxes_.empty() || nativeW_ <= 0) return;
    g.addTransform(juce::AffineTransform::scale(float(getWidth()) / float(nativeW_)));   // as the children
    for (size_t i = 0; i < boxes_.size(); i++) {
        auto box = boxes_[i].toFloat();
        g.setColour(juce::Colour(0xff25282c));
        g.fillRoundedRectangle(box, 6.0f);
        g.setColour(juce::Colour(0xff3a3e43));
        g.drawRoundedRectangle(box.reduced(0.5f), 6.0f, 1.0f);
        g.setColour(kText);
        g.setFont(juce::FontOptions(15.0f, juce::Font::bold));
        g.drawText(groups_[i], boxes_[i].withHeight(kBoxHead).reduced(kBoxInset, 0), juce::Justification::centredLeft);
    }
}

void Editor::resized() {
    if (nativeW_ <= 0 || nativeH_ <= 0) return;
    const float scale = float(getWidth()) / float(nativeW_);
    proc_.editorScale = scale;
    layoutNative();
    repaint();   // the boxes
    // The resize corner is placed by JUCE in window coordinates, so it stays unscaled.
    for (auto* c : getChildren())
        if (c != &tooltips_ && c != resizableCorner.get()) c->setTransform(juce::AffineTransform::scale(scale));
}

void Editor::layoutNative() {
    auto b = juce::Rectangle<int>(nativeW_, nativeH_).reduced(kPad);
    auto top = b.removeFromTop(40);
    firmwareButton_.setBounds(top.removeFromLeft(178).reduced(0, 3));
    top.removeFromLeft(10);
    programsButton_.setBounds(top.removeFromLeft(178).reduced(0, 3));
    top.removeFromLeft(16);
    if (panelView_) modeButton_.setBounds(top.removeFromRight(140).reduced(0, 3));
    top.removeFromRight(12);
    if (panelHasMix_) {   // MIX, the knob, its value
        mixValue_.setBounds(top.removeFromRight(86));
        mixKnob_.setBounds(top.removeFromRight(40).withSizeKeepingCentre(40, 40));
        mixLabel_.setBounds(top.removeFromRight(44));
        top.removeFromRight(16);
    }
    if (hasAnalog_) {
        analogButton_.setBounds(top.removeFromRight(124).reduced(0, 3));
        top.removeFromRight(16);
    }
    if (!railSync_.empty() && proc_.hardwareMode()) {   // SYNC  A [1/4]  B [1/8D], in place of the title
        for (auto it = railSync_.rbegin(); it != railSync_.rend(); ++it) {
            (*it)->menu.setBounds(top.removeFromRight(84).reduced(0, 6));
            top.removeFromRight(4);
            (*it)->label.setBounds(top.removeFromRight(22));
            top.removeFromRight(6);
        }
        railSyncLabel_.setBounds(top.removeFromRight(56));
        top.removeFromRight(10);
        title_.setBounds({});
    } else {
        title_.setBounds(top.removeFromRight(200));
    }
    firmwareInfo_.setBounds(top);
    presets_.setVisible(false);     // the program list and LOAD FIRMWARE take its place
    romsButton_.setVisible(false);
    if (proc_.programsShown) {
        b.removeFromTop(10);
        programs_.setBounds(b.removeFromTop(programsHeight() - 10));
    }
    if (proc_.hardwareMode() && panelView_) {
        b.removeFromTop(8);
        const auto& L = proc_.info().panel;
        panelView_->setBounds(b.removeFromTop(int(std::lround(L.height * kPanelPxPerMm))).withWidth(int(std::lround(L.width * kPanelPxPerMm))));
        auto* m = panelHasMix_ ? nullptr : mixRow();
        if (m) b.removeFromTop(12);
        auto bar = m ? b.removeFromTop(28) : juce::Rectangle<int>();
        if (m) {   // the kit's wet/dry, under the panel's left end
            m->name.setBounds(bar.removeFromLeft(48));
            m->control()->setBounds(bar.removeFromLeft(280));
            bar.removeFromLeft(10);
            m->readout.setBounds(bar.removeFromLeft(96));
        }
        b.removeFromTop(8);
        status_.setBounds(b.removeFromTop(20));
        return;
    }
    b.removeFromTop(12);
    auto place = [](Row& r, juce::Rectangle<int> row, int nameW) {
        r.name.setBounds(row.removeFromLeft(nameW));
        r.readout.setBounds(row.removeFromRight(kReadW));
        if (r.sync) r.sync->setBounds(row.removeFromRight(76).reduced(2, 3));
        auto c = row.reduced(6, 3);
        if (r.toggle) c = c.withWidth(40);
        if (r.push) c = c.withWidth(140);
        r.control()->setBounds(c);
    };
    boxes_.clear();
    if (groups_.empty()) {
        for (auto& r : rows_) place(*r, b.removeFromTop(kRowH), kNameW);
    } else {
        const int cols = columns();
        auto rows = b.removeFromTop(easyHeight());
        int nShared = 0;
        auto n = groupCounts(nShared);
        std::vector<Row*> shared;
        for (auto& r : rows_)
            if (r->group < 0) shared.push_back(r.get());
        for (size_t k = 0; k < n.size(); k += size_t(cols)) {
            int most = 0;
            for (size_t j = k; j < std::min(n.size(), k + size_t(cols)); j++) most = std::max(most, n[j]);
            if (k) rows.removeFromTop(kGap);
            auto area = rows.removeFromTop(kBoxHead + most * kRowH + kBoxFoot);
            for (size_t j = k; j < std::min(n.size(), k + size_t(cols)); j++) {
                auto box = area.removeFromLeft(kBoxW);
                area.removeFromLeft(kGap);
                boxes_.push_back(box);
                auto in = box.reduced(kBoxInset, 0);
                in.removeFromTop(kBoxHead);
                std::vector<Row*> members;
                for (auto& r : rows_)
                    if (r->group == int(j)) members.push_back(r.get());
                std::stable_sort(members.begin(), members.end(), [](Row* a, Row* b) { return a->pos < b->pos; });
                for (auto* r : members) place(*r, in.removeFromTop(kRowH), kBoxNameW);
            }
        }
        if (!shared.empty()) {
            rows.removeFromTop(12);
            const int per = (int(shared.size()) + cols - 1) / cols;
            for (int k = 0; k < cols; k++) {
                auto col = rows.removeFromLeft(kBoxW).reduced(kBoxInset, 0);
                rows.removeFromLeft(kGap);
                for (int j = k * per; j < std::min(int(shared.size()), (k + 1) * per); j++)
                    place(*shared[size_t(j)], col.removeFromTop(kRowH), kNameW);
            }
        }
    }
    b.removeFromTop(12);
    b.removeFromTop(28);
    b.removeFromTop(8);
    status_.setBounds(b.removeFromTop(20));
}

void Editor::timerCallback() {
    if (panelView_ && panelView_->isVisible()) panelView_->refresh();
    auto r = proc_.host().readouts();
    const auto& info = proc_.info();
    bool have = proc_.host().has_machine();
    for (size_t i = 0; i < rows_.size(); i++) {
        auto& row = *rows_[i];
        juce::String text;
        bool used = true;
        const juce::String id = i < info.params.size() ? juce::String(info.params[i].id) : juce::String("mix");
        if (have && i < info.params.size() && i < r.param.size()) {
            text = r.param[i];
            used = !text.isEmpty();
        } else if (auto* prm = proc_.params.getParameter(id)) {
            text = prm->getCurrentValueAsText();
        }
        const int sc = row.sync ? proc_.syncChoice(i) : 0;
        if (sc > 0 && used) text = Processor::syncChoices()[sc] + juce::String(juce::CharPointer_UTF8(" \xc2\xb7 ")) + text;
        // a dropdown's readout that only says what the dropdown says ("Room 3", "1 AMBIENCE") is left blank
        if (used && row.combo && row.combo->getText().isNotEmpty() && text.endsWith(row.combo->getText())) text = {};
        row.readout.setText(used ? text : juce::String(juce::CharPointer_UTF8("\xe2\x80\x94")), juce::dontSendNotification);
        row.name.setAlpha(used ? 1.0f : 0.4f);
        row.control()->setAlpha(used && sc == 0 ? 1.0f : 0.4f);   // the tempo sets it
    }
    // only when something needs attention (no ROMs, a ROM problem, the machine's own notes); the
    // ROM set in use is on the ROM button's tooltip
    juce::String st = proc_.statusOk() ? juce::String() : proc_.status();
    if (!r.status.empty()) st += (st.isEmpty() ? "" : "  |  ") + juce::String(r.status);
    status_.setText(st, juce::dontSendNotification);
    {   // "firmware EPROM: v2.20" reads "FIRMWARE   v2.20" (one ROM); a set is shown as the kit names it
        const auto st = proc_.status();
        const bool one = st.indexOfChar(':') >= 0 && st.indexOfChar(':') == st.lastIndexOfChar(':');
        firmwareInfo_.setText(!proc_.statusOk() ? juce::String("NO FIRMWARE: press LOAD FIRMWARE")
                                                : "FIRMWARE   " + (one ? st.fromFirstOccurrenceOf(":", false, false).trim() : st),
                              juce::dontSendNotification);
    }
    if (have && presets_.getNumItems() == 0) refreshPresets();
    if (panelHasMix_)
        if (auto* prm = proc_.params.getParameter("mix")) mixValue_.setText(prm->getCurrentValueAsText(), juce::dontSendNotification);
}

void Editor::setProgramsShown(bool on) {
    proc_.programsShown = on;
    programsButton_.setOpen(on);
    programs_.setVisible(on);
    layoutSize();
}

int Editor::programsHeight() const {
    if (!proc_.programsShown) return 0;
    const int w = nativeW_ > 0 ? nativeW_ - 2 * kPad : 1100;
    return 10 + ProgramGrid::kHead + programs_.rowsFor(w) * ProgramGrid::kRow + 8;
}

// ---- the rail button and the program list ----

void RailButton::paintButton(juce::Graphics& g, bool highlighted, bool down) {
    auto r = getLocalBounds().toFloat().reduced(1.0f);
    g.setColour(juce::Colour(down ? 0xff15171a : highlighted ? 0xff2b2e33 : 0xff202327));
    g.fillRoundedRectangle(r, 5.0f);
    g.setColour(juce::Colour(0xff3c4046));
    g.drawRoundedRectangle(r, 5.0f, 1.5f);
    g.setColour(juce::Colour(0xffdcdcd8));
    auto f = juce::Font(juce::FontOptions(16.0f, juce::Font::bold | juce::Font::italic));
    g.setFont(f);
    auto t = r.reduced(10.0f, 0.0f);
    if (lamp_) {   // the lamp: lit red while on
        const bool on = getToggleState();
        auto a = t.removeFromLeft(14.0f).withSizeKeepingCentre(10.0f, 10.0f);
        const juce::Colour lit(0xffe23a2a);
        if (on) {
            g.setColour(lit.withAlpha(0.35f));
            g.fillEllipse(a.expanded(3.0f));
        }
        g.setColour(on ? lit : juce::Colour(0xff4a2420));
        g.fillEllipse(a);
        g.setColour(juce::Colours::black.withAlpha(0.6f));
        g.drawEllipse(a, 1.0f);
        g.setColour(juce::Colour(on ? 0xffdcdcd8 : 0xff8a8c90));
    }
    if (fold_) {
        auto a = t.removeFromRight(14.0f).withSizeKeepingCentre(12.0f, 8.0f);
        juce::Path p;
        if (open_) p.addTriangle(a.getX(), a.getY(), a.getRight(), a.getY(), a.getCentreX(), a.getBottom());
        else p.addTriangle(a.getX(), a.getBottom(), a.getRight(), a.getBottom(), a.getCentreX(), a.getY());
        g.setColour(juce::Colour(0xff4aa3e0));
        g.fillPath(p);
        g.setColour(juce::Colour(0xffdcdcd8));
    }
    g.drawText(getButtonText(), t, juce::Justification::centred);
}

int ProgramGrid::rowsFor(int width) const {
    const int cols = std::max(1, width / kColW);
    return std::max(1, (int(names_.size()) + cols - 1) / cols);
}

juce::Rectangle<int> ProgramGrid::cell(int i) const {
    const int rows = rowsFor(getWidth()), cols = std::max(1, getWidth() / kColW);
    const int colW = getWidth() / cols;
    return {(i / rows) * colW, kHead + (i % rows) * kRow, colW, kRow};
}

int ProgramGrid::indexAt(juce::Point<int> p) const {
    for (int i = 0; i < int(names_.size()); i++)
        if (cell(i).reduced(2, 1).contains(p)) return i;
    return -1;
}

void ProgramGrid::mouseMove(const juce::MouseEvent& e) { setHover(indexAt(e.getPosition())); }

void ProgramGrid::mouseUp(const juce::MouseEvent& e) {
    const int i = indexAt(e.getPosition());
    if (i >= 0 && onChoose) onChoose(i);
}

void ProgramGrid::paint(juce::Graphics& g) {
    const juce::Colour blue(0xff4aa3e0);
    g.setColour(blue);
    g.setFont(juce::FontOptions(13.0f, juce::Font::bold));
    g.drawText("PROGRAMS", 0, 0, 110, kHead - 6, juce::Justification::centredLeft);
    g.fillRect(118, (kHead - 6) / 2, getWidth() - 118, 2);
    const auto body = juce::Rectangle<int>(0, kHead, getWidth(), getHeight() - kHead);
    g.setColour(juce::Colour(0xff17191c));
    g.fillRect(body);
    g.setColour(juce::Colour(0xff3a3e43));
    g.drawRect(body, 1);
    if (names_.empty()) {
        g.setColour(juce::Colour(0xff7a7d82));
        g.setFont(juce::FontOptions(14.0f));
        g.drawText("Load the firmware to list its programs", body, juce::Justification::centred);
        return;
    }
    const int rows = rowsFor(getWidth()), cols = std::max(1, getWidth() / kColW);
    for (int c = 1; c < cols; c++) g.fillRect(c * (getWidth() / cols), kHead, 1, rows * kRow);
    for (int i = 0; i < int(names_.size()); i++) {
        auto r = cell(i).reduced(3, 2);
        if (i == current_) {
            g.setColour(blue);
            g.fillRect(r);
        } else if (i == hover_) {
            g.setColour(juce::Colour(0xff2b2f34));
            g.fillRect(r);
        }
        // "01 Hall 1": the number in blue, the name in white (the factory names lead with it)
        juce::String num, name = names_[size_t(i)];
        if (name.length() > 2 && juce::CharacterFunctions::isDigit(name[0]) && name.containsChar(' ')) {
            num = name.upToFirstOccurrenceOf(" ", false, false);
            name = name.fromFirstOccurrenceOf(" ", false, false);
        } else {
            num = juce::String(i + 1).paddedLeft('0', 2);
        }
        g.setFont(juce::FontOptions(14.0f, juce::Font::bold));
        g.setColour(i == current_ ? juce::Colour(0xff0d1a26) : blue);
        g.drawText(num, r.withWidth(34).withTrimmedLeft(6), juce::Justification::centredLeft);
        g.setColour(i == current_ ? juce::Colour(0xff0d1a26) : juce::Colour(0xffeeeeea));
        g.drawText(name.toUpperCase(), r.withTrimmedLeft(40), juce::Justification::centredLeft, true);
    }
}

Editor::Row* Editor::mixRow() const {
    return !proc_.info().own_mix && rows_.size() > proc_.info().params.size() ? rows_.back().get() : nullptr;
}

void Editor::refreshPresets() {
    presetList_ = proc_.host().presets();
    presets_.clear(juce::dontSendNotification);
    for (size_t i = 0; i < presetList_.size(); i++) presets_.addItem(presetList_[i].name, int(i) + 1);
    if (!presetList_.empty()) presets_.addSeparator();
    presets_.addItem("Choose other ROMs...", kChooseRomsItem);
    std::vector<juce::String> names;
    for (auto& p : presetList_) names.push_back(juce::String(p.name));
    programs_.setPrograms(std::move(names));
    layoutSize();   // the list's height follows its length
}

void Editor::chooseRoms() {
    chooser_ = std::make_unique<juce::FileChooser>("Choose the ROM files or their folder", juce::File(), "*");
    chooser_->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles |
                              juce::FileBrowserComponent::canSelectDirectories |
                              juce::FileBrowserComponent::canSelectMultipleItems,
                          [this](const juce::FileChooser& fc) {
                              juce::StringArray paths;
                              for (auto& f : fc.getResults()) paths.add(f.getFullPathName());
                              if (!paths.isEmpty()) {
                                  proc_.loadRoms(paths);
                                  presetList_.clear();
                                  presets_.clear(juce::dontSendNotification);
                                  programs_.setPrograms({});
                                  proc_.programIndex = -1;
                                  programs_.setCurrent(-1);
                              }
                          });
}

void Editor::filesDropped(const juce::StringArray& files, int, int) {
    proc_.loadRoms(files);
    presetList_.clear();
    presets_.clear(juce::dontSendNotification);
    programs_.setPrograms({});
    proc_.programIndex = -1;
    programs_.setCurrent(-1);
}

}  // namespace kit
