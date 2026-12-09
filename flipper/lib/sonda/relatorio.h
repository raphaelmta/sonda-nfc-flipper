#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "aids.h"
#include "resposta.h"
#include "gpo.h"
#include "interpretacao.h"
#include "ndef_avaliacao.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum { SondaDesbloqueado, SondaBloqueadoTelaAcesa, SondaTelaApagada, SondaEstadosN } SondaEstado;

#define SONDA_REPETICOES 3

typedef struct {
    uint8_t uid[10];
    uint8_t uid_n;
    uint8_t atqa[2];
    uint8_t sak;
    bool tem;
} SondaObservaveis;

typedef struct {
    bool feito; /* false = estado pulado pelo operador */
    bool ativou[SONDA_REPETICOES];
    SondaResultado r[SONDA_AIDS_MAX][SONDA_REPETICOES];
} SondaMedicaoEstado;

/* Prepara uma nova medicao. Zero bruto significaria SondaRespondeu; cada
 * repeticao ainda nao executada precisa comecar como SemResposta. */
void sonda_medicao_iniciar(SondaMedicaoEstado* m);

/* Resumo de um identificador num estado: Respondeu se respondeu em alguma
 * repetição; senão Recusou se recusou em alguma; senão SemResposta (resposta
 * inválida não conta como resposta). Índice fora da tabela -> SemResposta. */
SondaClasse sonda_resumo(const SondaMedicaoEstado* m, uint8_t indice_aid);

/* Nome de arquivo "<data>-<rótulo>", sem pasta e sem extensão. Do rótulo ficam
 * só [A-Za-z0-9_-] (o resto é descartado, não trocado), no máximo 24
 * caracteres; se nada sobrar, vira "aparelho". A data passa pelo mesmo filtro
 * (até 16 caracteres). Corta em dst_max - 1 e sempre termina a string. */
void sonda_nome_arquivo(const char* data_aaaammdd_hhmm, const char* rotulo, char* dst, size_t dst_max);

/* Cada função escreve em dst uma linha JSON terminada em '\n' (e depois o
 * terminador da string) e devolve o tamanho sem o terminador. Se a linha mais
 * o terminador não couberem em max, ou se um argumento estiver fora do domínio
 * (estado, classe ou repetição inexistente, ponteiro nulo, contador maior que
 * o vetor), devolve 0 e deixa dst vazio, sem escrever além de max.
 *
 * Todo texto sai saneado (sonda_texto_limpo) e com '"' e '\' escapados. O AID
 * sai em hexadecimal maiúsculo. Onde há rótulo de AID e ele está vazio, sai o
 * AID em hexadecimal no lugar. As linhas dizem o que o alvo fez (respondeu,
 * recusou, sem_resposta, invalida) e nunca o que isso significa.
 *
 * Um diretório cheio com o pior rótulo ocupa menos de 1024 bytes; as outras
 * linhas, tirando o texto livre da nota, menos de 256. */

/* {"ev":"sessao","rotulo":...,"versao":...,"confirmou":true} */
size_t sonda_json_sessao(char* dst, size_t max, const char* rotulo, const char* versao_app, bool confirmou);

/* Dados brutos da ativacao ISO 14443-A, vinculados ao estado e repeticao. */
size_t sonda_json_observaveis(char* dst, size_t max, SondaEstado e, uint8_t repeticao,
                              const SondaObservaveis* obs);

/* {"ev":"medicao","estado":...,"rep":1,"ativou":true,"aid":...,"rotulo":...,
 *  "resultado":...,"sw":"9000"}
 * repeticao é o índice 0..SONDA_REPETICOES-1; "rep" sai contando de 1.
 * "sw" só aparece quando houve status (respondeu ou recusou). */
size_t sonda_json_medicao(char* dst, size_t max, SondaEstado e, uint8_t repeticao, bool ativou,
                          const SondaAid* a, SondaResultado r);

/* {"ev":"diretorio","estado":...,"truncado":false,"itens":[{"aid":...,"rotulo":...}]} */
size_t sonda_json_diretorio(char* dst, size_t max, SondaEstado e, const SondaDiretorio* d);

/* {"ev":"resumo","estado":...,"aid":...,"rotulo":...,"resultado":...} */
size_t sonda_json_resumo(char* dst, size_t max, SondaEstado e, const SondaAid* a, SondaClasse c);

/* {"ev":"nota","estado":...,"texto":...} */
size_t sonda_json_nota(char* dst, size_t max, SondaEstado e, const char* o_que_apareceu_na_tela);

/* {"ev":"exposto","estado":...,"aid":...,"rotulo":...,"label":...,"preferido":...}
 * Evidencia do dado que o alvo divulgou na resposta ao SELECT. "label" e
 * "preferido" saem so quando nao vazios. Recusa (0, dst vazio) com estado ou AID
 * invalidos ou fci nulo. */
size_t sonda_json_exposto(char* dst, size_t max, SondaEstado e, const SondaAid* a, const SondaFci* fci);

/* Evidencia do GPO sem corpo da resposta (que pode conter dados de pagamento). */
size_t sonda_json_gpo(
    char* dst, size_t max, SondaEstado e, uint8_t repeticao, const SondaAid* a,
    const SondaGpoResumo* gpo);

size_t sonda_json_avaliacao(
    char* dst, size_t max, SondaEstado e, const SondaAid* aid, const SondaAvaliacao* avaliacao);

/* Uma linha por campo PDOL, sem o valor enviado ao alvo. */
size_t sonda_json_pdol_item(
    char* dst, size_t max, SondaEstado e, uint8_t repeticao, const SondaAid* aid,
    const SondaPdolItem* item);

/* Telemetria da etiqueta e observacao explicitamente declarada pelo operador. */
size_t sonda_json_ndef_ensaio(
    char* dst, size_t max, SondaEstado estado, bool realizado, bool imagem, const char* uri,
    bool customizada, const SondaNdefStats* stats, const SondaNdefAvaliacao* avaliacao);

#ifdef __cplusplus
}
#endif
