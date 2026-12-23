# Prompt de continuidade do Borato Neural Tape NT-1

Atue como engenheiro sênior de DSP, aprendizado de máquina para áudio, C++20 e JUCE. Continue o desenvolvimento do Borato Neural Tape NT-1, um plugin open source de emulação de fita para VST3 e Standalone. Trabalhe em português. O ponto de partida deste resumo é a **versão 0.3.0, alpha funcional**, em 23 de dezembro de 2026.

## Objetivo da próxima sessão

Reduza o risco de o usuário encontrar controles sem efeito, falhas de automação e problemas de estabilidade. Antes de alterar código, examine o estado do Git, leia o [README](../README.md), o [relatório de testes](results.md) e o [contrato dos parâmetros](parameter-contract.md). Confirme a versão e o caminho do VST3 que o host carregou. Na última verificação, a instalação global ainda era a 0.2.0 e os builds locais eram 0.3.0. Preserve as sessões abertas do usuário e use o host isolado dos testes.

Para cada defeito, reproduza o comportamento, registre o teste que falha, corrija a causa e execute a regressão. Siga o caminho completo do gesto até o áudio e a restauração do projeto. Confira também o percurso inverso, da automação do host até a posição exibida pelo controle. Diferencie o que foi medido, as hipóteses e o que continua pendente.

## Ambiente e organização

- O ambiente testado foi Windows 11 x64, Ryzen 7 5700X, RTX 4060 de 8 GB, 32 GB de RAM, REAPER 7.86, Visual Studio 2026, CMake e JUCE 9.0.7 global em `C:/JUCE`. Linux e macOS continuam sem validação.
- Execute os comandos na raiz. Use caminhos relativos para os recursos. CPU e CUDA compartilham o identificador VST3. Instale somente uma variante por vez. O build não altera a instalação global.
- Preserve a [separação de responsabilidades](architecture.md). `PluginProcessor` adapta o ciclo de vida do host, `Parameters` mantém o contrato APVTS, `DSP` coordena o sinal, `Neural` executa os modelos e `UI` compõe o editor. Mantenha classes pequenas e testes separados. Evite concentrar a implementação no processador ou no editor.
- Consulte [licenças](licenses.md), [avisos de terceiros](../THIRD_PARTY_NOTICES) e [LICENSE](../LICENSE). O código e os pesos próprios usam AGPL-3.0-only. Confira separadamente as permissões de dados, pesos, arte, SDKs e redistribuição. O protótipo CUDA foi preparado para uso local.

## Interface gráfica

Antes de qualquer intervenção gráfica, confirme que existe `assets/Borato-NT1-Vector-Master.svg`. É a fonte visual oficial, com viewBox 1659 × 948. Preserve o arquivo, os IDs, a hierarquia, os materiais, a iluminação e a tipografia. Não redesenhe o painel nem incorpore os componentes móveis ao fundo.

O pipeline em `tools/generate_ui_assets.py` separa as camadas em PNGs 1× e 2× e produz `assets/generated/layout-manifest.json`. A geração ocorre durante o desenvolvimento. O CMake incorpora os recursos e verifica o hash do mestre. Inkscape perdeu legendas ativas e símbolos de Power com o filtro `txt-glow-warm` nos ensaios anteriores. Verifique a visibilidade de todas as teclas ao regenerar.

Use os pivôs e transforms do manifesto. Nos oito knobs, gire apenas o corpo entre −135° e +135°. Escala, sombra e reflexo ficam fixos. Preserve as sombras projetadas dos carretéis, o recorte dos ponteiros dos VUs e a ordem de composição do vidro. Os VUs recebem níveis do DSP. O display matricial mostra o modelo, valores temporários e o estado da solicitação de GPU. Compare o [mestre renderizado](../validation/master@1x.png), a [captura JUCE](../validation/standalone@1x.png), o [painel automatizado](../validation/automation.png) e a [GPU ativa](../validation/gpu.png).

## Pesquisa, modelos e processamento

- A [reprodução da pesquisa DAFx 2023](neural-models.md) foi parcial. Foram executadas inferências em WAV com checkpoints de pesquisa. A divergência no experimento Akai ficou documentada. O sistema completo de difusão e os resultados perceptuais do artigo continuam sem reprodução integral. Os checkpoints externos ficaram fora da distribuição.
- Foram avaliadas GRUs de 16, 32, 64 e 128 estados e perdas temporais e espectrais. A versão atual usa seis GRUs próprias de 16 estados com projeção linear, treinadas com MAE usando CHOWTape 2.11.4 como professor. A aproximação é do simulador. O estudo com gravações de Akai 4000D permanece separado. Consulte o [treinamento](training.md), `ML/`, `Models/Manifest/` e `Models/Weights/`.
- Existem pares de perfis 3,75 e 7,5 IPS para 44,1, 48 e 96 kHz. Outras taxas passam a seco. Cada canal mantém estado recorrente independente entre buffers. Os dois perfis acompanham a entrada para permitir transição de velocidade. A inicialização usa 8.192 amostras de silêncio. A equivalência PyTorch/C++ é verificada com vetores de referência. Não execute um modelo em outra taxa ou com oversampling sem validar o comportamento temporal.
- A cadeia aplica ganho de entrada, Drive, GRU, correção condicionada de Bias, transporte com atraso fracionário, Wow, Flutter, compensação de Drive, Hiss, Mix, ganho de saída e bypass alinhado. Os controles têm rampas de 20 ms. Preserve a [segurança em tempo real](realtime-safety.md). Evite alocações, arquivos, parsing, locks, logs síncronos e chamadas de driver em `processBlock()`.
- Mantenha os IDs `inputDb`, `driveDb`, `bias`, `mix`, `outputDb`, `wow`, `flutter`, `hiss`, `tapeSpeed`, `quality` e `bypass`. A versão XML é 3 e o versionHint JUCE permanece 2. Preferência de backend, dispositivo e modelo ficam separados dos parâmetros automatizáveis. HQ permanece desabilitado até existir outro modelo de qualidade validado.

## Falhas corrigidas na versão 0.3.0

**Bias.** A versão anterior bloqueava o slider e a automação, ignorava o parâmetro no DSP e restaurava o centro em todo preset. Um teste antigo exigia que o slider permanecesse desativado. Hoje `ML/calibrate_bias.py` ajusta a diferença para o centro do CHOWTape em cinco posições por perfil. `BiasResponse` usa 12 características causais por canal e interpola as respostas. A posição 0,50 preservou o áudio anterior nos seis perfis testados. Estados antigos migram para o centro e a versão 3 restaura o valor salvo. A resposta é uma aproximação aprendida, sem calibração de corrente em uma máquina física.

**CPU/GPU.** O clique antes salvava a preferência e dependia da próxima preparação do áudio. O teste já começava com GPU selecionada. Agora o worker aceita a troca após o início do processamento. O indicador acompanha o consumo de resultados válidos. Três pontos sinalizam espera e CPU indica fallback em falha de inicialização. A seleção de um dispositivo inválido e a recuperação sem reiniciar o áudio foram testadas.

**Latência e contagem.** A [variante CUDA](gpu-backends.md) reserva 512 a 1.408 amostras de PDC por preparação, inclusive em CPU. Com máximo de 256, são 640 amostras. A variante exclusiva de CPU informa zero. A fila processa lotes de 128 e usa uma previsão CPU alinhada em caso de atraso ou divergência. A CPU continua executando a inferência completa, portanto ainda não há ganho de CPU demonstrado. O render offline usa CPU. Corrigiu-se também a subcontagem de atrasos quando uma posição da fila estava ocupada.

## Como repetir a validação

Prepare o ambiente Python indicado no README e em [training.md](training.md). O script de revisão aceita `-Python` e `-VisualPython` para indicar os executáveis com dependências de ML e Pillow. Execute as variantes em sequência porque compartilham a pasta de evidências. Use `-Reaper` para criar instâncias isoladas com configuração em `build/host`. A variante CUDA requer toolkit 13.4 e hardware compatível.

~~~powershell
cmake -S . -B build/cpu -A x64 -DNT1_CUDA=OFF
cmake --build build/cpu --config Release --parallel 6
.\Tests\review.ps1 -Reaper

cmake --preset windows -DNT1_CUDA=ON
cmake --build --preset release
.\Tests\review.ps1 -Cuda -Reaper
~~~

Os VST3 e Standalone ficam sob `BoratoNT1_artefacts/Release` em cada pasta de build. `tools/package_cpu.py` monta e verifica o pacote local de CPU. A CI Windows está em `.github/workflows/windows.yml`. A existência do fluxo de CI não comprova uma execução remota.

### Evidência registrada

| Ensaio | Resultado observado na rodada de referência |
|---|---|
| Compilação e CTest | VST3 e Standalone em ambas as variantes. Passaram 2 testes CPU e 4 CUDA no ambiente local. |
| Interface | [32 arrastos](../validation/gestures.csv) em quatro tamanhos, escrita pelo host e comparação visual 1× e 2× por software. Os eventos foram injetados no editor JUCE isolado. |
| REAPER | [Envelope de Bias](../validation/reaper.json) com três patamares. Diferença máxima de 5,96 × 10⁻⁸ frente ao Pedalboard nos trechos estáveis. |
| GPU | [Duas trocas de ida e volta](../validation/switch.txt) no Standalone. A [rodada final](../validation/pipeline.csv) consumiu 3.465 tarefas CUDA sem perda de prazo no callback. Uma [rodada anterior](../validation/pipeline-before-counter-fix.csv) registrou atrasos. |

## Prioridades em aberto

1. Confirme a versão efetivamente carregada pelo usuário. Exercite arrastos rápidos e simultâneos, escrita e leitura de automação, fechamento e reabertura do editor, presets e restauração de projetos no REAPER.
2. Faça testes prolongados com 1, 4, 8, 16 e 32 instâncias. Varie buffer, taxa, canais e dispositivo. Registre memória, threads, prazos, atrasos, divergências, continuidade do estado e alinhamento dry/wet. Diferencie cliques no editor JUCE isolado de interação real na janela da DAW.
3. Teste falhas do backend e recuperação sob carga. Só anuncie aceleração após medir redução de custo em CPU com continuidade de áudio e PDC estável.
4. Avalie aliasing, transientes, harmônicos e generalização com novas fontes independentes. O conjunto de teste a 96 kHz já influenciou um ajuste anterior. Faça escuta crítica humana antes de recomendar produção. Não trate estimativas de risco como probabilidades medidas.

Ao encerrar cada incremento, informe quais testes foram executados, onde estão as evidências, quais defeitos persistem e qual versão foi efetivamente testada ou instalada.
