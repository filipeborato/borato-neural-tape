# NT-1 0.3.0 · resultados locais

Os testes do CMake passaram nos dois builds x64. CPU teve dois testes, CUDA teve quatro. A prova inclui a criação do editor JUCE, processamento isolado e um render VST3 no REAPER. Windows 11 Pro, Ryzen 7 5700X, RTX 4060 8 GB, driver 621.14. Linux e macOS não foram testados.

## Áudio

O [log do REAPER 7.86](../validation/reaper.txt) identifica o NT-1 no índice zero, 11 parâmetros JUCE e controles adicionais do host. O [render](../validation/audio/reaper.wav) tem 480.000 quadros estéreo a 48 kHz, Mix 1, CPU, 7,5 IPS e PDC compensado. O REAPER informou zero na variante CPU e 1.408 amostras na variante CUDA. A [comparação](../validation/reaper.json) mediu diferença máxima de 5,96 × 10⁻⁸ frente ao mesmo WAV processado por Pedalboard. O pico da saída foi 0,4291. O render usou configuração temporária da DAW e o caminho VST3 do build. Repeti o ensaio apontando para a variante CPU sem CUDA e para a variante com CUDA em modo CPU. Os dois renders tiveram os mesmos valores de pico e erro. Não houve instalação global.

O [programa de prova](../validation/audio/dry.wav) reúne rampa senoidal, sweep logarítmico, ruído rosa, frase de sintetizador com baixo e percussão e impactos sintetizados. O arquivo nt1.wav aplica a escala de audição depois de processar. Em reaper.wav a DAW recebe o arquivo dry.wav já atenuado. Por ser não linear, a rede responde de forma diferente. Os sinais reservados [entrada](../validation/audio/source.wav), [professor](../validation/audio/teacher.wav) e [rede](../validation/audio/prediction.wav) usam a mesma escala após a geração.

| Hz | IPS | ESR contínuo | THD dB | IM3 dBc | H3 dobrado dBc |
|---:|---:|---:|---:|---:|---:|
| 48000 | 7.5 | 0.0674 | -35.2 | -53.6 | -33.8 |
| 48000 | 3.75 | 0.0338 | -35.8 | -44.2 | -34.7 |
| 44100 | 7.5 | 0.0581 | -34.6 | -44.5 | -33.6 |
| 44100 | 3.75 | 0.0463 | -34.8 | -46.5 | -31.9 |
| 96000 | 7.5 | 0.0954 | -35.8 | -45.3 | -37.5 |
| 96000 | 3.75 | 0.0628 | -36.7 | -42.3 | -38.6 |

[Dados brutos](../validation/audio/metrics.json). THD usa harmônicos 2…20 de 997 Hz com amplitude 0,5. THD+N usa o restante do espectro excluindo DC e fundamental. IM3 mede 700 Hz para entrada em 1.000 e 1.300 Hz. A última coluna mede a componente rebatida do terceiro harmônico de um sinal a 0,17 × Fs − 3 Hz. É uma sonda de aliasing, sem estimativa integral. O ganho foi medido em quatro amplitudes. O impulso teve pico na amostra zero e a diferença máxima entre partições de 64 e 1.024 foi zero nas seis configurações. Em 96 kHz, aumentar contexto para 384 e treino para 4.000 passos reduziu o ESR contínuo a 3,75 IPS de 0,216 para 0,063. O conjunto de teste já havia sido inspecionado antes desse ajuste. Uma avaliação final independente exige novas fontes.

![Análise de áudio](../validation/audio/analysis.png)

## Desempenho

- [CPU puro](../validation/cpu-only.csv), [CPU na compilação CUDA](../validation/cpu.csv) e [revisão do callback](realtime-safety.md).
- [Paridade dos seis modelos](../validation/shipped.csv) com erro absoluto máximo de 1,014 × 10⁻⁶, abaixo de 5 × 10⁻⁵. [Candidatos](../validation/neural.csv) e [testes de perdas](../validation/loss-probes.csv).
- [Variante /arch:AVX2](../validation/avx2.csv) compilada com MSVC /O2 e o mesmo loop SSE2 explícito. Em 256 amostras estéreo esta compilação não mostrou vantagem consistente que justificasse exigir AVX2. O build padrão usa SSE2 em x64.
- [Execução e limitações da GPU](gpu-backends.md). O atraso medido pelo impulso corresponde ao PDC reservado nos testes. A fila usa CPU redundante.

## Revisão dos controles

| Falha observada em 0.2.0 | Correção e prova em 0.3.0 |
|---|---|
| Alta. Bias bloqueado no editor, excluído da automação e da cadeia, restaurado sempre no centro. A diferença RMS nos extremos era zero. | [Regressão condicionada](training.md#calibração-do-bias), rampa, preservação de estado e [comparação VST3 com Python](../Tests/test_controls.py). O sinal de teste no centro coincidiu amostra por amostra com o da versão anterior nos seis perfis. |
| Alta. Clique em GPU após preparar o áudio salvava a preferência com zero tarefas executadas. | Worker atende a seleção ao vivo. [Dois ciclos de ida e volta](../validation/switch.txt) após iniciar em CPU no Standalone a 48 kHz, 256 amostras por bloco e 640 de PDC. [Captura com GPU ativa](../validation/gpu.png). |
| Média. A fila esquecia resultados pendentes quando um slot estava ocupado. | Cada lote após a partida deve ser consumido ou registrado como atraso. [Teste da contagem](../Tests/Pipeline.cpp) em mono e estéreo, queda para CPU com dispositivo inválido e recuperação sem nova preparação. |
| Média. Os testes antigos chamavam diretamente os callbacks dos botões e aceitavam Bias desativado. | [Eventos de mouse JUCE](../Tests/Interaction.h) com verificação do componente sob o ponto, [32 arrastos](../validation/gestures.csv) e escrita de volta pelo host. Testes de Power, IPS, STD, bloqueio de HQ, tamanho e [rotação dos oito knobs](../validation/automation.png). |

O [envelope no REAPER](../Tests/reaper.lua) aplica 0,50, 0 e 1 em três trechos consecutivos. No [WAV automatizado](../validation/audio/automated.wav) a maior diferença em relação ao Pedalboard foi de 5,96 × 10⁻⁸ nos trechos estáveis de cada patamar. Excluem-se 250 ms de cada margem para não confundir a rampa e o agendamento da DAW com o valor em regime. O ensaio de troca CUDA executa áudio no processador do Standalone. O render offline no REAPER usa CPU. Os testes de mouse injetam eventos nos componentes do editor JUCE isolado. Não movimentam o cursor na sessão do usuário.

## Painel

O [SVG renderizado](../validation/master@1x.png) foi comparado à pose de referência em [1×](../validation/standalone@1x.png) e [2×](../validation/standalone@2x.png). Os knobs estão no meio e os ponteiros a −16,2°. Erro médio absoluto por canal de 0,2000 e 0,1841 em 255 no build CUDA. No build CPU, 0,2468 e 0,2305. As diferenças visíveis incluem teclas indisponíveis escurecidas, antialiasing e reamostragem fracionária. O teste 2× é por software. Veja [repouso](../validation/idle.png), [sinal](../validation/signal.png), [bypass](../validation/bypass.png) e [redimensionamento](../validation/resized.png). Os antigos window.png e window-next.png documentam a etapa gráfica inicial.

## Repetir medições

Use o ambiente de [treinamento](training.md) e o build principal em build. O script do REAPER abre uma nova instância com configuração em build/host. A primeira varredura de outros plugins pode demorar ou pedir interação. Feche somente o host descartável se houver um diálogo.

~~~powershell
build/ml/Scripts/python ML/analyse.py
.\Tests\review.ps1 -Reaper
.\Tests\review.ps1 -Cuda -Reaper
python tools/benchmark.py
~~~

A execução dos testes regrava os relatórios com a carga atual. O monitor nvidia-smi é opcional. Não foi feita escuta humana, sessão longa com hardware de áudio, teste de música comercial ou sons reais de campo, nem varredura de todas as DAWs. O material sintético permite repetir medições e preparar uma escuta A/B.
