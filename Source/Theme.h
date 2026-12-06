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

    constexpr int rackW = 1080, rackH = 660, cheekW = 30;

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
        const int dust = big ? (int) (r.getWidth() * r.getHeight() / 1400.0f) : 6;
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
