#pragma once
// Perfis de genero e de funcao (role) usados pela mixagem automatica.
// Os numeros vem da pesquisa em docs/PESQUISA.md. Valores marcados "estimativa"
// nao tinham referencia publicada e foram definidos por analogia com generos proximos.

#include <array>
#include <cmath>
#include <cstring>
#include <cctype>
#include <string>

namespace amu
{

enum class Role : int
{
    Auto = 0, Kick, Sub808, Bass, Snare, Hats, Perc, Vocal, BackVox,
    Lead, Keys, Guitar, Pad, FX, Other, Count
};

inline const char* roleNames[] = {
    "Auto", "Kick", "808 / Sub", "Bass", "Snare / Clap", "Hats / Cymbals", "Perc",
    "Vocal", "Backing Vox", "Lead / Synth", "Keys", "Guitar", "Pad / Strings", "FX", "Outros"
};

struct RoleProfile
{
    float relLevelDb;   // nivel relativo ao kick (loudness ativa, LUFS)
    float hpfHz;        // filtro passa-alta (0 = desligado)
    float highShelfDb;  // brilho em 6 kHz
    float compRatio;    // 1 = sem compressao
    float compAttackMs;
    float compReleaseMs;
    bool  monoLow;      // grave em mono abaixo do corte do genero
    bool  duckByKick;   // sidechain da banda grave pelo kick
    bool  dipForVocal;  // abre espaco em 1.5-5 kHz quando o vocal canta
    bool  publishKick;  // esta instancia e fonte do sidechain
    bool  publishVocal;
};

// indice = Role
inline const RoleProfile roleProfiles[(int) Role::Count] = {
    /* Auto  */ { -6.0f,  60.0f, 0.0f, 2.0f, 10.0f, 120.0f, false, false, false, false, false },
    /* Kick  */ {  0.0f,  30.0f, 0.0f, 4.0f, 10.0f,  80.0f, true,  false, false, true,  false },
    /* 808   */ { -1.0f,  28.0f, 0.0f, 3.0f, 15.0f, 120.0f, true,  true,  false, false, false },
    /* Bass  */ { -3.0f,  30.0f, 0.0f, 4.0f, 10.0f, 120.0f, true,  true,  false, false, false },
    /* Snare */ { -2.0f, 100.0f, 0.5f, 4.0f,  5.0f, 100.0f, false, false, false, false, false },
    /* Hats  */ {-10.0f, 300.0f, 0.0f, 2.0f,  2.0f,  60.0f, false, false, false, false, false },
    /* Perc  */ { -9.0f, 150.0f, 0.0f, 3.0f,  5.0f,  80.0f, false, false, false, false, false },
    /* Vocal */ { -1.0f,  90.0f, 1.5f, 3.0f,  5.0f,  80.0f, false, false, false, false, true  },
    /* BVox  */ { -7.0f, 150.0f, 1.0f, 3.0f,  5.0f,  80.0f, false, false, true,  false, false },
    /* Lead  */ { -5.0f, 120.0f, 0.0f, 2.5f, 10.0f, 120.0f, false, false, true,  false, false },
    /* Keys  */ { -7.0f, 100.0f, 0.0f, 2.0f, 15.0f, 150.0f, false, false, true,  false, false },
    /* Gtr   */ { -7.0f,  90.0f, 0.0f, 3.0f, 10.0f, 120.0f, false, false, true,  false, false },
    /* Pad   */ { -9.0f, 180.0f, 0.0f, 2.0f, 30.0f, 250.0f, false, false, true,  false, false },
    /* FX    */ {-10.0f, 150.0f, 0.0f, 1.0f, 10.0f, 100.0f, false, false, false, false, false },
    /* Other */ { -6.0f,  60.0f, 0.0f, 2.0f, 10.0f, 120.0f, false, false, false, false, false },
};

enum class Genre : int
{
    FollowMaster = 0, Techno, HardTechno, House, DnB, Dubstep, Trap, Phonk, FunkBR, LoFi, Streaming, TrapExp, Count
};

inline const char* genreNames[] = {
    "Seguir Master", "Techno", "Hard Techno", "House / Tech House", "Drum & Bass",
    "Dubstep / Bass", "Trap / Drill", "Phonk", "Funk BR", "Boom Bap / Lo-fi", "Streaming (-14)", "Rap / Trap Experimental"
};

struct GenreProfile
{
    float targetLufs;      // loudness integrada alvo do master
    float ceilingDbtp;     // teto do limiter
    float monoBelowHz;     // grave em mono abaixo disso
    float duckDepthDb;     // sidechain kick -> grave
    float clipAmount;      // 0..1 quanto o clipper trabalha antes do limiter
    float tiltTarget;      // inclinacao espectral alvo (dB/oitava, 100 Hz-10 kHz) na convencao FFT/por Hz;
                           // a medida do plugin e por bandas de 1/6 de oitava (ruido rosa = 0), entao compara com tiltTarget + 3
    float lowpassHz;       // 0 = sem passa-baixa no master (lo-fi usa)
    // ajustes de nivel por funcao em relacao ao padrao
    float kickAdj, subAdj, vocalAdj, percAdj, melodicAdj;
};

// indice = Genre (0 = FollowMaster usa o perfil Techno so como fallback)
inline const GenreProfile genreProfiles[(int) Genre::Count] = {
    /* Follow     */ {  -8.6f, -1.0f, 120.0f, 6.0f, 0.4f, -4.0f,     0.0f,  0, 0,  -3, 2, 0 },
    /* Techno     */ {  -8.6f, -1.0f, 120.0f, 6.0f, 0.4f, -4.0f,     0.0f,  0, 0,  -3, 2, 0 },
    /* HardTechno */ {  -7.3f, -1.0f, 120.0f, 6.0f, 0.7f, -3.8f,     0.0f,  1, 0,  -3, 1, -1 },
    /* House      */ {  -9.0f, -1.0f, 120.0f, 5.0f, 0.3f, -4.2f,     0.0f,  0, 0,  -1, 1, 0 },
    /* DnB        */ {  -6.5f, -1.0f, 120.0f, 4.0f, 0.8f, -3.8f,     0.0f,  0, 1,  -2, 0, 0 },
    /* Dubstep    */ {  -6.0f, -1.0f, 120.0f, 4.0f, 0.8f, -3.5f,     0.0f,  0, 1,  -2, 0, 0 },
    /* Trap       */ {  -9.2f, -1.0f, 100.0f, 2.0f, 0.5f, -4.3f,     0.0f,  0, 1,   0, 0, 0 },
    /* Phonk      */ {  -7.5f, -1.0f, 100.0f, 3.0f, 0.8f, -4.0f,     0.0f,  0, 1,  -1, 1, 0 },   // estimativa
    /* FunkBR     */ {  -7.0f, -1.0f, 100.0f, 3.0f, 0.8f, -4.0f,     0.0f,  0, 1,   0, 1, -1 },  // estimativa
    /* LoFi       */ { -11.0f, -1.0f, 120.0f, 2.0f, 0.1f, -5.0f, 14000.0f, -2, -1, -1, -2, 3 },  // estimativa
    /* Streaming  */ { -14.0f, -1.0f, 120.0f, 4.0f, 0.1f, -4.3f,     0.0f,  0, 0,   0, 0, 0 },
    /* TrapExp    */ {  -8.0f, -1.0f,  90.0f, 2.0f, 0.6f, -4.2f,     0.0f,  0, 1.5f, 0, 0, -1 },  // estimativa (trap: -10.3 a -6.7)
};

// generos de rap/trap: voz na frente, 808 com harmonicos, slapback na voz
// converte o alvo para a mesma escala da medida (bandas de largura proporcional)
inline float tiltTargetBands (const GenreProfile& g) { return g.tiltTarget + 3.0f; }

inline bool isRapGenre (Genre g) { return g == Genre::Trap || g == Genre::Phonk || g == Genre::FunkBR || g == Genre::TrapExp; }

// Curva-alvo do espectro da mix (bandas de 1/6 de oitava, ruido rosa = 0), relativa.
// Aproximacao: inclinacao do genero + realce de sub nos generos de grave + leve vale na "lama".
inline float targetCurveDb (Genre g, float f)
{
    const auto& gp = genreProfiles[(int) g];
    const float oct = std::log2 (f / 1000.0f);
    float t = tiltTargetBands (gp) * oct;
    auto below = [f] (float fc, float width) { const float x = std::log2 (fc / f) / width; return x <= -0.5f ? 0.0f : (x >= 0.5f ? 1.0f : x + 0.5f); };
    auto above = [f] (float fc, float width) { const float x = std::log2 (f / fc) / width; return x <= -0.5f ? 0.0f : (x >= 0.5f ? 1.0f : x + 0.5f); };
    if (isRapGenre (g))                                         t += 3.0f * below (75.0f, 1.0f);   // 808 na frente
    else if (g == Genre::LoFi)                                  t += 1.0f * below (90.0f, 1.0f) - 3.0f * above (7000.0f, 1.0f);
    else if (g != Genre::Streaming)                             t += 2.0f * below (90.0f, 1.0f);   // kick/baixo de club
    const float mud = std::log2 (f / 320.0f);
    t -= 1.0f * std::exp (-mud * mud * 4.0f);                   // vale leve em ~320 Hz
    if (isRapGenre (g)) { const float pr = std::log2 (f / 3000.0f); t += 0.8f * std::exp (-pr * pr * 3.0f); }   // presenca da voz
    return t;
}

// centros do EQ de referencia do master
inline constexpr float masterEqFreqs[9] = { 40.0f, 80.0f, 160.0f, 315.0f, 630.0f, 1250.0f, 2500.0f, 5000.0f, 10000.0f };

// ---------------------------------------------------------- deteccao pelo nome
inline Role roleFromName (const std::string& nameIn)
{
    std::string n;
    for (char c : nameIn)
        n += (char) std::tolower ((unsigned char) c);

    // tokens alfanumericos
    std::array<std::string, 16> toks {};
    int nt = 0;
    std::string cur;
    for (size_t i = 0; i <= n.size(); ++i)
    {
        char c = i < n.size() ? n[i] : ' ';
        if (std::isalnum ((unsigned char) c)) cur += c;
        else if (! cur.empty()) { if (nt < 16) toks[(size_t) nt++] = cur; cur.clear(); }
    }

    auto has = [&] (const char* kw)
    {
        for (int i = 0; i < nt; ++i)
            if (toks[(size_t) i] == kw) return true;
        return std::strlen (kw) >= 4 && n.find (kw) != std::string::npos;
    };

    struct Entry { Role r; const char* kws[12]; };
    static const Entry table[] = {
        { Role::Kick,    { "kick", "kik", "bumbo", "bombo", "bd", nullptr } },
        { Role::Sub808,  { "808", "sub", "subbass", "grave", nullptr } },
        { Role::Bass,    { "bass", "baixo", "bassline", nullptr } },
        { Role::Snare,   { "snare", "caixa", "clap", "rim", "sd", nullptr } },
        { Role::Hats,    { "hat", "hats", "hihat", "hh", "chimbal", "ride", "cymbal", "prato", "crash", "oh", "ch", nullptr } },
        { Role::Perc,    { "perc", "percs", "shaker", "tom", "toms", "conga", "bongo", "tamb", "cowbell", "tamborzao", nullptr } },
        { Role::BackVox, { "backing", "bv", "bvs", "coro", "choir", "adlib", "adlibs", "harmony", "dobra", "double", nullptr } },
        { Role::Vocal,   { "vocal", "vocals", "vox", "voz", "voice", "acapella", "rap", "mc", "verse", "hook", nullptr } },
        { Role::Lead,    { "lead", "synth", "pluck", "arp", "melody", "melodia", "bell", nullptr } },
        { Role::Keys,    { "piano", "keys", "rhodes", "epiano", "organ", "orgao", nullptr } },
        { Role::Guitar,  { "guitar", "guitarra", "gtr", "violao", "acoustic", nullptr } },
        { Role::Pad,     { "pad", "pads", "strings", "cordas", "atmos", "ambience", "texture", nullptr } },
        { Role::FX,      { "fx", "sfx", "riser", "impact", "sweep", "noise", "uplifter", "transition", nullptr } },
    };

    for (const auto& e : table)
        for (int k = 0; k < 12 && e.kws[k] != nullptr; ++k)
            if (has (e.kws[k]))
                return e.r;

    return Role::Auto;
}

} // namespace amu
