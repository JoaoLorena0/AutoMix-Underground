# AutoMix Underground

Plugin VST3 de **mixagem e masterização automáticas** para FL Studio (funciona em qualquer DAW com VST3), pensado para música underground: techno, hard techno, house, drum & bass, dubstep, trap/drill, phonk, funk BR e boom bap/lo-fi.

![Interface](docs/interface.png)

A interface tem estilo PS1, com o **Grave**: um sapinho DJ low poly que dorme, ouve a música e dança no kick.

## Instalação (Windows)

1. Baixe o `.zip` da versão mais recente na aba **Actions** deste repositório (artefato `AutoMix-Underground-Windows`).
2. Copie a pasta `AutoMix Underground.vst3` para `C:\Program Files\Common Files\VST3\`.
3. No FL: **Options > Manage plugins > Find more plugins**. O plugin aparece em *Effects*.

## Modo VOZ: escreve o que você quer

Coloque o AutoMix no canal da voz e clique em **VOZ**. Na caixinha, escreva o que quer e aperte Enter. Exemplos:

- `faz a minha voz ficar mais brilhante, com reverb de igreja e autotune forte`
- `voz mais grave e encorpada, sem autotune, em lá menor`
- `quero a voz bem colada no beat, com eco e um pouco de dobra`
- `efeito de rádio, voz seca` · `estilo trap` · `lo-fi` · `drill` · `menos chiado`

Ele entende intensidade ("um pouco", "bem", "muito") e negação ("sem", "menos"). A cadeia é passa-alta, corpo, lama, presença, ar, rádio/lo-fi, de-esser, compressor, saturação, dobra, eco (no BPM do projeto) e reverb. A dobra, o eco e o reverb abaixam enquanto você canta.

**Afinação:** usa o seu Auto-Tune Pro (ou o MAutoPitch / AIR Vocal Tuner, se não tiver o Pro). O tom é detectado sozinho no OUVIR, ou você escolhe na barra de baixo (`TOM AUTO`) ou escreve ("em lá menor").

**Pitch e formante:** na aba VOZ, os dois knobs viram **PITCH** e **FORMA** (−12 a +12 semitons; arrasta, roda o scroll, Shift = ajuste fino, duplo clique zera). O pitch muda a nota; o formante muda o "tamanho da garganta". Pitch +5 com formante 0 soa como você cantando mais agudo; pitch +7 com formante +7 vira esquilo; formante −3 sozinho deixa a voz mais grossa na mesma nota. Também dá pra escrever:

- `estilo yurichan` · `plugg` · `hyperpop` · `slowed` · `voz de esquilo` · `voz de demônio`
- `pitch +3` · `sobe um tom` (= 2 semitons) · `desce meio tom` · `uma oitava abaixo` · `formante -2` · `voz mais aguda` · `voz mais grossa` · `tira o pitch`

Se a afinação estiver ligada, o Auto-Tune afina no tom compensado: com a música em Lá menor e pitch +2, ele afina em Sol menor, e depois do pitch a voz cai em Lá menor. O pitch acrescenta ~37 ms de latência (compensada pelo FL) só enquanto estiver diferente de zero.

![Modo VOZ](docs/interface_voz.png)

## Jeito rápido: só no Master

1. Coloque o AutoMix **só no Master** e clique em **MASTER** na telinha.
2. Escolha o gênero (ex.: **RAP/TRAP EXP**).
3. Dê play, aperte **OUVIR**, deixe tocar a parte mais cheia e aperte **PARAR**. Deixe tocar mais uns 40 segundos para ele calibrar.

O que ele faz olhando a mix inteira:
- **EQ de referência:** compara o espectro do seu som com a curva-alvo do gênero e corrige a diferença em 9 bandas (até ±4 dB). Cada música recebe um EQ diferente.
- **Multibanda automático:** sub firme, médios suaves, agudos domados. Cada banda só segura o que passa do próprio nível normal.
- **Harmônicos do 808** gerados só a partir da banda grave, para o grave aparecer no celular sem sujar o sub.
- **EQ inteligente** leve nos agudos ásperos (2,5–14 kHz).
- **Estéreo:** grave em mono e agudos abertos se a mix estiver estreita (ou fechados se estiver larga demais).
- Cola, clipper, limiter, true peak e volume final do gênero.

Limite: no Master o plugin só recebe a mix somada. Ele não abaixa só o hat nem sobe só a voz. Para isso, use também o AutoMix nos canais (abaixo).

## Como usar (completo, em cada canal)

1. Coloque uma instância do AutoMix em **cada canal** do mixer (kick, 808, vocal, hats...) e uma instância no **Master**, com o modo **MASTER**.
2. No Master, escolha o **gênero**. Os canais em "SEGUE MASTER" usam o mesmo gênero.
3. Dê nomes aos canais (Kick, 808, Vocal, Hat...). O plugin lê o nome do canal para saber o instrumento. Se o nome for genérico, ele detecta pelo som. Você também pode escolher o instrumento na barra de baixo.
4. Aperte **OUVIR** em qualquer instância (todas começam a ouvir juntas), toque a música inteira ou o trecho mais cheio, e aperte **PARAR**.
5. Deixe a música tocar mais uns 10 a 30 segundos: o plugin faz uma **calibração fina** medindo a própria saída. Quando o volume chega no alvo, o Grave fica feliz.

O aprendizado fica salvo no projeto.

## O que ele faz

**Em cada canal**
- Ganho automático até o nível-alvo do instrumento, medido em loudness (LUFS).
- Filtro passa-alta por instrumento (ex.: hats em 300 Hz, vocal em 90 Hz).
- Corta até 3 ressonâncias encontradas no espectro médio.
- Compressão com preset por instrumento.
- Grave em mono para kick, 808 e baixo.
- **Sidechain automático:** o grave do baixo/808 abaixa quando o kick bate. As instâncias conversam entre si, sem precisar rotear nada.
- **Espaço para o vocal:** synths, pads e guitarras abrem espaço em 1,5–5 kHz quando o vocal canta.

**Rap / Trap Experimental (e trap, phonk, funk)**
- **808 grave que aparece no celular:** gera harmônicos só acima de 150 Hz, na medida certa para o 808 que ele analisou (808 "puro" ganha mais). O sub continua limpo e dominando.
- **Voz colada no beat:** passa-alta em 100 Hz, presença em 3,8 kHz, saturação leve e um slapback curto (105 ms, filtrado), em vez de reverb que lava a voz.
- **Espaço pra voz:** os hats e os harmônicos do 808 também abaixam em 1,5–5 kHz quando a voz canta (até 4 dB).

**Usando os seus plugins (PLUG+)**
- Depois da análise, o AutoMix escolhe quais dos seus VST3 entram em cada canal e ajusta os parâmetros. Exemplos: Puncher2 Lite ou kHs Transient Shaper no kick, kHs Clipper no 808, Bertom Denoiser + kHs Compressor + Fresh Air no vocal, kHs Stereo em pads e backing vocals.
- Os parâmetros são encontrados pelo nome, e o valor é acertado pelo número que o plugin mostra. Se o plugin não tiver os parâmetros esperados, ele não é usado.
- Se algum plugin gerar áudio inválido ou subir o volume de forma absurda, a cadeia desliga na hora (o PLUG fica vermelho).
- Relatório com o que foi encontrado e ajustado: `Documentos\AutoMix Underground\relatorio_plugins.txt`.

**No Master**
- Correção de inclinação espectral (mais grave ou mais agudo) conforme o gênero.
- Grave em mono, compressor de cola, clipper suave e limiter com lookahead, os dois em 4x oversampling.
- Volume final ajustado sozinho até a loudness-alvo do gênero, com teto de −1 dBTP.

Os alvos de cada gênero e as regras usadas estão em [docs/PESQUISA.md](docs/PESQUISA.md).

## Controles

| Controle | Função |
|---|---|
| FAIXA / MASTER | Modo da instância |
| ◀ gênero ▶ | Perfil de gênero |
| ◀ instrumento ▶ | Instrumento do canal (AUTO = pelo nome ou pelo som) |
| INTENS | Quanto da correção automática é aplicada (0–100%) |
| AJUSTE | Volume manual depois da correção (±12 dB) |
| ON | Liga/desliga o processamento |
| OUVIR / PARAR | Liga/desliga o aprendizado em todas as instâncias |
| INFO | Mostra o que foi medido e aplicado |

Dica: dois cliques num knob voltam ele ao padrão.

## Compilar

```
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --target AutoMixUnderground_VST3 AutoMixTests
./build/AutoMixTests_artefacts/Release/AutoMixTests
```

O JUCE 8 é baixado automaticamente. O GitHub Actions compila Windows e macOS, roda os testes e valida o plugin com o pluginval (strictness 10).

Compilação cruzada Linux → Windows (MinGW-w64, precisa do JUCE 7.0.12, porque o JUCE 8 não aceita MinGW):

```
cmake -B build-win -G Ninja -DCMAKE_TOOLCHAIN_FILE=cmake/mingw-w64.cmake -DJUCE_DIR=/caminho/JUCE-7.0.12 -DCMAKE_BUILD_TYPE=Release
cmake --build build-win --target AutoMixUnderground_VST3
```

## Limitações

- Funciona com as instâncias no mesmo processo (padrão do FL). Se você marcar o plugin como *bridged*, o sidechain e o "OUVIR" em grupo param de funcionar entre instâncias.
- Os alvos de phonk, funk BR e lo-fi são estimativas: não achei medições publicadas para esses gêneros.
- É um ponto de partida para a mixagem, não substitui o seu ouvido.
