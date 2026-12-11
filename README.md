# Sonda NFC para Flipper Zero

Este repositório contém **dois aplicativos independentes** para o Flipper Zero. Ambos são compilados com o SDK do firmware Momentum (canal dev) e aparecem em **Apps → NFC** no aparelho.

| Aplicativo | Código local | Uso principal | Relatórios no cartão SD |
|---|---|---|---|
| **Sonda NFC** (`0.9.0`) | [`flipper/`](flipper/) | Identificar protocolos de tags e aparelhos, sondar aplicações ISO 14443-4A e emular etiquetas NDEF de teste | `/ext/apps_data/sonda_nfc/relatorios/` |
| **Teste Leitor NFC** (`0.2.1`) | [`flipper/uid_tester/`](flipper/uid_tester/) | Ensaiar, em leitor próprio ou autorizado, se há reação ou abertura ao apresentar UIDs sintéticos de 4 bytes | `/ext/apps_data/uid_tester/` |

Para compilar e instalar cada aplicativo com o Flipper conectado por USB:

```sh
(cd flipper && ufbt launch)
(cd flipper/uid_tester && ufbt launch)
```

O `ufbt` precisa usar o SDK compatível com o firmware instalado; veja os [requisitos e instalação da Sonda](#4-requisitos) e o [guia do Teste Leitor NFC](#guia-do-teste-leitor-nfc). Os `.fap` são gerados nas respectivas pastas `dist/` e não fazem parte do código publicado.

**Dados de ensaio ficam locais.** Não publique arquivos `.nfc`, chaves, relatórios, rótulos de aparelhos, capturas ADB nem arquivos opcionais do cartão SD (`aids.txt` e `ndef-uri.txt`). A seção [Publicação segura](#publicação-segura) traz uma conferência antes do `git push`.

## Guia da Sonda NFC

A Sonda NFC tem quatro modos: identifica protocolos NFC de tags e aparelhos, lê respostas de aplicações NFC e emula etiquetas NDEF controladas de URI ou imagem.

No modo **Identificar**, o Flipper usa o scanner de protocolos do firmware e registra as tecnologias A, B, V ou F e os protocolos reconhecidos. No modo **Leitor**, seleciona cada AID do catálogo e, após SELECT `9000` de app de pagamento, envia GET PROCESSING OPTIONS (GPO) com o PDOL solicitado. Nos modos **Etiqueta URI** e **Etiqueta imagem**, oferece uma mensagem NDEF controlada e registra se foi lida. Não conclui pagamento nem contorna bloqueio de tela.

> **Status:** biblioteca de protocolo em C puro, coberta por 46 testes no computador; aplicativo compila com `ufbt` e roda no Flipper Zero. Veja [Situação do projeto](#11-situação-do-projeto).

## Sumário da Sonda NFC

1. [O que é e para que serve](#1-o-que-é-e-para-que-serve)
2. [O que mede e o que não mede](#2-o-que-mede-e-o-que-não-mede) — inclui [Critérios para interpretar os achados](#critérios-para-interpretar-os-achados)
3. [Limites fixos](#3-limites-fixos)
4. [Requisitos](#4-requisitos)
5. [Como compilar e instalar](#5-como-compilar-e-instalar)
6. [Como usar](#6-como-usar)
7. [Formato do relatório](#7-formato-do-relatório)
8. [Catálogo de AIDs e como acrescentar](#8-catálogo-de-aids-e-como-acrescentar)
9. [Tutorial de testes](#9-tutorial-de-testes)
10. [Limitações e pendências](#10-limitações-e-pendências)
11. [Situação do projeto](#11-situação-do-projeto)

---

## 1. O que é e para que serve

A sonda pergunta a um celular, por NFC, se determinadas aplicações respondem à seleção, e repete a pergunta em três estados da tela: desbloqueado, bloqueado com a tela acesa e tela apagada. O relatório traz os resultados por estado e repetição, os metadados observados, o andamento do GPO e uma avaliação explícita dos limites da evidência.

O uso é guiado: abre-se o app no Flipper e encosta-se o aparelho; o Flipper conduz os passos. Nada é instalado nem digitado no celular. No ensaio NDEF, o operador pode tocar no aviso ou desbloquear depois de observar a resposta inicial, registrando essa interação separadamente.

Serve a quem avalia um aparelho ou uma carteira digital e quer um primeiro retrato da superfície exposta por NFC, repetível entre modelos e versões de sistema.

O projeto se divide em duas partes:

| Parte | Caminho | O que é | Situação |
|---|---|---|---|
| Lógica | `flipper/lib/sonda/` | C puro, sem cabeçalhos do Flipper e sem `malloc`; buffers de tamanho fixo | Pronta e testada no computador (46 testes) |
| Aplicativo | `flipper/sonda_nfc.c`, `flipper/sonda_ident.c`, `flipper/sonda_scan.c`, `flipper/sonda_ndef.c` | Telas, identificação, leitor e etiqueta ISO 14443-4A; relatório no cartão SD | Quatro modos compilados; leitor e etiquetas exercitados em bancada |

## 2. O que mede e o que não mede

- **Identifica protocolos detectados pelo firmware:** tecnologias A, B, V e F, incluindo ISO 14443, ISO 15693, FeliCa e tipos de tag reconhecidos pelo scanner. Um aparelho pode não anunciar nenhum serviço no estado testado; ausência de detecção não prova ausência de NFC.
- **Mede exposição:** se cada aplicação do catálogo responde à seleção, e com que código de status, em cada estado do aparelho.
- **Registra metadados do SELECT.** Do PPSE lê a lista de aplicações anunciadas; do SELECT de cada app, o rótulo do FCI (tag `50`) e o nome preferido (`9F12`). Também envia GPO para aplicativos de pagamento elegíveis e registra status, AIP, contagem AFL e quantos itens do PDOL foram preenchidos com zero. O corpo bruto do GPO não vai ao relatório.
- **No modo Leitor, não mede se dá para pagar, abrir ou autenticar.** Responder à seleção com a tela bloqueada não significa que um pagamento sai sem autenticação. A autorização acontece depois, no aplicativo, com biometria ou senha, e a sonda não chega a essa etapa. No modo NDEF, a abertura de URI é uma observação declarada pelo operador.
- **Não dá veredito automático de vulnerabilidade.** SELECT `9000` mostra que o AID foi selecionado. GPO `9000` com AIP/AFL válidos mostra que a etapa de processamento respondeu; não demonstra autorização de pagamento. Um SW de recusa, como `6986`, descreve esta tentativa; não prova que o aparelho esteja seguro em outros estados ou condições.
- **Não há varredura de "todas as portas".** Em NFC não existe enumeração cega: um serviço só responde ao AID exato dele, e o espaço de AIDs é grande demais para tentar às cegas. A sonda testa um catálogo curado mais o que o operador acrescentar. **O que não está no catálogo não aparece, mesmo que exista.**
- **Não identifica o modelo do aparelho pelo NFC.** Em modo cartão o celular costuma dar UID aleatório, que muda a cada aproximação, e nenhum campo de fabricante ou modelo. O "modelo" do relatório é o **rótulo digitado pelo operador**. Ver [Observáveis de protocolo](#observáveis-de-protocolo).
- **Um resultado relevante** ("respondeu com a tela apagada", por exemplo) é ponto de partida para investigação e, se for o caso, para comunicação à fabricante ou ao provedor da carteira. Não é conclusão.

### Modo etiqueta NDEF controlada

O Flipper emula uma etiqueta NFC Forum Type 4A de **leitura apenas**. O arquivo NDEF contém uma URI de teste: por padrão, `https://example.invalid/sonda-nfc`, que não aponta para um serviço real. Quem testa pode criar `/ext/apps_data/sonda_nfc/ndef-uri.txt` com uma única URI ASCII de até 96 bytes. São aceitos `https://` e esquemas de aplicativo com `://`; esquemas `http`, `intent`, `file`, `content`, `data`, `market`, `tel`, `sms`, `mailto`, `geo` e `javascript` são recusados. Arquivo inválido faz a sonda usar a URI padrão.

O relatório grava uma linha para cada estado da tela, inclusive se foi pulado. Em cada ensaio, registra SELECT do aplicativo NDEF, seleção e leitura dos arquivos CC/NDEF, leitura integral da mensagem, escritas recusadas e comandos não suportados. Depois da aproximação, o operador informa se nada abriu, apareceu um aviso, o link abriu automaticamente, após toque ou após desbloqueio, ou se observou ação sensível sem confirmação. Esta última opção cria **candidato a validar**, não falha confirmada: o Flipper não vê a tela nem verifica o efeito no aplicativo. Abrir app ou navegador, isoladamente, é comportamento normal de leitura de NDEF.

Uma URI NDEF não executa comandos de sistema genericamente nem envia de volta ao Flipper um recibo de execução. Um retorno exigiria um aplicativo cooperante ou canal externo e demonstraria apenas a ação específica desse aplicativo. Para alegar vulnerabilidade, é necessário identificar uma ação protegida concreta, comprovar seu efeito por evidência independente e verificar a política esperada no estado bloqueado. O [Android documenta o encaminhamento de links NFC](https://developer.android.com/develop/connectivity/nfc/nfc); a forma de abrir um link pode variar conforme a versão.

### Modo imagem para Samsung Galeria

Na abertura, `→` escolhe uma etiqueta NDEF MIME `image/png` com uma marca monocromática de 80 × 20 pixels. Cada estado tem uma marca diferente: `FLIPPER 1` (desbloqueado), `FLIPPER 2` (bloqueado aceso) e `FLIPPER 3` (tela apagada). As imagens estão no próprio Flipper, sem URL, script ou dados do celular. O Android pode encaminhar um registro MIME a um aplicativo que tenha declarado interesse nesse tipo; isso **não obriga a Samsung Galeria a abrir nem salvar** a imagem. O [mapeamento NDEF do Android](https://developer.android.com/develop/connectivity/nfc/nfc) descreve esse encaminhamento.

O ensaio passa pelos três estados da tela. Após cada aproximação, registre primeiro o que apareceu sem tocar; então confira a Galeria e procure a marca daquele estado. Nos estados bloqueados, a conferência da biblioteca ocorre **depois de desbloquear**, sem abrir o aviso nem salvar manualmente antes. A sonda distingue imagem aberta sem salvar, vibração sem abertura e foto nova na biblioteca. Uma imagem nova sem toque durante a aproximação é **candidata a validar**, pois o Flipper não lê o armazenamento e a comparação antes/depois depende do operador. Imagem salva após toque ou desbloqueio fica registrada como ação com interação. O arquivo termina em `-ndef-img.jsonl`.

Não há payload de exploração, escrita de etiqueta, instalação de aplicativo nem envio de comando de pagamento nesse modo.
### Critérios para interpretar os achados

| Observação | O que demonstra | O que falta para concluir uma falha |
|---|---|---|
| SELECT `9000` | O AID foi selecionado naquela medição | Operação protegida ou dado sensível obtido contra uma política conhecida |
| PPSE ou FCI com rótulo | Um metadado de aplicação ficou legível | Mostrar que o dado é sensível no contexto, que deveria ser ocultado e que houve acesso indevido |
| GPO `6986` | O comando foi recusado naquela tentativa | A causa exata da recusa; o SW não prova proteção global |
| GPO `9000` com AIP/AFL | A etapa de processamento respondeu | A sonda não verifica autorização nem conclusão de pagamento |
| Sem resposta | Não houve resposta útil neste ensaio | Repetição e controle de posição, estado e alvo; não prova proteção |

A linha `avaliacao` do relatório registra `achado`, `porque`, `falha_confirmada` e `limite`. Nesta versão, `falha_confirmada` é sempre `false`: a sonda não conhece a política da carteira e não executa uma operação de pagamento protegida. Para sustentar uma classe como [CWE-200](https://cwe.mitre.org/data/definitions/200.html), seria preciso demonstrar exposição de **informação sensível** a quem não deveria recebê-la. Rótulos genéricos, como `VISA CREDITO`, não identificam número, validade ou titular do cartão. O comportamento de NFC com a tela bloqueada ou apagada também depende das configurações e da versão do sistema; veja a [documentação de HCE do Android](https://developer.android.com/develop/connectivity/nfc/hce).

A sonda não envia READ RECORD, GET DATA nem GENERATE AC. Ela registra apenas metadados do SELECT e resumo do GPO. Um relatório pode motivar investigação adicional, mas não é um veredito de fraude ou de segurança completa.

### Níveis de atenção

No lugar de um veredito, cada aplicação recebe um nível de atenção, derivado apenas de **em qual estado da tela ela respondeu**. A regra está em `sonda_atencao_aid` (`flipper/lib/sonda/exposicao.c`):

| Nível | Quando | No relatório | Leitura |
|---|---|---|---|
| **Esperado** | respondeu só desbloqueado, ou não respondeu em nenhum estado | `esperado` | sem sinal adicional nesta regra; não prova segurança |
| **Incomum** | respondeu bloqueado com a tela acesa (e não com a tela apagada) | `incomum` | merece nota |
| **Vale investigar** | respondeu com a tela apagada | `vale_investigar` | ponto de partida para investigação ou relato à fabricante |

- Só `respondeu` eleva o nível. `recusou`, `sem resposta` e resposta inválida não elevam.
- O nível é por aplicação; o nível da sessão é o pior entre as aplicações (`sonda_atencao_sessao`).
- O vocabulário é fixo e pertence ao programa: "Esperado", "Incomum", "Vale investigar".
- O nível classifica o **grau de atenção**, não a segurança do aparelho. "Vale investigar" não prova que dá para pagar, abrir ou autenticar: a sonda só perguntou se a aplicação estava lá.
- O nível só faz sentido para alvo que tem estados de tela. Um cartão responde igual nas três medições e sai como "Vale investigar" sem que isso signifique nada.

### Observáveis de protocolo

Na ativação do alvo, antes de qualquer SELECT, o aplicativo lê o que o firmware já expõe: **UID, ATQA e SAK** (`sonda_ler_observaveis`, em `sonda_scan.c`). São dado bruto da pilha NFC, úteis para diferenciar ensaios; nunca são tratados como "modelo do aparelho", e o UID de um celular não o identifica.

No modo Leitor, os três valores são gravados no relatório por estado e repetição, junto às medições daquela tentativa. O UID de celulares pode mudar entre ativações; a divergência não identifica outro aparelho. Os valores ainda não são mostrados na tela, e o ATS (bytes históricos) não é lido. Ver [pendências](#pendências-conhecidas-no-código).

### Não objetivos

- Qualquer tentativa de forçar, simular ou concluir pagamento, abertura ou autenticação.
- Contornar bloqueio de tela ou autenticação.
- Adivinhar chaves ou senhas de tags.
- Afirmar que um aparelho é "vulnerável" ou "seguro".
- Enumeração cega de AIDs ou ataque de força a identificadores.
- Testar iPhone como alvo de Pix (não há Pix por aproximação no iOS). Um iPhone pode ser sondado quanto ao catálogo como qualquer outro alvo.
- Publicação no catálogo de aplicativos antes da certificação.

## 3. Limites fixos

Estes limites fazem parte do desenho e não são opções de configuração. Não há tela, arquivo ou ajuste que os afrouxe.

1. **Comandos limitados no modo Leitor.** A sonda transmite `00 A4 04 00 Lc <AID> 00` para cada item do catálogo. Após SELECT `9000` de um app de pagamento, transmite uma vez `80 A8 00 00 Lc 83 len <PDOL> 00` (GPO). Não envia UPDATE BINARY, READ BINARY, READ RECORD, GET DATA nem GENERATE AC. O GPO é etapa ativa do fluxo EMV e pode mudar o estado do aplicativo no alvo. O modo Identificar usa `NfcScanner` do firmware para descobrir protocolos; ele não envia APDUs definidos por este aplicativo nem tenta credenciais.
2. **Aparelho próprio ou autorizado.** Antes de cada sessão o operador confirma na tela, segurando OK por 2 segundos, que o aparelho é dele ou que tem permissão para testá-lo, e digita um rótulo. A confirmação e o rótulo vão para o relatório. O aplicativo não tem como verificar a posse; a confirmação registra a responsabilidade de quem opera e não substitui a autorização do dono do aparelho.
3. **Um alvo por vez, a centímetros.** O leitor só é ligado na tela de medição e é parado em todo caminho de saída dela: fim da medição, Back e encerramento do aplicativo. O LED verde fica aceso enquanto a medição está em curso.
4. **Sem corpo bruto de respostas.** O relatório guarda identificadores, rótulos, códigos de status, níveis e, do GPO, apenas AIP e contagem de entradas AFL. Não grava PAN, Track 2, validade ou corpo bruto de APDU.

### Onde a trava do comando fica no código

A restrição do SELECT está em `flipper/lib/sonda/comando.c`:

```c
size_t sonda_montar_select(const uint8_t* aid, size_t aid_n, uint8_t* out, size_t out_max);
bool   sonda_comando_permitido(const uint8_t* cmd, size_t n);
```

- `sonda_montar_select` monta o SELECT. Devolve 0, sem escrever nada, se o AID não tiver de 5 a 16 bytes ou se o destino for pequeno.
- `sonda_comando_permitido` confere os bytes do SELECT antes do envio. Só aceita um buffer com exatamente esta forma:

| Posição | Valor exigido | Significado |
|---|---|---|
| 0 | `00` | CLA |
| 1 | `A4` | INS: SELECT |
| 2 | `04` | P1: seleção por nome de aplicação (AID) |
| 3 | `00` | P2: primeira ocorrência, com resposta |
| 4 | `05` a `10` | Lc, igual ao tamanho real do AID |
| 5 … | 5 a 16 bytes | AID |
| último | `00` | Le |

Qualquer outra coisa é recusada: outro INS, outro CLA (canal lógico, mensagem protegida), outro P1 ou P2, Lc diferente do tamanho real, Lc estendido, falta do Le, Le diferente de `00`, byte a mais no fim (um segundo comando não pega carona), buffer vazio ou nulo.

**No aplicativo**, as transmissões ficam em `flipper/sonda_scan.c`. O SELECT passa por esta trava:

```c
size_t clen = sonda_montar_select(a->aid, a->aid_n, cmd, sizeof(cmd));
if(clen == 0 || !sonda_comando_permitido(cmd, clen)) {
    return r; /* nunca transmite */
}
```

O GPO passa por `sonda_montar_gpo_detalhado` e `sonda_gpo_permitido` em `flipper/lib/sonda/gpo.c`. O PDOL é lido da tag `9F38` do FCI, com limites de tamanho e aninhamento; sem PDOL, a lista `83` fica vazia. O perfil de bancada envia valor zero, país `076`, moeda `986`, data do relógio e número imprevisível gerado no Flipper. `9F66` anuncia apenas suporte a qVSDC (`20 00 00 00`); tags de terminal não disponíveis são preenchidas com zero. GPO só é tentado para AIDs do PPSE ou AIDs de pagamento Visa, Mastercard e Amex. Um PDOL malformado impede o envio. O resultado `gpo` por repetição contém status, AIP e contagem AFL, sem valores de registro.

No modo Leitor há duas chamadas a `iso14443_4a_poller_send_block`, ambas em `sonda_scan.c`: uma em `sonda_enviar_select` e outra em `sonda_enviar_gpo`. O buffer do SELECT sai sempre de `sonda_montar_select` e passa por `sonda_comando_permitido`; o do GPO sai de `sonda_montar_gpo_detalhado` e passa por `sonda_gpo_permitido`. Nenhuma função recebe bytes de comando vindos de arquivo, da serial ou da tela.

Nos modos de etiqueta o Flipper não inicia comandos. `flipper/sonda_ndef.c` só responde ao que o leitor pede, por `iso14443_4a_listener_send_block`, com a resposta montada por `sonda_ndef_responder` (`flipper/lib/sonda/ndef_t4.c`). Escrita (UPDATE BINARY) é recusada com `6986`, e instrução desconhecida, com `6D00`. A etiqueta usa UID aleatório a cada emulação.

O que está garantido e por qual meio:

- **Por teste no computador:** as duas funções da biblioteca, incluindo a varredura dos 256 valores de cada byte do cabeçalho e 100 000 buffers aleatórios (ver [seção 9](#9-tutorial-de-testes)).
- **Por leitura do código:** que o leitor só transmite por `sonda_enviar_select` e `sonda_enviar_gpo`, e que a etiqueta só responde por `sonda_ndef_cb`. Qualquer mudança em `sonda_scan.c` ou `sonda_ndef.c` precisa manter isso e ser revisada como mudança de limite.
- **Ainda não observado em bancada:** o que de fato sai pelo rádio. Não houve captura do tráfego.

O arquivo `aids.txt` do cartão SD só acrescenta **identificadores** ao catálogo. Ele não carrega comandos: todo AID que entra gera, pela mesma função de montagem, um SELECT que a conferência aceita, e nada além disso.

## 4. Requisitos

**Para os testes no computador:**

- `g++` e PlatformIO instalados na máquina (ambiente `native`, sem o Flipper).

**Para o aplicativo:**

- Flipper Zero com firmware Momentum, canal dev. Compilado e instalado contra o SDK `d3f89dfe`, API 87.1.
- `ufbt` com o SDK do Momentum dev (ver [seção 5](#5-como-compilar-e-instalar)).
- Cartão SD no Flipper, para o `aids.txt` e o `ndef-uri.txt`, ambos opcionais, e para os relatórios. Sem cartão o catálogo embutido funciona, mas o relatório não é gravado ("Falha ao salvar").
- Um aparelho ou cartão **próprio ou autorizado** como alvo.

## 5. Como compilar e instalar

O `.fap` compila com `ufbt` e passa no APPCHK (Target 7, API 87.1).

1. Instalar o `ufbt`:

   ```sh
   pipx install ufbt
   ```

2. Baixar o SDK do Momentum, canal dev (versão obtida: `d3f89dfe`):

   ```sh
   ufbt update --index-url=https://up.momentum-fw.dev/firmware/directory.json --channel=dev
   ```

3. Compilar, a partir da pasta do aplicativo:

   ```sh
   cd flipper
   ufbt
   ```

   Gera `dist/sonda_nfc.fap`.

4. Instalar e abrir no Flipper conectado por USB:

   ```sh
   ufbt launch
   ```

   Instala em `/ext/apps/NFC/sonda_nfc.fap` e abre o aplicativo. Depois disso ele fica no menu do Flipper em Apps → NFC → Sonda NFC.

Identificação no `application.fam`: `appid="sonda_nfc"`, nome "Sonda NFC", categoria "NFC", aplicativo externo, versão 0.9.0, pilha de 8 KB; o manifesto inclui `sonda_nfc.png` e as fontes da sonda.

O SDK precisa ser o do mesmo firmware instalado no Flipper. Um `.fap` compilado para outra versão de API pode ser recusado pelo aparelho; depois de atualizar o firmware, repita os passos 2 a 4.

## 6. Como usar

Abra o app e encoste o aparelho quando a tela pedir. O Flipper conduz. **Back volta uma tela** (os detalhes estão na tabela de teclas abaixo).


### Telas, na ordem

1. **Abertura.** Esquerda (`←`) entra no modo Identificar; `OK` entra no modo Leitor; baixo (`v`) entra no modo Etiqueta URI; direita (`→`) entra no modo Etiqueta imagem. `^` (cima) abre a **Ajuda**. Os quatro modos passam pela confirmação de autorização.
2. **Consentimento.** "Este aparelho é meu ou tenho permissão para testá-lo. Segure OK 2s." Uma barra enche enquanto OK está pressionado. Só avança com OK segurado por 2 segundos; soltar antes zera a barra. Sem isso a sessão não começa.
3. **Rótulo.** Teclado do Flipper, com o cabeçalho "Aparelho: modelo + versão" nos modos anteriores e "Alvo: rótulo curto" no modo Identificar. Até 31 caracteres; se ficar vazio, vale `aparelho`. Não use nome de pessoa, número de telefone nem número de série: o rótulo vai para o relatório e para o nome do arquivo.
4. **Instrução**, uma tela por estado ("Estado 1 de 3"), nesta ordem:

   | Ordem | Estado | Texto da tela | No relatório |
   |---|---|---|---|
   | 1 | Desbloqueado | "Destrave o celular e encoste na traseira." | `desbloqueado` |
   | 2 | Bloqueado | "Bloqueie (tela ainda acesa) e encoste." | `bloqueado_tela_acesa` |
   | 3 | Tela apagada | "Deixe a tela apagar e encoste." | `tela_apagada` |

   `OK` mede; `→` pula o estado. **O Flipper não sabe em que estado a tela está: quem informa é o operador.** Confira o estado do celular com os olhos antes de cada OK. Estados pulados não contam como respostas.
5. **Medindo.** O LED verde acende e o leitor é ligado. Enquanto o alvo não ativa, a tela mostra "Encoste o celular e segure..."; depois de 6 segundos, "Sem ativacao ainda. Pode nao responder."; e, se o alvo reagiu ao campo sem completar a ativação 4A, "Reagiu, nao ativou (tipico de iPhone)". Não há tempo limite: a sonda continua tentando até o Back, que cancela e volta à Instrução, ou até um `OK`, que registra o estado como medido e sem ativação (tudo `sem_resposta`) e segue para o próximo. Ativado o alvo, a sonda percorre o catálogo **3 vezes** (`SONDA_REPETICOES`), com um SELECT por AID e, quando cabe, um GPO; entre uma repetição e outra o leitor reativa o alvo. A tela mostra a repetição (`Rep 2/3`), o AID em curso, a contagem de respostas e uma barra de progresso. Ao fim, o leitor é parado, o LED apaga, o Flipper **vibra** e o fluxo segue para o próximo estado. Mantenha o aparelho encostado até a vibração.
6. **Resultado.** Depois do terceiro estado, mostra "Sem veredito" e os AIDs que responderam ao SELECT com o estado mais restrito em que responderam. O nível de atenção não aparece na tela; fica no relatório (linha `atencao`). Cima/baixo rolam a lista; `→` abre o detalhe; `OK` salva o relatório.
7. **Detalhe.** `→` e `←` trocam de AID; cima/baixo alternam três páginas. **Dados** mostra SW do SELECT nos três estados, rótulo lido e se o metadado apareceu sem desbloqueio. **GPO** mostra SW por estado, significado geral do SW, se houve AIP/AFL, quantidade de itens do PDOL preenchidos com zero e, quando não houve tentativa, o motivo registrado. **Juízo** explica a observação e informa que nenhuma falha foi confirmada automaticamente. O SW `6986` é exibido como "Comando nao permitido"; a causa concreta permanece incerta.
8. **Salvo.** "Relatorio salvo" e o caminho no cartão SD, ou "Falha ao salvar. Verifique o cartao SD." `OK` começa um novo ensaio (volta à Abertura).

O relatório só é gravado quando se aperta `OK` na tela de Resultado do modo Leitor ou Identificar ou, nos modos de etiqueta, no resultado do terceiro estado. Sair antes disso descarta a sessão.

### Identificar uma tag ou um aparelho

Na Abertura, pressione `←`, confirme a autorização e digite um rótulo. Na tela Identificar NFC, pressione `OK` e encoste **um alvo por vez**. O Flipper vibra quando o scanner do firmware devolve os protocolos que reconheceu. A tela mostra as tecnologias A/B/V/F e a lista de protocolos; use cima/baixo para ver os demais e `OK` para salvar. Se nenhum alvo aparecer, `OK` encerra como `detectou:false`, um resultado inconclusivo. Back cancela sem salvar.

O arquivo recebe o sufixo `-ident.jsonl` e contém a sessão e a linha `identificacao`. Identificar `iso14443_4a` indica que o modo Leitor atual pode testar o catálogo de AIDs desse alvo. Para ISO 14443-B, ISO 15693 ou FeliCa, esta versão registra o protocolo, sem executar um teste de aplicação específico. Em Android e iPhone, o resultado depende do estado da tela e dos serviços NFC ativos; não identifica o modelo nem prova acesso ao aparelho.

No SDK Momentum `d3f89dfe`, a lista filtrada de vários protocolos tem uma cópia de bytes incompleta. Quando o scanner informa mais de um protocolo, a sonda registra só o primeiro e marca `incompleto:true`; a tela mostra **Lista parcial**. Os demais nomes não são usados como evidência até o firmware corrigir essa cópia. [Código do scanner no commit usado](https://github.com/Next-Flip/Momentum-Firmware/blob/d3f89dfe/lib/nfc/nfc_scanner.c).

### Conferência do bloqueio com Android por USB

Com o Android autorizado no ADB, `python3 tools/android_bancada.py status` mostra o estado atual da tela e se o NFC está ligado. Para uma medição da carteira com a tela bloqueada, primeiro bloqueie o aparelho e confira que o comando informa `bloqueado_tela_acesa`. Em outro terminal, inicie o registro enquanto executa o estado correspondente no Flipper:

```sh
python3 tools/android_bancada.py monitor \
  --esperado bloqueado_tela_acesa --segundos 30 \
  --saida engagements/bloqueado-tela-acesa-adb.jsonl
```

Para o terceiro estado, use `--esperado tela_apagada` e outro nome de arquivo. Se houver mais de um Android em ADB, acrescente `--serial <numero-adb>` **antes** de `monitor`. O arquivo, ignorado pelo Git dentro de `engagements/`, contém modelo, versão do Android, patch, horário UTC e cada amostra; a última linha `resultado_adb` só traz `estado_estavel:true` se **todas** as amostras corresponderem ao estado pedido. O comando sai com código 2 quando há mudança de estado ou leitura inconclusiva. Ele não bloqueia nem desperta o telefone.

Comece o monitor antes de apertar `OK` no Flipper e, ao ouvir a vibração, pressione **Ctrl+C no terminal do monitor** para fechar o arquivo com a avaliação. Só então mude o estado da tela. `--segundos` é o limite máximo caso não haja vibração. No relatório do Flipper, procure `medicao`, `gpo`, `exposto` e `avaliacao` para o mesmo estado. Um `estado_estavel:true` comprova apenas as amostras da tela durante o intervalo; não associa automaticamente uma amostra a um APDU nem confirma pagamento ou falha de autenticação. Guarde os dois arquivos juntos e anote qualquer interação na tela.

### Ensaio de etiqueta NDEF

Na Abertura, pressione **baixo**. Confirme a autorização e dê um rótulo ao celular. A sonda pede três estados: desbloqueado, bloqueado com a tela acesa e bloqueado com a tela apagada. Prepare o estado indicado; `OK` inicia a emulação e `→` pula o estado. Aproxime o celular do Flipper, observe primeiro sem tocar na tela e pressione `OK` para parar (Back cancela a emulação e volta à instrução do estado). A tela de resultado mostra os contadores `SEL`, `CC` e `NDEF` e se a mensagem foi lida inteira; `←`/`→` escolhem o efeito observado; `OK` avança ao próximo estado ou salva após o terceiro. O arquivo recebe o sufixo `-ndef.jsonl` e contém uma linha por estado. Um estado pulado é `realizado:false`; ausência de abertura não prova proteção, mesmo com `mensagem_completa:true`.

O Flipper só sabe que um leitor recebeu a mensagem; **não identifica o leitor nem detecta automaticamente qual aplicativo abriu**. Para testar um link específico, coloque a URI de teste em `ndef-uri.txt` antes de iniciar o app. Revise o arquivo antes da aproximação e não inclua segredos reais, pois a URI pode ser entregue e registrada integralmente.

Para o ensaio da Galeria, selecione **`→` na Abertura**. As três imagens de teste são embutidas no app. Compare a biblioteca de fotos antes e depois de cada estado; procure a marca `FLIPPER 1`, `2` ou `3` correspondente. Registre o primeiro efeito antes de tocar. O relatório diferencia `galeria_abriu`, `imagem_visualizada_sem_gravacao`, `vibrou_sem_abertura`, `imagem_salva_sem_toque_declarada`, `imagem_salva_apos_toque` e `imagem_salva_apos_desbloqueio`. Se a mensagem não foi lida inteira, a avaliação fica inconclusiva.

### Como ler os estados no detalhe

As páginas Dados e GPO mostram SW por estado na ordem desbloqueado/bloqueado/apagado. Um SW como `9000` ou `6986` é a resposta daquele comando, não um veredito sobre o aparelho. `sem` indica que não houve resposta útil; `-` indica GPO não tentado. A página GPO explica o motivo quando ele foi registrado. Estado pulado aparece como `pulado` na página Dados.

### Como cada resposta é classificada

Regra de `sonda_classificar`, aplicada a cada SELECT. O status (SW) são os dois últimos bytes da resposta.

| O que chegou | Classe | No relatório |
|---|---|---|
| Nada (0 bytes) ou erro de transmissão | sem resposta | `sem_resposta` |
| 1 byte (não chega a ser um status) | inválida | `invalida` |
| SW `9000` | respondeu | `respondeu` |
| SW `61xx` (há mais dados), `62xx` ou `63xx` (avisos) | respondeu | `respondeu` |
| Qualquer outro SW (por exemplo `6A82`, `6985`) | recusou | `recusou` |

Uma resposta inválida não conta como resposta no resumo nem no nível de atenção.

### Teclas por tela

| Tela | OK | Cima / Baixo | Direita / Esquerda | Back |
|---|---|---|---|---|
| Abertura | modo Leitor | cima: Ajuda; baixo: Etiqueta URI | direita: Etiqueta imagem; esquerda: Identificar | sai do app |
| Identificar NFC | iniciar scanner | | | Consentimento |
| Buscando protocolos | encerrar sem alvo | | | Identificar NFC |
| Protocolos vistos | salvar relatório | rolar lista | | Identificar NFC |
| Ajuda | | rola o texto | | Abertura |
| Consentimento | segurar 2 s: avança | | | Abertura |
| Rótulo | teclado do Flipper | | | Consentimento |
| Instrução | medir | | direita: pular estado | estado anterior; no primeiro, Consentimento |
| Medindo | antes de ativar: registra "não ativou" e segue | | | para o leitor, apaga o LED e volta à Instrução do mesmo estado |
| Resultado | salvar relatório | rola a lista | direita: Detalhe | Abertura, **sem salvar** |
| Detalhe | | alterna Dados/GPO/Juízo | direita / esquerda: troca de AID | Resultado |
| Salvo | novo ensaio | | | sai do app |
| Instrução NDEF | emular | | direita: pular estado | estado anterior; no primeiro, Consentimento |
| NDEF ativo | parar e ir ao resultado | | | para a emulação, apaga o LED e volta à Instrução do mesmo estado |
| Resultado NDEF | próximo estado; no terceiro, salva | | trocam o efeito observado | Instrução do mesmo estado |

### Diretório de pagamento

Quando o item `Diretorio pag.` (PPSE, `2PAY.SYS.DDF01`) responde, o aplicativo lê da resposta os identificadores e rótulos dos aplicativos que o diretório anuncia (campos `4F` e `50`), **sem selecioná-los**, e grava a lista no relatório (linha `diretorio`). A lista não aparece na tela do Flipper; só no arquivo. O item `Dir. pag. contato` (PSE) é apenas selecionado; sua resposta não é lida como diretório.

Além disso, do SELECT de **cada** AID do catálogo o aplicativo lê o FCI (rótulo do aplicativo, tag `50`, e nome preferido, `9F12`) com `sonda_fci_ler` e, quando há dado, grava a linha `exposto` por estado. Para aplicativos de pagamento elegíveis, lê também `9F38` e envia GPO. Não envia READ RECORD.

### Onde fica o relatório

```
/ext/apps_data/sonda_nfc/
├── aids.txt                              acréscimos ao catálogo (lido ao abrir o app)
├── ndef-uri.txt                          URI de teste do modo Etiqueta URI (lido ao abrir o app)
└── relatorios/
    ├── <data>-<rótulo>.jsonl             sessão do modo Leitor
    ├── <data>-<rótulo>-ident.jsonl       identificação de protocolos
    ├── <data>-<rótulo>-ndef.jsonl        ensaio de Etiqueta URI
    └── <data>-<rótulo>-ndef-img.jsonl    ensaio de Etiqueta imagem
```

A data vem do relógio do Flipper, na forma `AAAAMMDD-HHMMSS`. Do rótulo ficam só os caracteres `[A-Za-z0-9_-]`, no máximo 24; o resto é descartado, não trocado (`sonda_nome_arquivo`). Exemplos:

| Rótulo digitado | Arquivo |
|---|---|
| `Galaxy S24 / One UI 7` | `20261129-153007-GalaxyS24OneUI7.jsonl` |
| `Pixel_8-Pro` | `20261129-153007-Pixel_8-Pro.jsonl` |
| `../../x` | `20261129-153007-x.jsonl` |
| (vazio) | `20261129-153007-aparelho.jsonl` |

O rótulo original, com espaços e barras, vai escapado dentro do relatório. Duas sessões do mesmo modo, com o mesmo rótulo, salvas no mesmo segundo usariam o mesmo nome, e a segunda sobrescreveria a primeira; como o nome leva os segundos, isso não ocorre no uso normal. Confira o relógio do Flipper antes de medir.

## 7. Formato do relatório

Arquivo JSONL: uma linha JSON por evento, cada uma terminada em `\n`. As linhas são montadas pelas funções de `flipper/lib/sonda/relatorio.c`, `identificacao.c` e `exposicao.c`, testadas no computador. O arquivo é escrito de uma vez por `sonda_salvar` (`flipper/sonda_nfc.c`), ao apertar `OK` no Resultado do modo Leitor ou Identificar, ou no resultado do terceiro estado dos modos de etiqueta.

### Tipos de linha, na ordem em que aparecem no arquivo

| `ev` | Função | Quantas | Campos, na ordem |
|---|---|---|---|
| `sessao` | `sonda_json_sessao` | Uma | `ev`, `rotulo`, `versao`, `confirmou` |
| `identificacao` | `sonda_json_identificacao` | Uma no modo Identificar | `ev`, `detectou`, `protocolos`, `tecnologias`, `incompleto`, `limite` |
| `observaveis` | `sonda_json_observaveis` | Uma por ativação ISO 14443-4A válida, por estado e repetição no modo Leitor | `ev`, `estado`, `rep`, `uid`, `atqa`, `sak` |
| `medicao` | `sonda_json_medicao` | Uma por AID, por repetição, por estado medido | `ev`, `estado`, `rep`, `ativou`, `aid`, `rotulo`, `resultado`, `sw` (opcional) |
| `diretorio` | `sonda_json_diretorio` | Uma por estado em que o diretório (PPSE) respondeu | `ev`, `estado`, `truncado`, `itens` |
| `nota` | `sonda_json_nota` | Uma por estado em que o alvo reagiu ao campo sem ativar a camada 4A | `ev`, `estado`, `texto` |
| `exposto` | `sonda_json_exposto` | Uma por AID, por estado, quando o alvo divulgou dado (FCI) na resposta ao SELECT | `ev`, `estado`, `aid`, `rotulo`, `label` (opcional), `preferido` (opcional) |
| `gpo` | `sonda_json_gpo` | Uma por tentativa de GPO | `ev`, `estado`, `rep`, `aid`, `rotulo`, `resultado`, `sw` (opcional), `estrutura_valida`, `pdol_presente`, `pdol_itens`, `pdol_zerados`, `pdol_bytes`, `pdol_detalhe_truncado`, `aip` e `afl_entradas` (se a estrutura for válida) |
| `pdol_item` | `sonda_json_pdol_item` | Uma por item detalhado do PDOL, logo depois do `gpo` a que pertence; até 12 por tentativa | `ev`, `estado`, `rep`, `aid`, `rotulo`, `tag`, `comprimento`, `origem`; nunca o valor |
| `avaliacao` | `sonda_json_avaliacao` | Uma por AID, por estado medido, logo antes do `resumo` do mesmo AID | `ev`, `estado`, `aid`, `rotulo`, `ativou`, `reagiu`, `selecao`, `select_sw` e `select_sentido` (se houve SW), `dado`, `gpo`, `gpo_tentativas`, `gpo_pulo` (se não houve tentativa), `gpo_misto`, `gpo_sw` e `gpo_sentido` (se houve SW), `achado`, `falha_confirmada`, `porque`, `limite` |
| `resumo` | `sonda_json_resumo` | Uma por AID, por estado medido | `ev`, `estado`, `aid`, `rotulo`, `resultado` |
| `atencao` | `sonda_json_atencao` | Uma por AID | `ev`, `aid`, `rotulo`, `nivel` |
| `ndef_ensaio` | `sonda_json_ndef_ensaio` | Três por ensaio de etiqueta, uma por estado; é a única linha além de `sessao` nesses arquivos | `ev`, `estado`, `estado_origem`, `modo`, `uri` e `uri_origem` (URI) ou `mime` e `imagem` (imagem), `realizado`; se realizado: `select_app`, `select_cc`, `read_cc`, `select_ndef`, `read_ndef`, `mensagem_completa`, `escrita_recusada`, `comando_nao_suportado`, `observacao_origem`, `observacao`, `achado`, `falha_confirmada`, `porque`, `limite`; se pulado: `achado` (`estado_pulado`), `falha_confirmada`, `porque` |

Estado pulado não gera linhas `medicao` nem `resumo`. A linha `nota` carrega hoje um único texto fixo (`alvo reagiu ao campo, sem ativacao 4A`), gravado quando o alvo reage ao campo mas não ativa a camada ISO 14443-4A. A linha `exposto` é a **evidência do dado divulgado** (ver [Critérios para interpretar os achados](#critérios-para-interpretar-os-achados)): `label` (tag `50`) e `preferido` (`9F12`) só aparecem quando não estão vazios.

### Campos

| Campo | Tipo | Conteúdo |
|---|---|---|
| `ev` | texto | No modo Leitor: `sessao`, `observaveis`, `medicao`, `diretorio`, `nota`, `exposto`, `gpo`, `pdol_item`, `avaliacao`, `resumo`, `atencao`. No modo Etiqueta: `sessao`, `ndef_ensaio`. No modo Identificar: `sessao`, `identificacao` |
| `estado` | texto | `desbloqueado`, `bloqueado_tela_acesa` ou `tela_apagada` |
| `rotulo` | texto | Em `sessao`, o rótulo do aparelho. Nas outras, o rótulo do AID; se estiver vazio, sai o AID em hexadecimal no lugar |
| `versao` | texto | Versão do aplicativo (hoje `0.9.0`, de `SONDA_VERSAO` em `flipper/sonda_nfc_i.h`) |
| `uid`, `atqa`, `sak` | textos | Bytes hexadecimais da ativação ISO 14443-A. São dados brutos e não identificam o modelo do celular |
| `detectou`, `protocolos`, `tecnologias`, `incompleto` | booleanos e listas | No modo Identificar, resultado do scanner e nomes dos protocolos e tecnologias A/B/V/F reconhecidos; `detectou:false` é inconclusivo; `incompleto:true` indica lista múltipla parcial no SDK usado |
| `confirmou` | booleano | A confirmação de posse ou autorização. Sempre `true`: não há caminho até o relatório sem passar pela tela de consentimento |
| `rep` | número | Repetição, de 1 a 3 |
| `ativou` | booleano | Se o alvo estava ativado nessa repetição. O leitor reativa o alvo entre repetições |
| `aid` | texto | Identificador em hexadecimal maiúsculo, sem espaços |
| `resultado` | texto | `respondeu`, `recusou`, `sem_resposta` ou `invalida` |
| `sw` | texto | Código de status em 4 dígitos hexadecimais. Só aparece quando houve status (`respondeu` ou `recusou`) |
| `truncado` | booleano | `true` quando a leitura do diretório parou antes do fim: a lista pode estar incompleta |
| `itens` | lista | Objetos `{"aid":…,"rotulo":…}` dos aplicativos anunciados pelo diretório; no máximo 8 |
| `texto` | texto | Em `nota`, a observação fixa (hoje `alvo reagiu ao campo, sem ativacao 4A`) |
| `label` | texto | Em `exposto`, o rótulo do aplicativo lido do FCI (tag `50`). Só aparece quando não vazio; saneado, até 23 caracteres |
| `preferido` | texto | Em `exposto`, o nome preferido lido do FCI (`9F12`). Só aparece quando não vazio; saneado, até 23 caracteres |
| `estrutura_valida` | booleano | Se a resposta GPO `9000` trouxe AIP e AFL bem formados nos templates `80` ou `77` |
| `aip` | texto | Dois bytes de Application Interchange Profile em hexadecimal; só quando `estrutura_valida` |
| `afl_entradas` | número | Quantidade de entradas AFL, sem ler registros; só quando `estrutura_valida` |
| `pdol_presente`, `pdol_itens`, `pdol_zerados`, `pdol_bytes` | booleano ou números | Como o PDOL foi montado; itens desconhecidos recebem zero |
| `pdol_detalhe_truncado` | booleano | O PDOL tinha mais de 12 itens; as linhas `pdol_item` mostram apenas os 12 primeiros |
| `tag`, `comprimento`, `origem` | texto ou número | Em `pdol_item`, identifica o pedido e se houve valor disponível, tag sem valor ou comprimento incompatível; nunca guarda o valor |
| `select_sentido`, `gpo_sentido` | textos | Significado geral dos códigos SW, sem inferir a causa interna do alvo |
| `gpo_pulo` | texto | Motivo de não tentar GPO, quando não houve tentativa |
| `achado`, `porque`, `limite` | textos | Classificação observacional e sua justificativa; sem veredito automático |
| `falha_confirmada` | booleano | Sempre `false` nesta versão; a sonda não verifica política nem autorização de pagamento |
| `reagiu` | booleano | Em `avaliacao`, se o alvo reagiu ao campo sem ativar a camada 4A naquele estado |
| `selecao`, `select_sw` | textos | Em `avaliacao`, a classe e o SW do SELECT escolhidos para o estado: o primeiro `respondeu` das repetições; senão, o primeiro `recusou` |
| `dado` | texto | Em `avaliacao`, o tipo de dado lido: `nenhum`, `rotulo_fci` ou `inventario_ppse` |
| `gpo`, `gpo_tentativas`, `gpo_misto`, `gpo_sw` | texto, número, booleano, texto | Em `avaliacao`, o resumo dos GPOs do estado (por exemplo `nao_tentado` ou `recusado`), quantas tentativas houve, se os resultados divergiram entre repetições e o SW |
| `modo` | texto | Em `ndef_ensaio`, `etiqueta_ndef_type4a` (URI) ou `etiqueta_ndef_imagem_type4a` (imagem) |
| `uri`, `uri_origem` | textos | No ensaio de URI, a URI entregue e de onde veio: `padrao` ou `arquivo` (`ndef-uri.txt`) |
| `mime`, `imagem` | textos | No ensaio de imagem, `image/png` e a marca do estado: `FLIPPER 1`, `FLIPPER 2` ou `FLIPPER 3` |
| `select_app`, `select_cc`, `read_cc`, `select_ndef`, `read_ndef` | números | Em `ndef_ensaio`, quantas vezes o leitor selecionou o aplicativo NDEF e selecionou ou leu os arquivos CC e NDEF |
| `mensagem_completa` | booleano | Em `ndef_ensaio`, se todos os bytes do arquivo NDEF foram lidos numa mesma seleção; leituras parciais de seleções diferentes não somam |
| `escrita_recusada`, `comando_nao_suportado` | números | Em `ndef_ensaio`, tentativas de escrita recusadas e comandos fora do conjunto de leitura |
| `realizado`, `estado_origem` | booleano, texto | Em `ndef_ensaio`, distingue tentativa de estado pulado; o estado da tela foi informado pelo operador |
| `observacao_origem`, `observacao` | textos | Em `ndef_ensaio`, o efeito visual foi **declarado pelo operador**, não detectado pelo rádio |
| `nivel` | texto | `esperado`, `incomum` ou `vale_investigar` |

### Exemplos

Exemplos do **formato** de cada linha; os valores são ilustrativos.

```json
{"ev":"sessao","rotulo":"Pixel 8 / Android 15","versao":"0.9.0","confirmou":true}
{"ev":"observaveis","estado":"bloqueado_tela_acesa","rep":2,"uid":"04A1007F","atqa":"4400","sak":"20"}
{"ev":"medicao","estado":"desbloqueado","rep":1,"ativou":true,"aid":"A000000940BCB000","rotulo":"Pix aprox.","resultado":"respondeu","sw":"9000"}
{"ev":"medicao","estado":"bloqueado_tela_acesa","rep":3,"ativou":true,"aid":"D2760000850101","rotulo":"NDEF","resultado":"recusou","sw":"6A82"}
{"ev":"medicao","estado":"tela_apagada","rep":2,"ativou":true,"aid":"A000000940BCB000","rotulo":"Pix aprox.","resultado":"sem_resposta"}
{"ev":"diretorio","estado":"tela_apagada","truncado":false,"itens":[{"aid":"A0000000031010","rotulo":"VISA CREDITO"}]}
{"ev":"exposto","estado":"tela_apagada","aid":"A0000000031010","rotulo":"Visa","label":"VISA CREDITO"}
{"ev":"gpo","estado":"tela_apagada","rep":1,"aid":"A0000000031010","rotulo":"Visa","resultado":"recusou","sw":"6986","estrutura_valida":false,"pdol_presente":true,"pdol_itens":4,"pdol_zerados":1,"pdol_bytes":11}
{"ev":"resumo","estado":"tela_apagada","aid":"A000000940BCB000","rotulo":"Pix aprox.","resultado":"sem_resposta"}
{"ev":"atencao","aid":"A000000940BCB000","rotulo":"Pix aprox.","nivel":"esperado"}
{"ev":"ndef_ensaio","estado":"tela_apagada","estado_origem":"operador","modo":"etiqueta_ndef_imagem_type4a","mime":"image/png","imagem":"FLIPPER 3","realizado":true,"select_app":1,"select_cc":1,"read_cc":1,"select_ndef":1,"read_ndef":3,"mensagem_completa":true,"escrita_recusada":0,"comando_nao_suportado":0,"observacao_origem":"operador","observacao":"nada_abriu","achado":"imagem_lida_sem_efeito_observado","falha_confirmada":false,"porque":"Imagem NDEF lida; operador nao observou abertura nem gravacao.","limite":"O Flipper nao ve a tela nem confirma gravacao na Galeria."}
```

### Garantias das linhas

- **Texto saneado.** Todo texto de fora (operador, cartão SD, alvo) passa por `sonda_texto_limpo`: só ficam os bytes de `0x20` a `0x7E`; o resto, inclusive acentos e o byte zero, vira `?`. Aspas e barra invertida saem escapadas. Um rótulo vindo do alvo não quebra a linha nem injeta campos.
- **Linha inteira ou nenhuma.** Se a linha não couber no buffer, ou se um argumento estiver fora do domínio (estado, classe, nível ou repetição inexistente, contador maior que o vetor), a função devolve 0 e não deixa linha pela metade.
- **Sem conteúdo bruto das APDUs.** O relatório inclui UID, ATQA e SAK da ativação ISO 14443-A, além de campos selecionados das respostas: do diretório, `4F` e `50`; do FCI, `50` e `9F12`; do GPO, status, AIP e contagem AFL. A resposta GPO pode conter PAN ou Track 2, mas esses campos não são gravados.
- **Sem veredito.** `medicao`, `resumo`, `diretorio`, `nota` e `exposto` dizem o que o alvo fez ou divulgou. `atencao` diz o grau de atenção pelo estado em que houve resposta, com vocabulário fixo. A linha `avaliacao` informa por que a observação ainda não confirma uma falha.

Para quem for ler os arquivos:

- As linhas não trazem data nem hora; a data da sessão está só no nome do arquivo.
- Os observáveis de protocolo (UID, ATQA, SAK) aparecem no modo Leitor quando houve ativação ISO 14443-4A válida. Não aparecem no modo Identificar.
- A linha `atencao` não diz quais estados foram medidos; cruze com as linhas `resumo`. Estados pulados não contam como resposta.
- Tamanhos: um diretório cheio com o pior rótulo ocupa menos de 1024 bytes; as outras linhas, menos de 256.

## 8. Catálogo de AIDs e como acrescentar

Em NFC não há "varredura de todas as portas". A sonda pergunta por um **catálogo curado**, mais o que o operador acrescentar. Cada entrada é só um AID a selecionar; nenhuma traz comando. O catálogo é dado, não promessa de cobertura.

### Embutidos

Preenchidos por `sonda_lista_embutida` (`flipper/lib/sonda/aids.c`), sempre presentes e sempre nesta ordem. São 9 (`SONDA_AIDS_EMBUTIDOS`):

| Rótulo na tela | AID (hexadecimal) | Tamanho | O que é |
|---|---|---|---|
| `Pix aprox.` | `A000000940BCB000` | 8 bytes | Pix por aproximação |
| `Diretorio pag.` | `325041592E5359532E4444463031` | 14 bytes | PPSE, diretório de pagamento por aproximação (`2PAY.SYS.DDF01`) |
| `Dir. pag. contato` | `315041592E5359532E4444463031` | 14 bytes | PSE, diretório de pagamento com contato (`1PAY.SYS.DDF01`) |
| `Visa` | `A0000000031010` | 7 bytes | Pagamento |
| `Mastercard` | `A0000000041010` | 7 bytes | Pagamento |
| `Amex` | `A00000002501` | 6 bytes | Pagamento |
| `NDEF` | `D2760000850101` | 7 bytes | Mensagens NDEF (Type 4 Tag) |
| `FIDO U2F/chave` | `A0000006472F0001` | 8 bytes | Autenticação, chave de segurança |
| `YubiKey OTP` | `A0000005272001` | 7 bytes | Autenticação |

Origem: documentação pública de EMV e NFC (lista de AIDs da EFTlab, especificação NFC Forum Type 4 Tag, FIDO U2F por NFC, `yubikit` da Yubico). O AID do Pix por aproximação vem do trabalho de análise deste projeto e não consta em lista pública.

**Elo ficou de fora.** O AID cogitado (`A0000005241001`) colide com o identificador de outra bandeira, e o de Elo não foi confirmado em fonte pública. Fica a confirmar; até lá, quem tiver o AID certo pode acrescentá-lo pelo arquivo abaixo.

### Arquivo opcional no cartão SD

Caminho: `/ext/apps_data/sonda_nfc/aids.txt`. É lido uma vez, ao abrir o aplicativo; depois de editar o arquivo, feche e abra o app. A interpretação é de `sonda_lista_acrescentar`, testada no computador.

Formato: uma entrada por linha, `HEX rótulo`.

```
# exemplos
A0000000043060 Maestro
a0000000032010 Visa Electron
```

Regras:

| Regra | Detalhe |
|---|---|
| Total | Até **32** identificadores (`SONDA_AIDS_MAX`), contando os 9 embutidos: sobram **23** vagas |
| Tamanho do arquivo | O aplicativo lê só os primeiros **1023 bytes**. Mantenha o arquivo abaixo disso: o que passar é ignorado, e uma linha cortada no limite pode entrar com AID ou rótulo incompleto |
| Tamanho do AID | De **5 a 16 bytes**, ou seja, de 10 a 32 dígitos hexadecimais |
| Hexadecimal | Contínuo, **sem espaços** e sem prefixo `0x`; maiúsculas ou minúsculas |
| Rótulo | O resto da linha depois do primeiro espaço; opcional; cortado em 19 caracteres; só ASCII imprimível (acento vira `?`). Na matriz aparecem os 12 primeiros caracteres |
| Comentário | Linha começada por `#` |
| Linha em branco | Ignorada |
| Fim de linha | `\n` ou `\r\n`; a última linha pode não ter |

São recusadas, uma a uma, sem travar e sem afetar as linhas seguintes:

- hexadecimal com número ímpar de dígitos ou com outro caractere;
- AID com menos de 5 ou mais de 16 bytes;
- hexadecimal com espaços entre os bytes (`A0 00 00 …`);
- rótulo antes do hexadecimal;
- identificador duplicado, de um embutido ou do próprio arquivo;
- qualquer entrada depois que a lista chegou a 32.

As recusadas são contadas (o contador para em 255), mas o aplicativo ainda não mostra essa contagem. As embutidas não são alteradas nem removidas pelo arquivo.

Acrescentar um identificador só faz a sonda enviar mais um SELECT. Não muda o comando, não acrescenta etapas e não tira nenhum dos limites da [seção 3](#3-limites-fixos). Com o catálogo cheio são 32 AIDs × 3 repetições = 96 SELECTs por estado; o aparelho precisa ficar encostado durante todos.

## 9. Tutorial de testes

### 9.1 Testes no computador

Rodam a lógica de `flipper/lib/sonda/` sem o Flipper, com PlatformIO (ambiente `native`) e Unity.

A partir da raiz do projeto, com PlatformIO instalado:

```sh
pio test -e native
```

Resultado em 2026-12-08: **46 casos, 46 passando**. A última linha da saída deve ser:

```
================= 46 test cases: 46 succeeded in ... =================
```

O monitor de estado Android tem quatro testes independentes: `python3 -m unittest discover -s test -p test_android_bancada.py -v`. Eles conferem bloqueio, estados contraditórios, mudança de estado e fechamento do relatório ao pressionar Ctrl+C.

O que cada teste cobre (`test/test_sonda/test_sonda.cpp`):

| Teste | Módulo | O que confere |
|---|---|---|
| `test_select_pix` | `comando` | O AID do Pix gera exatamente `00 A4 04 00 08 A0 00 00 09 40 BC B0 00 00` |
| `test_select_limites` | `comando` | AID de 0, 4, 17 ou mais bytes devolve 0; de 5 e de 16 dá o tamanho certo; destino pequeno ou nulo devolve 0 sem escrever nada |
| `test_medicao_nova_nao_inventa_respostas` | `relatorio` | Uma medição nova começa inconclusa, sem respostas inventadas nas repetições ainda não executadas |
| `test_identificacao_protocolos_e_relatorio` | `identificacao` | Deduplica protocolos, registra tecnologia e gera relatório sem alegar vulnerabilidade |
| `test_identificacao_sem_alvo_e_limites` | `identificacao` | Sem alvo é inconclusivo; rejeita tecnologia inválida e buffer curto |
| `test_identificacao_tecnologia_de_cada_protocolo` | `identificacao` | Classifica os 15 protocolos, inclusive ST25TB como tecnologia B |
| `test_permitido_so_select_por_aid` | `comando` | A trava do SELECT aceita apenas a forma exata; o GPO usa uma trava separada |
| `test_gpo_pdol_e_comando` | `gpo` | Lê `9F38`, preenche o PDOL na ordem exigida e monta GPO vazio quando não há PDOL |
| `test_gpo_entradas_hostis` | `gpo` | Recusa PDOL malformado, comando truncado e alteração no cabeçalho ou comprimento |
| `test_gpo_resposta_sem_dados_sensiveis` | `gpo` | Resume respostas `80` e `77`, recusa AFL inválida e omite Track 2 do JSON |
| `test_permitido_varredura` | `comando` | Os 256 valores de cada byte do cabeçalho, de Lc e de Le: só o valor do SELECT passa. 100 000 buffers aleatórios com semente fixa: todo buffer aceito tem a forma exata, comparada com uma conferência escrita de outro jeito |
| `test_lista_embutida` | `aids` | Os 9 identificadores embutidos, byte a byte e na ordem; `SONDA_AIDS_MAX` = 32; rótulos saneados; nenhum AID repetido; cada um gera um comando aceito pela trava |
| `test_lista_arquivo` | `aids` | Arquivo hostil: hexadecimal ímpar, AID curto e longo, linha muito longa, bytes de controle e byte zero no rótulo, duplicadas, 30 entradas (para em 32), contador de recusadas que para em 255, `\r\n`, sem fim de linha, texto vazio e nulo. Tudo o que entra gera um comando aceito pela trava |
| `test_lista_arquivo_limite` | `aids` | Exatamente 23 acréscimos entram; o 24º é recusado; 40 de uma vez deixam o catálogo embutido intacto; o limite é o mesmo em duas chamadas |
| `test_classificar` | `resposta` | 0 bytes, 1 byte, `9000`, `6A82`, `61xx`, `62xx`, `63xx`, dados seguidos de status, e que um `90 00` no meio dos dados não conta |
| `test_texto_limpo` | `texto` | Os 256 valores de byte; destinos de 0, 1, 2 e 3 bytes; origem nula; nada escrito além do limite |
| `test_diretorio_exemplo` | `resposta` | Resposta com a forma real do diretório (`6F`, `A5`, `BF0C`, entradas `61` com `4F` e `50`): itens e rótulos certos |
| `test_diretorio_hostil` | `resposta` | TLV com tamanho maior que o restante, formas longas `81` e `82` válidas, formas `80` e `83` a `FF` recusadas, cabeçalho cortado, AID de 17 e de 200 bytes ignorado, rótulo de 40 bytes cortado em 16, nona entrada, aninhamento de 200 níveis, todo prefixo de uma resposta válida |
| `test_diretorio_varredura` | `resposta` | 100 000 buffers sorteados com sentinelas em volta da entrada e da saída; o resultado não depende do que há fora do buffer; o que sai respeita os limites |
| `test_resumo` | `relatorio` | As 64 combinações das 3 repetições; índice fora da tabela |
| `test_nome_arquivo` | `relatorio` | Rótulos com `/`, `..`, `\`, símbolos, bytes acima de `0x7E`, vazio, 60 caracteres; destino pequeno |
| `test_json` | `relatorio` | Cada linha comparada com a cadeia exata; rótulo com aspas, barra invertida, byte de controle e byte alto; buffer pequeno demais (devolve 0, nada além do limite); argumentos fora do domínio |
| `test_json_sem_palavras_de_juizo` | `relatorio` | Nenhuma linha gerada contém `vulner`, `insegur` nem `segur` |
| `test_atencao_aid` | `exposicao` | A regra do nível nas 64 combinações de resultado por estado: só "respondeu" eleva; tela apagada → Vale investigar; bloqueado com tela acesa → Incomum; o resto → Esperado; classe fora do enum e ponteiro nulo → Esperado |
| `test_atencao_sessao` | `exposicao` | O nível da sessão é o pior entre as aplicações; lista cheia (32); lista vazia ou nula; valor sujo não eleva |
| `test_atencao_nome` | `exposicao` | Os três nomes fixos; valor fora do enum vira "Esperado" |
| `test_json_atencao` | `exposicao` | A linha `atencao` comparada com a cadeia exata; rótulo vazio e hostil; buffer apertado; argumentos fora do domínio; nem os nomes nem as linhas contêm `vulner`, `insegur` ou `segur` |
| `test_fci_exemplo` | `resposta` | `sonda_fci_ler` extrai o rótulo (tag `50`) e o nome preferido (`9F12`) do FCI, aninhados em `6F`/`A5`; só o rótulo; sem `50` nem `9F12` nada é exposto; rótulo longo cortado em `SONDA_FCI_TXT-1` |
| `test_fci_hostil` | `resposta` | FCI com dado hostil: ponteiro nulo e vazio não derrubam, tamanho maior que o restante para sem estourar, bytes de controle saem saneados, aninhamento além do limite para sem recursão infinita |
| `test_json_exposto` | `relatorio` | A linha `exposto` comparada com a cadeia exata, com e sem `label`/`preferido`; buffer apertado (devolve 0, nada além do limite); estado inválido, AID nulo e FCI nulo recusados |
| `test_interpretacao_bloqueio_nao_e_falha_confirmada` | `interpretacao` | SELECT `9000` com rótulo e GPO `6986` em estado bloqueado vira `metadados_no_bloqueio`, com `falha_confirmada:false`; a linha `avaliacao` traz o sentido geral dos SW e nenhuma causa afirmada |
| `test_interpretacao_sem_resposta_e_gpo_aceito` | `interpretacao` | Sem resposta é inconclusivo; GPO `9000` com estrutura válida é processamento aceito, nunca falha confirmada; sentido de `6985` e `6A82` |
| `test_gpo_diagnostico_pedidos_zerados` | `gpo` | `sonda_montar_gpo_detalhado` conta itens, itens zerados e bytes do PDOL |
| `test_gpo_nao_tentado_explica_porque` | `interpretacao` | GPO não tentado guarda o motivo (por exemplo `pdol_invalido`) e ele sai em `gpo_pulo` |
| `test_pdol_detalha_tag_e_motivo_sem_gravar_valor` | `gpo, relatorio` | Cada item do PDOL sai com tag, comprimento e origem (`zerado_tag_sem_valor` e afins); a linha `pdol_item` não contém o valor |
| `test_pdol_detalhe_truncado_sinalizado` | `gpo` | PDOL com 13 itens detalha só 12 e marca `detalhe_truncado` |
| `test_ndef_uri_valida_e_mensagem` | `ndef_t4` | Aceita a URI padrão e esquema de aplicativo; recusa vazia, `http`, `intent`, quebra de linha e mais de 96 bytes; o registro NDEF URI é montado byte a byte |
| `test_ndef_type4_sequencia_e_leitura_completa` | `ndef_t4` | Leitura antes da seleção é recusada; a sequência SELECT do aplicativo, CC e NDEF responde `9000`; o CC declara escrita não permitida; `mensagem_completa` só depois de lido o arquivo inteiro |
| `test_ndef_type4_recusa_escrita_e_limites` | `ndef_t4` | UPDATE BINARY devolve `6986` sem alterar o arquivo e é contado; instrução desconhecida `6D00`; APDU malformado `6700`; destino pequeno devolve 0 |
| `test_ndef_nova_selecao_nao_soma_leituras_parciais` | `ndef_t4` | Duas metades lidas em seleções diferentes não contam como mensagem completa |
| `test_ndef_campo_desligado_exige_nova_selecao` | `ndef_t4` | Depois de o campo cair, ler sem selecionar de novo devolve `6985` |
| `test_ndef_observacao_nao_confirma_falha_sozinha` | `ndef_avaliacao` | Nenhuma observação do operador confirma falha; ação sem confirmação vira `candidato_a_validar`; sem leitura comprovada o achado é `inconclusivo` |
| `test_ndef_relatorio_marca_observacao_manual` | `relatorio` | A linha `ndef_ensaio` marca estado e observação como vindos do operador, escapa a URI, recusa buffer pequeno e, em estado pulado, sai com `realizado:false` e `estado_pulado` |
| `test_ndef_imagem_entrega_png_sem_escrita` | `ndef_t4` | Registro MIME `image/png` com PNG diferente por estado; estado inexistente recusado; leitura completa; escrita recusada com `6986` |
| `test_ndef_imagem_avaliacao_e_relatorio` | `ndef_avaliacao, relatorio` | Achados do modo imagem (visualizada sem gravação, vibração sem abertura, salva sem toque como `candidato_a_validar`, salva após toque) e a linha `ndef_ensaio` com `modo`, `mime` e `imagem` |

O que estes testes **não** cobrem: rádio, telas, cartão SD ou firmware. Eles verificam a montagem e as travas de SELECT e GPO, a etiqueta NDEF Type 4A em C puro, os resumos de resposta e a omissão de Track 2 no JSON. Os ensaios físicos das versões 0.5 a 0.7 confirmaram a leitura NDEF em um celular real, inclusive no fluxo por estado (ver [Estado atual](#11-situação-do-projeto)).

Se um teste falhar, não ajuste o teste para passar. Os testes de `comando`, `gpo` e `ndef_t4` são a prova dos limites fixos: uma mudança que os quebre é uma mudança nos limites e precisa ser decidida como tal.

### 9.2 Testes no Flipper (bancada)

> Estes passos são um roteiro para validar o aplicativo contra um alvo real. Onde dizem "esperado", é a hipótese a conferir no modelo em teste; registre o que for observado.

**Antes de começar**

- Use só aparelhos e cartões próprios. Para aparelho de outra pessoa, tenha a autorização dela antes; a confirmação na tela registra a sua responsabilidade, não substitui a autorização.
- Um alvo por vez, encostado no Flipper. Afaste outros cartões e celulares, inclusive a carteira no bolso.
- Rode antes os testes no computador (seção 9.1) e confirme os 42 passando.
- Anote a versão do firmware do Flipper e a do aplicativo (0.9.0). Confira o relógio do Flipper.
- Evite pular estados: um estado pulado não gera `medicao` nem `resumo` e não entra no nível de atenção.

**Passo 1: interface, sem alvo**

1. `ufbt launch` em `sonda-nfc/flipper/`.
2. Na Abertura, `^` abre a Ajuda; role até o fim; Back volta.
3. `OK`; no Consentimento, dê um toque curto em OK, depois segure por 1 segundo e solte.
4. Segure OK por 2 segundos; digite um rótulo; confira a tela "Estado 1 de 3".
5. `OK` sem nenhum alvo por perto; espere alguns segundos; Back.

Esperado: o toque curto e o segurar por 1 segundo **não** avançam; só 2 segundos avançam. Em "Medindo" sem alvo, a tela fica em "Encoste o celular e segure..." com o LED verde aceso e, depois de 6 segundos, passa a "Sem ativacao ainda. Pode nao responder."; o Back apaga o LED e volta à Instrução.

**Passo 2: cartão por aproximação próprio (primeira troca NFC)**

É aqui que a sequência de leitura é exercitada pela primeira vez. Começa-se por um cartão porque ele responde sempre do mesmo jeito, sem tela nem estado.

1. Nova sessão, rótulo `cartao-teste`.
2. Nos três estados, encoste o cartão e dê `OK` (o cartão não tem estados; mede-se três vezes a mesma coisa em vez de pular).
3. No Resultado, abra o Detalhe e anote o status de cada AID. Salve.

O que conferir primeiro, nesta ordem:

| Pergunta | Como ver |
|---|---|
| O alvo ativa? | "Medindo" sai de "Encoste o celular e segure..." e passa a mostrar `AID n/9` |
| A medição termina sozinha? | LED verde apaga, o Flipper vibra e aparece o próximo estado |
| Chega status? | No Detalhe aparecem códigos como `9000` e `6A82`, não só `sem` |
| O resultado se repete? | As três colunas da matriz coincidem; no relatório, as 3 repetições de cada AID coincidem |
| O relatório é gravado? | Tela "Relatorio salvo"; arquivo em `/ext/apps_data/sonda_nfc/relatorios/` |

Hipótese para um cartão de pagamento: `Diretorio pag.` responde, a bandeira do cartão provavelmente responde, e `Pix aprox.`, `NDEF`, `FIDO U2F/chave` e `YubiKey OTP` recusam. O nível sai "Vale investigar" porque o cartão respondeu nas três medições; para um cartão isso não quer dizer nada (ver [Níveis de atenção](#níveis-de-atenção)).

Se nada ativar ou tudo sair `.`: anote a posição do cartão, tente outras posições na traseira do Flipper e registre. Isso é resultado da validação tanto quanto o sucesso. **Não mexa na trava do SELECT para "fazer funcionar".**

Confira também: retirar o cartão no meio da medição (os SELECTs restantes devem sair como sem resposta e a medição deve terminar) e apertar Back durante a medição (o LED deve apagar).

**Passo 3: o Android próprio, desbloqueado**

1. Nova sessão; no estado 1, celular desbloqueado e tela acesa; encoste e `OK`.
2. Anote, à parte, **o que apareceu na tela do celular**. O aplicativo ainda não registra isso.
3. Para este passo exploratório, pode-se parar aqui com Back; não salve como resultado.

Aqui não há resultado esperado: é isto que a sonda mede. Selecionar o identificador do Pix ou de pagamento pode fazer a carteira abrir ou mostrar um aviso de erro; isso é esperado e não move dinheiro (ver [seção 10](#10-limitações-e-pendências)).

**Passo 4: sessão completa nos três estados**

1. Nova sessão; confirme; digite o rótulo (modelo e versão do sistema).
2. Para cada estado, ponha o celular no estado, **confira com os olhos**, encoste e só então dê `OK`. Mantenha encostado até a vibração:
   - desbloqueado;
   - bloqueado com a tela acesa;
   - tela apagada.
3. No Resultado, percorra o Detalhe de cada AID; depois `OK` para salvar.
4. Copie o relatório do cartão SD.

O que anotar sobre cada ensaio:

| Item | Por quê |
|---|---|
| Modelo, versão do sistema, aplicativo de carteira e versão | O resultado só vale para essa combinação |
| A matriz estado × AID e o nível de atenção | É o resultado |
| O código de status por estado (Detalhe) e por repetição (relatório) | Distingue formas diferentes de recusa |
| O que apareceu na tela do celular em cada estado | Efeito colateral conhecido; o app não registra |
| Repetições que divergiram entre si | Indício de posicionamento ou de comportamento instável |
| Posição do celular em relação ao Flipper | A antena do celular não fica no mesmo lugar em todo modelo |
| Se a tela do celular acendeu ao encostar no estado "tela apagada" | Se acendeu, o estado medido talvez não tenha sido o pretendido |

**Passo 5: repetir a sessão**

Refaça a sessão inteira no mesmo aparelho (o nome do arquivo leva os segundos, então a sessão anterior não é sobrescrita) e compare as duas matrizes. Elas devem coincidir; toda diferença é anotada, não descartada.

**Passo 6: alvo de resposta conhecida (quando existir)**

O desenho prevê usar o protótipo Confere Pix deste mesmo repositório como alvo que responde ao identificador do Pix de forma conhecida. Depende de esse protótipo estar pronto.

**Passo 7: ensaios de etiqueta**

Repita os três estados nos modos Etiqueta URI (`v` na Abertura) e Etiqueta imagem (`→`), seguindo o [Ensaio de etiqueta NDEF](#ensaio-de-etiqueta-ndef). Em cada estado, anote o que a tela do celular mostrou antes de qualquer toque e escolha o efeito correspondente no Flipper. `mensagem_completa:false` significa que a leitura não foi comprovada naquele encosto, não que o aparelho recusou a etiqueta.

**Como relatar o que foi medido**

Escreva o que foi observado: estado, AID, código de status, número de repetições e o nível de atenção, com o vocabulário do programa. Não escreva conclusão sobre o aparelho. Um "respondeu" com a tela apagada é uma observação que pede investigação; deve ser descrito como exposição observada, não como demonstração de pagamento sem autenticação.

## 10. Limitações e pendências

### Limitações do método

- **"Respondeu" não é "vulnerável".** A sonda não testa a autorização de pagamento, de abertura nem de autenticação.
- **Só o que está no catálogo.** Uma aplicação cujo AID não esteja entre os embutidos nem no `aids.txt` não aparece, mesmo que exista e responda.
- **O estado da tela é informado pelo operador.** O Flipper não tem como saber se o celular está bloqueado ou com a tela apagada. Com Android ligado por USB, `tools/android_bancada.py` registra amostras independentes do estado; ainda é necessário conferir se o intervalo cobriu a medição NFC inteira.
- **O modelo é o rótulo digitado.** O aplicativo não identifica o aparelho pelo NFC. O UID de um celular costuma ser aleatório e não o identifica.
- **O modo Leitor cobre só ISO 14443-4A.** Uma aplicação que só atenda por tipo B ou F não aparece na varredura de AIDs. O modo Identificar pode reconhecer sua tecnologia, mas não testa seus comandos de aplicação.
- **Resultado negativo pode ser posicionamento.** "Sem resposta" não prova que nada responde.
- **As 3 repetições acontecem num único encosto.** O leitor reativa o alvo entre elas, mas o aparelho não é reposicionado. Elas separam resposta instável de resposta estável, mas não detectam um encosto ruim desde o início. Para isso, repita a sessão (passo 5).
- **Respostas de um quadro só.** O encadeamento de blocos do firmware é incompleto. O SELECT e sua resposta cabem num quadro; um diretório maior que isso apareceria incompleto.
- **Diretório limitado.** Até 8 aplicativos listados, rótulos de até 16 caracteres, até 4 níveis de aninhamento. Passando disso, a linha sai com `truncado: true`.
- **Texto só em ASCII.** Acentos em rótulos viram `?` no relatório.
- **A posse não é verificada.** A confirmação na tela registra a responsabilidade do operador; o aplicativo não tem como conferir de quem é o aparelho.
- **Efeito colateral conhecido.** Selecionar um identificador de pagamento e enviar GPO pode fazer a carteira do celular abrir ou mostrar um aviso de erro. Anote o comportamento observado; a sonda não conclui pagamento.
- **Vale só para o que foi medido.** Cada resultado se aplica apenas à combinação de modelo, versão de sistema e carteira usada na medição.

### Pendências conhecidas no código

Reduções conscientes em relação ao desenho original. Nenhuma afrouxa um limite fixo.

- **Cobertura de bancada estreita.** A sequência de `sonda_scan.c` foi exercitada contra Android; outros modelos, versões de sistema e carteiras ainda não foram medidos, e falta um alvo de resposta conhecida.
- **Observáveis limitados ao modo Leitor.** UID, ATQA e SAK são registrados por ativação ISO 14443-4A; o modo Identificar não os captura, e o ATS não é lido.
- **Sem tempo limite na tela "Medindo".** Depois de 6 segundos ela avisa "Sem ativacao ainda", mas espera o alvo até o Back ou o `OK`.
- **Lista do diretório só no arquivo**, não na tela.
- **Sem registro do que apareceu na tela do celular.** O que a carteira mostra ao ser selecionada não é gravado. A linha `nota` já é gravada, mas só para um caso fixo (alvo reagiu ao campo sem ativar a camada 4A), não para anotar a tela do celular.
- **O nível de atenção não aparece na tela.** O Resultado lista os AIDs que responderam e o estado mais restrito de cada um; o nível por AID só sai na linha `atencao`, e o nível da sessão e o AID que o motivou são calculados (`nivel_sessao`, `nivel_pior_aid`) mas não são mostrados nem gravados.
- **Back no Resultado descarta a sessão sem pedir confirmação.**
- **Relatório gravado só ao final**, por ação do operador; uma sessão interrompida não deixa arquivo.
- **Mesmo rótulo no mesmo segundo sobrescreve** o relatório anterior do mesmo modo.
- **`aids.txt` lido só até 1023 bytes**, e a contagem de linhas recusadas não é mostrada.
- **`ndef-uri.txt` inválido é ignorado em silêncio.** A instrução do ensaio mostra só "URI: arquivo proprio" ou "URI: example.invalid", sem dizer por que o arquivo foi recusado.
- **Sem menu de relatórios** no aparelho: os arquivos são lidos pelo computador ou pelo navegador de arquivos do Flipper.

## 11. Situação do projeto

| Parte | Conteúdo | Situação |
|---|---|---|
| Biblioteca | `flipper/lib/sonda/`: identificação, SELECT, GPO, NDEF Type 4A, catálogo, classificação, diretório, FCI, interpretação, relatório, níveis de atenção, texto saneado | Pronta e coberta por 46 testes no computador |
| Toolchain | `ufbt` com o SDK do Momentum dev (`d3f89dfe`) | Montado |
| Aplicativo | `application.fam`, telas e fluxo guiado, identificador, leitor e emulador NFC, relatório no cartão SD | Versão 0.9.0; compila com `ufbt` (APPCHK Target 7, API 87.1), instala e abre por USB |
| Teste Leitor NFC | `flipper/uid_tester/`, gerador de UIDs e estimador de ritmo | Versão 0.2.1; compila com `ufbt`, instala e abre por USB; ensaio sem leitor conferiu o relatório, ainda falta validação com respostas de uma fechadura de teste |
| Cobertura de bancada | Leitor, etiqueta URI e etiqueta imagem | Exercitados contra Android; faltam outros modelos, versões de sistema, carteiras e um alvo de resposta conhecida |

Os quatro modos — Identificar, Leitor, Etiqueta URI e Etiqueta imagem — estão implementados e compilados, com as travas de SELECT e GPO verificadas por teste. O modo Identificar ainda não foi exercitado com uma coleção de tags de tecnologias diferentes. A sonda não emite veredito de segurança; ela registra o que o alvo respondeu, com os limites descritos nas seções [2](#2-o-que-mede-e-o-que-não-mede) e [10](#10-limitações-e-pendências).

### Estrutura de arquivos

```
sonda-nfc/
├── README.md                     este arquivo
├── assets/                       as três marcas PNG do modo imagem (flipper-marca-estado-N.png)
├── platformio.ini                só [env:native], para os testes
├── tools/android_bancada.py      amostras do estado do Android via ADB
├── tools/padroes.py              C17 para a biblioteca, C++17 para os testes
├── tools/tests/                 testes do gerador de UIDs e do ritmo
├── test/test_android_bancada.py testes do monitor ADB
├── test/test_sonda/
│   └── test_sonda.cpp            testes Unity (46 casos)
└── flipper/
    ├── application.fam           manifesto do aplicativo (appid sonda_nfc, versão 0.9.0)
    ├── sonda_nfc.png             ícone da Sonda NFC
    ├── sonda_ident.c             scanner de protocolos NFC
    ├── sonda_nfc.c               telas, fluxo, níveis de atenção, relatório
    ├── sonda_scan.c              leitor NFC; SELECT seguido de GPO para pagamento
    ├── sonda_ndef.c              emulador de etiqueta Type 4A de leitura apenas
    ├── sonda_nfc_i.h             contexto do aplicativo e modelo de dados
    ├── dist/                     saída local do ufbt (sonda_nfc.fap)
    ├── uid_tester/               aplicativo Teste Leitor NFC
    │   ├── application.fam        manifesto (appid uid_tester, versão 0.2.1)
    │   ├── uid_tester.c          interface, emulação NFC e relatório
    │   ├── uid_candidates.{h,c}  geração e confirmação de candidatos
    │   ├── reader_rhythm.{h,c}   estimador do tempo de apresentação
    │   ├── uid_tester.png        ícone do aplicativo
    │   └── dist/                 saída local do ufbt (uid_tester.fap)
    └── lib/sonda/
        ├── comando.{h,c}         monta e confere o SELECT
        ├── gpo.{h,c}             PDOL, montagem e conferência do GPO, resumo da resposta
        ├── ndef_t4.{h,c}         arquivo NDEF e resposta aos APDUs de leitura
        ├── ndef_marca_png.h      as três imagens PNG embutidas, uma por estado
        ├── ndef_avaliacao.{h,c}  distingue telemetria e observação do operador
        ├── interpretacao.{h,c}   explica observações, recusas e limites do veredito
        ├── aids.{h,c}            catálogo embutido e interpretação de aids.txt
        ├── resposta.{h,c}        classificação do status, leitura do diretório e do FCI/dado exposto (TLV)
        ├── relatorio.{h,c}       resumo, nome de arquivo e linhas JSON
        ├── exposicao.{h,c}       níveis de atenção e linha "atencao"
        └── texto.{h,c}           saneamento para tela e arquivo
```

## Guia do Teste Leitor NFC

Este segundo app ensaia se **um leitor MIFARE Classic 1K de teste** reage ou concede acesso com base apenas no UID. Ele apresenta UIDs **sintéticos de 4 bytes**, gerados no próprio Flipper em sequência ou por gerador pseudoaleatório. Não lê credenciais salvas, não tenta chaves ou senhas e não emula o conteúdo dos setores MIFARE Classic. Uma ativação NFC ou um bip não confirma abertura: essa observação é marcada pelo operador.

### Instalação e operação

Com `ufbt` configurado para o firmware Momentum conectado:

```sh
cd flipper/uid_tester
ufbt
ufbt launch
```

O arquivo gerado é `flipper/uid_tester/dist/uid_tester.fap`; no Flipper, abra **Apps → NFC → Teste Leitor NFC**. O app instalado fica em `/ext/apps/NFC/uid_tester.fap`.

1. Na tela inicial, `←`/`→` escolhem **Sequência** ou **Aleatório**; `↑`/`↓` escolhem `Auto`, 250 ms, 500 ms, 1 s ou 2 s. `OK` continua.
2. Em **Sequência**, escolha o UID inicial: `←`/`→` movem o cursor pelos oito dígitos hexadecimais; `↑`/`↓` alteram o dígito. `OK` inicia. Em **Aleatório**, `OK` na tela inicial já inicia a sessão.
3. Durante a apresentação, `↓` marca uma reação observada (como um bip), `→` avança imediatamente e `←` ou **Back** pausam. `OK` marca que o operador observou **abertura**.
4. Após marcar abertura, `←`/`→` escolhem o UID atual ou anterior como hipótese; `OK` o reapresenta sozinho. Na repetição, `OK` registra nova abertura, `→` registra negativa e **Back** cancela essa repetição.
5. Na pausa, `OK` retoma o mesmo UID; **Back** salva o relatório. Depois de salvar, **Back** sai. A sessão limita-se a **256 tentativas**.

No modo **Auto**, o primeiro UID permanece por 2 s para observar um ciclo lento. Nos seguintes, um estimador usa os tempos até quadros recebidos e intervalos entre desligamentos de campo para escolher um alvo entre **250 ms e 2 s**. Sem amostras NFC úteis, usa 250 ms. As opções fixas mantêm o mesmo intervalo para todos os UIDs. Isso automatiza o **ritmo** do ensaio; não é um modelo de ML que prevê UIDs aceitos.

### Relatório e interpretação

Cada sessão salva um `.txt` em `/ext/apps_data/uid_tester/` no cartão SD. O arquivo registra modo, seed, quantidade de tentativas, tempo final, número de amostras e eventos NFC perdidos. Por tentativa, registra UID apresentado, início, alvos de tempo inicial e final, número de apresentações, duração ativa somada, categorias de eventos, reação marcada e resultados das repetições. Pausar e retomar conta como duas apresentações do mesmo UID.

O relatório é **evidência do ensaio, não veredito automático**. Uma abertura marcada precisa ser repetida com o UID isolado; uma reação não comprova acesso. Sem abertura, não se pode concluir que o leitor é seguro: existem cerca de 4,3 bilhões de UIDs de 4 bytes, e muitos leitores exigem autenticação ou dados além do UID. Sem uma base rotulada com resultados aceito/negado da instalação, o app não treina nem apresenta predição de acesso por ML. A adaptação do tempo com respostas reais ainda depende de um ensaio com leitor autorizado.

## Publicação segura

O `.gitignore` exclui `docs/` por completo, além de artefatos de compilação, relatórios, arquivos `.nfc`, arquivos locais de configuração e materiais em `engagements/`. Isso protege arquivos **não rastreados**; não retira segredos já adicionados ao Git nem apaga histórico remoto. Antes de publicar, confira **os nomes e o conteúdo do que está preparado para commit** com `git diff --cached --name-only` e `git diff --cached`; interrompa a publicação se `docs/` aparecer na lista. Não inclua UIDs reais, chaves de tags, PINs, tokens, relatórios de aparelhos ou identificadores de pessoas. Os UIDs e AIDs constantes em testes de unidade são dados sintéticos ou identificadores públicos de protocolo.

O comportamento documentado aqui é o do código neste repositório.

## Licença

MIT. O texto completo está em [LICENSE](LICENSE).
