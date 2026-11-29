# Progresso

## FABPRO-Q4 1.1

O código do NX Audio da branch `source-download` (commit `24428fe`) fornece a base de Track Overview, EQ Match, mascaramento, Split EQ e dinâmica espectral. Esta integração combina essa base com 32 slots, dinâmica avançada, Onset, monitor do detector, Relative, largura de saída e Brickwall de ordem 20. O modo de processamento disponível é Zero Latency. Lookahead, inclinação continuamente variável, modelos vintage validados, fase linear e fase mista continuam pendentes.

## Histórico dos marcos anteriores

- Fase 1 concluída no workspace. `checkpoint/fabpro-q4-original` aponta para a entrega original. O commit `a704ae4` registra seus fontes. O commit `d21009a` registra a primeira revisão validada no Linux.
- Fase 2 em andamento. A revisão atual tem caminhos float e double, restauração de estado, 32 slots compatíveis com sessões legadas, testes do processador real, quatro presets funcionais e medição de desempenho inicial. Os dois validadores passaram no Linux.
- A automação da revisão ainda lê parâmetros por bloco, e o Validator observou pontos de amostra não consumidos. O próximo trabalho de DSP é a suavização de frequência, ganho e Q. O wrapper VST3 do JUCE 8.0.4 entrega ao processador o último valor da fila de cada parâmetro do bloco. Consumir todos os pontos requer uma integração que preserve seus offsets além dessa interface. A faixa de frequência nominal dos parâmetros legados continua de 10 Hz a 30 kHz para preservar os domínios armazenados.
- No Windows, o workflow de Release x64 e dos validadores está no código. Falta executar em um runner Windows e validar a compatibilidade em Windows 10/11, com prioridade para Studio One 8.
- Modelagem adicional, dinâmica avançada, modos de fase, processamento espectral, comunicação entre instâncias, assistente e redesign Essential/Expert permanecem pendentes. A pesquisa para algoritmos novos está registrada em RESEARCH.md.

## Integração de recursos do Kirchhoff‑EQ

A primeira etapa de dinâmica avançada implementa Above/Below, detector com frequência e Q separados, Peak/RMS, ataque, release, knee, monitoração e caminho Relative com fonte e canal independentes. O modo simples continua sendo o padrão para sessões antigas.

Permanecem pendentes lookahead, as famílias originais de curvas analógicas, os modos FIR e misto, oversampling com benefício medido e as opções de análise e fluxo de trabalho documentadas nos capítulos 3, 4 e 7 do manual.

## Aplicação pós-auditoria

A revisão corrige o filtro Brickwall, as ordens dos cortes e a correspondência entre áudio e gráfico. Também expõe Pre/Post/SC independentes e largura estéreo de saída. A auditoria das 175 perguntas permanece um registro da revisão anterior `1d201b9`. A verificação de paridade com o binário comercial continua pendente.
- Onset conecta a ênfase de ataques ao detector avançado de cada banda. O fluxo e a matriz de testes estão em `replica/`. A comparação numérica com o produto comercial continua pendente.
