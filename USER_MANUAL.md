# FABPRO-Q4

Esta documentação cobre o FABPRO-Q4 1.1 com 32 bandas, baseado no editor e nos recursos do NX Audio. O alvo de distribuição é o VST3 para Windows x64. Consulte BUILD_INSTRUCTIONS.md para gerar o pacote e TEST_REPORT.md para saber em quais plataformas a versão foi validada.

## Editar uma banda

- Faça duplo clique no gráfico para criar uma banda. Arraste o ponto horizontalmente para mudar frequência e verticalmente para ajustar ganho. Use Shift durante o arraste para um ajuste mais fino.
- Selecione um ponto para abrir os controles de tipo, inclinação, frequência, ganho, Q e roteamento estéreo. Use o menu de contexto para opções como inversão de ganho e ativação da dinâmica.
- Use Alt+clique no ponto para alternar o bypass da banda. Os controles de saída e bypass geral ficam abaixo do gráfico.
- Use Solo da banda para monitorar sua região. Em estéreo, escolha Stereo, Left, Right, Mid ou Side conforme o sinal que deseja processar.

## Usar a dinâmica

O centro do controle de ganho ajusta o ganho estático. O anel externo ajusta a variação máxima que a dinâmica pode acrescentar. Valores negativos permitem reduzir ganho quando o detector cruza o limiar. Valores positivos permitem aumentá-lo.

O modo Auto adapta a referência ao sinal recente. Para acionar o detector por outra pista, conecte a saída dessa pista ao barramento Sidechain na DAW, selecione o limiar manual e ative External Sidechain na banda. Os nomes e o modo de conectar o barramento dependem do host.

### Dinâmica avançada

Clique com o botão direito no ponto de uma banda compatível e abra **Advanced Dynamics**. Marque **Enable advanced** para ativar os controles do painel.

- **Independent detector** libera a frequência e o Q de detecção. Os controles de frequência e Q da banda continuam governando o filtro aplicado ao áudio.
- **Above** e **Below** ajustam a faixa assinada em dB e a proporção de modulação para cada lado do limiar. Em 100%, cada dB de distância ao limiar produz até 1 dB de mudança de ganho, limitado pela faixa. Proporção zero desativa a região.
- **Attack**, **Release** e **Knee** ajustam a resposta temporal e a transição ao redor do limiar. **RMS** alterna a detecção entre o envelope de amplitude e o envelope de potência.
- **Monitor detector** envia temporariamente a saída mono do detector aos canais principais. Desative o botão ou feche o painel para voltar a ouvir o EQ.

**Relative mix** mistura o nível absoluto do detector com a diferença em dB entre detector e referência. Em 0%, a referência fica fora da detecção. Em 100%, o ganho responde principalmente à diferença entre os níveis. Escolha o canal de cada caminho em **Detector channel** e **Reference channel**. A referência pode vir da entrada principal ou do sidechain. Marque **Filter reference** para limitar sua frequência e Q.

O painel usa os controles Auto/Manual e SC já existentes na banda. No modo avançado, o sidechain externo também funciona com limiar automático. As sessões anteriores abrem no modo simples e preservam os controles originais.

## Pistas, espectro e separação

- Clique no nome da pista no centro da barra inferior para abrir o **Track Overview**. Ele mostra as curvas das instâncias abertas pelo mesmo processo da DAW. Selecione uma pista para acessar as bandas daquela instância.
- **EQ Match** compara o espectro da entrada ao de uma referência e cria uma curva a partir dessa diferença. O analisador também oferece Spectrum Grab, Freeze e indicação de sobreposição com outra instância.
- **Split EQ** separa a contribuição estimada de transientes e de material sustentado. Em **EQ Signal**, escolha se a banda atua em ambos, somente em **Transient** ou somente em **Tonal**.
- **Make Spectral** usa detectores e filtros IIR em cinco regiões ao redor da banda. Selecione **Advanced Dynamics** para usar a dinâmica bidirecional de banda inteira. Os dois modos são alternativas por banda e podem coexistir em bandas diferentes.

## Presets iniciais

| Preset | Ajuste carregado |
| --- | --- |
| Flat | Uma banda Bell neutra a 1 kHz. |
| Dynamic De-Esser 6 kHz | Bell a 6 kHz, Q 3, ganho estático neutro, faixa dinâmica de −6 dB e limiar automático. Ponto de partida que pode ser ajustado ao material. |
| Flat Tilt Mastering | Uma banda Flat Tilt de +1,5 dB. |
| Clean Slate | Desativa todas as bandas. |

Use o menu Presets ou as setas laterais. A biblioteca inclui 39 presets de fábrica. Presets com configurações globais gravadas também podem ajustar o ganho de saída e a exibição. A/B alterna entre dois conjuntos de ajustes da instância. A sessão da DAW guarda os parâmetros ativos.

O processamento usa filtros IIR com latência fixa reportada de zero amostras. O analisador existente mostra o espectro nos pontos de captura configurados. Apenas Zero Latency altera o processamento de fase nesta versão. Os IDs das escolhas de fase permanecem no estado para sessões antigas.

## Cortes, espectro e largura de saída

**Low Cut** remove graves e **High Cut** remove agudos. As inclinações discretas vão de 6 a 96 dB/oitava. **Brickwall** é o corte mais íngreme, de 20ª ordem e Q fixo. Sessões antigas preservam a seleção, mas os cortes passam a usar o novo desenho e podem soar diferentes.

Use **Pre**, **Post** e **SC** para mostrar os espectros antes do EQ, depois do EQ ou do barramento auxiliar. Você pode mostrar somente o SC, inclusive com limiar automático na dinâmica avançada.

O controle **Width** no painel de saída ajusta a largura estéreo. **0%** isola Mid, **100%** mantém a imagem de entrada e **200%** isola Side. O controle atua na saída estéreo.

No painel **Advanced Dynamics**, use **Onset** para dar mais peso aos ataques. **0%** mantém o envelope completo. Valores maiores reduzem a influência da sustentação. Para ouvir o efeito como corte de transientes, comece com **Below Range** em 0 dB. A escolha de fonte continua nos controles de sidechain e detecção.
