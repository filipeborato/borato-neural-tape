# Licenças e publicação

A escolha de trabalho para o código novo e os pesos próprios é [AGPL-3.0-only](../LICENSE), alinhada à [opção aberta do JUCE](https://juce.com/get-juce/) e ao arquivo de licença da instalação 9.0.7. A versão compilada não autoriza tratá-la como software fechado. Ao distribuir binários, fornecer o código correspondente e os scripts de construção da versão, preservar avisos, verificar a seção 13 para aplicações modificadas que interajam via rede e conferir os termos de cada componente. Não houve publicação externa. A titularidade da arte fornecida e as permissões de distribuição dos recursos visuais precisam de confirmação pelo mantenedor antes de publicar. Nenhuma fonte Segoe UI foi empacotada.

| Componente | Uso e licença |
|---|---|
| [JUCE](JUCE-LICENSE.md) | 9.0.7, AGPLv3 ou licença comercial. Inventário [SPDX](JUCE.spdx.json) da instalação |
| [VST3 SDK](VST3-LICENSE.txt) | MIT na cópia desta versão do JUCE. Manter o aviso Steinberg |
| [ASIO](ASIO-LICENSE.txt) | Alternativa GPLv3 do SDK fornecido com o JUCE. Combinação GPLv3/AGPLv3 prevista na seção 13. Respectivos componentes preservam suas licenças |
| [neural-tape-modeling](neural-tape-MIT.txt) | Código MIT, checkout local para inferência. Não encontrei declaração separada para os pesos. Não são redistribuídos |
| [Zenodo 8085482](https://zenodo.org/records/8085482) | CC BY 4.0, atribuição e alterações em [THIRD_PARTY_NOTICES](../THIRD_PARTY_NOTICES). Não redistribuir gravações sem revisar direitos subjacentes |
| [CHOWTape](https://github.com/jatinchowdhury18/AnalogTapeModel) e [Pedalboard](https://github.com/spotify/pedalboard/blob/master/LICENSE) | GPLv3, executados externamente para treino e medições |
| PyTorch e torchaudio | BSD de três cláusulas, dependências CUDA sujeitas aos termos NVIDIA. Uso em Python |
| NumPy e SciPy | BSD de três cláusulas |
| SoundFile e libsndfile | BSD de três cláusulas e LGPL, respectivamente |
| [Auraloss](https://github.com/csteinmetz1/auraloss/blob/main/LICENSE), librosa, Matplotlib | Apache-2.0, ISC e licença Matplotlib baseada na PSF. Uso em desenvolvimento |
| resvg-py e Pillow | Ferramentas de geração gráfica, conferir também as licenças da árvore resvg e HPND do Pillow antes de redistribuir ferramentas |
| RTNeural, NAM e NAM Core | Referências BSD-3-Clause, MIT e MIT, respectivamente. Nenhum código ou modelo importado |
| GPU Audio SDK | [Repositório consultado](https://github.com/gpuaudio/gpuaudio-sdk/blob/4cde62009594e0f4f1db712d27be4fea8b0d06c8/LICENSE) sob CC BY-NC-SA 4.0. Restrição não comercial incompatível com distribuição geral pretendida. Excluído do build |
| CUDA Toolkit | [EULA e suplemento](https://docs.nvidia.com/cuda/eula/index.html). O build experimental liga cudart estático. A lista de redistribuíveis, condições de aplicação e restrições sobre outras licenças exigem revisão antes de qualquer distribuição. Não empacotar o SDK nem o driver |

As dependências de pesquisa e renderização ficam fora do VST3 CPU. O ZIP local de avaliação não substitui o pacote de fonte correspondente. Esta auditoria técnica não é uma autorização jurídica de lançamento.
