#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include <juce_audio_processors/juce_audio_processors.h>
#include <array>
#include <tuple>
#include "PluginProcessor.h"
#include "Theme.h"

// colours of the hardware look (blued steel, amber windows, bone-coloured wave)
namespace Pal
{
    inline const juce::Colour bg      { 0xff15130f };
    inline const juce::Colour panel   { 0xff0b0907 };
    inline const juce::Colour line    { 0xff3a342c };
    inline const juce::Colour text    { 0xffd9cfbd };
    inline const juce::Colour dim     { 0xffb8ad99 };
    inline const juce::Colour accent  { 0xffffb84a }; // amber
    inline const juce::Colour wave    { 0xffc9bca3 };
}

// Everything of the editor sits on this fixed 1080 x 720 "rack", which is scaled as a whole
// (80 / 100 / 125 %), so layout and textures never have to care about the window size.
class Rack : public juce::Component
{
public:
    std::function<void (juce::Graphics&)> onPaint, onPaintOver;
    std::function<void()> onRightClick;   // right-click on the bare panel: window size
    void paint (juce::Graphics& g) override             { if (onPaint) onPaint (g); }
    void mouseDown (const juce::MouseEvent& e) override { if (e.mods.isPopupMenu() && onRightClick) onRightClick(); }
    void paintOverChildren (juce::Graphics& g) override { if (onPaintOver) onPaintOver (g); }
};

//==============================================================================
// Plain text value: drag up/down, Shift = fine, double-click to type, wheel.
// On/off and lists switch on click. Right-click: modulate with an LFO / modwheel, MIDI learn.
class ValueText : public juce::Component
{
public:
    ValueText (GlimtProcessor& proc, juce::RangedAudioParameter& p, const juce::String& labelText);

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    void mouseEnter (const juce::MouseEvent&) override { repaint(); }
    void mouseExit (const juce::MouseEvent&) override  { repaint(); }

    void setDimmed (bool d) { if (dimmed != d) { dimmed = d; repaint(); } }
    void setCompact (bool c) { compact = c; repaint(); } // second row: smaller text
    void setFader() { if (mode == Mode::knob) { mode = Mode::fader; repaint(); } }   // a vertical fader instead of a knob (the envelope)
    void noKnob() { if (mode == Mode::knob) { mode = Mode::window; repaint(); } } // the top strip has no room for knobs
    void tickMod();                                       // repaint while modulated / learning

    // Copy / paste a value (also between slots and Glimt instances: it goes through the clipboard)
    void copyValue();
    bool canPasteValue() const;
    void pasteValue();

private:
    void showEditor();
    void closeEditor (bool apply);
    void showMenu();

    GlimtProcessor& proc;
    int modIndex = -1;
    float lastOffset = 0.0f;
    bool lastLearning = false;

    juce::RangedAudioParameter& param;
    juce::ParameterAttachment attachment;
    juce::String label;
    bool discrete = false, dragging = false, dimmed = false, compact = false;
    float labelH() const { return compact ? 14.0f : 16.0f; }
    float labelGap() const { return compact ? 3.0f : 4.0f; }
    juce::Point<float> knobCentre() const;
    juce::Rectangle<float> editArea() const;   // where a value is typed
    float faderTop() const    { return labelH() + labelGap() + 11.0f; }
    float faderBottom() const { return controlArea().getY() - 12.0f; }
    float knobRadius() const { return 14.0f; }   // one size everywhere
    float valueH() const { return compact ? 22.0f : 26.0f; }

    // how the value is shown: a knob with its value under it, an amber window (notes and numbers),
    // an on/off key with a lamp, or a row of keys
    enum class Mode { window, toggle, segments, knob, fader };
    Mode mode = Mode::window;
    juce::StringArray segmentNames;
    juce::Rectangle<float> controlArea() const;
    int segmentAt (float x) const;
    int currentIndex() const;
    float dragNorm = 0.0f, lastY = 0.0f;
    std::unique_ptr<juce::TextEditor> editor;
};

//==============================================================================
class WaveformView : public juce::Component
{
public:
    WaveformView (GlimtProcessor&, int slot);

    void setSample (glimt::SamplePtr);
    void paint (juce::Graphics&) override;
    void resized() override { rebuildPeaks(); }
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;

    void tick(); // called ~30 times a second: repaints only when something changed

private:
    struct Handle
    {
        juce::RangedAudioParameter* param = nullptr;
        std::unique_ptr<juce::ParameterAttachment> attachment;
        bool top = false; // loop / scan handles sit at the top, start/end at the bottom
    };

    enum { hStart, hEnd, hLoopStart, hLoopEnd, hScanPos, hScanRange };   // Range: the edges of the scan window

    void rebuildPeaks();
    int waveW() const;
    float xFor (float norm) const;
    float yForLevel (float level) const;
    float valueOf (int i) const { return handles[(size_t) i].param->convertFrom0to1 (handles[(size_t) i].param->getValue()); }
    float handleX (int i) const;
    float raw (const char* base) const { return proc.apvts.getRawParameterValue (slotParamID (slot, base))->load(); }
    float rawGlobal (const char* id) const { return proc.apvts.getRawParameterValue (id)->load(); }
    glimt::EngineParams currentParams() const;
    int handleAt (juce::Point<float> p) const;

    void drawCrossfade (juce::Graphics&, const glimt::EngineParams&);
    void drawScan (juce::Graphics&, const glimt::EngineParams&);
    float scanCentre() const;                          // P kept inside Start..End
    float modOffset (int index) const { return index >= 0 ? proc.getModOffset (index) : 0.0f; }
    float snapToZero (float norm) const;

    GlimtProcessor& proc;
    const int slot;
    glimt::SamplePtr sample;
    std::vector<std::pair<float, float>> peaks;
    std::array<Handle, 6> handles; // start, end, loopStart, loopEnd, scanPos, scanRange
    int modPos = -1, modRange = -1; // modulation targets of Position and Range (for drawing where the window is now)
    float shownPos = 0.0f, shownRange = 0.0f; // their offsets as drawn: eased toward the real ones every frame, so the window glides
    juce::Image glassImage;         // the glass (dust, grain, sheen) drawn once and reused: it is costly and never changes
    float glassScale = 0.0f;
    int dragging = -1;
    float playPos = -1.0f;
    int builtWidth = -1;
    float lastHash = 0.0f;

    // the glowing outline of the wave is drawn once into an image (glow is costly), then reused
    juce::Image waveImage;
    float waveImageScale = 0.0f, peakNorm = 1.0f;
    void renderWaveImage (float scale);
};

//==============================================================================
// Buttons are hardware keys. Properties on a button change how it is drawn:
//   "window" = an amber display you click (preset name, file name)
//   "led"    = a key with a lamp that lights while it is on (tone, snap)
//   "icon"   = "undo" / "redo": an arrow instead of text
class FlatLook : public juce::LookAndFeel_V4
{
public:
    FlatLook();
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool over, bool down) override;
    void drawButtonText (juce::Graphics&, juce::TextButton&, bool over, bool down) override;
    juce::Font getTextButtonFont (juce::TextButton&, int) override;

    void drawPopupMenuBackground (juce::Graphics&, int width, int height) override;
    void drawPopupMenuItem (juce::Graphics&, const juce::Rectangle<int>& area, bool isSeparator, bool isActive, bool isHighlighted,
                            bool isTicked, bool hasSubMenu, const juce::String& text, const juce::String& shortcutKeyText,
                            const juce::Drawable* icon, const juce::Colour* textColour) override;
    juce::Font getPopupMenuFont() override { return theme::labelFont (14.0f); }
    void drawCallOutBoxBackground (juce::CallOutBox&, juce::Graphics&, const juce::Path&, juce::Image&) override;
};

//==============================================================================
// A backlit needle VU meter for the plugin's output (0 VU = -18 dBFS RMS).
class VuMeter : public juce::Component
{
public:
    explicit VuMeter (GlimtProcessor& p) : proc (p) { setInterceptsMouseClicks (false, false); }
    void paint (juce::Graphics&) override;
    void tick();   // ~30 times a second

private:
    static float angleFor (float vu);
    GlimtProcessor& proc;
    float vu = -20.0f;
};

//==============================================================================
// Everything of one slot: its strip (keys, play, volume, pan), waveform and controls.
class SlotPage : public juce::Component
{
public:
    SlotPage (GlimtProcessor&, int slot);

    void paint (juce::Graphics&) override;
    void resized() override;
    void setSample (glimt::SamplePtr s) { waveform.setSample (std::move (s)); waveform.repaint(); }
    void tick();

    static constexpr int stripH = 44; // top row, next to the slot tabs

private:
    ValueText& add (const char* base, const juce::String& label, bool global = false);

    struct Group
    {
        juce::String title;
        std::vector<ValueText*> items;
        int row = 0, col = 0, cols = 2;
        juce::Rectangle<int> area;
        bool visible = true;
        int weight = 1; // width share in its row
    };


    GlimtProcessor& proc;
    const int slot;
    WaveformView waveform;
    std::vector<std::unique_ptr<ValueText>> values;
    std::vector<ValueText*> strip;
    std::vector<Group> groups;
    int loopGroup = -1, scanGroup = -1, envGroup = -1;
    float lastEnvHash = -1.0f;
    juce::Rectangle<int> envPictureArea() const;
    ValueText* xfadeValue = nullptr;
    ValueText* blendValue = nullptr;
    bool lastScan = false;
    VuMeter vu { proc };          // after proc: it is built from it
    int outputGroup = -1;
    juce::Rectangle<int> waveBezel;
};

//==============================================================================
// A slot key: M (mute) at its start, a lamp lit while the slot sounds, letter and file name.
class SlotTab : public juce::Component, public juce::TooltipClient
{
public:
    SlotTab (GlimtProcessor&, int slot);

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseEnter (const juce::MouseEvent&) override { repaint(); }
    void mouseExit (const juce::MouseEvent&) override  { repaint(); }
    void tick();
    juce::String getTooltip() override;

    std::function<void (int)> onSelect, onOpen;
    bool selected = false;

private:
    static constexpr float buttonW = 22.0f;   // M and S, side by side at the start of the key
    static constexpr float buttonInset = 4.0f; // air between the key's left edge and M

    GlimtProcessor& proc;
    const int slot;
    juce::ParameterAttachment onAttachment;
    bool lastPlaying = false;
    int lastSolo = -1;
};

//==============================================================================
// One row of the modulation table: source, target, amount, remove.
class ModRowComp : public juce::Component
{
public:
    ModRowComp (GlimtProcessor&, const GlimtProcessor::RowInfo&);

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    // the same row after a preset load or undo: take its amount (unless it is being dragged)
    void sync (const GlimtProcessor::RowInfo& r)
    {
        if (isMouseButtonDown() || std::abs (r.amount - info.amount) < 1.0e-6f) return;
        info.amount = r.amount;
        repaint();
    }

private:
    void push() { proc.setModRow (info.row, info.source, info.target, info.amount); proc.markDirty(); repaint(); }
    void chooseSource();
    void chooseTarget();
    static constexpr float faderLeft = 414.0f, faderRight = 594.0f;   // the amount fader's travel
    juce::Rectangle<int> amountArea() const { return { 402, 0, 280, getHeight() }; }

    GlimtProcessor& proc;
    GlimtProcessor::RowInfo info;
    juce::TextButton sourceButton, targetButton, removeButton { "remove" };
    float dragStart = 0.0f;
};

//==============================================================================
// The LFO tab: four shared LFOs and the modulation table.
class LfoPage : public juce::Component
{
public:
    explicit LfoPage (GlimtProcessor&);

    void paint (juce::Graphics&) override;
    void resized() override;
    void refresh();   // rebuild the table from the processor
    void tick();

private:
    ValueText& add (const juce::String& id, const juce::String& label);

    GlimtProcessor& proc;
    std::vector<std::unique_ptr<ValueText>> values;
    std::array<juce::Rectangle<int>, glimt::numLfos> panels;
    std::array<std::array<ValueText*, 6>, glimt::numLfos> lfoValues {};   // shape, sync, rate, division, retrig, depth
    std::array<float, glimt::numLfos> lastDepths {};
    juce::Viewport viewport;
    juce::Component table;
    std::vector<std::unique_ptr<ModRowComp>> rows;
    juce::TextButton addButton { "+ add modulation" };
    juce::Rectangle<int> tableHeader;
    std::array<int, glimt::numLfos> lastShapes { -1, -1, -1, -1 };
    std::vector<std::tuple<int, int, int>> shownRows; // (row, source, target) to know when to rebuild
};

//==============================================================================
class LfoTab : public juce::Component
{
public:
    explicit LfoTab (GlimtProcessor& p) : proc (p) { setMouseCursor (juce::MouseCursor::PointingHandCursor); }
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override { if (onSelect) onSelect(); }
    void mouseEnter (const juce::MouseEvent&) override { repaint(); }
    void mouseExit (const juce::MouseEvent&) override  { repaint(); }
    std::function<void()> onSelect;
    bool selected = false;

private:
    GlimtProcessor& proc;
};

//==============================================================================
void keepKeyboardForHost (juce::Component&);   // see PluginEditor.cpp

class GlimtEditor : public juce::AudioProcessorEditor,
                    public juce::FileDragAndDropTarget,
                    private juce::ChangeListener,
                    private juce::Timer
{
public:
    explicit GlimtEditor (GlimtProcessor&);
    ~GlimtEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    void parentHierarchyChanged() override;

    bool isInterestedInFileDrag (const juce::StringArray&) override;
    void fileDragEnter (const juce::StringArray&, int, int) override { dragHover = true; repaint(); }
    void fileDragExit (const juce::StringArray&) override { dragHover = false; repaint(); }
    void filesDropped (const juce::StringArray&, int x, int y) override;

private:
    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    void timerCallback() override;
    void refreshFromProcessor();
    void selectSlot (int slot);
    void showLfoPage();
    void openChooser();
    void chooseSamplesFolder();
    void showPresetMenu();
    void askPresetName();
    void askRenamePreset();
    void askDeletePreset();
    void showToneSettings();
    void layoutRack();
    void paintRack (juce::Graphics&);
    void applyScale (float);
    int slot() const { return proc.getSelectedSlot(); }

    GlimtProcessor& proc;
    FlatLook look;

    juce::TextButton prevButton { juce::String::fromUTF8 ("\xe2\x80\xb9") }, nextButton { juce::String::fromUTF8 ("\xe2\x80\xba") },
                     fileButton, detectButton { "detect" };
    juce::TextButton presetPrev { juce::String::fromUTF8 ("\xe2\x80\xb9") }, presetNext { juce::String::fromUTF8 ("\xe2\x80\xba") },
                     presetButton, saveButton { "save" },
                     undoButton { "undo" }, redoButton { "redo" };
    juce::Label detectionLabel;
    // tuning helpers in the sample row: the reference tone (with its wave / level in a pop-up) and snap
    juce::TextButton toneButton { "tone" }, toneMenuButton { juce::String::fromUTF8 ("\xe2\x96\xbe") }, snapButton { "snap" };
    std::unique_ptr<juce::ButtonParameterAttachment> toneAttachment, snapAttachment;
    std::vector<std::unique_ptr<SlotPage>> pages;
    std::vector<std::unique_ptr<SlotTab>> tabs;
    std::unique_ptr<LfoPage> lfoPage;
    std::unique_ptr<LfoTab> lfoTab;
    bool showingLfo = false;
    std::unique_ptr<juce::FileChooser> chooser;

    juce::Rectangle<int> presetHeader, sampleHeader, pageArea, footerArea;
    juce::TextButton sizeButtons[3];
    static constexpr int numScales = 5;
    static constexpr float scales[numScales] = { 0.7f, 0.8f, 0.9f, 1.0f, 1.25f };
    static constexpr int sizeIndex[3] = { 1, 3, 4 };   // the SIZE keys: 80 / 100 / 125 %
    Rack rack;
    std::unique_ptr<juce::VBlankAttachment> vblank;   // drives the screens in step with the display's refresh
    juce::TooltipWindow tooltips { nullptr, 700 };   // the hints on keys and buttons (its own little window)
    bool dragHover = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (GlimtEditor)
};
