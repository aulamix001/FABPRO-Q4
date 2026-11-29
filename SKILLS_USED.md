# Skills usadas

- `cloud-environment-onboarding:setup` foi usada na etapa anterior de provisionamento Linux para preparar JUCE, CMake, Ninja, ALSA, X11 e Xvfb. Seus passos de ativação foram reutilizados nesta tarefa.
- O catálogo atual também lista `cloud-environment:cloud-desktop` e `cloud-environment:cloud-environment-runtime`. A validação atual usa comandos locais em Xvfb, CTest e os executáveis dos validadores.
- A consulta às skills do executor retornou vazia. Não havia skills especializadas de DSP, JUCE, VST3, REA ou Impeccable no catálogo retornado. As decisões de código usam as fontes descritas em RESEARCH.md.

## Controle Onset

- **REA** orientou a separação entre documentação, observações locais e lacunas de paridade. O CLI `rea-agents` é usado para inspecionar a tabela de exportações do VST3 próprio.
- **Replica Recon** e **Replica Test** foram aplicadas ao fluxo do painel. O inventário funcional e os casos de aceitação estão em `replica/`.
- **Impeccable 4.12.0** orientou a integração do controle à superfície existente. O cache do carregador de contexto não era gravável. A revisão usou as referências de design instaladas e o painel renderizado.
