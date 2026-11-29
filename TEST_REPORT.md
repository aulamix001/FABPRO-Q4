# Relatório de testes

Validação da revisão com 32 bandas na instância Codex Linux x86_64, GCC 14.2, JUCE 8.0.4, configuração Release.

| Verificação | Resultado |
| --- | --- |
| Build CMake | Gerou VST3 e Standalone. Os três CIDs do manifesto VST3 conferem com o pacote original. |
| CTest `dsp_model_acceptance` | Nove cenários da suíte original passaram, com asserções habilitadas. |
| CTest `processor_integration` | Passou em 140 combinações de cinco taxas de amostragem (44,1 a 192 kHz), sete tamanhos de bloco (32 a 2048), mono/estéreo e float/double. Mediu ganho de Bell, curva exibida e latência reportada. Também cobriu caminho double, restauração e reutilização de slot, sessão legada de 24 bandas, round-trip com 32, quatro presets e sidechain estéreo silencioso e ativo. |
| Steinberg Validator 3.7.12 | 47 testes aprovados e 0 falhas. O Validator informou que nem todos os pontos de automação de amostra foram consumidos. |
| pluginval 1.0.4 | Nível 10 em processo, seed 12345 e duas rodadas, incluindo testes do editor via Xvfb, terminou em SUCCESS. |
| Standalone | O Xvfb registrou a janela FABPRO-Q4 e o teste encerrou a instância. A máquina não fornece dispositivo físico ALSA. |
| Desempenho | Medição inicial do DSP com uma e oito instâncias em [PERFORMANCE_REPORT.md](PERFORMANCE_REPORT.md). |
| Workflow Windows | YAML carregado e estrutura conferida. Execução de MSVC, dos validadores no Windows, do pacote em Windows 10/11 e do Studio One 8 permanece pendente. |

Os resultados Linux ainda não cobrem a matriz profissional completa de fase, resposta ao impulso, aliasing, automação contínua, editor da DAW nem análise com sinais musicais.
