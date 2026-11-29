# Auditoria e arquitetura DSP

| Componente | Decisão | Evidência e trabalho necessário |
| --- | --- | --- |
| VST3 e automação | Preservar | Os códigos do plugin e os IDs das 24 bandas são usados em sessões. Expansão exige testar recuperação dos valores antigos e estabilidade de IDs no host. |
| Cascata IIR | Preservar e corrigir | O caminho existente usa estados DF-II transpostos em double. Os coeficientes são compartilhados com a curva. As cascatas repetem seções idênticas e as opções de inclinação ímpares e Brickwall precisam de medições de resposta efetiva. |
| Precisão do host | Corrigido | A entrada float e a entrada double usam a mesma função com o tipo de amostra negociado. As publicações de medidores e analisador continuam em float. |
| Estado dos filtros | Corrigido | Exclusão de banda e substituição de sessão sinalizam uma reinicialização consumida no começo de um bloco. Coeficientes e histórias ficam sob controle do processador. O solo atualiza apenas seu filtro. |
| Automação contínua | Corrigir | Frequência, ganho e Q são lidos por bloco. É necessário medir transientes em automação, introduzir suavização e verificar estabilidade perto de Nyquist. |
| Dinâmica e sidechain | Otimizar e expandir | O detector existente usa passa-banda, limiar manual ou auto e ganho dinâmico limitado. O detector interno lê a cadeia em seu estágio atual. Constantes temporais e coeficientes ainda têm recálculos frequentes. |
| Analisador | Preservar e otimizar | Captura de amostras na thread de áudio e FFT na interface. A publicação do bloco usa acquire/release; cargas e consumo com a interface fechada ainda precisam de perfil. |
| Estéreo | Preservar e testar | A cadeia tem Stereo, Left, Right, Mid e Side. Exercícios com mono, fase, isolamento entre canais e barramento auxiliar precisam cobrir as combinações relevantes. |
| Presets e A/B | Expandir | O estado guarda parâmetros e seleção. Os dois estados A/B são transitórios e o programa padrão não constitui uma biblioteca de presets. |
| Interface | Preservar interações e redesenhar | O editor já redimensiona e lê a curva calculada. O seletor de fase anunciava modos sem DSP correspondente. Exibe agora apenas o modo IIR existente. |
| Latência e desempenho | Medir | O caminho atual reporta zero amostras. O consumo por instância, o pior caso com automação e dinâmica e a abertura repetida do editor precisam de medições dedicadas. |

O nome Zero Latency descreve ausência de atraso fixo reportado ao host. A resposta de fase dos filtros IIR continua dependente da frequência. Compensação de latência e transição entre FIR e IIR serão verificadas antes de disponibilizar modos adicionais.
