# Relatório de testes

## Integração FABPRO-Q4 1.1

- Linux x64 Release gerou VST3 e Standalone. CTest passou 2/2, Steinberg VST3 Validator aprovou 47/47 e pluginval nível 10 terminou em SUCCESS.
- O teste do Track Overview registrou uma segunda instância, leu uma curva com mais de +5 dB de ganho, editou a banda pela primeira instância e leu a nova curva com menos de −5 dB. A remoção da segunda instância invalidou a referência.
- O teste do processador confirmou que Split EQ em ganho unitário recompõe o sinal original com erro de pico abaixo de 10⁻¹² em double. A modulação separada de transientes e sustentação alterou as amostras de saída.
- Os testes de regressão cobriram 140 configurações de áudio, 120 casos de resposta ao impulso para cortes, os 32 slots, migração de estado de 24 slots, IDs VST3 únicos, sidechain, Relative, Onset e largura estéreo.
- No Standalone com Xvfb, o fluxo abriu o Track Overview, retornou ao gráfico de uma pista, abriu o EQ Match pelo analisador e exibiu o controle Onset no painel de dinâmica avançada.

## Validações anteriores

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

## Dinâmica avançada

- VST3 e Standalone recompilados em Release no Linux. CTest manteve as duas suítes aprovadas, incluindo restauração de estado legado e a matriz de 140 combinações.
- No processador real, um sidechain a 6 kHz ativou corte de −5 dB na banda em 1 kHz, enquanto o tom de sidechain fora da região provocou +4 dB no ramo Below. Também passaram os casos de proporção zero, RMS, bypass dinâmico e retorno do monitor ao sinal principal.
- O Steinberg Validator passou 47/47 e o pluginval nível 10 com testes gráficos terminou em SUCCESS. No Standalone em Xvfb, a navegação abriu o painel pelo menu da banda, localizou os controles e acionou o monitor e o botão Close.

## Referência Relative

- VST3 e Standalone recompilados em Release no Linux. CTest passou novamente, incluindo o round-trip da mistura Relative e a abertura de sessões anteriores com a mistura em 0%.
- O teste do processador real separou o canal esquerdo de detecção do canal direito de referência. Alternar a referência da entrada principal para o sidechain mudou a resposta medida de −5 dB para +4 dB. O passa-banda da referência rejeitou o tom de 6 kHz e voltou a produzir −5 dB.
- O Steinberg Validator aprovou 47/47. O pluginval nível 10 com testes gráficos concluiu em SUCCESS. O teste do Standalone localizou os controles de referência no painel, acionou a monitoração e fechou a janela do painel.

## Cortes e largura de saída após a auditoria

O processador real passou em **120 combinações** de impulso, cobrindo dois sentidos de corte, dez escolhas de inclinação, duas frequências de corte por taxa e taxas de 44,1, 48 e 96 kHz. A DFT do áudio e a curva do editor concordaram com o protótipo em três pontos por combinação com tolerância de 0,02 dB. O corte Brickwall variou o Q armazenado para 40 no ensaio e manteve a resposta prevista de Q fixo. A varredura da curva teve pico inferior a 0,001 dB acima da unidade. A auditoria anterior permanece como registro dos picos do desenho substituído.

A largura de saída passou em testes de identidade em 100%, isolamento de Mid em 0%, isolamento de Side em 200%, rampa ao alterar o parâmetro e restauração de estado sem o novo parâmetro para 100%. A matriz de 140 combinações e os testes anteriores continuam incluídos.

A revisão final compilou VST3 e Standalone em Linux Release. CTest passou 2/2, Steinberg Validator 47/47 e pluginval nível 10 concluiu em SUCCESS. O Standalone abriu em Xvfb com os três rótulos Pre, Post e SC e o campo de largura na barra inferior. A comparação com o Kirchhoff comercial e a validação em Windows e Studio One continuam pendentes.

## Onset por banda

O teste usa sidechain senoidal em 1 kHz, dois ataques com um intervalo de silêncio e janela de sustentação. A 48 kHz, o ganho dinâmico registrado foi **−6,000 dB** no trecho sustentado com Onset 0%. Com Onset 100%, foi **−5,997 dB** no primeiro ataque e **−0,011 dB** no trecho sustentado. O segundo ataque voltou a provocar corte superior a 4 dB. O round-trip de 50% e a migração de estado legado para 0% passaram.

O VST3 e o Standalone compilaram no Linux Release. CTest passou 2/2, Steinberg Validator passou 47/47 e pluginval nível 10 terminou em SUCCESS. O teste Xvfb abriu Advanced Dynamics pelo menu da banda, localizou Onset e fechou o painel. A resposta comercial e a validação no Windows continuam pendentes.

O REA CLI 6.10.1 inspecionou a tabela de exportações do ELF próprio, com `ModuleEntry`, `ModuleExit` e `GetPluginFactory` presentes. Evidência REA `ev_c8e4d62f00e93f90c473ac9fd52703a8ba79815306895c2148a9316a269c75ae`. Essa inspeção estática verifica a tabela de exportações. Os ensaios de áudio e ABI dinâmica ficam nos testes acima.
