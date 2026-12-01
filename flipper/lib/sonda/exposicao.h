#pragma once

#include <stdint.h>

#include "relatorio.h" /* SondaEstado, SondaEstadosN */
#include "resposta.h" /* SondaClasse */

#ifdef __cplusplus
extern "C" {
#endif

/* Nível de atenção de uma aplicação ou da sessão. NÃO é um veredito de
 * segurança: "respondeu" ao SELECT é comportamento normal do contactless e a
 * sonda não tem evidência de que algo aconteça sem autorização. O nível só
 * classifica o grau de atenção a partir de EM QUE ESTADO a aplicação respondeu.
 * A palavra "vulnerável" nunca é produzida. */
typedef enum { SondaEsperado, SondaIncomum, SondaValeInvestigar } SondaAtencao;

/* Nível de uma aplicação, a partir do resumo por estado (índice por SondaEstado,
 * tamanho SondaEstadosN). Só SondaRespondeu conta como "respondeu"; recusou e
 * sem_resposta não elevam o nível.
 *   - respondeu com a tela apagada            -> SondaValeInvestigar
 *   - respondeu bloqueado com a tela acesa    -> SondaIncomum (se não apagada)
 *   - só desbloqueado, ou nunca respondeu     -> SondaEsperado
 * Ponteiro nulo -> SondaEsperado. */
SondaAtencao sonda_atencao_aid(const SondaClasse* resumo_por_estado);

/* Nível da sessão: o pior (maior) entre os níveis das n aplicações. Nulo ou
 * n == 0 -> SondaEsperado. */
SondaAtencao sonda_atencao_sessao(const SondaAtencao* niveis, uint8_t n);

/* Rótulo fixo do programa, em pt-BR: "Esperado", "Incomum" ou "Vale investigar".
 * Valor fora do enum -> "Esperado". */
const char* sonda_atencao_nome(SondaAtencao a);

/* {"ev":"atencao","aid":...,"rotulo":...,"nivel":"esperado|incomum|vale_investigar"}
 * Escreve uma linha JSON terminada em '\n' em dst e devolve o tamanho sem o
 * terminador; 0 (dst vazio) se não couber em max ou argumento fora do domínio.
 * Mesmo saneamento e mesma regra de AID/rótulo das outras linhas do relatório. */
size_t sonda_json_atencao(char* dst, size_t max, const SondaAid* a, SondaAtencao nivel);

#ifdef __cplusplus
}
#endif
