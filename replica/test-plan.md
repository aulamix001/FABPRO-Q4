# Testes do fluxo F01

| Caso | Estímulo | Resultado esperado |
| --- | --- | --- |
| F01-H1 | Dois ataques de sidechain separados por silêncio, Onset 100% | Ambos acionam corte e o som sustentado deixa de acionar o corte. |
| F01-E1 | Mesmo estímulo com Onset 0% | A redução permanece durante a sustentação. |
| F01-E2 | Salvar Onset 50% e restaurar | O parâmetro volta a 50%. |
| F01-E3 | Restaurar estado antigo em instância com Onset configurado | O parâmetro volta a 0%. |
| F01-H2 | Abrir Advanced Dynamics de uma banda no Standalone | O campo Onset aparece no painel e o fluxo permite voltar ao gráfico. |

A validação usa CTest para áudio e estado, Standalone para a interface e pluginval/Steinberg Validator para o VST3 Linux. O relatório de execução é [TEST_REPORT.md](../TEST_REPORT.md).
