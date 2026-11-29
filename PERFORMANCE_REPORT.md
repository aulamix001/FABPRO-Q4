# Relatório de desempenho

## FABPRO-Q4 1.1

No mesmo benchmark, o motor integrado mediu 0,056 ms para uma instância estática e 0,348 ms para uma dinâmica. Oito instâncias consumiram 0,526 ms em modo estático e 3,076 ms em modo dinâmico, respectivamente 9,9% e 57,7% do período de bloco. O caso dinâmico usa 32 bandas ativas em cada instância. Antes de mover o cálculo dos coeficientes temporais do detector para uma vez por bloco, o caso de oito instâncias dinâmicas havia consumido 4,391 ms.

## Revisão anterior

Medição local em Linux x86_64 em configuração Release, GCC 14.2 e JUCE 8.0.4. A instância apresentou um AMD EPYC 9V74 e cota agregada de quatro CPUs. O runner chama as instâncias em série usando precisão float, estéreo, 48 kHz, bloco de 256 amostras e 32 Bell ativos por instância. Mede 500 blocos depois de 100 blocos de aquecimento e inclui a cópia dos buffers de entrada. No ensaio dinâmico, as 32 bandas têm faixa de −3 dB.

| Carga | Tempo médio por bloco | Fração do período de 5,33 ms |
| --- | ---: | ---: |
| Uma instância, estática | 0,055 ms | 1,03% |
| Uma instância, dinâmica | 0,314 ms | 5,89% |
| Oito instâncias, estáticas | 0,439 ms | 8,23% |
| Oito instâncias, dinâmicas | 2,655 ms | 49,77% |

O pico de RSS foi 12.376 KiB para o processo de teste inteiro ao executar os quatro casos, medido com `getrusage`. O valor inclui runner e bibliotecas. Execute `fabpro_processor_tests --benchmark` no build Release para repetir.

São médias de uma execução. A carga por instância dentro de uma DAW, o custo gráfico, os percentis de tempo e o pior caso com automação e buffers curtos ainda precisam de medição.
