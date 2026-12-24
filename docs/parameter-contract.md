# Contrato do estado 3

O host recebe parâmetros JUCE com versionHint 2. O versionamento do estado XML é independente desse identificador. O intervalo de valores abaixo é físico. O host automatiza o valor normalizado. As leituras de áudio usam ponteiros atômicos obtidos na construção. Cada alvo tem rampa linear de 20 ms, em ganho linear para os três controles em dB.

| ID | Faixa | Inicial | Semântica |
|---|---|---|---|
| inputDb | −12…+12 dB | 0 | Excitação na via processada |
| driveDb | −12…+12 dB | 0 | Ganho antes da GRU, ganho inverso após o transporte |
| bias | 0…1 | 0,5 | Resposta condicionada ao Tape Bias do CHOWTape, centro neutro |
| mix | 0…1 | 0,5 | Interpolação linear da entrada original com a via processada |
| outputDb | −12…+12 dB | 0 | Ganho após a mistura |
| wow | 0…1 | 0 | Atraso de 0 a 4 ms no máximo, frequência de 0,4 a 0,8 Hz |
| flutter | 0…1 | 0 | Atraso de 0 a 0,4 ms no máximo, nove vezes a frequência de wow |
| hiss | 0…1 | 0 | Branco uniforme independente por canal, pico de 0,001 a 100% |
| tapeSpeed | 0 ou 1 | 1 | 3,75 ou 7,5 IPS, transição entre dois históricos ativos |
| quality | STD ou HQ | STD | STD: GRU16 a 1×; HQ: GRU32 com oversampling 2× (não automatizável) |
| bypass | falso ou verdadeiro | falso | Power invertido, preserva PDC |

Com mix zero o ganho de saída permanece ativo. O bypass preserva a entrada original. O host pode oferecer controles próprios além do parâmetro Bypass do NT-1. Em HQ o caminho seco da mistura recebe a mesma resposta de fase do filtro polyphase IIR 2× para evitar filtragem pente.

## Compatibilidade

Presets antigos sem versão migram de input/output para inputDb/outputDb, drive de 0…100 para −12…12 dB, percentuais para 0…1, power para bypass invertido, speed para tapeSpeed e hq para quality. Em estados anteriores à versão 3, o Bias fica em 0,50 para preservar o som. Em estados anteriores à versão 4, a qualidade migra para STD; a versão 4 preserva a escolha entre STD e HQ. Essa migração conserva posições, sem prometer a sonoridade do DSP anterior. Automações antigas armazenadas por ID na DAW podem precisar de nova associação. O formato rejeita árvores de outro plugin e versões futuras.

O XML persiste version, backend desejado, device, model (`nt1-chow-gru16-v1` ou `nt1-chow-gru32-hq-v1`) e opcionalmente `preset` separadamente do APVTS automatizável. O par de pesos é escolhido pela taxa do host (ou 2× em HQ) e o perfil por tapeSpeed. Não se serializam a memória da fita, o estado da GRU ou filas em andamento. O botão GPU pede CUDA e cliques adicionais percorrem os dispositivos enumerados. O worker atende ao pedido durante o uso, mantendo a latência anunciada na preparação. A DAW recebe a notificação de mudança de estado. CPU e GPU são preferências de sessão e ficam fora da lista de automação. A luz segue o caminho efetivo. Os tooltips descrevem a preparação e o fallback.
