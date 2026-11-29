# Relatório de testes

Validação inicial na instância Codex Linux x86_64, GCC 14.2, JUCE 8.0.4, configuração Release.

| Verificação | Resultado |
| --- | --- |
| CTest `dsp_model_acceptance` | Suíte original passou, com asserções habilitadas. |
| CTest `processor_integration` | Passou em 140 combinações de cinco taxas de amostragem (44,1 a 192 kHz), sete tamanhos de bloco (32 a 2048), mono/estéreo e float/double. Mediu ganho de Bell, curva exibida e latência reportada. Também cobriu caminho double, restauração, reutilização de slot e sidechain estéreo silencioso e ativo. |
| Steinberg Validator 3.7.12 | 47 testes aprovados e 0 falhas. O Validator informou que nem todos os pontos de automação de amostra foram consumidos. |
| pluginval 1.0.4 | Nível 10 em processo, com testes do editor via Xvfb, terminou em SUCCESS. |
| Standalone | O Xvfb registrou a janela FABPRO-Q4 e o processo de teste encerrou a instância. A máquina não fornece dispositivo físico ALSA. |

O workflow Windows foi preparado para Release x64. O runner Windows, Windows 10/11 nativos, Studio One 8 e outras DAWs não foram executados nesta instância. Os resultados Linux também não cobrem análise profissional completa de fase, aliasing, presets, latência de FIR, resposta sob automação contínua ou desempenho por instância.
