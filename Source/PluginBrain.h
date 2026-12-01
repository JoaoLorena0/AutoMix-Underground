#pragma once
// "Cerebro" do AutoMix: decide quais plugins do usuario usar em cada canal e como ajustar.
// Tudo offline, por regras (instrumento + genero + o que a analise mediu).
//
// Cada plugin conhecido tem uma "receita": como achar o arquivo e quais parametros mexer.
// Os parametros sao achados por SINONIMOS do nome (cada fabricante chama de um jeito) e o
// valor e escrito procurando o valor normalizado cujo texto exibido bate com o numero
// desejado (ex.: "-18 dB", "30 %", "10 ms"). Se a receita nao achar os parametros
// obrigatorios, o plugin nao e usado.

#include <juce_audio_processors/juce_audio_processors.h>
#include "Profiles.h"
#include "VoiceBrain.h"
#include <string>
#include <vector>

namespace amu
{

// O que a analise mediu e importa para escolher a cadeia
struct Analysis
{
    float lufs = -150, crest = 0, dynFrac = 0, tilt = 0;
    float highFrac = 0;     // fracao da energia acima de 8 kHz
    float corr = 1;         // correlacao L/R (1 = mono)
    float noiseFloorDb = -120; // nivel das partes mais baixas (percentil 5)
    bool valid = false;
};

// Funcoes abstratas que a cadeia pode precisar
enum class Fn { Punch, Comp, Air, Saturate, Clip, Width, Denoise, Tame, Tune };

inline const char* fnName (Fn f)
{
    switch (f)
    {
        case Fn::Punch:    return "punch";
        case Fn::Comp:     return "compressao";
        case Fn::Air:      return "brilho";
        case Fn::Saturate: return "saturacao";
        case Fn::Clip:     return "clipper";
        case Fn::Width:    return "abertura";
        case Fn::Denoise:  return "limpeza de ruido";
        case Fn::Tame:     return "EQ inteligente";
        case Fn::Tune:     return "afinacao";
    }
    return "?";
}

struct Need { Fn fn; float amount; };    // amount 0..1

// quanto o "EQ inteligente" (estilo soothe) trabalha em cada instrumento (0 = desligado)
inline float tameDepthFor (Role r, Genre g)
{
    float d = 0.0f;
    switch (r)
    {
        case Role::Vocal:   d = 0.8f; break;
        case Role::BackVox: d = 0.7f; break;
        case Role::Hats:    d = 0.6f; break;
        case Role::Lead: case Role::Guitar: d = 0.5f; break;
        case Role::Keys: case Role::Pad: case Role::Other: case Role::Auto: d = 0.4f; break;
        case Role::Snare: case Role::Perc: case Role::FX: d = 0.3f; break;
        case Role::Kick:    d = 0.15f; break;
        case Role::Sub808: case Role::Bass: case Role::Count: d = 0.0f; break;
    }
    if (g == Genre::LoFi) d *= 0.5f;     // lo-fi vive de sujeira
    return d;
}
inline void tameRangeFor (Role r, float& lo, float& hi)
{
    lo = 200.0f; hi = 12000.0f;
    if (r == Role::Hats) { lo = 2000.0f; hi = 16000.0f; }
    if (r == Role::Vocal || r == Role::BackVox) { lo = 250.0f; hi = 12000.0f; }
}

// ------------------------------------------------------------------ regras
inline std::vector<Need> decideChain (Role r, Genre g, const Analysis& a, float tameDepth = 0.0f)
{
    std::vector<Need> out;
    if (! a.valid) return out;
    if (tameDepth > 0.0f) out.push_back ({ Fn::Tame, tameDepth });   // soothe2 se existir (senao o interno faz)

    const bool hard   = (g == Genre::HardTechno || g == Genre::DnB || g == Genre::Dubstep || g == Genre::Phonk || g == Genre::FunkBR);
    const bool urban  = isRapGenre (g);
    const bool lofi   = (g == Genre::LoFi);
    const bool dull   = a.highFrac < 0.02f;          // pouca energia acima de 8 kHz
    const bool narrow = a.corr > 0.92f;              // quase mono
    const bool noisy  = a.noiseFloorDb > -58.0f;     // chiado nas partes baixas

    switch (r)
    {
        case Role::Kick:
            // kick com pouco ataque (crest baixo) ou genero de pancada pede punch
            if (a.crest < 11.0f || hard || urban) out.push_back ({ Fn::Punch, a.crest < 9.0f ? 0.8f : 0.5f });
            if (hard) out.push_back ({ Fn::Clip, 0.4f });
            break;
        case Role::Snare:
            out.push_back ({ Fn::Punch, 0.5f });
            if (lofi) out.push_back ({ Fn::Saturate, 0.3f });
            break;
        case Role::Sub808:
            // no rap/trap os harmonicos do 808 sao gerados pelo proprio AutoMix (multibanda, sub limpo);
            // distorcer o canal inteiro com um plugin comum estragaria o grave
            if (! isRapGenre (g) && hard) out.push_back ({ Fn::Saturate, 0.45f });
            out.push_back ({ Fn::Clip, isRapGenre (g) ? 0.45f : 0.3f });
            break;
        case Role::Bass:
            out.push_back ({ Fn::Saturate, hard ? 0.5f : 0.25f });
            break;
        case Role::Vocal:
            if (noisy) out.push_back ({ Fn::Denoise, 0.5f });
            out.push_back ({ Fn::Comp, 0.6f });          // compressao em serie com a interna
            if (dull && ! lofi) out.push_back ({ Fn::Air, 0.6f });
            break;
        case Role::BackVox:
            if (noisy) out.push_back ({ Fn::Denoise, 0.4f });
            if (narrow) out.push_back ({ Fn::Width, 0.6f });
            if (dull && ! lofi) out.push_back ({ Fn::Air, 0.4f });
            break;
        case Role::Hats:
            if (dull && ! lofi) out.push_back ({ Fn::Air, 0.4f });
            break;
        case Role::Perc:
            out.push_back ({ Fn::Punch, 0.35f });
            break;
        case Role::Lead:
            if (narrow && ! lofi) out.push_back ({ Fn::Width, 0.5f });
            if (g == Genre::Phonk) out.push_back ({ Fn::Saturate, 0.35f });
            break;
        case Role::Pad:
            if (narrow) out.push_back ({ Fn::Width, 0.7f });
            break;
        case Role::Keys: case Role::Guitar:
            out.push_back ({ Fn::Comp, 0.4f });
            if (narrow && r == Role::Guitar) out.push_back ({ Fn::Width, 0.4f });
            break;
        case Role::FX: case Role::Other: case Role::Auto: case Role::Count:
            break;
    }
    return out;
}

// tiltTarget na mesma escala da medida (bandas de 1/6 de oitava)
inline std::vector<Need> decideMaster (Genre g, const Analysis& a, float tiltTarget)
{
    std::vector<Need> out;
    if (! a.valid || g == Genre::LoFi) return out;
    // so poe ar se o master estiver bem mais escuro que o alvo do genero
    // (fracao de agudos nao serve: com 808 pesado o grave domina a conta)
    if (a.tilt < tiltTarget - 1.5f) out.push_back ({ Fn::Air, juce::jlimit (0.2f, 0.6f, (tiltTarget - a.tilt - 1.5f) * 0.3f + 0.2f) });
    return out;
}

// modo VOZ: o que vai antes da cadeia interna (limpeza, afinacao, EQ inteligente)
inline std::vector<Need> decideVoice (const Analysis& a, const VoiceSettings& v, float tameDepth)
{
    std::vector<Need> out;
    if (a.valid && a.noiseFloorDb > -58.0f) out.push_back ({ Fn::Denoise, 0.5f });
    if (v.tune > 0.0f) out.push_back ({ Fn::Tune, v.tune });
    if (tameDepth > 0.0f) out.push_back ({ Fn::Tame, tameDepth });
    return out;
}

// ------------------------------------------------------------------ receitas
// Um ajuste de parametro: sinonimos do nome + valores para cada unidade que o plugin pode exibir.
struct ParamTarget
{
    std::vector<std::string> names;      // sinonimos (minusculo, busca por "contem")
    std::vector<std::string> avoid;      // nomes que NAO podem casar (ex.: "attack" de compressor)
    float db = NAN, pct = NAN, ms = NAN, ratio = NAN, norm = NAN;   // usa o que bater com a unidade
    bool required = true;
    std::vector<std::string> texts {};   // para parametros de escolha (ex.: tom "C#", escala "Minor")
};

struct Recipe
{
    Fn fn;
    std::string label;                    // nome amigavel
    std::vector<std::string> fileHints;   // pedacos do nome do arquivo .vst3
    int priority;                         // maior = preferido
    std::vector<ParamTarget> params;
};

// amount (0..1) escala os valores "de efeito" (o chamador aplica via lambda abaixo)
inline std::vector<Recipe> recipeBook (float amt, float thrDb, int keyIndex = 0, float tuneSpeed = 0.5f)
{
    auto lerp = [amt] (float a, float b) { return a + (b - a) * amt; };
    std::vector<Recipe> book;

    // PUNCH
    book.push_back ({ Fn::Punch, "Puncher2 Lite", { "puncher2lite", "puncher 2 lite", "puncher2" }, 10, {
        { { "punch", "amount", "intensity" }, {}, NAN, lerp (20, 70), NAN, NAN, lerp (0.2f, 0.7f), true },
    } });
    book.push_back ({ Fn::Punch, "kHs Transient Shaper", { "khs transient shaper" }, 5, {
        { { "attack" }, {}, NAN, lerp (10, 50), NAN, NAN, lerp (0.55f, 0.75f), true },
        { { "sustain" }, {}, NAN, lerp (0, -20), NAN, NAN, lerp (0.5f, 0.4f), false },
    } });

    // COMPRESSAO (em serie, leve)
    book.push_back ({ Fn::Comp, "kHs Compressor", { "khs compressor" }, 10, {
        { { "threshold", "thresh" }, {}, thrDb, NAN, NAN, NAN, NAN, true },
        { { "ratio" }, {}, NAN, NAN, NAN, lerp (2.0f, 4.0f), NAN, true },
        { { "attack" }, {}, NAN, NAN, 10.0f, NAN, NAN, false },
        { { "release" }, {}, NAN, NAN, 120.0f, NAN, NAN, false },
        { { "makeup", "output", "gain" }, { "input" }, 0.0f, NAN, NAN, NAN, NAN, false },
    } });
    book.push_back ({ Fn::Comp, "Kush UBK-1", { "ubk-1", "ubk1" }, 6, {
        { { "threshold", "thresh" }, {}, thrDb, NAN, NAN, NAN, NAN, true },
        { { "ratio" }, {}, NAN, NAN, NAN, lerp (2.0f, 4.0f), NAN, false },
        { { "mix", "blend" }, {}, NAN, lerp (30, 70), NAN, NAN, lerp (0.3f, 0.7f), false },
    } });

    // BRILHO
    book.push_back ({ Fn::Air, "Slate Fresh Air", { "fresh air" }, 10, {
        { { "high air", "high" }, { "trim" }, NAN, lerp (10, 35), NAN, NAN, lerp (0.1f, 0.35f), true },
        { { "mid air", "mid" }, { "trim" }, NAN, lerp (5, 20), NAN, NAN, lerp (0.05f, 0.2f), false },
    } });

    // SATURACAO
    book.push_back ({ Fn::Saturate, "kHs Distortion", { "khs distortion" }, 10, {
        { { "drive" }, {}, lerp (4, 14), lerp (15, 50), NAN, NAN, lerp (0.15f, 0.5f), true },
        { { "mix", "dry/wet", "wet" }, {}, NAN, lerp (15, 45), NAN, NAN, lerp (0.15f, 0.45f), false },
    } });
    book.push_back ({ Fn::Saturate, "Tritik Krush", { "krush" }, 6, {
        { { "drive" }, {}, lerp (3, 12), lerp (15, 45), NAN, NAN, lerp (0.15f, 0.45f), true },
        { { "mix", "dry/wet", "wet" }, {}, NAN, lerp (15, 40), NAN, NAN, lerp (0.15f, 0.4f), false },
    } });

    // CLIPPER
    book.push_back ({ Fn::Clip, "kHs Clipper", { "khs clipper" }, 10, {
        { { "gain", "input", "drive" }, { "output" }, lerp (1, 4), NAN, NAN, NAN, NAN, true },
        { { "output" }, {}, lerp (-1, -4), NAN, NAN, NAN, NAN, false },
    } });

    // ABERTURA ESTEREO
    book.push_back ({ Fn::Width, "kHs Stereo", { "khs stereo" }, 10, {
        { { "width", "side", "spread" }, { "mid" }, NAN, lerp (115, 150), NAN, NAN, lerp (0.55f, 0.7f), true },
    } });
    book.push_back ({ Fn::Width, "kHs Haas", { "khs haas" }, 4, {
        { { "delay", "time" }, {}, NAN, NAN, lerp (4, 12), NAN, lerp (0.1f, 0.25f), true },
        { { "mix", "dry/wet" }, {}, NAN, lerp (20, 45), NAN, NAN, lerp (0.2f, 0.45f), false },
    } });

    // AFINACAO (tom/escala por texto; velocidade conforme o pedido: robotico = rapido)
    {
        std::vector<std::string> keyTxt, scaleTxt;
        if (keyIndex >= 1)
        {
            static const char* sharp[12] = { "c", "c#", "d", "d#", "e", "f", "f#", "g", "g#", "a", "a#", "b" };
            static const char* flat[12]  = { "c", "db", "d", "eb", "e", "f", "gb", "g", "ab", "a", "bb", "b" };
            const int pc = (keyIndex - 1) % 12;
            keyTxt = { sharp[pc], flat[pc], std::string (sharp[pc]) + "/" + flat[pc], std::string (flat[pc]) + "/" + sharp[pc] };
            scaleTxt = keyIndex > 12 ? std::vector<std::string> { "minor", "menor", "min" } : std::vector<std::string> { "major", "maior", "maj" };
        }
        const float speedMs = 50.0f * (1.0f - tuneSpeed);           // 0 ms = robotico
        ParamTarget key { { "key" }, { "auto" }, NAN, NAN, NAN, NAN, NAN, false, keyTxt };
        ParamTarget scale { { "scale" }, {}, NAN, NAN, NAN, NAN, NAN, false, scaleTxt };
        book.push_back ({ Fn::Tune, "Auto-Tune Pro", { "auto-tune pro" }, 10, {
            { { "retune speed", "retune" }, {}, NAN, NAN, speedMs, NAN, speedMs / 400.0f, true },
            { { "humanize" }, {}, NAN, 30.0f * (1.0f - tuneSpeed), NAN, NAN, 0.3f * (1.0f - tuneSpeed), false },
            { { "flex" }, {}, NAN, 25.0f * (1.0f - tuneSpeed), NAN, NAN, 0.25f * (1.0f - tuneSpeed), false },
            key, scale,
        } });
        book.push_back ({ Fn::Tune, "MAutoPitch", { "mautopitch" }, 6, {
            { { "speed" }, {}, NAN, 40.0f + 60.0f * tuneSpeed, NAN, NAN, 0.4f + 0.6f * tuneSpeed, true },
            { { "depth" }, {}, NAN, lerp (60, 100), NAN, NAN, lerp (0.6f, 1.0f), false },
            key, scale,
        } });
        book.push_back ({ Fn::Tune, "AIR Vocal Tuner", { "air vocal tuner" }, 5, {
            { { "speed", "retune" }, {}, NAN, 40.0f + 60.0f * tuneSpeed, speedMs, NAN, 0.4f + 0.6f * tuneSpeed, true },
            key, scale,
        } });
    }

    // EQ INTELIGENTE
    book.push_back ({ Fn::Tame, "soothe2", { "soothe2", "soothe" }, 10, {
        { { "depth" }, {}, NAN, NAN, NAN, NAN, lerp (0.25f, 0.6f), true },
        { { "sharpness" }, {}, NAN, NAN, NAN, NAN, 0.4f, false },
        { { "selectivity" }, {}, NAN, NAN, NAN, NAN, 0.45f, false },
        { { "mix" }, { "delta" }, NAN, 100.0f, NAN, NAN, 1.0f, false },
    } });

    // LIMPEZA
    book.push_back ({ Fn::Denoise, "Bertom Denoiser", { "denoiser" }, 10, {
        { { "reduction", "amount", "threshold" }, {}, NAN, lerp (20, 50), NAN, NAN, lerp (0.2f, 0.5f), true },
    } });
    return book;
}

// ------------------------------------------------------------------ escrever parametros
inline std::string lowerStr (juce::String s) { return s.toLowerCase().toStdString(); }

// acha o parametro pelo nome (sinonimos), evitando nomes proibidos
inline juce::AudioProcessorParameter* findParam (juce::AudioProcessor& p, const ParamTarget& t)
{
    for (const auto& syn : t.names)
        for (auto* prm : p.getParameters())
        {
            const auto nm = lowerStr (prm->getName (64));
            if (nm.find (syn) == std::string::npos) continue;
            bool bad = false;
            for (const auto& av : t.avoid) if (nm.find (av) != std::string::npos) bad = true;
            if (! bad) return prm;
        }
    return nullptr;
}

// numero exibido pelo parametro para um valor normalizado (NaN se o texto nao tem numero)
inline float displayedNumber (juce::AudioProcessorParameter& prm, float norm)
{
    const auto txt = prm.getText (norm, 64).trim();
    const auto s = txt.retainCharacters ("0123456789.-,:").replaceCharacter (',', '.');
    if (s.isEmpty()) return NAN;
    if (s.contains (":")) return s.upToFirstOccurrenceOf (":", false, false).getFloatValue();   // "4:1"
    if (txt.containsIgnoreCase ("inf")) return NAN;
    return s.getFloatValue();
}

// escolhe o valor de acordo com a unidade que o plugin mostra
inline float pickTarget (juce::AudioProcessorParameter& prm, const ParamTarget& t, bool& useNorm)
{
    const auto txt = prm.getText (0.5f, 64).toLowerCase() + " " + prm.getLabel().toLowerCase();
    useNorm = false;
    if (! std::isnan (t.ratio) && (txt.contains (":") || prm.getName (64).toLowerCase().contains ("ratio"))) return t.ratio;
    if (! std::isnan (t.db) && txt.contains ("db")) return t.db;
    if (! std::isnan (t.pct) && txt.contains ("%")) return t.pct;
    if (! std::isnan (t.ms) && txt.contains ("ms")) return t.ms;
    if (! std::isnan (t.db) && std::isnan (t.pct) && std::isnan (t.ms) && std::isnan (t.ratio)) return t.db;  // so tem dB
    useNorm = true;
    return std::isnan (t.norm) ? 0.5f : t.norm;
}

// busca binaria: acha o normalizado cujo numero exibido e o alvo. Retorna false se nao deu.
inline bool setByDisplayedValue (juce::AudioProcessorParameter& prm, float target)
{
    const float lo = displayedNumber (prm, 0.0f), hi = displayedNumber (prm, 1.0f);
    if (std::isnan (lo) || std::isnan (hi) || lo == hi) return false;
    const bool up = hi > lo;
    if ((up && (target < lo || target > hi)) || (! up && (target > lo || target < hi)))
        target = juce::jlimit (std::min (lo, hi), std::max (lo, hi), target);
    float a = 0.0f, b = 1.0f;
    for (int i = 0; i < 40; ++i)
    {
        const float m = 0.5f * (a + b);
        float v = displayedNumber (prm, m);
        if (std::isnan (v)) v = (displayedNumber (prm, a) + displayedNumber (prm, b)) * 0.5f;
        if ((v < target) == up) a = m; else b = m;
    }
    prm.setValueNotifyingHost (0.5f * (a + b));
    return true;
}

// aplica uma receita; devolve false se faltou parametro obrigatorio
inline bool applyRecipe (juce::AudioProcessor& p, const Recipe& rc, juce::String& log)
{
    struct Pending { juce::AudioProcessorParameter* prm; float value; bool norm; float normFallback; std::string name; };
    std::vector<Pending> todo;
    for (const auto& t : rc.params)
    {
        auto* prm = findParam (p, t);
        if (prm == nullptr)
        {
            if (t.required) { log << rc.label << ": nao achei o parametro '" << t.names.front() << "'\n"; return false; }
            continue;
        }
        if (! t.texts.empty())
        {
            // parametro de escolha: procura o passo cujo texto bate
            const int steps = std::max (2, prm->getNumSteps());
            bool found = false;
            for (int i = 0; i < steps && ! found && steps <= 512; ++i)
            {
                const float nv = (float) i / (float) (steps - 1);
                const auto txt = lowerStr (prm->getText (nv, 64).trim());
                for (const auto& cand : t.texts)
                    if (txt == cand || (cand.size() > 1 && txt.rfind (cand + " ", 0) == 0)) { prm->setValueNotifyingHost (nv); found = true; break; }
            }
            log << "  " << prm->getName (64) << (found ? " = " + prm->getCurrentValueAsText() : juce::String (" (nao achei a opcao)")) << "\n";
            continue;
        }
        bool useNorm = false;
        const float v = pickTarget (*prm, t, useNorm);
        todo.push_back ({ prm, v, useNorm, std::isnan (t.norm) ? 0.5f : t.norm, prm->getName (64).toStdString() });
    }
    for (auto& d : todo)
    {
        bool ok = false;
        if (! d.norm) ok = setByDisplayedValue (*d.prm, d.value);
        if (! ok) d.prm->setValueNotifyingHost (juce::jlimit (0.0f, 1.0f, d.norm ? d.value : d.normFallback));
        log << "  " << d.name << " = " << d.prm->getCurrentValueAsText() << "\n";
    }
    return true;
}

} // namespace amu
