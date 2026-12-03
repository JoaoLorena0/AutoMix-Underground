#include "PluginEditor.h"

namespace amu
{
using namespace px;

namespace
{
    // layout em pixels logicos (240x200)
    constexpr int SX = 10, SY = 30, SW = 220, SH = 112;

    const char* shortGenre[] = { "SEGUE MASTER", "TECHNO", "HARD TECHNO", "HOUSE", "DRUM&BASS", "DUBSTEP",
                                 "TRAP/DRILL", "PHONK", "FUNK BR", "BOOM BAP/LOFI", "STREAMING", "RAP/TRAP EXP" };
    const char* shortRole[] = { "AUTO", "KICK", "808/SUB", "BASS", "SNARE/CLAP", "HATS", "PERC", "VOCAL",
                                "BACKING", "LEAD/SYNTH", "KEYS", "GUITAR", "PAD", "FX", "OUTROS" };

    // paleta
    const u32 cCase     = rgb (75, 53, 119);
    const u32 cCaseHi   = rgb (112, 86, 166);
    const u32 cCaseLo   = rgb (43, 29, 72);
    const u32 cBezel    = rgb (20, 13, 34);
    const u32 cText     = rgb (236, 244, 255);
    const u32 cShadow   = rgb (18, 10, 30);
    const u32 cTitle    = rgb (198, 255, 217);
    const u32 cSkyTop   = rgb (13, 8, 32);
    const u32 cHorizon  = rgb (59, 29, 94);
    const u32 cGreen    = rgb (95, 209, 109);
    const u32 cBelly    = rgb (205, 242, 160);
    const u32 cPink     = rgb (255, 79, 163);
    const u32 cCyan     = rgb (61, 242, 255);
    const u32 cAmber    = rgb (255, 190, 70);
    const u32 cRed      = rgb (255, 90, 110);

    u32 bellyShader (V3 n, u32 base) { return (n.z > 0.45f && n.y < 0.2f) ? cBelly : base; }

    struct Rect { int x, y, w, h; bool contains (int px, int py) const { return px >= x && py >= y && px < x + w && py < y + h; } };
    const Rect rTabTrack  { 64, SY + 3, 37, 11 };
    const Rect rTabMaster { 101, SY + 3, 43, 11 };
    const Rect rTabVoice  { 144, SY + 3, 27, 11 };
    const Rect rGenre     { 66, SY + 17, 108, 11 };
    const Rect rBar       { SX + 24, SY + 99, SW - 48, 11 };
    const Rect rExt       { SX + 3, SY + 3, 41, 11 };
    const Rect rEq        { SX + SW - 32, SY + 3, 29, 11 };
    const int knobL_x = SX + 24, knobR_x = SX + SW - 24, knob_y = SY + 78, knobR = 8;
    const int btnY = 172, btnL = 64, btnC = 120, btnRx = 176;

    std::string upper (const juce::String& s) { return s.toUpperCase().toStdString(); }
    std::string fmt1 (float v) { return juce::String (v, 1).toStdString(); }
}

AutoMixEditor::AutoMixEditor (AutoMixProcessor& p) : AudioProcessorEditor (&p), proc (p)
{
    cv.resize (LW, LH);
    rs.resize (SW, SH);
    sphere = Mesh::icosphere (1);
    sphereLo = Mesh::icosphere (0);
    box = Mesh::box();
    cyl6 = Mesh::cylinder (6);
    cyl10 = Mesh::cylinder (10);

    // piso xadrez
    for (int zi = -10; zi < 4; ++zi)
        for (int xi = -7; xi < 7; ++xi)
        {
            Mesh& m = ((xi + zi) & 1) ? floorA : floorB;
            const int b = (int) m.v.size();
            m.v.push_back ({ (float) xi, 0, (float) zi });
            m.v.push_back ({ (float) xi + 1, 0, (float) zi });
            m.v.push_back ({ (float) xi + 1, 0, (float) zi + 1 });
            m.v.push_back ({ (float) xi, 0, (float) zi + 1 });
            m.f.push_back ({ b, b + 1, b + 2 });
            m.f.push_back ({ b, b + 2, b + 3 });
        }

    juce::Random rnd (42);
    for (auto& s : stars) s = { rnd.nextInt (SW), rnd.nextInt (40) };

   #if JUCE_MAJOR_VERSION >= 8
    voiceInput.setFont (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 17.0f, juce::Font::bold));
   #else
    voiceInput.setFont (juce::Font (juce::Font::getDefaultMonospacedFontName(), 17.0f, juce::Font::bold));
   #endif
    voiceInput.setColour (juce::TextEditor::backgroundColourId, juce::Colour (0xee120a20));
    voiceInput.setColour (juce::TextEditor::textColourId, juce::Colour (0xffecf4ff));
    voiceInput.setColour (juce::TextEditor::outlineColourId, juce::Colour (0xff7ee0b5));
    voiceInput.setColour (juce::TextEditor::focusedOutlineColourId, juce::Colour (0xff3dff9a));
    voiceInput.setColour (juce::TextEditor::highlightColourId, juce::Colour (0x553dff9a));
    voiceInput.setColour (juce::CaretComponent::caretColourId, juce::Colour (0xff3dff9a));
    voiceInput.setTextToShowWhenEmpty (juce::String::fromUTF8 ("faz a minha voz ficar... (Enter)"), juce::Colour (0xff8a8f99));
    voiceInput.setIndents (6, 8);
    voiceInput.onReturnKey = [this]
    {
        const auto t = voiceInput.getText().trim();
        if (t.isNotEmpty()) proc.applyVoiceText (t);
        voiceInput.clear();
    };
    addChildComponent (voiceInput);
    setWantsKeyboardFocus (true);

    setSize (LW * SCALE, LH * SCALE);
    layoutVoiceInput();
    render();
    startTimerHz (30);
}

AutoMixEditor::~AutoMixEditor() { stopTimer(); }

void AutoMixEditor::layoutVoiceInput()
{
    voiceInput.setBounds ((SX + 6) * SCALE, (SY + 30) * SCALE, (SW - 12) * SCALE, 13 * SCALE);
}

// ------------------------------------------------------------------ animacao
void AutoMixEditor::timerCallback()
{
    const float dt = 1.0f / 30.0f;
    t += dt;

    // "batida": kick de qualquer instancia ou transientes da propria saida
    const float pk = proc.outPeak();
    const float fast = pk;
    levelEnv = std::max (fast, levelEnv * 0.97f);
    float own = levelEnv > 1e-4f ? juce::jlimit (0.0f, 1.0f, (fast / (levelEnv + 1e-6f) - 0.6f) * 2.5f) : 0.0f;
    if (pk < 0.003f) own = 0.0f;
    const float kick = SharedBus::get().maxKickEnv (-1);
    beat = std::max (std::max (kick, own * 0.7f), beat * 0.75f);

    nextBlink -= dt;
    if (nextBlink <= 0.0f) { blink = 0.13f; nextBlink = 2.0f + juce::Random::getSystemRandom().nextFloat() * 3.5f; }
    blink = std::max (0.0f, blink - dt);

    shownShort += 0.25f * (std::max (-60.0f, proc.outShortLufs()) - shownShort);
    shownGr = std::max (std::max (std::max (proc.gainReductionDb(), proc.duckDb()), proc.tameDb() * 2.0f), shownGr * 0.85f);

    const bool vmode = proc.isVoice() && ! showInfo;
    if (voiceInput.isVisible() != vmode) voiceInput.setVisible (vmode);
    {
        const auto rep = proc.voiceReply();
        if (rep != lastReply) { lastReply = rep; replyTimer = 10.0f; }
        replyTimer = std::max (0.0f, replyTimer - dt);
        if (voiceInput.hasKeyboardFocus (true)) replyTimer = std::max (replyTimer, 0.5f);
    }

    render();
    repaint();
}

void AutoMixEditor::paint (juce::Graphics& g)
{
    cv.toImage (img);
    g.setImageResamplingQuality (juce::Graphics::lowResamplingQuality);
    g.drawImage (img, 0, 0, getWidth(), getHeight(), 0, 0, LW, LH);
}

// ------------------------------------------------------------------ desenho
void AutoMixEditor::render()
{
    cv.noClip();
    // carcaca
    cv.fill (0, 0, LW, LH, cCaseLo);
    cv.roundRect (1, 1, LW - 2, LH - 2, 12, cCaseHi);
    cv.roundRect (2, 3, LW - 4, LH - 5, 12, cCase);
    // textura de plastico (pontinhos)
    for (int y = 4; y < LH - 4; y += 3)
        for (int x = 4 + (y % 2); x < LW - 4; x += 5)
            if (cv.get (x, y) == cCase) cv.set (x, y, scale (cCase, 1.06f));

    cv.textCentered (LW / 2, 7, "AUTOMIX", cTitle, cShadow, 2);
    cv.textShadow (LW - 52, 25 - 7, "UNDRGRND", scale (cCaseHi, 1.15f), cCaseLo);

    // moldura da telinha
    cv.roundRect (SX - 4, SY - 4, SW + 8, SH + 8, 6, cBezel);
    cv.roundRect (SX - 3, SY - 3, SW + 6, SH + 6, 5, rgb (34, 24, 52));

    cv.clip (SX, SY, SW, SH);
    renderScene (SX, SY, SW, SH);
    drawHud();
    if (showInfo) drawInfo();
    cv.noClip();

    // botoes
    const bool active = proc.apvts.getRawParameterValue ("active")->load() > 0.5f;
    const bool learning = proc.isLearning();
    drawButton (btnL, btnY, 12, rgb (232, 196, 90), active ? "ON" : "OFF", pressed == Hit::BtnActive, active);
    drawButton (btnC, btnY, 18, rgb (255, 111, 145), learning ? "PARAR" : "OUVIR", pressed == Hit::BtnLearn, learning);
    drawButton (btnRx, btnY, 12, rgb (126, 224, 181), "INFO", pressed == Hit::BtnInfo, showInfo);
}

void AutoMixEditor::renderScene (int ox, int oy, int sw, int sh)
{
    const bool master = proc.isMaster();
    const bool learning = proc.isLearning();
    const Learned L = proc.learnedCopy();

    rs.lookAt ({ 0.0f, 1.3f, 3.6f }, { 0.0f, 1.0f, 0.0f }, 50.0f);
    rs.fogColor = cHorizon; rs.fogNear = 4.0f; rs.fogFar = 13.0f;

    // ceu (gradiente com dithering) ate o horizonte
    float hx, hy; rs.project ({ 0, 0, -60 }, hx, hy);
    const int horizon = (int) hy;
    for (int y = 0; y < sh; ++y)
    {
        const float k = juce::jlimit (0.0f, 1.0f, (float) y / (float) std::max (1, horizon));
        const u32 c = mix (cSkyTop, cHorizon, k * k);
        for (int x = 0; x < sw; ++x) cv.set (ox + x, oy + y, dither15 ((float) R (c), (float) G (c), (float) B (c), x, y));
    }
    // estrelas piscando
    for (size_t i = 0; i < stars.size(); ++i)
    {
        const auto s = stars[i];
        if (s.y < horizon - 14 && std::sin (t * (1.0 + (double) (i % 5)) + (double) i) > -0.3)
            cv.set (ox + s.x, oy + s.y, i % 7 == 0 ? rgb (255, 200, 240) : rgb (200, 200, 255));
    }
    // lua
    cv.disc (ox + 28, oy + 13, 6.0f, rgb (242, 233, 201));
    cv.set (ox + 26, oy + 11, rgb (210, 200, 170)); cv.set (ox + 30, oy + 15, rgb (210, 200, 170)); cv.set (ox + 29, oy + 11, rgb (220, 210, 180));
    // predios no horizonte
    juce::Random rnd (7);
    for (int x = 0; x < sw;)
    {
        const int bw = 6 + rnd.nextInt (10), bh = 6 + rnd.nextInt (22);
        const u32 bc = rnd.nextBool() ? rgb (27, 18, 48) : rgb (33, 22, 58);
        cv.fill (ox + x, oy + horizon - bh, bw, bh, bc);
        for (int wy = horizon - bh + 2; wy < horizon - 1; wy += 3)
            for (int wx = x + 1; wx < x + bw - 1; wx += 2)
            {
                const int seed = rnd.nextInt (100);
                const bool on = seed < 22 && std::sin (t * 0.3 + seed) > -0.6;
                if (on) cv.set (ox + wx, oy + wy, seed % 3 == 0 ? rgb (255, 90, 200) : rgb (255, 207, 90));
            }
        x += bw + rnd.nextInt (3);
    }

    // ---- 3D
    rs.clear();
    rs.draw (floorA, Xform {}, rgb (46, 26, 70), false, { 0, -10, 0 });
    rs.draw (floorB, Xform {}, rgb (31, 18, 50), false, { 0, -10, 0 });

    // caixas de som que pulsam
    for (int side = -1; side <= 1; side += 2)
    {
        const float bx = 2.75f * (float) side, bz = -1.6f;
        Xform cab; cab.t = { bx, 0.85f, bz }; cab.s = { 0.55f, 0.85f, 0.45f }; cab.ry = -0.25f * (float) side;
        rs.draw (box, cab, rgb (40, 38, 52));
        const float c = std::cos (cab.ry), s = std::sin (cab.ry);
        auto front = [&] (float lx, float ly, float lz) { return V3 { bx + lx * c + lz * s, ly, bz - lx * s + lz * c }; };
        const float push = 0.05f * beat;
        Xform w1; w1.t = front (0, 0.52f, 0.47f); w1.s = { 0.36f, 0.36f, 0.02f }; w1.ry = cab.ry;
        rs.draw (cyl10, w1, rgb (120, 118, 140));
        Xform w2; w2.t = front (0, 0.52f, 0.5f + push); w2.s = { 0.22f + push, 0.22f + push, 0.02f }; w2.ry = cab.ry;
        rs.draw (cyl10, w2, rgb (22, 20, 30));
        Xform t1; t1.t = front (0, 1.28f, 0.47f); t1.s = { 0.16f, 0.16f, 0.02f }; t1.ry = cab.ry;
        rs.draw (cyl6, t1, rgb (120, 118, 140));
        Xform led; led.t = front (0, 1.62f, 0.46f); led.s = { 0.45f, 0.03f, 0.02f }; led.ry = cab.ry;
        rs.draw (box, led, mix (rgb (120, 30, 80), cPink, 0.4f + 0.6f * beat), true);
    }

    // ---- o Grave (sapinho DJ)
    enum class Mood { Sleep, Awake, Listen, Happy } mood = Mood::Awake;
    const bool playing = proc.outPeak() > 0.003f;
    if (learning) mood = Mood::Listen;
    else if (! L.valid) mood = playing ? Mood::Awake : Mood::Sleep;
    else if (L.calibDone && std::abs (shownShort - proc.targetLufs()) < 2.5f) mood = Mood::Happy;

    const float yaw = 0.28f * (float) std::sin (t * 0.6) + (mood == Mood::Happy ? 0.1f * (float) std::sin (t * 3.0) : 0.0f);
    const float bob = mood == Mood::Sleep ? 0.02f * (float) std::sin (t * 1.2) : 0.04f * (float) std::sin (t * 2.4) + 0.12f * beat * (mood == Mood::Happy ? 1.0f : 0.6f);
    const float sq = 1.0f - 0.14f * beat, sxz = 1.0f + 0.09f * beat;
    auto place = [&] (V3 p)
    {
        p = { p.x * sxz, p.y * sq, p.z * sxz };
        const float c = std::cos (yaw), s = std::sin (yaw);
        return V3 { p.x * c + p.z * s, p.y + bob, -p.x * s + p.z * c };
    };
    auto part = [&] (const Mesh& m, V3 at, V3 sc, u32 col, bool emissive = false, float extraRy = 0, float rx = 0, float rz = 0, u32 (*shf)(V3, u32) = nullptr)
    {
        Xform x; x.t = place (at); x.s = { sc.x * sxz, sc.y * sq, sc.z * sxz }; x.ry = yaw + extraRy; x.rx = rx; x.rz = rz;
        rs.draw (m, x, col, emissive, { 1e9f, 0, 0 }, shf);
    };

    // sombra
    { Xform s; s.t = { 0, 0.01f, 0.05f }; s.s = { 0.95f - bob * 0.8f, 0.95f - bob * 0.8f, 0.005f }; s.rx = 1.5708f; rs.draw (cyl10, s, rgb (18, 10, 30), true); }

    part (sphere, { 0, 0.74f, 0 }, { 0.86f, 0.72f, 0.78f }, cGreen, false, 0, 0, 0, bellyShader);                 // corpo
    for (int s = -1; s <= 1; s += 2)
    {
        const float fs = (float) s;
        part (sphereLo, { 0.36f * fs, 1.3f, 0.26f }, { 0.27f, 0.27f, 0.27f }, cGreen);                             // calombo do olho
        if (mood == Mood::Awake || mood == Mood::Happy)
            if (blink <= 0.0f)
                part (sphereLo, { 0.36f * fs, 1.35f, 0.47f }, { 0.15f, 0.17f, 0.08f }, rgb (16, 14, 26));           // olho
        part (sphereLo, { 0.4f * fs, 0.07f, 0.32f }, { 0.22f, 0.1f, 0.27f }, rgb (60, 158, 79));                    // pe
        const float wave = mood == Mood::Happy ? 0.12f * (float) std::sin (t * 6.0 + fs) : 0.0f;
        part (sphereLo, { 0.8f * fs, 0.56f + wave, 0.22f }, { 0.14f, 0.14f, 0.14f }, cGreen);                      // bracinho
        // fone
        const u32 cup = learning ? mix (cCyan, rgb (255, 255, 255), 0.3f * (0.5f + 0.5f * (float) std::sin (t * 8.0))) : cPink;
        part (cyl10, { 0.88f * fs, 0.86f, 0 }, { 0.3f, 0.3f, 0.13f }, cup, learning, 1.5708f);
    }
    for (int i = 0; i <= 6; ++i)
    {
        const float a = 3.14159f * (0.12f + 0.76f * (float) i / 6.0f);
        part (box, { std::cos (a) * 0.98f, 0.86f + std::sin (a) * 0.95f, 0.0f }, { 0.14f, 0.08f, 0.13f }, rgb (96, 92, 120), false, 0, 0, a + 1.5708f);
    }

    // composicao com dithering 15-bit
    for (int y = 0; y < sh; ++y)
        for (int x = 0; x < sw; ++x)
        {
            const size_t i = (size_t) (y * sw + x);
            if (rs.z[i] < 1e8f)
                cv.set (ox + x, oy + y, dither15 (rs.col[i * 3], rs.col[i * 3 + 1], rs.col[i * 3 + 2], x, y));
        }

    // detalhes 2D do rosto (so onde a cabeca esta visivel)
    auto proj = [&] (V3 local, int& X, int& Y) -> bool
    {
        float fx, fy; const V3 w = place (local);
        const float d = rs.project (w, fx, fy);
        X = (int) fx; Y = (int) fy;
        return d > 0 && rs.visible (X, Y, d);
    };
    int X, Y;
    for (int s = -1; s <= 1; s += 2)
    {
        const float fs = (float) s;
        if ((mood == Mood::Awake || mood == Mood::Happy) && blink <= 0.0f)
        {
            if (proj ({ 0.33f * fs, 1.42f, 0.55f }, X, Y)) { cv.set (ox + X, oy + Y, rgb (255, 255, 255)); }
        }
        else if (proj ({ 0.36f * fs, 1.36f, 0.5f }, X, Y))
        {
            const u32 dark = rgb (20, 40, 24);
            if (mood == Mood::Listen) { cv.set (ox + X - 1, oy + Y + 1, dark); cv.set (ox + X, oy + Y, dark); cv.set (ox + X + 1, oy + Y + 1, dark); }  // ^ ^
            else cv.hline (ox + X - 1, ox + X + 1, oy + Y, dark);                                                                                   // - -
        }
        if ((mood == Mood::Happy || mood == Mood::Listen) && proj ({ 0.55f * fs, 0.98f, 0.62f }, X, Y))
        { cv.set (ox + X, oy + Y, rgb (255, 130, 170)); cv.set (ox + X + 1, oy + Y, rgb (255, 130, 170)); }
    }
    if (proj ({ 0, 0.92f, 0.79f }, X, Y))
    {
        const u32 m = rgb (25, 50, 30);
        if (mood == Mood::Happy || mood == Mood::Listen) { cv.set (ox + X - 2, oy + Y - 1, m); cv.hline (ox + X - 1, ox + X + 1, oy + Y, m); cv.set (ox + X + 2, oy + Y - 1, m); }
        else if (mood == Mood::Sleep) cv.set (ox + X, oy + Y, m);
        else cv.hline (ox + X - 1, ox + X + 1, oy + Y, m);
    }

    // notinhas (ouvindo) ou zzz (dormindo)
    int hxp, hyp;
    float hfx, hfy; rs.project (place ({ 0.6f, 1.7f, 0 }), hfx, hfy); hxp = (int) hfx; hyp = (int) hfy;
    for (int k = 0; k < 3; ++k)
    {
        const float ph = (float) std::fmod (t * 0.6 + k / 3.0, 1.0);
        const int nx = ox + hxp + (int) (6.0f * std::sin (ph * 6.28f + (float) k)) + k * 5 - (mood == Mood::Listen ? 14 : 0);
        const int ny = oy + hyp - (int) (ph * 22.0f);
        if (mood == Mood::Listen)
        {
            const u32 nc = k == 1 ? cPink : cCyan;
            cv.fill (nx, ny + 3, 2, 2, nc); cv.vline (nx + 1, ny - 1, ny + 3, nc); cv.set (nx + 2, ny - 1, nc); cv.set (nx + 3, ny, nc);
        }
        else if (mood == Mood::Sleep)
            cv.textShadow (nx, ny, "Z", rgb (200, 220, 255), cShadow);
    }

    // CRT: linhas de varredura + cantos escuros
    for (int y = 1; y < sh; y += 2)
        for (int x = 0; x < sw; ++x) cv.blend (ox + x, oy + y, rgb (0, 0, 0), 0.13f);
    for (int y = 0; y < sh; ++y)
        for (int x = 0; x < sw; ++x)
        {
            const float dx = ((float) x / sw - 0.5f) * 2.0f, dy = ((float) y / sh - 0.5f) * 2.0f;
            const float v = dx * dx * dx * dx + dy * dy * dy * dy;
            if (v > 0.35f) cv.blend (ox + x, oy + y, rgb (0, 0, 0), std::min (0.5f, (v - 0.35f) * 0.6f));
        }
    juce::ignoreUnused (master);
}

void AutoMixEditor::drawSelector (int x, int y, int w, const std::string& text, bool enabled)
{
    cv.fillBlend (x, y, w, 11, rgb (16, 10, 28), 0.82f);
    cv.rect (x, y, w, 11, rgb (90, 70, 130));
    const u32 ac = enabled ? cText : rgb (90, 80, 110);
    cv.arrow (x + 3, y + 2, -1, ac);
    cv.arrow (x + w - 7, y + 2, +1, ac);
    cv.textCentered (x + w / 2, y + 2, text, cText, cShadow);
}

void AutoMixEditor::drawKnob (int cx, int cy, const char* label, float norm)
{
    cv.disc (cx + 1, cy + 1, (float) knobR, rgb (10, 6, 18));
    cv.disc (cx, cy, (float) knobR, rgb (60, 56, 80));
    cv.disc (cx, cy, (float) knobR - 1, rgb (220, 218, 232));
    cv.disc (cx - 1, cy - 1, (float) knobR - 4, rgb (245, 245, 252));
    const float a = (-135.0f + 270.0f * norm) * 3.14159f / 180.0f;
    cv.line (cx, cy, cx + (int) std::round (std::sin (a) * (knobR - 2)), cy - (int) std::round (std::cos (a) * (knobR - 2)), rgb (30, 24, 44));
    cv.textCentered (cx, cy + knobR + 2, label, cText, cShadow);
}

void AutoMixEditor::drawHud()
{
    const bool master = proc.isMaster();
    // abas
    auto tab = [&] (const Rect& r, const char* s, bool on)
    {
        cv.fill (r.x, r.y, r.w, r.h, on ? rgb (240, 240, 248) : rgb (24, 16, 40));
        cv.rect (r.x, r.y, r.w, r.h, rgb (16, 10, 28));
        if (on) cv.text (r.x + 4, r.y + 2, s, rgb (30, 20, 50));
        else    cv.textShadow (r.x + 4, r.y + 2, s, rgb (190, 180, 210), cShadow);
    };
    {
        const bool ext = proc.apvts.getRawParameterValue ("external")->load() > 0.5f;
        const bool fail = proc.chainHasFailed();
        cv.fill (rExt.x, rExt.y, rExt.w, rExt.h, fail ? rgb (120, 30, 40) : (ext ? rgb (40, 120, 90) : rgb (24, 16, 40)));
        cv.rect (rExt.x, rExt.y, rExt.w, rExt.h, rgb (16, 10, 28));
        cv.textShadow (rExt.x + 3, rExt.y + 2, ext ? "PLUG+" : "PLUG-", cText, cShadow);
    }
    if (! master)
    {
        const bool eq = proc.apvts.getRawParameterValue ("smarteq")->load() > 0.5f;
        cv.fill (rEq.x, rEq.y, rEq.w, rEq.h, eq ? rgb (40, 90, 150) : rgb (24, 16, 40));
        cv.rect (rEq.x, rEq.y, rEq.w, rEq.h, rgb (16, 10, 28));
        cv.textShadow (rEq.x + 3, rEq.y + 2, eq ? "EQ+" : "EQ-", cText, cShadow);
    }
    const bool vmode = proc.isVoice();
    tab (rTabTrack, "FAIXA", ! master && ! vmode);
    tab (rTabMaster, "MASTER", master);
    tab (rTabVoice, "VOZ", vmode);

    const int gsel = (int) proc.apvts.getRawParameterValue ("genre")->load();
    std::string gtxt = shortGenre[juce::jlimit (0, (int) Genre::Count - 1, gsel)];
    if (gsel == 0 && ! master) gtxt = std::string ("> ") + shortGenre[(int) proc.effectiveGenre()];
    if (gsel == 0 && master) gtxt = "TECHNO";
    drawSelector (rGenre.x, rGenre.y, rGenre.w, gtxt, true);

    // medidor de reducao (esq) e loudness (dir)
    const int my = SY + 32, mh = 32;
    cv.rect (SX + 3, my - 1, 7, mh + 2, rgb (90, 70, 130));
    cv.fill (SX + 4, my, 5, mh, rgb (16, 10, 28));
    const int grh = (int) std::round (juce::jlimit (0.0f, 1.0f, shownGr / 12.0f) * mh);
    cv.fill (SX + 4, my, 5, grh, cRed);
    cv.textShadow (SX + 2, my + mh + 2, "GR", cText, cShadow);

    const float tgt = proc.targetLufs();
    const int mx = SX + SW - 9;
    cv.rect (mx - 1, my - 1, 7, mh + 2, rgb (90, 70, 130));
    cv.fill (mx, my, 5, mh, rgb (16, 10, 28));
    const float ln = juce::jlimit (0.0f, 1.0f, (shownShort + 40.0f) / 40.0f);
    const int lh = (int) std::round (ln * mh);
    const bool near = std::abs (shownShort - tgt) < 2.0f;
    cv.fill (mx, my + mh - lh, 5, lh, near ? rgb (90, 240, 140) : cAmber);
    const int ty = my + mh - (int) std::round (juce::jlimit (0.0f, 1.0f, (tgt + 40.0f) / 40.0f) * mh);
    cv.hline (mx - 1, mx + 5, ty, rgb (255, 255, 255));
    cv.textShadow (mx - 2, my + mh + 2, "LU", cText, cShadow);

    // knobs
    if (vmode)
    {   // na VOZ os knobs viram pitch e formante (-12..+12 semitons)
        const float ps = proc.pitchSt(), fs = proc.formantSt();
        auto lbl = [] (const char* p, float v)
        {
            if (std::fabs (v) < 0.05f) return std::string (p);
            char b[16]; std::snprintf (b, sizeof b, std::fabs (v - std::round (v)) < 0.05f ? "%s%+.0f" : "%s%+.1f", p[0] == 'P' ? "P" : "F", v);
            return std::string (b);
        };
        drawKnob (knobL_x, knob_y, lbl ("PITCH", ps).c_str(), (ps + 12.0f) / 24.0f);
        drawKnob (knobR_x, knob_y, lbl ("FORMA", fs).c_str(), (fs + 12.0f) / 24.0f);
    }
    else
    {
        const float amount = proc.apvts.getRawParameterValue ("amount")->load() / 100.0f;
        const float trim = (proc.apvts.getRawParameterValue ("trim")->load() + 12.0f) / 24.0f;
        drawKnob (knobL_x, knob_y, "INTENS", amount);
        drawKnob (knobR_x, knob_y, "AJUSTE", trim);
    }

    // leitura central
    std::string read = (shownShort > -59.0f ? fmt1 (shownShort) : std::string ("--")) + " / " + fmt1 (tgt) + " LUFS";
    cv.textCentered (SX + SW / 2, SY + 87, read, near ? rgb (160, 255, 190) : cText, cShadow);

    // modo VOZ: resposta do sapinho (abaixo da caixa de texto) e seletor de tom
    if (vmode)
    {
        const auto rep = proc.voiceReply();
        if (rep.isNotEmpty() && ! showInfo && replyTimer > 0.0f)
        {
            std::vector<std::string> lines;
            std::string line;
            for (auto word : juce::StringArray::fromTokens (rep, " ", ""))
            {
                const std::string wd = upper (word);
                if ((int) (line.size() + wd.size() + 1) > 33) { lines.push_back (line); line.clear(); }
                line += (line.empty() ? "" : " ") + wd;
            }
            lines.push_back (line);
            const int bh = (int) std::min<size_t> (3, lines.size()) * 8 + 4;
            cv.fillBlend (SX + 6, SY + 45, SW - 12, bh, rgb (10, 6, 20), 0.75f);
            cv.rect (SX + 6, SY + 45, SW - 12, bh, rgb (61, 242, 255));
            for (size_t i = 0; i < lines.size() && i < 3; ++i) cv.textShadow (SX + 9, SY + 47 + (int) i * 8, lines[i], rgb (190, 250, 255), cShadow);
        }
        const int ksel = (int) proc.apvts.getRawParameterValue ("key")->load();
        const int k = proc.effectiveKey();
        std::string kt = k > 0 ? upper (juce::String (keyNamesPt[k - 1])) : std::string ("?");
        kt = (ksel == 0 ? std::string ("TOM AUTO > ") : std::string ("TOM ")) + kt;
        drawSelector (rBar.x, rBar.y, rBar.w, kt, true);
        return;
    }

    // barra inferior
    if (master)
        drawSelector (rBar.x, rBar.y, rBar.w, "ALVO " + fmt1 (tgt) + " LUFS", false);
    else
    {
        const int rsel = (int) proc.apvts.getRawParameterValue ("role")->load();
        std::string rt = shortRole[juce::jlimit (0, (int) Role::Count - 1, rsel)];
        if (rsel == 0) rt = std::string ("AUTO > ") + shortRole[(int) proc.effectiveRole()];
        drawSelector (rBar.x, rBar.y, rBar.w, rt, true);
    }
}

void AutoMixEditor::drawInfo()
{
    const int x = SX + 6, y = SY + 16, w = SW - 12, h = SH - 20;
    cv.fillBlend (x, y, w, h, rgb (10, 6, 20), 0.88f);
    cv.rect (x, y, w, h, rgb (126, 224, 181));

    std::vector<std::string> lines;
    const int maxChars = (w - 6) / 6;
    juce::String all = proc.statusText();
    const auto nm = proc.trackName();
    if (nm.isNotEmpty()) all = "Faixa: " + nm + "\n" + all;
    all << "\n" << proc.instanceCount() << " instancias abertas";
    for (auto para : juce::StringArray::fromLines (all))
    {
        std::string line;
        for (auto word : juce::StringArray::fromTokens (para, " ", ""))
        {
            const std::string wd = upper (word);
            if ((int) (line.size() + wd.size() + (line.empty() ? 0 : 1)) > maxChars) { lines.push_back (line); line.clear(); }
            line += (line.empty() ? "" : " ") + wd;
        }
        lines.push_back (line);
    }
    int ly = y + 4;
    for (const auto& l : lines)
    {
        if (ly > y + h - 9) break;
        cv.textShadow (x + 3, ly, l, cText, cShadow);
        ly += 9;
    }
}

void AutoMixEditor::drawButton (int cx, int cy, int r, u32 colour, const std::string& label, bool isDown, bool lit)
{
    if (lit)
    {
        const float pulse = 0.5f + 0.5f * (float) std::sin (t * 5.0);
        cv.disc (cx, cy, (float) r + 5, mix (cCase, colour, 0.25f + 0.25f * pulse));
    }
    cv.disc (cx, cy + 1, (float) r + 3, cCaseLo);
    cv.disc (cx, cy, (float) r + 3, rgb (29, 20, 48));
    const int off = isDown ? 1 : 0;
    const u32 body = isDown ? scale (colour, 0.8f) : colour;
    cv.disc (cx, cy + off, (float) r, scale (body, 0.7f));
    cv.disc (cx, cy - 1 + off, (float) r - 1, body);
    cv.disc (cx - r / 3, cy - r / 3 + off, (float) r / 3, mix (body, rgb (255, 255, 255), 0.35f));
    const u32 tc = scale (colour, 0.35f);
    cv.text (cx - Canvas::textWidth (label) / 2, cy - 3 + off, label, tc);
}

// ------------------------------------------------------------------ mouse
AutoMixEditor::Hit AutoMixEditor::hitAt (juce::Point<int> p) const
{
    const int x = p.x, y = p.y;
    auto inCircle = [&] (int cx, int cy, int r) { return (x - cx) * (x - cx) + (y - cy) * (y - cy) <= r * r; };
    if (inCircle (btnC, btnY, 21)) return Hit::BtnLearn;
    if (inCircle (btnL, btnY, 15)) return Hit::BtnActive;
    if (inCircle (btnRx, btnY, 15)) return Hit::BtnInfo;
    if (showInfo && x >= SX && x < SX + SW && y >= SY + 16 && y < SY + SH) return Hit::None;
    if (rExt.contains (x, y)) return Hit::ExtToggle;
    if (rEq.contains (x, y) && ! proc.isMaster()) return Hit::EqToggle;
    if (rTabTrack.contains (x, y)) return Hit::TabTrack;
    if (rTabMaster.contains (x, y)) return Hit::TabMaster;
    if (rTabVoice.contains (x, y)) return Hit::TabVoice;
    if (rBar.contains (x, y) && proc.isVoice()) return x < rBar.x + rBar.w / 2 ? Hit::KeyPrev : Hit::KeyNext;
    if (rGenre.contains (x, y)) return x < rGenre.x + rGenre.w / 2 ? Hit::GenrePrev : Hit::GenreNext;
    if (rBar.contains (x, y) && ! proc.isMaster()) return x < rBar.x + rBar.w / 2 ? Hit::RolePrev : Hit::RoleNext;
    if (inCircle (knobL_x, knob_y, knobR + 2)) return Hit::KnobAmount;
    if (inCircle (knobR_x, knob_y, knobR + 2)) return Hit::KnobTrim;
    return Hit::None;
}

AutoMixEditor::KnobSpec AutoMixEditor::knobSpec (Hit h) const
{
    const bool left = h == Hit::KnobAmount;
    if (proc.isVoice()) return left ? KnobSpec { "pitch", -12.0f, 12.0f, 0.0f, 1.0f } : KnobSpec { "formant", -12.0f, 12.0f, 0.0f, 1.0f };
    return left ? KnobSpec { "amount", 0.0f, 100.0f, 100.0f, 5.0f } : KnobSpec { "trim", -12.0f, 12.0f, 0.0f, 0.5f };
}

void AutoMixEditor::setParam (const char* id, float value)
{
    if (auto* prm = proc.apvts.getParameter (id))
    {
        prm->beginChangeGesture();
        prm->setValueNotifyingHost (prm->convertTo0to1 (value));
        prm->endChangeGesture();
    }
}

void AutoMixEditor::stepChoice (const char* id, int delta, int minIdx)
{
    auto* prm = dynamic_cast<juce::AudioParameterChoice*> (proc.apvts.getParameter (id));
    if (prm == nullptr) return;
    const int n = prm->choices.size();
    int v = prm->getIndex() + delta;
    if (v < minIdx) v = n - 1;
    if (v >= n) v = minIdx;
    setParam (id, (float) v);
}

void AutoMixEditor::mouseDown (const juce::MouseEvent& e)
{
    const auto p = (e.getPosition().toFloat() / (float) SCALE).toInt();
    pressed = hitAt (p);
    const bool master = proc.isMaster();
    switch (pressed)
    {
        case Hit::TabTrack:  setParam ("mode", 0.0f); break;
        case Hit::TabMaster: setParam ("mode", 1.0f); break;
        case Hit::TabVoice:  setParam ("mode", 2.0f); break;
        case Hit::KeyPrev:   stepChoice ("key", -1, 0); break;
        case Hit::KeyNext:   stepChoice ("key", +1, 0); break;
        case Hit::GenrePrev: stepChoice ("genre", -1, master ? 1 : 0); break;
        case Hit::GenreNext: stepChoice ("genre", +1, master ? 1 : 0); break;
        case Hit::RolePrev:  stepChoice ("role", -1, 0); break;
        case Hit::RoleNext:  stepChoice ("role", +1, 0); break;
        case Hit::KnobAmount:
        case Hit::KnobTrim:
        {
            dragSpec = knobSpec (pressed);
            const char* id = dragSpec.id;
            dragStartValue = proc.apvts.getRawParameterValue (id)->load();
            dragStartY = e.getPosition().y;
            proc.apvts.getParameter (id)->beginChangeGesture();
            break;
        }
        case Hit::BtnActive:
            setParam ("active", proc.apvts.getRawParameterValue ("active")->load() > 0.5f ? 0.0f : 1.0f);
            break;
        case Hit::BtnLearn: proc.toggleGlobalLearn(); break;
        case Hit::BtnInfo:  showInfo = ! showInfo; break;
        case Hit::EqToggle:
            setParam ("smarteq", proc.apvts.getRawParameterValue ("smarteq")->load() > 0.5f ? 0.0f : 1.0f);
            break;
        case Hit::ExtToggle:
            setParam ("external", proc.apvts.getRawParameterValue ("external")->load() > 0.5f ? 0.0f : 1.0f);
            break;
        case Hit::None: default: break;
    }
}

void AutoMixEditor::mouseDrag (const juce::MouseEvent& e)
{
    if (pressed != Hit::KnobAmount && pressed != Hit::KnobTrim) return;
    const auto& k = dragSpec;
    float v = juce::jlimit (k.lo, k.hi, dragStartValue + (float) (dragStartY - e.getPosition().y) / 200.0f * (k.hi - k.lo));
    if (std::string (k.id) == "pitch" || std::string (k.id) == "formant")
        if (! e.mods.isShiftDown()) v = std::round (v);   // semitons inteiros (Shift = ajuste fino)
    auto* prm = proc.apvts.getParameter (k.id);
    prm->setValueNotifyingHost (prm->convertTo0to1 (v));
}

void AutoMixEditor::mouseUp (const juce::MouseEvent&)
{
    if (pressed == Hit::KnobAmount || pressed == Hit::KnobTrim)
        proc.apvts.getParameter (dragSpec.id)->endChangeGesture();
    pressed = Hit::None;
}

void AutoMixEditor::mouseDoubleClick (const juce::MouseEvent& e)
{
    const auto h = hitAt ((e.getPosition().toFloat() / (float) SCALE).toInt());
    if (h == Hit::KnobAmount || h == Hit::KnobTrim) { const auto k = knobSpec (h); setParam (k.id, k.def); }
}

void AutoMixEditor::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    const auto h = hitAt ((e.getPosition().toFloat() / (float) SCALE).toInt());
    if (h != Hit::KnobAmount && h != Hit::KnobTrim) return;
    const auto k = knobSpec (h);
    const float v = juce::jlimit (k.lo, k.hi, proc.apvts.getRawParameterValue (k.id)->load() + (w.deltaY > 0 ? 1.0f : -1.0f) * k.wheel);
    setParam (k.id, v);
}

void AutoMixEditor::mouseMove (const juce::MouseEvent& e)
{
    hover = hitAt ((e.getPosition().toFloat() / (float) SCALE).toInt());
    setMouseCursor (hover == Hit::None ? juce::MouseCursor::NormalCursor
                    : (hover == Hit::KnobAmount || hover == Hit::KnobTrim) ? juce::MouseCursor::UpDownResizeCursor
                    : juce::MouseCursor::PointingHandCursor);
}

} // namespace amu
