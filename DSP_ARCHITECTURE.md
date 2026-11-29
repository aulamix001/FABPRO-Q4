# Auditoria e arquitetura DSP

| Componente | Decisão | Evidência e trabalho necessário |
| --- | --- | --- |
| VST3 e automação | Preservar | Os códigos do plugin e os IDs das primeiras 24 bandas foram mantidos. Os oito novos slots são anexados após os parâmetros globais. A restauração preenche os slots ausentes com os padrões de fábrica. |
| Cascata IIR | Preservar e corrigir | O caminho existente usa estados DF-II transpostos em double. Os coeficientes são compartilhados com a curva. As cascatas repetem seções idênticas e as opções de inclinação ímpares e Brickwall precisam de medições de resposta efetiva. |
| Precisão do host | Corrigido | A entrada float e a entrada double usam a mesma função com o tipo de amostra negociado. As publicações de medidores e analisador continuam em float. |
| Estado dos filtros | Corrigido | Exclusão de banda e substituição de sessão sinalizam uma reinicialização consumida no começo de um bloco. Coeficientes e histórias ficam sob controle do processador. O solo atualiza apenas seu filtro. |
| Automação contínua | Corrigir | Frequência, ganho e Q são lidos por bloco. É necessário medir transientes em automação, introduzir suavização e verificar estabilidade perto de Nyquist. |
| Dinâmica e sidechain | Otimizar e expandir | O modo simples preserva o detector passa-banda e a lei de modulação original. O modo avançado acrescenta frequência e Q de detecção independentes, Peak/RMS e duas regiões de modulação limitadas por faixa. O detector interno lê a cadeia em seu estágio atual. As constantes temporais passaram ao preparo da banda por bloco. A atualização dos filtros dinâmicos continua a cada 16 amostras do bloco. |
| Analisador | Preservar e otimizar | Captura de amostras na thread de áudio e FFT na interface. A publicação do bloco usa acquire/release; cargas e consumo com a interface fechada ainda precisam de perfil. |
| Estéreo | Preservar e testar | A cadeia tem Stereo, Left, Right, Mid e Side. Exercícios com mono, fase, isolamento entre canais e barramento auxiliar precisam cobrir as combinações relevantes. |
| Presets e A/B | Expandir | O estado guarda parâmetros e seleção. Os quatro presets de banda são aplicados pelo processador. Os dois estados A/B são transitórios e a biblioteca de arquivos ainda está pendente. |
| Interface | Preservar interações e redesenhar | O editor já redimensiona e lê a curva calculada. O seletor de fase anunciava modos sem DSP correspondente. Exibe agora apenas o modo IIR existente. |
| Latência e desempenho | Medir | O caminho atual reporta zero amostras. O consumo por instância, o pior caso com automação e dinâmica e a abertura repetida do editor precisam de medições dedicadas. |

O nome Zero Latency descreve ausência de atraso fixo reportado ao host. A resposta de fase dos filtros IIR continua dependente da frequência. Compensação de latência e transição entre FIR e IIR serão verificadas antes de disponibilizar modos adicionais.

## Dinâmica avançada

Os parâmetros `dynx_*` são adicionados depois dos parâmetros existentes. A restauração preenche os campos novos que estiverem ausentes com padrões de fábrica. Assim, restaurar uma sessão antiga em uma instância já configurada volta ao modo simples.

A lei avançada usa a distância assinada entre o envelope filtrado e o limiar. Cada região aplica sua proporção e limita o resultado à faixa, com knee quadrático opcional. O detector Peak acompanha a amplitude retificada e o RMS acompanha a potência. A monitoração usa um estado de filtro dedicado para ouvir a fonte filtrada e nunca é serializada no estado do plugin.

O manual Kirchhoff‑EQ 1.7.1, capítulo 6, documenta as funções Above/Below e Detect/Relative. O projeto usa um envelope de referência separado, com seleção de fonte, canal e passa-banda opcional. A mistura em dB é `nível Detect − mix × nível Reference` em sinais úteis. Um piso de −60 dB na referência limita a normalização. A influência da referência cai perto do silêncio digital. O limiar automático segue o nível combinado quando Relative está ativo. A configuração em 0% preserva o detector absoluto.

## Cortes e largura estéreo

Os cortes Low Cut e High Cut usam protótipos Butterworth de ordens 1, 2, 3, 4, 5, 6, 8, 12 e 16, com transformação bilinear e pré-deformação no ponto de corte. O caso Brickwall usa ordem 20 e Q fixo. Os demais cortes usam as seções do protótipo em Q 1 e, quando a ordem comporta pares de polos, o Q do usuário escala seu amortecimento. Os pares de menor Q vêm primeiro. A curva de banda multiplica as respostas das seções realmente usadas no áudio. Nenhum atraso fixo foi adicionado.

O novo parâmetro global `global_output_width` vem após os parâmetros existentes. A largura preserva o sinal em 100%, retém apenas Mid em 0% e apenas Side em 200%. Uma rampa de 20 ms interpola o controle. Sinal mono e bypass geral continuam sem processamento de largura. Cargas de sessões sem o parâmetro novo preenchem 100%.

Referência funcional do Kirchhoff‑EQ 1.7.1, capítulos 4 e 5, pp. 13, 16 e 21. Os cortes e a lei intermediária de largura são implementações do FABPRO-Q4. Os IDs e índices dos cortes foram preservados. Uma sessão antiga que usava os cortes pode soar diferente porque a curva foi corrigida.
