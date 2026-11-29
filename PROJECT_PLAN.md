# Plano de desenvolvimento

| Fase | Entrega e critério para avançar |
| --- | --- |
| 1. Auditoria | Checkpoint verificável, fontes documentadas, mapa do DSP e casos de teste reproduzíveis. |
| 2. Fundamentos | Buffer float e double, testes no processador real, recuperação de sessão e validação VST3. Depois, transições suaves sob automação e comparativo de custo antes/depois. |
| 3. Filtros e modelos | Estender o número de slots sem remapear IDs existentes. Implementar respostas originais, medir frequência, fase, inclinações e estabilidade com impulso e sweep. Preservar a interpretação normalizada de parâmetros antigos. |
| 4. Dinâmica | Separar controles de detecção e efeito, adicionar leis acima/abaixo e testar ataque, recuperação, silêncio, sidechain e imagem estéreo. Expor controles conectados ao DSP. |
| 5. Fase e precisão | Instrumentar latência reportada e medida. Adicionar FIR e modo híbrido somente após testes de resposta, pré-ringing e mudanças de latência no host. |
| 6. Espectral | Prototipar STFT com reconstrução verificada, medições de transientes, suavização e delta; publicar somente após testes de latência e transparência quando desativado. |
| 7. Analisador e instâncias | Acrescentar modos L/R e M/S, resolução e captura. Medir atualizações, carga da interface e limites de comunicação entre processos. |
| 8. Assistente | Usar estatísticas locais e exigir áudio suficiente. Cada sugestão deve incluir evidência, ação reversível e comparação, com aprovação explícita para aplicar. |
| 9. Interface e presets | Identidade visual própria, fluxos Essential e Expert, acessibilidade por teclado, HiDPI, presets e manual de uso. |
| 10. Entrega | Windows 10/11 x64 Release, pluginval, Validator, matriz em DAW com prioridade para Studio One 8, relatório de desempenho e artefato final. |

Em cada fase, execute os testes aplicáveis, documente resultados e crie checkpoint Git. PROGRESS.md registra o ponto de retomada.
