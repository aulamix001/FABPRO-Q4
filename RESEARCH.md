# Pesquisa técnica

| Fonte | Consulta e consequência |
| --- | --- |
| TBTECH Kirchhoff-EQ User Manual 1.7.1, anexo, pp. 8–11 e 25–31 | Documenta modos de fase com compromissos de latência e pré-ringing, controles acima e abaixo do limiar e frequência de detecção separada. São requisitos de comportamento para projetos futuros. O manual também descreve precisão de 117 bits. O projeto atual não tem medição que justifique adotá-la. |
| [JUCE 8.0.4](https://github.com/juce-framework/JUCE/tree/8.0.4), `juce_AudioProcessor.h` e `juce_audio_plugin_client_VST3.cpp` | O wrapper expõe 64 bits ao host quando o processador anuncia suporte e implementa a sobrecarga de buffer double. Conferido no checkout em uso. |
| [Steinberg VST3 SDK 3.7.12](https://github.com/steinbergmedia/vst3sdk/tree/v3.7.12_build_20), `pluginterfaces/vst/ivstaudioprocessor.h` | O host negocia o formato de amostra com `canProcessSampleSize` e prepara o layout e a precisão antes de processar. Usado para definir o teste com o Validator oficial. |
| [Tracktion pluginval 1.0.4](https://github.com/Tracktion/pluginval/releases/tag/v1.0.4) | Segundo validador de integração, complementar ao teste matemático da suíte de aceitação. |

O acesso direto à documentação do [FabFilter Pro-Q](https://www.fabfilter.com/help/pro-q), ao [Audio EQ Cookbook](https://www.w3.org/TR/audio-eq-cookbook/), aos [textos de Julius O. Smith](https://ccrma.stanford.edu/~jos/filters/) e ao [livro de Vadim Zavalishin](https://www.native-instruments.com/fileadmin/ni_media/downloads/pdf/VAFilterDesign_2.1.0.pdf) recebeu HTTP 403 do proxy durante esta rodada. A escolha de bibliotecas DSP adicionais e a revisão bibliográfica para equalização espectral ainda estão pendentes. Nenhum comportamento dos plugins comerciais foi observado diretamente em DAW nesta etapa.

## Detect e Relative

O capítulo 6 do manual TBTECH 1.7.1, pp. 25–26, descreve as regiões Above/Below e os caminhos Detect/Relative com escolha separada de faixa, fonte e canal. O FABPRO-Q4 usa uma lei própria de modulação. A combinação em dB, os limites perto do silêncio e o seguimento do limiar automático estão documentados em DSP_ARCHITECTURE.md. A comparação é funcional e usa sinais sintéticos no FABPRO-Q4.

## Onset

A p. 26 do manual Kirchhoff-EQ 1.7.1 descreve um controle que aumenta a participação dos transientes na detecção. A lei exata do produto comercial fica indeterminada pelo texto. No FABPRO-Q4, o controle usa a diferença positiva entre dois seguidores exponenciais da amplitude filtrada, de 3 ms e 80 ms. A mistura atenua o nível do detector onde o envelope rápido se aproxima do lento. O limiar automático continua baseado no envelope anterior ao ajuste Onset.
