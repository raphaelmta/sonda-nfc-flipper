/* Sonda NFC — app guiado para Flipper Zero (firmware Momentum, canal dev).
 *
 * Abrir o app e encostar no aparelho; o Flipper conduz os tres estados de tela.
 * Nada e instalado nem digitado no celular. O leitor NFC esta em sonda_scan.c,
 * onde ficam as travas de SELECT e GPO. Aqui ficam as telas, o
 * fluxo, o calculo do nivel de atencao e o relatorio.
 */
#include "sonda_nfc_i.h"

/* ---- textos fixos ---- */
static const char* EST_NOME[SondaEstadosN] = {"Desbloqueado", "Bloqueado", "Tela apagada"};
static const char* NDEF_PREPARO[SondaEstadosN] = {
    "Desbloqueie a tela",
    "Bloqueie, tela acesa",
    "Bloqueie, tela apagada",
};
static const SondaNdefObservacao NDEF_IMAGEM_OPCOES[] = {
    SondaNdefNaoObservado,
    SondaNdefNadaAbriu,
    SondaNdefAviso,
    SondaNdefGaleriaAbriu,
    SondaNdefImagemVisualizada,
    SondaNdefVibrouSemAbertura,
    SondaNdefImagemSalvaSemToque,
    SondaNdefImagemSalvaAposToque,
    SondaNdefImagemSalvaAposDesbloqueio,
};

static const char* AJUDA[] = {
    "O que a Sonda faz:",
    "compara 3 estados da",
    "tela: livre, bloqueada",
    "e apagada.",
    "v: etiqueta URI.",
    ">: imagem PNG FLIPPER.",
    "<: identifica protocolos.",
    "O celular le a etiqueta;",
    "anote abertura ou salvo.",
    "",
    "SELECT: app presente?",
    "PPSE: lista apps de pag.",
    "FCI: rotulo do app.",
    "GPO: inicio do processo",
    "EMV, sem concluir pagto.",
    "",
    "9000: comando aceito.",
    "6986: comando negado.",
    "Causa exata nao e vista.",
    "Sem resposta: inconclusivo.",
    "",
    "SELECT e rotulo visivel",
    "nao provam fraude.",
    "Falha exige dado sensivel",
    "ou acao protegida sem",
    "autorizacao, contra a",
    "politica esperada.",
    "A sonda nao prova pagto",
    "nem protecao completa.",
    "",
    "Use so em aparelho seu",
    "ou com autorizacao.",
};
#define AJUDA_N (sizeof(AJUDA) / sizeof(AJUDA[0]))
#define AJUDA_VIS 7

/* ---- utilitarios ---- */
/* Pior (maior) estado em que a aplicacao respondeu, ou -1 se nunca respondeu.
 * A ordem Desbloqueado<Bloqueado<TelaApagada e a mesma do nivel de atencao. */
static int sonda_pior_estado_resp(const SondaApp* app, uint8_t i) {
    int pior = -1;
    for(int e = 0; e < SondaEstadosN; e++)
        if(app->med[e].feito && sonda_resumo(&app->med[e], i) == SondaRespondeu) pior = e;
    return pior;
}

static const char* sonda_estado_curto(int e) {
    switch(e) {
    case SondaDesbloqueado: return "desbloqueado";
    case SondaBloqueadoTelaAcesa: return "bloqueado";
    case SondaTelaApagada: return "TELA APAGADA";
    default: return "-";
    }
}

/* Indices das aplicacoes que responderam em algum estado. Devolve a quantidade. */
static uint8_t sonda_responderam(const SondaApp* app, uint8_t* idx, uint8_t max) {
    uint8_t n = 0;
    for(uint8_t i = 0; i < app->catalogo.n && n < max; i++)
        if(sonda_pior_estado_resp(app, i) >= 0) idx[n++] = i;
    return n;
}

static bool sonda_eh_ppse_idx(const SondaApp* app, uint8_t i) {
    static const uint8_t PPSE[] =
        {0x32, 0x50, 0x41, 0x59, 0x2E, 0x53, 0x59, 0x53, 0x2E, 0x44, 0x44, 0x46, 0x30, 0x31};
    const SondaAid* a = &app->catalogo.itens[i];
    return a->aid_n == sizeof(PPSE) && memcmp(a->aid, PPSE, sizeof(PPSE)) == 0;
}

static SondaResultado sonda_select_estado(const SondaApp* app, SondaEstado e, uint8_t i) {
    SondaResultado sem = {SondaSemResposta, 0};
    if(!app->med[e].feito) return sem;
    SondaResultado recusou = sem;
    for(uint8_t rep = 0; rep < SONDA_REPETICOES; rep++) {
        SondaResultado r = app->med[e].r[i][rep];
        if(r.classe == SondaRespondeu) return r;
        if(r.classe == SondaRecusou && recusou.classe != SondaRecusou) recusou = r;
    }
    return recusou;
}

static SondaTipoDado sonda_dado_estado(const SondaApp* app, SondaEstado e, uint8_t i) {
    if(sonda_eh_ppse_idx(app, i) && app->dir_tem[e] && app->dir[e].n)
        return SondaDadoInventario;
    if(app->fci[e][i].tem) return SondaDadoRotulo;
    return SondaDadoNenhum;
}

static SondaAvaliacao sonda_avaliacao_estado(const SondaApp* app, SondaEstado e, uint8_t i) {
    bool ativou = false;
    for(uint8_t rep = 0; rep < SONDA_REPETICOES; rep++)
        if(app->med[e].ativou[rep]) ativou = true;
    return sonda_avaliar(
        sonda_select_estado(app, e, i), app->med[e].feito, ativou, app->estado_detectou[e],
        e != SondaDesbloqueado, sonda_dado_estado(app, e, i), app->gpo[e][i],
        SONDA_REPETICOES);
}

/* Monta, em out, o dado que o alvo divulgou para a aplicacao i, no pior estado
 * em que ela respondeu: rotulo/nome do FCI, ou a lista de cartoes do diretorio
 * (PPSE), ou "(so presenca)" quando so houve resposta sem dado. */
static void sonda_exposto_texto(const SondaApp* app, uint8_t i, char* out, size_t n) {
    out[0] = '\0';
    int e = sonda_pior_estado_resp(app, i);
    if(e < 0) return;

    const SondaFci* f = &app->fci[e][i];
    if(f->tem) {
        if(f->label[0] && f->preferido[0] && strcmp(f->label, f->preferido) != 0)
            snprintf(out, n, "%s / %s", f->label, f->preferido);
        else
            snprintf(out, n, "%s", f->label[0] ? f->label : f->preferido);
        return;
    }
    if(sonda_eh_ppse_idx(app, i) && app->dir_tem[e] && app->dir[e].n > 0) {
        size_t pos = 0;
        for(uint8_t k = 0; k < app->dir[e].n && pos + 1 < n; k++) {
            const char* rot = app->dir[e].itens[k].rotulo;
            if(rot[0] == '\0') rot = "(cartao)";
            int w = snprintf(out + pos, n - pos, "%s%s", pos ? ", " : "", rot);
            if(w <= 0) break;
            pos += (size_t)w;
        }
        return;
    }
    snprintf(out, n, "(so presenca)");
}

static void sonda_redesenhar(SondaApp* app) {
    with_view_model(app->canvas, SondaCanvasModel * model, { UNUSED(model); }, true);
}

static void sonda_ir(SondaApp* app, SondaTela t) {
    app->tela = t;
    if(t == SondaTelaRotulo) {
        text_input_set_header_text(app->texto, app->modo == SondaModoIdentificacao ?
            "Alvo: rotulo curto" : "Aparelho: modelo + versao");
        view_dispatcher_switch_to_view(app->vd, SondaViewTexto);
    } else {
        view_dispatcher_switch_to_view(app->vd, SondaViewCanvas);
        sonda_redesenhar(app);
    }
}

static void sonda_calcular_niveis(SondaApp* app) {
    app->nivel_sessao = SondaEsperado;
    app->nivel_pior_aid = 0;
    for(uint8_t i = 0; i < app->catalogo.n; i++) {
        SondaClasse por[SondaEstadosN];
        /* estado nao medido (pulado ou cancelado) nao pode contar como resposta:
         * o memset zera a tabela e SondaRespondeu e o valor 0 do enum. */
        for(uint8_t e = 0; e < SondaEstadosN; e++)
            por[e] = app->med[e].feito ? sonda_resumo(&app->med[e], i) : SondaSemResposta;
        app->nivel[i] = sonda_atencao_aid(por);
    }
    app->nivel_sessao = sonda_atencao_sessao(app->nivel, app->catalogo.n);
    for(uint8_t i = 0; i < app->catalogo.n; i++) {
        if(app->nivel[i] == app->nivel_sessao && app->nivel_sessao != SondaEsperado) {
            app->nivel_pior_aid = i;
            break;
        }
    }
}

static void sonda_proximo_estado(SondaApp* app) {
    if(app->estado_atual + 1 < SondaEstadosN) {
        app->estado_atual++;
        sonda_ir(app, SondaTelaInstrucao);
    } else {
        sonda_calcular_niveis(app);
        app->result_scroll = 0;
        sonda_ir(app, SondaTelaResultado);
    }
}

/* ---- relatorio ---- */
static void sonda_escrever(File* f, const char* s) {
    if(s && s[0]) storage_file_write(f, s, strlen(s));
}

static void sonda_salvar(SondaApp* app) {
    app->salvou_ok = false;
    DateTime dt;
    furi_hal_rtc_get_datetime(&dt);
    char data[24];
    snprintf(
        data,
        sizeof(data),
        "%04u%02u%02u-%02u%02u%02u",
        dt.year,
        dt.month,
        dt.day,
        dt.hour,
        dt.minute,
        dt.second);
    char nome[48];
    sonda_nome_arquivo(data, app->rotulo, nome, sizeof(nome));

    storage_common_mkdir(app->storage, SONDA_DIR_SONDA);
    storage_common_mkdir(app->storage, SONDA_DIR_SONDA "/relatorios");
    const char* sufixo = app->modo == SondaModoIdentificacao ? "-ident" :
        app->modo == SondaModoEtiquetaImagem ? "-ndef-img" :
        app->modo == SondaModoEtiquetaNdef ? "-ndef" : "";
    snprintf(
        app->caminho_salvo, sizeof(app->caminho_salvo), SONDA_DIR_SONDA "/relatorios/%s%s.jsonl",
        nome, sufixo);

    File* f = storage_file_alloc(app->storage);
    if(storage_file_open(f, app->caminho_salvo, FSAM_WRITE, FSOM_CREATE_ALWAYS)) {
        char buf[1100];
        sonda_json_sessao(buf, sizeof(buf), app->rotulo, SONDA_VERSAO, true);
        sonda_escrever(f, buf);
        if(app->modo == SondaModoIdentificacao) {
            size_t n = sonda_json_identificacao(buf, sizeof(buf), &app->identificacao);
            app->salvou_ok = n && storage_file_write(f, buf, n) == n;
            storage_file_close(f);
            storage_file_free(f);
            return;
        }
        if(app->modo != SondaModoLeitor) {
            bool completo = true;
            for(uint8_t e = 0; e < SondaEstadosN; e++) {
                SondaNdefAvaliacao aval = app->modo == SondaModoEtiquetaImagem ?
                    sonda_ndef_imagem_avaliar(&app->ndef_stats[e], app->ndef_observacao[e]) :
                    sonda_ndef_avaliar(&app->ndef_stats[e], app->ndef_observacao[e]);
                size_t n = sonda_json_ndef_ensaio(
                    buf, sizeof(buf), (SondaEstado)e, app->ndef_feito[e],
                    app->modo == SondaModoEtiquetaImagem,
                    app->modo == SondaModoEtiquetaImagem ? NULL : app->ndef_uri,
                    app->ndef_uri_customizada,
                    app->ndef_feito[e] ? &app->ndef_stats[e] : NULL,
                    app->ndef_feito[e] ? &aval : NULL);
                if(!n || storage_file_write(f, buf, n) != n) completo = false;
            }
            app->salvou_ok = completo;
            storage_file_close(f);
            storage_file_free(f);
            return;
        }
        for(uint8_t e = 0; e < SondaEstadosN; e++) {
            if(!app->med[e].feito) continue;
            for(uint8_t rep = 0; rep < SONDA_REPETICOES; rep++) {
                if(!app->obs[e][rep].tem) continue;
                size_t n = sonda_json_observaveis(buf, sizeof(buf), e, rep, &app->obs[e][rep]);
                if(n) storage_file_write(f, buf, n);
            }
            for(uint8_t i = 0; i < app->catalogo.n; i++) {
                for(uint8_t rep = 0; rep < SONDA_REPETICOES; rep++) {
                    sonda_json_medicao(
                        buf,
                        sizeof(buf),
                        e,
                        rep,
                        app->med[e].ativou[rep],
                        &app->catalogo.itens[i],
                        app->med[e].r[i][rep]);
                    sonda_escrever(f, buf);
                }
            }
        }
        for(uint8_t e = 0; e < SondaEstadosN; e++) {
            if(app->dir_tem[e]) {
                sonda_json_diretorio(buf, sizeof(buf), e, &app->dir[e]);
                sonda_escrever(f, buf);
            }
        }
        for(uint8_t e = 0; e < SondaEstadosN; e++) {
            if(app->estado_detectou[e]) {
                sonda_json_nota(buf, sizeof(buf), e, "alvo reagiu ao campo, sem ativacao 4A");
                sonda_escrever(f, buf);
            }
        }
        /* dado exposto: o que cada aplicacao divulgou na resposta ao SELECT */
        for(uint8_t e = 0; e < SondaEstadosN; e++) {
            for(uint8_t i = 0; i < app->catalogo.n; i++) {
                if(app->fci[e][i].tem) {
                    sonda_json_exposto(buf, sizeof(buf), e, &app->catalogo.itens[i], &app->fci[e][i]);
                    sonda_escrever(f, buf);
                }
            }
        }
        for(uint8_t e = 0; e < SondaEstadosN; e++) {
            for(uint8_t i = 0; i < app->catalogo.n; i++) {
                for(uint8_t rep = 0; rep < SONDA_REPETICOES; rep++) {
                    if(app->gpo[e][i][rep].tentou) {
                        sonda_json_gpo(
                            buf, sizeof(buf), e, rep, &app->catalogo.itens[i],
                            &app->gpo[e][i][rep]);
                        sonda_escrever(f, buf);
                        const SondaPdolInfo* info = &app->gpo[e][i][rep].pdol_info;
                        for(uint8_t k = 0; k < info->detalhe_n; k++) {
                            sonda_json_pdol_item(
                                buf, sizeof(buf), e, rep, &app->catalogo.itens[i],
                                &info->detalhes[k]);
                            sonda_escrever(f, buf);
                        }
                    }
                }
            }
        }
        for(uint8_t e = 0; e < SondaEstadosN; e++) {
            if(!app->med[e].feito) continue;
            for(uint8_t i = 0; i < app->catalogo.n; i++) {
                SondaAvaliacao aval = sonda_avaliacao_estado(app, e, i);
                sonda_json_avaliacao(buf, sizeof(buf), e, &app->catalogo.itens[i], &aval);
                sonda_escrever(f, buf);
                sonda_json_resumo(
                    buf, sizeof(buf), e, &app->catalogo.itens[i], sonda_resumo(&app->med[e], i));
                sonda_escrever(f, buf);
            }
        }
        for(uint8_t i = 0; i < app->catalogo.n; i++) {
            sonda_json_atencao(buf, sizeof(buf), &app->catalogo.itens[i], app->nivel[i]);
            sonda_escrever(f, buf);
        }
        app->salvou_ok = true;
    }
    storage_file_close(f);
    storage_file_free(f);
}

static void sonda_reset_ensaio(SondaApp* app) {
    memset(&app->identificacao, 0, sizeof(app->identificacao));
    app->ident_scroll = 0;
    memset(&app->ndef_tag, 0, sizeof(app->ndef_tag));
    memset(app->ndef_stats, 0, sizeof(app->ndef_stats));
    memset(app->ndef_feito, 0, sizeof(app->ndef_feito));
    for(uint8_t e = 0; e < SondaEstadosN; e++)
        app->ndef_observacao[e] = SondaNdefNaoObservado;
    for(uint8_t e = 0; e < SondaEstadosN; e++) {
        memset(&app->med[e], 0, sizeof(SondaMedicaoEstado));
        memset(&app->dir[e], 0, sizeof(SondaDiretorio));
        memset(app->fci[e], 0, sizeof(app->fci[e]));
        memset(app->gpo[e], 0, sizeof(app->gpo[e]));
        app->dir_tem[e] = false;
        app->estado_detectou[e] = false;
    }
    app->estado_atual = 0;
    memset(app->obs, 0, sizeof(app->obs));
}

/* ---- desenho por tela ---- */
static void desenha_abertura(Canvas* c) {
    canvas_set_font(c, FontPrimary);
    canvas_draw_str(c, 2, 12, "Sonda NFC");
    canvas_set_font(c, FontSecondary);
    canvas_draw_str(c, 2, 26, "Identifico tags e");
    canvas_draw_str(c, 2, 35, "aparelhos por NFC.");
    canvas_draw_str(c, 2, 44, "Use alvos autorizados.");
    canvas_draw_str(c, 2, 53, "< identificar");
    canvas_draw_str(c, 2, 62, "OK ler v URL > foto");
}

static void desenha_ident_instrucao(Canvas* c) {
    canvas_set_font(c, FontPrimary);
    canvas_draw_str(c, 2, 12, "Identificar NFC");
    canvas_set_font(c, FontSecondary);
    canvas_draw_str(c, 2, 29, "Encoste tag ou aparelho.");
    canvas_draw_str(c, 2, 40, "Mostra protocolos vistos.");
    canvas_draw_str(c, 2, 51, "Sem tentativa de senha.");
    canvas_draw_str(c, 2, 62, "[OK] iniciar");
}

static void desenha_ident_ativo(Canvas* c, SondaApp* app) {
    canvas_set_font(c, FontPrimary);
    canvas_draw_str(c, 2, 12, "Buscando protocolos");
    canvas_set_font(c, FontSecondary);
    canvas_draw_str(c, 2, 32, "Encoste e mantenha...");
    if(furi_get_tick() - app->medindo_inicio > furi_ms_to_ticks(6000))
        canvas_draw_str(c, 2, 45, "Nenhum alvo detectado.");
    canvas_draw_str(c, 2, 62, "OK sem alvo   Back");
}

static void desenha_ident_resultado(Canvas* c, SondaApp* app) {
    canvas_set_font(c, FontPrimary);
    canvas_draw_str(c, 2, 12, app->identificacao.incompleto ? "Lista parcial" :
        app->identificacao.detectou ? "Protocolos vistos" : "Sem deteccao");
    canvas_set_font(c, FontSecondary);
    char linha[32];
    snprintf(linha, sizeof(linha), "Tecnologia:%s%s%s%s",
        app->identificacao.tecnologias & SondaTecA ? " A" : "",
        app->identificacao.tecnologias & SondaTecB ? " B" : "",
        app->identificacao.tecnologias & SondaTecV ? " V" : "",
        app->identificacao.tecnologias & SondaTecF ? " F" : "");
    canvas_draw_str(c, 2, 23, linha);
    uint8_t vistos = 0;
    for(uint8_t i = 0; i < SondaProtoN; i++) {
        if(!(app->identificacao.protocolos & ((uint32_t)1u << i))) continue;
        if(vistos >= app->ident_scroll && vistos < app->ident_scroll + 3)
            canvas_draw_str(c, 2, 34 + (vistos - app->ident_scroll) * 9,
                sonda_ident_nome((SondaProtocolo)i));
        vistos++;
    }
    if(!vistos) canvas_draw_str(c, 2, 37, "Resultado inconclusivo.");
    canvas_draw_str(c, 2, 62, "^v lista   OK salva");
}

static void desenha_ndef_instrucao(Canvas* c, SondaApp* app) {
    canvas_set_font(c, FontPrimary);
    canvas_draw_str(c, 2, 12, app->modo == SondaModoEtiquetaImagem ? "NDEF imagem" : "Etiqueta NDEF");
    canvas_set_font(c, FontSecondary);
    canvas_draw_str(c, 2, 25, EST_NOME[app->estado_atual]);
    canvas_draw_str(c, 2, 36, NDEF_PREPARO[app->estado_atual]);
    if(app->modo == SondaModoEtiquetaImagem) {
        char marca[32];
        snprintf(marca, sizeof(marca), "PNG FLIPPER %u, sem URL", app->estado_atual + 1);
        canvas_draw_str(c, 2, 46, marca);
    } else {
        canvas_draw_str(c, 2, 46,
            app->ndef_uri_customizada ? "URI: arquivo proprio" : "URI: example.invalid");
    }
    canvas_draw_str(c, 2, 62, "OK emula   > pula");
}

static void desenha_ndef_ativo(Canvas* c, SondaApp* app) {
    canvas_set_font(c, FontPrimary);
    canvas_draw_str(c, 2, 12, app->modo == SondaModoEtiquetaImagem ? "Imagem ativa" : "NDEF ativo");
    canvas_set_font(c, FontSecondary);
    canvas_draw_str(c, 2, 25, EST_NOME[app->estado_atual]);
    canvas_draw_str(c, 2, 36, "Encoste e observe tela.");
    canvas_draw_str(c, 2, 47, app->modo == SondaModoEtiquetaImagem ?
        "Verifique Galeria depois" : "Observe antes de tocar.");
    canvas_draw_str(c, 2, 62, "OK parar   Back cancela");
}

static void desenha_ndef_resultado(Canvas* c, SondaApp* app) {
    SondaNdefStats* s = &app->ndef_stats[app->estado_atual];
    canvas_set_font(c, FontPrimary);
    canvas_draw_str(c, 2, 11, EST_NOME[app->estado_atual]);
    canvas_set_font(c, FontSecondary);
    char l[36];
    snprintf(l, sizeof(l), "SEL:%u CC:%u NDEF:%u", s->select_app, s->read_cc, s->read_ndef);
    canvas_draw_str(c, 2, 24, l);
    canvas_draw_str(c, 2, 34, s->mensagem_completa ? "Mensagem lida inteira" : "Leitura nao comprovada");
    canvas_draw_str(c, 2, 44, "Efeito no celular:");
    canvas_draw_str(c, 2, 54, sonda_ndef_observacao_texto(app->ndef_observacao[app->estado_atual]));
    canvas_draw_str(c, 2, 64, app->estado_atual + 1 < SondaEstadosN ? "<> muda  OK proximo" : "<> muda   OK salva");
}

static void desenha_ajuda(Canvas* c, SondaApp* app) {
    canvas_set_font(c, FontSecondary);
    uint8_t y = 10;
    for(uint8_t k = 0; k < AJUDA_VIS; k++) {
        uint8_t idx = app->ajuda_scroll + k;
        if(idx >= AJUDA_N) break;
        canvas_draw_str(c, 2, y, AJUDA[idx]);
        y += 9;
    }
}

static void desenha_consentimento(Canvas* c, SondaApp* app) {
    canvas_set_font(c, FontPrimary);
    canvas_draw_str(c, 2, 12, "Confirmar");
    canvas_set_font(c, FontSecondary);
    canvas_draw_str(c, 2, 24, "Este alvo e meu ou");
    canvas_draw_str(c, 2, 33, "tenho permissao para");
    canvas_draw_str(c, 2, 42, "testa-lo. Segure OK 2s.");
    canvas_draw_frame(c, 2, 50, 124, 10);
    uint32_t frac = 0;
    if(app->consent_inicio) {
        uint32_t el = furi_get_tick() - app->consent_inicio;
        frac = el >= 2000 ? 122 : (el * 122) / 2000;
    }
    if(frac) canvas_draw_box(c, 3, 51, frac, 8);
}

static void desenha_instrucao(Canvas* c, SondaApp* app) {
    char cab[20];
    snprintf(cab, sizeof(cab), "Estado %d de 3", app->estado_atual + 1);
    canvas_set_font(c, FontSecondary);
    canvas_draw_str(c, 2, 10, cab);
    canvas_set_font(c, FontPrimary);
    canvas_draw_str(c, 2, 26, EST_NOME[app->estado_atual]);
    canvas_set_font(c, FontSecondary);
    if(app->estado_atual == SondaDesbloqueado) {
        canvas_draw_str(c, 2, 40, "Destrave o celular e");
        canvas_draw_str(c, 2, 49, "encoste na traseira.");
    } else if(app->estado_atual == SondaBloqueadoTelaAcesa) {
        canvas_draw_str(c, 2, 40, "Bloqueie (tela ainda");
        canvas_draw_str(c, 2, 49, "acesa) e encoste.");
    } else {
        canvas_draw_str(c, 2, 40, "Deixe a tela apagar");
        canvas_draw_str(c, 2, 49, "e encoste.");
    }
    canvas_draw_str(c, 2, 62, "[OK] medir      > pular");
}

static void desenha_medindo(Canvas* c, SondaApp* app) {
    canvas_set_font(c, FontPrimary);
    canvas_draw_str(c, 2, 12, EST_NOME[app->estado_atual]);
    canvas_set_font(c, FontSecondary);
    char l[40];
    snprintf(l, sizeof(l), "Rep %d/%d", app->scan_rep + 1, SONDA_REPETICOES);
    canvas_draw_str(c, 2, 26, l);
    if(!app->scan_ativou) {
        if(app->scan_detectou) {
            canvas_draw_str(c, 2, 40, "Reagiu, nao ativou");
            canvas_draw_str(c, 2, 49, "(tipico de iPhone)");
        } else if(furi_get_tick() - app->medindo_inicio > furi_ms_to_ticks(6000)) {
            canvas_draw_str(c, 2, 40, "Sem ativacao ainda.");
            canvas_draw_str(c, 2, 49, "Pode nao responder.");
        } else {
            canvas_draw_str(c, 2, 40, "Encoste o celular e");
            canvas_draw_str(c, 2, 49, "segure...");
        }
        canvas_draw_str(c, 2, 62, "[OK] nao ativou  Back");
    } else {
        uint8_t resp = 0;
        for(uint8_t i = 0; i < app->scan_idx && i < app->catalogo.n; i++)
            if(app->med[app->estado_atual].r[i][app->scan_rep].classe == SondaRespondeu) resp++;
        snprintf(l, sizeof(l), "AID %d/%d  respostas %d", app->scan_idx + 1, app->catalogo.n, resp);
        canvas_draw_str(c, 2, 40, l);
        canvas_draw_frame(c, 2, 46, 124, 7);
        uint32_t w = app->catalogo.n ? ((uint32_t)app->scan_idx * 122) / app->catalogo.n : 0;
        if(w) canvas_draw_box(c, 3, 47, w, 5);
        canvas_draw_str(c, 2, 62, "Back cancela   LED=campo");
    }
}

static void desenha_resultado(Canvas* c, SondaApp* app) {
    uint8_t idx[SONDA_AIDS_MAX];
    uint8_t R = sonda_responderam(app, idx, SONDA_AIDS_MAX);

    canvas_set_font(c, FontPrimary);
    canvas_draw_str(c, 2, 12, "Sem veredito");

    canvas_set_font(c, FontSecondary);
    char lin[30];
    snprintf(
        lin, sizeof(lin), "%.8s: %u no SELECT", app->rotulo[0] ? app->rotulo : "aparelho", R);
    canvas_draw_str(c, 2, 22, lin);

    if(R == 0) {
        canvas_draw_str(c, 2, 36, "Nenhum AID selecionado");
        canvas_draw_str(c, 2, 45, "Nao prova protecao.");
    } else {
        for(uint8_t row = 0; row < 3; row++) {
            uint8_t k = app->result_scroll + row;
            if(k >= R) break;
            uint8_t i = idx[k];
            int e = sonda_pior_estado_resp(app, i);
            uint8_t y = 33 + row * 9;
            snprintf(
                lin, sizeof(lin), "%.11s: %s", app->catalogo.itens[i].rotulo, sonda_estado_curto(e));
            canvas_draw_str(c, 2, y, lin);
        }
        if(R > 3) canvas_draw_str(c, 120, 40, "v");
    }
    canvas_draw_str(c, 2, 64, "> explica    OK salva");
}

static void sonda_res_texto(const SondaApp* app, SondaEstado e, uint8_t i, char* out, size_t n) {
    if(!app->med[e].feito) {
        snprintf(out, n, "pulado");
        return;
    }
    SondaResultado escolhido = sonda_select_estado(app, e, i);
    SondaClasse c = escolhido.classe;
    if(c == SondaRespondeu || c == SondaRecusou) {
        snprintf(out, n, "%04X", escolhido.sw);
        return;
    }
    snprintf(out, n, c == SondaRecusou ? "recusou" : "sem");
}

static void sonda_gpo_texto(const SondaApp* app, SondaEstado e, uint8_t i, char* out, size_t n) {
    SondaAvaliacao a = sonda_avaliacao_estado(app, e, i);
    if(a.gpo_sw) snprintf(out, n, "%04X", a.gpo_sw);
    else snprintf(out, n, a.gpo_tentativas ? "sem" : "-");
}

static void desenha_detalhe(Canvas* c, SondaApp* app) {
    uint8_t i = app->detalhe_aid;
    canvas_set_font(c, FontPrimary);
    char lab[24];
    snprintf(lab, sizeof(lab), "%.12s %u/3", app->catalogo.itens[i].rotulo, app->detalhe_scroll + 1);
    canvas_draw_str(c, 2, 11, lab);

    canvas_set_font(c, FontSecondary);
    char d[10], b[10], a[10];
    char l[40];
    if(app->detalhe_scroll == 0) {
        sonda_res_texto(app, SondaDesbloqueado, i, d, sizeof(d));
        sonda_res_texto(app, SondaBloqueadoTelaAcesa, i, b, sizeof(b));
        sonda_res_texto(app, SondaTelaApagada, i, a, sizeof(a));
        snprintf(l, sizeof(l), "SELECT %s/%s/%s", d, b, a);
        canvas_draw_str(c, 2, 21, l);
        char dado[48];
        sonda_exposto_texto(app, i, dado, sizeof(dado));
        snprintf(l, sizeof(l), "Dado: %.18s", dado);
        canvas_draw_str(c, 2, 31, l);
        SondaAvaliacao bloqueado = sonda_avaliacao_estado(app, SondaBloqueadoTelaAcesa, i);
        SondaAvaliacao apagado = sonda_avaliacao_estado(app, SondaTelaApagada, i);
        bool meta_bloq = bloqueado.achado == SondaMetadadosNoBloqueio ||
                         apagado.achado == SondaMetadadosNoBloqueio;
        canvas_draw_str(c, 2, 41, meta_bloq ? "Metadado sem unlock" : "Metadado nao observado");
        canvas_draw_str(c, 2, 51, "SELECT nao prova falha");
        canvas_draw_str(c, 2, 62, "v GPO    <> app");
    } else if(app->detalhe_scroll == 1) {
        sonda_gpo_texto(app, SondaDesbloqueado, i, d, sizeof(d));
        sonda_gpo_texto(app, SondaBloqueadoTelaAcesa, i, b, sizeof(b));
        sonda_gpo_texto(app, SondaTelaApagada, i, a, sizeof(a));
        snprintf(l, sizeof(l), "GPO %s/%s/%s", d, b, a);
        canvas_draw_str(c, 2, 21, l);
        const SondaGpoResumo* primeiro = NULL;
        for(uint8_t e = 0; e < SondaEstadosN && !primeiro; e++)
            for(uint8_t rep = 0; rep < SONDA_REPETICOES; rep++)
                if(app->gpo[e][i][rep].tentou) { primeiro = &app->gpo[e][i][rep]; break; }
        if(primeiro) {
            snprintf(l, sizeof(l), "%04X: %.20s", primeiro->resultado.sw,
                     sonda_sw_texto(primeiro->resultado.sw, true));
            canvas_draw_str(c, 2, 31, l);
            canvas_draw_str(c, 2, 41, primeiro->resultado.sw == 0x9000 ?
                (primeiro->estrutura_valida ? "AIP/AFL recebidos" : "AIP/AFL nao lidos") :
                "Causa exata: incerta");
            snprintf(l, sizeof(l), "PDOL:%u itens %u zerados", primeiro->pdol_info.itens,
                     primeiro->pdol_info.itens_zerados);
            canvas_draw_str(c, 2, 51, l);
        } else {
            canvas_draw_str(c, 2, 31, "GPO nao tentado");
            SondaAvaliacao aval = sonda_avaliacao_estado(app, SondaDesbloqueado, i);
            for(uint8_t e = 1; e < SondaEstadosN; e++) {
                SondaAvaliacao outro = sonda_avaliacao_estado(app, (SondaEstado)e, i);
                if(outro.gpo_pulo != SondaGpoPuloSemMotivo) aval = outro;
            }
            canvas_draw_str(c, 2, 41, sonda_gpo_pulo_texto(aval.gpo_pulo));
        }
        canvas_draw_str(c, 2, 62, "^ Dados v Juizo <> app");
    } else {
        int e = sonda_pior_estado_resp(app, i);
        if(e < 0) e = SondaDesbloqueado;
        SondaAvaliacao aval = sonda_avaliacao_estado(app, (SondaEstado)e, i);
        canvas_draw_str(c, 2, 21, "Falha: nao confirmada");
        switch(aval.achado) {
        case SondaMetadadosNoBloqueio:
            canvas_draw_str(c, 2, 31, "Metadado sem unlock");
            canvas_draw_str(c, 2, 41, "Sensibilidade/politica?");
            break;
        case SondaGpoNegado:
            canvas_draw_str(c, 2, 31, "GPO negado nesta etapa");
            canvas_draw_str(c, 2, 41, "Causa nao determinada");
            break;
        case SondaProcessamentoAceito:
            canvas_draw_str(c, 2, 31, "GPO aceito; sem pagto");
            canvas_draw_str(c, 2, 41, "Auth nao testada");
            break;
        case SondaApenasSelecao:
            canvas_draw_str(c, 2, 31, "App selecionado");
            canvas_draw_str(c, 2, 41, "SELECT e normal");
            break;
        default:
            canvas_draw_str(c, 2, 31, "Resposta inconclusiva");
            canvas_draw_str(c, 2, 41, "Nao prova protecao");
            break;
        }
        canvas_draw_str(c, 2, 51, "Falha exige dado/acao");
        canvas_draw_str(c, 2, 60, "indevida sem auth.");
    }
}

static void desenha_salvo(Canvas* c, SondaApp* app) {
    canvas_set_font(c, FontPrimary);
    canvas_draw_str(c, 2, 12, app->salvou_ok ? "Relatorio salvo" : "Falha ao salvar");
    canvas_set_font(c, FontSecondary);
    if(app->salvou_ok) {
        canvas_draw_str(c, 2, 28, "No cartao SD:");
        char p1[26], p2[26];
        snprintf(p1, sizeof(p1), "%.24s", app->caminho_salvo);
        const char* resto = strlen(app->caminho_salvo) > 24 ? app->caminho_salvo + 24 : "";
        snprintf(p2, sizeof(p2), "%.24s", resto);
        canvas_draw_str(c, 2, 38, p1);
        canvas_draw_str(c, 2, 47, p2);
    } else {
        canvas_draw_str(c, 2, 30, "Verifique o cartao SD.");
    }
    canvas_draw_str(c, 2, 62, "[OK] novo ensaio");
}

static void sonda_draw_cb(Canvas* c, void* model) {
    SondaCanvasModel* m = model;
    SondaApp* app = m->app;
    switch(app->tela) {
    case SondaTelaAbertura: desenha_abertura(c); break;
    case SondaTelaAjuda: desenha_ajuda(c, app); break;
    case SondaTelaConsentimento: desenha_consentimento(c, app); break;
    case SondaTelaInstrucao: desenha_instrucao(c, app); break;
    case SondaTelaMedindo: desenha_medindo(c, app); break;
    case SondaTelaResultado: desenha_resultado(c, app); break;
    case SondaTelaDetalhe: desenha_detalhe(c, app); break;
    case SondaTelaSalvo: desenha_salvo(c, app); break;
    case SondaTelaNdefInstrucao: desenha_ndef_instrucao(c, app); break;
    case SondaTelaNdefAtivo: desenha_ndef_ativo(c, app); break;
    case SondaTelaNdefResultado: desenha_ndef_resultado(c, app); break;
    case SondaTelaIdentInstrucao: desenha_ident_instrucao(c); break;
    case SondaTelaIdentAtivo: desenha_ident_ativo(c, app); break;
    case SondaTelaIdentResultado: desenha_ident_resultado(c, app); break;
    default: break;
    }
}

/* ---- entrada ---- */
static void sonda_inicia_medicao(SondaApp* app) {
    app->medindo_inicio = furi_get_tick();
    app->estado_detectou[app->estado_atual] = false;
    notification_message(app->notif, &sequence_set_green_255);
    sonda_scan_iniciar(app, app->estado_atual);
    furi_timer_start(app->timer, furi_ms_to_ticks(120));
    sonda_ir(app, SondaTelaMedindo);
}

/* Registra o estado como "nao ativou": feito, sem resposta em tudo. Usado quando
 * o alvo nao ativa (iPhone, cartao bloqueado) e o operador aperta OK. */
static void sonda_marca_nao_ativou(SondaApp* app) {
    SondaMedicaoEstado* m = &app->med[app->estado_atual];
    memset(m, 0, sizeof(SondaMedicaoEstado));
    m->feito = true;
    for(uint8_t i = 0; i < app->catalogo.n; i++)
        for(uint8_t rep = 0; rep < SONDA_REPETICOES; rep++) {
            m->r[i][rep].classe = SondaSemResposta; /* memset poria 0 = SondaRespondeu */
            m->r[i][rep].sw = 0;
            app->gpo[app->estado_atual][i][rep].pulo = SondaGpoPuloAlvoNaoAtivou;
        }
    app->estado_detectou[app->estado_atual] = app->scan_detectou;
}

static void sonda_ndef_proximo_estado(SondaApp* app) {
    if(app->estado_atual + 1 < SondaEstadosN) {
        app->estado_atual++;
        sonda_ir(app, SondaTelaNdefInstrucao);
    } else {
        sonda_salvar(app);
        sonda_ir(app, SondaTelaSalvo);
    }
}

static bool sonda_input_cb(InputEvent* event, void* ctx) {
    SondaApp* app = ctx;
    if(event->key == InputKeyBack) return false; /* Back vai para a navegacao */

    switch(app->tela) {
    case SondaTelaAbertura:
        if(event->type == InputTypeShort && event->key == InputKeyLeft) {
            app->modo = SondaModoIdentificacao;
            sonda_ir(app, SondaTelaConsentimento);
            return true;
        }
        if(event->type == InputTypeShort && event->key == InputKeyOk) {
            app->modo = SondaModoLeitor;
            sonda_ir(app, SondaTelaConsentimento);
            return true;
        }
        if(event->type == InputTypeShort && event->key == InputKeyDown) {
            app->modo = SondaModoEtiquetaNdef;
            sonda_ir(app, SondaTelaConsentimento);
            return true;
        }
        if(event->type == InputTypeShort && event->key == InputKeyRight) {
            app->modo = SondaModoEtiquetaImagem;
            sonda_ir(app, SondaTelaConsentimento);
            return true;
        }
        if(event->type == InputTypeShort && event->key == InputKeyUp) {
            app->ajuda_scroll = 0;
            sonda_ir(app, SondaTelaAjuda);
            return true;
        }
        break;
    case SondaTelaAjuda:
        if(event->type == InputTypeShort && event->key == InputKeyDown) {
            if((size_t)app->ajuda_scroll + AJUDA_VIS < AJUDA_N) app->ajuda_scroll++;
            sonda_redesenhar(app);
            return true;
        }
        if(event->type == InputTypeShort && event->key == InputKeyUp) {
            if(app->ajuda_scroll) app->ajuda_scroll--;
            sonda_redesenhar(app);
            return true;
        }
        break;
    case SondaTelaConsentimento:
        if(event->key == InputKeyOk && event->type == InputTypePress) {
            app->consent_inicio = furi_get_tick();
            furi_timer_start(app->timer, furi_ms_to_ticks(80));
            return true;
        }
        if(event->key == InputKeyOk && event->type == InputTypeRelease) {
            app->consent_inicio = 0;
            furi_timer_stop(app->timer);
            sonda_redesenhar(app);
            return true;
        }
        break;
    case SondaTelaInstrucao:
        if(event->type == InputTypeShort && event->key == InputKeyOk) {
            sonda_inicia_medicao(app);
            return true;
        }
        if(event->type == InputTypeShort && event->key == InputKeyRight) {
            memset(&app->med[app->estado_atual], 0, sizeof(SondaMedicaoEstado));
            app->med[app->estado_atual].feito = false;
            sonda_proximo_estado(app);
            return true;
        }
        break;
    case SondaTelaMedindo:
        /* antes de ativar, OK registra o estado como "nao ativou" e segue */
        if(event->type == InputTypeShort && event->key == InputKeyOk && !app->scan_ativou) {
            app->scan_cancel = true;
            sonda_scan_parar(app);
            furi_timer_stop(app->timer);
            notification_message(app->notif, &sequence_reset_green);
            sonda_marca_nao_ativou(app);
            sonda_proximo_estado(app);
            return true;
        }
        break;
    case SondaTelaResultado:
        if(event->type == InputTypeShort && event->key == InputKeyDown) {
            uint8_t idx[SONDA_AIDS_MAX];
            uint8_t R = sonda_responderam(app, idx, SONDA_AIDS_MAX);
            if(app->result_scroll + 3 < R) app->result_scroll++;
            sonda_redesenhar(app);
            return true;
        }
        if(event->type == InputTypeShort && event->key == InputKeyUp) {
            if(app->result_scroll) app->result_scroll--;
            sonda_redesenhar(app);
            return true;
        }
        if(event->type == InputTypeShort && event->key == InputKeyRight) {
            app->detalhe_aid = 0;
            app->detalhe_scroll = 0;
            app->result_scroll = 0;
            sonda_ir(app, SondaTelaDetalhe);
            return true;
        }
        if(event->type == InputTypeShort && event->key == InputKeyOk) {
            sonda_salvar(app);
            sonda_ir(app, SondaTelaSalvo);
            return true;
        }
        break;
    case SondaTelaDetalhe:
        if(event->type == InputTypeShort && event->key == InputKeyDown) {
            if(app->detalhe_scroll < 2) app->detalhe_scroll++;
            sonda_redesenhar(app);
            return true;
        }
        if(event->type == InputTypeShort && event->key == InputKeyUp) {
            if(app->detalhe_scroll) app->detalhe_scroll--;
            sonda_redesenhar(app);
            return true;
        }
        if(event->type == InputTypeShort && event->key == InputKeyRight) {
            if(app->detalhe_aid + 1 < app->catalogo.n) app->detalhe_aid++;
            sonda_redesenhar(app);
            return true;
        }
        if(event->type == InputTypeShort && event->key == InputKeyLeft) {
            if(app->detalhe_aid) app->detalhe_aid--;
            sonda_redesenhar(app);
            return true;
        }
        break;
    case SondaTelaSalvo:
        if(event->type == InputTypeShort && event->key == InputKeyOk) {
            sonda_reset_ensaio(app);
            sonda_ir(app, SondaTelaAbertura);
            return true;
        }
        break;
    case SondaTelaNdefInstrucao:
        if(event->type == InputTypeShort && event->key == InputKeyOk) {
            app->ndef_feito[app->estado_atual] = false;
            memset(&app->ndef_stats[app->estado_atual], 0, sizeof(SondaNdefStats));
            app->ndef_observacao[app->estado_atual] = SondaNdefNaoObservado;
            if(sonda_ndef_emular_iniciar(app)) {
                notification_message(app->notif, &sequence_set_green_255);
                sonda_ir(app, SondaTelaNdefAtivo);
            } else {
                app->salvou_ok = false;
                sonda_redesenhar(app);
            }
            return true;
        }
        if(event->type == InputTypeShort && event->key == InputKeyRight) {
            app->ndef_feito[app->estado_atual] = false;
            memset(&app->ndef_stats[app->estado_atual], 0, sizeof(SondaNdefStats));
            sonda_ndef_proximo_estado(app);
            return true;
        }
        break;
    case SondaTelaNdefAtivo:
        if(event->type == InputTypeShort && event->key == InputKeyOk) {
            sonda_ndef_emular_parar(app);
            notification_message(app->notif, &sequence_reset_green);
            app->ndef_stats[app->estado_atual] = app->ndef_tag.stats;
            app->ndef_feito[app->estado_atual] = true;
            sonda_ir(app, SondaTelaNdefResultado);
            return true;
        }
        break;
    case SondaTelaNdefResultado:
        if(event->type == InputTypeShort && (event->key == InputKeyLeft || event->key == InputKeyRight)) {
            if(app->modo == SondaModoEtiquetaImagem) {
                size_t pos = 0;
                while(pos + 1 < COUNT_OF(NDEF_IMAGEM_OPCOES) &&
                      NDEF_IMAGEM_OPCOES[pos] != app->ndef_observacao[app->estado_atual]) pos++;
                pos = (pos + (event->key == InputKeyRight ? 1 : COUNT_OF(NDEF_IMAGEM_OPCOES) - 1)) %
                    COUNT_OF(NDEF_IMAGEM_OPCOES);
                app->ndef_observacao[app->estado_atual] = NDEF_IMAGEM_OPCOES[pos];
            } else {
                int valor = (int)app->ndef_observacao[app->estado_atual] +
                    (event->key == InputKeyRight ? 1 : SondaNdefAcaoSemConfirmacao);
                app->ndef_observacao[app->estado_atual] =
                    (SondaNdefObservacao)(valor % (SondaNdefAcaoSemConfirmacao + 1));
            }
            sonda_redesenhar(app);
            return true;
        }
        if(event->type == InputTypeShort && event->key == InputKeyOk) {
            sonda_ndef_proximo_estado(app);
            return true;
        }
        break;
    case SondaTelaIdentInstrucao:
        if(event->type == InputTypeShort && event->key == InputKeyOk) {
            if(sonda_ident_iniciar(app)) {
                app->medindo_inicio = furi_get_tick();
                notification_message(app->notif, &sequence_set_green_255);
                furi_timer_start(app->timer, furi_ms_to_ticks(120));
                sonda_ir(app, SondaTelaIdentAtivo);
            }
            return true;
        }
        break;
    case SondaTelaIdentAtivo:
        if(event->type == InputTypeShort && event->key == InputKeyOk) {
            sonda_ident_parar(app);
            furi_timer_stop(app->timer);
            notification_message(app->notif, &sequence_reset_green);
            sonda_ir(app, SondaTelaIdentResultado);
            return true;
        }
        break;
    case SondaTelaIdentResultado:
        if(event->type == InputTypeShort && event->key == InputKeyDown) {
            uint8_t n = sonda_ident_contar(&app->identificacao);
            if(app->ident_scroll + 3 < n) app->ident_scroll++;
            sonda_redesenhar(app);
            return true;
        }
        if(event->type == InputTypeShort && event->key == InputKeyUp) {
            if(app->ident_scroll) app->ident_scroll--;
            sonda_redesenhar(app);
            return true;
        }
        if(event->type == InputTypeShort && event->key == InputKeyOk) {
            sonda_salvar(app);
            sonda_ir(app, SondaTelaSalvo);
            return true;
        }
        break;
    default:
        break;
    }
    return false;
}

static bool sonda_custom_cb(void* ctx, uint32_t ev) {
    SondaApp* app = ctx;
    if(ev == SondaEvTick) {
        if(app->tela == SondaTelaConsentimento && app->consent_inicio) {
            if(furi_get_tick() - app->consent_inicio >= 2000) {
                app->consent_inicio = 0;
                furi_timer_stop(app->timer);
                sonda_ir(app, SondaTelaRotulo);
            } else {
                sonda_redesenhar(app);
            }
        } else if(app->tela == SondaTelaMedindo || app->tela == SondaTelaIdentAtivo) {
            sonda_redesenhar(app);
        }
        return true;
    }
    if(ev == SondaEvMedicaoFim) {
        sonda_scan_parar(app);
        furi_timer_stop(app->timer);
        notification_message(app->notif, &sequence_reset_green);
        notification_message(app->notif, &sequence_double_vibro);
        sonda_proximo_estado(app);
        return true;
    }
    if(ev == SondaEvIdentDetectado) {
        if(app->tela != SondaTelaIdentAtivo) return true;
        sonda_ident_parar(app);
        furi_timer_stop(app->timer);
        notification_message(app->notif, &sequence_reset_green);
        notification_message(app->notif, &sequence_double_vibro);
        app->ident_scroll = 0;
        sonda_ir(app, SondaTelaIdentResultado);
        return true;
    }
    return false;
}

static bool sonda_nav_cb(void* ctx) {
    SondaApp* app = ctx;
    switch(app->tela) {
    case SondaTelaAbertura:
        return false; /* sai do app */
    case SondaTelaAjuda:
        sonda_ir(app, SondaTelaAbertura);
        return true;
    case SondaTelaConsentimento:
        app->consent_inicio = 0;
        furi_timer_stop(app->timer);
        sonda_ir(app, SondaTelaAbertura);
        return true;
    case SondaTelaRotulo:
        sonda_ir(app, SondaTelaConsentimento);
        return true;
    case SondaTelaInstrucao:
        if(app->estado_atual == 0) {
            sonda_ir(app, SondaTelaConsentimento);
        } else {
            app->estado_atual--;
            sonda_ir(app, SondaTelaInstrucao);
        }
        return true;
    case SondaTelaMedindo:
        app->scan_cancel = true; /* faz o worker encerrar entre uma troca e outra */
        sonda_scan_parar(app);
        furi_timer_stop(app->timer);
        notification_message(app->notif, &sequence_reset_green);
        /* medicao cancelada: marca como nao medido para nao virar falso "respondeu" */
        app->med[app->estado_atual].feito = false;
        sonda_ir(app, SondaTelaInstrucao);
        return true;
    case SondaTelaResultado:
        sonda_ir(app, SondaTelaAbertura);
        return true;
    case SondaTelaDetalhe:
        sonda_ir(app, SondaTelaResultado);
        return true;
    case SondaTelaSalvo:
        return false; /* sai do app */
    case SondaTelaNdefInstrucao:
        if(app->estado_atual == 0) sonda_ir(app, SondaTelaConsentimento);
        else {
            app->estado_atual--;
            sonda_ir(app, SondaTelaNdefInstrucao);
        }
        return true;
    case SondaTelaNdefAtivo:
        sonda_ndef_emular_parar(app);
        notification_message(app->notif, &sequence_reset_green);
        sonda_ir(app, SondaTelaNdefInstrucao);
        return true;
    case SondaTelaNdefResultado:
        sonda_ir(app, SondaTelaNdefInstrucao);
        return true;
    case SondaTelaIdentInstrucao:
        sonda_ir(app, SondaTelaConsentimento);
        return true;
    case SondaTelaIdentAtivo:
        sonda_ident_parar(app);
        furi_timer_stop(app->timer);
        notification_message(app->notif, &sequence_reset_green);
        sonda_ir(app, SondaTelaIdentInstrucao);
        return true;
    case SondaTelaIdentResultado:
        sonda_ir(app, SondaTelaIdentInstrucao);
        return true;
    }
    return false;
}

static void sonda_rotulo_ok(void* ctx) {
    SondaApp* app = ctx;
    if(app->rotulo[0] == 0) snprintf(app->rotulo, sizeof(app->rotulo), "aparelho");
    sonda_reset_ensaio(app);
    sonda_ir(app, app->modo == SondaModoLeitor ? SondaTelaInstrucao :
        app->modo == SondaModoIdentificacao ? SondaTelaIdentInstrucao : SondaTelaNdefInstrucao);
}

static void sonda_timer_cb(void* ctx) {
    SondaApp* app = ctx;
    view_dispatcher_send_custom_event(app->vd, SondaEvTick);
}

/* ---- ciclo de vida ---- */
static SondaApp* sonda_app_alloc(void) {
    SondaApp* app = malloc(sizeof(SondaApp));
    memset(app, 0, sizeof(SondaApp));
    snprintf(app->ndef_uri, sizeof(app->ndef_uri), "%s", SONDA_NDEF_URI_PADRAO);

    sonda_lista_embutida(&app->catalogo);
    /* acrescenta AIDs do operador, se houver arquivo */
    Storage* st = furi_record_open(RECORD_STORAGE);
    File* af = storage_file_alloc(st);
    if(storage_file_open(af, SONDA_DIR_SONDA "/aids.txt", FSAM_READ, FSOM_OPEN_EXISTING)) {
        char txt[1024];
        size_t rd = storage_file_read(af, txt, sizeof(txt) - 1);
        if(rd > 0) {
            txt[rd] = 0;
            sonda_lista_acrescentar(&app->catalogo, txt, rd);
        }
    }
    storage_file_close(af);
    storage_file_free(af);
    furi_record_close(RECORD_STORAGE);

    app->gui = furi_record_open(RECORD_GUI);
    app->notif = furi_record_open(RECORD_NOTIFICATION);
    app->storage = furi_record_open(RECORD_STORAGE);

    File* nf = storage_file_alloc(app->storage);
    if(storage_file_open(nf, SONDA_DIR_SONDA "/ndef-uri.txt", FSAM_READ, FSOM_OPEN_EXISTING)) {
        char uri[SONDA_NDEF_URI_MAX + 3];
        size_t n = storage_file_read(nf, uri, sizeof(uri));
        while(n && (uri[n - 1] == '\n' || uri[n - 1] == '\r')) n--;
        if(sonda_ndef_uri_validar(uri, n)) {
            memcpy(app->ndef_uri, uri, n);
            app->ndef_uri[n] = '\0';
            app->ndef_uri_customizada = true;
        }
    }
    storage_file_close(nf);
    storage_file_free(nf);

    app->vd = view_dispatcher_alloc();
    view_dispatcher_set_event_callback_context(app->vd, app);
    view_dispatcher_set_custom_event_callback(app->vd, sonda_custom_cb);
    view_dispatcher_set_navigation_event_callback(app->vd, sonda_nav_cb);

    app->canvas = view_alloc();
    view_allocate_model(app->canvas, ViewModelTypeLockFree, sizeof(SondaCanvasModel));
    with_view_model(app->canvas, SondaCanvasModel * model, { model->app = app; }, false);
    view_set_context(app->canvas, app);
    view_set_draw_callback(app->canvas, sonda_draw_cb);
    view_set_input_callback(app->canvas, sonda_input_cb);
    view_dispatcher_add_view(app->vd, SondaViewCanvas, app->canvas);

    app->texto = text_input_alloc();
    text_input_set_result_callback(
        app->texto, sonda_rotulo_ok, app, app->rotulo, sizeof(app->rotulo), true);
    view_dispatcher_add_view(app->vd, SondaViewTexto, text_input_get_view(app->texto));

    app->timer = furi_timer_alloc(sonda_timer_cb, FuriTimerTypePeriodic, app);

    view_dispatcher_attach_to_gui(app->vd, app->gui, ViewDispatcherTypeFullscreen);
    return app;
}

static void sonda_app_free(SondaApp* app) {
    if(app->scan) sonda_scan_parar(app);
    if(app->ident_scanner) sonda_ident_parar(app);
    if(app->ndef_emulador) sonda_ndef_emular_parar(app);
    furi_timer_stop(app->timer);
    furi_timer_free(app->timer);
    view_dispatcher_remove_view(app->vd, SondaViewCanvas);
    view_dispatcher_remove_view(app->vd, SondaViewTexto);
    view_free(app->canvas);
    text_input_free(app->texto);
    view_dispatcher_free(app->vd);
    furi_record_close(RECORD_NOTIFICATION);
    furi_record_close(RECORD_STORAGE);
    furi_record_close(RECORD_GUI);
    free(app);
}

int32_t sonda_nfc_app(void* p) {
    UNUSED(p);
    SondaApp* app = sonda_app_alloc();
    app->tela = SondaTelaAbertura;
    view_dispatcher_switch_to_view(app->vd, SondaViewCanvas);
    view_dispatcher_run(app->vd);
    sonda_app_free(app);
    return 0;
}
