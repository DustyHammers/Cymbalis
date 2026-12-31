#include "TuningWindow.h"

#include "Jingles.h"

#include <cmath>

namespace cymbalis::tuning
{

namespace
{
constexpr int kRowHeight = 28;
constexpr int kHeaderHeight = 30;
constexpr int kLayerBarHeight = 36; // the velocity layer bar above the layered band rows
constexpr int kMeterHeight = 96;
constexpr int kTopHeight = 44;
constexpr int kPieceLineHeight = 36; // the piece buttons' own line, where the top bar is too narrow
constexpr int kPieceButtonWidth = 76;
constexpr float kTextSize = 15.0f;

juce::String dbfs (float x)
{
    return x > 1e-6f ? juce::String (20.0 * std::log10 ((double) x), 1) + " dBFS" : juce::String ("-inf dBFS");
}

// One of the window's two parts: articulations, or the whole cymbal. A filled band with a
// bronze rule, the part's name and what its values affect.
class PartHeader final : public juce::Component
{
public:
    PartHeader (const juce::String& n, const juce::String& w, const TuningLookAndFeel& l) : name (n), what (w), laf (l) {}
    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().withTrimmedTop (14);
        g.setColour (ui::palette::popup);
        g.fillRect (r);
        g.setColour (ui::palette::bronze);
        g.fillRect (r.removeFromTop (2));
        r.reduce (10, 0);
        g.setColour (ui::palette::label);
        g.setFont (laf.font (19.0f));
        const int w = (int) laf.font (19.0f).getStringWidthFloat (name) + 16;
        g.drawText (name, r.removeFromLeft (w), juce::Justification::centredLeft);
        g.setColour (ui::palette::bronze);
        g.setFont (laf.font (kTextSize));
        g.drawText (what, r, juce::Justification::centredLeft);
    }
    static constexpr int height = 56;

private:
    juce::String name, what;
    const TuningLookAndFeel& laf;
};

// A section title in the list.
class Header final : public juce::Component
{
public:
    Header (const juce::String& t, const TuningLookAndFeel& l) : text (t), laf (l) {}
    void paint (juce::Graphics& g) override
    {
        g.setColour (ui::palette::divider);
        g.fillRect (0, getHeight() - 1, getWidth(), 1);
        g.setColour (ui::palette::label);
        g.setFont (laf.font (kTextSize));
        g.drawText (text, 8, 0, getWidth() - 16, getHeight(), juce::Justification::bottomLeft);
    }

private:
    juce::String text;
    const TuningLookAndFeel& laf;
};
} // namespace

// =====================================================================================
TuningLookAndFeel::TuningLookAndFeel (const ui::Assets& a, float size) : assets (a), textSize (size)
{
    using namespace ui::palette;
    setColourScheme ({ background, popup, popup, boxOutline, label, bronze, label, bronze, label });
    setColour (juce::ResizableWindow::backgroundColourId, background);
    setColour (juce::DocumentWindow::textColourId, label);
    setColour (juce::Label::textColourId, label);
    setColour (juce::Slider::backgroundColourId, rowOutline);
    setColour (juce::Slider::trackColourId, bronze);
    setColour (juce::Slider::thumbColourId, openOutline);
    setColour (juce::Slider::textBoxTextColourId, label);
    setColour (juce::Slider::textBoxBackgroundColourId, popup);
    setColour (juce::Slider::textBoxOutlineColourId, rowOutline);
    setColour (juce::TextButton::buttonColourId, popup);
    setColour (juce::TextButton::textColourOffId, label);
    setColour (juce::TextButton::textColourOnId, label);
    setColour (juce::ComboBox::outlineColourId, boxOutline);
    setColour (juce::TextEditor::backgroundColourId, popup);
    setColour (juce::TextEditor::textColourId, label);
    setColour (juce::TextEditor::highlightColourId, bronze);
    setColour (juce::TextEditor::outlineColourId, boxOutline);
    setColour (juce::ToggleButton::textColourId, label);
    setColour (juce::ToggleButton::tickColourId, openOutline);
    setColour (juce::ToggleButton::tickDisabledColourId, secondary);
    setColour (juce::ScrollBar::thumbColourId, boxOutline);
    setColour (juce::AlertWindow::backgroundColourId, popup);
    setColour (juce::AlertWindow::textColourId, label);
    setColour (juce::AlertWindow::outlineColourId, boxOutline);
    if (assets.typeface != nullptr)
        setDefaultSansSerifTypeface (assets.typeface);
}

juce::Font TuningLookAndFeel::font (float size) const { return assets.font (size); }
juce::Font TuningLookAndFeel::getLabelFont (juce::Label&) { return font (textSize); }
juce::Font TuningLookAndFeel::getTextButtonFont (juce::TextButton&, int) { return font (textSize); }
juce::Font TuningLookAndFeel::getAlertWindowMessageFont() { return font (kTextSize); }
juce::Font TuningLookAndFeel::getAlertWindowTitleFont() { return font (kTextSize + 2.0f); }

// =====================================================================================
namespace
{
// The wheel over a slider or its numeric box never changes the value: it scrolls the list
// (docs/TUNING.md). With its wheel off a slider passes the wheel on to its parent; its text box
// (JUCE's) swallows it, so a listener on the slider passes that on to the slider.
struct PassWheelOn final : public juce::MouseListener
{
    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) override
    {
        if (auto* slider = dynamic_cast<juce::Slider*> (e.eventComponent->getParentComponent()))
            slider->mouseWheelMove (e.getEventRelativeTo (slider), wheel);
    }
};

void wheelScrollsList (juce::Slider& slider)
{
    static PassWheelOn passWheelOn;
    slider.setScrollWheelEnabled (false);
    slider.addMouseListener (&passWheelOn, true);
}

// A small reset button: a circular arrow, drawn.
class Reset final : public juce::Button
{
public:
    Reset() : juce::Button ("reset to baked") { setTooltip ("Reset to the baked value"); }
    void paintButton (juce::Graphics& g, bool over, bool down) override
    {
        const auto r = getLocalBounds().toFloat().reduced (5.0f);
        g.setColour (! isEnabled() ? ui::palette::divider : (down ? ui::palette::openOutline : (over ? ui::palette::bronze : ui::palette::secondary)));
        juce::Path arc;
        arc.addCentredArc (r.getCentreX(), r.getCentreY(), r.getWidth() * 0.4f, r.getHeight() * 0.4f, 0.0f, 0.6f, 5.6f, true);
        g.strokePath (arc, juce::PathStrokeType (1.6f));
        const auto tip = arc.getPointAlongPath (arc.getLength());
        juce::Path head;
        head.addTriangle (tip.translated (-3.5f, -1.0f), tip.translated (3.0f, -2.5f), tip.translated (0.5f, 3.5f));
        g.fillPath (head);
    }
};
// One of the SIZZLE CHAIN header's OFF | ON boxes, drawn like a stick box: a 2 px border
// #463C30 (bronze under the pointer) and dim text; the active one with border #A5A299 and bright
// text. Its accessible title is "CHAIN OFF" or "CHAIN ON" (the JINGLES group's: "JINGLES OFF", "JINGLES ON").
class ChainBox final : public juce::Button
{
public:
    ChainBox (const juce::String& t, const juce::String& what, const TuningLookAndFeel& l) : juce::Button (t), laf (l) { setTitle (what + " " + t); }
    void paintButton (juce::Graphics& g, bool over, bool) override
    {
        using namespace ui::palette;
        const bool active = getToggleState();
        g.setColour (active ? openOutline : (over ? bronze : rowOutline));
        g.drawRect (getLocalBounds(), 2);
        g.setColour (active ? label : secondary);
        g.setFont (laf.font (kTextSize));
        g.drawText (getButtonText(), getLocalBounds(), juce::Justification::centred);
    }

private:
    const TuningLookAndFeel& laf;
};
} // namespace

ChainHeader::ChainHeader (const TuningLookAndFeel& l, juce::String n, juce::String lb, juce::String sub)
    : laf (l), name (std::move (n)), label (std::move (lb)), subtitle (std::move (sub))
{
    offBox = std::make_unique<ChainBox> ("OFF", label, laf);
    onBox = std::make_unique<ChainBox> ("ON", label, laf);
    offBox->setToggleState (true, juce::dontSendNotification);
    for (auto* box : { offBox.get(), onBox.get() })
    {
        box->onClick = [this, box] {
            if (onSwitch)
                onSwitch (box == onBox.get());
        };
        addAndMakeVisible (*box);
    }
}

void ChainHeader::setOn (bool on)
{
    onBox->setToggleState (on, juce::dontSendNotification);
    offBox->setToggleState (! on, juce::dontSendNotification);
}

void ChainHeader::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().withTrimmedTop (14);
    g.setColour (ui::palette::popup);
    g.fillRect (r);
    g.setColour (ui::palette::bronze);
    g.fillRect (r.removeFromTop (2));
    r.reduce (10, 0);
    g.setColour (ui::palette::label);
    g.setFont (laf.font (19.0f));
    const int w = (int) laf.font (19.0f).getStringWidthFloat (name) + 16;
    g.drawText (name, r.removeFromLeft (w), juce::Justification::centredLeft);
    r.setRight (offBox->getX() - 10);
    g.setFont (laf.font (kTextSize));
    const int cw = (int) laf.font (kTextSize).getStringWidthFloat (label) + 12;
    g.drawText (label, r.removeFromRight (cw), juce::Justification::centredRight);
    g.setColour (ui::palette::bronze);
    g.drawText (subtitle, r, juce::Justification::centredLeft, true);
}

void ChainHeader::resized()
{
    // In line with the rows' reset buttons at the right.
    auto r = getLocalBounds().withTrimmedTop (16).reduced (4, 0); // the band under the bronze rule
    r = r.withSizeKeepingCentre (r.getWidth(), 26);
    onBox->setBounds (r.removeFromRight (56));
    r.removeFromRight (4);
    offBox->setBounds (r.removeFromRight (56));
}

ValueRow::ValueRow (const juce::String& n, const juce::String& u, double lo, double hi, int decimals, bool onRelease,
                    double st, bool band)
    : name ({}, n), unit (u), step (st)
{
    addAndMakeVisible (name);
    slider.setSliderStyle (juce::Slider::LinearHorizontal);
    slider.setTextBoxStyle (juce::Slider::TextBoxRight, false, 90, kRowHeight - 6);
    slider.setTextBoxIsEditable (true);
    wheelScrollsList (slider);
    if (band)
    {
        slider.textFromValueFunction = [] (double v) {
            const double fc = excitationBandCentre ((int) std::lround (v));
            return fc < 1000.0 ? juce::String (juce::roundToInt (fc)) + " Hz" : juce::String (fc / 1000.0, 1) + " kHz";
        };
        slider.valueFromTextFunction = [] (const juce::String& text) {
            double x = text.getDoubleValue();
            if (text.containsIgnoreCase ("k"))
                x *= 1000.0;
            return x < 50.0 ? std::round (x) : (double) excitationBand (x);
        };
    }
    slider.setRange (lo, hi, step);
    slider.setNumDecimalPlacesToDisplay (decimals);
    slider.setTextValueSuffix (unit.isEmpty() ? juce::String() : " " + unit);
    slider.setChangeNotificationOnlyOnRelease (onRelease);
    slider.onValueChange = [this] {
        if (! updating && onChange)
            onChange (slider.getValue());
        repaint();
    };
    addAndMakeVisible (slider);
    reset = std::make_unique<Reset>();
    reset->onClick = [this] {
        if (onChange)
            onChange (baked);
    };
    addAndMakeVisible (*reset);
}

void ValueRow::setValues (double value, double b)
{
    baked = b;
    // A value outside the range (a baked or loaded one) widens it.
    if (value < slider.getMinimum() || value > slider.getMaximum() || b < slider.getMinimum() || b > slider.getMaximum())
        slider.setRange (std::min ({ slider.getMinimum(), value, b }), std::max ({ slider.getMaximum(), value, b }), step);
    const juce::ScopedValueSetter<bool> s (updating, true);
    slider.setValue (value, juce::dontSendNotification);
    reset->setEnabled (! juce::exactlyEqual (value, baked));
    repaint();
}

void ValueRow::resized()
{
    auto r = getLocalBounds().reduced (4, 2);
    reset->setBounds (r.removeFromRight (kRowHeight - 4));
    name.setBounds (r.removeFromLeft (r.getWidth() * 2 / 5));
    slider.setBounds (r);
}

void ValueRow::paint (juce::Graphics& g)
{
    // A changed value is marked with a bronze bar at the left.
    if (! juce::exactlyEqual (slider.getValue(), baked))
    {
        g.setColour (ui::palette::bronze);
        g.fillRect (0, 4, 3, getHeight() - 8);
    }
}

ButtonRow::ButtonRow (const juce::String& n, const juce::String& b) : note ({}, n), button (b)
{
    note.setColour (juce::Label::textColourId, ui::palette::secondary);
    addAndMakeVisible (note);
    button.onClick = [this] {
        if (onClick)
            onClick();
    };
    addAndMakeVisible (button);
}

void ButtonRow::resized()
{
    auto r = getLocalBounds().reduced (4, 2);
    r.removeFromRight (kRowHeight - 4); // in line with the other rows' sliders
    button.setBounds (r.removeFromRight (220));
    note.setBounds (r);
}

ToggleRow::ToggleRow (const juce::String& n) : toggle (n)
{
    toggle.onClick = [this] {
        if (! updating && onChange)
            onChange (toggle.getToggleState());
        repaint();
    };
    addAndMakeVisible (toggle);
    reset = std::make_unique<Reset>();
    reset->onClick = [this] {
        if (onChange)
            onChange (baked);
    };
    addAndMakeVisible (*reset);
}

void ToggleRow::setValues (bool value, bool b)
{
    baked = b;
    const juce::ScopedValueSetter<bool> s (updating, true);
    toggle.setToggleState (value, juce::dontSendNotification);
    reset->setEnabled (value != baked);
    repaint();
}

void ToggleRow::resized()
{
    auto r = getLocalBounds().reduced (4, 2);
    reset->setBounds (r.removeFromRight (kRowHeight - 4));
    toggle.setBounds (r);
}

void ToggleRow::paint (juce::Graphics& g)
{
    if (toggle.getToggleState() != baked)
    {
        g.setColour (ui::palette::bronze);
        g.fillRect (0, 4, 3, getHeight() - 8);
    }
}

// =====================================================================================
BandRow::BandRow (const BandSpec& f, TuningLookAndFeel& small, const juce::String& scope) : field (f)
{
    title.setText (juce::String (field.title) + (*field.unit != 0 ? juce::String ("  (") + field.unit + ")" : juce::String()),
                   juce::dontSendNotification);
    addAndMakeVisible (title);
    flat.setButtonText ("FLAT");
    flat.setTooltip ("Every band of " + scope + " to " + juce::String (field.flat, field.decimals) + " " + field.unit);
    flat.onClick = [this] {
        if (onFlat)
            onFlat();
    };
    addAndMakeVisible (flat);
    for (int j = 0; j < kExcitationBands; ++j)
    {
        auto c = std::make_unique<Column>();
        c->slider.setSliderStyle (juce::Slider::LinearVertical);
        c->slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 40, 18);
        c->slider.setTextBoxIsEditable (true);
        wheelScrollsList (c->slider);
        c->slider.setRange (field.lo, field.hi, 0.0);
        if (field.logarithmic)
            c->slider.setSkewFactorFromMidPoint (field.flat);
        c->slider.setNumDecimalPlacesToDisplay (field.decimals);
        c->slider.setLookAndFeel (&small);
        c->slider.onValueChange = [this, j] {
            if (! updating && onBandChange)
                onBandChange (j, columns[(size_t) j]->slider.getValue());
            repaint();
        };
        addAndMakeVisible (c->slider);
        const double fc = excitationBandCentre (j);
        c->label.setText (fc < 1000.0 ? juce::String (juce::roundToInt (fc)) : juce::String (fc / 1000.0, 1) + "k",
                          juce::dontSendNotification);
        c->label.setJustificationType (juce::Justification::centred);
        c->label.setColour (juce::Label::textColourId, ui::palette::secondary);
        c->label.setLookAndFeel (&small);
        c->label.setTooltip (juce::String (juce::roundToInt (excitationBandEdge (j))) + " - "
                             + juce::String (juce::roundToInt (excitationBandEdge (j + 1))) + " Hz");
        addAndMakeVisible (c->label);
        c->reset = std::make_unique<Reset>();
        c->reset->onClick = [this, j] {
            if (onBandChange)
                onBandChange (j, baked[(size_t) j]);
        };
        addAndMakeVisible (*c->reset);
        columns[(size_t) j] = std::move (c);
    }
}

BandRow::~BandRow()
{
    for (auto& c : columns)
    {
        c->slider.setLookAndFeel (nullptr);
        c->label.setLookAndFeel (nullptr);
    }
}

void BandRow::setValues (const std::array<double, kExcitationBands>& values, const std::array<double, kExcitationBands>& b)
{
    baked = b;
    const juce::ScopedValueSetter<bool> s (updating, true);
    for (int j = 0; j < kExcitationBands; ++j)
    {
        auto& sl = columns[(size_t) j]->slider;
        const double v = values[(size_t) j], bv = b[(size_t) j];
        if (v < sl.getMinimum() || v > sl.getMaximum() || bv < sl.getMinimum() || bv > sl.getMaximum())
        {
            sl.setRange (std::min ({ sl.getMinimum(), v, bv }), std::max ({ sl.getMaximum(), v, bv }), 0.0);
            if (field.logarithmic)
                sl.setSkewFactorFromMidPoint (field.flat);
        }
        sl.setValue (v, juce::dontSendNotification);
        columns[(size_t) j]->reset->setEnabled (! juce::exactlyEqual (v, bv));
    }
    repaint();
}

void BandRow::resized()
{
    auto r = getLocalBounds().reduced (8, 4);
    auto top = r.removeFromTop (kRowHeight);
    flat.setBounds (top.removeFromRight (70));
    title.setBounds (top);
    r.removeFromTop (4);
    const int w = r.getWidth() / kExcitationBands;
    for (int j = 0; j < kExcitationBands; ++j)
    {
        auto col = r.withX (r.getX() + j * w).withWidth (w);
        auto& c = *columns[(size_t) j];
        c.reset->setBounds (col.removeFromBottom (22).withSizeKeepingCentre (22, 22));
        c.label.setBounds (col.removeFromBottom (16));
        c.slider.setBounds (col.withTrimmedLeft (3));
    }
}

void BandRow::paint (juce::Graphics& g)
{
    // A changed band is marked with a bronze bar at its left, like a changed row.
    g.setColour (ui::palette::bronze);
    for (int j = 0; j < kExcitationBands; ++j)
    {
        const auto& c = *columns[(size_t) j];
        if (! juce::exactlyEqual (c.slider.getValue(), baked[(size_t) j]))
            g.fillRect (c.slider.getX() - 3, c.slider.getY() + 4, 3, c.slider.getHeight() - 8);
    }
}

LayerBar::LayerBar()
{
    note.setText ("VELOCITY LAYER of the rows below (each band between them in log velocity)", juce::dontSendNotification);
    note.setColour (juce::Label::textColourId, ui::palette::secondary);
    addAndMakeVisible (note);
    for (auto* b : { &softButton, &hardButton })
    {
        b->setClickingTogglesState (true);
        b->setRadioGroupId (1);
        b->onClick = [this] {
            if (onLayer)
                onLayer();
        };
        addAndMakeVisible (*b);
    }
    hardButton.setToggleState (true, juce::dontSendNotification);
    link.setToggleState (true, juce::dontSendNotification);
    link.setTooltip ("On: an edit, reset or FLAT sets both layers");
    addAndMakeVisible (link);
    copy.setTooltip ("The SOFT layer's attack gains, onset delays and onset speeds into the HARD layer");
    copy.onClick = [this] {
        if (onCopy)
            onCopy();
    };
    addAndMakeVisible (copy);
}

void LayerBar::resized()
{
    auto r = getLocalBounds().reduced (8, 4);
    copy.setBounds (r.removeFromRight (170));
    r.removeFromRight (8);
    link.setBounds (r.removeFromRight (70));
    r.removeFromRight (8);
    hardButton.setBounds (r.removeFromRight (100));
    softButton.setBounds (r.removeFromRight (100));
    note.setBounds (r);
}

void LayerBar::paint (juce::Graphics& g)
{
    g.setColour (ui::palette::divider);
    g.drawHorizontalLine (0, 8.0f, (float) getWidth() - 8.0f);
}

PeakRow::PeakRow (TuningLookAndFeel& small)
{
    title.setText ("PEAK of each band, last strike of this articulation (ms after the strike)", juce::dontSendNotification);
    title.setColour (juce::Label::textColourId, ui::palette::secondary);
    addAndMakeVisible (title);
    for (auto& v : values)
    {
        v.setJustificationType (juce::Justification::centred);
        v.setLookAndFeel (&small);
        v.setColour (juce::Label::textColourId, ui::palette::label);
        addAndMakeVisible (v);
    }
    setPeaks ({}, false);
}

PeakRow::~PeakRow()
{
    for (auto& v : values)
        v.setLookAndFeel (nullptr);
}

void PeakRow::setPeaks (const std::array<float, kExcitationBands>& ms, bool valid)
{
    if (! first && valid == shownValid && (! valid || ms == shown))
        return;
    first = false;
    shown = ms;
    shownValid = valid;
    for (size_t j = 0; j < values.size(); ++j)
        values[j].setText (! valid || ms[j] < 0.0f ? juce::String ("-")
                           : ms[j] < 10.0f             ? juce::String (ms[j], 1)
                                                       : juce::String (juce::roundToInt (ms[j])),
                           juce::dontSendNotification);
}

void PeakRow::resized()
{
    // The columns of BandRow.
    auto r = getLocalBounds().reduced (8, 2);
    title.setBounds (r.removeFromTop (20));
    const int w = r.getWidth() / kExcitationBands;
    for (int j = 0; j < kExcitationBands; ++j)
        values[(size_t) j].setBounds (r.withX (r.getX() + j * w).withWidth (w).withTrimmedLeft (3));
}

BandEq::BandEq (const ui::Assets& a) : small (a, 11.5f)
{
    addAndMakeVisible (layerBar);
    peakRow = std::make_unique<PeakRow> (small);
    addAndMakeVisible (*peakRow);
    for (const auto& f : articulationFields())
        if (f.inBands)
            attackTimeRow = std::make_unique<ValueRow> (f.label, f.unit, f.lo, f.hi, f.decimals, false);
    if (attackTimeRow != nullptr)
        addAndMakeVisible (*attackTimeRow);
    title.setText ("Articulation", juce::dontSendNotification);
    addAndMakeVisible (title);
    selector.onChange = [this] {
        if (! updating && onSelect)
            onSelect();
    };
    addAndMakeVisible (selector);
    for (const auto& f : bandFields())
    {
        rows.push_back (std::make_unique<BandRow> (f.spec, small, "this articulation"));
        addAndMakeVisible (*rows.back());
    }
}

void BandEq::setArticulations (const juce::StringArray& names)
{
    const juce::ScopedValueSetter<bool> s (updating, true);
    selector.clear (juce::dontSendNotification);
    selector.addItemList (names, 1);
    selector.setSelectedItemIndex (0, juce::dontSendNotification);
}

void BandEq::resized()
{
    auto r = getLocalBounds();
    auto top = r.removeFromTop (kSelectorHeight).reduced (8, 6);
    title.setBounds (top.removeFromLeft (110));
    selector.setBounds (top.removeFromLeft (260));
    bool layered = false;
    for (size_t i = 0; i < rows.size(); ++i)
    {
        if (! layered && bandFields()[i].softMember != nullptr)
        {
            layerBar.setBounds (r.removeFromTop (kLayerBarHeight));
            layered = true;
        }
        rows[i]->setBounds (r.removeFromTop (BandRow::height));
        if (attackTimeRow != nullptr && juce::String (bandFields()[i].spec.key) == kAttackGainsKey)
            attackTimeRow->setBounds (r.removeFromTop (kRowHeight).withTrimmedLeft (0));
    }
    peakRow->setBounds (r.removeFromTop (PeakRow::height));
}

int BandEq::height()
{
    return kSelectorHeight + (int) bandFields().size() * BandRow::height + kRowHeight + kLayerBarHeight + PeakRow::height;
}

// =====================================================================================
TuningPanel::TuningPanel (CymbalisProcessor& p, const ui::Assets& a)
    : processor (p), assets (a), lookAndFeel (a), bandLook (a, 11.5f)
{
    setOpaque (true); // paint() fills it: a repaint goes no further than the panel
    setLookAndFeel (&lookAndFeel);
    saveButton.onClick = [this] { save(); };
    loadButton.onClick = [this] { load(); };
    resetAllButton.onClick = [this] {
        if (bake != nullptr)
        {
            for (int k = 0; k < partCount (preset); ++k) // every part of a preset made of parts
                if (bakes[(size_t) k] != nullptr)
                    processor.setTuning (preset, k, bakes[(size_t) k]->tuning);
            showValues();
            if (modesShown)
                modesView->refresh();
        }
    };
    for (auto* b : { &saveButton, &loadButton, &resetAllButton })
        addAndMakeVisible (*b);
    for (auto* b : { &valuesButton, &modesButton })
    {
        b->setClickingTogglesState (true);
        b->setRadioGroupId (3);
        b->setColour (juce::TextButton::buttonOnColourId, ui::palette::bronze);
        addAndMakeVisible (*b);
    }
    valuesButton.setToggleState (true, juce::dontSendNotification);
    valuesButton.onClick = [this] { showModes (false); };
    modesButton.onClick = [this] { showModes (true); };
    modesView = std::make_unique<ModesView> (lookAndFeel);
    modesViewport.setViewedComponent (modesView.get(), false);
    modesViewport.setScrollBarsShown (true, true);
    addChildComponent (modesViewport);
    for (int i = 0; i < kMaxPieces; ++i)
    {
        auto& b = pieceButtons[(size_t) i];
        b.setClickingTogglesState (true);
        b.setRadioGroupId (2);
        b.setColour (juce::TextButton::buttonOnColourId, ui::palette::bronze);
        b.onClick = [this, i] {
            if (pieceButtons[(size_t) i].getToggleState() && piece != i)
            {
                piece = i;
                rebuild();
            }
        };
        addChildComponent (b);
    }
    viewport.setViewedComponent (&list, false);
    viewport.setScrollBarsShown (true, false);
    addAndMakeVisible (viewport);
    rebuild();
    shownMeters = meterText();
    startTimerHz (30);
}

TuningPanel::~TuningPanel()
{
    stopTimer();
    if (modesView != nullptr)
        modesView->stopAudition();
    setLookAndFeel (nullptr);
}

void TuningPanel::change (const std::function<void (Tuning&)>& edit)
{
    if (bake == nullptr)
        return;
    for (int part : parts)
        if (bakes[(size_t) part] != nullptr)
        {
            auto t = processor.tuning (preset, part);
            edit (t);
            processor.setTuning (preset, part, t);
        }
    showValues();
}

void TuningPanel::changePart (int part, const std::function<void (Tuning&)>& edit)
{
    if (bake == nullptr || bakes[(size_t) part] == nullptr)
        return;
    auto t = processor.tuning (preset, part);
    edit (t);
    processor.setTuning (preset, part, t);
    showValues();
}

juce::String TuningPanel::actsOn (Scope scope) const
{
    if (! stack)
        return scopeNames (scope, *bake);
    juce::StringArray names;
    for (const auto& a : shown)
        if (inScope (scope, *bakes[(size_t) a.part], a.entry))
            names.add (a.name);
    return names.joinIntoString (", ");
}

void TuningPanel::rebuild()
{
    if (modesView != nullptr && preset >= 0)
        modesView->stopAudition(); // on the preset or piece shown until now
    preset = processor.presetIndex();
    const auto& info = kPresets[(size_t) preset];
    stack = info.numParts > 0;
    for (int k = 0; k < kMaxParts; ++k)
        bakes[(size_t) k] = k < partCount (preset) ? processor.presetBake (preset, k) : nullptr;
    if (stack) // one piece at a time: its rows, its whole values
    {
        piece = juce::jlimit (0, info.numPieces - 1, piece);
        parts = pieceParts (preset, piece);
    }
    else
        parts = { 0 };
    bake = bakes[(size_t) parts.front()];
    for (int i = 0; i < kMaxPieces; ++i)
    {
        auto& b = pieceButtons[(size_t) i];
        b.setVisible (stack && i < info.numPieces);
        if (stack && i < info.numPieces)
        {
            b.setButtonText (info.pieces[(size_t) i].name);
            if (i == piece)
                b.setToggleState (true, juce::dontSendNotification);
        }
    }
    // The articulations shown: the piece's rows, else every entry of the bake.
    shown.clear();
    if (bake != nullptr)
    {
        if (stack)
            for (const auto& r : pieceRows (preset, piece, bakes))
            {
                const juce::String name = rowLabel (preset, r.slot);
                const bool tip = info.slots[(size_t) r.slot].stick == StickDisplay::tip;
                shown.push_back ({ r.part, r.entry, name, "ARTICULATION  " + name + (tip ? "  (bow, tip)" : "  (edge, shoulder)") });
            }
        else
            for (size_t e = 0; e < bake->slots.size(); ++e)
            {
                const auto& slot = bake->slots[e];
                const auto id = juce::String (slot.id).toUpperCase();
                shown.push_back ({ 0, e, id, "ARTICULATION  " + id + "  (" + juce::String (slot.name) + ")" });
            }
    }
    headers.clear();
    rows.clear();
    buttonRows.clear();
    refreshers.clear();
    restartRow.reset();
    envelopeRow.reset();
    hitVariationRow.reset();
    freeRingRow.reset();
    zeroStartRow.reset();
    mergeFadeRow.reset();
    fixedPhasesRow.reset();
    spacedStereoRow.reset();
    chainHeader.reset();
    jingleHeader.reset();
    bandEq.reset();
    cymbalBandRows.clear();
    list.removeAllChildren();
    int y = 0;
    auto addHeader = [&] (const juce::String& text) {
        auto h = std::make_unique<Header> (text, lookAndFeel);
        h->setBounds (0, y, 10, kHeaderHeight);
        y += kHeaderHeight;
        list.addAndMakeVisible (*h);
        headers.push_back (std::move (h));
    };
    auto place = [&] (juce::Component& c) {
        c.setBounds (0, y, 10, kRowHeight);
        y += kRowHeight;
        list.addAndMakeVisible (c);
    };
    auto addPart = [&] (const juce::String& name, const juce::String& what) {
        auto h = std::make_unique<PartHeader> (name, what, lookAndFeel);
        h->setBounds (0, y, 10, PartHeader::height);
        y += PartHeader::height;
        list.addAndMakeVisible (*h);
        headers.push_back (std::move (h));
    };
    // A cymbal value row: its slider, numeric entry and reset.
    auto addCymbalRow = [&] (const Field& f, const juce::String& name) {
        auto row = std::make_unique<ValueRow> (name, f.unit, f.lo, f.hi, f.decimals, f.rebuild, f.step, f.band);
        auto* r = row.get();
        const auto member = f.member;
        row->onChange = [this, member] (double v) { change ([&] (Tuning& t) { t.cymbal.*member = v; }); };
        refreshers.push_back ([this, r, member] { r->setValues (shownTuning().cymbal.*member, bake->tuning.cymbal.*member); });
        place (*row);
        rows.push_back (std::move (row));
    };
    if (bake != nullptr)
    {
        // The sizzle chain, at the top (its presets only): the switch in the group's header, then
        // its eight values.
        if (applies (Needs::chain, *bake))
        {
            chainHeader = std::make_unique<ChainHeader> (lookAndFeel);
            chainHeader->onSwitch = [this] (bool on) {
                processor.setChainOn (preset, on);
                chainHeader->setOn (on);
            };
            chainHeader->setBounds (0, y, 10, ChainHeader::height);
            y += ChainHeader::height;
            list.addAndMakeVisible (*chainHeader);
            for (const auto& f : cymbalFields())
                if (f.group == Group::chain)
                    addCymbalRow (f, f.label);
            y += 4;
        }
        // The jingle ring (decision 45), at the top too (its parts only, Jingles.h: the stack's
        // china and hats pieces): the switch of the piece's own ring in the group's header, then its five values.
        if (applies (Needs::jingles, *bake))
        {
            jingleHeader = std::make_unique<ChainHeader> (lookAndFeel, "JINGLES", "JINGLES",
                                                          "the PRIMAL STACK's china and hats only");
            jingleHeader->onSwitch = [this] (bool on) {
                processor.setJinglesOn (preset, shownRing(), on);
                jingleHeader->setOn (on);
            };
            jingleHeader->setBounds (0, y, 10, ChainHeader::height);
            y += ChainHeader::height;
            list.addAndMakeVisible (*jingleHeader);
            for (const auto& f : cymbalFields())
                if (f.group == Group::jingles)
                    addCymbalRow (f, f.label);
            y += 4;
        }
        // Articulations: one bake entry each (on a preset made of parts, the piece's rows, each an
        // entry of its part's bake).
        addPart ("ARTICULATIONS", "affects only this articulation");
        for (const auto& a : shown)
        {
            const int part = a.part;
            const size_t s = a.entry;
            const auto& partBake = *bakes[(size_t) part];
            addHeader (a.header);
            for (const auto& f : articulationFields())
            {
                if (f.inBands || ! articulationFieldApplies (f, partBake, s)) // the hi-hat's click weights stay 1; DOUBLETS on a bake with doublets
                    continue;
                // EDGE SWELL without the loudness tables (the entry's or EDGE's) is off: its rows say so.
                const juce::String label = f.swell && ! swellHasTables (partBake, s) ? juce::String (f.label) + "  (off: no loudness table)"
                                                                                    : juce::String (f.label);
                auto row = std::make_unique<ValueRow> (label, f.unit, f.lo, f.hi, f.decimals, false, f.step);
                auto* r = row.get();
                const auto member = f.member;
                // EDGE SWELL's handover end stays at least 5 ms after its start (keepSwellGap moves the other one).
                row->onChange = [this, part, s, member] (double v) {
                    changePart (part, [&] (Tuning& t) {
                        t.articulations[s].*member = v;
                        keepSwellGap (t.articulations[s], member);
                    });
                };
                refreshers.push_back ([this, r, part, s, member] {
                    r->setValues (processor.tuning (preset, part).articulations[s].*member,
                                  bakes[(size_t) part]->tuning.articulations[s].*member);
                });
                place (*row);
                rows.push_back (std::move (row));
            }
            // A shoulder articulation of any preset but NOVA RIDE, copied from its tip or captured
            // (SWISH's bow_shoulder): Nova's shoulder-minus-tip band gains, on request.
            if (const auto* profile = novaShoulderProfile (partBake, cymbalis::kPresets[(size_t) preset].id, s))
            {
                auto row = std::make_unique<ButtonRow> (juce::String ("Band gains, attack gains and time: Nova's ") + profile->name
                                                            + " shoulder minus tip",
                                                        "NOVA SHOULDER PROFILE");
                row->onClick = [this, part, s, profile] {
                    changePart (part, [&] (Tuning& t) {
                        t.articulations[s].bandDb = profile->bandDb;
                        t.articulations[s].attackDb = profile->attackDb;
                        t.articulations[s].attackDbSoft = profile->attackDb;
                        t.articulations[s].attackMs = profile->attackMs;
                    });
                };
                place (*row);
                buttonRows.push_back (std::move (row));
            }
        }
        // Per-band values of the chosen articulation: excitation gains and onset shifts.
        addHeader ("BANDS (one-third octave): EXCITATION GAIN, ATTACK AND ONSET SHIFT");
        bandEq = std::make_unique<BandEq> (assets);
        juce::StringArray names;
        for (const auto& a : shown)
            names.add (stack ? a.name : a.name + "  (" + juce::String (bake->slots[a.entry].name) + ")");
        bandEq->setArticulations (names); // opens on the first: on a piece, its TIP row
        // The selected articulation: its part and entry.
        auto bandArt = [this] { return shown[(size_t) juce::jlimit (0, (int) shown.size() - 1, bandEq->selected())]; };
        bandEq->onSelect = [this] { showValues(); };
        // A layered row (attack gain, onset delay, onset speed) shows and edits the layer the
        // layer bar chooses; with LINK an edit, reset or FLAT sets both layers.
        auto& layers = bandEq->layers();
        layers.onLayer = [this] { showValues(); };
        layers.onCopy = [this, bandArt] {
            const auto a = bandArt();
            const size_t s = a.entry;
            changePart (a.part, [&] (Tuning& t) {
                for (const auto& f : bandFields())
                    if (f.softMember != nullptr)
                        t.articulations[s].*(f.member) = t.articulations[s].*(f.softMember);
            });
        };
        for (size_t fi = 0; fi < bandFields().size(); ++fi)
        {
            const auto& f = bandFields()[fi]; // static: the lambdas may keep a reference
            auto& row = bandEq->row (fi);
            auto layer = [this, &f] { return f.softMember != nullptr && bandEq->layers().soft() ? f.softMember : f.member; };
            auto both = [this, &f] { return f.softMember != nullptr && bandEq->layers().linked(); };
            row.onBandChange = [this, bandArt, &f, layer, both] (int band, double v) {
                const auto a = bandArt();
                const size_t s = a.entry;
                changePart (a.part, [&] (Tuning& t) {
                    (t.articulations[s].*(layer()))[(size_t) band] = v;
                    if (both())
                        (t.articulations[s].*(f.member == layer() ? f.softMember : f.member))[(size_t) band] = v;
                });
            };
            row.onFlat = [this, bandArt, &f, layer, both] {
                const auto a = bandArt();
                const size_t s = a.entry;
                changePart (a.part, [&] (Tuning& t) {
                    (t.articulations[s].*(layer())).fill (f.spec.flat);
                    if (both())
                    {
                        (t.articulations[s].*(f.member)).fill (f.spec.flat);
                        (t.articulations[s].*(f.softMember)).fill (f.spec.flat);
                    }
                });
            };
            refreshers.push_back ([this, bandArt, &row, layer] {
                const auto a = bandArt();
                row.setValues (processor.tuning (preset, a.part).articulations[a.entry].*(layer()),
                               bakes[(size_t) a.part]->tuning.articulations[a.entry].*(layer()));
            });
        }
        // The attack time of the chosen articulation, under its attack gains.
        for (const auto& f : articulationFields())
            if (f.inBands)
            {
                auto& row = bandEq->attackTime();
                const auto member = f.member;
                row.onChange = [this, bandArt, member] (double v) {
                    const auto a = bandArt();
                    const size_t s = a.entry;
                    changePart (a.part, [&] (Tuning& t) { t.articulations[s].*member = v; });
                };
                refreshers.push_back ([this, bandArt, &row, member] {
                    const auto a = bandArt();
                    row.setValues (processor.tuning (preset, a.part).articulations[a.entry].*member,
                                   bakes[(size_t) a.part]->tuning.articulations[a.entry].*member);
                });
            }
        bandEq->setBounds (0, y, 10, BandEq::height());
        y += BandEq::height();
        list.addAndMakeVisible (*bandEq);
        // Per cymbal (on a preset made of parts, per piece: the same in each of its parts), by group,
        // the piece's own values first. A value that acts on some articulations only names them; on a
        // piece, one that acts on none of its rows is left out.
        if (stack)
        {
            const juce::String name = info.pieces[(size_t) piece].name;
            addPart ("WHOLE " + name, "affects both " + name.toLowerCase() + " articulations");
        }
        else
            addPart ("WHOLE CYMBAL", "affects every articulation");
        y += 4;
        auto showsField = [this] (const Field& f) {
            return applies (f.needs, *bake) && ! (stack && f.scope != Scope::all && actsOn (f.scope).isEmpty());
        };
        for (auto group : { Group::piece, Group::cymbal, Group::hitVariation, Group::wander, Group::mf, Group::lf,
                            Group::edgeEnvelope, Group::cascade, Group::modeShare, Group::loudDamping, Group::rehitDamping })
        {
            bool any = false;
            for (const auto& f : cymbalFields())
                any = any || (f.group == group && showsField (f));
            if (! any)
                continue;
            addHeader (groupName (group));
            // ZERO START (a test, docs/TUNING.md): first in the cymbal values.
            if (group == Group::cymbal)
            {
                zeroStartRow = std::make_unique<ToggleRow> ("ZERO START (Test: each new strike starts every mode where its output is "
                                                            "zero (polarity random), so a strike never makes the output jump. "
                                                            "Off = as before.)");
                zeroStartRow->onChange = [this] (bool v) { change ([&] (Tuning& t) { t.cymbal.zeroStart = v; }); };
                place (*zeroStartRow);
                // MERGE FADE (a test, docs/TUNING.md): next to ZERO START.
                mergeFadeRow = std::make_unique<ToggleRow> ("MERGE FADE (Test: when 24 strikes ring and two that still follow their "
                                                            "envelopes must be merged, their level moves to the merged level over one "
                                                            "control block instead of at once, so the ring doesn't jump. Off = as before.)");
                mergeFadeRow->onChange = [this] (bool v) { change ([&] (Tuning& t) { t.cymbal.mergeFade = v; }); };
                place (*mergeFadeRow);
                // FIXED PHASES (a test, docs/TUNING.md): right after MERGE FADE.
                fixedPhasesRow = std::make_unique<ToggleRow> ("FIXED PHASES (Test: every strike starts each mode at the same phase, so "
                                                              "repeated hits keep their stereo image. Default on; off = the old behaviour.)");
                fixedPhasesRow->onChange = [this] (bool v) { change ([&] (Tuning& t) { t.cymbal.fixedPhases = v; }); };
                place (*fixedPhasesRow);
                // SPACED STEREO (a test, docs/TUNING.md): after FIXED PHASES.
                spacedStereoRow = std::make_unique<ToggleRow> ("SPACED STEREO (Test: each tone gets a fixed left/right phase difference "
                                                               "set by the cymbal's size, as a spaced pair of mics hears it; levels stay. "
                                                               "Default on; off = the old behaviour.)");
                spacedStereoRow->onChange = [this] (bool v) { change ([&] (Tuning& t) { t.cymbal.spacedStereo = v; }); };
                place (*spacedStereoRow);
            }
            // HIT VARIATION: whether each strike's position and velocity vary (its spreads below).
            if (group == Group::hitVariation)
            {
                hitVariationRow = std::make_unique<ToggleRow> ("HIT VARIATION (off: every strike plays as without it)");
                hitVariationRow->onChange = [this] (bool v) { change ([&] (Tuning& t) { t.cymbal.hitVariation = v; }); };
                place (*hitVariationRow);
            }
            // EDGE ONSET ENVELOPE: whether edge strikes follow the NPZ band envelope.
            if (group == Group::edgeEnvelope)
            {
                envelopeRow = std::make_unique<ToggleRow> ("EDGE ONSET ENVELOPE (off: the strike rings from the start, "
                                                           "with its onset ramp): "
                                                           + actsOn (Scope::edge));
                envelopeRow->onChange = [this] (bool v) { change ([&] (Tuning& t) { t.cymbal.edgeEnvelope = v; }); };
                place (*envelopeRow);
            }
            for (const auto& f : cymbalFields())
            {
                if (f.group != group || ! showsField (f))
                    continue;
                // 14" HI HATS: FREE RING's switch above TIP MODES.
                if (f.member == &CymbalTuning::hhTipModesDb)
                {
                    freeRingRow = std::make_unique<ToggleRow> ("FREE RING (the fully open hats as a single free cymbal)");
                    freeRingRow->onChange = [this] (bool v) { change ([&] (Tuning& t) { t.cymbal.hhFreeRing = v; }); };
                    place (*freeRingRow);
                }
                const auto acts = actsOn (f.scope);
                addCymbalRow (f, juce::String (f.label) + (acts.isEmpty() ? "" : ": " + acts));
            }
            for (const auto& f : cymbalBandFields())
            {
                if (f.group != group)
                    continue;
                auto row = std::make_unique<BandRow> (f.spec, bandLook, "the cymbal");
                auto* r = row.get();
                row->onBandChange = [this, &f] (int band, double v) {
                    change ([&] (Tuning& t) { (t.cymbal.*(f.member))[(size_t) band] = v; });
                };
                row->onFlat = [this, &f] { change ([&] (Tuning& t) { (t.cymbal.*(f.member)).fill (f.spec.flat); }); };
                refreshers.push_back ([this, r, &f] {
                    r->setValues (shownTuning().cymbal.*(f.member), bake->tuning.cymbal.*(f.member));
                });
                row->setBounds (0, y, 10, BandRow::height);
                y += BandRow::height;
                list.addAndMakeVisible (*row);
                cymbalBandRows.push_back (std::move (row));
            }
            // Re-hit damping: a weight per articulation shown (each in its part).
            if (group == Group::rehitDamping)
                for (const auto& a : shown)
                {
                    auto row = std::make_unique<ValueRow> ("Weight: " + a.name, "", 0.0, kRehitWeightMax, 2, false);
                    auto* r = row.get();
                    const int part = a.part;
                    const size_t s = a.entry;
                    row->onChange = [this, part, s] (double v) { changePart (part, [&] (Tuning& t) { t.cymbal.rehitWeight[s] = v; }); };
                    refreshers.push_back ([this, r, part, s] {
                        r->setValues (processor.tuning (preset, part).cymbal.rehitWeight[s],
                                      bakes[(size_t) part]->tuning.cymbal.rehitWeight[s]);
                    });
                    place (*row);
                    rows.push_back (std::move (row));
                }
            if (group == Group::edgeEnvelope)
            {
                restartRow = std::make_unique<ToggleRow> ("20 ms frame-decay restart (off: no in-frame decay): "
                                                          + actsOn (Scope::edge));
                restartRow->onChange = [this] (bool v) { change ([&] (Tuning& t) { t.cymbal.frameDecayRestart = v; }); };
                place (*restartRow);
            }
        }
    }
    list.setSize (viewport.getWidth() > 0 ? viewport.getMaximumVisibleWidth() : 600, y + 8);
    sourceModes();
    resized();
    showValues();
}

// The MODES view works on the shown part (parts.front(): its bake's modes); mode edits are whole-cymbal values of that part.
void TuningPanel::sourceModes()
{
    if (modesView == nullptr)
        return;
    const int part = parts.front();
    juce::StringArray names;
    std::vector<size_t> entries;
    for (const auto& a : shown)
        if (a.part == part)
        {
            names.add (a.name);
            entries.push_back (a.entry);
        }
    modesView->setSource (
        bake, names, entries, [this, part] { return processor.tuning (preset, part); },
        [this, part] (const std::function<void (Tuning&)>& edit) { changePart (part, edit); });
}

void TuningPanel::showModes (bool on)
{
    if (on == modesShown)
        return;
    modesShown = on;
    if (! on)
        modesView->stopAudition();
    else
        modesView->refresh();
    modesViewport.setVisible (on);
    viewport.setVisible (! on);
    valuesButton.setToggleState (! on, juce::dontSendNotification);
    modesButton.setToggleState (on, juce::dontSendNotification);
    resized();
}

void TuningPanel::showValues()
{
    for (auto& r : refreshers)
        r();
    if (bake != nullptr)
    {
        const auto t = shownTuning();
        if (restartRow != nullptr)
            restartRow->setValues (t.cymbal.frameDecayRestart, bake->tuning.cymbal.frameDecayRestart);
        if (envelopeRow != nullptr)
            envelopeRow->setValues (t.cymbal.edgeEnvelope, bake->tuning.cymbal.edgeEnvelope);
        if (hitVariationRow != nullptr)
            hitVariationRow->setValues (t.cymbal.hitVariation, bake->tuning.cymbal.hitVariation);
        if (freeRingRow != nullptr)
            freeRingRow->setValues (t.cymbal.hhFreeRing, bake->tuning.cymbal.hhFreeRing);
        if (zeroStartRow != nullptr)
            zeroStartRow->setValues (t.cymbal.zeroStart, bake->tuning.cymbal.zeroStart);
        if (mergeFadeRow != nullptr)
            mergeFadeRow->setValues (t.cymbal.mergeFade, bake->tuning.cymbal.mergeFade);
        if (fixedPhasesRow != nullptr)
            fixedPhasesRow->setValues (t.cymbal.fixedPhases, bake->tuning.cymbal.fixedPhases);
        if (spacedStereoRow != nullptr)
            spacedStereoRow->setValues (t.cymbal.spacedStereo, bake->tuning.cymbal.spacedStereo);
    }
    if (chainHeader != nullptr)
        chainHeader->setOn (processor.chainOn (preset));
    if (jingleHeader != nullptr)
        jingleHeader->setOn (processor.jinglesOn (preset, shownRing()));
    // MODIFIED: any value of the preset (every part of a preset made of parts).
    modified = false;
    if (bake != nullptr)
        for (int k = 0; k < partCount (preset) && ! modified; ++k)
            modified = bakes[(size_t) k] != nullptr && isModified (*bakes[(size_t) k], processor.tuning (preset, k));
    repaint (0, 0, getWidth(), kTopHeight);
}

// The jingle ring of the piece shown (decision 45; Jingles.h): its part's ring, each with its own switch.
int TuningPanel::shownRing() const
{
    return jingleRing (preset, parts.empty() ? 0 : parts.front());
}

void TuningPanel::resized()
{
    auto r = getLocalBounds();
    auto top = r.removeFromTop (kTopHeight).reduced (8, 7);
    resetAllButton.setBounds (top.removeFromRight (110));
    top.removeFromRight (6);
    loadButton.setBounds (top.removeFromRight (90));
    top.removeFromRight (6);
    saveButton.setBounds (top.removeFromRight (90));
    top.removeFromRight (22);
    modesButton.setBounds (top.removeFromRight (80)); // VALUES | MODES, before SAVE
    valuesButton.setBounds (top.removeFromRight (84));
    // A preset made of parts: PIECE and its buttons after the name and MODIFIED's place, or on a line
    // of their own under the top bar where they don't fit before SAVE.
    pieceLabel = {};
    pieceLine = false;
    if (stack)
    {
        const int count = kPresets[(size_t) preset].numPieces;
        const int nameEnd = 12 + (int) lookAndFeel.font (17.0f).getStringWidthFloat (processor.presetName()) + 10
                            + (int) lookAndFeel.font (kTextSize).getStringWidthFloat ("MODIFIED") + 24;
        const int labelWidth = (int) lookAndFeel.font (kTextSize).getStringWidthFloat ("PIECE") + 12;
        const int need = labelWidth + count * kPieceButtonWidth;
        pieceLine = nameEnd + need > top.getRight() - 16;
        auto bar = pieceLine ? r.removeFromTop (kPieceLineHeight).reduced (8, 4).withTrimmedLeft (4)
                             : top.withLeft (nameEnd);
        pieceLabel = bar.removeFromLeft (labelWidth);
        for (int i = 0; i < count; ++i)
            pieceButtons[(size_t) i].setBounds (bar.removeFromLeft (kPieceButtonWidth));
    }
    meterFrame = r.removeFromTop (kMeterHeight).reduced (12, 6);
    auto m = meterFrame;
    outputLine = m.removeFromTop (m.getHeight() / 3);
    clipBox = outputLine.withTrimmedLeft (outputLine.getWidth() - 60).reduced (2, 3);
    hitLines = m;
    modesViewport.setBounds (r);
    modesView->setSize (juce::jmax (r.getWidth(), ModesView::kMinWidth), juce::jmax (r.getHeight(), ModesView::kMinHeight));
    viewport.setBounds (r);
    const int w = viewport.getMaximumVisibleWidth();
    list.setSize (w, list.getHeight());
    for (auto* c : list.getChildren())
        c->setBounds (c->getX(), c->getY(), w, c->getHeight());
    // The top bar, the PIECE line and the meters are painted here: a layout change (a preset made of parts whose
    // PIECE line moves the meters down) must repaint them, or the old meters stay under the PIECE buttons.
    repaint();
}

void TuningPanel::paint (juce::Graphics& g)
{
    using namespace ui::palette;
    g.fillAll (background);
    g.setFont (lookAndFeel.font (17.0f));
    g.setColour (label);
    const juce::String name = processor.presetName();
    g.drawText (name, 12, 0, 260, kTopHeight, juce::Justification::centredLeft);
    if (modified)
    {
        g.setColour (bronze);
        g.setFont (lookAndFeel.font (kTextSize));
        g.drawText ("MODIFIED", 12 + 10 + (int) lookAndFeel.font (17.0f).getStringWidthFloat (name), 0, 100, kTopHeight,
                    juce::Justification::centredLeft);
    }
    if (! pieceLabel.isEmpty())
    {
        g.setColour (label);
        g.setFont (lookAndFeel.font (kTextSize));
        g.drawText ("PIECE", pieceLabel, juce::Justification::centredLeft);
    }

    // Meters, as the timer last read them.
    g.setColour (divider);
    g.drawRect (meterFrame.expanded (4, 2), 1);
    g.setFont (lookAndFeel.font (kTextSize));
    g.setColour (label);
    g.drawText (shownMeters.output, outputLine.withTrimmedRight (70), juce::Justification::centredLeft);
    if (shownMeters.clip)
    {
        g.setColour (bronze);
        g.fillRect (clipBox);
    }
    g.setColour (shownMeters.clip ? label : boxOutline);
    g.drawRect (clipBox, 1);
    g.drawText ("CLIP", clipBox, juce::Justification::centred);

    g.setColour (label);
    auto hit = hitLines;
    g.drawText (shownMeters.hit, hit.removeFromTop (hit.getHeight() / 2), juce::Justification::centredLeft);
    g.drawText (shownMeters.hitLevels, hit, juce::Justification::centredLeft);
}

TuningPanel::MeterText TuningPanel::meterText() const
{
    MeterText t;
    t.output = "OUTPUT (after Volume)   peak " + dbfs (heldPeak) + "   RMS " + dbfs (meters.outRms);
    t.clip = meters.clip;
    t.hit = "LAST HIT (before Volume)   ";
    // The row's part's bake (a preset made of parts: whichever piece was struck).
    const auto* hitBake = meters.hitRow >= 0 && meters.hitRow < kNumSlots ? bakes[(size_t) rowPart (preset, meters.hitRow)].get() : nullptr;
    if (meters.hitRow >= 0 && bake != nullptr && hitBake != nullptr && meters.hitEntry >= 0
        && meters.hitEntry < (int) hitBake->slots.size())
    {
        const auto& slot = hitBake->slots[(size_t) meters.hitEntry];
        t.hit << rowLabel (preset, meters.hitRow) << " - " << juce::String (slot.id) << "   velocity "
              << juce::String (meters.hitVelocity, 3);
        t.hitLevels = "peak " + juce::String (meters.hitPeak, 3) + " (" + dbfs (meters.hitPeak) + ")   RMS of the first 500 ms "
                      + dbfs (meters.hitRms) + (meters.hitComplete ? "" : "   (measuring)");
    }
    else
        t.hit << "-";
    return t;
}

void TuningPanel::mouseDown (const juce::MouseEvent& e)
{
    if (clipBox.contains (e.getPosition()))
    {
        processor.resetClip();
        heldPeak = 0.0f;
    }
}

void TuningPanel::visibilityChanged()
{
    if (! isVisible())
    {
        stopTimer();
        if (modesView != nullptr)
            modesView->stopAudition(); // the audition never outlives the view
        return;
    }
    timerCallback(); // the current preset (rebuilt if it changed) and the meters
    showValues();
    repaint();
    startTimerHz (30);
}

bool TuningPanel::MeterInputs::operator== (const MeterInputs& o) const noexcept
{
    return juce::exactlyEqual (heldPeak, o.heldPeak) && juce::exactlyEqual (outRms, o.outRms)
           && juce::exactlyEqual (hitVelocity, o.hitVelocity) && juce::exactlyEqual (hitPeak, o.hitPeak)
           && juce::exactlyEqual (hitRms, o.hitRms) && clip == o.clip && hitComplete == o.hitComplete && hitRow == o.hitRow
           && hitEntry == o.hitEntry && preset == o.preset;
}

void TuningPanel::timerCallback()
{
    if (processor.presetIndex() != preset)
        rebuild();
    if (chainHeader != nullptr && chainHeader->isOn() != processor.chainOn (preset)) // a session restored
        chainHeader->setOn (processor.chainOn (preset));
    if (jingleHeader != nullptr && jingleHeader->isOn() != processor.jinglesOn (preset, shownRing()))
        jingleHeader->setOn (processor.jinglesOn (preset, shownRing()));
    meters = processor.readMeters();
    const double now = juce::Time::getMillisecondCounterHiRes();
    if (meters.outPeak >= heldPeak || now - heldAt > 1500.0)
    {
        heldPeak = meters.outPeak;
        heldAt = now;
    }
    // The meter text is made only when what it is made from has changed; then only the lines
    // whose text changed are repainted. In silence (the RMS settles to -inf) nothing is made or
    // repainted.
    const MeterInputs in { heldPeak, meters.outRms, meters.hitVelocity, meters.hitPeak, meters.hitRms,
                           meters.clip, meters.hitComplete, meters.hitRow, meters.hitEntry, preset };
    if (! (in == shownInputs))
    {
        shownInputs = in;
        const auto text = meterText();
        if (text.output != shownMeters.output || text.clip != shownMeters.clip)
            repaint (outputLine);
        if (text.hit != shownMeters.hit || text.hitLevels != shownMeters.hitLevels)
            repaint (hitLines);
        shownMeters = text;
    }
    // When each band of the selected articulation's last strike peaked.
    if (bandEq != nullptr && bake != nullptr && ! shown.empty())
    {
        std::array<float, kExcitationBands> ms {};
        const auto& a = shown[(size_t) juce::jlimit (0, (int) shown.size() - 1, bandEq->selected())];
        const bool struck = processor.onsetPeaks (preset, a.part, (int) a.entry, ms);
        bandEq->peaks().setPeaks (ms, struck);
    }
}

void TuningPanel::save()
{
    if (bake == nullptr)
        return;
    const juce::String id = kPresets[(size_t) preset].id;
    chooser = std::make_unique<juce::FileChooser> (
        "Save the " + processor.presetName() + " tuning",
        juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile (id + ".tuning.json"), "*.json");
    chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles
                              | juce::FileBrowserComponent::warnAboutOverwriting,
                          [this, id] (const juce::FileChooser& fc) {
                              const auto file = fc.getResult();
                              if (file == juce::File() || bake == nullptr)
                                  return;
                              juce::String text;
                              if (stack) // the whole preset: a section per piece
                              {
                                  PartTunings t;
                                  for (int k = 0; k < partCount (preset); ++k)
                                      t[(size_t) k] = processor.tuning (preset, k);
                                  text = toJsonStack (preset, bakes, t, JucePlugin_Name);
                              }
                              else
                                  text = toJson (*bake, id, processor.tuning (preset), JucePlugin_Name);
                              if (! file.replaceWithText (text))
                                  juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Tuning not saved",
                                                                          "Could not write " + file.getFullPathName() + ".");
                          });
}

void TuningPanel::load()
{
    if (bake == nullptr)
        return;
    chooser = std::make_unique<juce::FileChooser> ("Load a tuning for " + processor.presetName(),
                                                   juce::File::getSpecialLocation (juce::File::userDocumentsDirectory), "*.json");
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                          [this] (const juce::FileChooser& fc) {
                              const auto file = fc.getResult();
                              if (file == juce::File() || bake == nullptr)
                                  return;
                              juce::String error;
                              if (stack) // the whole preset: every part
                              {
                                  PartTunings t;
                                  for (int k = 0; k < partCount (preset); ++k)
                                      t[(size_t) k] = processor.tuning (preset, k);
                                  error = fromJsonStack (file.loadFileAsString(), preset, bakes, t);
                                  if (error.isEmpty())
                                      for (int k = 0; k < partCount (preset); ++k)
                                          processor.setTuning (preset, k, t[(size_t) k]);
                              }
                              else
                              {
                                  Tuning t;
                                  error = fromJson (file.loadFileAsString(), *bake, kPresets[(size_t) preset].id, t);
                                  if (error.isEmpty())
                                      processor.setTuning (preset, t);
                              }
                              if (error.isNotEmpty())
                              {
                                  juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon,
                                                                          "Tuning file refused", error);
                                  return;
                              }
                              showValues();
                              if (modesShown)
                                  modesView->refresh();
                          });
}

} // namespace cymbalis::tuning
