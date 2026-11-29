# Fluxo de dinâmica por transientes

O manual Kirchhoff-EQ 1.7.1, capítulo 6, p. 26, descreve uma mistura de detecção de transientes. Isso documenta a intenção do controle. A forma exata do detector comercial e sua resposta a sinais reais ainda não foram verificadas.

| ID | Superfície | Ação |
| --- | --- | --- |
| S01 | Gráfico do FABPRO-Q4 | Selecionar uma banda compatível e abrir Advanced Dynamics pelo menu de contexto. |
| S02 | Advanced Dynamics | Ativar o modo avançado, ajustar Onset e comparar o ataque e a sustentação. |

**F01** S01 → S02 → aumentar Onset → verificar a modulação. O parâmetro faz parte do estado da banda. Uma sessão anterior usa o padrão 0%.

Esta revisão altera uma superfície existente. O campo Onset compartilha estilo e entrada numérica com os outros parâmetros e fica em uma linha separada das configurações de referência. A evidência da implementação é o teste do processador e o painel renderizado do FABPRO-Q4.
