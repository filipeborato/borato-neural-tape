# Inferência neural e evidência

## Reprodução parcial

[Mikkonen, Wright, Moliner e Välimäki, DAFx 2023](https://arxiv.org/abs/2305.16862) separam a não linearidade com memória, a trajetória temporal e o ruído. O [código analisado](https://github.com/01tot10/neural-tape-modeling/tree/228b6e366d0d895e7562a3035fdbd5ff816c442f) usa uma GRU unidirecional com entrada de uma amostra, 64 estados e projeção linear sem skip nos experimentos examinados. A histerese é inferida pelo histórico de excitação. Um laço entrada-saída também pode vir de defasagem, portanto sua área isolada não comprova magnetização física.

No caminho supervisionado, a rede recebe um contexto inicial e o treino trunca o gradiente. O código de RNN usa 1.024 amostras para cada uma dessas etapas. O artigo usa Adam, taxa inicial 0,001, lotes de 32 e redução por platô. Há ESR e DCPreESR no script, outra rotina adversarial e checkpoints LogSpec. O piloto de 100 Hz permite desmodular a captura ou atrasar a predição no treino com uma linha diferenciável. A alternativa adversarial dispensa a trajetória pareada, com pior reprodução temporal nos exemplos relatados. Redes de difusão separadas geram a trajetória e o ruído. Os autores discutem diferenças em graves, componentes não lineares altas e suavização excessiva das trajetórias.

O diretório weights contém GRU e DiffDelGRU, variantes da perda, seletores BEST, best.pth e, em várias execuções, running.pth. Também há noise-73000.pt e dois modelos de trajetória. Os checkpoints usados localmente constam em [reproduction.json](../validation/reproduction.json). Executei RNN.predict original com o seletor DCPreESR em WAVs do repositório, sob PyTorch CPU 2.8.0. São 1.024 zeros iniciais e blocos de 2.048. A [página da Aalto](https://research.spa.aalto.fi/publications/papers/dafx23-neural-tape/) aponta para exemplos normalizados. Não assumi amplitudes iguais entre arquivos publicados.

| Ensaio | Referência | Correlação | ESR bruto |
|---|---|---:|---:|
| EXP1A, 5 WAVs | CHOWTape Supervised-I | 0,949…1,000 | 0,089…0,452 |
| EXP2, 5 WAVs | Akai Supervised 1 com atraso e ruído | −0,189…0,002 | 2,071…2,370 |

A comparação usa o trecho comum começando em zero. No EXP2 a predição publicada também tem comprimento diferente. Esses valores mostram a divergência do núcleo isolado. Não reproduzi todo o gerador de difusão, a avaliação perceptual nem as tabelas do artigo.

## Seleção própria

[RTNeural](https://github.com/jatinchowdhury18/RTNeural) suporta GRU, modelos estáticos e opções de vetorização. Para esta única operação escolhi matrizes C++ de dimensão fixa e vetores de referência do PyTorch. A separação de treino, modelo serializado e estado por instância segue o princípio usado no [NAM](https://github.com/sdatkinson/neural-amp-modeler) e no [Core](https://github.com/sdatkinson/NeuralAmpModelerCore). O formato não carrega arquivos NAM. LSTM, WaveNet, TCN e condicionamento ficam como estudos posteriores. Não há dados que justifiquem substituir a GRU nesta versão.

O ensaio inicial usa uma única semente, 300 passos, 48 kHz, 7,5 IPS e ESR. A tabela de tempo mede uma GRU estéreo isolada em 256 amostras. O plugin executa dois perfis por canal. Ver [microbenchmark](../validation/neural.csv) e [rodada concorrente](../validation/neural-loaded.csv).

| Estados | Parâmetros | ESR teste | p50 µs | p99 µs |
|---:|---:|---:|---:|---:|
| 16 | 929 | 0,0606 | 209 | 232 |
| 32 | 3.393 | 0,0532 | 435 | 450 |
| 64 | 12.929 | 0,0539 | 1.128 | 1.232 |
| 128 | 50.433 | 0,0589 | 3.243 | 3.397 |

A comparação de perdas usou 16 estados. O critério de seleção em validação foi ESR + 0,02 × MR-STFT. Venceu MAE com 0,0253. O treino com ESR obteve 0,0288, MSE 0,0290, convergência espectral 0,0313, a combinação 0,0331 e MR-STFT isolada 0,1479. Não é uma busca fatorial completa. [Sondas independentes](../validation/loss-probes.csv) registram fase, terceiro harmônico, compressão, ataque e área orientada do laço a 50 Hz. A perda espectral isolada aproximou H3 e errou bastante o transiente. MAE ainda subestimou H3 em cerca de 9,45 dB no ensaio curto. Não há equivalência perceptual demonstrada.

## Contrato binário

Os seis manifestos em Models/Manifest identificam perfis, versão, SHA-256 do arquivo binário, taxa, normalização, canais e procedência. O CMake valida o par e incorpora pesos little-endian float32. A ordem é matriz de entrada, recorrente transposta, dois vieses, projeção e viés final. Os portões seguem reset, atualização e candidato. O reset multiplica o termo recorrente do candidato já somado ao viés recorrente. CPU usa aproximação racional de tanh e acumulação SSE2 em x64. A alternativa escalar fica disponível fora de SSE2. [Vetores](../Tests/Vectors) gerados de forma independente com torch.nn.GRU cobrem silêncio, impulso, seno e ruído. O limite absoluto é 5 × 10⁻⁵. A saída crua da célula é comparada antes do aquecimento do plugin.

O runtime calcula o ponto de repouso com 8.192 zeros na preparação e subtrai sua saída. Em 96 kHz, 1.024 zeros deixaram até 0,001135 de DC após o impulso. Cada taxa tem pesos próprios. Conversão e oversampling neural em tempo real ficam fora do caminho. A interpolação de fita é uma modulação criativa posterior, desativada no professor. Outras taxas passam a seco.
