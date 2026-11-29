# Histórico de alterações

## 1.1.3

- A biblioteca de fábrica possui o armazenamento das bandas de cada preset. O teste de presets distingue falhas de frequência, intensidade, limiar e sidechain.

## 1.1.2

- Corrigida a compilação do teste de Split EQ no MSVC.
- Coeficientes temporais da dinâmica simples e espectral são preparados por bloco, com a mesma resposta do detector.

## 1.1.1

- A base de código do NX Audio volta a fornecer Track Overview com edição entre instâncias, mascaramento, EQ Match, Split EQ, dinâmica espectral IIR, Spectrum Grab, Freeze, All Pass, MIDI Learn e 38 presets de fábrica.
- Integração da dinâmica avançada do FABPRO-Q4, com controle de largura estéreo, 32 bandas, processamento VST3 em 32 e 64 bits e preset Flat adicional.
- Corrigidos IDs duplicados de Character e Split EQ que impediam a validação VST3 e afetavam a recuperação dos parâmetros.
- Natural Phase e Linear Phase aparecem como inativos porque o processador opera em IIR de latência zero.

## Histórico da base FABPRO-Q4

- Fonte original extraído do pacote e registrado em Git para permitir diffs e builds de CI.
- Entrada VST3 em 32 e 64 bits pelo mesmo caminho DSP sem estreitar amostras double.
- Preparação de estado para exclusão de bandas, restauração de sessão e A/B transferida para o início do bloco de áudio.
- Correção da sincronização do buffer de FFT e redução de recálculo no solo.
- Indicação de Zero Latency na interface para refletir o modo de processamento disponível.
- CTest com suíte original e testes do processador real. Workflow Windows x64 movido para a raiz reconhecida pelo GitHub Actions.
- Capacidade ampliada para 32 bandas com novos parâmetros anexados após os parâmetros legados e migração de sessões de 24 bandas.
- Constantes temporais do detector calculadas por banda e bloco. Cache dos parâmetros globais evita buscas por string no callback.
- Presets de fábrica passam pelo processador, com setas de navegação funcionais e callback protegido contra fechamento do editor.

- Dinâmica avançada opcional por banda com Above/Below, Peak/RMS, detector de frequência/Q independente, ataque, release, knee e monitoração do detector.
- Caminho de referência Relative com mistura, filtro opcional e seleção de fonte e canal separada do detector principal.

- Corrigidos Low Cut e High Cut com ordens reais, incluindo seções de primeira ordem nas inclinações ímpares. O Brickwall agora usa um corte Butterworth monotônico de ordem 20.
- A curva do editor calcula a resposta de todas as seções dos cortes. Os traços Pre, Post e SC do analisador passaram a ter controles independentes.
- Adicionado controle global de largura estéreo, neutro em 100%, com rampa de 20 ms.
- Adicionado Onset ao painel Advanced Dynamics. A mistura privilegia os ataques do sinal de detecção e é neutra em 0%.
