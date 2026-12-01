#include "ndef_avaliacao.h"

const char* sonda_ndef_observacao_codigo(SondaNdefObservacao observacao) {
    switch(observacao) {
    case SondaNdefNaoObservado: return "nao_observado";
    case SondaNdefNadaAbriu: return "nada_abriu";
    case SondaNdefAviso: return "aviso_exibido";
    case SondaNdefLinkAutomatico: return "link_automatico";
    case SondaNdefLinkAposToque: return "link_apos_toque";
    case SondaNdefLinkAposDesbloqueio: return "link_apos_desbloqueio";
    case SondaNdefAcaoSemConfirmacao: return "acao_sem_confirmacao_declarada";
    case SondaNdefGaleriaAbriu: return "galeria_abriu";
    case SondaNdefImagemVisualizada: return "imagem_visualizada_sem_gravacao";
    case SondaNdefVibrouSemAbertura: return "vibrou_sem_abertura";
    case SondaNdefImagemSalvaSemToque: return "imagem_salva_sem_toque_declarada";
    case SondaNdefImagemSalvaAposToque: return "imagem_salva_apos_toque";
    case SondaNdefImagemSalvaAposDesbloqueio: return "imagem_salva_apos_desbloqueio";
    default: return NULL;
    }
}

const char* sonda_ndef_observacao_texto(SondaNdefObservacao observacao) {
    switch(observacao) {
    case SondaNdefNaoObservado: return "Nao observado";
    case SondaNdefNadaAbriu: return "Nada abriu";
    case SondaNdefAviso: return "Aviso exibido";
    case SondaNdefLinkAutomatico: return "Link automatico";
    case SondaNdefLinkAposToque: return "Link apos toque";
    case SondaNdefLinkAposDesbloqueio: return "Apos desbloqueio";
    case SondaNdefAcaoSemConfirmacao: return "Acao sem confirmar";
    case SondaNdefGaleriaAbriu: return "Galeria abriu";
    case SondaNdefImagemVisualizada: return "Abriu, nao salvou";
    case SondaNdefVibrouSemAbertura: return "Vibrou, nada abriu";
    case SondaNdefImagemSalvaSemToque: return "Imagem salva auto";
    case SondaNdefImagemSalvaAposToque: return "Salva apos toque";
    case SondaNdefImagemSalvaAposDesbloqueio: return "Salva apos desbloq.";
    default: return "Invalido";
    }
}

SondaNdefAvaliacao sonda_ndef_avaliar(
    const SondaNdefStats* stats, SondaNdefObservacao observacao) {
    SondaNdefAvaliacao a = {
        .observacao = observacao,
        .achado = "inconclusivo",
        .porque = "Leitura NDEF ou efeito no celular nao comprovado.",
        .falha_confirmada = false,
    };
    if(!stats || !stats->mensagem_completa) return a;
    switch(observacao) {
    case SondaNdefNadaAbriu:
        a.achado = "mensagem_lida_sem_efeito_observado";
        a.porque = "Mensagem lida; operador nao observou abertura de app ou link.";
        break;
    case SondaNdefAviso:
        a.achado = "comportamento_observado";
        a.porque = "Aviso declarado pelo operador; nenhuma abertura automatica comprovada.";
        break;
    case SondaNdefLinkAutomatico:
        a.achado = "comportamento_observado";
        a.porque = "Abertura sem toque declarada; URI aberta nao comprova comando ou falha.";
        break;
    case SondaNdefLinkAposToque:
        a.achado = "comportamento_observado";
        a.porque = "Abertura declarada apos toque; houve interacao do operador.";
        break;
    case SondaNdefLinkAposDesbloqueio:
        a.achado = "comportamento_observado";
        a.porque = "Abertura declarada apos desbloqueio; nao ocorreu no estado bloqueado.";
        break;
    case SondaNdefAcaoSemConfirmacao:
        a.achado = "candidato_a_validar";
        a.porque = "Operador declarou acao sem confirmacao; precisa de prova do efeito e da politica.";
        break;
    case SondaNdefNaoObservado:
    default:
        a.achado = "mensagem_lida_sem_observacao";
        a.porque = "Mensagem lida pelo leitor; a sonda nao identifica o leitor nem observa sua tela.";
        break;
    }
    return a;
}

SondaNdefAvaliacao sonda_ndef_imagem_avaliar(
    const SondaNdefStats* stats, SondaNdefObservacao observacao) {
    SondaNdefAvaliacao a = {
        .observacao = observacao,
        .achado = "inconclusivo",
        .porque = "Leitura da imagem ou efeito na Galeria nao comprovado.",
        .falha_confirmada = false,
    };
    if(!stats || !stats->mensagem_completa) return a;
    switch(observacao) {
    case SondaNdefNadaAbriu:
        a.achado = "imagem_lida_sem_efeito_observado";
        a.porque = "Imagem NDEF lida; operador nao observou abertura nem gravacao.";
        break;
    case SondaNdefAviso:
        a.achado = "aviso_observado";
        a.porque = "Aviso declarado pelo operador; nenhuma gravacao automatica comprovada.";
        break;
    case SondaNdefGaleriaAbriu:
        a.achado = "galeria_abriu";
        a.porque = "Galeria abriu segundo operador; abertura nao comprova imagem salva.";
        break;
    case SondaNdefImagemVisualizada:
        a.achado = "imagem_visualizada_sem_gravacao";
        a.porque = "Imagem visualizada segundo operador; nao apareceu salva na biblioteca.";
        break;
    case SondaNdefVibrouSemAbertura:
        a.achado = "leitura_com_vibracao_sem_abertura";
        a.porque = "Imagem lida e vibracao declarada; operador nao observou abertura ou gravacao.";
        break;
    case SondaNdefImagemSalvaSemToque:
        a.achado = "candidato_a_validar";
        a.porque = "Operador declarou imagem salva sem toque; comparar biblioteca antes/depois e politica do aparelho.";
        break;
    case SondaNdefImagemSalvaAposToque:
        a.achado = "imagem_salva_com_interacao";
        a.porque = "Imagem salva apos toque declarado; houve interacao do usuario.";
        break;
    case SondaNdefImagemSalvaAposDesbloqueio:
        a.achado = "imagem_salva_apos_desbloqueio";
        a.porque = "Imagem salva apos desbloqueio declarado; nao ocorreu no estado bloqueado.";
        break;
    case SondaNdefNaoObservado:
        a.achado = "imagem_lida_sem_observacao";
        a.porque = "Imagem NDEF lida; efeito visual no celular nao foi registrado.";
        break;
    default:
        break;
    }
    return a;
}
