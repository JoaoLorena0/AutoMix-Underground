#pragma once
// Modo VOZ: o usuario escreve o que quer ("faz a minha voz ficar mais brilhante, com reverb
// de igreja e autotune forte") e o AutoMix traduz em ajustes da cadeia de voz.
// Tudo offline, por palavras-chave em portugues (com e sem acento) + intensificadores.

#include "Profiles.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace amu
{

struct VoiceSettings
{
    float hpf = 90.0f;        // Hz
    float body = 0.0f;        // dB em ~180 Hz (corpo/grave)
    float mud = -2.0f;        // dB em ~300 Hz
    float presence = 2.0f;    // dB em ~3.5 kHz
    float air = 1.5f;         // dB acima de 10 kHz
    float deess = 0.5f;       // 0..1
    float comp = 0.5f;        // 0..1 (0 = natural, 1 = bem na cara)
    float sat = 0.15f;        // 0..1
    float width = 0.0f;       // 0..1 (dobra/abertura)
    float delay = 0.0f;       // 0..1 (volume do eco)
    float delayBeats = 0.5f;  // 0.5 = colcheia, 1 = seminima
    float reverb = 0.12f;     // 0..1
    float room = 0.45f;       // 0..1 (tamanho)
    float tune = 0.0f;        // 0..1 (0 = sem afinacao)
    float tuneSpeed = 0.5f;   // 0..1 (1 = robotico)
    float telephone = 0.0f;   // 0..1 (radio/telefone)
    float lofi = 0.0f;        // 0..1
    float levelDb = 0.0f;     // mais alto/baixo na mix
};

inline VoiceSettings voiceDefaults (Genre g)
{
    VoiceSettings v;
    if (isRapGenre (g)) { v.presence = 2.5f; v.comp = 0.6f; v.sat = 0.2f; v.delay = 0.12f; v.reverb = 0.1f; v.hpf = 100.0f; }
    if (g == Genre::LoFi) { v.air = 0.0f; v.lofi = 0.3f; v.reverb = 0.15f; }
    if (g == Genre::House || g == Genre::Techno) { v.reverb = 0.22f; v.delay = 0.15f; v.room = 0.6f; }
    return v;
}

// ------------------------------------------------------------------ texto
inline std::string normalizeText (const std::string& in)
{
    // minusculas e sem acento (UTF-8 dos acentos mais comuns do portugues)
    std::string s;
    for (size_t i = 0; i < in.size(); ++i)
    {
        const unsigned char c = (unsigned char) in[i];
        if (c == 0xC3 && i + 1 < in.size())
        {
            const unsigned char d = (unsigned char) in[++i];
            char r = '?';
            if ((d >= 0xA0 && d <= 0xA5) || (d >= 0x80 && d <= 0x85)) r = 'a';
            else if (d == 0xA7 || d == 0x87) r = 'c';
            else if ((d >= 0xA8 && d <= 0xAB) || (d >= 0x88 && d <= 0x8B)) r = 'e';
            else if ((d >= 0xAC && d <= 0xAF) || (d >= 0x8C && d <= 0x8F)) r = 'i';
            else if ((d >= 0xB2 && d <= 0xB6) || (d >= 0x92 && d <= 0x96)) r = 'o';
            else if ((d >= 0xB9 && d <= 0xBC) || (d >= 0x99 && d <= 0x9C)) r = 'u';
            else if (d == 0xB1 || d == 0x91) r = 'n';
            s += r;
        }
        else s += (char) std::tolower (c);
    }
    return s;
}

struct VoiceCommandResult
{
    VoiceSettings settings;
    std::vector<std::string> changes;   // o que mudou, para o sapinho responder
    int keyIndex = -1;                  // -1 = nao falou de tom; 0 = auto; 1..24
    float pitch = NAN;                  // semitons (NAN = nao mexeu)
    float formant = NAN;                // semitons de formante (NAN = nao mexeu)
};

namespace detail
{
    inline bool has (const std::string& s, const char* w) { return s.find (w) != std::string::npos; }

    // intensidade a partir de palavras perto do termo: "muito" / "bem" / "um pouco" / "levemente"
    inline float amountNear (const std::string& s, size_t pos)
    {
        const size_t a = pos > 22 ? pos - 22 : 0;
        const std::string win = s.substr (a, pos - a);
        if (has (win, "um pouco") || has (win, "pouquinho") || has (win, "leve") || has (win, "sutil") || has (win, "suave")) return 0.5f;
        if (has (win, "muito") || has (win, "bem ") || has (win, "bastante") || has (win, "super") || has (win, "extremamente") || has (win, "mega")) return 1.7f;
        return 1.0f;
    }
    inline bool negatedNear (const std::string& s, size_t pos)
    {
        const size_t a = pos > 12 ? pos - 12 : 0;
        const std::string win = s.substr (a, pos - a);
        return has (win, "sem ") || has (win, "menos") || has (win, "tira") || has (win, "nao ") || has (win, "zero");
    }
    // numero perto de uma palavra: "+3", "-2", "2,5", "dois", "meio" (procura depois e depois antes)
    inline bool numberNear (const std::string& s, size_t pos, size_t wordLen, float& out)
    {
        static const std::pair<const char*, float> words[] = {
            { " um ", 1 }, { " uma ", 1 }, { " dois ", 2 }, { " duas ", 2 }, { " tres ", 3 }, { " quatro ", 4 }, { " cinco ", 5 }, { " seis ", 6 },
            { " sete ", 7 }, { " oito ", 8 }, { " nove ", 9 }, { " dez ", 10 }, { " onze ", 11 }, { " doze ", 12 }, { " meio ", 0.5f } };
        auto scan = [&] (const std::string& w, bool fromEnd) -> bool
        {
            // digitos
            int best = -1; float val = 0;
            for (size_t i = 0; i < w.size(); ++i)
            {
                if (! std::isdigit ((unsigned char) w[i])) continue;
                size_t j = i; std::string num;
                while (j < w.size() && (std::isdigit ((unsigned char) w[j]) || ((w[j] == ',' || w[j] == '.') && j + 1 < w.size() && std::isdigit ((unsigned char) w[j + 1]))))
                    num += (w[j] == ',' ? '.' : w[j]), ++j;
                float v = std::strtof (num.c_str(), nullptr);
                size_t k = i; while (k > 0 && w[k - 1] == ' ') --k;
                if (k > 0 && w[k - 1] == '-') v = -v;
                if (best < 0 || fromEnd) { best = (int) i; val = v; }
                if (! fromEnd) break;
                i = j;
            }
            if (best >= 0) { out = val; return true; }
            for (auto& [t, v] : words)
                if (w.find (t) != std::string::npos) { out = v; return true; }
            return false;
        };
        const size_t a = pos + wordLen;
        const std::string after = " " + s.substr (std::min (a, s.size()), 12) + " ";
        if (scan (after, false)) return true;
        const size_t b = pos > 12 ? pos - 12 : 0;
        const std::string before = " " + s.substr (b, pos - b) + " ";
        return scan (before, true);
    }
    inline std::string fmtSt (float x)
    {
        char b[16];
        if (std::fabs (x) < 0.05f) return "0";
        if (std::fabs (x - std::round (x)) < 0.05f) std::snprintf (b, sizeof b, "%+d", (int) std::lround (x));
        else std::snprintf (b, sizeof b, "%+.1f", x);
        std::string r (b);
        for (auto& c : r) if (c == '.') c = ',';
        return r;
    }
    // procura qualquer termo; devolve posicao ou npos
    inline size_t findAny (const std::string& s, std::initializer_list<const char*> ws)
    {
        size_t best = std::string::npos;
        for (auto* w : ws) { const size_t p = s.find (w); if (p < best) best = p; }
        return best;
    }
}

inline const char* keyNamesPt[24] = {
    "Do maior", "Do# maior", "Re maior", "Re# maior", "Mi maior", "Fa maior", "Fa# maior", "Sol maior", "Sol# maior", "La maior", "La# maior", "Si maior",
    "Do menor", "Do# menor", "Re menor", "Re# menor", "Mi menor", "Fa menor", "Fa# menor", "Sol menor", "Sol# menor", "La menor", "La# menor", "Si menor"
};
inline const char* keyLetters[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };

// Interpreta o pedido e devolve as novas configuracoes a partir das atuais
inline VoiceCommandResult applyVoiceCommand (const std::string& textIn, VoiceSettings cur, Genre g, float curPitch = 0.0f, float curFormant = 0.0f)
{
    using namespace detail;
    VoiceCommandResult res;
    const std::string s = " " + normalizeText (textIn) + " ";
    auto& v = cur;
    auto note = [&] (const std::string& m) { res.changes.push_back (m); };

    // ---- estilos prontos (aplicados antes, os ajustes finos vem depois)
    if (has (s, "padrao") || has (s, "reset") || has (s, "do zero") || has (s, "limpa tudo")) { v = voiceDefaults (g); note ("voltei pro padrao"); }
    if ((has (s, "trap") || has (s, "rage")) && ! has (s, "plugg"))
    { v.tune = std::max (v.tune, 0.7f); v.tuneSpeed = std::max (v.tuneSpeed, 0.75f); v.presence = 3.0f; v.comp = 0.7f; v.sat = 0.25f; v.delay = std::max (v.delay, 0.18f); note ("estilo trap"); }
    if (has (s, "drill")) { v.comp = 0.75f; v.sat = 0.3f; v.presence = 3.0f; v.reverb = 0.08f; v.delay = 0.15f; note ("estilo drill"); }
    if (has (s, "boom bap") || has (s, "boombap") || has (s, "old school")) { v.tune = 0.0f; v.comp = 0.65f; v.sat = 0.3f; v.reverb = 0.08f; v.delay = 0.05f; v.air = 0.5f; note ("estilo boom bap"); }
    if (has (s, "r&b") || has (s, "rnb") || has (s, "melodic") || has (s, "melodico") || has (s, "romantic"))
    { v.tune = std::max (v.tune, 0.5f); v.tuneSpeed = 0.4f; v.reverb = 0.25f; v.room = 0.6f; v.width = 0.4f; v.air = 2.5f; note ("estilo melodico"); }
    if (has (s, "lofi") || has (s, "lo-fi") || has (s, "lo fi") || has (s, "vintage") || has (s, "fita") || has (s, "antig"))
    { v.lofi = 0.7f; v.air = -2.0f; v.sat = 0.35f; note ("lo-fi / vintage"); }
    if (has (s, "radio") || has (s, "telefone") || has (s, "megafone") || has (s, "walkie")) { v.telephone = 0.9f; note ("efeito de radio/telefone"); }
    if (has (s, " emo") || has (s, "rock") || has (s, "punk")) { v.sat = 0.45f; v.comp = 0.75f; v.width = 0.5f; note ("estilo rock/emo"); }
    if (has (s, "sussurr") || has (s, "intim")) { v.comp = 0.8f; v.air = 3.0f; v.reverb = 0.06f; v.deess = 0.7f; note ("voz intima/sussurrada"); }

    // ---- estilos de artista / cena (ver docs/PESQUISA.md, secao Voz)
    float P = curPitch, F = curFormant;
    bool pitchTouched = false;
    auto setPitch = [&] (float p, float f) { P = p; F = f; pitchTouched = true; };
    if (has (s, "plugg") || has (s, "plug rap") || has (s, "pluggnb"))
    {   // flutua sobre o beat: afinado, compressao leve (respira), plate 1,6 s com pre-delay, eco
        v.tune = std::max (v.tune, 0.75f); v.tuneSpeed = 0.7f; v.comp = 0.45f; v.presence = 2.5f; v.air = 2.5f; v.sat = 0.15f;
        v.reverb = 0.26f; v.room = 0.55f; v.delay = std::max (v.delay, 0.18f); v.width = std::max (v.width, 0.3f); v.mud = -3.0f;
        note ("estilo plugg/pluggnb");
    }
    if (has (s, "yurichan") || has (s, "yuri chan") || has (s, "yurichann"))
    {   // emo/plugg underground BR: afinado e arejado, compressao leve, grao paralelo,
        // plate longa com pre-delay, eco em colcheia, dobra; leve pitch pra cima com formante acompanhando um pouco
        v.hpf = 100.0f; v.mud = -3.0f; v.body = -0.5f; v.presence = 2.5f; v.air = 3.0f; v.deess = 0.6f;
        v.tune = 0.85f; v.tuneSpeed = 0.8f; v.comp = 0.45f; v.sat = 0.25f;
        v.reverb = 0.3f; v.room = 0.62f; v.delay = 0.2f; v.delayBeats = 0.5f; v.width = 0.35f; v.telephone = 0.0f; v.lofi = 0.0f;
        setPitch (2.0f, 1.0f);
        note ("estilo yurichan");
    }
    if (has (s, "hyperpop") || has (s, "nightcore") || has (s, "digicore") || has (s, "glitch"))
    {
        v.tune = 1.0f; v.tuneSpeed = 1.0f; v.sat = 0.35f; v.air = 3.5f; v.presence = 3.0f; v.width = 0.5f; v.comp = 0.7f;
        setPitch (4.0f, 3.0f);
        note ("hyperpop");
    }
    if (has (s, "esquilo") || has (s, "chipmunk") || has (s, "alvin") || has (s, "crianca") || has (s, "infantil"))
    { setPitch (7.0f, 7.0f); note ("voz de esquilo"); }
    if (has (s, "demonio") || has (s, "demon") || has (s, "monstro") || has (s, "do mal") || has (s, "possuid") || has (s, "diabo"))
    { setPitch (-7.0f, -5.0f); v.sat = std::max (v.sat, 0.4f); v.body += 1.0f; v.reverb = std::max (v.reverb, 0.2f); note ("voz de demonio"); }
    if (has (s, "slowed") || has (s, "slow ") || has (s, "desacelerad") || has (s, "chopped"))
    { setPitch (-3.0f, -3.0f); v.reverb = std::max (v.reverb, 0.3f); v.room = std::max (v.room, 0.7f); note ("slowed"); }

    // ---- pitch e formante pedidos direto
    {
        auto clampP = [] (float x) { return std::clamp (x, -12.0f, 12.0f); };
        const bool up = has (s, "sobe") || has (s, "subi") || has (s, "aument") || has (s, "acima") || has (s, "pra cima") || has (s, "mais agud");
        const bool down = has (s, "desce") || has (s, "desci") || has (s, "abaix") || has (s, "baixo") || has (s, "pra baixo") || has (s, "diminu") || has (s, "mais grave");
        const float dir = up && ! down ? 1.0f : (down && ! up ? -1.0f : 0.0f);

        if (has (s, "sem pitch") || has (s, "pitch normal") || has (s, "pitch original") || has (s, "voz original") || has (s, "tira o pitch")
            || has (s, "zera o pitch") || has (s, "sem formante"))
        { setPitch (0.0f, 0.0f); note ("pitch e formante no original"); }
        else
        {
            float num = 0;
            const size_t pp = findAny (s, { "pitch", "semiton", "oitava" });
            const size_t pt = findAny (s, { " tons ", " tom " });
            if (pp != std::string::npos)
            {
                const bool oct = s.compare (pp, 6, "oitava") == 0;
                const size_t wl = oct ? 6 : (s.compare (pp, 5, "pitch") == 0 ? 5 : 7);
                const float unit = oct ? 12.0f : 1.0f;
                if (numberNear (s, pp, wl, num))
                {
                    if (oct && std::fabs (num) < 0.01f) num = 1.0f;
                    if (dir != 0.0f) P = clampP (P + dir * std::fabs (num) * unit);
                    else P = clampP (num * unit);
                    pitchTouched = true;
                }
                else if (oct && dir != 0.0f) { P = clampP (dir * 12.0f); pitchTouched = true; }
                else if (dir != 0.0f) { P = clampP (P + dir * 2.0f * amountNear (s, pp)); pitchTouched = true; }
                if (pitchTouched) note ("pitch " + fmtSt (P));
            }
            else if (pt != std::string::npos && dir != 0.0f)
            {   // "sobe um tom" = 2 semitons; "desce meio tom" = 1
                const bool meio = has (s, "meio tom");
                float n = meio ? 0.5f : 1.0f;
                if (! meio) numberNear (s, pt, 5, n);
                P = clampP (P + dir * 2.0f * std::fabs (n));
                pitchTouched = true;
                note (std::string (dir > 0 ? "subi " : "desci ") + (meio ? "meio tom" : std::to_string ((int) std::fabs (n)) + (std::fabs (n) > 1 ? " tons" : " tom")));
            }
            else
            {
                const size_t pa = findAny (s, { "aguda", "agudo", "aguda" });
                const size_t pg = findAny (s, { "grossa", "grosso", "gigante", "voz de homem grande" });
                if (pa != std::string::npos)
                {
                    float k = amountNear (s, pa); if (negatedNear (s, pa)) k = -k;
                    P = clampP (P + 2.0f * k); F = std::clamp (F + 0.5f * k, -12.0f, 12.0f); pitchTouched = true; note (k > 0 ? "voz mais aguda (pitch)" : "menos aguda (pitch)");
                }
                else if (pg != std::string::npos)
                {
                    float k = amountNear (s, pg); if (negatedNear (s, pg)) k = -k;
                    P = clampP (P - 2.0f * k); F = std::clamp (F - 1.5f * k, -12.0f, 12.0f); pitchTouched = true; note (k > 0 ? "voz mais grossa (pitch e formante)" : "menos grossa");
                }
            }

            const size_t pf = findAny (s, { "formant", "timbre" });
            if (pf != std::string::npos)
            {
                float fn = 0;
                const bool fine = has (s, "fin") || has (s, "menor") || has (s, "feminin") || has (s, "jovem");
                const bool thick = has (s, "gross") || has (s, "maior") || has (s, "masculin") || has (s, "grave");
                const float fdir = up || fine ? 1.0f : (down || thick ? -1.0f : 0.0f);
                if (numberNear (s, pf, 7, fn)) { F = std::clamp (fdir != 0.0f && (up || down) ? F + fdir * std::fabs (fn) : fn, -12.0f, 12.0f); pitchTouched = true; }
                else if (fdir != 0.0f) { F = std::clamp (F + 2.0f * fdir * amountNear (s, pf), -12.0f, 12.0f); pitchTouched = true; }
                if (pitchTouched) note ("formante " + fmtSt (F));
            }
        }
    }
    if (pitchTouched)
    {
        res.pitch = std::round (P * 10.0f) / 10.0f; res.formant = std::round (F * 10.0f) / 10.0f;
        bool said = false; for (auto& c : res.changes) said = said || c.rfind ("pitch", 0) == 0 || c.rfind ("formante", 0) == 0;
        if (! said) note ("pitch " + fmtSt (res.pitch) + " / formante " + fmtSt (res.formant));
    }

    // ---- afinacao
    {
        size_t p = findAny (s, { "autotune", "auto-tune", "auto tune", "afinad", "afinacao", "afina", "tune" });
        if (p != std::string::npos)
        {
            if (negatedNear (s, p) || has (s, "sem autotune") || has (s, "sem afina")) { v.tune = 0.0f; note ("sem afinacao"); }
            else
            {
                const float k = amountNear (s, p);
                v.tune = std::min (1.0f, 0.6f * k + 0.2f);
                if (has (s, "robot") || has (s, "t-pain") || has (s, "tpain") || has (s, "forte") || has (s, "pesad") || k > 1.2f) v.tuneSpeed = 1.0f;
                else if (has (s, "natural") || has (s, "sutil") || has (s, "leve") || k < 0.8f) v.tuneSpeed = 0.25f;
                note (v.tuneSpeed >= 0.9f ? "autotune forte (robotico)" : (v.tuneSpeed < 0.4f ? "afinacao natural" : "autotune"));
            }
        }
    }

    // ---- tom e escala ("em do menor", "tom de la maior", "C#m")
    {
        // nomes do tom: solfejo em portugues ou letra com "m"/"#" (letras soltas como " a " e " e " sao artigos/conjuncoes)
        struct KN { const char* txt; int pc; bool minor; };
        static const KN names[] = {
            { "do#", 1, false }, { "do sustenido", 1, false }, { "re#", 3, false }, { "re sustenido", 3, false }, { "fa#", 6, false }, { "fa sustenido", 6, false },
            { "sol#", 8, false }, { "sol sustenido", 8, false }, { "la#", 10, false }, { "la sustenido", 10, false },
            { " do ", 0, false }, { " re ", 2, false }, { " mi ", 4, false }, { " fa ", 5, false }, { " sol ", 7, false }, { " la ", 9, false }, { " si ", 11, false },
            { " c#m ", 1, true }, { " d#m ", 3, true }, { " f#m ", 6, true }, { " g#m ", 8, true }, { " a#m ", 10, true },
            { " cm ", 0, true }, { " dm ", 2, true }, { " fm ", 5, true }, { " gm ", 7, true }, { " am ", 9, true }, { " bm ", 11, true },
            { " c# ", 1, false }, { " d# ", 3, false }, { " f# ", 6, false }, { " g# ", 8, false }, { " a# ", 10, false },
        };
        // so procura o nome do tom perto de uma palavra de contexto (evita "voz do beat", "maior brilho")
        const size_t tp = findAny (s, { " tom ", " escala", " em do", " em re", " em mi", " em fa", " em sol", " em la", " em si", " maior", " menor", " minor", " major" });
        if (has (s, "tom automatico") || has (s, "detecta o tom") || has (s, "tom auto")) { res.keyIndex = 0; note ("tom automatico"); }
        else if (tp != std::string::npos)
        {
            const size_t a = tp > 14 ? tp - 14 : 0;
            const std::string win = " " + s.substr (a, std::min (s.size() - a, (size_t) 34)) + " ";
            int pc = -1; bool minor = false;
            for (const auto& kn : names)
                if (win.find (kn.txt) != std::string::npos) { pc = kn.pc; minor = kn.minor; break; }
            if (pc >= 0)
            {
                if (has (win, "menor") || has (win, "minor")) minor = true;
                if (has (win, "maior") || has (win, "major")) minor = false;
                res.keyIndex = 1 + pc + (minor ? 12 : 0);
                note (std::string ("tom ") + keyNamesPt[res.keyIndex - 1]);
            }
        }
    }

    // ---- regras de timbre (cada uma com sinonimos, intensidade e negacao)
    struct Rule { std::initializer_list<const char*> words; void (*fn)(VoiceSettings&, float); const char* label; };
    static const Rule rules[] = {
        { { "brilh", "clara", "claro", "cristalin" },            [] (VoiceSettings& x, float k) { x.air += 2.0f * k; x.presence += 1.0f * k; }, "mais brilho" },
        { { "abafad", "escura", "escuro", "quente" },                    [] (VoiceSettings& x, float k) { x.air -= 2.5f * k; x.presence -= 1.0f * k; x.body += 1.0f * k; }, "mais escura/quente" },
        { { "grave", "encorpad", "gorda", "cheia", "pesada" },           [] (VoiceSettings& x, float k) { x.body += 2.5f * k; x.hpf = std::max (60.0f, x.hpf - 20.0f * k); }, "mais corpo" },
        { { "fina", "magra", "fininha" },                                   [] (VoiceSettings& x, float k) { x.body -= 2.5f * k; x.hpf += 40.0f * k; }, "mais fina" },
        { { "na frente", "pra frente", "na cara", "presente", "destaque", "aparecer", "sobressair", "cortar a mix" },
                                                                         [] (VoiceSettings& x, float k) { x.presence += 1.5f * k; x.comp += 0.15f * k; x.levelDb += 1.5f * k; }, "mais na frente" },
        { { "pra tras", "atras", "dentro do beat", "colada", "cole na", "cole no", "colar", "misturada", "encaixad" },
                                                                         [] (VoiceSettings& x, float k) { x.levelDb -= 1.0f * k; x.reverb += 0.06f * k; x.delay += 0.06f * k; x.sat += 0.1f * k; }, "mais colada no beat" },
        { { "comprimid", "consistente", "estavel", "uniforme", "controlad" }, [] (VoiceSettings& x, float k) { x.comp += 0.25f * k; }, "mais compressao" },
        { { "natural", "dinamic", "solta", "crua", "limpa" },            [] (VoiceSettings& x, float k) { x.comp -= 0.2f * k; x.sat -= 0.1f * k; }, "mais natural" },
        { { "distorc", "suja", "sujeira", "saturad", "agressiv", "raivos", "rasgad" }, [] (VoiceSettings& x, float k) { x.sat += 0.3f * k; x.comp += 0.1f * k; }, "mais saturacao" },
        { { "chiado", "sibil", "ssss", "estala", "esses" },            [] (VoiceSettings& x, float k) { x.deess += 0.3f * k; }, "menos sibilancia" },
        { { "larga", "aberta", "dobrad", "double", "dobra", "coro", "stereo", "estereo" }, [] (VoiceSettings& x, float k) { x.width += 0.4f * k; }, "mais aberta/dobrada" },
        { { " eco", "delay" },                                            [] (VoiceSettings& x, float k) { x.delay += 0.2f * k; }, "eco" },
        { { "reverb", "reverber", "espaco", "ambiente", "sala", "salao", "igreja", "catedral", "caverna", "hall", "molhada" },
                                                                         [] (VoiceSettings& x, float k) { x.reverb += 0.15f * k; }, "reverb" },
        { { "seca", "sem reverb", "sem efeito", "na lata" },             [] (VoiceSettings& x, float) { x.reverb = 0.0f; x.delay = 0.0f; }, "voz seca" },
        { { "mais alta", "mais alto", "mais volume", "aumenta a voz" },  [] (VoiceSettings& x, float k) { x.levelDb += 2.0f * k; }, "mais volume" },
        { { "mais baixa", "mais baixo", "menos volume", "abaixa a voz" },[] (VoiceSettings& x, float k) { x.levelDb -= 2.0f * k; }, "menos volume" },
    };
    // nos pedidos de pitch, "grave"/"fina" falam da nota, nao do EQ
    std::string sr = s;
    if (has (s, "pitch") || has (s, "semiton") || has (s, " tom ") || has (s, "formant") || has (s, "timbre"))
        for (const char* w : { "mais grave", "grave", "fina", "fino" })
            for (size_t q = sr.find (w); q != std::string::npos; q = sr.find (w, q + 1)) sr.replace (q, std::strlen (w), std::string (std::strlen (w), '_'));
    for (const auto& r : rules)
    {
        size_t p = std::string::npos;
        for (auto* w : r.words) { const size_t q = sr.find (w); if (q < p) p = q; }
        if (p == std::string::npos) continue;
        float k = amountNear (s, p);
        if (negatedNear (s, p)) k = -k;
        // "voz seca", "sem reverb" ja sao absolutos
        r.fn (v, k);
        note (k < 0 ? std::string ("menos: ") + r.label : std::string (k > 1.2f ? "bem " : "") + r.label);
    }

    // tamanho do reverb / tempo do eco
    if (has (s, "igreja") || has (s, "catedral") || has (s, "caverna") || has (s, "hall") || has (s, "gigante") || has (s, "enorme")) { v.room = 0.92f; v.reverb = std::max (v.reverb, 0.3f); }
    else if (has (s, "sala") || has (s, "quarto") || has (s, "pequen") || has (s, "curto")) v.room = 0.3f;
    else if (has (s, "longo") || has (s, "grande")) v.room = 0.75f;
    if (has (s, "colcheia")) v.delayBeats = 0.5f;
    if (has (s, "seminima") || has (s, "lento")) v.delayBeats = 1.0f;
    if (has (s, "slap") || has (s, "curtinho")) { v.delayBeats = 0.25f; v.delay = std::max (v.delay, 0.15f); }

    // limites
    v.hpf = std::clamp (v.hpf, 40.0f, 600.0f);
    v.body = std::clamp (v.body, -6.0f, 6.0f);
    v.mud = std::clamp (v.mud, -6.0f, 2.0f);
    v.presence = std::clamp (v.presence, -4.0f, 7.0f);
    v.air = std::clamp (v.air, -6.0f, 7.0f);
    for (float* x : { &v.deess, &v.comp, &v.sat, &v.width, &v.delay, &v.reverb, &v.room, &v.tune, &v.tuneSpeed, &v.telephone, &v.lofi })
        *x = std::clamp (*x, 0.0f, 1.0f);
    v.levelDb = std::clamp (v.levelDb, -8.0f, 8.0f);

    res.settings = v;
    return res;
}

// ------------------------------------------------------------------ deteccao de tom (Krumhansl-Schmuckler)
inline int detectKey (const std::array<double, 12>& chroma)
{
    static const double major[12] = { 6.35, 2.23, 3.48, 2.33, 4.38, 4.09, 2.52, 5.19, 2.39, 3.66, 2.29, 2.88 };
    static const double minor[12] = { 6.33, 2.68, 3.52, 5.38, 2.60, 3.53, 2.54, 4.75, 3.98, 2.69, 3.34, 3.17 };
    double total = 0; for (double c : chroma) total += c;
    if (total <= 0) return 0;
    auto corr = [&] (const double* prof, int tonic)
    {
        double mx = 0, mp = 0;
        for (int i = 0; i < 12; ++i) { mx += chroma[(size_t) i]; mp += prof[i]; }
        mx /= 12; mp /= 12;
        double num = 0, dx = 0, dp = 0;
        for (int i = 0; i < 12; ++i)
        {
            const double x = chroma[(size_t) ((i + tonic) % 12)] - mx, p = prof[i] - mp;
            num += x * p; dx += x * x; dp += p * p;
        }
        return num / std::sqrt (dx * dp + 1e-30);
    };
    int best = 0; double bc = -2;
    for (int t = 0; t < 12; ++t)
    {
        const double a = corr (major, t), b = corr (minor, t);
        if (a > bc) { bc = a; best = 1 + t; }
        if (b > bc) { bc = b; best = 13 + t; }
    }
    return best;   // 1..24
}

} // namespace amu
