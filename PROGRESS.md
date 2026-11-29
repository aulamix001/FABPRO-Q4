# Progresso

- Fase 1 concluída no workspace. `checkpoint/fabpro-q4-original` aponta para a entrega original. O commit `a704ae4` registra seus fontes. O commit `d21009a` registra a primeira revisão validada no Linux.
- Fase 2 em andamento. A revisão atual tem caminhos float e double, restauração de estado, 32 slots compatíveis com sessões legadas, testes do processador real, quatro presets funcionais e medição de desempenho inicial. Os dois validadores passaram no Linux.
- A automação da revisão ainda lê parâmetros por bloco, e o Validator observou pontos de amostra não consumidos. O próximo trabalho de DSP é a suavização de frequência, ganho e Q. A faixa de frequência nominal dos parâmetros legados continua de 10 Hz a 30 kHz para preservar os domínios armazenados.
- No Windows, o workflow de Release x64 e dos validadores está no código. Falta executar em um runner Windows e validar a compatibilidade em Windows 10/11, com prioridade para Studio One 8.
- Modelagem adicional, dinâmica avançada, modos de fase, processamento espectral, comunicação entre instâncias, assistente e redesign Essential/Expert permanecem pendentes. A pesquisa para algoritmos novos está registrada em RESEARCH.md.
