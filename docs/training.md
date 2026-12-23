# Reproduzir experimentos no Windows

Execute os comandos na raiz. A reprodução usou Python 3.12.10 em ambientes locais, PyTorch 2.8.0 CPU para o código da publicação e cu128 para treino. O environment.yaml original usa conda e CUDA 11.7 e não fixa o conjunto inteiro. Reproduzi o caminho de inferência com dependências atualizadas. Não executei o ambiente histórico completo nem o treino de difusão.

~~~powershell
git clone https://github.com/01tot10/neural-tape-modeling build/research
git -C build/research checkout 228b6e366d0d895e7562a3035fdbd5ff816c442f
uv venv build/ml --python 3.12
uv pip install --python build/ml/Scripts/python.exe --extra-index-url https://download.pytorch.org/whl/cu128 --index-strategy unsafe-best-match -r ML/windows-cu128.lock
$python = 'build/ml/Scripts/python.exe'
& $python ML/reproduce.py
~~~

Para CPU use ML/requirements.txt com o índice de wheels CPU do PyTorch. A instalação alternativa usada em build/data para reproduzir RNN.predict tinha torch e torchaudio 2.8.0+cpu, NumPy 2.2.6, SciPy 1.15.3, SoundFile 0.13.1 e librosa 0.11.0. ML/reproduce.py seleciona automaticamente o dispositivo. Os vetores de inferência usam weights_only=True. Mantenha o checkout de pesquisa no hash indicado e revise o código antes de executá-lo. Resultados locais em build/reproduction e indicadores em validation/reproduction.json.

## Treino sintético

O [release Windows 2.11.4](https://github.com/jatinchowdhury18/AnalogTapeModel/releases/tag/v2.11.4) foi extraído localmente com innoextract 1.9. Copie o binário interno CHOWTapeModel.vst3 de Contents/x86_64-win para build/CHOWTapeModel.vst3. O script verifica SHA-256. A configuração aplicada e o alinhamento medido por impulso estão em [teacher.json](../validation/teacher.json). NR8 e oversampling linear do professor são parte da geração do alvo. As perdas de reprodução ficam ligadas. Desliguei modulação, tone e degradação para separar mecanismos.

~~~powershell
& $python ML/teacher.py
& $python ML/train.py ablation --steps 300
& $python ML/compare_losses.py
& $python ML/train.py profiles --loss mae --steps 3000
& $python ML/train.py pair --profile 96000-7.5 --loss mae --context 384 --steps 4000
& $python ML/train.py pair --profile 96000-3.75 --loss mae --context 384 --steps 4000
& $python ML/export.py
~~~

Cada perfil usa dez fontes de quatro segundos no treino e fontes separadas de quatro segundos em validação e teste. As sementes são 0–9, 100 e 200. Só se escala a excitação antes da captura. O treino usa 48 janelas por passo, contexto de 64 ou 384 amostras sem gradiente, mais 320 amostras de perda, Adam, clipping de gradiente em 1 e scheduler cosseno. A validação usa até 96 janelas de 1.024. O relatório por execução cobre todas as janelas inteiras de teste e exclui 64 amostras iniciais de cada. A avaliação VST3 mede também o arquivo contínuo. Diferenças numéricas entre versões e hardware são possíveis.

O comando de exportação acima grava candidatos em build/vectors. Para substituir os seis modelos, manifestos e vetores oficiais use explicitamente ML/export.py --publish. Reconfigure o CMake, compile novamente e rode CTest. Os arquivos de teste binários em Tests/Vectors permitem conferir a versão distribuída sem Python.

## Dados físicos

O [dataset](https://zenodo.org/records/8085482) distingue Akai 4000D, Maxell e Scotch, 3,75 e 7,5 IPS, uma captura Scotch a 192 kHz e variantes CHOWTape com ou sem transporte. A pesquisa local usou somente Maxell 7,5 IPS a 44,1 kHz. Foram obtidos os primeiros 3.033.886.720 bytes de um arquivo de 11,5 GB. A opção --subset valida o SHA-256 desse prefixo observado localmente. Sem a opção, o script retoma o download e exige o MD5 do arquivo completo publicado. O arquivo CHOWTape de 9,5 GB não foi baixado.

~~~powershell
& $python ML/datasets.py AKAI 'AKAI_IPS[7.5]_MAXELL' --subset
& $python Tests/test_alignment.py
& $python ML/train.py pair --profile 'AKAI_IPS[7.5]_MAXELL-44100' --loss mae --steps 3000
& $python ML/export.py
~~~

São usados 30 s do primeiro par completo por split, com identificadores 1 de treino, 2 de validação e 3 de teste. Os picos no canal direito criam uma função tempo de entrada → tempo gravado. A interpolação reamostra a saída esquerda e recorta as bordas sem piloto. Um intervalo de 882 amostras exigiu repor um pulso intermediário. Lacunas ambíguas falham. A primeira correspondência pressupõe que não faltem pulsos iniciais. Não se desserializam trajetórias pickle. O alinhamento forneceu correlações entrada/alvo de 0,886, 0,898 e 0,933. A checagem de duplicatas exatas complementa os splits oficiais, sem detectar reedições do mesmo conteúdo.

O experimento físico obteve ESR 0,0161 e MR-STFT 1,328 em janelas de teste. A identidade acústica de um Akai completo requer mais material, validação contínua e escuta. O checkpoint experimental fica em build/runs. Nenhum som do Zenodo ou checkpoint de terceiros entra no pacote.


## Calibração do Bias

Execute `python ML/calibrate_bias.py` na raiz com o professor acima. O ajuste regrava Models/Bias.inc e [validation/bias.json](../validation/bias.json). O script mede o atraso de cada perfil por impulso e grava a mesma excitação com Tape Bias em 0, 0,25, 0,50, 0,75 e 1. Os pares mantêm a escala de entrada. Para cada posição o alvo é a diferença da saída do professor em relação ao centro. As sementes 11, 12 e 13 geram o ajuste. A 211 fica reservada para avaliar o resultado.

O modelo condicionado nt1-chow-bias-v1 usa uma regressão regularizada com 12 características causais. A entrada u fica limitada a ±1,4. As bases são u, u/(1+8u²) e u/(1+80u²), diretas e filtradas por três filtros de primeira ordem com coeficientes de atualização 0,7, 0,15 e 0,025. Cada canal tem memória independente. Interpolam-se previsões adjacentes por posição e por velocidade. O centro tem coeficientes nulos e a memória acompanha a entrada mesmo nessa posição. O resultado é somado à saída da GRU antes do transporte na mesma amostra compensada, tanto em CPU quanto em CUDA.

A razão entre a energia do erro e a da mudança do professor variou de 0,2804 a 0,6358 nas 24 posições não centrais de teste. O valor de referência ao ignorar o Bias seria 1. Essa métrica avalia apenas a diferença de Bias. A aproximação reproduz parte da variação do simulador, sem calibração física de corrente ou medição de Bias em um Akai real. `Tests/test_controls.py` compara a correção do VST3 à referência Python, incluindo pontos interpolados. O coeficiente ajustado é distribuído junto aos modelos próprios sob a licença do projeto.
