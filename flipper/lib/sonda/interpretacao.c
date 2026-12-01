#include "interpretacao.h"

SondaAvaliacao sonda_avaliar(
    SondaResultado selecao, bool medido, bool ativou, bool reagiu,
    bool sem_desbloqueio, SondaTipoDado dado, const SondaGpoResumo* gpo, size_t gpo_n) {
    SondaAvaliacao a = {0};
    a.selecao = selecao;
    a.medido = medido;
    a.ativou = ativou;
    a.reagiu = reagiu;
    a.sem_desbloqueio = sem_desbloqueio;
    a.dado = dado;
    a.gpo = SondaGpoNaoTentado;
    a.gpo_pulo = SondaGpoPuloSemMotivo;
    a.achado = SondaInconclusivo;
    /* A sonda nao verifica politicas do provedor nem autoriza pagamento. */
    a.falha_confirmada = false;

    uint16_t primeiro_sw = 0;
    bool primeiro = true;
    if(gpo) for(size_t i = 0; i < gpo_n; i++) {
        if(!gpo[i].tentou) {
            if(a.gpo_pulo == SondaGpoPuloSemMotivo && gpo[i].pulo != SondaGpoPuloSemMotivo)
                a.gpo_pulo = gpo[i].pulo;
            continue;
        }
        if(a.gpo_tentativas < UINT8_MAX) a.gpo_tentativas++;
        uint16_t sw = gpo[i].resultado.sw;
        if(!primeiro && sw != primeiro_sw) a.gpo_misto = true;
        if(primeiro) { primeiro_sw = sw; primeiro = false; }
        SondaGpoFase fase = SondaGpoSemResposta;
        if(sw == 0x9000)
            fase = gpo[i].estrutura_valida ? SondaGpoAceito : SondaGpoFormatoInvalido;
        else if(sw)
            fase = SondaGpoRecusado;
        if(fase > a.gpo) {
            a.gpo = fase;
            a.gpo_sw = sw;
        }
    }
    if(a.gpo_tentativas) a.gpo_pulo = SondaGpoPuloSemMotivo;
    if(!medido || selecao.classe == SondaSemResposta || selecao.classe == SondaInvalida)
        return a;
    if(selecao.classe == SondaRecusou) {
        a.achado = SondaSelectRecusado;
        return a;
    }
    if(sem_desbloqueio && dado != SondaDadoNenhum)
        a.achado = SondaMetadadosNoBloqueio;
    else if(a.gpo == SondaGpoAceito)
        a.achado = SondaProcessamentoAceito;
    else if(a.gpo == SondaGpoRecusado)
        a.achado = SondaGpoNegado;
    else
        a.achado = SondaApenasSelecao;
    return a;
}

const char* sonda_sw_codigo(uint16_t sw, bool gpo) {
    switch(sw) {
    case 0: return "sem_status";
    case 0x9000: return gpo ? "gpo_aceito" : "aplicacao_selecionada";
    case 0x6982: return "condicao_de_seguranca_nao_satisfeita";
    case 0x6985: return "condicoes_nao_satisfeitas";
    case 0x6986: return "comando_nao_permitido";
    case 0x6A80: return "dados_incorretos";
    case 0x6A82: return gpo ? "recurso_nao_encontrado" : "aid_nao_encontrado";
    case 0x6700: return "comprimento_incorreto";
    case 0x6D00: return "instrucao_nao_suportada";
    case 0x6E00: return "classe_nao_suportada";
    default: return "status_sem_causa_mapeada";
    }
}

const char* sonda_sw_texto(uint16_t sw, bool gpo) {
    switch(sw) {
    case 0: return "Sem status do alvo";
    case 0x9000: return gpo ? "GPO aceito" : "App selecionado";
    case 0x6982: return "Seguranca exigida";
    case 0x6985: return "Condicoes nao atendidas";
    case 0x6986: return "Comando nao permitido";
    case 0x6A80: return "Dados recusados";
    case 0x6A82: return gpo ? "Recurso nao encontrado" : "AID nao encontrado";
    case 0x6700: return "Tamanho incorreto";
    case 0x6D00: return "Instrucao nao aceita";
    case 0x6E00: return "Classe nao aceita";
    default: return "Motivo nao mapeado";
    }
}

const char* sonda_dado_codigo(SondaTipoDado dado) {
    switch(dado) {
    case SondaDadoNenhum: return "nenhum";
    case SondaDadoInventario: return "inventario_ppse";
    case SondaDadoRotulo: return "rotulo_fci";
    default: return NULL;
    }
}

const char* sonda_gpo_codigo(SondaGpoFase gpo) {
    switch(gpo) {
    case SondaGpoNaoTentado: return "nao_tentado";
    case SondaGpoSemResposta: return "sem_resposta";
    case SondaGpoRecusado: return "recusado";
    case SondaGpoAceito: return "aceito";
    case SondaGpoFormatoInvalido: return "resposta_nao_interpretada";
    default: return NULL;
    }
}

const char* sonda_gpo_pulo_codigo(SondaGpoPulo pulo) {
    switch(pulo) {
    case SondaGpoPuloSemMotivo: return "nao_registrado";
    case SondaGpoPuloNaoElegivel: return "aid_nao_elegivel";
    case SondaGpoPuloSelectNaoAceito: return "select_nao_aceito";
    case SondaGpoPuloPdolInvalido: return "pdol_invalido";
    case SondaGpoPuloCancelado: return "medicao_cancelada";
    case SondaGpoPuloComandoNaoMontado: return "comando_nao_montado";
    case SondaGpoPuloAlvoNaoAtivou: return "alvo_nao_ativou";
    default: return NULL;
    }
}

const char* sonda_gpo_pulo_texto(SondaGpoPulo pulo) {
    switch(pulo) {
    case SondaGpoPuloNaoElegivel: return "AID fora do GPO";
    case SondaGpoPuloSelectNaoAceito: return "SELECT nao foi 9000";
    case SondaGpoPuloPdolInvalido: return "PDOL invalido";
    case SondaGpoPuloCancelado: return "Medicao cancelada";
    case SondaGpoPuloComandoNaoMontado: return "Comando rejeitado";
    case SondaGpoPuloAlvoNaoAtivou: return "Alvo nao ativou";
    case SondaGpoPuloSemMotivo:
    default: return "Motivo nao registrado";
    }
}

const char* sonda_achado_codigo(SondaAchado a) {
    switch(a) {
    case SondaInconclusivo: return "inconclusivo";
    case SondaApenasSelecao: return "apenas_selecao";
    case SondaSelectRecusado: return "select_recusado";
    case SondaGpoNegado: return "gpo_recusado";
    case SondaProcessamentoAceito: return "processamento_aceito";
    case SondaMetadadosNoBloqueio: return "metadados_no_bloqueio";
    default: return NULL;
    }
}

const char* sonda_achado_porque(SondaAchado a) {
    switch(a) {
    case SondaInconclusivo:
        return "Sem ativacao ou resposta suficiente; isso nao prova protecao.";
    case SondaApenasSelecao:
        return "SELECT confirma selecao do AID, nao dados da conta nem pagamento.";
    case SondaSelectRecusado:
        return "SELECT foi recusado nesta medicao; isso nao prova ausencia do app.";
    case SondaGpoNegado:
        return "GPO negado nesta etapa; a causa e a seguranca geral seguem desconhecidas.";
    case SondaProcessamentoAceito:
        return "AIP/AFL indicam processamento; isso nao prova pagamento autorizado.";
    case SondaMetadadosNoBloqueio:
        return "Inventario ou rotulo visivel sem unlock; relevancia depende da sensibilidade e politica.";
    default:
        return NULL;
    }
}
