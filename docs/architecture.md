# Decisões e critérios de entrega

O protótipo 0.1 reunia processamento, suavização, medição e parâmetros em Tape. Editor acumulava descompactação, desenho e ligação à automação. Os testes entravam por um include no fim da implementação. O desenho e o SVG foram conservados.

1. Tape adapta o ciclo de vida JUCE, os buses e o estado. O contrato APVTS tem IDs estáveis versionados e migração dos valores antigos. Não há garantia de religação automática de automações da DAW quando muda o ID.
2. A GUI recebe parâmetros, preferências e telemetria atômica. Artwork carrega as imagens compartilhadas. Editor organiza os controles, o transporte e a leitura no timer. Os testes vivem fora da GUI.
3. AudioEngine combina ganho, excitação compensada, GRU causal mono por canal, correção de Bias calibrada por perfil, transporte, ruído, mistura e saída. A tabela de vínculos em Controls.h associa cada alvo ao mesmo campo usado pela suavização. Um modelo só opera na taxa para a qual foi treinado. Preparação e reset têm contratos distintos.
4. Primeiro reproduzir RNN.predict em WAV e comparar com a publicação. Separar os checkpoints de pesquisa dos pesos distribuídos. Gerar dados independentes com CHOWTape, sem modulação ou ruído. Avaliar generalização fora do treino e o custo da recorrência antes de escolher a largura. Não alegar equivalência ao Akai.
5. INeuralBackend encapsula preparação, reset, inferência, latência, capacidades e estado. Aceitar o CPU após testar paridade PyTorch, partições, isolamento estéreo, silêncio, PDC, automação e custo por bloco. Medir CUDA separadamente antes de conectar uma fila ao plugin. Preferência não prova execução.
6. Aceitar o plugin só após build, capturas 1x/2x, render em host real e medições verificáveis. Auditar falhas de prazo e fazer escuta humana antes de recomendar produção.


## Responsabilidades atuais

| Camada | Responsabilidade | Prova |
|---|---|---|
| PluginProcessor | Adaptar buses, estado XML, bypass do host e PDC | Tests/Processing.cpp e Tests/reaper.lua |
| Parameters | Criar o layout, migrar a versão 1, capturar valores para áudio | Tests/Processing.cpp |
| DSP | Suavizar alvos e processar o transporte, ruído, mix e níveis | Tests/Processing.cpp e ML/analyse.py |
| Neural | Carregar recursos validados, manter estado por canal e perfil, coordenar CPU e lotes opcionais | Tests/Neural.cpp, Tests/Cuda.cpp e Tests/Pipeline.cpp |
| PluginEditor e UI | Compor painel, desenho por camadas, medidores e controles nomeados | Tests/Validation.cpp, Tests/Interaction.h e tools/validate_ui_assets.py |
| ML | Gerar pares, validar pilotos, treinar e exportar tensores e vetores | Tests/test_alignment.py e resultados em validation |

A inferência CPU implementa o contrato causal por amostra. A GPU recebe tarefas de 128 amostras por um adaptador assíncrono separado. A política de atraso e recuperação pertence ao GpuPipeline. Uma interface síncrona de chamada ao driver por amostra violaria o orçamento de áudio. Não há fábrica extensível ou carregador JSON dinâmico. A biblioteca de pesos é determinada no build, com verificações de integridade no CMake e de tamanho em prepare.

A referência original conserva os quatro planos dos knobs. Artwork e Panel concentram o acesso aos assets. PanelButtons faz o vínculo dos botões sem índices numéricos no editor. A janela do plugin cuida do dimensionamento, dos attachments e da atualização a 30 Hz. Os testes ficam em unidades de compilação próprias. O alvo de produção pode ser compilado sem a entrada de validação.
