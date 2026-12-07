#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include "BinaryData.h"

// The hardware look: textures, built-in fonts and the small pieces of "metal" that are drawn
// in code (screws, the badge, wood cheeks). Everything here is cached after the first use.
namespace theme
{
    inline const juce::Colour amber     { 0xffffb84a };
    inline const juce::Colour amberDim  { 0xffb48740 };
    inline const juce::Colour amberOff  { 0xff6e5a3c };
    inline const juce::Colour label     { 0xffb8ad99 };
    inline const juce::Colour keyText   { 0xffd9cfbd };
    inline const juce::Colour waveCol   { 0xffc9bca3 };
    inline const juce::Colour red       { 0xffff5a3c };

    constexpr int rackW = 1080, rackH = 762, cheekW = 30;   // taller since the values became knobs

    inline juce::Typeface::Ptr faceFrom (const char* name)
    {
        int size = 0;
        if (auto* data = BinaryData::getNamedResource (name, size))
            if (size > 1000)
                return juce::Typeface::createSystemTypefaceFor (data, (size_t) size);
        return {};
    }

    inline juce::Typeface::Ptr labelFace() { static auto f = faceFrom ("BarlowCondensedBold_ttf"); return f; }
    inline juce::Typeface::Ptr valueFace() { static auto f = faceFrom ("VT323Regular_ttf"); return f; }

    // labels, titles, keys: Barlow Condensed Bold (system bold if the font is missing)
    inline juce::Font labelFont (float px)
    {
        if (auto f = labelFace()) return juce::Font (juce::FontOptions (f).withPointHeight (px));
        return juce::Font (juce::FontOptions (px * 1.1f, juce::Font::bold));
    }

    // values in the amber windows: VT323, drawn a third bigger because the pixel font is small
    inline juce::Font valueFont (float px)
    {
        if (auto f = valueFace()) return juce::Font (juce::FontOptions (f).withPointHeight (px * 1.3f));
        return juce::Font (juce::FontOptions (px));
    }

    inline juce::Image image (const char* name)
    {
        int size = 0;
        if (auto* data = BinaryData::getNamedResource (name, size))
            return juce::ImageCache::getFromMemory (data, size);
        return {};
    }

    inline void drawImageFill (juce::Graphics& g, const juce::Image& img, juce::Rectangle<float> r)
    {
        if (img.isValid())
        {
            // fillDestination scales the picture past r on one side: clip, or the metal spills over the wood
            juce::Graphics::ScopedSaveState save (g);
            g.reduceClipRegion (r.getSmallestIntegerContainer());
            g.setOpacity (1.0f);   // drawImage uses the alpha of the last colour set: draw images fully opaque
            g.drawImage (img, r, juce::RectanglePlacement::fillDestination);
        }
    }

    // fills r (clipped to a rounded rectangle) with a patch of a texture; seed picks the patch,
    // so neighbouring keys and plates don't look stamped from the same piece
    inline void drawTexture (juce::Graphics& g, const juce::Image& img, juce::Rectangle<float> r, int seed, float corner)
    {
        if (! img.isValid()) return;
        juce::Graphics::ScopedSaveState save (g);
        juce::Path clip;
        clip.addRoundedRectangle (r, corner);
        g.reduceClipRegion (clip);
        const float sw = juce::jmin ((float) img.getWidth(), r.getWidth() * 2.0f);
        const float sh = juce::jmin ((float) img.getHeight(), r.getHeight() * 2.0f);
        juce::Random rnd (seed);
        g.setOpacity (1.0f);   // drawImage uses the alpha of the last colour set
        const int sx = (int) (rnd.nextFloat() * ((float) img.getWidth() - sw));
        const int sy = (int) (rnd.nextFloat() * ((float) img.getHeight() - sh));
        g.drawImage (img, juce::roundToInt (r.getX()), juce::roundToInt (r.getY()), juce::roundToInt (r.getWidth()), juce::roundToInt (r.getHeight()),
                     sx, sy, (int) sw, (int) sh);
    }

    // A black rubber button in its socket (M, S, the arrows, undo / redo): matte grain from a photo,
    // a soft dome of light, no shine. Pressed it sinks a pixel and goes darker.
    inline juce::Rectangle<float> rubberCap (juce::Rectangle<float> cell, bool pressed)
    {
        // not taller than about its width: a squat button, not a strip
        auto cap = cell.reduced (2.5f, 3.0f);
        cap = cap.withSizeKeepingCentre (cap.getWidth(), juce::jmin (cap.getHeight(), cap.getWidth() * 1.2f));
        return pressed ? cap.translated (0.0f, 1.0f) : cap;
    }

    // light: for a lit button (M, S switched on), the colour of the lamp behind the rubber
    inline void drawRubber (juce::Graphics& g, juce::Rectangle<float> cell, bool pressed, bool over, int seed,
                            juce::Colour light = juce::Colours::transparentBlack)
    {
        const float corner = 4.0f;
        const auto rest = rubberCap (cell, false);

        // the socket: a soft dark ring the button sits in
        g.setColour (juce::Colours::black.withAlpha (0.22f));
        g.fillRoundedRectangle (rest.expanded (2.5f, 2.0f).translated (0.0f, 1.0f), corner + 2.5f);
        g.setColour (juce::Colours::black.withAlpha (0.40f));
        g.fillRoundedRectangle (rest.expanded (1.2f, 1.0f).translated (0.0f, 1.0f), corner + 1.2f);

        const auto r = rubberCap (cell, pressed);
        const auto tex = image ("rubber_jpg");
        if (tex.isValid()) drawTexture (g, tex, r, seed, corner);
        else { g.setColour (juce::Colour (0xff302e2d)); g.fillRoundedRectangle (r, corner); }

        juce::Graphics::ScopedSaveState save (g);
        juce::Path clip;
        clip.addRoundedRectangle (r, corner);
        g.reduceClipRegion (clip);
        if (pressed)
        {
            g.setColour (juce::Colours::black.withAlpha (0.22f));
            g.fillRect (r);
            juce::ColourGradient top (juce::Colours::black.withAlpha (0.45f), 0.0f, r.getY(),
                                      juce::Colours::transparentBlack, 0.0f, r.getY() + 5.0f, false);
            g.setGradientFill (top);
            g.fillRect (r);
            if (light.getAlpha() > 0)
            {
                // lit from behind: the rubber glows in the lamp's colour, strongest in the middle
                juce::ColourGradient lamp (light.withAlpha (0.55f), r.getCentreX(), r.getCentreY() + 1.0f,
                                           light.withAlpha (0.12f), r.getRight(), r.getBottom(), true);
                g.setGradientFill (lamp);
                g.fillRect (r);
            }
        }
        else
        {
            juce::ColourGradient dome (juce::Colours::white.withAlpha (over ? 0.08f : 0.05f), 0.0f, r.getY(),
                                       juce::Colours::black.withAlpha (0.42f), 0.0f, r.getBottom(), false);
            dome.addColour (0.45, juce::Colours::transparentBlack);
            g.setGradientFill (dome);
            g.fillRect (r);
            g.setColour (juce::Colours::white.withAlpha (0.07f));          // a faint rim on the edge
            g.drawRoundedRectangle (r.reduced (0.5f), corner, 1.0f);
        }
    }

    // Fine grain for the glass screens: one small tile of light and dark specks, made once and tiled
    inline const juce::Image& grainTile()
    {
        static const juce::Image tile = []
        {
            juce::Image im (juce::Image::ARGB, 192, 192, true);
            juce::Random rnd (1234);
            juce::Image::BitmapData bd (im, juce::Image::BitmapData::writeOnly);
            for (int y = 0; y < 192; ++y)
                for (int x = 0; x < 192; ++x)
                {
                    const float v = (rnd.nextFloat() + rnd.nextFloat() + rnd.nextFloat()) / 1.5f - 1.0f;   // roughly bell-shaped, -1..1
                    if (v > 0.25f)       bd.setPixelColour (x, y, juce::Colours::white.withAlpha (juce::jmin (0.13f, (v - 0.25f) * 0.18f)));
                    else if (v < -0.25f) bd.setPixelColour (x, y, juce::Colours::black.withAlpha (juce::jmin (0.16f, (-v - 0.25f) * 0.22f)));
                }
            return im;
        }();
        return tile;
    }

    inline void drawGrain (juce::Graphics& g, juce::Rectangle<float> r)
    {
        juce::Graphics::ScopedSaveState save (g);
        g.reduceClipRegion (r.toNearestInt());
        g.setTiledImageFill (grainTile(), (int) r.getX(), (int) r.getY(), 1.0f);
        g.fillRect (r);
    }

    // A recessed tray under a group of controls: half a tone darker than the panel, a soft inner shadow
    inline void drawTray (juce::Graphics& g, juce::Rectangle<float> r)
    {
        const float corner = 4.0f;
        g.setColour (juce::Colours::black.withAlpha (0.24f));
        g.fillRoundedRectangle (r, corner);
        juce::Graphics::ScopedSaveState save (g);
        juce::Path clip;
        clip.addRoundedRectangle (r, corner);
        g.reduceClipRegion (clip);
        juce::ColourGradient top (juce::Colours::black.withAlpha (0.45f), 0.0f, r.getY(),
                                  juce::Colours::transparentBlack, 0.0f, r.getY() + 7.0f, false);
        g.setGradientFill (top);
        g.fillRect (r);
        for (auto side : { 0, 1 })
        {
            const float x = side == 0 ? r.getX() : r.getRight() - 5.0f;
            juce::ColourGradient edge (juce::Colours::black.withAlpha (side == 0 ? 0.3f : 0.0f), x, 0.0f,
                                       juce::Colours::black.withAlpha (side == 0 ? 0.0f : 0.3f), x + 5.0f, 0.0f, false);
            g.setGradientFill (edge);
            g.fillRect (x, r.getY(), 5.0f, r.getHeight());
        }
        g.setColour (juce::Colours::white.withAlpha (0.07f));
        g.drawHorizontalLine ((int) r.getBottom() - 1, r.getX() + corner, r.getRight() - corner);
    }

    // A black bakelite knob with a knurled rim, an engraved scale of dots and an amber pointer.
    // value: 0..1 over 270 degrees. arcFrom / arcTo (0..1): a glowing arc around it (modulation, or a bipolar amount)
    constexpr float knobDots = 7.5f;   // the scale of dots sits this far out from the knob's rim

    // How brightly a scale mark at t (0..1) is lit by modulation running from 'from' to 'to':
    // fully inside the range, fading out over a tenth beyond it (so the light moves smoothly, not in 10 % steps)
    inline float markLight (float t, float from, float to)
    {
        if (from < 0.0f) return 0.0f;   // not modulated (a tiny range still lights the mark it sits on: no blinking as it passes zero)
        const float lo = juce::jmin (from, to), hi = juce::jmax (from, to);
        const float d = t < lo ? lo - t : (t > hi ? t - hi : 0.0f);
        return juce::jlimit (0.0f, 1.0f, 1.0f - d / 0.1f);
    }

    // a small lamp: a warm halo, then the lit mark itself (drawn by the caller's shape) in amber
    inline void drawLampHalo (juce::Graphics& g, juce::Rectangle<float> mark, float k, float spread)
    {
        if (k <= 0.0f) return;
        const auto c = mark.getCentre();
        const float r = juce::jmax (mark.getWidth(), mark.getHeight()) * 0.5f + spread;
        juce::ColourGradient halo (amber.withAlpha (0.45f * k), c.x, c.y, amber.withAlpha (0.0f), c.x + r, c.y, true);
        g.setGradientFill (halo);
        if (mark.getWidth() > mark.getHeight() * 2.0f)   // a tick: a stretched glow
            g.fillRoundedRectangle (mark.expanded (spread * 0.8f, spread * 0.6f), spread);
        else
            g.fillEllipse (juce::Rectangle<float> (r * 2.0f, r * 2.0f).withCentre (c));
    }

    inline juce::Colour markColour (float k)   // unlit engraving -> amber lamp
    {
        return juce::Colour (0xff968c7a).withAlpha (0.6f).interpolatedWith (amber, k);
    }

    inline void drawKnob (juce::Graphics& g, juce::Point<float> c, float radius, float value, bool bright,
                          float arcFrom = -1.0f, float arcTo = -1.0f, bool dots = true)
    {
        const float a0 = juce::MathConstants<float>::pi * 1.25f, span = juce::MathConstants<float>::pi * 1.5f;   // 7:30 to 4:30
        auto pointAt = [&c] (float r, float a) { return juce::Point<float> (c.x + r * std::sin (a), c.y - r * std::cos (a)); };
        const float start = -span * 0.5f;   // angles measured from 12 o'clock

        // the scale: dots that light up like lamps where modulation takes the value (arcFrom -> arcTo)
        if (dots)
            for (int i = 0; i <= 10; ++i)
            {
                const float t = (float) i / 10.0f;
                const auto p = pointAt (radius + knobDots, start + span * t);
                const auto dot = juce::Rectangle<float> (3.0f, 3.0f).withCentre (p);
                const float k = markLight (t, arcFrom, arcTo);
                drawLampHalo (g, dot, k, 4.0f);
                g.setColour (markColour (k));
                g.fillEllipse (dot);
                if (k > 0.95f)
                {
                    g.setColour (juce::Colour (0xffffe2aa));   // the hot centre of a fully lit lamp
                    g.fillEllipse (juce::Rectangle<float> (1.2f, 1.2f).withCentre (p));
                }
            }
        juce::ignoreUnused (a0);

        // shadow under it
        g.setColour (juce::Colours::black.withAlpha (0.55f));
        g.fillEllipse (juce::Rectangle<float> (radius * 2.0f + 2.0f, radius * 2.0f + 2.0f).withCentre (c.translated (0.0f, 2.0f)));

        // knurled rim: the bakelite photo, darkened, with ridges over it
        const auto body = juce::Rectangle<float> (radius * 2.0f, radius * 2.0f).withCentre (c);
        const auto bakelite = image ("bakelite_jpg");
        const int seed = (int) c.x * 31 + (int) c.y * 17;   // every knob gets its own patch of the photo
        g.setColour (juce::Colour (0xff161514));
        g.fillEllipse (body);
        drawTexture (g, bakelite, body, seed, radius);
        g.setColour (juce::Colours::black.withAlpha (0.35f));
        g.fillEllipse (body);
        for (int i = 0; i < 40; ++i)
        {
            const float a = juce::MathConstants<float>::twoPi * (float) i / 40.0f;
            const float lit = juce::jmax (0.0f, -std::cos (a + 0.6f));   // lighter toward the upper left
            g.setColour (juce::Colour::greyLevel (0.2f + 0.14f * lit));
            g.drawLine (juce::Line<float> (pointAt (radius - 0.8f, a), pointAt (radius - 3.4f, a)), 0.8f);
        }

        // the cap: the bakelite photo, lit like a soft dome (lighter at the top left, falling into shadow)
        const float capR = radius - 3.8f;
        const auto cap = juce::Rectangle<float> (capR * 2.0f, capR * 2.0f).withCentre (c);
        g.setColour (juce::Colour (0xff262422));
        g.fillEllipse (cap);
        drawTexture (g, bakelite, cap, seed + 7, capR);
        juce::ColourGradient dome (juce::Colours::white.withAlpha (0.10f), c.x - capR * 0.35f, c.y - capR * 0.5f,
                                   juce::Colours::black.withAlpha (0.55f), c.x + capR * 0.6f, c.y + capR, true);
        g.setGradientFill (dome);
        g.fillEllipse (cap);
        g.setColour (juce::Colours::black.withAlpha (0.6f));
        g.drawEllipse (cap, 0.8f);

        // pointer: while the value is modulated it glows like the lamps around it
        const float a = start + span * juce::jlimit (0.0f, 1.0f, value);
        const juce::Line<float> pointer (pointAt (capR * 0.2f, a), pointAt (capR - 1.0f, a));
        const bool modulated = arcFrom >= 0.0f;
        if (modulated)
        {
            g.setColour (amber.withAlpha (0.22f));
            g.drawLine (pointer, 5.0f);
            g.setColour (amber.withAlpha (0.35f));
            g.drawLine (pointer, 3.2f);
        }
        g.setColour (modulated ? juce::Colour (0xffffd890) : (bright ? juce::Colour (0xffffc460) : juce::Colour (0xffd6a050)));
        g.drawLine (pointer, 1.8f);
    }

    // A mixer fader cap: the bakelite photo, ribbed, lit from the top (vertical) or the left (horizontal),
    // with an amber line across its middle like the knob pointers
    inline void drawFaderCap (juce::Graphics& g, juce::Rectangle<float> r, bool vertical, int seed, bool glowing = false)
    {
        g.setColour (juce::Colours::black.withAlpha (0.5f));
        g.fillRoundedRectangle (r.translated (0.0f, 2.5f).expanded (1.0f), 3.0f);
        g.setColour (juce::Colour (0xff1c1b19));
        g.fillRoundedRectangle (r, 2.5f);
        drawTexture (g, image ("bakelite_jpg"), r, seed, 2.5f);

        const auto from = vertical ? juce::Point<float> (r.getCentreX(), r.getY()) : juce::Point<float> (r.getX(), r.getCentreY());
        const auto to   = vertical ? juce::Point<float> (r.getCentreX(), r.getBottom()) : juce::Point<float> (r.getRight(), r.getCentreY());
        juce::ColourGradient light (juce::Colours::white.withAlpha (0.10f), from, juce::Colours::black.withAlpha (0.45f), to, false);
        g.setGradientFill (light);
        g.fillRoundedRectangle (r, 2.5f);

        // ribs: dark grooves with a lit edge, none in the middle where the line is
        const int n = 6;
        for (int i = 0; i < n; ++i)
        {
            const float t = ((float) i + 0.5f) / (float) n;
            if (std::abs (t - 0.5f) < 0.1f) continue;
            if (vertical)
            {
                const float y = r.getY() + r.getHeight() * t;
                g.setColour (juce::Colours::black.withAlpha (0.7f));
                g.drawLine (r.getX() + 3.0f, y, r.getRight() - 3.0f, y, 0.8f);
                g.setColour (juce::Colours::white.withAlpha (0.09f));
                g.drawLine (r.getX() + 3.0f, y + 0.8f, r.getRight() - 3.0f, y + 0.8f, 0.6f);
            }
            else
            {
                const float x = r.getX() + r.getWidth() * t;
                g.setColour (juce::Colours::black.withAlpha (0.7f));
                g.drawLine (x, r.getY() + 3.0f, x, r.getBottom() - 3.0f, 0.8f);
                g.setColour (juce::Colours::white.withAlpha (0.09f));
                g.drawLine (x + 0.8f, r.getY() + 3.0f, x + 0.8f, r.getBottom() - 3.0f, 0.6f);
            }
        }
        const juce::Line<float> line = vertical ? juce::Line<float> (r.getX() + 1.5f, r.getCentreY(), r.getRight() - 1.5f, r.getCentreY())
                                                : juce::Line<float> (r.getCentreX(), r.getY() + 1.5f, r.getCentreX(), r.getBottom() - 1.5f);
        if (glowing)   // modulated: the line glows like the lit ticks
        {
            g.setColour (amber.withAlpha (0.3f));
            g.drawLine (line, 4.0f);
        }
        g.setColour (glowing ? juce::Colour (0xffffd890) : juce::Colour (0xffffc460));
        g.drawLine (line, 1.6f);
        g.setColour (juce::Colours::black.withAlpha (0.85f));
        g.drawRoundedRectangle (r, 2.5f, 0.8f);
    }

    // A vertical fader: the slot, an engraved scale on both sides, the cap at value (0..1).
    // modFrom / modTo (0..1): the ticks between them light up (the cap stays where it is set, so it is easy to catch)
    inline void drawVFader (juce::Graphics& g, float cx, float top, float bottom, float value, int seed,
                            float modFrom = -1.0f, float modTo = -1.0f)
    {
        // the scale: ticks on both sides that light up like lamps where modulation takes the value
        for (int i = 0; i <= 10; ++i)
        {
            const float t = (float) i / 10.0f;
            const float y = bottom - (bottom - top) * t;
            const bool longTick = i % 5 == 0;
            const float k = markLight (t, modFrom, modTo);
            for (float side : { -1.0f, 1.0f })
            {
                const float x0 = cx + side * 4.5f, x1 = cx + side * (longTick ? 11.5f : 9.5f);
                const auto mark = juce::Rectangle<float> (juce::jmin (x0, x1), y - 0.8f, std::abs (x1 - x0), 1.6f);
                drawLampHalo (g, mark, k, 3.0f);
                g.setColour (k > 0.0f ? markColour (k) : juce::Colour (0xff968c7a).withAlpha (longTick ? 0.75f : 0.5f));
                g.fillRoundedRectangle (mark, 0.6f);
            }
        }
        g.setColour (juce::Colour (0xff040403));
        g.fillRoundedRectangle (cx - 1.4f, top - 3.5f, 2.8f, bottom - top + 7.0f, 1.4f);
        g.setColour (juce::Colours::white.withAlpha (0.1f));
        g.drawHorizontalLine (juce::roundToInt (bottom + 3.5f), cx - 1.4f, cx + 1.4f);

        const float y = bottom - (bottom - top) * juce::jlimit (0.0f, 1.0f, value);
        drawFaderCap (g, juce::Rectangle<float> (23.0f, 14.0f).withCentre ({ cx, y }), true, seed,
                      modFrom >= 0.0f);
    }

    // A horizontal bipolar fader (the modulation amount): zero in the middle, marked amber; amount -1..1
    inline void drawHFader (juce::Graphics& g, float left, float right, float cy, float amount, int seed)
    {
        const auto tick = juce::Colour (0xff968c7a);
        for (int i = 0; i <= 20; ++i)
        {
            const float x = left + (right - left) * (float) i / 20.0f;
            const bool centre = i == 10, longTick = i % 5 == 0;
            const float len = centre ? 5.0f : (longTick ? 4.0f : 2.5f);
            g.setColour (centre ? amber.withAlpha (0.9f) : tick.withAlpha (longTick ? 0.7f : 0.4f));
            for (float side : { -1.0f, 1.0f })
                g.drawLine (x, cy + side * 4.5f, x, cy + side * (4.5f + len), 0.8f);
        }
        g.setColour (juce::Colour (0xff040403));
        g.fillRoundedRectangle (left - 3.5f, cy - 1.4f, right - left + 7.0f, 2.8f, 1.4f);
        const float x = (left + right) * 0.5f + (right - left) * 0.5f * juce::jlimit (-1.0f, 1.0f, amount);
        drawFaderCap (g, juce::Rectangle<float> (14.0f, 22.0f).withCentre ({ x, cy }), false, seed);
    }

    // a walnut cheek, lacquer sheen across it and dark ends
    inline void drawCheek (juce::Graphics& g, juce::Rectangle<float> r, bool left)
    {
        const auto img = image (left ? "wood_l_jpg" : "wood_r_jpg");
        if (img.isValid()) drawImageFill (g, img, r);
        else { g.setColour (juce::Colour (0xff3a2416)); g.fillRect (r); }

        juce::ColourGradient sheen (juce::Colours::black.withAlpha (0.35f), r.getX(), 0.0f,
                                    juce::Colours::black.withAlpha (0.35f), r.getRight(), 0.0f, false);
        sheen.addColour (0.15, juce::Colours::black.withAlpha (0.0f));
        sheen.addColour (0.42, juce::Colour (0xffffe4c2).withAlpha (0.08f));
        sheen.addColour (0.85, juce::Colours::black.withAlpha (0.0f));
        g.setGradientFill (sheen);
        g.fillRect (r);

        juce::ColourGradient ends (juce::Colours::black.withAlpha (0.45f), 0.0f, r.getY(),
                                   juce::Colours::black.withAlpha (0.5f), 0.0f, r.getBottom(), false);
        ends.addColour (0.025, juce::Colours::black.withAlpha (0.0f));
        ends.addColour (0.975, juce::Colours::black.withAlpha (0.0f));
        g.setGradientFill (ends);
        g.fillRect (r);

        g.setColour (juce::Colours::black.withAlpha (0.85f));
        g.fillRect (left ? r.getRight() - 1.0f : r.getX(), r.getY(), 1.0f, r.getHeight());
    }

    // the photographed metal panel with a vignette, rust around the screws and a bevelled edge
    inline void drawMetal (juce::Graphics& g, juce::Rectangle<float> r)
    {
        const auto img = image ("metal_jpg");
        if (img.isValid()) drawImageFill (g, img, r);
        else { g.setColour (juce::Colour (0xff1c1a16)); g.fillRect (r); }

        for (auto c : { r.getTopLeft(), r.getTopRight(), r.getBottomLeft(), r.getBottomRight() })
        {
            const auto p = c + juce::Point<float> (c.x < r.getCentreX() ? 14.0f : -14.0f, c.y < r.getCentreY() ? 14.0f : -14.0f);
            juce::ColourGradient rust (juce::Colour (0xff5a2c10).withAlpha (0.35f), p.x, p.y,
                                       juce::Colour (0xff5a2c10).withAlpha (0.0f), p.x + 30.0f, p.y, true);
            g.setGradientFill (rust);
            g.fillEllipse (juce::Rectangle<float> (60.0f, 60.0f).withCentre (p));
        }

        juce::ColourGradient vig (juce::Colours::transparentBlack, r.getCentreX(), r.getY() + r.getHeight() * 0.45f,
                                  juce::Colours::black.withAlpha (0.45f), r.getX(), r.getY(), true);
        vig.addColour (0.6, juce::Colours::transparentBlack);
        g.setGradientFill (vig);
        g.fillRect (r);

        g.setColour (juce::Colours::black.withAlpha (0.8f));
        g.drawRect (r, 1.0f);
        g.setColour (juce::Colours::white.withAlpha (0.06f));
        g.drawRect (r.reduced (1.0f), 1.0f);
    }

    inline void drawScrew (juce::Graphics& g, juce::Point<float> c, float radius, float angleDeg)
    {
        g.setColour (juce::Colours::black.withAlpha (0.55f));
        g.fillEllipse (juce::Rectangle<float> (radius * 2.0f + 3.0f, radius * 2.0f + 3.0f).withCentre (c));
        juce::ColourGradient head (juce::Colour (0xff9c9284), c.x - radius * 0.35f, c.y - radius * 0.4f,
                                   juce::Colour (0xff25211b), c.x + radius, c.y + radius, true);
        head.addColour (0.5, juce::Colour (0xff5a5247));
        g.setGradientFill (head);
        g.fillEllipse (juce::Rectangle<float> (radius * 2.0f, radius * 2.0f).withCentre (c));

        const float a = juce::degreesToRadians (angleDeg);
        const juce::Point<float> d (std::cos (a) * radius * 0.7f, std::sin (a) * radius * 0.7f);
        g.setColour (juce::Colour (0xff14110d));
        g.drawLine ({ c - d, c + d }, 1.6f);
        g.setColour (juce::Colours::white.withAlpha (0.12f));
        g.drawLine ({ c - d + juce::Point<float> (0.0f, 0.7f), c + d + juce::Point<float> (0.0f, 0.7f) }, 0.6f);
    }

    // the stamped GLIMT SAMPLER plate in the corner: bronze-toned worn metal, as deep as the keys
    inline void drawBadge (juce::Graphics& g, juce::Rectangle<float> r)
    {
        g.setColour (juce::Colours::black.withAlpha (0.55f));
        g.fillRoundedRectangle (r.translated (0.0f, 6.0f).expanded (1.0f), 3.0f);
        g.setColour (juce::Colour (0xff000000));
        g.fillRoundedRectangle (r.translated (0.0f, 4.0f), 2.0f);
        g.setColour (juce::Colour (0xff2a2119));
        g.fillRoundedRectangle (r.translated (0.0f, 3.0f), 2.0f);

        const auto img = image ("badge_jpg");
        if (img.isValid()) drawTexture (g, img, r, 5, 2.0f);
        else
        {
            juce::ColourGradient plate (juce::Colour (0xff5a5146), 0.0f, r.getY(), juce::Colour (0xff2f2a23), 0.0f, r.getBottom(), false);
            g.setGradientFill (plate);
            g.fillRoundedRectangle (r, 2.0f);
        }
        juce::ColourGradient bevel (juce::Colour (0xfffff0dc).withAlpha (0.2f), 0.0f, r.getY(), juce::Colours::black.withAlpha (0.3f), 0.0f, r.getBottom(), false);
        bevel.addColour (0.4, juce::Colour (0xfffff0dc).withAlpha (0.04f));
        g.setGradientFill (bevel);
        g.fillRoundedRectangle (r, 2.0f);
        g.setColour (juce::Colours::white.withAlpha (0.3f));
        g.drawHorizontalLine ((int) r.getY() + 1, r.getX() + 2.0f, r.getRight() - 2.0f);
        g.setColour (juce::Colour (0xff0b0a08));
        g.drawRoundedRectangle (r, 2.0f, 1.0f);
        g.setColour (juce::Colour (0xff1d1a16));
        g.fillEllipse (r.getX() + 5.0f, r.getCentreY() - 2.0f, 4.0f, 4.0f);
        g.fillEllipse (r.getRight() - 9.0f, r.getCentreY() - 2.0f, 4.0f, 4.0f);

        auto inner = r.reduced (14.0f, 0.0f);
        auto title = inner.removeFromLeft (inner.getWidth() - 62.0f);
        auto stamp = [&g] (const juce::String& text, juce::Rectangle<float> area, float px, float kern)
        {
            g.setFont (labelFont (px).withExtraKerningFactor (kern));
            g.setColour (juce::Colours::white.withAlpha (0.25f));
            g.drawText (text, area.translated (0.0f, 1.0f), juce::Justification::centred, false);
            g.setColour (juce::Colour (0xff16130f));
            g.drawText (text, area, juce::Justification::centred, false);
        };
        stamp ("GLIMT", title, 19.0f, 0.4f);
        stamp ("SAMPLER", inner, 10.0f, 0.2f);
    }

    //==========================================================================
    // controls

    // a recessed amber display window
    inline void drawWindow (juce::Graphics& g, juce::Rectangle<float> r, bool focused = false)
    {
        g.setColour (juce::Colour (0xff090705));
        g.fillRoundedRectangle (r, 2.0f);
        juce::ColourGradient inner (juce::Colours::black.withAlpha (0.9f), 0.0f, r.getY(),
                                    juce::Colours::transparentBlack, 0.0f, r.getY() + 6.0f, false);
        g.setGradientFill (inner);
        g.fillRoundedRectangle (r, 2.0f);
        g.setColour (juce::Colours::white.withAlpha (0.07f));
        g.drawHorizontalLine ((int) r.getBottom(), r.getX() + 1.0f, r.getRight() - 1.0f);
        g.setColour (focused ? amber : juce::Colours::black);
        g.drawRoundedRectangle (r.reduced (0.5f), 2.0f, 1.0f);
        if (focused)
        {
            g.setColour (amber.withAlpha (0.2f));
            g.drawRoundedRectangle (r.expanded (1.0f), 3.0f, 1.5f);
        }
    }

    // text that glows a little, like a lit display
    inline void drawGlowText (juce::Graphics& g, const juce::String& text, juce::Rectangle<float> r,
                              juce::Justification just, juce::Colour c, float glow)
    {
        if (glow > 0.0f)
        {
            g.setColour (c.withAlpha (0.16f * glow));
            using P = juce::Point<float>;
            for (auto d : { P (-1.0f, 0.0f), P (1.0f, 0.0f), P (0.0f, -1.0f), P (0.0f, 1.0f) })
                g.drawText (text, r.translated (d.x, d.y), just, false);
            g.setColour (c.withAlpha (0.07f * glow));
            for (auto d : { P (-2.0f, 0.0f), P (2.0f, 0.0f) })
                g.drawText (text, r.translated (d.x, d.y), just, false);
        }
        g.setColour (c);
        g.drawText (text, r, just, false);
    }

    // a hardware key of rusty steel: bevelled, on a tall side with a deep shadow.
    // Pressed keys sink by the height of the side and sit in shadow.
    constexpr float keyDepth = 4.0f;

    inline void drawKey (juce::Graphics& g, juce::Rectangle<float> r, bool pressed, bool over, float corner = 3.0f, int seed = 1)
    {
        const auto tex = image ("keys_jpg");
        if (! pressed)
        {
            g.setColour (juce::Colours::black.withAlpha (0.3f));
            g.fillRoundedRectangle (r.translated (0.0f, keyDepth + 3.0f).expanded (1.5f), corner + 2.0f);
            g.setColour (juce::Colours::black.withAlpha (0.35f));
            g.fillRoundedRectangle (r.translated (0.0f, keyDepth + 1.0f).expanded (0.5f), corner + 1.0f);
            g.setColour (juce::Colours::black);
            g.fillRoundedRectangle (r.translated (0.0f, keyDepth), corner);
            g.setColour (juce::Colour (0xff2a2119));
            g.fillRoundedRectangle (r.translated (0.0f, keyDepth - 1.0f), corner);
        }
        else
        {
            r = r.translated (0.0f, keyDepth - 1.0f);
        }

        if (tex.isValid()) drawTexture (g, tex, r, seed, corner);
        else
        {
            juce::ColourGradient top (juce::Colour (0xff433d34), 0.0f, r.getY(), juce::Colour (0xff221e19), 0.0f, r.getBottom(), false);
            g.setGradientFill (top);
            g.fillRoundedRectangle (r, corner);
        }

        if (! pressed)
        {
            juce::ColourGradient bevel (juce::Colour (0xfffff0dc).withAlpha (over ? 0.22f : 0.16f), 0.0f, r.getY(),
                                        juce::Colours::black.withAlpha (0.28f), 0.0f, r.getBottom(), false);
            bevel.addColour (0.35, juce::Colour (0xfffff0dc).withAlpha (0.04f));
            bevel.addColour (0.55, juce::Colours::transparentBlack);
            g.setGradientFill (bevel);
            g.fillRoundedRectangle (r, corner);
            g.setColour (juce::Colours::white.withAlpha (0.3f));
            g.drawHorizontalLine ((int) r.getY() + 1, r.getX() + corner, r.getRight() - corner);
            g.setColour (juce::Colours::white.withAlpha (0.08f));
            g.fillRect (r.getX() + 1.0f, r.getY() + corner, 1.0f, r.getHeight() - corner * 2.0f);
            g.setColour (juce::Colours::black.withAlpha (0.3f));
            g.fillRect (r.getRight() - 2.0f, r.getY() + corner, 1.0f, r.getHeight() - corner * 2.0f);
            g.setColour (juce::Colours::black.withAlpha (0.45f));
            g.fillRect (r.getX() + corner, r.getBottom() - 2.0f, r.getWidth() - corner * 2.0f, 2.0f);
        }
        else
        {
            // sunk in, a little darker, still clearly a key; a warm glow along its lower edge
            g.setColour (juce::Colours::black.withAlpha (0.15f));
            g.fillRoundedRectangle (r, corner);
            juce::ColourGradient shade (juce::Colours::black.withAlpha (0.7f), 0.0f, r.getY(),
                                        juce::Colours::transparentBlack, 0.0f, r.getY() + 5.0f, false);
            g.setGradientFill (shade);
            g.fillRoundedRectangle (r, corner);
            juce::ColourGradient glow (amber.withAlpha (0.0f), 0.0f, r.getBottom() - 7.0f, amber.withAlpha (0.22f), 0.0f, r.getBottom(), false);
            g.setGradientFill (glow);
            g.fillRoundedRectangle (r, corner);
            g.setColour (amber.withAlpha (0.55f));
            g.drawHorizontalLine ((int) r.getBottom() - 2, r.getX() + corner + 1.0f, r.getRight() - corner - 1.0f);
        }
        g.setColour (juce::Colour (0xff0a0907));
        g.drawRoundedRectangle (r.reduced (0.5f), corner, 1.0f);
    }

    inline void drawLed (juce::Graphics& g, juce::Point<float> c, bool on, juce::Colour col = amber, float d = 6.0f)
    {
        const auto r = juce::Rectangle<float> (d, d).withCentre (c);
        if (on)
        {
            g.setColour (col.withAlpha (0.25f));
            g.fillEllipse (r.expanded (3.0f));
            g.setColour (col);
            g.fillEllipse (r);
            g.setColour (juce::Colours::white.withAlpha (0.6f));
            g.fillEllipse (r.reduced (d * 0.3f).translated (-d * 0.1f, -d * 0.1f));
        }
        else
        {
            g.setColour (col.interpolatedWith (juce::Colours::black, 0.85f));
            g.fillEllipse (r);
            g.setColour (juce::Colours::black.withAlpha (0.8f));
            g.drawEllipse (r, 0.8f);
        }
    }

    // a raised name plate of dark worn metal, two rivets, light stamped letters (group titles)
    inline void drawPlate (juce::Graphics& g, juce::Rectangle<float> r, const juce::String& title, bool rightRivet = true)
    {
        g.setColour (juce::Colours::black.withAlpha (0.65f));
        g.fillRoundedRectangle (r.translated (0.0f, 2.0f), 2.0f);
        const auto img = image ("plate_jpg");
        if (img.isValid()) drawTexture (g, img, r, title.hashCode(), 2.0f);
        else
        {
            juce::ColourGradient plate (juce::Colour (0xff2f2a23), 0.0f, r.getY(), juce::Colour (0xff211d18), 0.0f, r.getBottom(), false);
            g.setGradientFill (plate);
            g.fillRoundedRectangle (r, 2.0f);
        }
        g.setColour (juce::Colours::white.withAlpha (0.3f));
        g.drawHorizontalLine ((int) r.getY() + 1, r.getX() + 2.0f, r.getRight() - 2.0f);
        g.setColour (juce::Colours::black.withAlpha (0.35f));
        g.drawHorizontalLine ((int) r.getBottom() - 1, r.getX() + 2.0f, r.getRight() - 2.0f);
        g.setColour (juce::Colour (0xff0b0a08));
        g.drawRoundedRectangle (r.reduced (0.5f), 2.0f, 1.0f);

        auto rivet = [&g] (juce::Point<float> c)
        {
            juce::ColourGradient rv (juce::Colour (0xfff4efe6), c.x - 1.0f, c.y - 1.0f, juce::Colour (0xff5a5246), c.x + 2.5f, c.y + 2.5f, true);
            g.setGradientFill (rv);
            g.fillEllipse (juce::Rectangle<float> (5.0f, 5.0f).withCentre (c));
            g.setColour (juce::Colours::black.withAlpha (0.55f));
            g.drawEllipse (juce::Rectangle<float> (5.0f, 5.0f).withCentre (c), 0.8f);
        };
        rivet ({ r.getX() + 8.5f, r.getCentreY() });
        if (rightRivet) rivet ({ r.getRight() - 8.5f, r.getCentreY() });

        g.setFont (labelFont (12.0f).withExtraKerningFactor (0.14f));
        g.setColour (juce::Colours::black.withAlpha (0.9f));
        g.drawText (title.toUpperCase(), r.withTrimmedLeft (17.0f).translated (0.0f, 1.0f), juce::Justification::centredLeft, false);
        g.setColour (juce::Colour (0xffe6ddcc));
        g.drawText (title.toUpperCase(), r.withTrimmedLeft (17.0f), juce::Justification::centredLeft, false);
    }

    // the frame a screen sits in, with four small screws
    inline void drawBezel (juce::Graphics& g, juce::Rectangle<float> r, bool screws = true)
    {
        g.setColour (juce::Colours::black.withAlpha (0.6f));
        g.fillRoundedRectangle (r.translated (0.0f, 2.0f), 3.0f);
        juce::ColourGradient frame (juce::Colour (0xff2c2721), 0.0f, r.getY(), juce::Colour (0xff1b1814), 0.0f, r.getBottom(), false);
        g.setGradientFill (frame);
        g.fillRoundedRectangle (r, 3.0f);
        g.setColour (juce::Colours::white.withAlpha (0.1f));
        g.drawHorizontalLine ((int) r.getY() + 1, r.getX() + 3.0f, r.getRight() - 3.0f);
        g.setColour (juce::Colour (0xff080706));
        g.drawRoundedRectangle (r.reduced (0.5f), 3.0f, 1.0f);
        if (screws)
        {
            const float o = 5.0f;
            drawScrew (g, { r.getX() + o, r.getY() + o }, 3.2f, 30.0f);
            drawScrew (g, { r.getRight() - o, r.getY() + o }, 3.2f, 120.0f);
            drawScrew (g, { r.getX() + o, r.getBottom() - o }, 3.2f, 75.0f);
            drawScrew (g, { r.getRight() - o, r.getBottom() - o }, 3.2f, 160.0f);
        }
    }

    // old glass over a screen: light from above, a slanted reflection, dust, fine scratches, a vignette
    inline void drawGlass (juce::Graphics& g, juce::Rectangle<float> r, int seed)
    {
        juce::Graphics::ScopedSaveState save (g);
        g.reduceClipRegion (r.toNearestInt());

        juce::Random rnd (seed);
        const bool big = r.getWidth() > 300.0f;
        const int dust = big ? (int) (r.getWidth() * r.getHeight() / 4000.0f) : 6;
        for (int i = 0; i < dust; ++i)
        {
            const float x = r.getX() + rnd.nextFloat() * r.getWidth(), y = r.getY() + rnd.nextFloat() * r.getHeight();
            const float d = 0.6f + rnd.nextFloat() * 1.2f;
            g.setColour (juce::Colours::white.withAlpha (0.08f + rnd.nextFloat() * 0.17f));
            g.fillEllipse (x, y, d, d);
        }
        for (int i = 0; i < (big ? 9 : 2); ++i)
        {
            const float x = r.getX() + rnd.nextFloat() * r.getWidth(), y = r.getY() + rnd.nextFloat() * r.getHeight();
            const float len = 15.0f + rnd.nextFloat() * (big ? 95.0f : 15.0f), a = (rnd.nextFloat() - 0.5f) * 0.7f;
            g.setColour (juce::Colours::white.withAlpha (0.05f + rnd.nextFloat() * 0.06f));
            g.drawLine (x, y, x + len * std::cos (a), y + len * std::sin (a), 0.6f);
        }

        drawGrain (g, r);   // fine film-like grain over the whole glass, the wave included

        juce::ColourGradient top (juce::Colours::white.withAlpha (0.07f), 0.0f, r.getY(),
                                  juce::Colours::transparentBlack, 0.0f, r.getY() + r.getHeight() * 0.4f, false);
        top.addColour (0.45, juce::Colours::white.withAlpha (0.015f));
        g.setGradientFill (top);
        g.fillRect (r);

        juce::Path slant;
        slant.startNewSubPath (r.getX() + r.getWidth() * 0.06f, r.getY());
        slant.lineTo (r.getX() + r.getWidth() * 0.22f, r.getY());
        slant.lineTo (r.getX() + r.getWidth() * 0.08f, r.getBottom());
        slant.lineTo (r.getX() - r.getWidth() * 0.08f, r.getBottom());
        slant.closeSubPath();
        g.setColour (juce::Colours::white.withAlpha (0.03f));
        g.fillPath (slant);

        juce::ColourGradient vig (juce::Colours::transparentBlack, r.getCentreX(), r.getCentreY(),
                                  juce::Colours::black.withAlpha (0.4f), r.getX(), r.getY(), true);
        vig.addColour (0.65, juce::Colours::transparentBlack);
        g.setGradientFill (vig);
        g.fillRect (r);

        juce::ColourGradient lip (juce::Colours::black.withAlpha (0.85f), 0.0f, r.getY(),
                                  juce::Colours::transparentBlack, 0.0f, r.getY() + 6.0f, false);
        g.setGradientFill (lip);
        g.fillRect (r.withHeight (6.0f));
        g.setColour (juce::Colours::white.withAlpha (0.04f));
        g.drawRect (r, 1.0f);
    }

    // a stroke with a soft phosphor glow around it
    inline void strokeGlow (juce::Graphics& g, const juce::Path& p, juce::Colour c, float width)
    {
        const float widths[] = { 7.0f, 4.5f, 2.6f };
        const float alphas[] = { 0.04f, 0.07f, 0.14f };
        for (int i = 0; i < 3; ++i)
        {
            g.setColour (c.withAlpha (alphas[i]));
            g.strokePath (p, juce::PathStrokeType (widths[i], juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
        g.setColour (c);
        g.strokePath (p, juce::PathStrokeType (width, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    // a dotted grid like the marks on an oscilloscope's glass
    inline void drawGrid (juce::Graphics& g, juce::Rectangle<float> r, float dx, float dy, float alpha = 0.5f)
    {
        g.setColour (juce::Colour (0xffe9dfca).withAlpha (alpha));
        for (float x = r.getX(); x <= r.getRight(); x += dx)
            for (float y = r.getY(); y <= r.getBottom(); y += dy)
                g.fillRect (x - 0.8f, y - 0.8f, 1.6f, 1.6f);
    }
}
