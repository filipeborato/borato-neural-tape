# Sistema de Presets e Harness de Validação — Borato NT-1

> [!IMPORTANT]
> **Distinção de estados de aprovação:**
> - **Validação funcional** (compilação, UI, serialização, troca contínua, paridade CPU/CUDA, execução em 44,1/48/96 kHz): **executada e aprovada** nos testes automatizados abaixo.
> - **Validação técnica / objetiva** (resposta espectral, THD/H2/H3, comportamento em transientes, ablação de parâmetros e compensação de loudness LUFS): **executada e medida** em `Tests/preset_harness.py` e `validation/presets/report.json`.
> - **Avaliação perceptual** (escuta crítica humana A/B com música real e aprovação estética final): **pendente** para todos os 10 presets. Os renders compensados por loudness encontram-se em `validation/audio/presets/`.

## 1. Arquitetura do Sistema de Presets

O gerenciamento de presets vive em [Presets.h](../Source/Parameters/Presets.h) e [Presets.cpp](../Source/Parameters/Presets.cpp), desacoplado do motor de áudio (`AudioEngine`) e da interface (`Editor`).

- **Factory presets (10):** compilados de forma imutável em `PresetManager::factoryPresets()`, na ordem oficial: *Studio Master*, *Analog Glue*, *Warm Reel*, *Driven Tape*, *Vintage Console*, *Worn Tape*, *Dream Reel*, *Lo-Fi Archive*, *Parallel Tape* e *Neutral Reference*.
- **User presets:** salvos em `<userApplicationDataDirectory>/Borato Company/Borato NT-1/Presets/*.xml` no formato `<NT1Preset version="1" name="...">`. O construtor aceita um diretório alternativo para isolamento de testes automatizados. Nomes vazios ou colisões com presets de fábrica são rejeitados.
- **Isolamento de hardware e sessão:** presets sonoros armazenam e restauram exclusivamente os 9 parâmetros musicais (`inputDb`, `driveDb`, `bias`, `mix`, `outputDb`, `wow`, `flutter`, `hiss`, `tapeSpeed`). Nunca serializam nem alteram `backend` (`requestGpu`), `device`, `model`, `quality` (`STD`/`HQ`) ou `bypass`.
- **Modo HQ (`Oversampling 2× + GRU32`):** além dos 6 modelos STD (`nt1-chow-gru16-v1`, GRU16 a 1×), o plugin agora embarca 6 modelos HQ (`nt1-chow-gru32-hq-v1`, GRU32 treinados a 88,2, 96 e 192 kHz com `Models/BiasHQ.inc`) executados sob oversampling 2× `filterHalfBandPolyphaseIIR` (CPU e CUDA warp de 32 threads), com caminho seco alinhado em fase para preservar `mix < 1,0` sem comb filtering e sem alteração de PDC na troca `STD ↔ HQ`.
- **Compatibilidade com REAPER e estados anteriores:** `Tape::getNumPrograms()` permanece em `1` para não alterar a contagem nem os índices dos 11 parâmetros VST3 expostos ao host. `Tape::getStateInformation()` grava `<NT1 version="4" ...>` (migrando estados v1–v3 para `STD` automaticamente), adicionando apenas a propriedade opcional `preset` quando um preset está ativo. Estados das versões 0.1.0, 0.2.0 e 0.3.0 sem a propriedade `preset` continuam migrando e restaurando normalmente em `param::migrate()` e `presets.syncFromState()`.
- **Continuidade em tempo real:** `applyPreset()` atualiza os parâmetros via `setValueNotifyingHost()` na thread de mensagens. No callback de áudio, `AudioEngine` aplica rampas lineares de 20 ms sobre todos os alvos e `CpuNeuralBackend` mantém os históricos de 3,75 e 7,5 IPS ativos simultaneamente, permitindo transição contínua sem resets ou estalos.

### Interface Gráfica e Pipeline de Assets

O seletor foi integrado diretamente ao [SVG mestre oficial](../assets/Borato-NT1-Vector-Master.svg) na barra superior (`x = 647,5..1121,5`, `y = 21,5..64,5`), entre `NEURAL TAPE` e `NT-1`, preservando todos os IDs e hierarquias anteriores e replicando a moldura e as teclas da caixa `CPU/GPU`.

- `preset-bezel`: cavidade escura e janela de exibição em `panel`.
- `preset-prev` / `preset-next`: teclas `<` e `>` (`Key`) para navegação sequencial.
- `preset-name` (`PresetBar::NameButton`): abre `PopupMenu` com seções *Factory Presets*, *User Presets*, *Save User Preset...* e submenu *Delete User Preset*.
- `preset-save`: tecla `SAVE` (`Key`) que acende em âmbar quando `PresetManager::isModified()` é verdadeiro e abre diálogo assíncrono (`AlertWindow::enterModalState`) para salvar presets de usuário.
- Indicador de modificação: exibe `<Nome> *` em âmbar (`#ffb429`) sempre que qualquer um dos 9 parâmetros diverge do snapshot do preset ativo.

## 2. Caracterização Prévia dos Modelos (3,75 vs 7,5 IPS e DSP)

As medições realizadas no VST3 compilado (antes da definição dos presets) revelaram comportamentos fundamentais que orientaram o sound design:

1. **Perda de inserção intrínseca e resposta por velocidade (`bias = 0,50`, `drive = 0 dB`):**
   - **7,5 IPS:** resposta mais estendida nos subgraves (`40 Hz = -4,17 dB`, `150 Hz = -0,93 dB`, `1 kHz = -1,63 dB`, `15 kHz = -2,28 dB` em ruído rosa a −18 dBFS RMS) e predomínio de H2 (`−39,3 dBc`) sobre H3 (`−56,8 dBc`) em senoide de 997 Hz a −12 dBFS.
   - **3,75 IPS:** realce característico de cabeça nos médios-graves (`150 Hz = +0,79 dB`, cerca de `+2,5 dB` acima de 1 kHz) com queda gradual de agudos (`15 kHz = -2,89 dB`) e atenuacão maior em `40 Hz` (`-6,57 dB`).
2. **Resposta condicionada de Bias (`BiasResponse`):**
   - `bias < 0,50` atenua agudos progressivamente (em `0,25`, `16 kHz` cai para `−4,79 dB` a 3,75 IPS) e eleva distorção ímpar sob drive; valores extremos próximos de `0,00` chegam a `−15 dB` em 15 kHz.
   - `bias > 0,50` (`0,65..0,75`) preserva ou levanta a região de 10–16 kHz em relação a 1 kHz (`15 kHz = −1,69 dB` a 7,5 IPS em `0,75`), abrindo o topo sem perda de nível em 1 kHz.
3. **Rotação de fase em baixas frequências e atraso de transporte:**
   - A 60 Hz, a saída neural apresenta deslocamento de fase em relação à entrada seca (correlação de `−0,049` em 3,75 IPS e `+0,206` em 7,5 IPS). Por isso, `Parallel Tape` usa `7,5 IPS` para reduzir cancelamento de subgraves ao misturar com o sinal seco (`mix = 0,42`).
   - Como `TapeTransport` introduz atraso variável não nulo sempre que `wow > 0` ou `flutter > 0`, todos os presets com `mix < 1,0` (*Analog Glue* e *Parallel Tape*) mantêm `wow = 0` e `flutter = 0` para evitar filtragem pente (comb filtering) não intencional na soma dry/wet.
4. **Escala do ruído (`TapeNoise`):**
   - `hiss = 1,0` gera ruído branco uniforme de pico `0,001` (−60 dBFS) e RMS de `−64,8 dBFS`. Valores entre `0,02` e `0,14` correspondem a pisos sutis (`−98,8` a `−81,9 dBFS` RMS), enquanto `0,42` e `0,85` criam textura audível de fita envelhecida / arquivo lo-fi.

## 3. Parâmetros e Intenção Sonora dos 10 Presets

| Preset | inputDb | driveDb | bias | mix | outputDb | wow | flutter | hiss | IPS | Intenção sonora |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---|
| **Studio Master** | +0,5 | +1,5 | 0,68 | 1,00 | +1,45 | 0,00 | 0,00 | 0,00 | 7.5 | Polimento transparente de masterização, topo aberto (bias 0,68), THD sutil (~1,37%), sem modulação ou ruído. |
| **Analog Glue** | +2,8 | +6,2 | 0,52 | 0,88 | -0,03 | 0,00 | 0,00 | 0,02 | 7.5 | Coesão de mix/drum bus com redução moderada de crest factor (`-1,20 dB`) e mistura paralela alta sem comb filter. |
| **Warm Reel** | +2,0 | +4,8 | 0,40 | 1,00 | -0,22 | 0,14 | 0,06 | 0,08 | 3.75 | Calor clássico de 3,75 IPS explorando o bump em ~150 Hz, agudos suavizados e leve movimento mecânico. |
| **Driven Tape** | +4,5 | +9,5 | 0,55 | 1,00 | -0,73 | 0,08 | 0,06 | 0,05 | 7.5 | Saturação assertiva e arredondamento pronunciado de transientes (`-3,84 dB` crest em bateria, THD 8,30%, H3 `-21,8 dBc`). |
| **Vintage Console** | +1,5 | +3,2 | 0,74 | 1,00 | +0,70 | 0,00 | 0,00 | 0,03 | 7.5 | Saturação de console-para-fita com brilho preservado (`bias 0,74`), densidade harmônica moderada (2,43%) e transporte travado. |
| **Worn Tape** | +1,5 | +7,0 | 0,30 | 1,00 | +0,42 | 0,46 | 0,34 | 0,42 | 3.75 | Rolo envelhecido e desalinhado: bias baixo escuro (`air -3,07 dB`), oscilação nítida e piso de chiado evidente. |
| **Dream Reel** | +0,8 | +3,2 | 0,44 | 1,00 | +0,80 | 0,48 | 0,22 | 0,14 | 3.75 | Deriva lenta de pitch a 0,4 Hz (`3,75 IPS`) com timbre quente e 100% wet para pads, pianos e sintetizadores sem notch de fase. |
| **Lo-Fi Archive** | +3,2 | +9,0 | 0,22 | 1,00 | -0,70 | 0,72 | 0,62 | 0,85 | 3.75 | Degradação acentuada de arquivo/cassete: forte corte de agudos (`-3,44 dB`), instabilidade intensa de transporte e hiss alto. |
| **Parallel Tape** | +5,5 | +10,5 | 0,58 | 0,42 | +0,18 | 0,00 | 0,00 | 0,00 | 7.5 | Compressão/saturação pesada no ramo wet somada a 42% sob os transientes secos, preservando presença e ar (`+0,31 / +0,17 dB`). |
| **Neutral Reference** | 0,0 | 0,0 | 0,50 | 1,00 | +1,80 | 0,00 | 0,00 | 0,00 | 7.5 | Referência neutra do modelo neural 7,5 IPS (`bias 0,50`, 100% wet) com compensação exata de ganho para A/B justo contra bypass. |

## 4. Metodologia de Análise

- **Corpus independente e autorizado:** [Tests/preset_corpus.py](../Tests/preset_corpus.py) sintetiza 6 sinais estéreo determinísticos (totalmente independentes das sementes 0–9, 100 e 200 de `ML/teacher.py`): `voice` (pulsos glóticos com 3 formantes móveis e sibilância), `drums` (bumbo, caixa com esteira, chimbal e tons percussivos), `bass`, `synth` (pad desafinado + arpejo), `piano` (síntese modal inarmônica) e `mix` (combinação balanceada a −18 dBFS RMS / −16,5 LUFS).
- **Métricas objetivas ([Tests/preset_harness.py](../Tests/preset_harness.py)):**
  - **Loudness:** filtro K-weighting com gating relativo conforme ITU-R BS.1770-4 (`k_weighted_lufs`), verificando `|ΔLUFS(mix)| <= 0,35 dB` em 44,1, 48 e 96 kHz.
  - **Espectro:** razão PSD de Welch entre saída e entrada seca em 4 bandas (`40–180 Hz`, `200–2000 Hz`, `2–6 kHz`, `6–16 kHz`) e curva suavizada em 1/3 de oitava em ruído rosa.
  - **Harmônicos:** senoide de 997 Hz a −12 dBFS (medida com `wow=flutter=hiss=0` para isolar a não linearidade neural/bias de bandas laterais FM, mais THD+N completo).
  - **Transientes:** variação de pico, RMS e crest factor (`ΔCrest`) sobre `drums`.
  - **Ablação de parâmetros:** cada parâmetro diferente do neutro em um preset é retornado individualmente ao neutro para comprovar alteração mensurável no áudio (`RMS diff > 1e-4` para trim de `outputDb`, `> 5e-4` para os demais parâmetros tonais, `> 1e-4` em senoide para `wow`/`flutter`, `> 1e-6` em silêncio para `hiss`).
  - **Renders A/B compensados:** arquivos WAV PCM 24-bit em `validation/audio/presets/` normalizados exatamente para a mesma loudness LUFS da referência seca (`|resíduo| < 0,05 dB`).

## 5. Resultados Quantitativos (48 kHz salvo indicação)

![Resumo quantitativo dos presets](../validation/presets/summary.png)

| Preset | ΔLUFS (44,1 / 48 / 96 kHz) | THD % | H2 / H3 (dBc) | ΔCrest bateria | Bandas em mix (Low / Mid / Pres / Air dB) | Paridade det. CPU/CUDA |
|---|---:|---:|---:|---:|---:|---:|
| **Studio Master** | +0,209 / +0,005 / -0,032 | 1,37% | -40,5 / -40,5 | -0,28 dB | -0,55 / +0,44 / -0,20 / -0,28 | 0,00 |
| **Analog Glue** | +0,053 / -0,005 / +0,073 | 3,15% | -46,4 / -30,2 | -1,20 dB | -0,71 / +0,54 / -0,34 / -0,56 | 0,00 |
| **Warm Reel** | +0,032 / -0,004 / +0,070 | 1,04% | -43,5 / -42,6 | -1,38 dB | -0,65 / +0,66 / -1,20 / -2,85 | 0,00 |
| **Driven Tape** | -0,094 / +0,007 / +0,222 | 8,30% | -54,4 / -21,8 | -3,84 dB | -0,19 / +0,50 / -0,58 / -2,14 | 0,00 |
| **Vintage Console** | +0,109 / -0,008 / -0,006 | 2,43% | -43,4 / -32,7 | -0,82 dB | -0,43 / +0,30 / -0,24 / -0,29 | 0,00 |
| **Worn Tape** | +0,022 / -0,001 / +0,033 | 1,01% | -44,5 / -46,0 | -2,02 dB | -0,66 / +0,71 / -1,36 / -3,07 | 0,00 |
| **Dream Reel** | +0,043 / -0,008 / +0,107 | 0,81% | -43,7 / -46,5 | -1,17 dB | -0,69 / +0,64 / -1,10 / -2,57 | 0,00 |
| **Lo-Fi Archive** | -0,050 / +0,007 / -0,038 | 2,73% | -50,1 / -32,2 | -2,70 dB | -0,72 / +0,85 / -1,46 / -3,44 | 0,00 |
| **Parallel Tape** | -0,012 / -0,014 / +0,109 | 5,03% | -61,5 / -26,2 | -1,50 dB | -1,29 / +0,69 / +0,31 / +0,17 | 0,00 |
| **Neutral Reference** | +0,266 / +0,003 / -0,036 | 1,11% | -39,3 / -56,8 | +0,07 dB | -0,61 / +0,57 / -0,39 / -0,59 | 0,00 |

Dados completos por fonte (`voice`, `drums`, `bass`, `synth`, `piano`, `mix`) e ablação em [validation/presets/report.json](../validation/presets/report.json).

### Testes Executados

| Suite / Comando | Escopo | Resultado observado |
|---|---|---|
| `ctest --test-dir build/cpu -C Release` | `ShippedModels` (12 modelos: 6 STD GRU16 + 6 HQ GRU32), `NT1Standalone` (inclui `presetSystem()`, invariância e anti-aliasing HQ, troca `STD ↔ HQ`, cliques em `PresetBar`) | 2/2 aprovados |
| `ctest --preset release` (CUDA) | `ShippedModels`, `NeuralEquivalence`, `NT1Standalone` (inclui `Pipeline.cpp` com jobs CUDA nos 10 presets STD e em HQ a 44,1/48/96 kHz, erro máximo `2,00 × 10⁻⁶`), `CudaCheck` (STD e HQ) | 4/4 aprovados |
| `tools/validate_ui_assets.py --cuda` | Composição 1×/2× e capturas JUCE vs `master` após inclusão do seletor de presets e ativação de `HQ` | Aprovado (`standalone-1x` MAE `0,1553/255`, `standalone-2x` MAE `0,1396/255`) |
| `Tests/test_controls.py` (CPU e CUDA) | Contrato VST3 e calibração de `bias` em 44,1, 48 e 96 kHz | Aprovado |
| `Tests/test_alignment.py` | Alinhamento temporal de datasets | Aprovado |
| `Tests/preset_harness.py` | Espectro, harmônicos, transientes, anti-aliasing HQ (`9973 Hz`: `-28,13 → -108,98 dBc`; `11497 Hz`: `-34,20 → -113,11 dBc`), LUFS em 6 fontes (STD e HQ dentro de `±0,25 dB`), ablação, troca contínua, roundtrip `raw_state`, paridade CPU/CUDA (`0,00` STD e HQ) e 44,1/48/96 kHz | Aprovado para todos os 10 presets |
| `Tests/reaper_presets.ps1` / `Tests/reaper.ps1` | Carga e restauração `.RPP` no REAPER 7.86 | **Bloqueado no ambiente local** pela presença da instalação global `C:\Program Files\Common Files\VST3\Borato NT-1.vst3` (0.3.0 CUDA, `2026-12-23 20:00`), que o REAPER prioriza sobre o caminho do build (`validation/reaper.txt` acusou `binary outside build`). A compatibilidade do estado APVTS/XML foi validada em C++ (`Tests/Processing.cpp`) e via Pedalboard VST3. |

## 6. Limitações e Presets Pendentes de Escuta Humana

1. **Avaliação perceptual pendente (todos os 10 presets):** nenhum preset deve ser considerado aprovado musicalmente sem audição humana em monitores/fones de referência comparando `validation/audio/presets/dry_*.wav` contra `*_ab.wav` e material comercial real (voz gravada, bateria acústica, mixagens completas).
   - Atenção especial recomendada na escuta: **Driven Tape** e **Parallel Tape** (balanço de agressividade de H3 em transientes rápidos), **Worn Tape**, **Dream Reel** e **Lo-Fi Archive** (naturalidade do flutter/wow e densidade de hiss em instrumentos sustentados como piano e voz), **Warm Reel** (peso do bump de 150 Hz em baixos densos) e **Studio Master / Vintage Console / Analog Glue / Neutral Reference** (sutileza vs transparência no mix bus).
2. **Corpus sintético:** os sinais de teste em `Tests/preset_corpus.py` são sintetizados para reprodutibilidade e independência de licença; não substituem gravações acústicas reais com dinâmica complexa e microfonia.
3. **Diferença de fase de LFO/PRNG entre builds CPU (PDC 0) e CUDA (PDC 512–1408):** no build CUDA, a compensação de PDC aquece `TapeTransport` e `TapeNoise` durante os quadros iniciais de latência, deslocando a fase do LFO de wow/flutter e a semente do ruído em relação ao build CPU puro. A resposta espectral média (`< 0,15 dB`), loudness (`< 0,05 dB`) e caminho determinístico (`0,00`) permanecem idênticos.
4. **Custo de CPU em HQ a 96 kHz:** em 48 kHz (256 amostras estéreo), o modo HQ (`GRU32` a 96 kHz + caminho de segurança) consome `~2,29 ms` de média (prazo `5,33 ms`, 0 perdas). Em **96 kHz** (`GRU32` a 192 kHz), com blocos curtos de 256 amostras (`prazo 2,67 ms`), a média medida foi `3,01 ms` (21 perdas em 40 callbacks no `validation/pipeline.csv`). Recomenda-se usar blocos de `>= 512` amostras ou modo `STD` ao operar em 96 kHz em tempo real.
5. **Validação pendente no REAPER:** para executar `.\Tests\reaper_presets.ps1` e `.\Tests\review.ps1 -Reaper` validando o novo `.vst3` do build no REAPER 7.86, é necessário atualizar ou remover temporariamente a cópia global em `C:\Program Files\Common Files\VST3\Borato NT-1.vst3`.
