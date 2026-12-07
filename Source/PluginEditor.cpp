#include "PluginEditor.h"

namespace
{
    juce::Font font (float size)      { return theme::labelFont (size); }   // labels, titles, keys
    juce::Font valueFont (float size) { return theme::valueFont (size); }   // values in the amber windows
}

//==============================================================================
ValueText::ValueText (GlimtProcessor& pr, juce::RangedAudioParameter& p, const juce::String& labelText)
    : proc (pr),
      modIndex (pr.modTargetIndex (p.getParameterID())),
      param (p),
      attachment (p, [this] (float) { repaint(); }, &pr.undoManager),
      label (labelText)
{
    discrete = dynamic_cast<juce::AudioParameterBool*> (&p) != nullptr
            || dynamic_cast<juce::AudioParameterChoice*> (&p) != nullptr;

    // short names for the keys of small lists
    auto shortName = [] (const juce::String& s)
    {
        static const std::map<juce::String, juce::String> names {
            { "Low-pass", "LP" }, { "High-pass", "HP" }, { "Forward", "FWD" }, { "Ping-pong", "P-P" },
            { "Pitched", "PITCH" }, { "Fixed", "FIXED" }, { "Normal", "NORM" }, { "Scan", "SCAN" },
            { "Sine", "SIN" }, { "Triangle", "TRI" }, { "Random", "RND" }, { "Hz", "HZ" }, { "Tempo", "SYNC" } };
        const auto it = names.find (s);
        return it != names.end() ? it->second : s.toUpperCase().substring (0, 5);
    };

    if (dynamic_cast<juce::AudioParameterBool*> (&p) != nullptr && p.getParameterID().endsWith ("_sync"))
    {
        mode = Mode::segments;                      // an LFO's clock: Hz or the host tempo
        segmentNames.addArray ({ "HZ", "SYNC" });
    }
    else if (dynamic_cast<juce::AudioParameterBool*> (&p) != nullptr)
        mode = Mode::toggle;
    else if (auto* c = dynamic_cast<juce::AudioParameterChoice*> (&p); c != nullptr && c->choices.size() <= 3)
    {
        mode = Mode::segments;
        for (auto& ch : c->choices) segmentNames.add (shortName (ch));
    }
    else if (auto* ip = dynamic_cast<juce::AudioParameterInt*> (&p); ip != nullptr && ip->getRange().getLength() <= 2)
    {
        mode = Mode::segments;
        discrete = true;
        for (int v = ip->getRange().getStart(); v <= ip->getRange().getEnd(); ++v) segmentNames.add (juce::String (v));
    }

    // a continuous value is a knob; notes and MIDI numbers stay in an amber window (a knob is no way to pick "C4")
    if (mode == Mode::window && ! discrete)
    {
        const auto id = p.getParameterID();
        const auto bare = id.length() > 2 && id[1] == '_' ? id.substring (2) : id;
        const bool number = bare == ParamIDs::root || bare == ParamIDs::keyLo || bare == ParamIDs::keyHi
                         || bare == ParamIDs::velLo || bare == ParamIDs::velHi;
        if (! number) mode = Mode::knob;
    }

    setMouseCursor (discrete ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::UpDownResizeCursor);
    setRepaintsOnMouseActivity (true);
    attachment.sendInitialUpdate();
}

juce::Point<float> ValueText::knobCentre() const
{
    return { getWidth() * 0.5f, labelH() + labelGap() + knobRadius() + theme::knobDots };
}

juce::Rectangle<float> ValueText::controlArea() const
{
    auto b = getLocalBounds().toFloat();
    b.removeFromTop (labelH() + labelGap());   // air between the engraved name and the control
    if (mode == Mode::fader)
        return { 2.0f, (float) getHeight() - 17.0f, getWidth() - 4.0f, 15.0f };   // the number under the fader
    if (mode == Mode::knob)
    {
        // the number under the knob (also where the value is typed)
        const float y = knobCentre().y + knobRadius() + theme::knobDots + 4.0f;   // a little air under the dots
        return { 2.0f, y, getWidth() - 4.0f, compact ? 13.0f : 15.0f };
    }
    b = b.removeFromTop (valueH());
    auto centred = [&b] (float w) { return b.withSizeKeepingCentre (juce::jmin (b.getWidth(), w), b.getHeight()); };
    if (mode == Mode::window) return centred (compact ? 70.0f : 84.0f);
    if (mode == Mode::toggle)   return centred (compact ? 54.0f : 60.0f).withTrimmedBottom (theme::keyDepth);
    if (mode == Mode::segments)
    {
        // each key as wide as its longest name needs (condensed caps are about half an em wide)
        int longest = 1;
        for (auto& n : segmentNames) longest = juce::jmax (longest, n.length());
        const float px = compact ? 10.5f : 11.5f;
        const float need = juce::jmax (26.0f, (float) longest * px * 0.58f + 20.0f);   // room on both sides of the name
        return centred (need * (float) segmentNames.size()).withTrimmedBottom (theme::keyDepth);
    }
    return b;
}

juce::Rectangle<float> ValueText::editArea() const
{
    // typing: a window over the number. Under a knob the number line is thin, so the window is a full-height
    // one (as tall as the other value windows) sitting on the cell's bottom edge; it may cover the lowest dots
    if (mode != Mode::knob && mode != Mode::fader) return controlArea();
    const auto a = controlArea();
    const float h = valueH();
    return juce::Rectangle<float> (juce::jmin (a.getWidth(), compact ? 64.0f : 74.0f), h)
               .withCentre ({ a.getCentreX(), (float) getHeight() - h * 0.5f });
}

int ValueText::currentIndex() const
{
    if (auto* c = dynamic_cast<juce::AudioParameterChoice*> (&param)) return c->getIndex();
    if (auto* ip = dynamic_cast<juce::AudioParameterInt*> (&param))   return ip->get() - ip->getRange().getStart();
    if (auto* bp = dynamic_cast<juce::AudioParameterBool*> (&param))  return bp->get() ? 1 : 0;
    return 0;
}

int ValueText::segmentAt (float x) const
{
    const auto a = controlArea();
    if (segmentNames.isEmpty() || a.getWidth() <= 0.0f) return -1;
    return juce::jlimit (0, segmentNames.size() - 1, (int) ((x - a.getX()) / (a.getWidth() / (float) segmentNames.size())));
}

void ValueText::paint (juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat();

    g.setColour (Pal::dim);
    g.setFont (font (compact ? 10.5f : 11.5f).withExtraKerningFactor (0.1f));
    g.drawText (label.toUpperCase(), b.removeFromTop (labelH()), juce::Justification::centred, false);

    if (editor != nullptr)
    {
        if (mode == Mode::knob)
            theme::drawKnob (g, knobCentre(), knobRadius(), param.getValue(), true);
        if (mode == Mode::fader)
            theme::drawVFader (g, getWidth() * 0.5f, faderTop(), faderBottom(), param.getValue(), param.getParameterID().hashCode());
        theme::drawWindow (g, editArea(), true);
        return;
    }

    const auto area = controlArea();
    const float off = modIndex >= 0 ? juce::jlimit (-1.0f, 1.0f, proc.getModOffset (modIndex)) : 0.0f;

    if (mode == Mode::toggle)
    {
        const bool on = param.getValue() > 0.5f;
        theme::drawKey (g, area, on, isMouseOver(), 3.0f, param.getParameterID().hashCode());
        const auto face = area.translated (0.0f, on ? theme::keyDepth - 1.0f : 0.0f);
        theme::drawLed (g, { face.getX() + 10.0f, face.getCentreY() }, on && ! dimmed);
        g.setFont (font (compact ? 11.0f : 12.0f).withExtraKerningFactor (0.08f));
        theme::drawGlowText (g, on ? "ON" : "OFF", face.withTrimmedLeft (17.0f), juce::Justification::centred,
                             on && ! dimmed ? theme::amber : theme::keyText.withAlpha (dimmed ? 0.5f : 1.0f), on && ! dimmed ? 0.8f : 0.0f);
    }
    else if (mode == Mode::segments)
    {
        const int n = segmentNames.size(), cur = currentIndex();
        const float each = area.getWidth() / (float) juce::jmax (1, n);
        for (int i = 0; i < n; ++i)
        {
            auto r = area.withX (area.getX() + each * (float) i).withWidth (each + (i < n - 1 ? 1.0f : 0.0f));
            const bool in = i == cur;
            theme::drawKey (g, r, in, isMouseOver() && segmentAt ((float) getMouseXYRelative().x) == i, 2.0f, param.getParameterID().hashCode() + i * 31);
            g.setFont (font (compact ? 10.5f : 11.5f).withExtraKerningFactor (0.06f));
            theme::drawGlowText (g, segmentNames[i], r.translated (0.0f, in ? theme::keyDepth - 1.0f : 0.0f), juce::Justification::centred,
                                 in ? (dimmed ? theme::amberOff : theme::amber) : theme::keyText.withAlpha (dimmed ? 0.5f : 0.9f), in && ! dimmed ? 0.8f : 0.0f);
        }
    }
    else if (mode == Mode::knob || mode == Mode::fader)
    {
        // the knob; the number under it: dim at the default, bright when set, glowing when modulated.
        // Modulated, an arc runs from the set value to where the modulation pushes it right now
        const float base = param.getValue();
        const bool atDefault = std::abs (base - param.getDefaultValue()) < 0.0005f;
        const float now = juce::jlimit (0.0f, 1.0f, base + off);
        if (mode == Mode::fader)
            theme::drawVFader (g, getWidth() * 0.5f, faderTop(), faderBottom(), base, param.getParameterID().hashCode(),
                               off != 0.0f && ! dimmed ? base : -1.0f, off != 0.0f && ! dimmed ? now : -1.0f);
        else
            theme::drawKnob (g, knobCentre(), knobRadius(), base, ! atDefault && ! dimmed,
                             off != 0.0f && ! dimmed ? base : -1.0f, off != 0.0f && ! dimmed ? now : -1.0f);
        if (mode == Mode::knob && (dragging || isMouseOver()))
        {
            g.setColour (theme::amber.withAlpha (0.12f));
            g.drawEllipse (juce::Rectangle<float> (knobRadius() * 2.0f + 2.0f, knobRadius() * 2.0f + 2.0f).withCentre (knobCentre()), 1.0f);
        }
        const auto colour = dimmed ? theme::amberOff : (atDefault && off == 0.0f ? theme::amberDim : theme::amber);
        const float glow = dimmed || (atDefault && off == 0.0f) ? 0.0f : (off != 0.0f ? 1.4f : 0.9f);
        const auto text = param.getCurrentValueAsText();
        const auto textArea = area.reduced (1.0f, 0.0f);
        float px = compact ? 12.5f : 14.0f;
        for (; px > 9.0f; px -= 0.5f)
        {
            juce::GlyphArrangement ga;
            ga.addLineOfText (valueFont (px), text, 0.0f, 0.0f);
            if (ga.getBoundingBox (0, -1, true).getWidth() <= textArea.getWidth()) break;
        }
        g.setFont (valueFont (px));
        theme::drawGlowText (g, text, textArea, juce::Justification::centred, colour, glow);
    }
    else
    {
        // the window: dim when the value is at its default, bright when set, glowing when modulated
        theme::drawWindow (g, area, dragging || isMouseOver());
        const bool atDefault = std::abs (param.getValue() - param.getDefaultValue()) < 0.0005f;
        const auto colour = dimmed ? theme::amberOff : (atDefault && off == 0.0f ? theme::amberDim : theme::amber);
        const float glow = dimmed || (atDefault && off == 0.0f) ? 0.0f : (off != 0.0f ? 1.4f : 0.9f);
        const auto text = param.getCurrentValueAsText();
        // (a modulatable window carries its row of lamps at the bottom: the text sits 2 px higher)
        const auto textArea = area.reduced (compact ? 6.0f : 8.0f, 0.0f).translated (0.0f, modIndex >= 0 ? -1.0f : 1.0f);
        float px = compact ? 14.0f : 17.0f;
        for (; px > 10.0f; px -= 0.5f)
        {
            juce::GlyphArrangement ga;
            ga.addLineOfText (valueFont (px), text, 0.0f, 0.0f);
            if (ga.getBoundingBox (0, -1, true).getWidth() <= textArea.getWidth()) break;
        }
        g.setFont (valueFont (px));
        theme::drawGlowText (g, text, textArea, juce::Justification::centredLeft, colour, glow);

        // a row of little lamps along the window's bottom edge: engraved when still, lit from where the value
        // is set to where modulation takes it (Pan: the middle one marks C)
        if (modIndex >= 0)
        {
            const auto pid = param.getParameterID();
            const auto bare = pid.length() > 2 && pid[1] == '_' ? pid.substring (2) : pid;
            const bool isGain = bare == ParamIDs::gain;
            const bool bipolar = bare == ParamIDs::pan || isGain;   // the middle lamp is C for Pan, 0 dB for Volume
            // Volume's range is -48..+12 dB: the row is drawn with 0 dB in the middle (cuts to the left, boosts to the right)
            const float zero = isGain ? param.convertTo0to1 (0.0f) : 0.5f;
            auto toRow = [isGain, zero] (float n)
            {
                if (! isGain) return n;
                return n <= zero ? 0.5f * n / zero : 0.5f + 0.5f * (n - zero) / (1.0f - zero);
            };
            const float base = toRow (param.getValue()), now = toRow (juce::jlimit (0.0f, 1.0f, param.getValue() + off));
            const float x0 = area.getX() + (compact ? 7.0f : 9.0f), x1 = area.getRight() - (compact ? 7.0f : 9.0f);
            const float y = area.getBottom() - 3.6f;
            for (int i = 0; i <= 10; ++i)
            {
                const float t = (float) i / 10.0f;
                const auto dot = juce::Rectangle<float> (2.2f, 2.2f).withCentre ({ x0 + (x1 - x0) * t, y });
                const float k = off != 0.0f && ! dimmed ? theme::markLight (t, base, now) : 0.0f;
                theme::drawLampHalo (g, dot, k, 3.5f);
                g.setColour (k > 0.0f ? theme::markColour (k)
                                      : juce::Colour (0xff968c7a).withAlpha (bipolar && i == 5 ? 0.6f : 0.3f));
                g.fillEllipse (dot);
            }
        }
    }

    // MIDI: "learn" while waiting for a controller, the CC number once mapped
    const auto id = param.getParameterID();
    juce::String midiText;
    if (proc.isLearning (id))                    midiText = "LEARN";
    else if (const int cc = proc.getMidiCC (id); cc >= 0) midiText = "CC" + juce::String (cc);
    if (midiText.isNotEmpty())
    {
        g.setFont (font (9.5f).withExtraKerningFactor (0.08f));
        g.setColour (proc.isLearning (id) ? theme::amber : Pal::dim.withAlpha (0.8f));
        g.drawText (midiText, getLocalBounds().toFloat().removeFromTop (labelH()), juce::Justification::centredRight, false);
        if (proc.isLearning (id))
        {
            g.setColour (theme::amber.withAlpha (0.5f));
            g.drawRoundedRectangle (controlArea().expanded (1.5f), 3.0f, 1.0f);
        }
    }
}

void ValueText::tickMod()
{
    const float off = modIndex >= 0 ? proc.getModOffset (modIndex) : 0.0f;
    const bool learning = proc.isLearning (param.getParameterID());
    // also when modulation starts or stops exactly: the lamps and the glow switch on / off with it
    if (std::abs (off - lastOffset) > 0.002f || (off == 0.0f) != (lastOffset == 0.0f) || learning != lastLearning)
    {
        lastOffset = off;
        lastLearning = learning;
        repaint();
    }
}

//==============================================================================
// The keyboard belongs to the host. FL Studio plays notes from the computer keyboard, REAPER has its
// shortcuts: a click on Glimt must not take the keys away. JUCE buttons want the keyboard by default,
// so every component here is told not to (except text fields while a value is being typed).
void keepKeyboardForHost (juce::Component& c)
{
    if (dynamic_cast<juce::TextEditor*> (&c) == nullptr)
    {
        c.setWantsKeyboardFocus (false);
        c.setMouseClickGrabsKeyboardFocus (false);
    }
    for (auto* child : c.getChildren())
        keepKeyboardForHost (*child);
}

//==============================================================================
// Copy / paste. The clipboard holds "Glimt value", the parameter's name without the slot, and the value as text.
// A value goes onto the same setting in any slot, or onto another setting with the same kind of unit
// (a time onto a time, a frequency onto a frequency, % onto %...)
namespace
{
    const juce::String clipTag = "Glimt value";

    juce::String bareID (const juce::String& id)
    {
        return id.length() > 2 && id[1] == '_' ? id.substring (2) : id;
    }

    juce::String unitKind (const juce::String& text)
    {
        const auto t = text.trim();
        if (t.isEmpty()) return {};
        const auto first = juce::CharacterFunctions::toUpperCase (t[0]);
        const auto rest = t.substring (1);
        if ((first == 'L' || first == 'R' || first == 'C') && rest.containsOnly ("0123456789.")) return "pan";   // C, L20, R35
        if (juce::String ("ABCDEFG").containsChar (first) && t.containsAnyOf ("0123456789")) return "note";       // C3, F#-1
        const auto u = t.containsChar (' ') ? t.fromLastOccurrenceOf (" ", false, false) : juce::String();
        if (u == "ms" || u == "s") return "time";
        if (u == "Hz" || u == "kHz") return "freq";
        return u.isEmpty() ? "number" : u;   // %, st, c, dB, oct
    }
}

void ValueText::copyValue()
{
    juce::SystemClipboard::copyTextToClipboard (clipTag + "\n" + bareID (param.getParameterID()) + "\n"
                                                + param.getCurrentValueAsText());
}

bool ValueText::canPasteValue() const
{
    const auto lines = juce::StringArray::fromLines (juce::SystemClipboard::getTextFromClipboard());
    if (lines.size() < 3 || lines[0] != clipTag) return false;
    if (lines[1] == bareID (param.getParameterID())) return true;
    if (mode != Mode::window && mode != Mode::knob && mode != Mode::fader) return false;   // switches take only their own kind
    return unitKind (lines[2]) == unitKind (param.getCurrentValueAsText());
}

void ValueText::pasteValue()
{
    if (! canPasteValue()) return;
    const auto lines = juce::StringArray::fromLines (juce::SystemClipboard::getTextFromClipboard());
    const float norm = juce::jlimit (0.0f, 1.0f, param.getValueForText (lines[2]));
    attachment.setValueAsCompleteGesture (param.convertFrom0to1 (norm));
}

void ValueText::showMenu()
{
    const auto id = param.getParameterID();
    juce::PopupMenu m;

    if (modIndex >= 0)
    {
        juce::PopupMenu with;
        const bool perNote = proc.canModulatePerNote (modIndex);
        for (const int s : glimt::sourceMenuOrder)
        {
            if (s == glimt::srcVelocity) with.addSeparator();   // per note: a value for every note
            if (glimt::isNoteSource (s) && ! perNote) continue;
            with.addItem (100 + s, glimt::sourceNames[s]);
        }
        m.addSubMenu ("Modulate with", with);

        for (const auto& r : proc.getModRows())
            if (r.target == modIndex && r.source >= 0)
                m.addItem (200 + r.row, "Remove " + juce::String (glimt::sourceNames[r.source])
                                         + " (" + (r.amount >= 0 ? "+" : "") + juce::String (juce::roundToInt (r.amount * 100.0f)) + " %)");
        m.addSeparator();
    }

    m.addItem (3, "Copy value");
    m.addItem (4, "Paste value", canPasteValue());
    m.addSeparator();

    const int cc = proc.getMidiCC (id);
    m.addItem (1, proc.isLearning (id) ? "Cancel MIDI Learn" : "MIDI Learn");
    if (cc >= 0) m.addItem (2, "Forget MIDI (CC " + juce::String (cc) + ")");

    juce::Component::SafePointer<ValueText> safe (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this), [safe, id] (int result)
    {
        if (safe == nullptr || result == 0) return;
        auto& pr = safe->proc;
        if (result == 1)       { if (pr.isLearning (id)) pr.cancelMidiLearn(); else pr.startMidiLearn (id); }
        else if (result == 2)  pr.forgetMidi (id);
        else if (result == 3)  safe->copyValue();
        else if (result == 4)  safe->pasteValue();
        else if (result >= 200) pr.removeModRow (result - 200);
        else if (result >= 100) pr.addModRow (result - 100, safe->modIndex, 0.25f);
        safe->repaint();
    });
}

void ValueText::resized()
{
    if (editor != nullptr) editor->setBounds (editArea().reduced (1.0f, 1.0f).toNearestInt());
}

void ValueText::mouseDown (const juce::MouseEvent& e)
{
    if (editor != nullptr) return;
    if (e.mods.isPopupMenu()) { showMenu(); return; }

    if (mode == Mode::segments)
    {
        const int i = segmentAt (e.position.x);
        if (i < 0 || ! controlArea().expanded (2.0f).contains (e.position)) return;
        if (auto* ip = dynamic_cast<juce::AudioParameterInt*> (&param))
            attachment.setValueAsCompleteGesture ((float) (ip->getRange().getStart() + i));
        else
            attachment.setValueAsCompleteGesture ((float) i);
        return;
    }

    if (discrete)
    {
        if (auto* b = dynamic_cast<juce::AudioParameterBool*> (&param))
            attachment.setValueAsCompleteGesture (b->get() ? 0.0f : 1.0f);
        else if (auto* c = dynamic_cast<juce::AudioParameterChoice*> (&param))
            attachment.setValueAsCompleteGesture ((float) ((c->getIndex() + 1) % c->choices.size()));
        return;
    }

    if (e.mods.isAltDown()) // Alt-click = back to default
    {
        attachment.setValueAsCompleteGesture (param.convertFrom0to1 (param.getDefaultValue()));
        return;
    }

    dragNorm = param.getValue();
    lastY = e.position.y;
    dragging = true;
    attachment.beginGesture();
    repaint();
}

void ValueText::mouseDrag (const juce::MouseEvent& e)
{
    if (! dragging) return;

    const float dy = e.position.y - lastY;
    lastY = e.position.y;
    // a fader's cap follows the mouse; knobs and windows: 200 px for the whole range
    const float travel = mode == Mode::fader ? juce::jmax (20.0f, faderBottom() - faderTop()) : 200.0f;
    const float sens = e.mods.isShiftDown() ? 0.0006f : 1.0f / travel;
    dragNorm = juce::jlimit (0.0f, 1.0f, dragNorm - dy * sens);
    attachment.setValueAsPartOfGesture (param.convertFrom0to1 (dragNorm));
}

void ValueText::mouseUp (const juce::MouseEvent&)
{
    if (! dragging) return;
    dragging = false;
    attachment.endGesture();
    repaint();
}

void ValueText::mouseDoubleClick (const juce::MouseEvent&)
{
    if (! discrete) showEditor();
}

void ValueText::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    if (discrete || editor != nullptr || w.deltaY == 0.0f) return;

    if (auto* ip = dynamic_cast<juce::AudioParameterInt*> (&param))
    {
        attachment.setValueAsCompleteGesture ((float) (ip->get() + (w.deltaY > 0 ? 1 : -1)));
        return;
    }

    const float step = e.mods.isShiftDown() ? 0.01f : 0.06f;
    const float norm = juce::jlimit (0.0f, 1.0f, param.getValue() + w.deltaY * step);
    attachment.setValueAsCompleteGesture (param.convertFrom0to1 (norm));
}

void ValueText::showEditor()
{
    editor = std::make_unique<juce::TextEditor>();
    editor->setFont (valueFont (mode == Mode::knob || mode == Mode::fader ? (compact ? 12.5f : 14.0f) : (compact ? 13.0f : 16.0f)));
    editor->setColour (juce::TextEditor::backgroundColourId, juce::Colours::transparentBlack);
    editor->setColour (juce::TextEditor::textColourId, theme::amber);
    editor->setColour (juce::TextEditor::outlineColourId, juce::Colours::transparentBlack);
    editor->setColour (juce::TextEditor::focusedOutlineColourId, juce::Colours::transparentBlack);
    editor->setIndents (4, 0);
    editor->setBorder ({});   // no extra frame inside the window: the text needs all of its height
    editor->setJustification (mode == Mode::knob || mode == Mode::fader ? juce::Justification::centred : juce::Justification::centredLeft);
    editor->setColour (juce::TextEditor::highlightColourId, Pal::accent.withAlpha (0.35f));
    editor->setColour (juce::CaretComponent::caretColourId, Pal::accent);
    editor->setText (param.getCurrentValueAsText(), false);
    editor->selectAll();
    editor->onReturnKey = [this] { closeEditor (true); };
    editor->onEscapeKey = [this] { closeEditor (false); };
    editor->onFocusLost = [this] { closeEditor (true); };
    addAndMakeVisible (*editor);
    resized();
    editor->grabKeyboardFocus();
    repaint();
}

void ValueText::closeEditor (bool apply)
{
    if (editor == nullptr) return;

    auto* ed = editor.release();
    ed->onReturnKey = nullptr;
    ed->onEscapeKey = nullptr;
    ed->onFocusLost = nullptr;

    if (apply)
    {
        const float norm = param.getValueForText (ed->getText());
        attachment.setValueAsCompleteGesture (param.convertFrom0to1 (juce::jlimit (0.0f, 1.0f, norm)));
    }

    ed->setVisible (false);
    removeChildComponent (ed);
    juce::MessageManager::callAsync ([ed] { delete ed; });
    juce::Component::unfocusAllComponents();   // the value is in: the keys go back to the host
    repaint();
}

//==============================================================================
WaveformView::WaveformView (GlimtProcessor& p, int slotIndex) : proc (p), slot (slotIndex)
{
    const char* ids[] = { ParamIDs::start, ParamIDs::end, ParamIDs::loopStart, ParamIDs::loopEnd, ParamIDs::scanPos, ParamIDs::scanRange };
    for (size_t i = 0; i < handles.size(); ++i)
    {
        auto& h = handles[i];
        h.param = proc.apvts.getParameter (slotParamID (slot, ids[i]));
        h.top = i >= 2;
        h.attachment = std::make_unique<juce::ParameterAttachment> (*h.param, [this] (float) { repaint(); }, &proc.undoManager);
    }
    modPos   = proc.modTargetIndex (slotParamID (slot, ParamIDs::scanPos));
    modRange = proc.modTargetIndex (slotParamID (slot, ParamIDs::scanRange));
}

void WaveformView::setSample (glimt::SamplePtr s)
{
    if (s == sample) return;
    sample = std::move (s);
    rebuildPeaks();
    repaint();
}

void WaveformView::rebuildPeaks()
{
    peaks.clear();
    const int w = waveW();
    builtWidth = w;
    if (sample == nullptr || w <= 0) return;

    const int N = sample->length();
    peaks.resize ((size_t) w);
    float biggest = 0.0001f;

    for (int x = 0; x < w; ++x)
    {
        const int a = (int) ((juce::int64) x * N / w);
        const int b = juce::jmax (a + 1, (int) ((juce::int64) (x + 1) * N / w));
        float mn = 0.0f, mx = 0.0f;
        for (int i = a; i < b && i < N; ++i)
        {
            const float l = sample->left[(size_t) i], r = sample->right[(size_t) i];
            mn = juce::jmin (mn, l, r);
            mx = juce::jmax (mx, l, r);
        }
        peaks[(size_t) x] = { mn, mx };
        biggest = juce::jmax (biggest, mx, -mn);
    }

    // show quiet ambient material at a readable size
    const float scale = 1.0f / biggest;
    peakNorm = scale;
    for (auto& pk : peaks) { pk.first *= scale; pk.second *= scale; }
    waveImage = {};
}

void WaveformView::renderWaveImage (float scale)
{
    const int w = juce::jmax (1, getWidth()), h = juce::jmax (1, getHeight());
    const int pw = juce::roundToInt ((float) w * scale), ph = juce::roundToInt ((float) h * scale);
    waveImage = juce::Image (juce::Image::ARGB, pw, ph, true);
    waveImageScale = scale;
    if (sample == nullptr || peaks.empty()) return;

    // peaks per real screen pixel (two per point on Retina), straight from the sample
    const int N = sample->length();
    std::vector<float> hi ((size_t) pw), lo ((size_t) pw);
    for (int x = 0; x < pw; ++x)
    {
        const int a = (int) ((juce::int64) x * N / pw);
        const int b = juce::jmax (a + 1, (int) ((juce::int64) (x + 1) * N / pw));
        float mn = 0.0f, mx = 0.0f;
        for (int i = a; i < b && i < N; ++i)
        {
            mn = juce::jmin (mn, sample->left[(size_t) i], sample->right[(size_t) i]);
            mx = juce::jmax (mx, sample->left[(size_t) i], sample->right[(size_t) i]);
        }
        hi[(size_t) x] = mx * peakNorm;
        lo[(size_t) x] = mn * peakNorm;
    }

    // the outline: the loudest point over a few pixels, then softened, so dense or short
    // sounds give a smooth readable shape instead of stairs or hair
    const int reach = juce::roundToInt (2.0f * scale), soften = juce::roundToInt (2.0f * scale);
    auto envelope = [&] (const std::vector<float>& v, bool top)
    {
        std::vector<float> m ((size_t) pw), out ((size_t) pw);
        for (int x = 0; x < pw; ++x)
        {
            float e = 0.0f;
            for (int k = juce::jmax (0, x - reach); k <= juce::jmin (pw - 1, x + reach); ++k)
                e = top ? juce::jmax (e, v[(size_t) k]) : juce::jmin (e, v[(size_t) k]);
            m[(size_t) x] = e;
        }
        for (int x = 0; x < pw; ++x)
        {
            float sum = 0.0f; int n = 0;
            for (int k = juce::jmax (0, x - soften); k <= juce::jmin (pw - 1, x + soften); ++k) { sum += m[(size_t) k]; ++n; }
            out[(size_t) x] = sum / (float) n;
        }
        return out;
    };
    const auto top = envelope (hi, true), bot = envelope (lo, false);

    juce::Graphics g (waveImage);
    g.addTransform (juce::AffineTransform::scale (scale));
    const float mid = (float) h * 0.5f, amp = (float) h * 0.44f;
    auto X = [&] (int x) { return ((float) x + 0.5f) / scale; };

    juce::Path outline;
    for (int x = 0; x < pw; ++x)
    {
        const float y = mid - top[(size_t) x] * amp;
        if (x == 0) outline.startNewSubPath (X (x), y); else outline.lineTo (X (x), y);
    }
    for (int x = pw; x-- > 0;)
        outline.lineTo (X (x), mid - bot[(size_t) x] * amp + 0.5f);
    outline.closeSubPath();

    // the body of the sound: a clean fill, a little brighter towards the middle line
    juce::ColourGradient body (Pal::wave.withAlpha (0.08f), 0.0f, mid - amp, Pal::wave.withAlpha (0.08f), 0.0f, mid + amp, false);
    body.addColour (0.5, Pal::wave.withAlpha (0.2f));
    g.setGradientFill (body);
    g.fillPath (outline);
    theme::strokeGlow (g, outline, juce::Colour (0xffe2d6bd), 1.3f);
}

int WaveformView::waveW() const
{
    return juce::jmax (1, getWidth());
}

float WaveformView::xFor (float norm) const
{
    return norm * (float) (waveW() - 1);
}

float WaveformView::yForLevel (float level) const
{
    const float H = (float) getHeight();
    return H * 0.12f + (1.0f - juce::jlimit (0.0f, 1.0f, level)) * H * 0.76f;
}

glimt::EngineParams WaveformView::currentParams() const
{
    glimt::EngineParams p;
    p.start = raw (ParamIDs::start);         p.end = raw (ParamIDs::end);
    p.loopStart = raw (ParamIDs::loopStart); p.loopEnd = raw (ParamIDs::loopEnd);
    p.loopOn = raw (ParamIDs::loopOn) > 0.5f;
    p.pingPong = raw (ParamIDs::loopMode) > 0.5f;
    p.reverse = raw (ParamIDs::reverse) > 0.5f;
    p.xfade = raw (ParamIDs::xfade);
    p.scan = raw (ParamIDs::playMode) > 0.5f;
    p.scanPos = raw (ParamIDs::scanPos);     p.scanRange = raw (ParamIDs::scanRange);
    p.scanRandom = raw (ParamIDs::scanRnd);
    return p;
}

void WaveformView::paint (juce::Graphics& g)
{
    if (builtWidth != waveW()) rebuildPeaks();

    const auto b = getLocalBounds().toFloat();
    const float H = b.getHeight();
    const float W = (float) waveW();

    // the screen: dark glass with a dotted grid and a dashed centre line
    g.setColour (juce::Colour (0xff050403));
    g.fillRect (b);
    theme::drawGrid (g, b, 44.0f, 28.0f);
    {
        juce::Path centre;
        centre.startNewSubPath (0.0f, H * 0.5f);
        centre.lineTo (W, H * 0.5f);
        juce::Path dashed;
        const float dashes[] = { 2.0f, 4.0f };
        juce::PathStrokeType (1.0f).createDashedStroke (dashed, centre, dashes, 2);
        g.setColour (Pal::wave.withAlpha (0.12f));
        g.fillPath (dashed);
    }

    if (proc.isLoading (slot))
    {
        // a long file is being read: the old picture would be misleading
        g.setFont (valueFont (19.0f));
        theme::drawGlowText (g, "LOADING " + proc.getCurrentFile (slot).getFileName().toUpperCase() + "...", b,
                             juce::Justification::centred, theme::amber, 0.8f);
        theme::drawGlass (g, b, 3);
        return;
    }

    if (sample == nullptr || peaks.empty())
    {
        const auto missing = proc.getMissingFile (slot);
        if (missing != juce::File())
        {
            g.setFont (valueFont (19.0f));
            theme::drawGlowText (g, "FILE NOT FOUND: " + missing.getFileName().toUpperCase(), b.withTrimmedBottom (b.getHeight() * 0.5f).withTrimmedTop (b.getHeight() * 0.2f),
                                 juce::Justification::centredBottom, theme::red, 1.0f);
            g.setFont (valueFont (14.0f));
            theme::drawGlowText (g, "CLICK THE FILE NAME ABOVE TO LOCATE IT,  OR RIGHT-CLICK THE PANEL TO SET YOUR SAMPLES FOLDER",
                                 b.withTrimmedTop (b.getHeight() * 0.55f).withHeight (24.0f), juce::Justification::centred, theme::amberDim, 0.0f);
            theme::drawGlass (g, b, 3);
            return;
        }
        g.setFont (valueFont (17.0f));
        theme::drawGlowText (g, "DROP A SOUND HERE, OR CLICK THE FILE NAME ABOVE", b, juce::Justification::centred, theme::amberDim, 0.0f);
        theme::drawGlass (g, b, 3);
        return;
    }

    const auto p = currentParams();
    float s = juce::jmin (p.start, p.end), e = juce::jmax (p.start, p.end);
    const float ls = juce::jlimit (s, e, juce::jmin (p.loopStart, p.loopEnd));
    const float le = juce::jlimit (s, e, juce::jmax (p.loopStart, p.loopEnd));
    const float xs = xFor (s), xe = xFor (e), xls = xFor (ls), xle = xFor (le);

    const bool showLoop = p.loopOn && ! p.scan;
    if (showLoop)
    {
        g.setColour (Pal::accent.withAlpha (0.05f));
        g.fillRect (xls, 0.0f, xle - xls, H);
    }
    if (showLoop) drawCrossfade (g, p);

    // the wave: a glowing outline, drawn once and reused
    const float scale = juce::jmax (1.0f, g.getInternalContext().getPhysicalPixelScaleFactor());
    if (! waveImage.isValid() || std::abs (waveImageScale - scale) > 0.01f
        || waveImage.getWidth() != juce::roundToInt ((float) getWidth() * scale))
        renderWaveImage (scale);
    g.setOpacity (1.0f);   // drawImage takes the alpha of the last colour (the faint grid): draw the wave at full strength
    g.drawImage (waveImage, b, juce::RectanglePlacement::stretchToFit);

    // darken outside the played region, and (with the loop on) the part after the loop
    // in playback direction, which is only heard once
    g.setColour (juce::Colour (0xff050403).withAlpha (0.6f));
    g.fillRect (0.0f, 0.0f, xs, H);
    g.fillRect (xe, 0.0f, W - xe, H);
    if (showLoop)
    {
        g.setColour (juce::Colour (0xff050403).withAlpha (0.35f));
        if (p.reverse) g.fillRect (xs, 0.0f, xls - xs, H);
        else           g.fillRect (xle, 0.0f, xe - xle, H);
    }

    if (p.scan) drawScan (g, p);

    // marker handles: S and E light, the loop and scan markers amber
    auto drawHandle = [&] (float x, bool top, const juce::String& letter, juce::Colour c)
    {
        g.setColour (c.withAlpha (0.85f));
        g.drawVerticalLine (juce::roundToInt (x), 0.0f, H);
        const float tabW = 14.0f, tabH = 14.0f;
        juce::Rectangle<float> tab (juce::jlimit (0.0f, W - tabW, x - tabW * 0.5f), top ? 0.0f : H - tabH, tabW, tabH);
        g.setColour (c);
        g.fillRect (tab);
        g.setColour (juce::Colour (0xff0b0907));
        g.setFont (valueFont (11.0f));
        g.drawText (letter, tab.translated (0.0f, 1.0f), juce::Justification::centred, false);
    };

    const juce::Colour light (0xffefe6d3);
    if (showLoop)
    {
        drawHandle (xls, true, "L", Pal::accent);
        drawHandle (xle, true, "L", Pal::accent);
    }
    if (p.scan)
    {
        // P outside Start..End stays where it was set, dimmed; the grains then sit at the nearest edge
        const float lo = juce::jmin (p.start, p.end), hi = juce::jmax (p.start, p.end);
        const bool inside = p.scanPos >= lo && p.scanPos <= hi;
        drawHandle (handleX (hScanPos), true, "P", inside ? Pal::accent : Pal::accent.withAlpha (0.4f));
    }
    drawHandle (xs, false, p.reverse ? "E" : "S", light);
    drawHandle (xe, false, p.reverse ? "S" : "E", light);

    if (playPos >= 0.0f)
    {
        const float x = (float) juce::roundToInt (xFor (playPos));
        g.setColour (juce::Colour (0xfffff3dc).withAlpha (0.18f));
        g.fillRect (x - 2.0f, 0.0f, 5.0f, H);
        g.setColour (juce::Colour (0xfffff3dc));
        g.fillRect (x - 0.5f, 0.0f, 1.5f, H);
    }

    // the glass over everything: rendered once at this size and pixel density, then just blitted
    const float sc = juce::jmax (1.0f, g.getInternalContext().getPhysicalPixelScaleFactor());
    const int gw = juce::roundToInt (b.getWidth() * sc), gh = juce::roundToInt (b.getHeight() * sc);
    if (glassImage.getWidth() != gw || glassImage.getHeight() != gh || glassScale != sc)
    {
        glassImage = juce::Image (juce::Image::ARGB, juce::jmax (1, gw), juce::jmax (1, gh), true);
        juce::Graphics gg (glassImage);
        gg.addTransform (juce::AffineTransform::scale (sc));
        theme::drawGlass (gg, b, 11);
        glassScale = sc;
    }
    g.drawImageTransformed (glassImage, juce::AffineTransform::scale (1.0f / sc));
}

// Scan: the centre (P), how far the LFO reaches around it, and where random centres can land.
float WaveformView::scanCentre() const
{
    const float s = juce::jmin (valueOf (hStart), valueOf (hEnd)), e = juce::jmax (valueOf (hStart), valueOf (hEnd));
    return juce::jlimit (s, e, valueOf (hScanPos));
}

void WaveformView::drawScan (juce::Graphics& g, const glimt::EngineParams& p)
{
    const float H = (float) getHeight();
    const float s = juce::jmin (p.start, p.end), e = juce::jmax (p.start, p.end);
    const float centre = juce::jlimit (s, e, p.scanPos);     // Position is on the whole sample
    const float half = p.scanRange * 0.5f;
    const float x0 = xFor (juce::jmax (s, centre - half)), x1 = xFor (juce::jmin (e, centre + half));

    // where the window is right now, with modulation: it glows; the dashed box and its handles stay where they are set
    const float offPos = shownPos, offRange = shownRange;
    const bool modulated = offPos != 0.0f || offRange != 0.0f;
    const float mCentre = juce::jlimit (s, e, juce::jlimit (0.0f, 1.0f, p.scanPos + offPos));
    const float mHalf = juce::jlimit (0.0f, 1.0f, p.scanRange + offRange) * 0.5f;
    const float m0 = xFor (juce::jmax (s, mCentre - mHalf)), m1 = xFor (juce::jmin (e, mCentre + mHalf));

    if (modulated)
    {
        g.setColour (Pal::accent.withAlpha (0.13f));
        g.fillRect (m0, 0.0f, m1 - m0, H);
        for (float x : { m0, m1 })
        {
            g.setColour (Pal::accent.withAlpha (0.25f));
            g.fillRect (x - 2.5f, 0.0f, 5.0f, H);
            g.setColour (Pal::accent.withAlpha (0.9f));
            g.fillRect (x - 0.6f, 0.0f, 1.2f, H);
        }
        g.setColour (Pal::accent.withAlpha (0.35f));
        g.fillRect (xFor (mCentre) - 0.5f, 0.0f, 1.0f, H);   // the centre, now
    }
    else
    {
        g.setColour (Pal::accent.withAlpha (0.10f));
        g.fillRect (x0, 0.0f, x1 - x0, H);
    }

    juce::Path box;
    box.addRectangle (x0, 0.5f, x1 - x0, H - 1.0f);
    juce::Path dashed;
    const float dashes[] = { 3.0f, 3.0f };
    juce::PathStrokeType (1.0f).createDashedStroke (dashed, box, dashes, 2);
    g.setColour (Pal::accent.withAlpha (0.5f));
    g.fillPath (dashed);

    // grips in the middle of the two edges: drag them to set Range
    for (float x : { x0, x1 })
    {
        const auto grip = juce::Rectangle<float> (5.0f, 22.0f).withCentre ({ x, H * 0.5f });
        g.setColour (juce::Colours::black.withAlpha (0.6f));
        g.fillRoundedRectangle (grip.expanded (1.0f), 2.0f);
        g.setColour (Pal::accent.withAlpha (dragging == hScanRange ? 1.0f : 0.8f));
        g.fillRoundedRectangle (grip, 1.5f);
        g.setColour (juce::Colours::black.withAlpha (0.5f));
        for (float dy : { -4.0f, 0.0f, 4.0f })
            g.fillRect (grip.getX() + 1.0f, grip.getCentreY() + dy - 0.5f, grip.getWidth() - 2.0f, 1.0f);
    }

    if (raw (ParamIDs::scanIntro) > 0.5f)
    {
        // intro: the stretch that plays as recorded before the grains start at P
        const float from = xFor (p.reverse ? e : s);
        g.setColour (Pal::accent.withAlpha (0.6f));
        g.fillRect (juce::jmin (from, xFor (centre)), H - 4.0f, std::abs (xFor (centre) - from), 2.0f);
    }

    if (p.scanRandom > 0.0f)
    {
        // a thin bar under the top edge: where the centre may land on each new note
        const float r = p.scanRandom * 0.5f;
        const float rx0 = xFor (juce::jmax (s, centre - r)), rx1 = xFor (juce::jmin (e, centre + r));
        g.setColour (Pal::accent.withAlpha (0.45f));
        g.fillRect (rx0, 18.0f, rx1 - rx0, 2.0f);
    }
}

float WaveformView::handleX (int i) const
{
    // every marker, P included, is drawn where its own value is: moving S or E never moves P
    return xFor (valueOf (i));
}

// The crossfade as a "shade": the end of the loop slowly fills with amber over the
// X-fade length, with a thin bracket and X-FADE above it.
void WaveformView::drawCrossfade (juce::Graphics& g, const glimt::EngineParams& p)
{
    if (p.pingPong || p.xfade <= 0.0f) return;

    const int N = sample->length();
    const auto rg = glimt::Engine::makeRegion (N, p);
    if (! rg.loop) return;
    const auto xp = glimt::Engine::planXfade (rg, p.xfade, p.pingPong);
    if (xp.xf < 1.0) return;

    auto px = [&] (double logical) { return xFor ((float) (rg.actual (logical) / (double) (N - 1))); };
    const float H = (float) getHeight();

    // t0 -> t1 runs in playback direction (reversed playback runs right to left)
    const float t0 = px (rg.leL - xp.xf), t1 = px (rg.leL);
    const float zx = juce::jmin (t0, t1), zw = std::abs (t1 - t0);
    juce::ColourGradient shade (Pal::accent.withAlpha (0.0f), t0, 0.0f, Pal::accent.withAlpha (0.34f), t1, 0.0f, false);
    g.setGradientFill (shade);
    g.fillRect (zx, 0.0f, zw, H);

    g.setColour (Pal::accent);
    g.fillRect (zx, 21.0f, zw, 1.2f);
    g.fillRect (t0 - 0.5f, 17.0f, 1.0f, 9.0f);
    g.setFont (valueFont (10.0f));
    g.drawText ("X-FADE", juce::Rectangle<float> (zx + 4.0f, 24.0f, juce::jmax (40.0f, zw), 12.0f),
                t1 >= t0 ? juce::Justification::centredLeft : juce::Justification::centredRight, false);
}

int WaveformView::handleAt (juce::Point<float> p) const
{
    const bool scan = raw (ParamIDs::playMode) > 0.5f;
    const bool loopOn = raw (ParamIDs::loopOn) > 0.5f && ! scan;
    const bool wantTop = p.y < (float) getHeight() * 0.5f;

    if (scan)
    {
        // the Range grips, in the middle of the window's edges (P is at the top, S / E at the bottom)
        const float H = (float) getHeight();
        if (p.y > H * 0.3f && p.y < H * 0.7f)
        {
            const float s = juce::jmin (valueOf (hStart), valueOf (hEnd)), e = juce::jmax (valueOf (hStart), valueOf (hEnd));
            const float c = scanCentre(), half = valueOf (hScanRange) * 0.5f;
            for (float x : { xFor (juce::jmax (s, c - half)), xFor (juce::jmin (e, c + half)) })
                if (std::abs (p.x - x) < 7.0f) return hScanRange;
        }
    }

    int best = -1, fallback = -1;
    float bestD = 10.0f, fallbackD = 10.0f;

    for (int i = 0; i <= hScanPos; ++i)
    {
        if ((i == hLoopStart || i == hLoopEnd) && ! loopOn) continue;
        if (i == hScanPos && ! scan) continue;
        const float d = std::abs (p.x - handleX (i));
        if (handles[(size_t) i].top == wantTop) { if (d < bestD) { bestD = d; best = i; } }
        else if (d < fallbackD) { fallbackD = d; fallback = i; }
    }
    return best >= 0 ? best : fallback;
}

void WaveformView::mouseMove (const juce::MouseEvent& e)
{
    const int h = sample != nullptr ? handleAt (e.position) : -1;
    setMouseCursor (h < 0 ? juce::MouseCursor::NormalCursor : juce::MouseCursor::LeftRightResizeCursor);
}

void WaveformView::mouseDown (const juce::MouseEvent& e)
{
    // only the left button moves markers (a right-click must not start a drag)
    dragging = sample != nullptr && ! e.mods.isPopupMenu() ? handleAt (e.position) : -1;
    if (dragging >= 0) handles[(size_t) dragging].attachment->beginGesture();
}

void WaveformView::mouseDrag (const juce::MouseEvent& e)
{
    if (dragging < 0) return;

    if (dragging == hScanRange)
    {
        // Range: twice the distance from the centre to the mouse (on the whole sample, like Position)
        const float v = juce::jlimit (0.0f, 1.0f, e.position.x / (float) juce::jmax (1, waveW() - 1));
        handles[(size_t) hScanRange].attachment->setValueAsPartOfGesture (juce::jlimit (0.0f, 1.0f, 2.0f * std::abs (v - scanCentre())));
        return;
    }

    if (dragging == hScanPos)
    {
        // the scan centre is a place on the whole sample, kept inside Start..End
        const float v = juce::jlimit (0.0f, 1.0f, e.position.x / (float) juce::jmax (1, waveW() - 1));
        const float s = juce::jmin (valueOf (hStart), valueOf (hEnd)), en = juce::jmax (valueOf (hStart), valueOf (hEnd));
        handles[(size_t) hScanPos].attachment->setValueAsPartOfGesture (juce::jlimit (s, en, v));
        return;
    }

    float v = juce::jlimit (0.0f, 1.0f, e.position.x / (float) juce::jmax (1, waveW() - 1));
    if (rawGlobal (ParamIDs::snap) > 0.5f && ! e.mods.isShiftDown()) v = snapToZero (v); // Shift = no snapping
    handles[(size_t) dragging].attachment->setValueAsPartOfGesture (v);
}

void WaveformView::mouseUp (const juce::MouseEvent&)
{
    if (dragging >= 0) handles[(size_t) dragging].attachment->endGesture();
    dragging = -1;
}

// nearest point (within 5 ms) where the sound crosses zero, so cuts and loop seams don't click
float WaveformView::snapToZero (float norm) const
{
    if (sample == nullptr) return norm;
    const int N = sample->length();
    const int centre = juce::roundToInt (norm * (float) (N - 1));
    const int range = (int) (sample->sampleRate * 0.005);
    auto mono = [this] (int i) { return sample->left[(size_t) i] + sample->right[(size_t) i]; };

    for (int d = 0; d <= range; ++d)
    {
        for (int i : { centre - d, centre + d })
        {
            if (i < 1 || i >= N) continue;
            if ((mono (i - 1) <= 0.0f) != (mono (i) <= 0.0f))
                return (float) i / (float) (N - 1);
        }
    }
    return norm;
}

void WaveformView::tick()
{
    const float pos = proc.getPlayPosition (slot);
    const float hash = raw (ParamIDs::loopOn) * 1.0f + raw (ParamIDs::loopMode) * 2.0f
                     + raw (ParamIDs::reverse) * 4.0f + raw (ParamIDs::xfade) * 8.0f
                     + raw (ParamIDs::playMode) * 16.0f + raw (ParamIDs::scanRange) * 32.0f
                     + raw (ParamIDs::scanRnd) * 64.0f + raw (ParamIDs::scanIntro) * 128.0f;

    // modulation of Position / Range: ease the drawn window toward where it really is (the audio thread
    // reports it in steps, once per block), so it glides instead of jumping
    bool moved = false;
    for (auto [target, shown] : { std::pair<int, float*> { modPos, &shownPos }, std::pair<int, float*> { modRange, &shownRange } })
    {
        const float real = modOffset (target);
        const float next = std::abs (real - *shown) < 0.0005f ? real : *shown + (real - *shown) * 0.35f;
        if (next != *shown) { *shown = next; moved = true; }
    }
    if (moved && raw (ParamIDs::playMode) > 0.5f) repaint();

    if (pos != playPos || hash != lastHash)
    {
        playPos = pos;
        lastHash = hash;
        repaint();
    }
}

//==============================================================================
FlatLook::FlatLook()
{
    setColour (juce::TextButton::textColourOffId, Pal::text);
    setColour (juce::TextButton::textColourOnId, Pal::accent);
    setColour (juce::TextButton::buttonColourId, juce::Colours::transparentBlack);
    setColour (juce::Label::textColourId, Pal::dim);
    setColour (juce::PopupMenu::backgroundColourId, juce::Colour (0xff201c17));
    setColour (juce::PopupMenu::textColourId, theme::keyText);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, theme::amber.withAlpha (0.14f));
    setColour (juce::PopupMenu::highlightedTextColourId, theme::amber);
    setColour (juce::ScrollBar::thumbColourId, juce::Colour (0xff4a4238));
    setColour (juce::TextEditor::highlightedTextColourId, juce::Colours::black);
    setColour (juce::TooltipWindow::backgroundColourId, juce::Colour (0xff201c17));
    setColour (juce::TooltipWindow::textColourId, theme::keyText);
    setColour (juce::TooltipWindow::outlineColourId, juce::Colour (0xff4a4238));
}

void FlatLook::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool down)
{
    if (b.getProperties()["window"])
    {
        theme::drawWindow (g, b.getLocalBounds().toFloat().withTrimmedBottom (2.0f), over || down);
        return;
    }
    if (b.getProperties()["rubber"])
    {
        theme::drawRubber (g, b.getLocalBounds().toFloat(), down, over, b.getX() * 7 + b.getY() * 13);
        return;
    }
    const auto r = b.getLocalBounds().toFloat().withTrimmedBottom (theme::keyDepth);
    theme::drawKey (g, r, down || b.getToggleState(), over, 3.0f, b.getButtonText().hashCode() + b.getX() * 7 + b.getY() * 13);   // a stable patch of rust per key
}

void FlatLook::drawButtonText (juce::Graphics& g, juce::TextButton& b, bool over, bool down)
{
    const bool pressed = down || b.getToggleState();
    auto& props = b.getProperties();
    auto r = b.getLocalBounds().toFloat().withTrimmedBottom (props["window"] ? 2.0f : theme::keyDepth);

    if (props["window"])
    {
        g.setFont (theme::valueFont (b.getHeight() > 28 ? 17.0f : 15.5f));
        const auto colour = props["missing"] ? theme::red
                          : b.findColour (juce::TextButton::textColourOffId) == Pal::dim ? theme::amberDim : theme::amber;
        theme::drawGlowText (g, b.getButtonText(), r.reduced (8.0f, 0.0f).translated (0.0f, 1.0f),
                             props["left"] ? juce::Justification::centredLeft : juce::Justification::centred, colour, 0.9f);
        return;
    }

    if (props["rubber"])  r = theme::rubberCap (b.getLocalBounds().toFloat(), down);
    else if (pressed)     r.translate (0.0f, theme::keyDepth - 1.0f);
    const auto icon = props["icon"].toString();
    if (icon == "down")
    {
        const auto c = r.getCentre();
        juce::Path tri;
        tri.addTriangle (c.x - 4.0f, c.y - 2.0f, c.x + 4.0f, c.y - 2.0f, c.x, c.y + 3.0f);
        g.setColour (theme::keyText);
        g.fillPath (tri);
        return;
    }
    if (icon == "close")
    {
        const auto c = r.getCentre();
        g.setColour (theme::keyText.withAlpha (0.8f));
        g.drawLine (c.x - 3.5f, c.y - 3.5f, c.x + 3.5f, c.y + 3.5f, 1.5f);
        g.drawLine (c.x - 3.5f, c.y + 3.5f, c.x + 3.5f, c.y - 3.5f, 1.5f);
        return;
    }
    if (props["menu"])
    {
        // a drop-down key: text on the left, a small triangle on the right
        const float x = r.getRight() - 12.0f, y = r.getCentreY();
        juce::Path tri;
        tri.addTriangle (x - 4.0f, y - 2.0f, x + 4.0f, y - 2.0f, x, y + 3.0f);
        g.setColour (theme::keyText.withAlpha (0.5f));
        g.fillPath (tri);
        g.setFont (font (13.0f).withExtraKerningFactor (0.04f));
        g.setColour (b.findColour (juce::TextButton::textColourOffId));
        g.drawText (b.getButtonText(), r.reduced (10.0f, 0.0f).withTrimmedRight (14.0f), juce::Justification::centredLeft, true);
        return;
    }
    if (icon.isNotEmpty())
    {
        // a curved arrow: back (undo) or forward (redo)
        const bool back = icon == "undo";
        juce::Path p;
        const auto c = r.getCentre();
        const float s = back ? 1.0f : -1.0f;
        p.startNewSubPath (c.x - 2.0f * s, c.y - 4.0f);
        p.lineTo (c.x - 5.0f * s, c.y - 1.0f);
        p.lineTo (c.x - 2.0f * s, c.y + 2.0f);
        p.startNewSubPath (c.x - 5.0f * s, c.y - 1.0f);
        p.lineTo (c.x + 2.0f * s, c.y - 1.0f);
        p.quadraticTo (c.x + 5.5f * s, c.y - 1.0f, c.x + 5.5f * s, c.y + 2.0f);
        p.quadraticTo (c.x + 5.5f * s, c.y + 5.0f, c.x + 2.0f * s, c.y + 5.0f);
        g.setColour (theme::keyText.withAlpha (b.isEnabled() ? 1.0f : 0.4f));
        g.strokePath (p, juce::PathStrokeType (1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        return;
    }

    if (props["led"])
    {
        const bool on = b.getToggleState();
        theme::drawLed (g, { r.getX() + 10.0f, r.getCentreY() }, on);
        r.removeFromLeft (16.0f);
        g.setFont (getTextButtonFont (b, b.getHeight()));
        theme::drawGlowText (g, b.getButtonText().toUpperCase(), r, juce::Justification::centred,
                             on ? theme::amber : theme::keyText, on ? 0.8f : 0.0f);
        return;
    }

    g.setFont (getTextButtonFont (b, b.getHeight()));
    const auto col = b.getToggleState() ? theme::amber : b.findColour (juce::TextButton::textColourOffId);
    theme::drawGlowText (g, b.getButtonText(), r.reduced (4.0f, 0.0f), juce::Justification::centred,
                         col.withMultipliedAlpha (b.isEnabled() ? 1.0f : 0.4f), b.getToggleState() ? 0.8f : 0.0f);
    juce::ignoreUnused (over);
}

juce::Font FlatLook::getTextButtonFont (juce::TextButton& b, int)
{
    const auto t = b.getButtonText();
    if (t.length() == 1) return font (19.0f);                 // the arrows a bit bigger
    return font (13.0f).withExtraKerningFactor (0.08f);
}

void FlatLook::drawPopupMenuBackground (juce::Graphics& g, int width, int height)
{
    const auto r = juce::Rectangle<float> (0.0f, 0.0f, (float) width, (float) height);
    juce::ColourGradient bg (juce::Colour (0xff26221c), 0.0f, 0.0f, juce::Colour (0xff1a1713), 0.0f, (float) height, false);
    g.setGradientFill (bg);
    g.fillRect (r);
    g.setColour (juce::Colours::white.withAlpha (0.1f));
    g.drawHorizontalLine (1, 1.0f, (float) width - 1.0f);
    g.setColour (juce::Colours::black);
    g.drawRect (r, 1.0f);
}

void FlatLook::drawPopupMenuItem (juce::Graphics& g, const juce::Rectangle<int>& area, bool isSeparator, bool isActive, bool isHighlighted,
                                  bool isTicked, bool hasSubMenu, const juce::String& text, const juce::String& shortcutKeyText,
                                  const juce::Drawable* icon, const juce::Colour* textColour)
{
    if (isSeparator)
    {
        auto r = area.toFloat().withSizeKeepingCentre ((float) area.getWidth() - 12.0f, 1.0f);
        g.setColour (juce::Colours::black);
        g.fillRect (r);
        g.setColour (juce::Colours::white.withAlpha (0.06f));
        g.fillRect (r.translated (0.0f, 1.0f));
        return;
    }
    auto r = area.toFloat();
    if (isHighlighted && isActive)
    {
        g.setColour (theme::amber.withAlpha (0.14f));
        g.fillRect (r.reduced (1.0f, 0.0f));
    }
    const auto col = ! isActive ? theme::keyText.withAlpha (0.35f)
                   : (isHighlighted ? theme::amber : (textColour != nullptr ? *textColour : theme::keyText));
    g.setFont (getPopupMenuFont().withExtraKerningFactor (0.04f));
    auto text_r = r.reduced (14.0f, 0.0f);
    if (isTicked)
        theme::drawLed (g, { r.getX() + 8.0f, r.getCentreY() }, true, theme::amber, 5.0f);
    if (hasSubMenu)
    {
        g.setColour (col);
        const float x = r.getRight() - 12.0f, y = r.getCentreY();
        juce::Path tri;
        tri.addTriangle (x - 3.0f, y - 4.0f, x - 3.0f, y + 4.0f, x + 2.0f, y);
        g.fillPath (tri);
    }
    if (shortcutKeyText.isNotEmpty())
    {
        g.setColour (theme::keyText.withAlpha (0.45f));
        g.drawText (shortcutKeyText, text_r.withTrimmedRight (6.0f), juce::Justification::centredRight, false);
    }
    theme::drawGlowText (g, text, text_r, juce::Justification::centredLeft, col, isHighlighted && isActive ? 0.7f : 0.0f);
    juce::ignoreUnused (icon);
}

void FlatLook::drawCallOutBoxBackground (juce::CallOutBox&, juce::Graphics& g, const juce::Path& path, juce::Image&)
{
    g.setColour (juce::Colours::black.withAlpha (0.5f));
    g.fillPath (path, juce::AffineTransform::translation (0.0f, 3.0f));
    juce::ColourGradient bg (juce::Colour (0xff2b261f), 0.0f, path.getBounds().getY(), juce::Colour (0xff1a1713), 0.0f, path.getBounds().getBottom(), false);
    g.setGradientFill (bg);
    g.fillPath (path);
    g.setColour (juce::Colours::black);
    g.strokePath (path, juce::PathStrokeType (1.0f));
}

//==============================================================================
SlotPage::SlotPage (GlimtProcessor& p, int slotIndex)
    : proc (p), slot (slotIndex), waveform (p, slotIndex)
{
    setInterceptsMouseClicks (false, true); // the slot tabs sit in the free part of the top row
    addAndMakeVisible (waveform);

    for (auto* v : { &add (ParamIDs::keyMode, "Keys"), &add (ParamIDs::playMode, "Play"),
                     &add (ParamIDs::gain, "Volume"),  &add (ParamIDs::pan, "Pan") })
    {
        v->setCompact (true);
        v->noKnob();
        strip.push_back (v);
    }

    groups.push_back ({ "Pitch",      { &add (ParamIDs::root, "Root"),      &add (ParamIDs::rootCents, "Cents"),
                                        &add (ParamIDs::tune, "Tune"),      &add (ParamIDs::fine, "Fine") }, 0, 0, 2, {}, true });
    loopGroup = (int) groups.size();
    groups.push_back ({ "Loop",       { &add (ParamIDs::loopOn, "Loop"),    &add (ParamIDs::loopMode, "Mode"),
                                        &add (ParamIDs::xfade, "X-fade"),   &add (ParamIDs::reverse, "Reverse") }, 0, 1, 2, {}, true });
    scanGroup = (int) groups.size();
    groups.push_back ({ "Scan",       { &add (ParamIDs::scanIntro, "Intro"), &add (ParamIDs::scanBlend, "Blend"),
                                        &add (ParamIDs::scanPos, "Position"), &add (ParamIDs::scanRnd, "Random"),
                                        &add (ParamIDs::scanRange, "Range"),  &add (ParamIDs::scanRate, "Rate"),
                                        &add (ParamIDs::scanShape, "Shape"),  &add (ParamIDs::grainSize, "Grain"),
                                        &add (ParamIDs::grainSpray, "Spray"), &add (ParamIDs::grainPitch, "Pitch jit") }, 0, 1, 5, {}, false, 2 });
    blendValue = groups.back().items[1];
    envGroup = (int) groups.size();
    groups.push_back ({ "Envelope",   { &add (ParamIDs::attack, "Attack"),  &add (ParamIDs::decay, "Decay"),
                                        &add (ParamIDs::sustain, "Sustain"), &add (ParamIDs::release, "Release") }, 0, 2, 4, {}, true });
    for (auto* v : groups.back().items) v->setFader();   // A D S R as four faders in a row: the shape of the envelope at a glance
    groups.push_back ({ "Filter",     { &add (ParamIDs::filter, "Type"),    &add (ParamIDs::cutoff, "Cutoff"),
                                        &add (ParamIDs::reso, "Reso") }, 0, 3, 2, {}, true });

    groups.push_back ({ "Motion",     { &add (ParamIDs::drift, "Drift"),    &add (ParamIDs::driftRate, "Speed") }, 1, 0, 2, {}, true });
    groups.push_back ({ "Unison",     { &add (ParamIDs::unison, "Voices"),  &add (ParamIDs::detune, "Detune"),
                                        &add (ParamIDs::spread, "Spread") }, 1, 1, 2, {}, true });
    groups.push_back ({ "Filter env", { &add (ParamIDs::fenvAmt, "Amount"), &add (ParamIDs::velFilter, "Vel depth"),
                                        &add (ParamIDs::fenvAtt, "Attack"), &add (ParamIDs::fenvDec, "Decay") }, 1, 2, 2, {}, true });
    // Play: bend and velocity, and which keys / how hard this slot answers to
    groups.push_back ({ "Play",       { &add (ParamIDs::bendRange, "Bend", true), &add (ParamIDs::keyLo, "Key lo"), &add (ParamIDs::keyHi, "Key hi"),
                                        &add (ParamIDs::velAmp, "Velocity"),      &add (ParamIDs::velLo, "Vel lo"), &add (ParamIDs::velHi, "Vel hi") },
                        1, 3, 3, {}, true, 2 });
    outputGroup = (int) groups.size();
    groups.push_back ({ "Output",     {}, 1, 4, 1, {}, true });
    addAndMakeVisible (vu);

    for (auto& grp : groups)
        if (grp.row == 1)
            for (auto* v : grp.items) v->setCompact (true);

    xfadeValue = groups[(size_t) loopGroup].items[2];

    lastScan = proc.apvts.getRawParameterValue (slotParamID (slot, ParamIDs::playMode))->load() > 0.5f;
    groups[(size_t) loopGroup].visible = ! lastScan;
    groups[(size_t) scanGroup].visible = lastScan;
    for (auto* v : groups[(size_t) loopGroup].items) v->setVisible (! lastScan);
    for (auto* v : groups[(size_t) scanGroup].items) v->setVisible (lastScan);
}

ValueText& SlotPage::add (const char* base, const juce::String& label, bool global)
{
    const auto id = global ? juce::String (base) : slotParamID (slot, base);
    values.push_back (std::make_unique<ValueText> (proc, *proc.apvts.getParameter (id), label));
    addAndMakeVisible (*values.back());
    return *values.back();
}

void SlotPage::paint (juce::Graphics& g)
{
    theme::drawBezel (g, waveBezel.toFloat());

    // each group sits in its own shallow tray, its plate on top
    for (size_t i = 0; i < groups.size(); ++i)
        if (groups[i].visible)
            theme::drawTray (g, groups[i].area.toFloat().expanded (2.0f, 0.0f).withTrimmedTop (20.0f));
    for (size_t i = 0; i < groups.size(); ++i)
        if (groups[i].visible)
            theme::drawPlate (g, groups[i].area.withHeight (24).toFloat(), groups[i].title);

    // ENVELOPE: an envelope sign stamped into its plate, like the letters
    const auto icon = envPictureArea().toFloat();
    if (icon.isEmpty()) return;
    juce::Path sign;
    sign.startNewSubPath (icon.getX(), icon.getBottom());
    sign.lineTo (icon.getX() + icon.getWidth() * 0.22f, icon.getY());                       // attack
    sign.lineTo (icon.getX() + icon.getWidth() * 0.40f, icon.getY() + icon.getHeight() * 0.45f); // decay
    sign.lineTo (icon.getX() + icon.getWidth() * 0.72f, icon.getY() + icon.getHeight() * 0.45f); // sustain
    sign.lineTo (icon.getRight(), icon.getBottom());                                          // release
    const juce::PathStrokeType stroke (2.0f, juce::PathStrokeType::mitered, juce::PathStrokeType::square);
    g.setColour (juce::Colours::black.withAlpha (0.9f));
    g.strokePath (sign, stroke, juce::AffineTransform::translation (0.0f, 1.0f));
    g.setColour (juce::Colour (0xffe6ddcc));
    g.strokePath (sign, stroke);
}

juce::Rectangle<int> SlotPage::envPictureArea() const
{
    if (envGroup < 0) return {};
    // the sign sits at the right end of the plate, before the rivet
    auto plate = groups[(size_t) envGroup].area.withHeight (24);
    return juce::Rectangle<int> (plate.getRight() - 54, plate.getY() + 7, 28, 10);   // right side, clear of the word
}

void SlotPage::resized()
{
    auto area = getLocalBounds();

    // top row: slot settings on the right (the tabs are on the left, drawn by the editor)
    auto top = area.removeFromTop (stripH);
    for (int i = (int) strip.size() - 1; i >= 0; --i)
    {
        // Keys / Play keys are wider than the Volume / Pan windows: size the cells so the gaps between them look even
        strip[(size_t) i]->setBounds (top.removeFromRight (i < 2 ? 90 : 72).withTrimmedTop (2));
        top.removeFromRight (12);
    }

    area.removeFromTop (8);
    waveBezel = area.removeFromTop (158);
    waveform.setBounds (waveBezel.reduced (8));
    area.removeFromTop (14);

    // first row: the main groups, big (Scan takes a double width); second row: five smaller groups.
    // Each group: its plate, then a tray with two rows of knobs (label, knob, number)
    const int gap = 22;
    const int pad = 8;   // empty tray under the last row of numbers
    const int cellGap = 8;   // between the two rows of cells in a group: a number, then air, then the next label
    const int row0H = 32 + 2 * 82 + cellGap + pad, row1H = 32 + 2 * 77 + cellGap + pad, rowGap = 10;
    for (int row = 0; row < 2; ++row)
    {
        int units = 0, count = 0;
        for (auto& grp : groups) if (grp.row == row && grp.visible) { units += grp.weight; ++count; }
        if (count == 0) continue;
        const float unitW = (float) (area.getWidth() - gap * (units - 1)) / (float) units;
        float x = (float) area.getX();
        // first row: fixed widths, so the envelope's four faders get cells as wide as RELEASE needs
        // (the rest of the row is shared out; Scan, with five columns, takes the most)
        const bool scanShown = groups[(size_t) scanGroup].visible;
        auto rowZeroWidth = [&] (const Group& grp)
        {
            const int envW = 240, room = area.getWidth() - gap * 3 - envW;
            if (&grp == &groups[(size_t) envGroup]) return envW;
            // Scan: five columns of 62; Pitch: two of 70; Filter gets the rest (its three Type keys need ~100)
            if (scanShown) return &grp == &groups[(size_t) scanGroup] ? 310 : (&grp == &groups[(size_t) envGroup + 1] ? room - 450 : 140);
            return &grp == &groups[(size_t) envGroup + 1] ? room - 2 * (room / 3) : room / 3;   // Filter comes right after Envelope
        };
        for (auto& grp : groups)
        {
            if (grp.row != row || ! grp.visible) continue;
            const int w = row == 0 ? rowZeroWidth (grp) : (int) (unitW * (float) grp.weight + gap * (grp.weight - 1));
            grp.area = { (int) x, area.getY() + (row == 0 ? 0 : row0H + rowGap), w, row == 0 ? row0H : row1H };
            x += (float) w + (float) gap;
        }
    }

    for (auto& grp : groups)
    {
        if (! grp.visible) continue;
        auto col = grp.area;
        col.removeFromTop (32);
        if (&grp == &groups[(size_t) outputGroup])
        {
            vu.setBounds (col.withHeight (juce::jmin (col.getHeight(), 84)).withSizeKeepingCentre (juce::jmin (col.getWidth(), 164), juce::jmin (col.getHeight(), 84)).withY (col.getY()));
            continue;
        }
        // a knob cell: label, knob with its dots, the number under it (82 px; 77 in the second row, where the labels are smaller)
        int cellH = grp.row == 0 ? 82 : 77;
        if (&grp == &groups[(size_t) envGroup]) cellH = 2 * cellH + cellGap;   // the faders take both rows
        const int cellW = col.getWidth() / grp.cols;
        for (size_t k = 0; k < grp.items.size(); ++k)
        {
            const int cx = col.getX() + (int) (k % (size_t) grp.cols) * cellW;
            const int cy = col.getY() + (int) (k / (size_t) grp.cols) * (cellH + cellGap);
            grp.items[k]->setBounds (cx + 2, cy, cellW - 4, cellH);
        }
    }
}

void SlotPage::tick()
{
    waveform.tick();
    vu.tick();

    auto raw = [this] (const char* base) { return proc.apvts.getRawParameterValue (slotParamID (slot, base))->load(); };
    const bool scan = raw (ParamIDs::playMode) > 0.5f;
    if (scan != lastScan)
    {
        lastScan = scan;
        groups[(size_t) loopGroup].visible = ! scan;
        groups[(size_t) scanGroup].visible = scan;
        for (auto* v : groups[(size_t) loopGroup].items) v->setVisible (! scan);
        for (auto* v : groups[(size_t) scanGroup].items) v->setVisible (scan);
        resized();
        repaint();
    }

    for (auto& vt : values) vt->tickMod();

    const float envHash = raw (ParamIDs::attack) * 1.0f + raw (ParamIDs::decay) * 3.0f
                        + raw (ParamIDs::sustain) * 7.0f + raw (ParamIDs::release) * 11.0f;
    if (envHash != lastEnvHash) { lastEnvHash = envHash; repaint (envPictureArea()); }

    const bool loopOn = raw (ParamIDs::loopOn) > 0.5f;
    const bool pingPong = raw (ParamIDs::loopMode) > 0.5f;
    if (xfadeValue != nullptr) xfadeValue->setDimmed (! loopOn || pingPong);
    if (blendValue != nullptr) blendValue->setDimmed (raw (ParamIDs::scanIntro) < 0.5f);
}

//==============================================================================
float VuMeter::angleFor (float v)
{
    const float t = std::pow (juce::jlimit (0.0f, 1.0f, (v + 20.0f) / 23.0f), 0.62f);
    return juce::degreesToRadians (-42.0f + 84.0f * t);
}

void VuMeter::tick()
{
    const float rms = proc.takeOutputLevel();
    const float target = juce::jlimit (-20.0f, 3.5f, juce::Decibels::gainToDecibels (rms, -60.0f) + 18.0f);   // -20: the needle's stop
    const float before = vu;
    vu += (target - vu) * 0.105f;            // ~300 ms needle, like a real VU
    if (std::abs (vu - before) > 0.02f) repaint();
}

void VuMeter::paint (juce::Graphics& g)
{
    const auto all = getLocalBounds().toFloat();
    theme::drawBezel (g, all, false);
    const auto face = all.reduced (5.0f);

    juce::Graphics::ScopedSaveState save (g);
    g.reduceClipRegion (face.toNearestInt());

    // the backlit face
    juce::ColourGradient lit (juce::Colour (0xffc8934a), face.getCentreX(), face.getBottom(),
                              juce::Colour (0xff35200b), face.getX(), face.getY(), true);
    lit.addColour (0.55, juce::Colour (0xff936426));
    g.setGradientFill (lit);
    g.fillRect (face);

    const juce::Point<float> pivot (face.getCentreX(), face.getBottom() + 26.0f);
    const float R = face.getHeight() + 16.0f;
    auto at = [&] (float v, float radius) { const float a = angleFor (v); return pivot + juce::Point<float> (std::sin (a) * radius, -std::cos (a) * radius); };
    const juce::Colour ink (0xff2a1a08), redInk (0xff9b1d0e);

    juce::Path arc, hot;
    arc.addCentredArc (pivot.x, pivot.y, R, R, 0.0f, angleFor (-20.0f), angleFor (0.0f), true);
    hot.addCentredArc (pivot.x, pivot.y, R, R, 0.0f, angleFor (0.0f), angleFor (3.0f), true);
    g.setColour (ink);
    g.strokePath (arc, juce::PathStrokeType (1.2f));
    g.setColour (redInk);
    g.strokePath (hot, juce::PathStrokeType (3.0f));

    g.setFont (theme::labelFont (8.5f));
    for (float v : { -20.0f, -10.0f, -7.0f, -5.0f, -3.0f, -2.0f, -1.0f, 0.0f, 1.0f, 2.0f, 3.0f })
    {
        const bool major = v == -20.0f || v == -10.0f || v == -5.0f || v == 0.0f || v == 3.0f;
        g.setColour (v >= 0.0f ? redInk : ink);
        g.drawLine ({ at (v, R), at (v, R - (major ? 8.0f : 5.0f)) }, 1.2f);
        if (v == -20.0f || v == -10.0f || v == -5.0f || v == -3.0f || v == 0.0f || v == 3.0f)
        {
            const auto p = at (v, R + 8.0f);
            g.drawText ((v > 0.0f ? "+" : "") + juce::String ((int) v), juce::Rectangle<float> (24.0f, 10.0f).withCentre (p),
                        juce::Justification::centred, false);
        }
    }
    g.setColour (ink);
    g.setFont (theme::labelFont (12.0f).withExtraKerningFactor (0.2f));
    g.drawText ("VU", face.withTrimmedBottom (12.0f).removeFromBottom (14.0f), juce::Justification::centred, false);

    // the needle and the dark strip it hinges behind
    g.setColour (juce::Colours::black.withAlpha (0.25f));
    g.drawLine ({ pivot.translated (1.5f, 0.0f), at (vu, R + 4.0f).translated (1.5f, 1.0f) }, 1.3f);
    g.setColour (juce::Colour (0xff120b04));
    g.drawLine ({ pivot, at (vu, R + 4.0f) }, 1.3f);
    g.setColour (juce::Colour (0xff1a1109));
    g.fillRect (face.withTrimmedTop (face.getHeight() - 8.0f));

    theme::drawGlass (g, face, 23);
}

//==============================================================================
SlotTab::SlotTab (GlimtProcessor& p, int slotIndex)
    : proc (p), slot (slotIndex),
      onAttachment (*p.apvts.getParameter (slotParamID (slotIndex, ParamIDs::slotOn)), [this] (float) { repaint(); }, &p.undoManager)
{
    onAttachment.sendInitialUpdate();
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
}

// the hint, with the whole file name (the key only has room for the start of it)
juce::String SlotTab::getTooltip()
{
    auto f = proc.getCurrentFile (slot);
    if (f == juce::File()) f = proc.getMissingFile (slot);
    const juce::String hint = "click to open, M to mute, S to solo, right-click for more";
    return f == juce::File() ? "Slot " + slotName (slot) + ": " + hint
                             : slotName (slot) + ": " + f.getFileName() + "\n" + hint;
}

void SlotTab::paint (juce::Graphics& g)
{
    const auto b = getLocalBounds().toFloat().reduced (0.0f, 2.0f).withTrimmedBottom (theme::keyDepth).withTrimmedRight (4.0f);
    const bool on = proc.apvts.getRawParameterValue (slotParamID (slot, ParamIDs::slotOn))->load() > 0.5f;
    const bool playing = proc.isSlotPlaying (slot);
    const auto f = proc.getCurrentFile (slot);
    const bool hasFile = f.existsAsFile();

    // one key; the selected slot is pressed in
    theme::drawKey (g, b, selected, isMouseOver(), 3.0f, 977 + slot * 131);
    auto face = b.translated (0.0f, selected ? theme::keyDepth - 1.0f : 0.0f);

    // M and S side by side at the start of the key: mute (red letter) and solo (muted green, like an
    // old pilot lamp: it can't be mistaken for the amber letter of a slot that sounds)
    face.removeFromLeft (buttonInset);
    auto mArea = face.removeFromLeft (buttonW);
    auto sArea = face.removeFromLeft (buttonW);
    const int solo = proc.getSoloSlot();
    const bool soloed = solo == slot;
    const bool muted = ! on;                                                  // with or without a sample
    const bool silencedBySolo = solo >= 0 && ! soloed && on;                  // quiet because another slot is solo

    // two black rubber buttons; the letter on each carries the colour (lit when the button is down)
    // switched on, the button lights up from behind and its letter glows bright
    const juce::Colour muteLamp (0xffd2321e), soloLamp (0xff4cb43a);
    theme::drawRubber (g, mArea, muted, false, 311 + slot * 17, muted ? muteLamp : juce::Colours::transparentBlack);
    theme::drawRubber (g, sArea, soloed, false, 517 + slot * 23, soloed ? soloLamp : juce::Colours::transparentBlack);
    g.setFont (font (12.0f));
    theme::drawGlowText (g, "M", theme::rubberCap (mArea, muted), juce::Justification::centred,
                         muted ? juce::Colour (0xffffb09a) : juce::Colour (0xffb06a58), muted ? 2.0f : 0.0f);
    theme::drawGlowText (g, "S", theme::rubberCap (sArea, soloed), juce::Justification::centred,
                         soloed ? juce::Colour (0xffd2ffb4) : juce::Colour (0xff86a064), soloed ? 2.0f : 0.0f);
    const float dim = silencedBySolo ? 0.45f : 1.0f;   // another slot is solo: this one is quiet, its key dims

    // the letter (it lights up amber while the slot sounds), then the file name
    face.removeFromLeft (6.0f);
    g.setFont (font (16.0f));
    const auto letterArea = face.removeFromLeft (14.0f);
    if (on && playing && ! silencedBySolo)
        theme::drawGlowText (g, slotName (slot), letterArea, juce::Justification::centredLeft, theme::amber, 1.0f);
    else
    {
        g.setColour ((on && hasFile ? juce::Colour (0xfff3e6cc) : theme::keyText.withAlpha (0.55f)).withMultipliedAlpha (dim));
        g.drawText (slotName (slot), letterArea, juce::Justification::centredLeft, false);
    }
    g.setFont (font (13.5f));   // the narrow panel font: more of the name fits
    const auto lost = proc.getMissingFile (slot);
    const auto nameText = hasFile ? f.getFileNameWithoutExtension()
                        : lost != juce::File() ? lost.getFileNameWithoutExtension() : juce::String (juce::CharPointer_UTF8 ("\xe2\x80\x94"));
    const auto nameArea = face.withTrimmedLeft (4.0f).withTrimmedRight (6.0f);
    g.setColour (juce::Colours::black.withAlpha (0.95f * dim));
    g.drawText (nameText, nameArea.translated (0.0f, 1.0f), juce::Justification::centredLeft, true);
    g.setColour ((! hasFile && lost != juce::File() ? juce::Colour (0xffff6a4a)
                  : on ? juce::Colour (0xffece3d2) : juce::Colour (0xffb9af9e)).withMultipliedAlpha (dim));
    g.drawText (nameText, nameArea, juce::Justification::centredLeft, true);
}

void SlotTab::mouseDown (const juce::MouseEvent& e)
{
    // right-click: open or remove this slot's sound
    if (e.mods.isPopupMenu())
    {
        if (onSelect) onSelect (slot);
        const bool loaded = proc.getCurrentFile (slot).existsAsFile() || proc.getMissingFile (slot) != juce::File();
        juce::PopupMenu m;
        m.addSectionHeader ("SLOT " + slotName (slot));
        m.addItem (1, "Open a sound...");
        m.addItem (2, "Remove sample", loaded);
        m.addSeparator();
        m.addItem (3, "Copy settings");
        m.addItem (4, "Paste settings", proc.hasCopiedSlot());
        juce::Component::SafePointer<SlotTab> safe (this);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this), [safe] (int r)
        {
            if (safe == nullptr || r == 0) return;
            if (r == 1 && safe->onOpen) safe->onOpen (safe->slot);
            if (r == 2) safe->proc.userRemoveSample (safe->slot);
            if (r == 3) safe->proc.copySlotSettings (safe->slot);
            if (r == 4) safe->proc.pasteSlotSettings (safe->slot);
        });
        return;
    }

    if (e.position.x < buttonInset + 2.0f * buttonW + 1.0f)
    {
        if (e.position.x < buttonInset + buttonW)
        {
            // M: mute
            const bool on = proc.apvts.getRawParameterValue (slotParamID (slot, ParamIDs::slotOn))->load() > 0.5f;
            onAttachment.setValueAsCompleteGesture (on ? 0.0f : 1.0f);
        }
        else
        {
            // S: only this slot is heard; again: everything back (solo is for listening, it isn't saved)
            proc.setSoloSlot (proc.getSoloSlot() == slot ? -1 : slot);
        }
        repaint();
        return;
    }
    if (onSelect) onSelect (slot);
}

void SlotTab::tick()
{
    const bool playing = proc.isSlotPlaying (slot);
    if (playing != lastPlaying) { lastPlaying = playing; repaint(); }
    const int solo = proc.getSoloSlot();
    if (solo != lastSolo) { lastSolo = solo; repaint(); }
}

//==============================================================================
ModRowComp::ModRowComp (GlimtProcessor& p, const GlimtProcessor::RowInfo& r) : proc (p), info (r)
{
    for (auto* b : { &sourceButton, &targetButton, &removeButton }) addAndMakeVisible (*b);
    sourceButton.getProperties().set ("menu", true);
    targetButton.getProperties().set ("menu", true);
    removeButton.setButtonText ({});
    removeButton.getProperties().set ("icon", "close");
    removeButton.setTooltip ("Remove");
    sourceButton.setButtonText (info.source >= 0 ? juce::String (glimt::sourceNames[info.source]) : juce::String ("source"));
    const auto& targets = proc.getModTargets();
    targetButton.setButtonText (info.target >= 0 && info.target < (int) targets.size() ? targets[(size_t) info.target].name
                                                                                        : juce::String ("choose a parameter..."));
    if (info.target < 0) targetButton.setColour (juce::TextButton::textColourOffId, Pal::dim);
    removeButton.setColour (juce::TextButton::textColourOffId, Pal::dim);
    sourceButton.onClick = [this] { chooseSource(); };
    targetButton.onClick = [this] { chooseTarget(); };
    removeButton.onClick = [this] { proc.removeModRow (info.row); };
    setMouseCursor (juce::MouseCursor::NormalCursor);
}

void ModRowComp::resized()
{
    const int h = getHeight() - 8;
    sourceButton.setBounds (0, 3, 118, h);
    targetButton.setBounds (128, 3, 260, h);
    removeButton.setBounds (getWidth() - 34, 3, 30, h);
}

void ModRowComp::paint (juce::Graphics& g)
{
    g.setColour (juce::Colours::black.withAlpha (0.7f));
    g.fillRect (0, getHeight() - 1, getWidth(), 1);
    g.setColour (juce::Colours::white.withAlpha (0.04f));
    g.fillRect (0, getHeight(), getWidth(), 1);

    // amount: a horizontal fader, zero in the middle (right +, left -), and the number
    auto a = amountArea().toFloat();
    theme::drawHFader (g, faderLeft, faderRight, a.getCentreY(), info.amount, (int) (reinterpret_cast<juce::pointer_sized_int> (this) >> 4));   // each row its own patch of bakelite
    auto num = juce::Rectangle<float> (faderRight + 14.0f, a.getCentreY() - 11.0f, 60.0f, 22.0f);
    theme::drawWindow (g, num);
    g.setFont (valueFont (14.0f));
    theme::drawGlowText (g, (info.amount >= 0 ? "+" : "") + juce::String (juce::roundToInt (info.amount * 100.0f)) + " %",
                         num.reduced (6.0f, 0.0f).translated (0.0f, 1.0f), juce::Justification::centredLeft,
                         info.amount == 0.0f ? theme::amberDim : theme::amber, info.amount == 0.0f ? 0.0f : 0.9f);
}

void ModRowComp::mouseDown (const juce::MouseEvent& e)
{
    if (! amountArea().contains (e.getPosition())) return;
    if (e.mods.isAltDown()) { info.amount = 0.0f; push(); return; }
    dragStart = info.amount;
}

void ModRowComp::mouseDrag (const juce::MouseEvent& e)
{
    if (! amountArea().contains (e.getMouseDownPosition())) return;
    // the cap follows the mouse along the fader (2 = the whole -100..+100 % travel)
    const float sens = e.mods.isShiftDown() ? 0.001f : 2.0f / (faderRight - faderLeft);
    info.amount = juce::jlimit (-1.0f, 1.0f, dragStart + (float) (e.getDistanceFromDragStartX() - e.getDistanceFromDragStartY()) * sens);
    push();
}

void ModRowComp::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (amountArea().contains (e.getPosition())) { info.amount = 0.0f; push(); }
}

void ModRowComp::chooseSource()
{
    juce::PopupMenu m;
    const bool perNote = info.target < 0 || proc.canModulatePerNote (info.target);
    for (const int s : glimt::sourceMenuOrder)
    {
        if (s == glimt::srcVelocity) m.addSeparator();          // per note: a value for every note
        m.addItem (s + 1, glimt::sourceNames[s], ! glimt::isNoteSource (s) || perNote, s == info.source);
    }
    juce::Component::SafePointer<ModRowComp> safe (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&sourceButton), [safe] (int r)
    {
        if (safe == nullptr || r == 0) return;
        safe->info.source = r - 1;
        safe->sourceButton.setButtonText (glimt::sourceNames[r - 1]);
        safe->push();
    });
}

void ModRowComp::chooseTarget()
{
    const auto& targets = proc.getModTargets();
    juce::PopupMenu m;
    for (int slot = -1; slot < numSlots; ++slot)
    {
        juce::PopupMenu sub;
        for (size_t i = 0; i < targets.size(); ++i)
            if (targets[i].slot == slot)
                sub.addItem ((int) i + 1, targets[i].name,
                             ! glimt::isNoteSource (info.source) || proc.canModulatePerNote ((int) i), (int) i == info.target);
        m.addSubMenu (slot < 0 ? juce::String ("Shared and LFOs") : "Slot " + slotName (slot), sub);
    }
    juce::Component::SafePointer<ModRowComp> safe (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&targetButton), [safe] (int r)
    {
        if (safe == nullptr || r == 0) return;
        safe->info.target = r - 1;
        safe->targetButton.setButtonText (safe->proc.getModTargets()[(size_t) (r - 1)].name);
        safe->targetButton.setColour (juce::TextButton::textColourOffId, Pal::text);
        safe->push();
    });
}

//==============================================================================
LfoPage::LfoPage (GlimtProcessor& p) : proc (p)
{
    setInterceptsMouseClicks (false, true); // the tabs sit in the free part of the top row
    for (int i = 0; i < glimt::numLfos; ++i)
    {
        auto& lv = lfoValues[(size_t) i];
        lv[0] = &add (lfoParamID (i, ParamIDs::lfoShape), "Shape");
        lv[1] = &add (lfoParamID (i, ParamIDs::lfoSync), "Sync");
        lv[2] = &add (lfoParamID (i, ParamIDs::lfoRate), "Rate");
        lv[3] = &add (lfoParamID (i, ParamIDs::lfoDiv), "Division");
        lv[4] = &add (lfoParamID (i, ParamIDs::lfoRetrig), "Retrig");
        lv[5] = &add (lfoParamID (i, ParamIDs::lfoDepth), "Depth");
        for (auto* v : lv) v->setCompact (true);
    }

    viewport.setViewedComponent (&table, false);
    viewport.setScrollBarsShown (true, false);
    viewport.setScrollBarThickness (6);
    addAndMakeVisible (viewport);
    addAndMakeVisible (addButton);
    addButton.setButtonText ("+ ADD MODULATION");
    addButton.onClick = [this] { proc.addModRow (0, -1, 0.25f); };
    refresh();
}

ValueText& LfoPage::add (const juce::String& id, const juce::String& label)
{
    values.push_back (std::make_unique<ValueText> (proc, *proc.apvts.getParameter (id), label));
    addAndMakeVisible (*values.back());
    return *values.back();
}

void LfoPage::refresh()
{
    const auto info = proc.getModRows();
    std::vector<std::tuple<int, int, int>> now;
    for (const auto& r : info) now.emplace_back (r.row, r.source, r.target);
    if (now == shownRows && rows.size() == info.size())
    {
        for (size_t i = 0; i < rows.size(); ++i) rows[i]->sync (info[i]);   // same rows, maybe other amounts
        return;
    }
    shownRows = now;

    rows.clear();
    for (const auto& r : info)
    {
        rows.push_back (std::make_unique<ModRowComp> (proc, r));
        table.addAndMakeVisible (*rows.back());
        keepKeyboardForHost (*rows.back());
    }
    resized();
}

void LfoPage::paint (juce::Graphics& g)
{
    // trays: one under each LFO, one under the table
    for (int i = 0; i < glimt::numLfos; ++i)
        theme::drawTray (g, panels[(size_t) i].toFloat().expanded (2.0f, 0.0f).withTrimmedTop (20.0f));
    theme::drawTray (g, juce::Rectangle<float> ((float) tableHeader.getX() - 2.0f, (float) tableHeader.getY() + 20.0f,
                                                (float) tableHeader.getWidth() + 4.0f, (float) (getHeight() - tableHeader.getY() - 22)));

    for (int i = 0; i < glimt::numLfos; ++i)
    {
        const auto panel = panels[(size_t) i];
        theme::drawPlate (g, panel.withHeight (24).toFloat(), "LFO " + juce::String (i + 1));

        // the shape on a small screen, still (it only changes with Shape)
        const auto bez = panel.withTrimmedTop (32).withHeight (58).toFloat();
        theme::drawBezel (g, bez, false);
        const auto scr = bez.reduced (4.0f);
        g.setColour (juce::Colour (0xff050403));
        g.fillRect (scr);
        theme::drawGrid (g, scr.reduced (4.0f), 24.0f, scr.getHeight() * 0.5f - 4.0f, 0.4f);

        const int shape = (int) proc.apvts.getRawParameterValue (lfoParamID (i, ParamIDs::lfoShape))->load();
        const float depth = proc.apvts.getRawParameterValue (lfoParamID (i, ParamIDs::lfoDepth))->load();   // the curve as tall as Depth
        const auto area = scr.reduced (6.0f, 8.0f);
        const float rnd[] = { 0.3f, -0.6f, 0.8f, -0.1f, 0.5f, -0.9f, 0.2f, 0.7f };
        juce::Path p;
        const int n = 160;
        for (int k = 0; k <= n; ++k)
        {
            const float x = 2.0f * (float) k / (float) n, ph = x - std::floor (x);
            float v = 0.0f;
            switch (shape)
            {
                case 1:  v = 1.0f - 4.0f * std::abs (ph - 0.5f); break;                       // triangle
                case 2:  v = 1.0f - 2.0f * ph; break;                                          // saw
                case 3:  v = ph < 0.5f ? 1.0f : -1.0f; break;                                  // square
                case 4:  v = rnd[juce::jmin (7, (int) (x * 4.0f))]; break;                     // random steps
                case 5:  { const float t = x * 0.5f;                                           // drift: a calm meander
                           v = 0.6f * (0.55f * std::sin (t * 6.0f + 1.3f) + 0.3f * std::sin (t * 13.0f + 4.1f) + 0.15f * std::sin (t * 23.0f + 2.2f)); } break;
                default: v = std::sin (juce::MathConstants<float>::twoPi * ph); break;          // sine
            }
            const float px = area.getX() + area.getWidth() * (float) k / (float) n;
            const float py = area.getCentreY() - v * depth * area.getHeight() * 0.5f;
            if (k == 0) p.startNewSubPath (px, py); else p.lineTo (px, py);
        }
        theme::strokeGlow (g, p, Pal::wave, 1.2f);
        theme::drawGlass (g, scr, 31 + i);
    }

    // the table's plate and column names
    theme::drawPlate (g, tableHeader.withHeight (24).toFloat(), "Modulation");
    auto cols = tableHeader.withTrimmedTop (28).withHeight (14);
    g.setFont (font (10.0f).withExtraKerningFactor (0.1f));
    g.setColour (Pal::dim);
    g.drawText ("SOURCE", cols.withX (cols.getX() + 4).withWidth (118), juce::Justification::centredLeft, false);   // (the rows start at the same x)
    g.drawText ("TARGET  (right-click any value to add one)", cols.withX (cols.getX() + 132).withWidth (300), juce::Justification::centredLeft, false);
    g.drawText ("AMOUNT", cols.withX (cols.getX() + 4 + 402).withWidth (170), juce::Justification::centredLeft, false);

    if (rows.empty())
    {
        g.setColour (Pal::dim);
        g.setFont (font (13.0f));
        g.drawText ("Nothing is modulated yet. Right-click any value, or add a row below.", viewport.getBounds().withHeight (40),
                    juce::Justification::centredLeft, false);
    }
}

void LfoPage::resized()
{
    auto area = getLocalBounds();
    area.removeFromTop (SlotPage::stripH + 8);

    auto lfoRow = area.removeFromTop (240);
    const int gap = 22;
    const int colW = (lfoRow.getWidth() - gap * (glimt::numLfos - 1)) / glimt::numLfos;
    for (int i = 0; i < glimt::numLfos; ++i)
    {
        auto col = juce::Rectangle<int> (lfoRow.getX() + i * (colW + gap), lfoRow.getY(), colW, lfoRow.getHeight());
        panels[(size_t) i] = col;
        col.removeFromTop (32 + 58 + 8);
        auto& lv = lfoValues[(size_t) i];
        // first row: the Rate knob (Division in its place when synced), the Depth knob, the Shape window;
        // under them Hz/Sync and Retrig
        auto top = col.removeFromTop (82);   // a knob cell: label, knob, dots, number
        auto rate = top.removeFromLeft (top.getWidth() * 30 / 100);
        lv[2]->setBounds (rate);
        lv[3]->setBounds (rate);
        lv[5]->setBounds (top.removeFromLeft (rate.getWidth()));
        lv[0]->setBounds (top.reduced (2, 0).withHeight (46));
        col.removeFromTop (6);
        auto bottom = col.reduced (4, 0).withHeight (46);
        lv[1]->setBounds (bottom.removeFromLeft (bottom.getWidth() / 2));
        lv[4]->setBounds (bottom);
    }

    area.removeFromTop (10);
    tableHeader = area.removeFromTop (46);
    const int rowH = 36, buttonH = 34;
    const int room = juce::jmax (rowH, area.getHeight() - buttonH - 4);
    const int wanted = rows.empty() ? 40 : (int) rows.size() * rowH + 2;
    viewport.setBounds (area.withHeight (juce::jmin (room, wanted)));
    addButton.setBounds (juce::Rectangle<int> (area.getX(), viewport.getBottom() + 6, 170, buttonH - 4));

    table.setSize (viewport.getWidth() - 8, juce::jmax (1, (int) rows.size() * rowH));
    for (size_t i = 0; i < rows.size(); ++i)
        rows[i]->setBounds (0, (int) i * rowH, table.getWidth(), rowH);
}

void LfoPage::tick()
{
    for (auto& v : values) v->tickMod();
    for (int i = 0; i < glimt::numLfos; ++i)
    {
        const int shape = (int) proc.apvts.getRawParameterValue (lfoParamID (i, ParamIDs::lfoShape))->load();
        const float depth = proc.apvts.getRawParameterValue (lfoParamID (i, ParamIDs::lfoDepth))->load();
        if (shape != lastShapes[(size_t) i] || depth != lastDepths[(size_t) i])
        {
            lastShapes[(size_t) i] = shape;
            lastDepths[(size_t) i] = depth;
            repaint (panels[(size_t) i]);
        }
    }
    // one knob: Rate when Sync is off, Division (note values) when it is on
    for (int i = 0; i < glimt::numLfos; ++i)
    {
        const bool sync = proc.apvts.getRawParameterValue (lfoParamID (i, ParamIDs::lfoSync))->load() > 0.5f;
        lfoValues[(size_t) i][2]->setVisible (! sync);
        lfoValues[(size_t) i][3]->setVisible (sync);
    }
}

//==============================================================================
void LfoTab::paint (juce::Graphics& g)
{
    const auto b = getLocalBounds().toFloat().reduced (0.0f, 2.0f).withTrimmedBottom (theme::keyDepth);
    theme::drawKey (g, b, selected, isMouseOver(), 3.0f, 4242);
    g.setFont (font (14.0f).withExtraKerningFactor (0.08f));
    theme::drawGlowText (g, "LFO", b.translated (0.0f, selected ? theme::keyDepth - 1.0f : 0.0f), juce::Justification::centred,
                         selected ? theme::amber : theme::keyText, selected ? 0.8f : 0.0f);
}

//==============================================================================
GlimtEditor::GlimtEditor (GlimtProcessor& p)
    : AudioProcessorEditor (p), proc (p)
{
    setLookAndFeel (&look);
    tooltips.setLookAndFeel (&look);
    // Glimt never takes the keyboard (only while a value is being typed): hosts like FL Studio
    // play notes from the computer keyboard, and a plug-in holding the keys would silence them
    addAndMakeVisible (rack);
    rack.setBounds (0, 0, theme::rackW, theme::rackH);
    rack.onPaint = [this] (juce::Graphics& g) { paintRack (g); };
    rack.onRightClick = [this]
    {
        juce::PopupMenu m;
        m.addSectionHeader ("WINDOW SIZE");
        for (int i = 0; i < numScales; ++i)
            m.addItem (i + 1, juce::String (juce::roundToInt (scales[i] * 100.0f)) + " %", true, std::abs (scales[i] - proc.getUiScale()) < 0.01f);
        m.addSeparator();
        m.addSectionHeader ("SAMPLES FOLDER");
        const auto folder = proc.getSamplesFolder();
        m.addItem (100, folder.isDirectory() ? folder.getFullPathName() : juce::String ("not set"), false);
        m.addItem (101, "Choose samples folder...");
        juce::Component::SafePointer<GlimtEditor> safe (this);
        m.showMenuAsync (juce::PopupMenu::Options(), [safe] (int r)
        {
            if (safe == nullptr || r == 0) return;
            if (r == 101) safe->chooseSamplesFolder();
            else if (r <= numScales) safe->applyScale (scales[r - 1]);
        });
    };
    rack.onPaintOver = [this] (juce::Graphics& g)
    {
        if (! dragHover) return;
        g.setColour (Pal::accent);
        g.drawRoundedRectangle (pageArea.toFloat().withTrimmedTop ((float) SlotPage::stripH).expanded (2.0f), 5.0f, 1.5f);
    };

    for (int s = 0; s < numSlots; ++s)
    {
        pages.push_back (std::make_unique<SlotPage> (proc, s));
        rack.addChildComponent (*pages.back());
    }
    lfoPage = std::make_unique<LfoPage> (proc);
    rack.addChildComponent (*lfoPage);

    for (int s = 0; s < numSlots; ++s)
    {
        tabs.push_back (std::make_unique<SlotTab> (proc, s));
        tabs.back()->onSelect = [this] (int i) { selectSlot (i); };
        tabs.back()->onOpen   = [this] (int i) { selectSlot (i); openChooser(); };
        rack.addAndMakeVisible (*tabs.back());
    }
    lfoTab = std::make_unique<LfoTab> (proc);
    lfoTab->onSelect = [this] { showLfoPage(); };
    rack.addAndMakeVisible (*lfoTab);

    for (auto* b : { &prevButton, &nextButton, &fileButton, &detectButton,
                     &presetPrev, &presetNext, &presetButton, &saveButton, &undoButton, &redoButton })
        rack.addAndMakeVisible (*b);

    presetPrev.setTooltip ("Previous preset");
    presetNext.setTooltip ("Next preset");
    presetButton.setTooltip ("Presets: load, save, rename, delete");
    prevButton.setTooltip ("Previous sound in the same folder");
    nextButton.setTooltip ("Next sound in the same folder");
    fileButton.setTooltip ("Open a sound (or drop one on the wave)");
    detectButton.setTooltip ("Find the sample's root note");
    presetPrev.onClick   = [this] { proc.stepPreset (-1); };
    presetNext.onClick   = [this] { proc.stepPreset (+1); };
    presetButton.onClick = [this] { showPresetMenu(); };
    saveButton.onClick   = [this] { askPresetName(); };
    undoButton.onClick   = [this] { proc.undoManager.undo(); };
    redoButton.onClick   = [this] { proc.undoManager.redo(); };
    saveButton.setButtonText ("SAVE");
    undoButton.setButtonText ({});
    redoButton.setButtonText ({});
    // the small buttons pressed often and fast are black rubber, like on old machines
    for (auto* b : { &presetPrev, &presetNext, &prevButton, &nextButton, &undoButton, &redoButton })
        b->getProperties().set ("rubber", true);
    undoButton.getProperties().set ("icon", "undo");
    redoButton.getProperties().set ("icon", "redo");
    undoButton.setTooltip ("Undo");
    redoButton.setTooltip ("Redo");
    presetButton.getProperties().set ("window", true);
    fileButton.getProperties().set ("window", true);

    prevButton.onClick   = [this] { proc.stepFile (slot(), -1); };
    nextButton.onClick   = [this] { proc.stepFile (slot(), +1); };
    fileButton.onClick   = [this] { openChooser(); };
    detectButton.onClick = [this] { proc.detectRoot (slot()); };
    detectButton.setButtonText ("DETECT");

    for (auto* b : { &toneButton, &toneMenuButton, &snapButton })
        rack.addAndMakeVisible (*b);
    toneButton.setButtonText ("TONE");
    snapButton.setButtonText ("SNAP");
    toneButton.getProperties().set ("led", true);
    toneMenuButton.setButtonText ({});
    toneMenuButton.getProperties().set ("icon", "down");
    toneMenuButton.setTooltip ("Reference tone: wave and level");
    snapButton.getProperties().set ("led", true);
    toneButton.setClickingTogglesState (true);
    snapButton.setClickingTogglesState (true);
    toneButton.setTooltip ("Reference tone at the note you play, to tune by ear");
    snapButton.setTooltip ("Markers on the wave snap to zero crossings (hold Shift to skip)");
    toneAttachment = std::make_unique<juce::ButtonParameterAttachment> (*proc.apvts.getParameter (ParamIDs::refTone), toneButton, &proc.undoManager);
    snapAttachment = std::make_unique<juce::ButtonParameterAttachment> (*proc.apvts.getParameter (ParamIDs::snap), snapButton);
    toneMenuButton.onClick = [this] { showToneSettings(); };

    detectionLabel.setFont (valueFont (13.0f));
    detectionLabel.setColour (juce::Label::textColourId, theme::amberDim);
    detectionLabel.setJustificationType (juce::Justification::centredRight);
    rack.addAndMakeVisible (detectionLabel);

    // window size: 80 / 100 / 125 %
    const char* sizeNames[3] = { "80 %", "100 %", "125 %" };
    for (int i = 0; i < 3; ++i)
    {
        auto& b = sizeButtons[i];
        b.setButtonText (sizeNames[i]);
        b.setClickingTogglesState (true);
        b.setRadioGroupId (4711);
        b.setColour (juce::TextButton::textColourOffId, Pal::dim);
        b.setColour (juce::TextButton::textColourOnId, Pal::accent);
        b.onClick = [this, i] { if (sizeButtons[i].getToggleState()) applyScale (scales[sizeIndex[i]]); };
        rack.addAndMakeVisible (b);
    }

    layoutRack();
    proc.addChangeListener (this);
    selectSlot (proc.getSelectedSlot());
    keepKeyboardForHost (*this);
    // the screens are updated on every refresh of the display, in step with it: a timer drifts against the
    // display and now and then shows one frame twice and skips the next, which reads as a stutter
    vblank = std::make_unique<juce::VBlankAttachment> (this, [this] { timerCallback(); });
    // a small screen: open at the biggest size that fits, whatever was saved
    float startScale = proc.getUiScale();
    if (auto* d = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay())
        for (int i = numScales - 1; i >= 0; --i)
            if (scales[i] <= startScale + 0.001f
                && ((float) theme::rackW * scales[i] <= (float) d->userArea.getWidth() - 40.0f
                    && (float) theme::rackH * scales[i] <= (float) d->userArea.getHeight() - 80.0f || i == 0))
            { startScale = scales[i]; break; }
    applyScale (startScale);
}

// the reference tone's wave and level, in a small pop-up next to the tone button
void GlimtEditor::showToneSettings()
{
    struct ToneSettings : public juce::Component
    {
        explicit ToneSettings (GlimtProcessor& p)
            : wave (p, *p.apvts.getParameter (ParamIDs::refWave), "Wave"),
              level (p, *p.apvts.getParameter (ParamIDs::refLevel), "Level")
        {
            addAndMakeVisible (wave);
            addAndMakeVisible (level);
            setSize (190, 54);
        }
        void resized() override
        {
            auto r = getLocalBounds().reduced (4);
            wave.setBounds (r.removeFromLeft (r.getWidth() / 2).reduced (2, 0));
            level.setBounds (r.reduced (2, 0));
        }
        ValueText wave, level;
    };
    juce::CallOutBox::launchAsynchronously (std::make_unique<ToneSettings> (proc), toneMenuButton.getBounds(), &rack);
}

GlimtEditor::~GlimtEditor()
{
    vblank.reset();
    stopTimer();
    proc.removeChangeListener (this);
    tooltips.setLookAndFeel (nullptr);
    setLookAndFeel (nullptr);
}

void GlimtEditor::selectSlot (int s)
{
    showingLfo = false;
    proc.setSelectedSlot (s);
    for (int i = 0; i < numSlots; ++i)
    {
        pages[(size_t) i]->setVisible (i == s);
        tabs[(size_t) i]->selected = (i == s);
        tabs[(size_t) i]->repaint();
    }
    lfoPage->setVisible (false);
    lfoTab->selected = false;
    lfoTab->repaint();
    refreshFromProcessor();
}

void GlimtEditor::showLfoPage()
{
    showingLfo = true;
    for (int i = 0; i < numSlots; ++i)
    {
        pages[(size_t) i]->setVisible (false);
        tabs[(size_t) i]->selected = false;
        tabs[(size_t) i]->repaint();
    }
    lfoPage->refresh();
    lfoPage->setVisible (true);
    lfoTab->selected = true;
    lfoTab->repaint();
}

void GlimtEditor::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (0xff0b0806));
}

void GlimtEditor::paintRack (juce::Graphics& g)
{
    const auto all = rack.getLocalBounds().toFloat();
    const float cw = (float) theme::cheekW;
    theme::drawCheek (g, all.withWidth (cw), true);
    theme::drawCheek (g, all.withTrimmedLeft (all.getWidth() - cw), false);
    const auto panel = all.reduced (cw, 0.0f);
    theme::drawMetal (g, panel);
    theme::drawScrew (g, panel.getTopLeft() + juce::Point<float> (12.5f, 12.5f), 5.5f, 30.0f);
    theme::drawScrew (g, panel.getTopRight() + juce::Point<float> (-12.5f, 12.5f), 5.5f, 110.0f);
    theme::drawScrew (g, panel.getBottomLeft() + juce::Point<float> (12.5f, -12.5f), 5.5f, 160.0f);
    theme::drawScrew (g, panel.getBottomRight() + juce::Point<float> (-12.5f, -12.5f), 5.5f, 75.0f);

    // header captions and the line between presets and sample
    g.setFont (font (10.0f).withExtraKerningFactor (0.12f));
    g.setColour (Pal::dim);
    g.drawText ("PRESET", presetHeader.withHeight (12).translated (2, 0), juce::Justification::centredLeft, false);
    g.drawText ("SAMPLE " + slotName (slot()), sampleHeader.withHeight (12).translated (2, 0), juce::Justification::centredLeft, false);
    g.setColour (juce::Colours::black.withAlpha (0.8f));
    g.fillRect (presetHeader.getRight() + 12, presetHeader.getY() + 4, 1, presetHeader.getHeight() - 6);
    g.setColour (juce::Colours::white.withAlpha (0.07f));
    g.fillRect (presetHeader.getRight() + 13, presetHeader.getY() + 4, 1, presetHeader.getHeight() - 6);

    // footer: the SIZE caption and the badge
    g.setColour (Pal::dim);
    g.setFont (font (10.0f).withExtraKerningFactor (0.12f));
    g.drawText ("SIZE", footerArea.withWidth (34), juce::Justification::centredLeft, false);
    theme::drawBadge (g, footerArea.toFloat().removeFromRight (206.0f).withSizeKeepingCentre (206.0f, 26.0f));
}

void GlimtEditor::applyScale (float s)
{
    int idx = 2;
    for (int i = 0; i < numScales; ++i) if (std::abs (scales[i] - s) < 0.01f) idx = i;
    s = scales[idx];
    for (int i = 0; i < 3; ++i)
        sizeButtons[i].setToggleState (std::abs (scales[sizeIndex[i]] - s) < 0.01f, juce::dontSendNotification);
    proc.setUiScale (s);
    setSize (juce::roundToInt ((float) theme::rackW * s), juce::roundToInt ((float) theme::rackH * s));
}

void GlimtEditor::resized()
{
    rack.setTransform (juce::AffineTransform::scale (proc.getUiScale()));
}

void GlimtEditor::layoutRack()
{
    // the metal panel between the cheeks, with the same inner width as before (972)
    juce::Rectangle<int> area (theme::cheekW + 24, 16, theme::rackW - 2 * theme::cheekW - 48, theme::rackH - 30);
    footerArea = area.removeFromBottom (28);
    area.removeFromBottom (6);
    {
        auto f = footerArea.withTrimmedLeft (40).withWidth (156).withSizeKeepingCentre (156, 22);
        for (auto& b : sizeButtons) b.setBounds (f.removeFromLeft (52));
    }

    auto header = area.removeFromTop (42);

    // left: presets and undo (caption "PRESET" is painted above the buttons)
    presetHeader = header.removeFromLeft (370);
    auto presets = presetHeader.withTrimmedTop (12);
    presetPrev.setBounds (presets.removeFromLeft (28));
    redoButton.setBounds (presets.removeFromRight (30));
    presets.removeFromRight (4);
    undoButton.setBounds (presets.removeFromRight (30));
    presets.removeFromRight (10);
    saveButton.setBounds (presets.removeFromRight (50));
    presets.removeFromRight (6);
    presetNext.setBounds (presets.removeFromRight (28));
    presetButton.setBounds (presets.reduced (6, 0));
    header.removeFromLeft (25);

    // right: the open slot's sample file
    sampleHeader = header;
    auto sampleRow = header.withTrimmedTop (12);
    snapButton.setBounds (sampleRow.removeFromRight (62));
    sampleRow.removeFromRight (4);
    toneMenuButton.setBounds (sampleRow.removeFromRight (20));
    sampleRow.removeFromRight (2);
    toneButton.setBounds (sampleRow.removeFromRight (62));
    sampleRow.removeFromRight (10);
    detectButton.setBounds (sampleRow.removeFromRight (60));
    sampleRow.removeFromRight (4);
    detectionLabel.setBounds (sampleRow.removeFromRight (104));
    sampleRow.removeFromRight (4);
    prevButton.setBounds (sampleRow.removeFromLeft (28));
    nextButton.setBounds (sampleRow.removeFromRight (28));
    fileButton.setBounds (sampleRow.reduced (6, 0));
    fileButton.getProperties().set ("left", true);

    area.removeFromTop (8);
    pageArea = area;
    for (auto& pg : pages) pg->setBounds (pageArea);
    lfoPage->setBounds (pageArea);

    // tabs on the left of the slot page's top row
    auto tabRow = pageArea.withHeight (SlotPage::stripH);
    for (auto& t : tabs) t->setBounds (tabRow.removeFromLeft (136));   // room for M and S, still left of KEYS
    lfoTab->setBounds (tabRow.removeFromLeft (54));
}

void GlimtEditor::refreshFromProcessor()
{
    const int s = slot();
    for (int i = 0; i < numSlots; ++i)
    {
        pages[(size_t) i]->setSample (proc.getSample (i));
        tabs[(size_t) i]->repaint();
    }
    const auto f = proc.getCurrentFile (s);
    const auto missing = proc.getMissingFile (s);
    fileButton.getProperties().set ("missing", missing != juce::File());
    fileButton.setButtonText (f.existsAsFile() ? f.getFileName()
                              : missing != juce::File() ? missing.getFileName() + "  (missing)" : juce::String ("Open a sound..."));
    const auto pn = proc.getPresetName();
    presetButton.setButtonText (pn.isNotEmpty() ? pn : juce::String ("Presets"));
    presetButton.setColour (juce::TextButton::textColourOffId, pn.isNotEmpty() ? Pal::text : Pal::dim);
    detectionLabel.setText (proc.getDetectionText (s), juce::dontSendNotification);
    if (lfoPage != nullptr) lfoPage->refresh();
    repaint();
}

void GlimtEditor::changeListenerCallback (juce::ChangeBroadcaster*)
{
    refreshFromProcessor();
}

void GlimtEditor::timerCallback()
{
    if (showingLfo) lfoPage->tick();
    else            pages[(size_t) slot()]->tick();
    for (auto& t : tabs) t->tick();

    undoButton.setAlpha (proc.undoManager.canUndo() ? 1.0f : 0.35f);
    redoButton.setAlpha (proc.undoManager.canRedo() ? 1.0f : 0.35f);
}

void GlimtEditor::showPresetMenu()
{
    const auto presets = proc.getPresets();
    const auto current = proc.getPresetName();

    juce::PopupMenu m;
    m.addItem (1002, "Init (blank)", true, current == GlimtProcessor::initPresetName);
    m.addSeparator();
    if (presets.isEmpty())
        m.addItem (999, "No presets yet", false);
    for (int i = 0; i < presets.size(); ++i)
    {
        const auto name = presets[i].getFileNameWithoutExtension();
        m.addItem (i + 1, name, true, name == current);
    }
    m.addSeparator();
    m.addItem (1001, "Save as...");
    const bool named = proc.hasPresetFile();
    m.addItem (1004, named ? "Rename \"" + current + "\"..." : juce::String ("Rename..."), named);
    m.addItem (1005, named ? "Delete \"" + current + "\"" : juce::String ("Delete"), named);
    m.addItem (1003, "Open presets folder");

    juce::Component::SafePointer<GlimtEditor> safe (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&presetButton),
                     [safe, presets] (int result)
                     {
                         if (safe == nullptr || result == 0) return;
                         auto& pr = safe->proc;
                         if (result >= 1 && result <= presets.size()) pr.loadPreset (presets[result - 1]);
                         else if (result == 1001) safe->askPresetName();
                         else if (result == 1002) pr.loadInitPreset();
                         else if (result == 1004) safe->askRenamePreset();
                         else if (result == 1005) safe->askDeletePreset();
                         else if (result == 1003)
                         {
                             auto folder = GlimtProcessor::presetFolder();
                             folder.createDirectory();
                             folder.startAsProcess();
                         }
                     });
}

void GlimtEditor::askPresetName()
{
    auto* w = new juce::AlertWindow ("Save preset",
                                     "Sound settings and the sample files of all four slots",
                                     juce::MessageBoxIconType::NoIcon, this);
    w->addTextEditor ("name", proc.getPresetName() == GlimtProcessor::initPresetName ? juce::String() : proc.getPresetName(), "Name:");
    // the samples stay where they are; this puts copies next to the preset, to take it to another computer
    auto copyToggle = std::make_shared<juce::ToggleButton> ("Copy the samples next to the preset");
    copyToggle->setSize (300, 24);
    w->addCustomComponent (copyToggle.get());
    w->addButton ("Save", 1, juce::KeyPress (juce::KeyPress::returnKey));
    w->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));

    juce::Component::SafePointer<GlimtEditor> safe (this);
    w->enterModalState (true, juce::ModalCallbackFunction::create ([safe, w, copyToggle] (int result)
    {
        if (safe == nullptr || result != 1) return;
        const auto name = w->getTextEditorContents ("name").trim();
        const bool copy = copyToggle->getToggleState();
        if (GlimtProcessor::presetFileName (name).isEmpty()) return;
        if (GlimtProcessor::presetFileName (name) == GlimtProcessor::initPresetName)
        {
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::NoIcon, "Save preset",
                                                    "\"Init\" is the blank preset. Please choose another name.", "OK", safe.getComponent());
            return;
        }
        // the same name again: ask before replacing (unless it is the preset that is open)
        if (GlimtProcessor::presetFile (name).existsAsFile()
            && GlimtProcessor::presetFileName (name) != safe->proc.getPresetName())
        {
            juce::AlertWindow::showOkCancelBox (juce::MessageBoxIconType::NoIcon, "Replace preset?",
                                                "A preset called \"" + name + "\" already exists. Replace it?",
                                                "Replace", "Cancel", safe.getComponent(),
                                                juce::ModalCallbackFunction::create ([safe, name, copy] (int ok)
                                                {
                                                    if (safe != nullptr && ok == 1) safe->proc.savePreset (name, copy);
                                                }));
            return;
        }
        safe->proc.savePreset (name, copy);
    }), true);
}

void GlimtEditor::askRenamePreset()
{
    const auto current = proc.getPresetName();
    auto* w = new juce::AlertWindow ("Rename preset", {}, juce::MessageBoxIconType::NoIcon, this);
    w->addTextEditor ("name", current, "New name:");
    w->addButton ("Rename", 1, juce::KeyPress (juce::KeyPress::returnKey));
    w->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));

    juce::Component::SafePointer<GlimtEditor> safe (this);
    w->enterModalState (true, juce::ModalCallbackFunction::create ([safe, w, current] (int result)
    {
        if (safe == nullptr || result != 1) return;
        const auto name = w->getTextEditorContents ("name").trim();
        if (name.isEmpty() || GlimtProcessor::presetFileName (name) == current) return;
        if (! safe->proc.renamePreset (name))
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::NoIcon, "Rename preset",
                                                    "Couldn't rename: a preset with that name may already exist.", "OK", safe.getComponent());
    }), true);
}

void GlimtEditor::askDeletePreset()
{
    const auto current = proc.getPresetName();
    juce::Component::SafePointer<GlimtEditor> safe (this);
    juce::AlertWindow::showOkCancelBox (juce::MessageBoxIconType::NoIcon, "Delete preset?",
                                        "\"" + current + "\" goes to the Trash. The sound stays loaded.",
                                        "Delete", "Cancel", this,
                                        juce::ModalCallbackFunction::create ([safe] (int ok)
                                        {
                                            if (safe != nullptr && ok == 1) safe->proc.deletePreset();
                                        }));
}

void GlimtEditor::parentHierarchyChanged()
{
    // on Windows a click activates the plug-in window for typing unless the top component says no
    if (auto* top = getTopLevelComponent())
        top->setMouseClickGrabsKeyboardFocus (false);
}

void GlimtEditor::openChooser()
{
    const int s = slot();
    const auto current = proc.getCurrentFile (s);
    const auto missing = proc.getMissingFile (s);
    auto dir = current.existsAsFile() ? current.getParentDirectory()
                                      : juce::File::getSpecialLocation (juce::File::userMusicDirectory);
    if (missing != juce::File() && proc.getSamplesFolder().isDirectory()) dir = proc.getSamplesFolder();

    const auto title = missing != juce::File() ? "Where is " + missing.getFileName() + "?" : "Open a sound for slot " + slotName (s);
    chooser = std::make_unique<juce::FileChooser> (title, dir, GlimtProcessor::audioWildcard());
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                          [this, s, missing] (const juce::FileChooser& fc)
                          {
                              const auto f = fc.getResult();
                              if (! f.existsAsFile()) return;
                              if (missing != juce::File()) proc.locateMissing (s, f);   // and the others next to it
                              else proc.userLoadSample (s, f);
                          });
}

// once per computer: where the samples live, so lost ones can be found by name
void GlimtEditor::chooseSamplesFolder()
{
    const auto start = proc.getSamplesFolder().isDirectory() ? proc.getSamplesFolder()
                                                              : juce::File::getSpecialLocation (juce::File::userMusicDirectory);
    chooser = std::make_unique<juce::FileChooser> ("Your samples folder (Glimt looks here for lost samples)", start);
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
                          [this] (const juce::FileChooser& fc)
                          {
                              const auto d = fc.getResult();
                              if (d.isDirectory()) proc.setSamplesFolder (d);
                          });
}

bool GlimtEditor::isInterestedInFileDrag (const juce::StringArray& files)
{
    for (const auto& f : files)
        if (juce::File (f).hasFileExtension ("wav;aif;aiff;flac;ogg;mp3")) return true;
    return false;
}

// dropped on a tab: into that slot (and open it); anywhere else: into the open slot
void GlimtEditor::filesDropped (const juce::StringArray& files, int x, int y)
{
    dragHover = false;
    int target = slot();
    const auto pt = rack.getLocalPoint (this, juce::Point<int> (x, y));
    for (int i = 0; i < numSlots; ++i)
        if (tabs[(size_t) i]->getBounds().contains (pt)) target = i;

    for (const auto& f : files)
    {
        if (proc.userLoadSample (target, juce::File (f)))
            break;
    }
    if (target != slot() || showingLfo) selectSlot (target);   // show where the sound went
    repaint();
}
