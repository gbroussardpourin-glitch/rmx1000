#include "PluginEditor.h"

using namespace juce;

//==============================================================================
RmxEditor::RmxEditor (RmxProcessor& p)
    : AudioProcessorEditor (&p), proc (p), ring (p), pad (p), lever (p)
{
    setLookAndFeel (&look);

    initKnob (inK, "inLevel", aIn);       initKnob (outK, "outLevel", aOut);
    initKnob (lowK, "isoLow", aLow);      initKnob (midK, "isoMid", aMid);   initKnob (hiK, "isoHigh", aHi);
    initKnob (padLvlK, "xpadLevel", aPadLvl); initKnob (pitchK, "xpadPitch", aPitch);
    initKnob (sub1K, "sub1", aSub1);      initKnob (sub2K, "sub2", aSub2);

    // FX SOURCE
    srcIn  = mk ("INPUT", LedButton::Orange, 40, 932, 50, 28, false, 10.0f);
    srcPad = mk ("X-PAD", LedButton::Orange, 40, 1041, 50, 28, false, 10.0f);
    srcIn->onClick  = [this] { setChoice ("fxSource", 0); };
    srcPad->onClick = [this] { setChoice ("fxSource", 1); };

    // ISOLATE FX
    iso[0] = mk ("ISOLATOR",     LedButton::Orange, 238, 932, 50, 26, false, 8.5f);
    iso[1] = mk ("CUT\n/ADD",    LedButton::Orange, 305, 932, 50, 26, false, 8.5f);
    iso[2] = mk ("TRANS\n/ROLL", LedButton::Orange, 444, 932, 50, 26, false, 8.5f);
    iso[3] = mk ("GATE\n/DRIVE", LedButton::Orange, 511, 932, 50, 26, false, 8.5f);
    for (int i = 0; i < 4; ++i) iso[i]->onClick = [this, i] { setChoice ("isoMode", i); };

    // X-PAD FX : Roll, Kick, Snare, Clap, Hi-Hat
    const char* names[5] = { "ROLL", "KICK", "SNARE", "CLAP", "HI HAT" };
    const float xs[5] = { 206, 273, 341, 409, 476 };
    for (int i = 0; i < 5; ++i)
    {
        snd[i] = mk (names[i], LedButton::Green, xs[i], 1103, 46, 22, false, 9.0f);
        snd[i]->onClick = [this, i] { setChoice ("xpadSound", i); };
    }

    // Quantize / Hold (réels)
    quantBtn = mk ("QUANTIZE", LedButton::Red, 462, 797, 62, 26, false, 9.0f);
    quantBtn->setClickingTogglesState (true);
    aQuant = std::make_unique<BA> (proc.apvts, "quantize", *quantBtn);
    holdBtn = mk ("HOLD", LedButton::Green, 576, 1182, 40, 40, true, 9.0f);
    holdBtn->setClickingTogglesState (true);
    aHold = std::make_unique<BA> (proc.apvts, "xpadHold", *holdBtn);

    // RELEASE FX (type)
    relBtn[0] = mk ("VINYL\nBRAKE", LedButton::Grey, 1067, 941, 31, 24, false, 6.5f);
    relBtn[1] = mk ("ECHO",         LedButton::Grey, 1100, 945, 29, 24, false, 6.5f);
    relBtn[2] = mk ("BACK\nSPIN",   LedButton::Grey, 1131, 941, 31, 24, false, 6.5f);
    for (int i = 0; i < 3; ++i) relBtn[i]->onClick = [this, i] { setChoice ("relType", i); };

    // Éléments dessinés comme sur la machine mais PAS encore fonctionnels dans cette version
    mk ("AUTO",   LedButton::Red,  647, 797, 44, 26, false, 9.0f);
    mk ("TAP",    LedButton::Grey, 647, 856, 38, 38, true, 9.0f);
    mk ("-",      LedButton::Grey, 445, 856, 26, 22, false, 11.0f);
    mk ("+",      LedButton::Grey, 481, 856, 26, 22, false, 11.0f);
    mk ("",       LedButton::Grey, 112, 1103, 28, 26, false, 9.0f);
    mk ("",       LedButton::Green, 576, 1103, 26, 26, false, 9.0f);
    mk ("DELETE", LedButton::Grey, 576, 1131, 48, 15, false, 7.0f);
    mk ("MUTE",   LedButton::Grey, 576, 1218, 48, 15, false, 7.0f);
    mk ("",       LedButton::Grey, 1065, 827, 50, 24, false, 9.0f);

    addAndMakeVisible (ring);
    addAndMakeVisible (pad);
    addAndMakeVisible (lever);

    setResizable (true, true);
    setResizeLimits (790, 358, 1800, 815);
    if (auto* c = getConstrainer())
        c->setFixedAspectRatio (1137.0 / 515.0);
    setSize (1000, 453);
    startTimerHz (25);
}

RmxEditor::~RmxEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

void RmxEditor::initKnob (Slider& s, const char* id, std::unique_ptr<SA>& att)
{
    s.setSliderStyle (Slider::RotaryHorizontalVerticalDrag);
    s.setTextBoxStyle (Slider::NoTextBox, false, 0, 0);
    s.setPopupDisplayEnabled (true, true, this);
    addAndMakeVisible (s);
    att = std::make_unique<SA> (proc.apvts, id, s);
}

LedButton* RmxEditor::mk (const String& text, LedButton::Kind k, float px, float py, float w, float h, bool round, float fs)
{
    buttons.push_back (std::make_unique<LedButton> (text, k, round));
    auto* b = buttons.back().get();
    addAndMakeVisible (b);
    placed.push_back ({ b, px, py, w, h, fs });
    return b;
}

void RmxEditor::setChoice (const char* id, int idx)
{
    if (auto* p = dynamic_cast<AudioParameterChoice*> (proc.apvts.getParameter (id)))
    {
        p->beginChangeGesture();
        p->setValueNotifyingHost (p->convertTo0to1 ((float) idx));
        p->endChangeGesture();
    }
}

void RmxEditor::put (Component& c, float px, float py, float w, float h)
{
    c.setBounds (Rectangle<float> ((px - 8.0f - w * 0.5f) * sx, (py - 735.0f - h * 0.5f) * sy, w * sx, h * sy).toNearestInt());
}

void RmxEditor::resized()
{
    sx = (float) getWidth() / 1137.0f;
    sy = (float) getHeight() / 515.0f;

    put (inK, 52, 825, 46, 46);        put (outK, 385, 825, 46, 46);
    put (lowK, 170, 993, 110, 110);    put (midK, 372, 993, 110, 110);   put (hiK, 576, 993, 110, 110);
    put (padLvlK, 52, 1182, 46, 46);   put (pitchK, 172, 1182, 56, 56);
    put (sub1K, 682, 1182, 56, 56);    put (sub2K, 1034, 1182, 56, 56);
    put (ring, 857, 993, 380, 380);
    put (pad, 375, 1183, 276, 78);
    put (lever, 1100, 1000, 44, 76);

    for (auto& pl : placed)
    {
        put (*pl.b, pl.px, pl.py, pl.w, pl.h);
        pl.b->fontPx = jmax (6.0f, pl.fs * sx);
    }
}

void RmxEditor::timerCallback()
{
    auto geti = [this] (const char* id) { return (int) proc.apvts.getRawParameterValue (id)->load(); };

    const int src = geti ("fxSource");
    srcIn->setOn (src == 0);  srcPad->setOn (src == 1);
    const int im = geti ("isoMode");
    for (int i = 0; i < 4; ++i) iso[i]->setOn (im == i);
    const int sn = geti ("xpadSound");
    for (int i = 0; i < 5; ++i) snd[i]->setOn (sn == i);
    const int rt = geti ("relType");
    for (int i = 0; i < 3; ++i) relBtn[i]->setOn (rt == i);

    const int sc = geti ("scene");
    if (sc != lastScene) { lastScene = sc; ring.repaint(); }
    lever.repaint();

    auto X = [this] (float p) { return (int) ((p - 8.0f) * sx); };
    auto Y = [this] (float p) { return (int) ((p - 735.0f) * sy); };
    repaint (Rectangle<int> (X (90), Y (785), X (360) - X (90), Y (868) - Y (785)));
    repaint (Rectangle<int> (X (495), Y (805), X (630) - X (495), Y (850) - Y (805)));
}

void RmxEditor::drawMeter (Graphics& g, float x, float y, float w, float levelDb)
{
    static const float th[11] = { -15.0f, -9.0f, -6.0f, -3.0f, -1.0f, 0.0f, 1.0f, 3.0f, 5.0f, 9.0f, 10.0f };
    const float gw = w / 11.0f;
    const float ds = 3.4f * sx;
    for (int gi = 0; gi < 11; ++gi)
    {
        const bool lit = levelDb >= th[gi];
        const Colour c = gi < 5 ? Colour (0xff9ad12e) : (gi < 10 ? Colour (0xffee9a1c) : Colour (0xffff2a2a));
        for (int k = 0; k < 3; ++k)
        {
            const float dx = x + gw * (float) gi + gw * 0.10f + (float) k * ds * 1.35f;
            g.setColour (lit ? c : Colour (0xff2c2c30));
            g.fillRect (dx, y - ds * 0.8f, ds, ds * 1.6f);
        }
    }
}

void RmxEditor::paint (Graphics& g)
{
    auto X = [this] (float p) { return (p - 8.0f) * sx; };
    auto Y = [this] (float p) { return (p - 735.0f) * sy; };

    auto T = [&] (const String& s, float px, float py, float size, Colour col, bool bold = true)
    {
        g.setColour (col);
        g.setFont (Font (FontOptions (size * sx, bold ? Font::bold : Font::plain)));
        const float w = 200.0f * sx, h = size * 2.6f * sx;
        g.drawFittedText (s, Rectangle<int> ((int) (X (px) - w * 0.5f), (int) (Y (py) - h * 0.5f), (int) w, (int) h),
                          Justification::centred, 2, 0.8f);
    };

    // ---- châssis ----
    g.fillAll (Colour (0xff050506));
    auto body = getLocalBounds().toFloat();
    g.setGradientFill (ColourGradient (Colour (0xff1d1d20), 0.0f, 0.0f, Colour (0xff09090a), 0.0f, body.getHeight(), false));
    g.fillRoundedRectangle (body.reduced (1.0f), 18.0f * sx);
    g.setColour (Colour (0xff2c2c30));
    g.drawRoundedRectangle (body.reduced (1.5f), 18.0f * sx, 2.0f);

    // ---- plaque argentée ISOLATE FX (pointe vers la droite) ----
    Path plate;
    plate.startNewSubPath (X (8), Y (910));
    plate.lineTo (X (598), Y (910));
    plate.lineTo (X (718), Y (993));
    plate.lineTo (X (598), Y (1065));
    plate.lineTo (X (8), Y (1065));
    plate.closeSubPath();
    g.setGradientFill (ColourGradient (Colour (0xffb0aaa4), 0.0f, Y (910), Colour (0xff4d4742), 0.0f, Y (1065), false));
    g.fillPath (plate);

    Path tri; // triangle noir "FX SOURCE"
    tri.startNewSubPath (X (8), Y (912));
    tri.lineTo (X (108), Y (988));
    tri.lineTo (X (8), Y (1063));
    tri.closeSubPath();
    g.setColour (Colour (0xff0c0c0e));
    g.fillPath (tri);

    const Colour white (0xffe9e9e9), dark (0xff111113);

    // ---- libellés ----
    T ("INPUT\nLEVEL", 52, 783, 7.5f, white);
    T ("OUTPUT\nLEVEL", 385, 783, 7.5f, white);
    T ("INPUT", 107, 803, 8.0f, white);
    T ("OUTPUT", 107, 851, 8.0f, white);
    T ("dB   -15    -9    -6    -3    -1     0     1     3     5     9   OVER", 238, 827, 7.0f, white);
    T ("NUDGE", 463, 832, 7.5f, white);
    T ("BPM", 604, 834, 8.0f, white);
    T ("FX SOURCE", 52, 987, 10.0f, white);
    T ("ISOLATE FX", 378, 920, 11.0f, dark);
    T ("LOW", 255, 993, 13.0f, dark);
    T ("MID", 454, 993, 13.0f, dark);
    T ("HI", 649, 993, 13.0f, dark);
    T ("SCENE FX", 857, 784, 11.0f, white);
    T ("SETTING", 1065, 803, 7.5f, white);
    T ("DEFAULT", 1038, 859, 7.0f, white);
    T ("USER", 1085, 859, 7.0f, white);
    T ("RELEASE FX", 1105, 885, 9.0f, white);
    T ("REMIX STATION", 1095, 1068, 7.0f, white);
    T ("RMX 1000", 1095, 1088, 13.0f, white);
    T ("X-PAD\nLEVEL", 52, 1139, 7.5f, white);
    T ("PITCH", 172, 1137, 8.0f, white);
    T ("X-PAD FX", 375, 1128, 9.5f, white);
    T ("OVERDUB", 576, 1078, 7.5f, white);
    T ("SUB\nPARAMETER 1", 676, 1134, 7.0f, white);
    T ("SUB\nPARAMETER 2", 1037, 1134, 7.0f, white);

    // étiquette "BANK" (fond clair) + traits et cases numérotées 1-4
    g.setColour (Colour (0xffcfcfd2));
    g.fillRoundedRectangle (Rectangle<float> (X (94), Y (1068), 36 * sx, 15 * sy), 2.0f);
    T ("BANK", 112, 1076, 7.5f, dark);
    g.setColour (Colour (0xff9a9a9e));
    g.drawLine (X (150), Y (1076), X (252), Y (1076), 1.5f);
    const float nx[4] = { 272, 341, 409, 475 };
    for (int i = 0; i < 4; ++i)
    {
        g.setColour (Colour (0xffd8d8da));
        g.drawRoundedRectangle (Rectangle<float> (X (nx[i]) - 10 * sx, Y (1075) - 8 * sy, 20 * sx, 16 * sy), 3.0f, 1.3f);
        T (String (i + 1), nx[i], 1075, 8.5f, white);
        if (i < 3) g.drawLine (X (nx[i]) + 16 * sx, Y (1076), X (nx[i + 1]) - 16 * sx, Y (1076), 1.3f);
    }

    // repère rouge du levier Release
    g.setColour (Colour (0xffd01818));
    g.fillRect (Rectangle<float> (X (1060), Y (962), 4 * sx, 66 * sy));

    // ---- vumètres ----
    const float inDb  = Decibels::gainToDecibels (proc.inPeak.load(),  -60.0f) + 12.0f;
    const float outDb = Decibels::gainToDecibels (proc.outPeak.load(), -60.0f) + 12.0f;
    drawMeter (g, X (138), Y (803), (350 - 138) * sx, inDb);
    drawMeter (g, X (138), Y (851), (350 - 138) * sx, outDb);

    // ---- afficheur BPM (tempo d'Ableton) ----
    const int bpm = (int) std::round (proc.bpmShown.load());
    const String txt = String (bpm).paddedLeft (' ', 3);
    const Font f (FontOptions (Font::getDefaultMonospacedFontName(), 34.0f * sx, Font::bold | Font::italic));
    g.setFont (f);
    const Rectangle<float> r (X (490), Y (806), 90 * sx, 44 * sy);
    g.setColour (Colour (0xffff2a2a).withAlpha (0.25f));
    g.drawText (txt, r.expanded (1.5f), Justification::centred);
    g.setColour (Colour (0xffff3030));
    g.drawText (txt, r, Justification::centred);
}
