# Borato Neural Tape NT-1

[Prompt de continuidade do projeto](docs/prompt-de-continuidade.md)

Versão 0.3.0 para avaliação no Windows x64. O plugin JUCE processa áudio mono ou estéreo com duas GRUs causais por canal. Os seis conjuntos de pesos foram treinados com o CHOWTape 2.11.4. O estudo com gravações do Akai 4000D permanece separado. A execução do plugin dispensa Python, servidor e GPU.

![Painel JUCE](validation/resized.png)

## Avaliar

Ouça [a entrada](validation/audio/dry.wav) e [o render do REAPER](validation/audio/reaper.wav). Para comparar com o professor na mesma escala, use [excitação](validation/audio/source.wav), [CHOWTape](validation/audio/teacher.wav) e [NT-1](validation/audio/prediction.wav). Os dois grupos usam sinais diferentes. Veja [resultados e limites](docs/results.md).

Use 44,1, 48 ou 96 kHz. As demais taxas passam a seco. Comece com volume baixo e ajuste Mix para 1 ao ouvir a via processada. O Bias reage ao arrasto e à automação. Em 0,50 preserva o sinal original da GRU. O modo **STD** executa a GRU16 na taxa nativa e o modo **HQ** ativa oversampling 2× (polyphase IIR) com modelos **GRU32** dedicados (88,2, 96 e 192 kHz) para redução de aliasing.

Use a variante CUDA para trocar entre CPU e GPU durante o áudio. O display mostra três pontos até receber áudio válido da placa e indica CPU em falha de inicialização. O botão aceso segue o processamento efetivo. A versão CUDA mantém inferência de segurança na CPU e reserva de 512 a 1.408 amostras de PDC mesmo em CPU. Para latência zero, use o build exclusivo de CPU. As duas variantes mantêm a mesma identificação VST3.

## Revisão automatizada

Após compilar, execute a partir da raiz. A opção `-Reaper` usa instâncias de teste com configuração em build/host e valida o caminho carregado antes de renderizar. Omitir essa opção limita o ensaio ao Standalone e ao VST3 em Pedalboard. Execute as variantes em sequência porque compartilham a pasta de capturas. Ajuste `-Python` e `-VisualPython` para apontar respectivamente ao Python com as dependências de ML e ao Python com Pillow.

~~~powershell
.\Tests\review.ps1 -Reaper
.\Tests\review.ps1 -Cuda -Reaper
~~~

Veja os [gestos testados](validation/gestures.csv), as [trocas de backend](validation/switch.txt), o [painel em GPU](validation/gpu.png), a [automação](validation/automation.png) e o [render com envelope de Bias](validation/audio/automated.wav).

## Compilar e testar

Ambiente local Windows 11, CMake 4.3.2, Visual Studio 2026, C++20, JUCE 9.0.7 em C:/JUCE. Os comandos partem da raiz. Use -DJUCE_DIR para apontar para outro checkout 9.0.7. Não há instalação automática. Copie o diretório .vst3 inteiro se for instalar. CPU e CUDA têm o mesmo identificador de plugin. Instale apenas uma variante.

~~~powershell
cmake -S . -B build/cpu -A x64 -DNT1_CUDA=OFF
cmake --build build/cpu --config Release --parallel 6
ctest --test-dir build/cpu -C Release --output-on-failure --timeout 120
~~~

O comando `python tools/package_cpu.py` cria e verifica o ZIP local com binários CPU, fontes, documentação, pesos e evidências. O JUCE é uma dependência externa para recompilar.

Os produtos CPU ficam em build/cpu/BoratoNT1_artefacts/Release, nas pastas Standalone e VST3. Para o experimento local com o CUDA Toolkit 13.4, MSVC e RTX 4060 use o preset abaixo. Os produtos ficam em build/BoratoNT1_artefacts/Release.

~~~powershell
cmake --preset windows -DNT1_CUDA=ON
cmake --build --preset release
ctest --preset release --timeout 120
~~~

O CTest ShippedModels compara os pesos distribuídos com os vetores gerados no PyTorch. NeuralEquivalence aparece quando build/vectors existe na configuração. NT1Standalone cria uma instância isolada, verifica áudio, captura a GUI e grava os benchmarks. CudaCheck exige hardware disponível. Para retirar a instrumentação interna use -DBUILD_TESTING=OFF. A CI de CPU em [.github/workflows](.github/workflows/windows.yml) ainda não foi executada remotamente.

## Documentação

- [Arquitetura](docs/architecture.md) e [contrato APVTS e migração](docs/parameter-contract.md)
- [Presets e harness de validação](docs/presets.md)
- [Pesquisa e seleção do modelo](docs/neural-models.md) e [como treinar](docs/training.md)
- [GPU e PDC](docs/gpu-backends.md), [revisão de tempo real](docs/realtime-safety.md) e [validação](docs/results.md)
- [Licenças](docs/licenses.md), [AGPLv3](LICENSE) e [avisos de terceiros](THIRD_PARTY_NOTICES)

## Interface

O [SVG mestre](assets/Borato-NT1-Vector-Master.svg) permanece como fonte de verdade. Para regenerar os recursos, use Segoe UI no Windows. É uma etapa de desenvolvimento. Recompile depois de gerar.

~~~powershell
python -m venv build/venv
build/venv/Scripts/python -m pip install resvg-py==0.5.0 Pillow==12.2.0
build/venv/Scripts/python tools/generate_ui_assets.py
~~~

Para conferir a composição depois de compilar e executar o CTest, rode o comando abaixo.

~~~powershell
build/venv/Scripts/python tools/validate_ui_assets.py --standalone
~~~

## Camadas e coordenadas

O gerador valida IDs e hierarquia, mantém os ancestrais e as definições e oculta os demais ramos apenas na árvore em memória. O [manifesto](assets/generated/layout-manifest.json) registra a posição dos recortes em unidades do viewBox original. Os PNGs contêm as rotações iniciais. O editor aplica apenas a variação angular em torno de cada pivô global. As escalas e sombras dos knobs são pintadas antes dos sliders. O LookAndFeel gira o corpo entre −135° e +135° e aplica o reflexo fixo.

O transporte, as sombras projetadas, os arcos de brilho e os cubos com compensação de rotação permanecem fixos. A fita interna, as flanges e as aberturas acompanham a rotação. O ângulo dos VUs é interpolado a partir das marcas extraídas do SVG. A sombra e o ponteiro usam pivôs locais distintos, (187,5, 209,5) e (182, 205). O recorte arredondado é aplicado no JUCE, com o vidro por cima.

O CMake empacota os PNGs 1× e 2× e o manifesto em um recurso binário. O editor compartilha os assets decodificados entre instâncias. A seleção de resolução acompanha a escala física. Python, Inkscape e o SVG ficam fora do processamento do plugin.


O [Inkscape 1.4.4](validation/inkscape-buttons.png) perdeu os símbolos de Power e as legendas ativas com txt-glow-warm. [resvg](validation/resvg-buttons.png) e [Chromium](validation/chromium.png) preservaram esses detalhes. Os VUs usam a média retificada com resposta de 100 ms e 0 VU para uma senoide de pico −18 dBFS. Os carretéis são ilustrativos. O display mostra valores temporários e a indicação MODEL 01 da família carregada. O backend e o estado de preparação podem ser consultados sobre as teclas CPU e GPU.
