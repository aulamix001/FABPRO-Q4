# FABPRO-Q4

O código editável está em `ProQ3Clone/`. Consulte também as instruções desse diretório. Preserve o ZIP original na raiz como referência da entrega e mantenha os builds fora dos fontes.

Preserve os códigos VST3 `ScAu` e `Pq3C`, os IDs e domínios normalizados existentes e o significado dos índices de enumeração armazenados. Mudanças de DSP com impacto audível em sessões antigas exigem um teste de regressão.

Mantenha estados de filtros, detectores e buffers de processamento sob controle da thread de áudio durante o processamento. Use mensagens ou atômicos para transferir pedidos de alteração vindos do host ou da interface.

Execute a configuração Release e o CTest conforme BUILD_INSTRUCTIONS.md. Consulte PROJECT_PLAN.md, PROGRESS.md e TEST_REPORT.md antes de iniciar outra fase. Use a documentação dos plugins comerciais para requisitos funcionais e mantenha identidade visual e implementação próprias.
