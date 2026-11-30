#pragma once
#include "PluginProcessor.h"

//==============================================================================
// Potard : corps noir, anneau argenté, repère blanc
class RmxLook : public juce::LookAndFeel_V4
{
public:
    void drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos,
                           float a0, float a1, juce::Slider&) override
    {
        using namespace juce;
        auto b = Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (1.0f);
        const float r = jmin (b.getWidth(), b.getHeight()) * 0.5f;
        const auto c = b.getCentre();

        Path arc;
        arc.addCentredArc (c.x, c.y, r * 0.97f, r * 0.97f, 0.0f, a0, a1, true);
        g.setColour (Colour (0xffb9b9b9));
        g.strokePath (arc, PathStrokeType (jmax (1.5f, r * 0.05f)));

        const float kr = r * 0.80f;
        g.setGradientFill (ColourGradient (Colour (0xff48484c), c.x - kr * 0.5f, c.y - kr * 0.7f,
                                           Colour (0xff0b0b0c), c.x + kr * 0.4f, c.y + kr * 0.9f, false));
        g.fillEllipse (c.x - kr, c.y - kr, kr * 2.0f, kr * 2.0f);

        g.setColour (Colour (0xff202023));
        for (int k = 0; k < 40; ++k)
        {
            const float an = (float) k * MathConstants<float>::twoPi / 40.0f;
            g.drawLine (c.x + std::sin (an) * kr * 0.88f, c.y - std::cos (an) * kr * 0.88f,
                        c.x + std::sin (an) * kr * 0.98f, c.y - std::cos (an) * kr * 0.98f, 1.0f);
        }
        g.setColour (Colour (0xff050506));
        g.drawEllipse (c.x - kr, c.y - kr, kr * 2.0f, kr * 2.0f, 1.0f);

        const float an = a0 + pos * (a1 - a0);
        g.setColour (Colours::white);
        g.drawLine (c.x + std::sin (an) * r * 0.12f, c.y - std::cos (an) * r * 0.12f,
                    c.x + std::sin (an) * r * 0.66f, c.y - std::cos (an) * r * 0.66f, jmax (1.5f, r * 0.07f));
    }
};

//==============================================================================
// Bouton lumineux (orange = Isolate/Source, rouge = Quantize, vert = X-PAD, gris = divers)
class LedButton : public juce::Button
{
public:
    enum Kind { Orange, Red, Green, Grey };

    LedButton (const juce::String& text, Kind k, bool roundShape = false)
        : juce::Button (text), isRound (roundShape)
    {
        switch (k)
        {
            case Orange: lit = juce::Colour (0xfff5a21d); base = juce::Colour (0xff2b1704); border = juce::Colour (0xffe08a10); break;
            case Red:    lit = juce::Colour (0xffff2a2a); base = juce::Colour (0xff2a0505); border = juce::Colour (0xffe01818); break;
            case Green:  lit = juce::Colour (0xffc4ee4a); base = juce::Colour (0xff1b331b); border = juce::Colour (0xff4a7a3a); break;
            default:     lit = juce::Colour (0xffe8e8e8); base = juce::Colour (0xff222224); border = juce::Colour (0xff6a6a6e); break;
        }
    }

    void setOn (bool b) { if (on != b) { on = b; repaint(); } }
    float fontPx = 11.0f;

    void paintButton (juce::Graphics& g, bool, bool down) override
    {
        using namespace juce;
        const bool l = on || getToggleState();
        auto b = getLocalBounds().toFloat().reduced (2.0f);
        const float rad = isRound ? b.getHeight() * 0.5f : 3.0f;

        if (l) { g.setColour (lit.withAlpha (0.28f)); g.fillRoundedRectangle (b.expanded (2.0f), rad + 2.0f); }
        g.setColour (l ? lit.interpolatedWith (base, 0.55f) : base);
        g.fillRoundedRectangle (b, rad);
        g.setColour (l ? lit : border.withAlpha (0.8f));
        g.drawRoundedRectangle (b, rad, 1.5f);
        g.setColour (l ? Colours::white : lit.withAlpha (0.75f));
        g.setFont (Font (FontOptions (fontPx, Font::bold)));
        g.drawFittedText (getButtonText(), getLocalBounds().reduced (2), Justification::centred, 2, 0.8f);
        if (down) { g.setColour (Colours::white.withAlpha (0.15f)); g.fillRoundedRectangle (b, rad); }
    }

private:
    juce::Colour lit, base, border;
    bool isRound = false;
    bool on = false;
};

//==============================================================================
// Anneau SCENE FX : 10 effets + gros potard central (niveau)
class SceneRing : public juce::Component
{
public:
    explicit SceneRing (RmxProcessor& p) : proc (p)
    {
        addAndMakeVisible (knob);
        knob.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        knob.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        knob.setPopupDisplayEnabled (true, true, nullptr);
        att = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (p.apvts, "sceneAmt", knob);
    }

    void resized() override
    {
        const auto c = getLocalBounds().toFloat().getCentre();
        const float R = juce::jmin (getWidth(), getHeight()) * 0.5f * 0.98f;
        const int s = (int) (R * 0.60f * 1.30f);
        knob.setBounds (juce::Rectangle<int> (s, s).withCentre (c.toInt()));
    }

    void paint (juce::Graphics& g) override
    {
        using namespace juce;
        const auto c = getLocalBounds().toFloat().getCentre();
        const float R = jmin (getWidth(), getHeight()) * 0.5f * 0.98f;
        const float Ri = R * 0.60f;
        const int current = (int) proc.apvts.getRawParameterValue ("scene")->load();

        // fond + liseré chromé
        g.setColour (Colour (0xff0c0c0e));
        g.fillEllipse (c.x - R, c.y - R, R * 2.0f, R * 2.0f);
        g.setGradientFill (ColourGradient (Colour (0xffd8d8d8), c.x, c.y - R, Colour (0xff4a4a4e), c.x, c.y + R, false));
        g.drawEllipse (c.x - R, c.y - R, R * 2.0f, R * 2.0f, R * 0.035f);

        // 12 secteurs (10 effets + 2 vides à 3h et 9h)
        for (int k = 0; k < 12; ++k)
        {
            const float deg = (float) k * 30.0f;
            Path wedge;
            wedge.addPieSegment (c.x - R * 0.97f, c.y - R * 0.97f, R * 1.94f, R * 1.94f,
                                 degreesToRadians (deg - 15.0f), degreesToRadians (deg + 15.0f), Ri / (R * 0.97f));
            g.setColour (Colour (0xff2a2a2d));
            g.strokePath (wedge, PathStrokeType (1.5f));
        }

        struct Slot { int id; float deg; const char* text; bool up; };
        static const Slot slots[10] = {
            { 1, -60.0f, "BPF\nECHO", true },  { 2, -30.0f, "ECHO", true },        { 3, 0.0f, "NOISE", true },
            { 4, 30.0f, "SPIRAL\nUP", true },  { 5, 60.0f, "REVERB\nUP", true },
            { 10, 120.0f, "REVERB\nDOWN", false }, { 9, 150.0f, "SPIRAL\nDOWN", false }, { 8, 180.0f, "CRUSH\nECHO", false },
            { 7, 210.0f, "LPF\nECHO", false }, { 6, 240.0f, "HPF\nECHO", false } };

        const float fs = R * 0.075f;
        for (auto& s : slots)
        {
            const bool sel = (s.id == current);
            const Colour col = s.up ? Colour (0xffff2b2b) : Colour (0xff4a63ff);

            if (sel)
            {
                Path wedge;
                wedge.addPieSegment (c.x - R * 0.97f, c.y - R * 0.97f, R * 1.94f, R * 1.94f,
                                     degreesToRadians (s.deg - 15.0f), degreesToRadians (s.deg + 15.0f), Ri / (R * 0.97f));
                g.setColour (col.withAlpha (0.22f));
                g.fillPath (wedge);
            }

            const float rad = degreesToRadians (s.deg);
            const float rm = R * 0.80f;
            const float px = c.x + std::sin (rad) * rm, py = c.y - std::cos (rad) * rm;
            const float rot = rad + (s.up ? 0.0f : MathConstants<float>::pi);
            const float tw = R * 0.34f, th = R * 0.20f;

            Graphics::ScopedSaveState ss (g);
            g.addTransform (AffineTransform::rotation (rot, px, py));
            g.setFont (Font (FontOptions (fs, Font::bold)));
            const Rectangle<int> tr ((int) (px - tw * 0.5f), (int) (py - th * 0.5f), (int) tw, (int) th);
            if (sel)
            {
                g.setColour (col.withAlpha (0.35f));
                g.drawFittedText (s.text, tr.expanded (1), Justification::centred, 2, 0.7f);
                g.drawFittedText (s.text, tr.translated (1, 0), Justification::centred, 2, 0.7f);
            }
            g.setColour (sel ? col.brighter (0.4f) : col.withAlpha (0.55f));
            g.drawFittedText (s.text, tr, Justification::centred, 2, 0.7f);
        }

        // disque central
        g.setColour (Colour (0xff070708));
        g.fillEllipse (c.x - Ri, c.y - Ri, Ri * 2.0f, Ri * 2.0f);
        g.setColour (Colour (0xff3a3a3e));
        g.drawEllipse (c.x - Ri, c.y - Ri, Ri * 2.0f, Ri * 2.0f, 1.5f);
        g.setColour (Colour (0xffcfcfcf));
        g.setFont (Font (FontOptions (R * 0.052f, Font::bold)));
        g.drawText ("BUILD UP", Rectangle<float> (c.x - Ri, c.y - Ri * 0.86f, Ri * 2.0f, R * 0.08f), Justification::centred);
        g.drawText ("BREAK DOWN", Rectangle<float> (c.x - Ri, c.y + Ri * 0.78f, Ri * 2.0f, R * 0.08f), Justification::centred);

        // halo bleu autour du potard
        const float hr = Ri * 0.74f;
        const float al = current != 0 ? 1.0f : 0.45f;
        g.setColour (Colour (0xff2f6dff).withAlpha (0.25f * al));
        g.drawEllipse (c.x - hr, c.y - hr, hr * 2.0f, hr * 2.0f, R * 0.09f);
        g.setColour (Colour (0xff4f8cff).withAlpha (al));
        g.drawEllipse (c.x - hr, c.y - hr, hr * 2.0f, hr * 2.0f, R * 0.035f);
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        using namespace juce;
        const auto c = getLocalBounds().toFloat().getCentre();
        const float R = jmin (getWidth(), getHeight()) * 0.5f * 0.98f;
        const float dx = (float) e.x - c.x, dy = (float) e.y - c.y;
        const float dist = std::sqrt (dx * dx + dy * dy);
        if (dist < R * 0.60f || dist > R) return;

        float deg = std::atan2 (dx, -dy) * 180.0f / MathConstants<float>::pi;
        if (deg < 0.0f) deg += 360.0f;

        struct M { int id; float deg; };
        static const M m[10] = { { 1, 300.0f }, { 2, 330.0f }, { 3, 0.0f }, { 4, 30.0f }, { 5, 60.0f },
                                 { 10, 120.0f }, { 9, 150.0f }, { 8, 180.0f }, { 7, 210.0f }, { 6, 240.0f } };
        for (auto& s : m)
        {
            float diff = std::fabs (deg - s.deg);
            if (diff > 180.0f) diff = 360.0f - diff;
            if (diff <= 15.0f)
            {
                if (auto* p = dynamic_cast<AudioParameterChoice*> (proc.apvts.getParameter ("scene")))
                {
                    const int cur = (int) proc.apvts.getRawParameterValue ("scene")->load();
                    const int next = (cur == s.id) ? 0 : s.id;
                    p->beginChangeGesture();
                    p->setValueNotifyingHost (p->convertTo0to1 ((float) next));
                    p->endChangeGesture();
                }
                break;
            }
        }
    }

private:
    RmxProcessor& proc;
    juce::Slider knob;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> att;
};

//==============================================================================
// X-PAD : touchpad (X = vitesse de répétition, Y = hauteur)
class PadComponent : public juce::Component
{
public:
    explicit PadComponent (RmxProcessor& p) : proc (p) {}

    void paint (juce::Graphics& g) override
    {
        using namespace juce;
        auto b = getLocalBounds().toFloat();
        g.setColour (Colour (0xff050506));
        g.fillRoundedRectangle (b, 8.0f);
        g.setColour (Colour (0xff2d2d31));
        g.drawRoundedRectangle (b.reduced (1.0f), 8.0f, 2.0f);

        auto in = b.reduced (b.getWidth() * 0.04f, b.getHeight() * 0.12f);
        const int groups = 5, cols = 7, rows = 9;
        const float gw = in.getWidth() / (float) groups;
        const float dx = (gw * 0.86f) / (float) cols, dy = in.getHeight() / (float) rows;
        const float ds = jmin (dx, dy) * 0.55f;

        for (int gi = 0; gi < groups; ++gi)
            for (int cx = 0; cx < cols; ++cx)
                for (int ry = 0; ry < rows; ++ry)
                {
                    const float x = in.getX() + gw * (float) gi + dx * ((float) cx + 0.5f);
                    const float y = in.getY() + dy * ((float) ry + 0.5f);
                    float glow = 0.0f;
                    if (touching)
                    {
                        const float ddx = (x - tx) / b.getWidth(), ddy = (y - ty) / b.getHeight();
                        glow = std::exp (-(ddx * ddx * 120.0f + ddy * ddy * 40.0f));
                    }
                    g.setColour (Colours::white.withAlpha (0.70f + 0.30f * glow));
                    const float s2 = ds * (1.0f + 0.6f * glow);
                    g.fillEllipse (x - s2 * 0.5f, y - s2 * 0.5f, s2, s2);
                }
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        for (auto* id : { "padTouch", "padX", "padY" })
            if (auto* p = proc.apvts.getParameter (id)) p->beginChangeGesture();
        touching = true;
        update (e);
        proc.apvts.getParameter ("padTouch")->setValueNotifyingHost (1.0f);
    }
    void mouseDrag (const juce::MouseEvent& e) override { update (e); }
    void mouseUp (const juce::MouseEvent&) override
    {
        touching = false;
        proc.apvts.getParameter ("padTouch")->setValueNotifyingHost (0.0f);
        for (auto* id : { "padTouch", "padX", "padY" })
            if (auto* p = proc.apvts.getParameter (id)) p->endChangeGesture();
        repaint();
    }

private:
    void update (const juce::MouseEvent& e)
    {
        const float w = (float) getWidth(), h = (float) getHeight();
        tx = juce::jlimit (0.0f, w, (float) e.x);
        ty = juce::jlimit (0.0f, h, (float) e.y);
        proc.apvts.getParameter ("padX")->setValueNotifyingHost (tx / w);
        proc.apvts.getParameter ("padY")->setValueNotifyingHost (1.0f - ty / h);
        repaint();
    }

    RmxProcessor& proc;
    bool touching = false;
    float tx = 0.0f, ty = 0.0f;
};

//==============================================================================
// Levier RELEASE FX : maintenu = la musique est coupée, l'effet reste ; relâché = le morceau repart
class LeverComponent : public juce::Component
{
public:
    explicit LeverComponent (RmxProcessor& p) : proc (p) {}

    void paint (juce::Graphics& g) override
    {
        using namespace juce;
        const bool on = proc.apvts.getRawParameterValue ("relOn")->load() > 0.5f;
        auto b = getLocalBounds().toFloat().reduced (2.0f);
        g.setColour (Colour (0xff050506));
        g.fillRoundedRectangle (b, 5.0f);
        g.setColour (Colour (0xff3a3a3e));
        g.drawRoundedRectangle (b, 5.0f, 1.5f);

        auto slot = b.reduced (b.getWidth() * 0.18f, b.getHeight() * 0.08f);
        const float hh = slot.getHeight() * 0.42f;
        const float y = on ? slot.getBottom() - hh : slot.getY();
        Rectangle<float> handle (slot.getX(), y, slot.getWidth(), hh);
        g.setGradientFill (ColourGradient (Colour (0xff6b6b70), handle.getX(), handle.getY(),
                                           Colour (0xff1c1c1f), handle.getX(), handle.getBottom(), false));
        g.fillRoundedRectangle (handle, 4.0f);
        g.setColour (Colour (0xff0b0b0c));
        for (int k = 1; k < 5; ++k)
        {
            const float yy = handle.getY() + handle.getHeight() * (float) k / 5.0f;
            g.drawLine (handle.getX() + 3.0f, yy, handle.getRight() - 3.0f, yy, 1.5f);
        }
        if (on) { g.setColour (Colour (0xffff2a2a).withAlpha (0.35f)); g.fillRoundedRectangle (b, 5.0f); }
    }

    void mouseDown (const juce::MouseEvent&) override { set (true); }
    void mouseUp (const juce::MouseEvent&) override { set (false); }

private:
    void set (bool v)
    {
        if (auto* p = proc.apvts.getParameter ("relOn"))
        {
            if (v) p->beginChangeGesture();
            p->setValueNotifyingHost (v ? 1.0f : 0.0f);
            if (! v) p->endChangeGesture();
        }
        repaint();
    }
    RmxProcessor& proc;
};

//==============================================================================
class RmxEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit RmxEditor (RmxProcessor&);
    ~RmxEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    using SA = juce::AudioProcessorValueTreeState::SliderAttachment;
    using BA = juce::AudioProcessorValueTreeState::ButtonAttachment;

    void timerCallback() override;
    void initKnob (juce::Slider& s, const char* id, std::unique_ptr<SA>& att);
    LedButton* mk (const juce::String& text, LedButton::Kind k, float px, float py, float w, float h,
                   bool round = false, float fs = 10.0f);
    void setChoice (const char* id, int idx);
    void drawMeter (juce::Graphics&, float x, float y, float w, float levelDb);
    void put (juce::Component& c, float px, float py, float w, float h);

    RmxProcessor& proc;
    RmxLook look;
    float sx = 1.0f, sy = 1.0f;
    int lastScene = -1;

    juce::Slider inK, outK, lowK, midK, hiK, padLvlK, pitchK, sub1K, sub2K;
    std::unique_ptr<SA> aIn, aOut, aLow, aMid, aHi, aPadLvl, aPitch, aSub1, aSub2;

    struct Placed { LedButton* b; float px, py, w, h, fs; };
    std::vector<std::unique_ptr<LedButton>> buttons;
    std::vector<Placed> placed;
    LedButton *srcIn = nullptr, *srcPad = nullptr;
    LedButton *iso[4] {}, *snd[5] {}, *relBtn[3] {};
    LedButton *quantBtn = nullptr, *holdBtn = nullptr;
    std::unique_ptr<BA> aQuant, aHold;

    SceneRing ring;
    PadComponent pad;
    LeverComponent lever;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (RmxEditor)
};
