# Pesquisa: mixagem e masterização de música underground

Resumo do que embasa os perfis do plugin (`Source/Profiles.h`).

## Loudness do master por gênero

Medianas de loudness integrada em faixas de referência (MixGraph):

| Gênero | Mediana | Alvo no plugin |
|---|---|---|
| Dubstep | −6 LUFS | −6.0 |
| Drum & Bass | −6.5 LUFS | −6.5 |
| Hard Techno | −7.3 LUFS | −7.3 |
| Techno (peak time / raw) | −8.6 / −8.7 LUFS | −8.6 |
| Tech House / House | −8.9 / −9.2 LUFS | −9.0 |
| Trap / Future Bass | −9.2 LUFS | −9.2 |
| Phonk | sem dado | −7.5 (estimativa) |
| Funk BR | sem dado | −7.0 (estimativa) |
| Boom bap / lo-fi | sem dado | −11.0 (estimativa) |
| Streaming | Spotify/YouTube normalizam em −14 LUFS | −14.0 |

Outras referências: masters de club costumam ficar entre −6 e −9 LUFS, e os drops mais altos chegam a −4/−6 (Mastering The Mix). Um engenheiro mira cerca de −7 LUFS em melodic techno e empurra drum & bass até −3 (Native Instruments). As plataformas de streaming pedem teto de **−1 dBTP**, que é o teto padrão do plugin.

## Grave (kick, 808, baixo)

- O kick e o baixo devem ser os únicos elementos ocupando o grave. O resto leva passa-alta (Audient).
- Grave em mono abaixo de ~120 Hz (Armada); masterização para vinil soma o grave em mono abaixo de 150 Hz (MusicRadar). No plugin: 120 Hz para os gêneros de club e 100 Hz para trap, phonk e funk, onde o 808 é mais melódico.
- Sidechain do baixo pelo kick é a técnica padrão. Uma variação comum é comprimir forte só o sub e deixar o médio-grave mais natural (DJ TechTools). O plugin faz isso: só a banda abaixo de 150 Hz abaixa.
- O baixo deve voltar rápido depois do kick: por volta de 30 ms de release (eMastered). Por isso o sidechain só reage à parte forte do kick.
- No trap, o kick e o 808 muitas vezes viram uma coisa só (MusicRadar), então o sidechain é mais leve (2 dB contra 6 dB no techno).

## Filtros passa-alta por instrumento

- Hi-hats costumam levar passa-alta até 300 Hz (Produce Like A Pro); pratos têm pouca energia útil abaixo disso (BChill Mix).

## Vocal de rap

- A cadeia típica é EQ subtrativo, compressão, EQ aditivo e saturação (Sage Audio).
- Melhor fazer compressão em série, com vários compressores tirando poucos dB cada (Produce Like A Pro).
- O plugin usa compressão moderada (3:1), um leve brilho em 6 kHz e abre espaço em 1,5–5 kHz nos outros instrumentos quando o vocal entra.

## Master: clipper e limiter

- Um clipper antes do limiter tira 2–3 dB de transiente e deixa o limiter trabalhar menos, com menos bombeamento (Nail The Mix).
- Em mixes com kick e baixo fortes, o grave dispara o limiter e puxa o resto junto (Puremix). Por isso o plugin põe o grave em mono e usa o clipper suave antes do limiter.
- Ganho por canal: picos entre −12 e −6 dBFS e média em torno de −18 dBFS (Gearnews). O plugin usa o kick em −18 LUFS como referência para os níveis dos canais.

## Rap / trap: 808 e voz

- O sub puro some em celular, notebook e fone. Saturação cria harmônicos que essas caixas reproduzem, e o cérebro completa a fundamental (Violet Recording). O jeito comum é manter a fundamental limpa e distorcer só acima de ~100–150 Hz (Violet Recording). O plugin faz exatamente isso, internamente.
- Para a voz sentar em beat denso de trap: passa-alta forte para abrir espaço pro 808, cortes de lama e presença em 3–5 kHz, porque os hats em camadas enchem essa faixa (Antares). Saturação ajuda a voz a atravessar (Gear4Music), e um slapback costuma bastar para colar a voz no beat (Image-Line, suporte técnico).
- Perfil "Rap / Trap Experimental": alvo de −8 LUFS, dentro da faixa central do trap no MixGraph (−10.3 a −6.7). É uma estimativa.

## Voz: pitch, formante e estilos de artista

- **yurichan:** rapper underground brasileiro (letras.mus.br o lista em Hip Hop/Rap; ~12 mil ouvintes no last.fm). Faixas com produtores da cena plugg/emo (krushes, yung3n, iamgre3dy, Tekika) e ouvido junto com Copa e Iluminim. Não achei descrição escrita da cadeia de voz dele, então o preset `estilo yurichan` segue as práticas da cena emo rap / plugg, não uma cópia dos discos.
- Plugg: a voz não tenta furar o beat, ela flutua; compressão mais leve que no trap (a voz respira) e plate de ~1,6 s com 40 ms de pre-delay e retorno cortado abaixo de 250 Hz e acima de 8 kHz (BChillMix).
- Emo rap (estilo Lil Peep): HPF 100 Hz, corte em 300 Hz, realce em 3 kHz, compressão 3:1 com 3–6 dB, saturação paralela de 20–40%, plate/hall de 2–3 s (RysUp Audio).
- Ordem: Auto-Tune na voz seca, depois os efeitos de espaço (Antares). Por isso o pitch fica depois da afinação, e o tom do Auto-Tune é compensado.
- Pitch sozinho dá o som de esquilo; o formante é a ressonância da garganta, e um bom pitch shifter controla os dois separados (Voxbooster). Efeito exagerado: ±8 a 12 semitons (Voxbooster). Voz "fofa/anime": pitch e formante juntos, em quantidades moderadas (Voxbooster).
- Implementação: vocoder de fase (STFT 2048, sobreposição 8x) com envelope espectral por cepstro, o que permite mover a excitação (nota) e o envelope (formante) separadamente. Testado: +5 e −7 semitons com erro < 1%, timbre mantido com formante 0.

## Fontes

- MixGraph – LUFS meter e medianas por gênero: https://www.mixgraph.io/tools/lufs-meter
- Mastering The Mix – Song mastering for CD, club play and streaming: https://www.masteringthemix.com/blogs/learn/song-mastering-for-cd-club-play-and-streaming
- Native Instruments – Mastering with Nihil Young: https://blog.native-instruments.com/mastering-with-nihil-young/
- iMusician – Mastering and the loudness war: https://imusician.pro/en/resources/blog/mastering-and-the-loudness-war-an-update
- Audient – How to mix low end in dance music: https://audient.com/hi/tutorial/how-to-mix-low-end-in-dance-music/
- Armada Music – How to mix your kick & bass: https://www.armadamusic.com/university/music-production-articles/how-to-mix-your-kick-and-bass-5-must-know-methods
- MusicRadar – 6 synth bass mixing tips: https://musicradar.com/news/6-synth-bass-mixing-tips
- DJ TechTools – 5 kick + bass mixdown secrets: https://djtechtools.com/2016/10/21/5-kick-bass-mixdown-secrets-top-producers/
- eMastered – Misturar os sons graves: https://emastered.com/pt/blog/mixing-low-end
- MusicRadar – 10 tricks every trap producer should know: https://www.musicradar.com/tuition/tech/10-tricks-every-trap-producer-should-know-638684
- Produce Like A Pro – Audio pass filters: https://producelikeapro.com/blog/how-to-use-audio-pass-filters-in-your-mixes/amp/
- BChill Mix – Instrument frequency guide: https://bchillmix.com/pages/instrument-frequency-guide
- Sage Audio – How to mix hip hop vocals: https://sageaudio.com/articles/how-to-mix-hip-hop-vocals
- Produce Like A Pro – Mixing rap vocals: https://producelikeapro.com/blog/mixing-rap-vocals/
- Nail The Mix – Clipping on your mix bus: https://www.nailthemix.com/?p=15261
- Puremix – Why your mix bus limiter is killing your low end: https://www.puremix.com/blog/why-your-mix-bus-limiter-is-killing-your-low-end
- Gearnews – Fixing gain structure problems: https://www.gearnews.com/fixing-gain-structure-problems-studio/
- Violet Recording – How to mix 808s: https://violetrecording.com/how-to-mix-808s/
- Violet Recording – How to make 808s hit harder: https://violetrecording.com/how-to-make-808s-hit-harder/
- Antares – Vocals in dense hip-hop and trap beats: https://www.antarestech.com/blog/how-to-make-your-vocals-sit-in-dense-hip-hop-trap-beats
- Gear4Music – Mixing rap: https://www.gear4music.com/blog/?p=35828
- Image-Line forum – Glue vocals with a beat: https://forum.image-line.com/viewtopic.php?p=2083121
- BChillMix – Plug rap vocal sound: https://bchillmix.com/blogs/news/how-to-get-a-plug-rap-vocal-sound-in-bandlab
- RysUp Audio – How to sound like Lil Peep: https://rysupaudio.com/blogs/news/how-to-sound-like-lil-peep
- Antares – AutoTune for rap/hip-hop: https://www.antarestech.com/blog/auto-tune-for-rap-hip-hop-how-trap-producers-use-pitch-correction
- Voxbooster – pitch vs. formante: https://voxbooster.com/pt-BR/blog/voice-pitch-changer/
- last.fm – yurichan: https://last.fm/music/yurichan+archives/+tracks
