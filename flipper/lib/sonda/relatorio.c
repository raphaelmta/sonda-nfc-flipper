#include "relatorio.h"

#include <string.h>

#include "texto.h"

void sonda_medicao_iniciar(SondaMedicaoEstado* m) {
    if(!m) return;
    memset(m, 0, sizeof(*m));
    for(size_t i = 0; i < SONDA_AIDS_MAX; i++)
        for(size_t rep = 0; rep < SONDA_REPETICOES; rep++)
            m->r[i][rep].classe = SondaSemResposta;
}

SondaClasse sonda_resumo(const SondaMedicaoEstado* m, uint8_t indice_aid) {
    if(!m || indice_aid >= SONDA_AIDS_MAX) return SondaSemResposta;
    bool recusou = false;
    for(size_t i = 0; i < SONDA_REPETICOES; i++) {
        SondaClasse c = m->r[indice_aid][i].classe;
        if(c == SondaRespondeu) return SondaRespondeu;
        if(c == SondaRecusou) recusou = true;
    }
    return recusou ? SondaRecusou : SondaSemResposta;
}

/* ---------------------------------------------------------- nome de arquivo */

#define NOME_DATA_MAX 16
#define NOME_ROTULO_MAX 24

static bool cabe_em_nome(char c) {
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' ||
           c == '-';
}

/* Acrescenta a dst, a partir de pos, até limite caracteres de s que cabem em
 * nome de arquivo. Não passa de dst_max - 1. Devolve a nova posição. */
static size_t filtrar(const char* s, size_t limite, char* dst, size_t pos, size_t dst_max) {
    size_t postos = 0;
    if(!s) return pos;
    for(; *s && postos < limite; s++) {
        if(!cabe_em_nome(*s)) continue;
        if(pos + 1 >= dst_max) break;
        dst[pos++] = *s;
        postos++;
    }
    return pos;
}

void sonda_nome_arquivo(const char* data_aaaammdd_hhmm, const char* rotulo, char* dst, size_t dst_max) {
    if(!dst || dst_max == 0) return;
    size_t pos = filtrar(data_aaaammdd_hhmm, NOME_DATA_MAX, dst, 0, dst_max);
    if(pos > 0) pos = filtrar("-", 1, dst, pos, dst_max);
    size_t antes = pos;
    pos = filtrar(rotulo, NOME_ROTULO_MAX, dst, pos, dst_max);
    /* Nada sobrou do rótulo (e não por falta de espaço: aí "aparelho" também
     * seria cortado, o que dá no mesmo). */
    if(pos == antes) pos = filtrar("aparelho", 8, dst, pos, dst_max);
    dst[pos] = '\0';
}

/* ------------------------------------------------------------- linhas JSON */

/* Toda escrita das linhas passa por por_c, que confere o limite. Depois do
 * primeiro caractere que não cabe, nada mais é escrito. */
typedef struct {
    char* dst;
    size_t max;
    size_t n;
    bool ok;
} Escritor;

static Escritor abrir(char* dst, size_t max) {
    Escritor w = {dst, dst ? max : 0, 0, dst != NULL};
    return w;
}

static void por_c(Escritor* w, char c) {
    if(!w->ok) return;
    /* Fica sempre um lugar para o terminador. */
    if(w->n + 1 >= w->max) {
        w->ok = false;
        return;
    }
    w->dst[w->n++] = c;
}

/* Texto fixo do próprio programa. */
static void por_s(Escritor* w, const char* s) {
    while(*s) por_c(w, *s++);
}

/* Texto de fora (operador, cartão SD, alvo), entre aspas: saneado um caractere
 * por vez por sonda_texto_limpo e com aspas e barra invertida escapadas. Lê no
 * máximo n caracteres e para no terminador. */
static void por_texto(Escritor* w, const char* s, size_t n) {
    por_c(w, '"');
    for(size_t i = 0; s && i < n && s[i]; i++) {
        char limpo[2];
        sonda_texto_limpo(&s[i], 1, limpo, sizeof limpo);
        if(limpo[0] == '"' || limpo[0] == '\\') por_c(w, '\\');
        por_c(w, limpo[0]);
    }
    por_c(w, '"');
}

static void por_hex(Escritor* w, const uint8_t* b, size_t n) {
    static const char digitos[] = "0123456789ABCDEF";
    por_c(w, '"');
    for(size_t i = 0; i < n; i++) {
        por_c(w, digitos[b[i] >> 4]);
        por_c(w, digitos[b[i] & 0x0F]);
    }
    por_c(w, '"');
}

static void por_bool(Escritor* w, bool v) {
    por_s(w, v ? "true" : "false");
}

static void por_uint8(Escritor* w, uint8_t v) {
    if(v >= 100) por_c(w, (char)('0' + v / 100));
    if(v >= 10) por_c(w, (char)('0' + (v / 10) % 10));
    por_c(w, (char)('0' + v % 10));
}

static void por_uint16(Escritor* w, uint16_t v) {
    char digitos[5];
    size_t n = 0;
    do {
        digitos[n++] = (char)('0' + v % 10);
        v /= 10;
    } while(v);
    while(n) por_c(w, digitos[--n]);
}

/* "aid":"...","rotulo":"..." — quem chama já conferiu aid_n <= SONDA_AID_MAX.
 * Rótulo vazio: sai o AID em hexadecimal como rótulo, a mesma regra da tela.
 * Sanear não muda o tamanho do texto, então vazio antes é vazio depois. */
static void por_aid_rotulo(Escritor* w, const uint8_t* aid, size_t aid_n, const char* rotulo, size_t rotulo_max) {
    por_s(w, "\"aid\":");
    por_hex(w, aid, aid_n);
    por_s(w, ",\"rotulo\":");
    if(rotulo_max == 0 || rotulo[0] == '\0') {
        por_hex(w, aid, aid_n);
    } else {
        por_texto(w, rotulo, rotulo_max);
    }
}

static size_t fechar(Escritor* w) {
    por_s(w, "}\n");
    if(!w->ok) {
        if(w->max > 0) w->dst[0] = '\0';
        return 0;
    }
    w->dst[w->n] = '\0';
    return w->n;
}

/* Linha recusada por argumento fora do domínio. */
static size_t recusar(char* dst, size_t max) {
    if(dst && max > 0) dst[0] = '\0';
    return 0;
}

static const char* nome_estado(SondaEstado e) {
    switch(e) {
    case SondaDesbloqueado:
        return "desbloqueado";
    case SondaBloqueadoTelaAcesa:
        return "bloqueado_tela_acesa";
    case SondaTelaApagada:
        return "tela_apagada";
    default:
        return NULL;
    }
}

static const char* nome_classe(SondaClasse c) {
    switch(c) {
    case SondaRespondeu:
        return "respondeu";
    case SondaRecusou:
        return "recusou";
    case SondaSemResposta:
        return "sem_resposta";
    case SondaInvalida:
        return "invalida";
    default:
        return NULL;
    }
}

/* {"ev":"<ev>" e, se houver, ,"estado":"<estado>" */
static void por_inicio(Escritor* w, const char* ev, const char* estado) {
    por_s(w, "{\"ev\":\"");
    por_s(w, ev);
    por_c(w, '"');
    if(estado) {
        por_s(w, ",\"estado\":\"");
        por_s(w, estado);
        por_c(w, '"');
    }
}

size_t sonda_json_sessao(char* dst, size_t max, const char* rotulo, const char* versao_app, bool confirmou) {
    Escritor w = abrir(dst, max);
    por_inicio(&w, "sessao", NULL);
    por_s(&w, ",\"rotulo\":");
    por_texto(&w, rotulo, (size_t)-1);
    por_s(&w, ",\"versao\":");
    por_texto(&w, versao_app, (size_t)-1);
    por_s(&w, ",\"confirmou\":");
    por_bool(&w, confirmou);
    return fechar(&w);
}

size_t sonda_json_observaveis(char* dst, size_t max, SondaEstado e, uint8_t repeticao,
                              const SondaObservaveis* obs) {
    const char* estado = nome_estado(e);
    if(!estado || repeticao >= SONDA_REPETICOES || !obs || !obs->tem ||
       obs->uid_n == 0 || obs->uid_n > sizeof(obs->uid))
        return recusar(dst, max);
    Escritor w = abrir(dst, max);
    por_inicio(&w, "observaveis", estado);
    por_s(&w, ",\"rep\":");
    por_c(&w, (char)('1' + repeticao));
    por_s(&w, ",\"uid\":");
    por_hex(&w, obs->uid, obs->uid_n);
    por_s(&w, ",\"atqa\":");
    por_hex(&w, obs->atqa, sizeof(obs->atqa));
    por_s(&w, ",\"sak\":");
    por_hex(&w, &obs->sak, 1);
    return fechar(&w);
}

size_t sonda_json_medicao(char* dst, size_t max, SondaEstado e, uint8_t repeticao, bool ativou,
                          const SondaAid* a, SondaResultado r) {
    const char* estado = nome_estado(e);
    const char* classe = nome_classe(r.classe);
    if(!estado || !classe || !a || a->aid_n > SONDA_AID_MAX || repeticao >= SONDA_REPETICOES)
        return recusar(dst, max);

    Escritor w = abrir(dst, max);
    por_inicio(&w, "medicao", estado);
    por_s(&w, ",\"rep\":");
    por_c(&w, (char)('1' + repeticao)); /* SONDA_REPETICOES é menor que 10 */
    por_s(&w, ",\"ativou\":");
    por_bool(&w, ativou);
    por_c(&w, ',');
    por_aid_rotulo(&w, a->aid, a->aid_n, a->rotulo, sizeof a->rotulo);
    por_s(&w, ",\"resultado\":\"");
    por_s(&w, classe);
    por_c(&w, '"');
    if(r.classe == SondaRespondeu || r.classe == SondaRecusou) {
        const uint8_t sw[2] = {(uint8_t)(r.sw >> 8), (uint8_t)r.sw};
        por_s(&w, ",\"sw\":");
        por_hex(&w, sw, sizeof sw);
    }
    return fechar(&w);
}

size_t sonda_json_diretorio(char* dst, size_t max, SondaEstado e, const SondaDiretorio* d) {
    const char* estado = nome_estado(e);
    if(!estado || !d || d->n > SONDA_DIR_MAX) return recusar(dst, max);
    for(size_t i = 0; i < d->n; i++) {
        if(d->itens[i].aid_n > SONDA_AID_MAX) return recusar(dst, max);
    }

    Escritor w = abrir(dst, max);
    por_inicio(&w, "diretorio", estado);
    por_s(&w, ",\"truncado\":");
    por_bool(&w, d->truncado);
    por_s(&w, ",\"itens\":[");
    for(size_t i = 0; i < d->n; i++) {
        const SondaDirItem* it = &d->itens[i];
        if(i > 0) por_c(&w, ',');
        por_c(&w, '{');
        /* Item sem o campo 50 tem rótulo vazio: por_aid_rotulo põe o AID. */
        por_aid_rotulo(&w, it->aid, it->aid_n, it->rotulo, sizeof it->rotulo);
        por_c(&w, '}');
    }
    por_c(&w, ']');
    return fechar(&w);
}

size_t sonda_json_resumo(char* dst, size_t max, SondaEstado e, const SondaAid* a, SondaClasse c) {
    const char* estado = nome_estado(e);
    const char* classe = nome_classe(c);
    if(!estado || !classe || !a || a->aid_n > SONDA_AID_MAX) return recusar(dst, max);

    Escritor w = abrir(dst, max);
    por_inicio(&w, "resumo", estado);
    por_c(&w, ',');
    por_aid_rotulo(&w, a->aid, a->aid_n, a->rotulo, sizeof a->rotulo);
    por_s(&w, ",\"resultado\":\"");
    por_s(&w, classe);
    por_c(&w, '"');
    return fechar(&w);
}

size_t sonda_json_nota(char* dst, size_t max, SondaEstado e, const char* o_que_apareceu_na_tela) {
    const char* estado = nome_estado(e);
    if(!estado) return recusar(dst, max);

    Escritor w = abrir(dst, max);
    por_inicio(&w, "nota", estado);
    por_s(&w, ",\"texto\":");
    por_texto(&w, o_que_apareceu_na_tela, (size_t)-1);
    return fechar(&w);
}

size_t sonda_json_exposto(char* dst, size_t max, SondaEstado e, const SondaAid* a, const SondaFci* fci) {
    const char* estado = nome_estado(e);
    if(!estado || !a || a->aid_n > SONDA_AID_MAX || !fci) return recusar(dst, max);

    Escritor w = abrir(dst, max);
    por_inicio(&w, "exposto", estado);
    por_c(&w, ',');
    por_aid_rotulo(&w, a->aid, a->aid_n, a->rotulo, sizeof a->rotulo);
    if(fci->label[0]) {
        por_s(&w, ",\"label\":");
        por_texto(&w, fci->label, sizeof fci->label);
    }
    if(fci->preferido[0]) {
        por_s(&w, ",\"preferido\":");
        por_texto(&w, fci->preferido, sizeof fci->preferido);
    }
    return fechar(&w);
}

size_t sonda_json_gpo(
    char* dst, size_t max, SondaEstado e, uint8_t repeticao, const SondaAid* a,
    const SondaGpoResumo* gpo) {
    const char* estado = nome_estado(e);
    if(!estado || repeticao >= SONDA_REPETICOES || !a || a->aid_n > SONDA_AID_MAX ||
       !gpo || !gpo->tentou || !nome_classe(gpo->resultado.classe)) return recusar(dst, max);
    Escritor w = abrir(dst, max);
    por_inicio(&w, "gpo", estado);
    por_s(&w, ",\"rep\":");
    por_c(&w, (char)('1' + repeticao));
    por_c(&w, ',');
    por_aid_rotulo(&w, a->aid, a->aid_n, a->rotulo, sizeof a->rotulo);
    por_s(&w, ",\"resultado\":\"");
    por_s(&w, nome_classe(gpo->resultado.classe));
    por_c(&w, '"');
    if(gpo->resultado.sw) {
        uint8_t sw[] = {(uint8_t)(gpo->resultado.sw >> 8), (uint8_t)gpo->resultado.sw};
        por_s(&w, ",\"sw\":");
        por_hex(&w, sw, 2);
    }
    por_s(&w, ",\"estrutura_valida\":");
    por_bool(&w, gpo->estrutura_valida);
    por_s(&w, ",\"pdol_presente\":");
    por_bool(&w, gpo->pdol_presente);
    por_s(&w, ",\"pdol_itens\":");
    por_uint8(&w, gpo->pdol_info.itens);
    por_s(&w, ",\"pdol_zerados\":");
    por_uint8(&w, gpo->pdol_info.itens_zerados);
    por_s(&w, ",\"pdol_bytes\":");
    por_uint8(&w, gpo->pdol_info.bytes);
    por_s(&w, ",\"pdol_detalhe_truncado\":");
    por_bool(&w, gpo->pdol_info.detalhe_truncado);
    if(gpo->estrutura_valida) {
        por_s(&w, ",\"aip\":");
        por_hex(&w, gpo->aip, 2);
        por_s(&w, ",\"afl_entradas\":");
        por_uint8(&w, gpo->afl_entradas);
    }
    return fechar(&w);
}

size_t sonda_json_avaliacao(
    char* dst, size_t max, SondaEstado e, const SondaAid* aid, const SondaAvaliacao* avaliacao) {
    const char* estado = nome_estado(e);
    if(!estado || !aid || aid->aid_n > SONDA_AID_MAX || !avaliacao ||
       !nome_classe(avaliacao->selecao.classe) || !sonda_dado_codigo(avaliacao->dado) ||
       !sonda_gpo_codigo(avaliacao->gpo) || !sonda_achado_codigo(avaliacao->achado))
        return recusar(dst, max);
    Escritor w = abrir(dst, max);
    por_inicio(&w, "avaliacao", estado);
    por_c(&w, ',');
    por_aid_rotulo(&w, aid->aid, aid->aid_n, aid->rotulo, sizeof aid->rotulo);
    por_s(&w, ",\"ativou\":");
    por_bool(&w, avaliacao->ativou);
    por_s(&w, ",\"reagiu\":");
    por_bool(&w, avaliacao->reagiu);
    por_s(&w, ",\"selecao\":\"");
    por_s(&w, nome_classe(avaliacao->selecao.classe));
    por_c(&w, '"');
    if(avaliacao->selecao.sw) {
        uint8_t sw[] = {(uint8_t)(avaliacao->selecao.sw >> 8), (uint8_t)avaliacao->selecao.sw};
        por_s(&w, ",\"select_sw\":");
        por_hex(&w, sw, 2);
        por_s(&w, ",\"select_sentido\":\"");
        por_s(&w, sonda_sw_codigo(avaliacao->selecao.sw, false));
        por_c(&w, '"');
    }
    por_s(&w, ",\"dado\":\"");
    por_s(&w, sonda_dado_codigo(avaliacao->dado));
    por_s(&w, "\",\"gpo\":\"");
    por_s(&w, sonda_gpo_codigo(avaliacao->gpo));
    por_c(&w, '"');
    por_s(&w, ",\"gpo_tentativas\":");
    por_uint8(&w, avaliacao->gpo_tentativas);
    if(!avaliacao->gpo_tentativas) {
        por_s(&w, ",\"gpo_pulo\":\"");
        por_s(&w, sonda_gpo_pulo_codigo(avaliacao->gpo_pulo));
        por_c(&w, '"');
    }
    por_s(&w, ",\"gpo_misto\":");
    por_bool(&w, avaliacao->gpo_misto);
    if(avaliacao->gpo_sw) {
        uint8_t sw[] = {(uint8_t)(avaliacao->gpo_sw >> 8), (uint8_t)avaliacao->gpo_sw};
        por_s(&w, ",\"gpo_sw\":");
        por_hex(&w, sw, 2);
        por_s(&w, ",\"gpo_sentido\":\"");
        por_s(&w, sonda_sw_codigo(avaliacao->gpo_sw, true));
        por_c(&w, '"');
    }
    por_s(&w, ",\"achado\":\"");
    por_s(&w, sonda_achado_codigo(avaliacao->achado));
    por_s(&w, "\",\"falha_confirmada\":");
    por_bool(&w, avaliacao->falha_confirmada);
    por_s(&w, ",\"porque\":");
    por_texto(&w, sonda_achado_porque(avaliacao->achado), (size_t)-1);
    por_s(&w, ",\"limite\":\"A sonda nao verifica politica de divulgacao nem autorizacao de pagamento.\"");
    return fechar(&w);
}

static const char* pdol_origem_codigo(SondaPdolOrigem origem) {
    switch(origem) {
    case SondaPdolValorDisponivel: return "valor_disponivel";
    case SondaPdolTagSemValor: return "zerado_tag_sem_valor";
    case SondaPdolComprimentoIncompativel: return "zerado_comprimento_incompativel";
    default: return NULL;
    }
}

size_t sonda_json_pdol_item(
    char* dst, size_t max, SondaEstado e, uint8_t repeticao, const SondaAid* aid,
    const SondaPdolItem* item) {
    const char* estado = nome_estado(e);
    if(!estado || repeticao >= SONDA_REPETICOES || !aid || aid->aid_n > SONDA_AID_MAX ||
       !item || !pdol_origem_codigo(item->origem)) return recusar(dst, max);
    Escritor w = abrir(dst, max);
    por_inicio(&w, "pdol_item", estado);
    por_s(&w, ",\"rep\":");
    por_c(&w, (char)('1' + repeticao));
    por_c(&w, ',');
    por_aid_rotulo(&w, aid->aid, aid->aid_n, aid->rotulo, sizeof aid->rotulo);
    uint8_t b[] = {(uint8_t)(item->tag >> 16), (uint8_t)(item->tag >> 8), (uint8_t)item->tag};
    size_t p = item->tag > 0xFFFF ? 0 : item->tag > 0xFF ? 1 : 2;
    por_s(&w, ",\"tag\":");
    por_hex(&w, b + p, 3 - p);
    por_s(&w, ",\"comprimento\":");
    por_uint8(&w, item->comprimento);
    por_s(&w, ",\"origem\":\"");
    por_s(&w, pdol_origem_codigo(item->origem));
    por_c(&w, '"');
    return fechar(&w);
}

size_t sonda_json_ndef_ensaio(
    char* dst, size_t max, SondaEstado estado, bool realizado, bool imagem, const char* uri,
    bool customizada, const SondaNdefStats* stats, const SondaNdefAvaliacao* avaliacao) {
    const char* estado_nome = nome_estado(estado);
    if(!estado_nome || (!imagem && (!uri || !sonda_ndef_uri_validar(uri, strlen(uri)))) ||
       (realizado && (!stats || !avaliacao ||
       !sonda_ndef_observacao_codigo(avaliacao->observacao) || !avaliacao->achado ||
       !avaliacao->porque))) return recusar(dst, max);
    Escritor w = abrir(dst, max);
    por_inicio(&w, "ndef_ensaio", estado_nome);
    por_s(&w, ",\"estado_origem\":\"operador\",\"modo\":\"");
    por_s(&w, imagem ? "etiqueta_ndef_imagem_type4a" : "etiqueta_ndef_type4a");
    if(imagem) {
        por_s(&w, "\",\"mime\":\"image/png\",\"imagem\":\"FLIPPER ");
        por_c(&w, (char)('1' + estado));
        por_c(&w, '"');
    } else {
        por_s(&w, "\",\"uri\":");
        por_texto(&w, uri, SONDA_NDEF_URI_MAX);
        por_s(&w, ",\"uri_origem\":\"");
        por_s(&w, customizada ? "arquivo" : "padrao");
        por_c(&w, '"');
    }
    por_s(&w, ",\"realizado\":");
    por_bool(&w, realizado);
    if(!realizado) {
        por_s(&w, ",\"achado\":\"estado_pulado\",\"falha_confirmada\":false,");
        por_s(&w, "\"porque\":\"Estado pulado pelo operador; sem leitura ou efeito observado.\"");
        return fechar(&w);
    }
    por_s(&w, ",\"select_app\":");
    por_uint16(&w, stats->select_app);
    por_s(&w, ",\"select_cc\":");
    por_uint16(&w, stats->select_cc);
    por_s(&w, ",\"read_cc\":");
    por_uint16(&w, stats->read_cc);
    por_s(&w, ",\"select_ndef\":");
    por_uint16(&w, stats->select_ndef);
    por_s(&w, ",\"read_ndef\":");
    por_uint16(&w, stats->read_ndef);
    por_s(&w, ",\"mensagem_completa\":");
    por_bool(&w, stats->mensagem_completa);
    por_s(&w, ",\"escrita_recusada\":");
    por_uint16(&w, stats->escrita_recusada);
    por_s(&w, ",\"comando_nao_suportado\":");
    por_uint16(&w, stats->comando_nao_suportado);
    por_s(&w, ",\"observacao_origem\":\"operador\",\"observacao\":\"");
    por_s(&w, sonda_ndef_observacao_codigo(avaliacao->observacao));
    por_s(&w, "\",\"achado\":\"");
    por_s(&w, avaliacao->achado);
    por_s(&w, "\",\"falha_confirmada\":");
    por_bool(&w, avaliacao->falha_confirmada);
    por_s(&w, ",\"porque\":");
    por_texto(&w, avaliacao->porque, (size_t)-1);
    por_s(&w, imagem ?
        ",\"limite\":\"O Flipper nao ve a tela nem confirma gravacao na Galeria.\"" :
        ",\"limite\":\"O Flipper nao ve a tela nem confirma efeito no app.\"");
    return fechar(&w);
}
