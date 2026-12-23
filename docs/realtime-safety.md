# Revisão de tempo real

## 1. Veredito geral

Aceitável para avaliação controlada na CPU. A GPU permanece experimental. A evidência é de execuções curtas no Windows 11 Pro, Ryzen 7 5700X e RTX 4060. Não há certificação para produção ao vivo.

## 2. Problemas críticos

O atraso fixo original do protótipo CUDA foi insuficiente para blocos de 1.024. A correção dimensiona a fila na preparação, mantém margem de três tarefas e escolhe CPU alinhada em resultados tardios. Nenhuma espera do driver acontece em processBlock. A consulta de kernel tem prazo de 500 ms no worker. Não há garantia de limite rígido para cópias síncronas, liberação de recursos ou destruição do worker se o driver travar. A preparação e a destruição pertencem ao ciclo de vida externo ao callback.

## 3. Problemas importantes

O aquecimento foi aumentado de 1.024 para 8.192 amostras após identificar offset residual em 96 kHz. Com entrada extrema, a excitação é limitada a ±2 na via neural. A mistura e o ganho de saída podem ultrapassar 0 dBFS. Não há limiter de saída. Monitorar com margem. O teste de folds de terceiro harmônico ainda mostra aliasing. A GRU não recebe oversampling adicional.

## 4. Hipóteses a validar

A medição não cobre pausas longas do agendador, DPCs, carga de uma sessão de mixagem, interrupções do driver, todos os hosts ou escuta cega. A ausência de locks e alocações explícitas no loop foi revista no código. Não foi usado rastreador de heap, ASan ou TSan. A estabilidade acústica além da faixa treinada requer audição. Uma automação de host muda os alvos no início de cada callback, por isso a comparação de partições usa parâmetros fixos.

## 5. Ajustes aplicados

Valores dos controles são lidos por ponteiros atômicos. As rampas usam 20 ms. A correção de Bias tem 12 características por canal em memória fixa. O histórico continua ativo na posição central. O atraso da variante CUDA abrange sinal seco, previsão de segurança, correção de Bias e os parâmetros da mesma amostra. A troca de dispositivo acontece no worker. A verificação de erro valida os dois canais antes de aplicar a saída da GPU ao quadro. Não há carregamento de modelos, strings, consulta de arquivo, logging, criação de dispositivo, mutex ou espera explícita no loop de processamento. As camadas gráficas e a descompactação pertencem à GUI. Reset restaura estado de repouso por canal, fase, atraso e sementes. Ruído zero não adiciona energia. As superfícies do modelo e os buffers do worker permanecem privados.

## 6. Testes

[CPU sem CUDA](../validation/cpu-only.csv) cobre mono e estéreo, uma e duas instâncias em série, três taxas e cinco tamanhos de buffer. São dez blocos de aquecimento e cem medidos por condição. Entre 6.000 chamadas de cadeia medidas houve zero prazos excedidos. O pior bloco ocupou 43,85% da sua janela. A 48 kHz, 256 amostras, estéreo, uma instância, a média foi 411 µs e p99 foi 448 µs para prazo de 5.333 µs. A ocupação é tempo decorrido dividido pelo prazo, não percentual do processador inteiro. Não foi medido dropout da interface de áudio.

O executável de teste confere partições variáveis, entrada não finita, canal silencioso, memória entre buffers, reset, impulso, controles nos limites, estado, migração e captura gráfica. O build adicional mede CUDA contra CPU, solicita dispositivo inválido e testa PDC. As saídas de avaliação estão no [relatório](results.md). Repita testes prolongados em máquina com a sessão da DAW antes de definir o orçamento por faixa.

## 7. Código revisado

[Adaptador JUCE](../Source/PluginProcessor.cpp), [cadeia](../Source/DSP/AudioEngine.cpp), [GRU](../Source/Neural/Gru.h), [fila](../Source/Neural/GpuPipeline.cpp), [worker e kernel](../Source/Neural/CudaDevice.cu). A renderização offline usa o indicador isNonRealtime fornecido pelo host. A saída da CPU permanece válida mesmo se o host não o marcar, mas só o caminho offline explícito exclui a variação de arredondamento CUDA.
