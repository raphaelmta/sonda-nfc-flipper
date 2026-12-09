#include <unity.h>

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <initializer_list>
#include <string>
#include <vector>

#include "aids.h"
#include "comando.h"
#include "exposicao.h"
#include "gpo.h"
#include "identificacao.h"
#include "interpretacao.h"
#include "ndef_t4.h"
#include "ndef_avaliacao.h"
#include "relatorio.h"
#include "resposta.h"
#include "texto.h"

static const uint8_t AID_PIX[] = {0xA0, 0x00, 0x00, 0x09, 0x40, 0xBC, 0xB0, 0x00};
static const uint8_t AID_DIRETORIO[] = {'2', 'P', 'A', 'Y', '.', 'S', 'Y',
                                        'S', '.', 'D', 'D', 'F', '0', '1'};
static const uint8_t AID_NDEF[] = {0xD2, 0x76, 0x00, 0x00, 0x85, 0x01, 0x01};
// Tamanho do catálogo embutido: os acréscimos do aids.txt começam neste índice.
static const size_t EMB = SONDA_AIDS_EMBUTIDOS;

void setUp() {}
void tearDown() {}

// ---------------------------------------------------------------- comando

void test_select_pix() {
  const uint8_t esperado[] = {0x00, 0xA4, 0x04, 0x00, 0x08, 0xA0, 0x00,
                              0x00, 0x09, 0x40, 0xBC, 0xB0, 0x00, 0x00};
  uint8_t out[SONDA_SELECT_MAX];
  size_t n = sonda_montar_select(AID_PIX, sizeof AID_PIX, out, sizeof out);
  TEST_ASSERT_EQUAL_UINT(sizeof esperado, n);
  TEST_ASSERT_EQUAL_HEX8_ARRAY(esperado, out, sizeof esperado);
}

void test_select_limites() {
  uint8_t aid[17];
  for (size_t i = 0; i < sizeof aid; i++) aid[i] = static_cast<uint8_t>(0xA0 + i);
  uint8_t out[SONDA_SELECT_MAX + 2];
  uint8_t intacto[sizeof out];
  memset(intacto, 0xEE, sizeof intacto);

  memset(out, 0xEE, sizeof out);
  TEST_ASSERT_EQUAL_UINT(0, sonda_montar_select(aid, 0, out, sizeof out));
  TEST_ASSERT_EQUAL_UINT(0, sonda_montar_select(aid, 4, out, sizeof out));
  TEST_ASSERT_EQUAL_UINT(0, sonda_montar_select(aid, 17, out, sizeof out));
  TEST_ASSERT_EQUAL_UINT(0, sonda_montar_select(aid, 255, out, sizeof out));
  TEST_ASSERT_EQUAL_UINT(0, sonda_montar_select(aid, 256 + 8, out, sizeof out));
  TEST_ASSERT_EQUAL_UINT(0, sonda_montar_select(nullptr, 8, out, sizeof out));
  TEST_ASSERT_EQUAL_UINT(0, sonda_montar_select(aid, 8, nullptr, sizeof out));
  TEST_ASSERT_EQUAL_HEX8_ARRAY(intacto, out, sizeof out);

  TEST_ASSERT_EQUAL_UINT(11, sonda_montar_select(aid, 5, out, sizeof out));
  TEST_ASSERT_EQUAL_HEX8(0x05, out[4]);
  TEST_ASSERT_EQUAL_HEX8_ARRAY(aid, out + 5, 5);
  TEST_ASSERT_EQUAL_HEX8(0x00, out[10]);
  TEST_ASSERT_EQUAL_HEX8(0xEE, out[11]);  // nada além do comando

  memset(out, 0xEE, sizeof out);
  TEST_ASSERT_EQUAL_UINT(22, sonda_montar_select(aid, 16, out, sizeof out));
  TEST_ASSERT_EQUAL_UINT(SONDA_SELECT_MAX, 22);
  TEST_ASSERT_EQUAL_HEX8(0x10, out[4]);
  TEST_ASSERT_EQUAL_HEX8_ARRAY(aid, out + 5, 16);
  TEST_ASSERT_EQUAL_HEX8(0x00, out[21]);
  TEST_ASSERT_EQUAL_HEX8(0xEE, out[22]);

  // Destino pequeno: de zero até um byte a menos que o necessário.
  memset(out, 0xEE, sizeof out);
  for (size_t max = 0; max < 14; max++)
    TEST_ASSERT_EQUAL_UINT(0, sonda_montar_select(AID_PIX, sizeof AID_PIX, out, max));
  TEST_ASSERT_EQUAL_HEX8_ARRAY(intacto, out, sizeof out);
  TEST_ASSERT_EQUAL_UINT(14, sonda_montar_select(AID_PIX, sizeof AID_PIX, out, 14));
}

// Um SELECT válido do Pix, para alterar um byte por vez.
static size_t select_pix(uint8_t* out, size_t max) {
  return sonda_montar_select(AID_PIX, sizeof AID_PIX, out, max);
}

void test_permitido_so_select_por_aid() {
  uint8_t cmd[SONDA_SELECT_MAX + 4];
  uint8_t aid[SONDA_AID_MAX];
  for (size_t i = 0; i < sizeof aid; i++) aid[i] = static_cast<uint8_t>(i + 1);

  // Toda saída de sonda_montar_select passa, em todos os tamanhos de AID.
  for (size_t aid_n = SONDA_AID_MIN; aid_n <= SONDA_AID_MAX; aid_n++) {
    size_t n = sonda_montar_select(aid, aid_n, cmd, sizeof cmd);
    TEST_ASSERT_TRUE(sonda_comando_permitido(cmd, n));
  }
  size_t n = select_pix(cmd, sizeof cmd);
  TEST_ASSERT_TRUE(sonda_comando_permitido(cmd, n));

  // Outros comandos, com o resto igual a um SELECT válido.
  const uint8_t outros[][4] = {
      {0x00, 0xD6, 0x00, 0x00},  // UPDATE BINARY: grava a mensagem de pagamento
      {0x00, 0xD6, 0x04, 0x00},
      {0x00, 0xB0, 0x00, 0x00},  // READ BINARY
      {0x00, 0xB2, 0x01, 0x0C},  // READ RECORD
      {0x80, 0xA8, 0x00, 0x00},  // GET PROCESSING OPTIONS
      {0x80, 0xAE, 0x80, 0x00},  // GENERATE AC
      {0x80, 0xCA, 0x9F, 0x17},  // GET DATA
      {0x00, 0xA4, 0x00, 0x00},  // SELECT por identificador de arquivo
      {0x00, 0xA4, 0x00, 0x0C},
      {0x00, 0xA4, 0x04, 0x0C},  // SELECT por AID sem pedir resposta
      {0x00, 0xA4, 0x04, 0x02},  // SELECT da próxima ocorrência
      {0x00, 0xA4, 0x02, 0x00},
      {0x80, 0xA4, 0x04, 0x00},  // CLA diferente de 00
      {0x01, 0xA4, 0x04, 0x00},  // canal lógico 1
      {0x0C, 0xA4, 0x04, 0x00},  // mensagem protegida
      {0x90, 0xA4, 0x04, 0x00},
      {0xFF, 0xA4, 0x04, 0x00},
  };
  for (const auto& cab : outros) {
    n = select_pix(cmd, sizeof cmd);
    memcpy(cmd, cab, 4);
    TEST_ASSERT_FALSE(sonda_comando_permitido(cmd, n));
  }

  // Comandos de verdade, na forma em que apareceriam.
  const uint8_t update_binary[] = {0x00, 0xD6, 0x00, 0x00, 0x05, 1, 2, 3, 4, 5};
  const uint8_t read_binary[] = {0x00, 0xB0, 0x00, 0x00, 0x0F};
  const uint8_t read_record[] = {0x00, 0xB2, 0x01, 0x0C, 0x00};
  const uint8_t gpo[] = {0x80, 0xA8, 0x00, 0x00, 0x02, 0x83, 0x00, 0x00};
  const uint8_t gen_ac[] = {0x80, 0xAE, 0x80, 0x00, 0x04, 1, 2, 3, 4, 0x00};
  const uint8_t get_data[] = {0x80, 0xCA, 0x9F, 0x17, 0x00};
  const uint8_t select_arquivo[] = {0x00, 0xA4, 0x00, 0x0C, 0x02, 0xE1, 0x03};
  TEST_ASSERT_FALSE(sonda_comando_permitido(update_binary, sizeof update_binary));
  TEST_ASSERT_FALSE(sonda_comando_permitido(read_binary, sizeof read_binary));
  TEST_ASSERT_FALSE(sonda_comando_permitido(read_record, sizeof read_record));
  TEST_ASSERT_FALSE(sonda_comando_permitido(gpo, sizeof gpo));
  TEST_ASSERT_FALSE(sonda_comando_permitido(gen_ac, sizeof gen_ac));
  TEST_ASSERT_FALSE(sonda_comando_permitido(get_data, sizeof get_data));
  TEST_ASSERT_FALSE(sonda_comando_permitido(select_arquivo, sizeof select_arquivo));

  // Lc diferente do tamanho real, para menos e para mais.
  n = select_pix(cmd, sizeof cmd);
  cmd[4] = 0x07;
  TEST_ASSERT_FALSE(sonda_comando_permitido(cmd, n));
  cmd[4] = 0x09;
  TEST_ASSERT_FALSE(sonda_comando_permitido(cmd, n));
  cmd[4] = 0x00;
  TEST_ASSERT_FALSE(sonda_comando_permitido(cmd, n));
  cmd[4] = 0xFF;
  TEST_ASSERT_FALSE(sonda_comando_permitido(cmd, n));

  // Sem o Le final (o último byte do AID do Pix é 00, então só o tamanho denuncia).
  n = select_pix(cmd, sizeof cmd);
  TEST_ASSERT_FALSE(sonda_comando_permitido(cmd, n - 1));
  // Le diferente de 00.
  cmd[n - 1] = 0x01;
  TEST_ASSERT_FALSE(sonda_comando_permitido(cmd, n));
  cmd[n - 1] = 0xFF;
  TEST_ASSERT_FALSE(sonda_comando_permitido(cmd, n));

  // Com byte a mais: um segundo comando não pode pegar carona.
  n = select_pix(cmd, sizeof cmd);
  cmd[n] = 0x00;
  TEST_ASSERT_FALSE(sonda_comando_permitido(cmd, n + 1));
  cmd[4] = 0x09;  // nem com o Lc ajustado para engolir o byte: o Le some
  cmd[n] = 0x01;
  TEST_ASSERT_FALSE(sonda_comando_permitido(cmd, n + 1));

  // AID fora de 5..16 bytes, mesmo com a forma coerente.
  const uint8_t aid4[] = {0x00, 0xA4, 0x04, 0x00, 0x04, 1, 2, 3, 4, 0x00};
  TEST_ASSERT_FALSE(sonda_comando_permitido(aid4, sizeof aid4));
  uint8_t aid17[5 + 17 + 1] = {0x00, 0xA4, 0x04, 0x00, 0x11};
  TEST_ASSERT_FALSE(sonda_comando_permitido(aid17, sizeof aid17));
  const uint8_t sem_aid[] = {0x00, 0xA4, 0x04, 0x00, 0x00};
  TEST_ASSERT_FALSE(sonda_comando_permitido(sem_aid, sizeof sem_aid));
  TEST_ASSERT_FALSE(sonda_comando_permitido(sem_aid, 4));  // só o cabeçalho

  // Lc estendido (00 + dois bytes de tamanho) não é a forma aceita.
  const uint8_t estendido[] = {0x00, 0xA4, 0x04, 0x00, 0x00, 0x00, 0x08, 0xA0, 0x00, 0x00,
                               0x09, 0x40, 0xBC, 0xB0, 0x00, 0x00, 0x00};
  TEST_ASSERT_FALSE(sonda_comando_permitido(estendido, sizeof estendido));

  // Vazio e nulo.
  n = select_pix(cmd, sizeof cmd);
  TEST_ASSERT_FALSE(sonda_comando_permitido(cmd, 0));
  TEST_ASSERT_FALSE(sonda_comando_permitido(nullptr, 0));
  TEST_ASSERT_FALSE(sonda_comando_permitido(nullptr, n));

  // Todo prefixo de um comando válido é recusado.
  for (size_t corte = 0; corte < n; corte++)
    TEST_ASSERT_FALSE(sonda_comando_permitido(cmd, corte));
}

// Conferência da forma escrita de outro jeito, para não repetir a lógica testada.
static bool forma_exata(const uint8_t* b, size_t n) {
  for (size_t lc = 5; lc <= 16; lc++) {
    if (n != lc + 6) continue;
    return b[0] == 0x00 && b[1] == 0xA4 && b[2] == 0x04 && b[3] == 0x00 && b[4] == lc &&
           b[n - 1] == 0x00;
  }
  return false;
}

static uint32_t estado_rng = 0x50DA2026u;
static uint32_t sorteio() {  // xorshift32: mesma sequência em qualquer máquina
  estado_rng ^= estado_rng << 13;
  estado_rng ^= estado_rng >> 17;
  estado_rng ^= estado_rng << 5;
  return estado_rng;
}

void test_permitido_varredura() {
  uint8_t cmd[40];

  // Os 256 valores de cada byte do cabeçalho: só o valor do SELECT passa.
  const uint8_t certo[4] = {0x00, 0xA4, 0x04, 0x00};
  for (size_t pos = 0; pos < 4; pos++) {
    for (unsigned v = 0; v < 256; v++) {
      size_t n = select_pix(cmd, sizeof cmd);
      cmd[pos] = static_cast<uint8_t>(v);
      TEST_ASSERT_EQUAL(v == certo[pos], sonda_comando_permitido(cmd, n));
    }
  }
  // Os 256 valores de Lc e de Le.
  for (unsigned v = 0; v < 256; v++) {
    size_t n = select_pix(cmd, sizeof cmd);
    cmd[4] = static_cast<uint8_t>(v);
    TEST_ASSERT_EQUAL(v == 8, sonda_comando_permitido(cmd, n));
    n = select_pix(cmd, sizeof cmd);
    cmd[n - 1] = static_cast<uint8_t>(v);
    TEST_ASSERT_EQUAL(v == 0, sonda_comando_permitido(cmd, n));
  }

  // Buffers aleatórios. Bytes soltos quase nunca chegam perto da forma certa,
  // então três em cada quatro partem de um cabeçalho válido com defeitos sorteados.
  unsigned aceitos = 0, recusados_quase = 0;
  for (int i = 0; i < 100000; i++) {
    size_t n = sorteio() % (sizeof cmd + 1);
    for (size_t j = 0; j < sizeof cmd; j++) cmd[j] = static_cast<uint8_t>(sorteio());
    bool quase = (sorteio() % 4) != 0;
    if (quase) {
      cmd[0] = 0x00, cmd[1] = 0xA4, cmd[2] = 0x04, cmd[3] = 0x00;
      if (sorteio() % 2) cmd[4] = static_cast<uint8_t>(n >= 6 ? n - 6 : 0);
      if (n > 0 && sorteio() % 2) cmd[n - 1] = 0x00;
      if (sorteio() % 8 == 0) cmd[sorteio() % 4] = static_cast<uint8_t>(sorteio());
    }
    bool aceito = sonda_comando_permitido(cmd, n);
    TEST_ASSERT_EQUAL(forma_exata(cmd, n), aceito);
    if (aceito) aceitos++;
    else if (quase) recusados_quase++;
  }
  // A varredura só vale se exercitou os dois lados.
  TEST_ASSERT_GREATER_THAN_UINT(1000, aceitos);
  TEST_ASSERT_GREATER_THAN_UINT(1000, recusados_quase);
}

// ------------------------------------------------------------------- aids

static void confere_aid(const SondaAid& a, const uint8_t* aid, size_t n, const char* rotulo) {
  TEST_ASSERT_EQUAL_UINT(n, a.aid_n);
  TEST_ASSERT_EQUAL_HEX8_ARRAY(aid, a.aid, n);
  TEST_ASSERT_EQUAL_STRING(rotulo, a.rotulo);
}

static void acrescentar(SondaLista* l, const std::string& texto) {
  sonda_lista_acrescentar(l, texto.data(), texto.size());
}

void test_lista_embutida() {
  SondaLista l;
  memset(&l, 0xEE, sizeof l);
  sonda_lista_embutida(&l);
  const uint8_t pse[] = {'1', 'P', 'A', 'Y', '.', 'S', 'Y', 'S', '.', 'D', 'D', 'F', '0', '1'};
  const uint8_t visa[] = {0xA0, 0x00, 0x00, 0x00, 0x03, 0x10, 0x10};
  const uint8_t mastercard[] = {0xA0, 0x00, 0x00, 0x00, 0x04, 0x10, 0x10};
  const uint8_t amex[] = {0xA0, 0x00, 0x00, 0x00, 0x25, 0x01};
  const uint8_t fido[] = {0xA0, 0x00, 0x00, 0x06, 0x47, 0x2F, 0x00, 0x01};
  const uint8_t yubi_otp[] = {0xA0, 0x00, 0x00, 0x05, 0x27, 0x20, 0x01};
  TEST_ASSERT_EQUAL_UINT(9, l.n);
  TEST_ASSERT_EQUAL_UINT(9, SONDA_AIDS_EMBUTIDOS);
  TEST_ASSERT_EQUAL_UINT(32, SONDA_AIDS_MAX);
  TEST_ASSERT_EQUAL_UINT(0, l.recusadas);
  confere_aid(l.itens[0], AID_PIX, sizeof AID_PIX, "Pix aprox.");
  confere_aid(l.itens[1], AID_DIRETORIO, sizeof AID_DIRETORIO, "Diretorio pag.");
  confere_aid(l.itens[2], pse, sizeof pse, "Dir. pag. contato");
  confere_aid(l.itens[3], visa, sizeof visa, "Visa");
  confere_aid(l.itens[4], mastercard, sizeof mastercard, "Mastercard");
  confere_aid(l.itens[5], amex, sizeof amex, "Amex");
  confere_aid(l.itens[6], AID_NDEF, sizeof AID_NDEF, "NDEF");
  confere_aid(l.itens[7], fido, sizeof fido, "FIDO U2F/chave");
  confere_aid(l.itens[8], yubi_otp, sizeof yubi_otp, "YubiKey OTP");

  // Cada entrada: AID de 5 a 16 bytes, rótulo não vazio, curto e já saneado
  // (só ASCII imprimível), e nenhum AID repetido.
  for (size_t i = 0; i < l.n; i++) {
    const SondaAid& a = l.itens[i];
    TEST_ASSERT_GREATER_OR_EQUAL_UINT(SONDA_AID_MIN, a.aid_n);
    TEST_ASSERT_LESS_OR_EQUAL_UINT(SONDA_AID_MAX, a.aid_n);
    size_t tam = strnlen(a.rotulo, sizeof a.rotulo);
    TEST_ASSERT_GREATER_THAN_UINT(0, tam);
    TEST_ASSERT_LESS_THAN_UINT(SONDA_ROTULO_MAX, tam);
    char limpo[SONDA_ROTULO_MAX];
    sonda_texto_limpo(a.rotulo, tam, limpo, sizeof limpo);
    TEST_ASSERT_EQUAL_STRING(limpo, a.rotulo);
    TEST_ASSERT_NULL(strchr(a.rotulo, '?'));
    for (size_t j = tam; j < sizeof a.rotulo; j++) TEST_ASSERT_EQUAL_CHAR('\0', a.rotulo[j]);
    for (size_t j = a.aid_n; j < sizeof a.aid; j++) TEST_ASSERT_EQUAL_HEX8(0, a.aid[j]);
    for (size_t j = 0; j < i; j++)
      TEST_ASSERT_FALSE(l.itens[j].aid_n == a.aid_n && memcmp(l.itens[j].aid, a.aid, a.aid_n) == 0);
  }

  // Toda entrada embutida gera um comando que a conferência aceita.
  for (size_t i = 0; i < l.n; i++) {
    uint8_t cmd[SONDA_SELECT_MAX];
    size_t n = sonda_montar_select(l.itens[i].aid, l.itens[i].aid_n, cmd, sizeof cmd);
    TEST_ASSERT_TRUE(sonda_comando_permitido(cmd, n));
  }
  sonda_lista_embutida(nullptr);  // não pode derrubar
}

void test_lista_arquivo() {
  // Visa e Mastercard agora são embutidos; os acréscimos usam AIDs que não
  // estão no catálogo (Maestro e Visa Electron).
  const uint8_t maestro[] = {0xA0, 0x00, 0x00, 0x00, 0x04, 0x30, 0x60};
  const uint8_t electron[] = {0xA0, 0x00, 0x00, 0x00, 0x03, 0x20, 0x10};
  const uint8_t amex[] = {0xA0, 0x00, 0x00, 0x00, 0x25, 0x01, 0x01};
  const uint8_t elo[] = {0xA0, 0x00, 0x00, 0x06, 0x51, 0x10, 0x10};
  SondaLista l;

  // Entrada válida, comentário, linha em branco, minúsculas e espaços em volta.
  sonda_lista_embutida(&l);
  acrescentar(&l, "# cartoes\n"
                  "\n"
                  "A0000000043060 Maestro\n"
                  "  a0000000032010 \t  Electron credito  \n"
                  "   # recuado\n");
  TEST_ASSERT_EQUAL_UINT(EMB + 2, l.n);
  TEST_ASSERT_EQUAL_UINT(0, l.recusadas);
  confere_aid(l.itens[EMB], maestro, sizeof maestro, "Maestro");
  confere_aid(l.itens[EMB + 1], electron, sizeof electron, "Electron credito");
  confere_aid(l.itens[0], AID_PIX, sizeof AID_PIX, "Pix aprox.");  // embutidas intactas

  // Inválidas: cada uma conta em recusadas e não entra.
  sonda_lista_embutida(&l);
  acrescentar(&l, "A000000004101 impar\n"                          // 13 dígitos
                  "A0000000 curto\n"                               // 4 bytes
                  "A000000004306000000000000000000000 longo\n"     // 17 bytes
                  "A00000000G1010 nao hexa\n"
                  "0xA0000000043060 prefixo\n"
                  "A0 00 00 00 04 10 10 com espacos\n"
                  "Maestro A0000000043060\n");
  TEST_ASSERT_EQUAL_UINT(EMB, l.n);
  TEST_ASSERT_EQUAL_UINT(7, l.recusadas);

  // Limites do tamanho: 5 e 16 bytes entram.
  sonda_lista_embutida(&l);
  acrescentar(&l, "0102030405 cinco\n0102030405060708090A0B0C0D0E0F10 dezesseis\n");
  TEST_ASSERT_EQUAL_UINT(EMB + 2, l.n);
  TEST_ASSERT_EQUAL_UINT(0, l.recusadas);
  TEST_ASSERT_EQUAL_UINT(5, l.itens[EMB].aid_n);
  TEST_ASSERT_EQUAL_UINT(16, l.itens[EMB + 1].aid_n);
  TEST_ASSERT_EQUAL_HEX8(0x10, l.itens[EMB + 1].aid[15]);

  // Linha de 400 caracteres: só hexadecimal (recusada) e rótulo enorme (cortado).
  sonda_lista_embutida(&l);
  std::string hexa(400, 'A');
  std::string rotulo_longo = "A0000000043060 " + std::string(385, 'x');
  TEST_ASSERT_EQUAL_UINT(400, rotulo_longo.size());
  acrescentar(&l, hexa + "\n" + rotulo_longo + "\nA0000000032010 Electron\n");
  TEST_ASSERT_EQUAL_UINT(EMB + 2, l.n);
  TEST_ASSERT_EQUAL_UINT(1, l.recusadas);
  confere_aid(l.itens[EMB], maestro, sizeof maestro,
              std::string(SONDA_ROTULO_MAX - 1, 'x').c_str());
  confere_aid(l.itens[EMB + 1], electron, sizeof electron, "Electron");  // a linha seguinte não se perde

  // Rótulo com bytes fora do ASCII imprimível, e byte zero no meio do texto.
  sonda_lista_embutida(&l);
  acrescentar(&l, std::string("A0000000250101 Am\x01" "ex\x80\n"));
  acrescentar(&l, std::string("A0000006511010 El", 17) + std::string(1, '\0') + "o\n");
  acrescentar(&l, std::string("A00000000410", 12) + std::string(1, '\0') + "10 zero no AID\n");
  TEST_ASSERT_EQUAL_UINT(EMB + 2, l.n);
  TEST_ASSERT_EQUAL_UINT(1, l.recusadas);
  confere_aid(l.itens[EMB], amex, sizeof amex, "Am?ex?");
  confere_aid(l.itens[EMB + 1], elo, sizeof elo, "El?o");

  // Sem rótulo: entra com rótulo vazio.
  sonda_lista_embutida(&l);
  acrescentar(&l, "A0000000043060\nA0000000032010   \n");
  TEST_ASSERT_EQUAL_UINT(EMB + 2, l.n);
  confere_aid(l.itens[EMB], maestro, sizeof maestro, "");
  confere_aid(l.itens[EMB + 1], electron, sizeof electron, "");

  // Duplicada de uma embutida (em qualquer caixa) e duplicada dentro do arquivo.
  sonda_lista_embutida(&l);
  acrescentar(&l, "A000000940BCB000 Pix de novo\n"
                  "d2760000850101 ndef\n"
                  "a0000000041010 mastercard embutido\n"
                  "A0000000043060 Maestro\n"
                  "A0000000043060 Outra vez\n");
  TEST_ASSERT_EQUAL_UINT(EMB + 1, l.n);
  TEST_ASSERT_EQUAL_UINT(4, l.recusadas);
  confere_aid(l.itens[0], AID_PIX, sizeof AID_PIX, "Pix aprox.");
  confere_aid(l.itens[EMB], maestro, sizeof maestro, "Maestro");

  // Um prefixo de outro AID não é duplicata.
  sonda_lista_embutida(&l);
  acrescentar(&l, "A000000940BCB0 prefixo do Pix\n");
  TEST_ASSERT_EQUAL_UINT(EMB + 1, l.n);
  TEST_ASSERT_EQUAL_UINT(0, l.recusadas);

  // 30 entradas válidas: com as 9 embutidas a lista para em 32 e o resto (7)
  // conta em recusadas.
  sonda_lista_embutida(&l);
  std::string trinta;
  for (int i = 0; i < 30; i++) {
    char linha[32];
    snprintf(linha, sizeof linha, "F0000000%02X item %d\n", i, i);
    trinta += linha;
  }
  acrescentar(&l, trinta);
  TEST_ASSERT_EQUAL_UINT(SONDA_AIDS_MAX, l.n);
  TEST_ASSERT_EQUAL_UINT(7, l.recusadas);
  TEST_ASSERT_EQUAL_STRING("item 0", l.itens[EMB].rotulo);
  TEST_ASSERT_EQUAL_STRING("item 22", l.itens[SONDA_AIDS_MAX - 1].rotulo);
  acrescentar(&l, "A0000000043060 Maestro\n");  // lista cheia continua cheia
  TEST_ASSERT_EQUAL_UINT(SONDA_AIDS_MAX, l.n);
  TEST_ASSERT_EQUAL_UINT(8, l.recusadas);

  // O contador de recusadas para em 255 em vez de dar a volta.
  sonda_lista_embutida(&l);
  std::string muitas;
  for (int i = 0; i < 300; i++) muitas += "XX\n";
  acrescentar(&l, muitas);
  TEST_ASSERT_EQUAL_UINT(EMB, l.n);
  TEST_ASSERT_EQUAL_UINT(255, l.recusadas);

  // Fim de linha do Windows.
  sonda_lista_embutida(&l);
  acrescentar(&l, "# comentario\r\nA0000000043060 Maestro\r\n\r\nA0000000032010\r\n");
  TEST_ASSERT_EQUAL_UINT(EMB + 2, l.n);
  TEST_ASSERT_EQUAL_UINT(0, l.recusadas);
  confere_aid(l.itens[EMB], maestro, sizeof maestro, "Maestro");
  confere_aid(l.itens[EMB + 1], electron, sizeof electron, "");

  // Sem fim de linha no final.
  sonda_lista_embutida(&l);
  acrescentar(&l, "A0000000043060 Maestro\nA0000000032010 Electron");
  TEST_ASSERT_EQUAL_UINT(EMB + 2, l.n);
  confere_aid(l.itens[EMB + 1], electron, sizeof electron, "Electron");

  // O tamanho informado manda: nada além de n é lido.
  sonda_lista_embutida(&l);
  const char* dois = "A0000000043060 Maestro\nA0000000032010 Electron\n";
  sonda_lista_acrescentar(&l, dois, 23);  // só a primeira linha
  TEST_ASSERT_EQUAL_UINT(EMB + 1, l.n);
  TEST_ASSERT_EQUAL_UINT(0, l.recusadas);

  // Texto vazio, nulo, só espaços.
  sonda_lista_embutida(&l);
  sonda_lista_acrescentar(&l, "", 0);
  sonda_lista_acrescentar(&l, nullptr, 0);
  sonda_lista_acrescentar(&l, nullptr, 10);
  sonda_lista_acrescentar(nullptr, "A0000000043060 x\n", 17);
  acrescentar(&l, "\n\n   \n\t\n\r\n");
  TEST_ASSERT_EQUAL_UINT(EMB, l.n);
  TEST_ASSERT_EQUAL_UINT(0, l.recusadas);

  // Tudo o que entrou gera um comando que a conferência aceita.
  sonda_lista_embutida(&l);
  acrescentar(&l, trinta);
  for (size_t i = 0; i < l.n; i++) {
    uint8_t cmd[SONDA_SELECT_MAX];
    size_t n = sonda_montar_select(l.itens[i].aid, l.itens[i].aid_n, cmd, sizeof cmd);
    TEST_ASSERT_TRUE(sonda_comando_permitido(cmd, n));
  }
}

// O aids.txt acrescenta ao catálogo até SONDA_AIDS_MAX (32); o que passa disso
// conta em recusadas e não entra.
void test_lista_arquivo_limite() {
  SondaLista l;
  const size_t vagas = SONDA_AIDS_MAX - EMB;
  TEST_ASSERT_EQUAL_UINT(32, SONDA_AIDS_MAX);
  TEST_ASSERT_EQUAL_UINT(23, vagas);

  auto linhas = [](size_t de, size_t ate) {
    std::string t;
    for (size_t i = de; i < ate; i++) {
      char linha[40];
      snprintf(linha, sizeof linha, "F1000000%02X extra %u\n", static_cast<unsigned>(i),
               static_cast<unsigned>(i));
      t += linha;
    }
    return t;
  };

  // Exatamente as vagas: tudo entra, nada recusado.
  sonda_lista_embutida(&l);
  acrescentar(&l, linhas(0, vagas));
  TEST_ASSERT_EQUAL_UINT(SONDA_AIDS_MAX, l.n);
  TEST_ASSERT_EQUAL_UINT(0, l.recusadas);
  TEST_ASSERT_EQUAL_STRING("extra 0", l.itens[EMB].rotulo);
  TEST_ASSERT_EQUAL_STRING("extra 22", l.itens[SONDA_AIDS_MAX - 1].rotulo);

  // Uma a mais: recusada.
  acrescentar(&l, linhas(vagas, vagas + 1));
  TEST_ASSERT_EQUAL_UINT(SONDA_AIDS_MAX, l.n);
  TEST_ASSERT_EQUAL_UINT(1, l.recusadas);

  // 40 de uma vez: entram 23, 17 recusadas, e o catálogo embutido fica intacto.
  sonda_lista_embutida(&l);
  acrescentar(&l, linhas(0, 40));
  TEST_ASSERT_EQUAL_UINT(SONDA_AIDS_MAX, l.n);
  TEST_ASSERT_EQUAL_UINT(40 - vagas, l.recusadas);
  SondaLista so_embutida;
  sonda_lista_embutida(&so_embutida);
  TEST_ASSERT_EQUAL_MEMORY(so_embutida.itens, l.itens, EMB * sizeof l.itens[0]);
  const uint8_t ultimo[] = {0xF1, 0x00, 0x00, 0x00, 0x16};
  confere_aid(l.itens[SONDA_AIDS_MAX - 1], ultimo, sizeof ultimo, "extra 22");

  // Em duas chamadas (dois pedaços do arquivo) o limite é o mesmo.
  sonda_lista_embutida(&l);
  acrescentar(&l, linhas(0, 20));
  acrescentar(&l, linhas(20, 30));
  TEST_ASSERT_EQUAL_UINT(SONDA_AIDS_MAX, l.n);
  TEST_ASSERT_EQUAL_UINT(7, l.recusadas);

  // Tudo o que entrou gera um comando que a conferência aceita.
  for (size_t i = 0; i < l.n; i++) {
    uint8_t cmd[SONDA_SELECT_MAX];
    size_t n = sonda_montar_select(l.itens[i].aid, l.itens[i].aid_n, cmd, sizeof cmd);
    TEST_ASSERT_TRUE(sonda_comando_permitido(cmd, n));
  }
}

// --------------------------------------------------------------- resposta

static void confere_classe(SondaClasse classe, uint16_t sw, const uint8_t* resp, size_t n) {
  SondaResultado r = sonda_classificar(resp, n);
  TEST_ASSERT_EQUAL(classe, r.classe);
  TEST_ASSERT_EQUAL_HEX16(sw, r.sw);
}

void test_classificar() {
  const uint8_t um[] = {0x90};
  const uint8_t ok[] = {0x90, 0x00};
  const uint8_t nao_achou[] = {0x6A, 0x82};
  const uint8_t mais_dados[] = {0x61, 0x10};
  const uint8_t aviso62[] = {0x62, 0x83};
  const uint8_t aviso63[] = {0x63, 0x00};
  const uint8_t dados_ok[] = {0x6F, 0x05, 0x84, 0x03, 0x01, 0x02, 0x03, 0x90, 0x00};
  const uint8_t dados_recusa[] = {0x6F, 0x02, 0x90, 0x00, 0x69, 0x85};
  const uint8_t quase_ok[] = {0x90, 0x01};
  const uint8_t classe_errada[] = {0x6E, 0x00};
  const uint8_t zeros[] = {0x00, 0x00};
  const uint8_t limite_baixo[] = {0x60, 0xFF};
  const uint8_t limite_alto[] = {0x64, 0x00};

  confere_classe(SondaSemResposta, 0, ok, 0);
  confere_classe(SondaSemResposta, 0, nullptr, 0);
  confere_classe(SondaSemResposta, 0, nullptr, 5);
  confere_classe(SondaInvalida, 0, um, sizeof um);
  confere_classe(SondaRespondeu, 0x9000, ok, sizeof ok);
  confere_classe(SondaRecusou, 0x6A82, nao_achou, sizeof nao_achou);
  confere_classe(SondaRespondeu, 0x6110, mais_dados, sizeof mais_dados);
  confere_classe(SondaRespondeu, 0x6283, aviso62, sizeof aviso62);
  confere_classe(SondaRespondeu, 0x6300, aviso63, sizeof aviso63);
  // O status são os dois últimos bytes; um 90 00 no meio dos dados não conta.
  confere_classe(SondaRespondeu, 0x9000, dados_ok, sizeof dados_ok);
  confere_classe(SondaRecusou, 0x6985, dados_recusa, sizeof dados_recusa);
  confere_classe(SondaRecusou, 0x9001, quase_ok, sizeof quase_ok);
  confere_classe(SondaRecusou, 0x6E00, classe_errada, sizeof classe_errada);
  confere_classe(SondaRecusou, 0x0000, zeros, sizeof zeros);
  confere_classe(SondaRecusou, 0x60FF, limite_baixo, sizeof limite_baixo);
  confere_classe(SondaRecusou, 0x6400, limite_alto, sizeof limite_alto);
}

// ------------------------------------------------------------------ texto

void test_texto_limpo() {
  char todos[256];
  for (int i = 0; i < 256; i++) todos[i] = static_cast<char>(i);
  char dst[300];
  memset(dst, 0x55, sizeof dst);
  sonda_texto_limpo(todos, sizeof todos, dst, sizeof dst);
  TEST_ASSERT_EQUAL_UINT(256, strlen(dst));
  for (int i = 0; i < 256; i++) {
    char esperado = (i >= 0x20 && i <= 0x7E) ? static_cast<char>(i) : '?';
    TEST_ASSERT_EQUAL_CHAR(esperado, dst[i]);
  }
  TEST_ASSERT_EQUAL_HEX8(0x55, dst[257]);  // nada além do terminador

  // Destinos pequenos: corta e sempre termina a string, sem passar do limite.
  char p[5];
  memset(p, 0x55, sizeof p);
  sonda_texto_limpo("abcdef", 6, p, 1);
  TEST_ASSERT_EQUAL_STRING("", p);
  TEST_ASSERT_EQUAL_HEX8(0x55, p[1]);
  memset(p, 0x55, sizeof p);
  sonda_texto_limpo("abcdef", 6, p, 2);
  TEST_ASSERT_EQUAL_STRING("a", p);
  TEST_ASSERT_EQUAL_HEX8(0x55, p[2]);
  memset(p, 0x55, sizeof p);
  sonda_texto_limpo("abcdef", 6, p, 3);
  TEST_ASSERT_EQUAL_STRING("ab", p);
  TEST_ASSERT_EQUAL_HEX8(0x55, p[3]);

  // Destino de tamanho zero ou nulo: nada é escrito.
  memset(p, 0x55, sizeof p);
  sonda_texto_limpo("abc", 3, p, 0);
  TEST_ASSERT_EQUAL_HEX8(0x55, p[0]);
  sonda_texto_limpo("abc", 3, nullptr, 4);

  // Origem vazia ou nula: string vazia.
  memset(p, 0x55, sizeof p);
  sonda_texto_limpo("abc", 0, p, sizeof p);
  TEST_ASSERT_EQUAL_STRING("", p);
  memset(p, 0x55, sizeof p);
  sonda_texto_limpo(nullptr, 3, p, sizeof p);
  TEST_ASSERT_EQUAL_STRING("", p);

  // Cabe exatamente.
  sonda_texto_limpo("abcd", 4, p, sizeof p);
  TEST_ASSERT_EQUAL_STRING("abcd", p);
}

// -------------------------------------------------------------- diretório

typedef std::vector<uint8_t> Bytes;

static Bytes texto_bytes(const char* s) { return Bytes(s, s + strlen(s)); }

static Bytes junta(std::initializer_list<Bytes> partes) {
  Bytes r;
  for (const auto& p : partes) r.insert(r.end(), p.begin(), p.end());
  return r;
}

// Um TLV com o tamanho na menor forma que couber (curta, 81 xx ou 82 xx xx).
static Bytes tlv(std::initializer_list<uint8_t> tag, const Bytes& v) {
  Bytes r(tag);
  if (v.size() < 0x80) {
    r.push_back(static_cast<uint8_t>(v.size()));
  } else if (v.size() < 0x100) {
    r.push_back(0x81);
    r.push_back(static_cast<uint8_t>(v.size()));
  } else {
    r.push_back(0x82);
    r.push_back(static_cast<uint8_t>(v.size() >> 8));
    r.push_back(static_cast<uint8_t>(v.size()));
  }
  r.insert(r.end(), v.begin(), v.end());
  return r;
}

static const Bytes MASTERCARD = {0xA0, 0x00, 0x00, 0x00, 0x04, 0x10, 0x10};
static const Bytes VISA = {0xA0, 0x00, 0x00, 0x00, 0x03, 0x10, 0x10};

static Bytes entrada(const Bytes& aid, const char* rotulo) {
  return tlv({0x61}, junta({tlv({0x4F}, aid), tlv({0x50}, texto_bytes(rotulo))}));
}

static SondaDiretorio ler(const Bytes& b) {
  SondaDiretorio d;
  memset(&d, 0xEE, sizeof d);
  sonda_diretorio_ler(b.data(), b.size(), &d);
  return d;
}

static void confere_item(const SondaDirItem& it, const Bytes& aid, const char* rotulo) {
  TEST_ASSERT_EQUAL_UINT(aid.size(), it.aid_n);
  TEST_ASSERT_EQUAL_HEX8_ARRAY(aid.data(), it.aid, aid.size());
  TEST_ASSERT_EQUAL_STRING(rotulo, it.rotulo);
}

void test_diretorio_exemplo() {
  // A forma de uma resposta real ao SELECT de 2PAY.SYS.DDF01, sem o SW:
  // 6F { 84 nome, A5 { BF0C { 61 { 4F, 50, 87 }, 61 { 4F, 50, 87 } } } }.
  Bytes e1 = tlv({0x61}, junta({tlv({0x4F}, MASTERCARD), tlv({0x50}, texto_bytes("Mastercard")),
                                tlv({0x87}, {0x01})}));
  Bytes e2 = tlv({0x61}, junta({tlv({0x4F}, VISA), tlv({0x50}, texto_bytes("Visa Credito")),
                                tlv({0x87}, {0x02})}));
  Bytes resp = tlv({0x6F}, junta({tlv({0x84}, Bytes(AID_DIRETORIO, AID_DIRETORIO + sizeof AID_DIRETORIO)),
                                  tlv({0xA5}, tlv({0xBF, 0x0C}, junta({e1, e2})))}));
  SondaDiretorio d = ler(resp);
  TEST_ASSERT_EQUAL_UINT(2, d.n);
  TEST_ASSERT_FALSE(d.truncado);
  confere_item(d.itens[0], MASTERCARD, "Mastercard");
  confere_item(d.itens[1], VISA, "Visa Credito");

  // Entradas soltas, sem os invólucros, também valem.
  d = ler(junta({entrada(VISA, "Visa"), entrada(MASTERCARD, "MC")}));
  TEST_ASSERT_EQUAL_UINT(2, d.n);
  TEST_ASSERT_FALSE(d.truncado);
  confere_item(d.itens[0], VISA, "Visa");
  confere_item(d.itens[1], MASTERCARD, "MC");

  // A ordem dos campos dentro da entrada não importa; sem rótulo fica vazio.
  d = ler(junta({tlv({0x61}, junta({tlv({0x50}, texto_bytes("Visa")), tlv({0x4F}, VISA)})),
                 tlv({0x61}, tlv({0x4F}, MASTERCARD))}));
  TEST_ASSERT_EQUAL_UINT(2, d.n);
  confere_item(d.itens[0], VISA, "Visa");
  confere_item(d.itens[1], MASTERCARD, "");
}

void test_diretorio_hostil() {
  SondaDiretorio d;

  // Buffer vazio, nulo, saída nula.
  d = ler({});
  TEST_ASSERT_EQUAL_UINT(0, d.n);
  TEST_ASSERT_FALSE(d.truncado);
  memset(&d, 0xEE, sizeof d);
  sonda_diretorio_ler(nullptr, 0, &d);
  TEST_ASSERT_EQUAL_UINT(0, d.n);
  TEST_ASSERT_FALSE(d.truncado);
  memset(&d, 0xEE, sizeof d);
  sonda_diretorio_ler(nullptr, 30, &d);
  TEST_ASSERT_EQUAL_UINT(0, d.n);
  sonda_diretorio_ler(MASTERCARD.data(), MASTERCARD.size(), nullptr);  // não pode derrubar

  // Tamanho maior que o restante: na entrada, depois de uma entrada boa, e num campo.
  d = ler(junta({{0x61, 0x20}, tlv({0x4F}, VISA)}));
  TEST_ASSERT_EQUAL_UINT(0, d.n);
  TEST_ASSERT_TRUE(d.truncado);
  d = ler(junta({entrada(VISA, "Visa"), {0x61, 0x7F}, tlv({0x4F}, MASTERCARD)}));
  TEST_ASSERT_EQUAL_UINT(1, d.n);
  TEST_ASSERT_TRUE(d.truncado);
  confere_item(d.itens[0], VISA, "Visa");
  // O campo 50 diz ter 0x30 bytes dentro de uma entrada de 13: não pode sair
  // da entrada, mesmo havendo bytes de sobra no buffer logo depois dela.
  d = ler(junta({{0x61, 0x0D}, tlv({0x4F}, VISA), {0x50, 0x30, 'A', 'B'}, Bytes(0x40, 'Z')}));
  TEST_ASSERT_TRUE(d.truncado);
  TEST_ASSERT_EQUAL_UINT(1, d.n);  // o AID já tinha sido lido inteiro
  confere_item(d.itens[0], VISA, "");
  // Um a mais que o restante.
  Bytes quase = entrada(VISA, "Visa");
  quase[1]++;
  d = ler(quase);
  TEST_ASSERT_EQUAL_UINT(0, d.n);
  TEST_ASSERT_TRUE(d.truncado);
  // Invólucro maior que o buffer.
  d = ler(junta({{0x6F, 0x40}, entrada(VISA, "Visa")}));
  TEST_ASSERT_EQUAL_UINT(0, d.n);
  TEST_ASSERT_TRUE(d.truncado);

  // Forma longa de 1 byte: entrada de 0x86 bytes por causa de um campo desconhecido grande.
  Bytes grande = tlv({0x61}, junta({tlv({0x4F}, VISA), tlv({0x9F, 0x0A}, Bytes(0x70, 0x61)),
                                    tlv({0x50}, texto_bytes("Visa"))}));
  TEST_ASSERT_EQUAL_HEX8(0x81, grande[1]);
  d = ler(junta({grande, entrada(MASTERCARD, "MC")}));
  TEST_ASSERT_EQUAL_UINT(2, d.n);
  TEST_ASSERT_FALSE(d.truncado);
  confere_item(d.itens[0], VISA, "Visa");
  confere_item(d.itens[1], MASTERCARD, "MC");
  // Forma longa de 1 byte para um tamanho pequeno (não mínima, mas legível).
  d = ler(junta({{0x61, 0x81, 0x09}, tlv({0x4F}, VISA)}));
  TEST_ASSERT_EQUAL_UINT(1, d.n);
  TEST_ASSERT_FALSE(d.truncado);

  // Forma longa de 2 bytes: invólucro de mais de 255 bytes.
  Bytes enorme = tlv({0x6F}, junta({tlv({0x9F, 0x4D}, Bytes(0x120, 0x4F)), entrada(VISA, "Visa")}));
  TEST_ASSERT_EQUAL_HEX8(0x82, enorme[1]);
  d = ler(enorme);
  TEST_ASSERT_EQUAL_UINT(1, d.n);
  TEST_ASSERT_FALSE(d.truncado);
  confere_item(d.itens[0], VISA, "Visa");
  d = ler(junta({{0x61, 0x82, 0x00, 0x09}, tlv({0x4F}, VISA)}));
  TEST_ASSERT_EQUAL_UINT(1, d.n);
  TEST_ASSERT_FALSE(d.truncado);
  // 82 FF FF sem os bytes: truncado.
  d = ler(junta({entrada(VISA, "Visa"), {0x61, 0x82, 0xFF, 0xFF}, tlv({0x4F}, MASTERCARD)}));
  TEST_ASSERT_EQUAL_UINT(1, d.n);
  TEST_ASSERT_TRUE(d.truncado);

  // Formas 83 e 84: recusadas mesmo quando o tamanho declarado caberia.
  d = ler(junta({entrada(VISA, "Visa"), {0x61, 0x83, 0x00, 0x00, 0x09}, tlv({0x4F}, MASTERCARD)}));
  TEST_ASSERT_EQUAL_UINT(1, d.n);
  TEST_ASSERT_TRUE(d.truncado);
  d = ler(junta({{0x61, 0x84, 0x00, 0x00, 0x00, 0x09}, tlv({0x4F}, MASTERCARD)}));
  TEST_ASSERT_EQUAL_UINT(0, d.n);
  TEST_ASSERT_TRUE(d.truncado);
  d = ler(junta({{0x61, 0x84, 0xFF, 0xFF, 0xFF, 0xFF}, tlv({0x4F}, MASTERCARD)}));
  TEST_ASSERT_EQUAL_UINT(0, d.n);
  TEST_ASSERT_TRUE(d.truncado);
  // Tamanho indefinido (80) e os demais valores de 85 a FF.
  d = ler(junta({{0x6F, 0x80}, entrada(VISA, "Visa"), {0x00, 0x00}}));
  TEST_ASSERT_EQUAL_UINT(0, d.n);
  TEST_ASSERT_TRUE(d.truncado);
  for (unsigned forma = 0x83; forma <= 0xFF; forma++) {
    d = ler(junta({{0x61, static_cast<uint8_t>(forma)}, Bytes(200, 0x00)}));
    TEST_ASSERT_EQUAL_UINT(0, d.n);
    TEST_ASSERT_TRUE(d.truncado);
  }

  // Cabeçalho cortado no fim do buffer: só a tag, tag de dois bytes pela
  // metade, forma longa sem os bytes de tamanho.
  const Bytes rabos[] = {{0x61}, {0x9F}, {0xBF, 0x0C}, {0x61, 0x81}, {0x61, 0x82}, {0x61, 0x82, 0x00},
                         {0x61, 0x01}, {0x1F, 0x81, 0x81, 0x81, 0x01, 0x00}};
  for (const auto& rabo : rabos) {
    d = ler(junta({entrada(VISA, "Visa"), rabo}));
    TEST_ASSERT_EQUAL_UINT(1, d.n);
    TEST_ASSERT_TRUE(d.truncado);
    confere_item(d.itens[0], VISA, "Visa");
  }

  // Tamanho zero: entrada vazia e AID vazio não viram item, e a leitura segue.
  d = ler(junta({{0x61, 0x00}, {0x61, 0x02, 0x4F, 0x00}, {0x6F, 0x00}, entrada(VISA, "Visa")}));
  TEST_ASSERT_EQUAL_UINT(1, d.n);
  TEST_ASSERT_FALSE(d.truncado);
  confere_item(d.itens[0], VISA, "Visa");

  // AID de 17 bytes: a entrada é ignorada, a seguinte entra. 16 bytes entra.
  Bytes aid17(17, 0xA1), aid16(16, 0xA2);
  d = ler(junta({entrada(aid17, "longo"), entrada(aid16, "dezesseis"), entrada(VISA, "Visa")}));
  TEST_ASSERT_EQUAL_UINT(2, d.n);
  TEST_ASSERT_FALSE(d.truncado);
  confere_item(d.itens[0], aid16, "dezesseis");
  confere_item(d.itens[1], VISA, "Visa");
  // AID de 200 bytes (forma longa) também é só ignorado.
  d = ler(junta({entrada(Bytes(200, 0xA3), "x"), entrada(VISA, "Visa")}));
  TEST_ASSERT_EQUAL_UINT(1, d.n);
  TEST_ASSERT_FALSE(d.truncado);

  // Rótulo de 40 bytes: cortado em 16. Bytes não imprimíveis viram '?'.
  d = ler(entrada(VISA, "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcd"));
  TEST_ASSERT_EQUAL_UINT(1, d.n);
  TEST_ASSERT_FALSE(d.truncado);
  confere_item(d.itens[0], VISA, "0123456789ABCDEF");
  d = ler(tlv({0x61}, junta({tlv({0x4F}, VISA), tlv({0x50}, {'V', 0x00, 'i', 0x1B, 0x80, 0xFF, '"'})})));
  confere_item(d.itens[0], VISA, "V?i???\"");

  // Entrada sem AID não vira item; 4F fora de uma entrada não é recolhido;
  // tag de dois bytes terminada em 4F ou 50 não é AID nem rótulo; AID repetido
  // na mesma entrada: vale o primeiro.
  d = ler(junta({tlv({0x61}, tlv({0x50}, texto_bytes("sem aid"))), tlv({0x4F}, MASTERCARD),
                 tlv({0x61}, junta({tlv({0x9F, 0x4F}, MASTERCARD), tlv({0x9F, 0x50}, texto_bytes("nao")),
                                    tlv({0x4F}, VISA), tlv({0x4F}, MASTERCARD),
                                    tlv({0x50}, texto_bytes("Visa")), tlv({0x50}, texto_bytes("outro"))}))}));
  TEST_ASSERT_EQUAL_UINT(1, d.n);
  TEST_ASSERT_FALSE(d.truncado);
  confere_item(d.itens[0], VISA, "Visa");
  // Um 4F dentro de um campo construído da entrada não é o AID dela.
  d = ler(tlv({0x61}, junta({tlv({0x73}, tlv({0x4F}, MASTERCARD)), tlv({0x4F}, VISA)})));
  TEST_ASSERT_EQUAL_UINT(1, d.n);
  confere_item(d.itens[0], VISA, "");

  // Bytes 00 de enchimento entre os campos.
  d = ler(junta({{0x00, 0x00}, entrada(VISA, "Visa"), {0x00}, entrada(MASTERCARD, "MC"), {0x00, 0x00, 0x00}}));
  TEST_ASSERT_EQUAL_UINT(2, d.n);
  TEST_ASSERT_FALSE(d.truncado);

  // Exatamente 8 entradas cabem; a nona marca truncado.
  Bytes oito, nove;
  for (uint8_t i = 0; i < 9; i++) {
    Bytes e = entrada({0xF0, 0x00, 0x00, 0x00, i}, "item");
    if (i < 8) oito.insert(oito.end(), e.begin(), e.end());
    nove.insert(nove.end(), e.begin(), e.end());
  }
  d = ler(oito);
  TEST_ASSERT_EQUAL_UINT(SONDA_DIR_MAX, d.n);
  TEST_ASSERT_FALSE(d.truncado);
  d = ler(tlv({0x6F}, tlv({0xA5}, tlv({0xBF, 0x0C}, nove))));
  TEST_ASSERT_EQUAL_UINT(SONDA_DIR_MAX, d.n);
  TEST_ASSERT_TRUE(d.truncado);
  TEST_ASSERT_EQUAL_HEX8(0x00, d.itens[0].aid[4]);
  TEST_ASSERT_EQUAL_HEX8(0x07, d.itens[7].aid[4]);

  // Aninhamento sem fim: para com truncado em vez de descer indefinidamente.
  Bytes fundo = entrada(VISA, "Visa");
  for (int i = 0; i < 200; i++) fundo = tlv({0x6F}, fundo);
  d = ler(fundo);
  TEST_ASSERT_EQUAL_UINT(0, d.n);
  TEST_ASSERT_TRUE(d.truncado);

  // O limite exato: quatro invólucros passam, o quinto não.
  fundo = entrada(VISA, "Visa");
  for (int i = 0; i < 4; i++) fundo = tlv({0x70}, fundo);
  d = ler(fundo);
  TEST_ASSERT_EQUAL_UINT(1, d.n);
  TEST_ASSERT_FALSE(d.truncado);
  d = ler(junta({entrada(MASTERCARD, "MC"), tlv({0x70}, fundo), entrada(VISA, "depois")}));
  TEST_ASSERT_EQUAL_UINT(1, d.n);
  TEST_ASSERT_TRUE(d.truncado);
  confere_item(d.itens[0], MASTERCARD, "MC");

  // O tamanho informado manda: uma entrada inteira logo depois de n não é lida.
  Bytes duas = junta({entrada(VISA, "Visa"), entrada(MASTERCARD, "MC")});
  memset(&d, 0xEE, sizeof d);
  const size_t primeira = entrada(VISA, "Visa").size();
  sonda_diretorio_ler(duas.data(), primeira, &d);
  TEST_ASSERT_EQUAL_UINT(1, d.n);
  TEST_ASSERT_FALSE(d.truncado);
  // Todo prefixo de uma resposta válida: nunca mais itens que a resposta inteira.
  for (size_t corte = 0; corte < duas.size(); corte++) {
    memset(&d, 0xEE, sizeof d);
    sonda_diretorio_ler(duas.data(), corte, &d);
    TEST_ASSERT_LESS_OR_EQUAL_UINT(1, d.n);
    TEST_ASSERT_EQUAL(corte != 0 && corte != primeira, d.truncado);
  }
}

// Gera algo com cara de diretório e estraga um pouco, para a varredura chegar
// aos caminhos de dentro em vez de parar no primeiro byte.
static Bytes diretorio_sorteado() {
  Bytes corpo;
  unsigned entradas = sorteio() % 11;
  for (unsigned i = 0; i < entradas; i++) {
    Bytes aid(sorteio() % 19), rotulo(sorteio() % 24);
    for (auto& b : aid) b = static_cast<uint8_t>(sorteio());
    for (auto& b : rotulo) b = static_cast<uint8_t>(sorteio());
    Bytes e = junta({tlv({0x4F}, aid), tlv({0x50}, rotulo)});
    if (sorteio() % 2) e = junta({e, tlv({0x87}, {0x01})});
    if (sorteio() % 8 == 0) e = junta({tlv({0x9F, 0x0A}, Bytes(sorteio() % 200, 0x61)), e});
    e = tlv({0x61}, e);
    corpo.insert(corpo.end(), e.begin(), e.end());
  }
  if (sorteio() % 2) corpo = tlv({0xBF, 0x0C}, corpo);
  if (sorteio() % 2) corpo = tlv({0xA5}, corpo);
  if (sorteio() % 2) corpo = tlv({0x6F}, corpo);
  if (!corpo.empty() && sorteio() % 2) {
    unsigned defeitos = 1 + sorteio() % 3;
    for (unsigned i = 0; i < defeitos; i++)
      corpo[sorteio() % corpo.size()] = static_cast<uint8_t>(sorteio());
  }
  if (!corpo.empty() && sorteio() % 4 == 0) corpo.resize(sorteio() % corpo.size());
  return corpo;
}

void test_diretorio_varredura() {
  enum { ANTES = 16, MAXIMO = 600, DEPOIS = 64 };
  static uint8_t arena_a[ANTES + MAXIMO + DEPOIS], arena_b[ANTES + MAXIMO + DEPOIS];
  struct Guardado {
    uint8_t antes[16];
    SondaDiretorio d;
    uint8_t depois[16];
  };
  uint8_t intacto[16];
  memset(intacto, 0xEE, sizeof intacto);
  // O que fica em volta do buffer na arena B: entradas válidas. Se a leitura
  // passar do fim, encontra itens que na arena A (só EE) não existem.
  Bytes isca = junta({entrada(VISA, "ISCA"), entrada(MASTERCARD, "ISCA")});

  unsigned com_itens = 0, truncados = 0, limpos_com_itens = 0;
  for (int i = 0; i < 100000; i++) {
    Bytes b;
    if (sorteio() % 4 == 0) {
      b.resize(sorteio() % 64);
      for (auto& x : b) x = static_cast<uint8_t>(sorteio());
    } else {
      b = diretorio_sorteado();
    }
    if (b.size() > MAXIMO) b.resize(MAXIMO);

    memset(arena_a, 0xEE, sizeof arena_a);
    for (size_t j = 0; j < sizeof arena_b; j++) arena_b[j] = isca[j % isca.size()];
    if (!b.empty()) {
      memcpy(arena_a + ANTES, b.data(), b.size());
      memcpy(arena_b + ANTES, b.data(), b.size());
    }
    // A isca começa colada no fim do buffer, alinhada no início de uma entrada.
    for (size_t j = ANTES + b.size(), k = 0; j < sizeof arena_b; j++, k++)
      arena_b[j] = isca[k % isca.size()];

    Guardado ga, gb;
    memset(&ga, 0xEE, sizeof ga);
    memset(&gb, 0xEE, sizeof gb);
    memset(&ga.d, 0xAA, sizeof ga.d);  // lixo diferente nas duas saídas:
    memset(&gb.d, 0x55, sizeof gb.d);  // a função tem de preencher tudo
    sonda_diretorio_ler(arena_a + ANTES, b.size(), &ga.d);
    sonda_diretorio_ler(arena_b + ANTES, b.size(), &gb.d);

    // Sentinelas em volta da saída.
    TEST_ASSERT_EQUAL_HEX8_ARRAY(intacto, ga.antes, 16);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(intacto, ga.depois, 16);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(intacto, gb.antes, 16);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(intacto, gb.depois, 16);
    // Sentinelas em volta da entrada (a função recebe const, mas confere-se).
    for (size_t j = 0; j < ANTES; j++) TEST_ASSERT_EQUAL_HEX8(0xEE, arena_a[j]);
    for (size_t j = ANTES + b.size(); j < sizeof arena_a; j++) TEST_ASSERT_EQUAL_HEX8(0xEE, arena_a[j]);
    if (!b.empty()) TEST_ASSERT_EQUAL_HEX8_ARRAY(b.data(), arena_a + ANTES, b.size());
    // O resultado não depende do que há fora do buffer.
    TEST_ASSERT_EQUAL_MEMORY(&ga.d, &gb.d, sizeof ga.d);

    // O que saiu respeita os limites, seja qual for a entrada.
    const SondaDiretorio& d = ga.d;
    TEST_ASSERT_LESS_OR_EQUAL_UINT(SONDA_DIR_MAX, d.n);
    for (size_t k = 0; k < d.n; k++) {
      TEST_ASSERT_GREATER_OR_EQUAL_UINT(1, d.itens[k].aid_n);
      TEST_ASSERT_LESS_OR_EQUAL_UINT(SONDA_AID_MAX, d.itens[k].aid_n);
      size_t tam = strnlen(d.itens[k].rotulo, sizeof d.itens[k].rotulo);
      TEST_ASSERT_LESS_OR_EQUAL_UINT(16, tam);
      for (size_t c = 0; c < tam; c++) {
        TEST_ASSERT_GREATER_OR_EQUAL_INT(0x20, d.itens[k].rotulo[c]);
        TEST_ASSERT_LESS_OR_EQUAL_INT(0x7E, d.itens[k].rotulo[c]);
      }
    }
    if (d.n > 0) com_itens++;
    if (d.truncado) truncados++;
    if (d.n > 0 && !d.truncado) limpos_com_itens++;
  }
  // A varredura só vale se passou pelos dois lados.
  TEST_ASSERT_GREATER_THAN_UINT(10000, com_itens);
  TEST_ASSERT_GREATER_THAN_UINT(10000, truncados);
  TEST_ASSERT_GREATER_THAN_UINT(10000, limpos_com_itens);
}

// -------------------------------------------------------------- relatório

void test_identificacao_protocolos_e_relatorio() {
  SondaIdentificacao id = {};
  TEST_ASSERT_TRUE(sonda_ident_adicionar(&id, SondaProtoIso14443_4a, SondaTecA));
  TEST_ASSERT_TRUE(sonda_ident_adicionar(&id, SondaProtoMfClassic, SondaTecA));
  TEST_ASSERT_TRUE(sonda_ident_adicionar(&id, SondaProtoMfClassic, SondaTecA));
  TEST_ASSERT_TRUE(id.detectou);
  TEST_ASSERT_EQUAL_UINT8(2, sonda_ident_contar(&id));
  TEST_ASSERT_EQUAL_UINT8(SondaTecA, id.tecnologias);
  char out[512];
  TEST_ASSERT_GREATER_THAN_UINT(0, sonda_json_identificacao(out, sizeof out, &id));
  TEST_ASSERT_NOT_NULL(strstr(out, "\"protocolos\":[\"iso14443_4a\",\"mifare_classic\"]"));
  TEST_ASSERT_NOT_NULL(strstr(out, "\"tecnologias\":[\"A\"]"));
  TEST_ASSERT_NOT_NULL(strstr(out, "\"detectou\":true"));
  TEST_ASSERT_NOT_NULL(strstr(out, "\"incompleto\":false"));
  TEST_ASSERT_NULL(strstr(out, "vulneravel"));
  TEST_ASSERT_FALSE(sonda_ident_adicionar(&id, SondaProtoN, SondaTecA));
  TEST_ASSERT_FALSE(sonda_ident_adicionar(&id, static_cast<SondaProtocolo>(-1), SondaTecA));
  TEST_ASSERT_NULL(sonda_ident_nome(static_cast<SondaProtocolo>(-1)));
  TEST_ASSERT_EQUAL_UINT8(2, sonda_ident_contar(&id));
}

void test_observaveis_vinculados_a_tentativa() {
  SondaObservaveis obs = {};
  obs.tem = true;
  obs.uid_n = 4;
  const uint8_t uid[] = {0x04, 0xA1, 0x00, 0x7F};
  memcpy(obs.uid, uid, sizeof uid);
  obs.atqa[0] = 0x44;
  obs.atqa[1] = 0x00;
  obs.sak = 0x20;
  char out[256];
  TEST_ASSERT_GREATER_THAN_UINT(0, sonda_json_observaveis(out, sizeof out,
      SondaBloqueadoTelaAcesa, 1, &obs));
  TEST_ASSERT_EQUAL_STRING("{\"ev\":\"observaveis\",\"estado\":\"bloqueado_tela_acesa\",\"rep\":2,\"uid\":\"04A1007F\",\"atqa\":\"4400\",\"sak\":\"20\"}\n", out);
  obs.uid_n = 11;
  TEST_ASSERT_EQUAL_UINT(0, sonda_json_observaveis(out, sizeof out,
      SondaBloqueadoTelaAcesa, 1, &obs));
  TEST_ASSERT_EQUAL_STRING("", out);
}

void test_identificacao_sem_alvo_e_limites() {
  SondaIdentificacao id = {};
  char out[256];
  TEST_ASSERT_GREATER_THAN_UINT(0, sonda_json_identificacao(out, sizeof out, &id));
  TEST_ASSERT_NOT_NULL(strstr(out, "\"detectou\":false"));
  TEST_ASSERT_NOT_NULL(strstr(out, "\"protocolos\":[]"));
  id.incompleto = true;
  TEST_ASSERT_GREATER_THAN_UINT(0, sonda_json_identificacao(out, sizeof out, &id));
  TEST_ASSERT_NOT_NULL(strstr(out, "\"incompleto\":true"));
  TEST_ASSERT_FALSE(sonda_ident_adicionar(&id, SondaProtoFelica, 0x80));
  TEST_ASSERT_EQUAL_UINT(0, sonda_json_identificacao(out, 10, &id));
  TEST_ASSERT_EQUAL_STRING("", out);
  TEST_ASSERT_EQUAL_UINT(0, sonda_json_identificacao(nullptr, sizeof out, &id));
}

void test_identificacao_tecnologia_de_cada_protocolo() {
  const uint8_t esperado[SondaProtoN] = {
      SondaTecA, SondaTecB, SondaTecA, SondaTecB, SondaTecV,
      SondaTecF, SondaTecA, SondaTecA, SondaTecA, SondaTecA,
      SondaTecV, SondaTecB, SondaTecA, SondaTecA, SondaTecA,
  };
  for (unsigned i = 0; i < SondaProtoN; i++)
    TEST_ASSERT_EQUAL_UINT8(esperado[i], sonda_ident_tecnologias(static_cast<SondaProtocolo>(i)));
  TEST_ASSERT_EQUAL_UINT8(0, sonda_ident_tecnologias(SondaProtoN));
}

void test_medicao_nova_nao_inventa_respostas() {
  SondaMedicaoEstado m;
  memset(&m, 0x00, sizeof m);
  sonda_medicao_iniciar(&m);
  TEST_ASSERT_FALSE(m.feito);
  for (size_t i = 0; i < SONDA_AIDS_MAX; i++) {
    TEST_ASSERT_EQUAL(SondaSemResposta, sonda_resumo(&m, i));
    for (size_t rep = 0; rep < SONDA_REPETICOES; rep++) {
      TEST_ASSERT_FALSE(m.ativou[rep]);
      TEST_ASSERT_EQUAL(SondaSemResposta, m.r[i][rep].classe);
      TEST_ASSERT_EQUAL_HEX16(0, m.r[i][rep].sw);
    }
  }
  m.r[0][0] = {SondaRespondeu, 0x9000};
  TEST_ASSERT_EQUAL(SondaRespondeu, sonda_resumo(&m, 0));
  TEST_ASSERT_EQUAL(SondaSemResposta, sonda_resumo(&m, 1));
}

static SondaAid faz_aid(const uint8_t* aid, size_t n, const char* rotulo) {
  SondaAid a;
  memset(&a, 0, sizeof a);
  memcpy(a.aid, aid, n);
  a.aid_n = static_cast<uint8_t>(n);
  strncpy(a.rotulo, rotulo, sizeof a.rotulo - 1);
  return a;
}

void test_resumo() {
  const SondaResultado resp = {SondaRespondeu, 0x9000};
  const SondaResultado rec = {SondaRecusou, 0x6A82};
  const SondaResultado sem = {SondaSemResposta, 0};
  const SondaResultado inv = {SondaInvalida, 0};
  const SondaResultado todos[] = {resp, rec, sem, inv};

  // As 64 combinações das 3 repetições, num índice do meio e no último.
  for (uint8_t indice : {uint8_t{0}, uint8_t{5}, uint8_t{SONDA_AIDS_MAX - 1}}) {
    for (const auto& a : todos)
      for (const auto& b : todos)
        for (const auto& c : todos) {
          SondaMedicaoEstado m;
          memset(&m, 0, sizeof m);
          // Os outros identificadores respondem sempre: não podem vazar para este.
          for (auto& linha : m.r)
            for (auto& x : linha) x = resp;
          m.feito = true;
          m.r[indice][0] = a, m.r[indice][1] = b, m.r[indice][2] = c;
          bool algum_resp = a.classe == SondaRespondeu || b.classe == SondaRespondeu ||
                            c.classe == SondaRespondeu;
          bool algum_rec = a.classe == SondaRecusou || b.classe == SondaRecusou ||
                           c.classe == SondaRecusou;
          SondaClasse esperado = algum_resp ? SondaRespondeu : algum_rec ? SondaRecusou : SondaSemResposta;
          TEST_ASSERT_EQUAL(esperado, sonda_resumo(&m, indice));
        }
  }

  // Casos nomeados.
  SondaMedicaoEstado m;
  memset(&m, 0, sizeof m);
  m.r[2][0] = sem, m.r[2][1] = sem, m.r[2][2] = resp;
  TEST_ASSERT_EQUAL(SondaRespondeu, sonda_resumo(&m, 2));
  m.r[2][0] = rec, m.r[2][1] = resp, m.r[2][2] = rec;
  TEST_ASSERT_EQUAL(SondaRespondeu, sonda_resumo(&m, 2));
  m.r[2][0] = sem, m.r[2][1] = rec, m.r[2][2] = sem;
  TEST_ASSERT_EQUAL(SondaRecusou, sonda_resumo(&m, 2));
  m.r[2][0] = sem, m.r[2][1] = sem, m.r[2][2] = sem;
  TEST_ASSERT_EQUAL(SondaSemResposta, sonda_resumo(&m, 2));
  m.r[2][0] = inv, m.r[2][1] = inv, m.r[2][2] = inv;
  TEST_ASSERT_EQUAL(SondaSemResposta, sonda_resumo(&m, 2));

  // Índice fora da tabela e medição nula: sem resposta, sem ler fora.
  for (auto& linha : m.r)
    for (auto& x : linha) x = resp;
  TEST_ASSERT_EQUAL(SondaSemResposta, sonda_resumo(&m, SONDA_AIDS_MAX));
  TEST_ASSERT_EQUAL(SondaSemResposta, sonda_resumo(&m, 255));
  TEST_ASSERT_EQUAL(SondaSemResposta, sonda_resumo(nullptr, 0));
}

static std::string nome(const char* data, const char* rotulo) {
  char dst[80];
  memset(dst, 0x55, sizeof dst);
  sonda_nome_arquivo(data, rotulo, dst, sizeof dst);
  TEST_ASSERT_NOT_NULL(memchr(dst, '\0', sizeof dst));
  return dst;
}

void test_nome_arquivo() {
  const char* data = "20261129_1530";
  TEST_ASSERT_EQUAL_STRING("20261129_1530-GalaxyS24OneUI7", nome(data, "Galaxy S24 / One UI 7").c_str());
  TEST_ASSERT_EQUAL_STRING("20261129_1530-x", nome(data, "../../x").c_str());
  TEST_ASSERT_EQUAL_STRING("20261129_1530-aparelho", nome(data, "").c_str());
  TEST_ASSERT_EQUAL_STRING("20261129_1530-aparelho", nome(data, nullptr).c_str());
  TEST_ASSERT_EQUAL_STRING("20261129_1530-Pixel_8-Pro", nome(data, "Pixel_8-Pro").c_str());

  // 60 caracteres: ficam 24.
  std::string longo(60, 'a');
  TEST_ASSERT_EQUAL_STRING(("20261129_1530-" + std::string(24, 'a')).c_str(), nome(data, longo.c_str()).c_str());
  // O limite conta os caracteres que ficam, não os descartados.
  std::string misto = std::string(30, ' ') + std::string(30, 'b');
  TEST_ASSERT_EQUAL_STRING(("20261129_1530-" + std::string(24, 'b')).c_str(), nome(data, misto.c_str()).c_str());

  // Só símbolos, controles e bytes acima de 0x7E: nada sobra.
  TEST_ASSERT_EQUAL_STRING("20261129_1530-aparelho", nome(data, "!@#$%&*()/\\..:;<>|?\"' ").c_str());
  TEST_ASSERT_EQUAL_STRING("20261129_1530-aparelho", nome(data, "\x01\x1F\x7F\x80\xC3\xA7\xFF\n\r\t").c_str());
  TEST_ASSERT_EQUAL_STRING("20261129_1530-Ao", nome(data, "A\xC3\xA7\xC3\xA3o").c_str());
  // Tentativas de sair da pasta ou de mudar a extensão.
  TEST_ASSERT_EQUAL_STRING("20261129_1530-etcpasswd", nome(data, "/etc/passwd").c_str());
  TEST_ASSERT_EQUAL_STRING("20261129_1530-ajsonlb", nome(data, "a.jsonl/../b").c_str());
  TEST_ASSERT_EQUAL_STRING("20261129_1530-CCONtxt", nome(data, "C:\\CON.txt").c_str());

  // A data passa pelo mesmo filtro, e sem data não sobra hífen na frente.
  TEST_ASSERT_EQUAL_STRING("x-y", nome("../x", "y").c_str());
  TEST_ASSERT_EQUAL_STRING("y", nome("", "y").c_str());
  TEST_ASSERT_EQUAL_STRING("aparelho", nome(nullptr, nullptr).c_str());

  // Todo resultado só tem [A-Za-z0-9_-], para os 255 bytes possíveis no rótulo.
  char todos[256];
  for (int i = 0; i < 255; i++) todos[i] = static_cast<char>(i + 1);
  todos[255] = '\0';
  for (int ini = 0; ini < 255; ini += 20) {
    std::string r = nome(data, todos + ini);
    TEST_ASSERT_LESS_OR_EQUAL_UINT(13 + 1 + 24, r.size());
    for (char c : r)
      TEST_ASSERT_TRUE((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') ||
                       c == '_' || c == '-');
  }

  // Destino pequeno: corta, termina a string e não escreve além do limite.
  for (size_t max = 0; max <= 40; max++) {
    char dst[48];
    memset(dst, 0x55, sizeof dst);
    sonda_nome_arquivo(data, "Galaxy S24 / One UI 7", dst, max);
    for (size_t j = max; j < sizeof dst; j++) TEST_ASSERT_EQUAL_HEX8(0x55, dst[j]);
    if (max > 0) {
      std::string inteiro = "20261129_1530-GalaxyS24OneUI7";
      TEST_ASSERT_EQUAL_STRING(inteiro.substr(0, max - 1).c_str(), dst);
    }
  }
  sonda_nome_arquivo(data, "x", nullptr, 10);  // não pode derrubar
}

typedef size_t (*MontaLinha)(char* dst, size_t max, void* ctx);

// Confere a linha exata e, para todo max menor que o necessário, que a função
// devolve 0 e não escreve além de max.
static void confere_linha(const char* esperado, MontaLinha f, void* ctx) {
  size_t tam = strlen(esperado);
  char dst[1200];
  TEST_ASSERT_LESS_THAN_UINT(sizeof dst - 8, tam);
  memset(dst, 0x55, sizeof dst);
  size_t n = f(dst, sizeof dst - 8, ctx);
  TEST_ASSERT_EQUAL_STRING(esperado, dst);
  TEST_ASSERT_EQUAL_UINT(tam, n);
  TEST_ASSERT_EQUAL_CHAR('\n', dst[n - 1]);
  for (size_t j = n + 1; j < sizeof dst; j++) TEST_ASSERT_EQUAL_HEX8(0x55, dst[j]);
  // Uma linha só: nenhuma quebra no meio.
  TEST_ASSERT_NULL(memchr(dst, '\n', n - 1));

  for (size_t max = 0; max <= tam; max++) {
    memset(dst, 0x55, sizeof dst);
    TEST_ASSERT_EQUAL_UINT(0, f(dst, max, ctx));
    for (size_t j = max; j < sizeof dst; j++) TEST_ASSERT_EQUAL_HEX8(0x55, dst[j]);
    if (max > 0) TEST_ASSERT_EQUAL_CHAR('\0', dst[0]);  // nada de linha pela metade
  }
  memset(dst, 0x55, sizeof dst);
  TEST_ASSERT_EQUAL_UINT(tam, f(dst, tam + 1, ctx));  // cabe exatamente, com o terminador
  TEST_ASSERT_EQUAL_STRING(esperado, dst);
  TEST_ASSERT_EQUAL_HEX8(0x55, dst[tam + 1]);
  TEST_ASSERT_EQUAL_UINT(0, f(nullptr, 100, ctx));
}

struct Sessao { const char* rotulo; const char* versao; bool confirmou; };
struct Medicao { SondaEstado e; uint8_t rep; bool ativou; const SondaAid* a; SondaResultado r; };
struct Dir { SondaEstado e; const SondaDiretorio* d; };
struct Resumo { SondaEstado e; const SondaAid* a; SondaClasse c; };
struct Nota { SondaEstado e; const char* texto; };

static size_t monta_sessao(char* dst, size_t max, void* ctx) {
  auto* s = static_cast<Sessao*>(ctx);
  return sonda_json_sessao(dst, max, s->rotulo, s->versao, s->confirmou);
}
static size_t monta_medicao(char* dst, size_t max, void* ctx) {
  auto* m = static_cast<Medicao*>(ctx);
  return sonda_json_medicao(dst, max, m->e, m->rep, m->ativou, m->a, m->r);
}
static size_t monta_dir(char* dst, size_t max, void* ctx) {
  auto* d = static_cast<Dir*>(ctx);
  return sonda_json_diretorio(dst, max, d->e, d->d);
}
static size_t monta_resumo(char* dst, size_t max, void* ctx) {
  auto* r = static_cast<Resumo*>(ctx);
  return sonda_json_resumo(dst, max, r->e, r->a, r->c);
}
static size_t monta_nota(char* dst, size_t max, void* ctx) {
  auto* n = static_cast<Nota*>(ctx);
  return sonda_json_nota(dst, max, n->e, n->texto);
}

// Rótulo com aspas, barra invertida, byte de controle e byte acima de 0x7E.
static const char ROTULO_HOSTIL[] = "a\"b\\c\x01" "d\x80" "e\n";
#define ROTULO_HOSTIL_JSON "a\\\"b\\\\c?d?e?"

void test_json() {
  SondaAid pix = faz_aid(AID_PIX, sizeof AID_PIX, "Pix aprox.");
  SondaAid ndef = faz_aid(AID_NDEF, sizeof AID_NDEF, "NDEF");
  SondaAid sem_rotulo = faz_aid(MASTERCARD.data(), MASTERCARD.size(), "");
  SondaAid hostil = faz_aid(VISA.data(), VISA.size(), ROTULO_HOSTIL);

  // sessao
  Sessao s = {"Galaxy S24 / One UI 7", "0.1", true};
  confere_linha("{\"ev\":\"sessao\",\"rotulo\":\"Galaxy S24 / One UI 7\",\"versao\":\"0.1\","
                "\"confirmou\":true}\n", monta_sessao, &s);
  s = {ROTULO_HOSTIL, "1\"\\\t", false};
  confere_linha("{\"ev\":\"sessao\",\"rotulo\":\"" ROTULO_HOSTIL_JSON "\",\"versao\":\"1\\\"\\\\?\","
                "\"confirmou\":false}\n", monta_sessao, &s);
  s = {nullptr, nullptr, true};
  confere_linha("{\"ev\":\"sessao\",\"rotulo\":\"\",\"versao\":\"\",\"confirmou\":true}\n", monta_sessao, &s);

  // medicao: rep sai contando de 1; sw só quando houve status.
  Medicao m = {SondaDesbloqueado, 0, true, &pix, {SondaRespondeu, 0x9000}};
  confere_linha("{\"ev\":\"medicao\",\"estado\":\"desbloqueado\",\"rep\":1,\"ativou\":true,"
                "\"aid\":\"A000000940BCB000\",\"rotulo\":\"Pix aprox.\",\"resultado\":\"respondeu\","
                "\"sw\":\"9000\"}\n", monta_medicao, &m);
  m = {SondaBloqueadoTelaAcesa, 2, true, &ndef, {SondaRecusou, 0x6A82}};
  confere_linha("{\"ev\":\"medicao\",\"estado\":\"bloqueado_tela_acesa\",\"rep\":3,\"ativou\":true,"
                "\"aid\":\"D2760000850101\",\"rotulo\":\"NDEF\",\"resultado\":\"recusou\","
                "\"sw\":\"6A82\"}\n", monta_medicao, &m);
  m = {SondaTelaApagada, 1, false, &pix, {SondaSemResposta, 0}};
  confere_linha("{\"ev\":\"medicao\",\"estado\":\"tela_apagada\",\"rep\":2,\"ativou\":false,"
                "\"aid\":\"A000000940BCB000\",\"rotulo\":\"Pix aprox.\",\"resultado\":\"sem_resposta\"}\n",
                monta_medicao, &m);
  m = {SondaTelaApagada, 1, true, &pix, {SondaInvalida, 0}};
  confere_linha("{\"ev\":\"medicao\",\"estado\":\"tela_apagada\",\"rep\":2,\"ativou\":true,"
                "\"aid\":\"A000000940BCB000\",\"rotulo\":\"Pix aprox.\",\"resultado\":\"invalida\"}\n",
                monta_medicao, &m);
  // Status 0000 e 000A: quatro dígitos, com os zeros à esquerda.
  m = {SondaDesbloqueado, 0, true, &pix, {SondaRecusou, 0x000A}};
  confere_linha("{\"ev\":\"medicao\",\"estado\":\"desbloqueado\",\"rep\":1,\"ativou\":true,"
                "\"aid\":\"A000000940BCB000\",\"rotulo\":\"Pix aprox.\",\"resultado\":\"recusou\","
                "\"sw\":\"000A\"}\n", monta_medicao, &m);
  // Rótulo vazio: sai o AID em hexadecimal no lugar.
  m = {SondaDesbloqueado, 0, true, &sem_rotulo, {SondaRecusou, 0x6A82}};
  confere_linha("{\"ev\":\"medicao\",\"estado\":\"desbloqueado\",\"rep\":1,\"ativou\":true,"
                "\"aid\":\"A0000000041010\",\"rotulo\":\"A0000000041010\",\"resultado\":\"recusou\","
                "\"sw\":\"6A82\"}\n", monta_medicao, &m);
  m = {SondaDesbloqueado, 0, true, &hostil, {SondaRespondeu, 0x6283}};
  confere_linha("{\"ev\":\"medicao\",\"estado\":\"desbloqueado\",\"rep\":1,\"ativou\":true,"
                "\"aid\":\"A0000000031010\",\"rotulo\":\"" ROTULO_HOSTIL_JSON "\",\"resultado\":\"respondeu\","
                "\"sw\":\"6283\"}\n", monta_medicao, &m);

  // diretorio
  SondaDiretorio d = ler(junta({entrada(MASTERCARD, "Mastercard"), entrada(VISA, "Visa Credito")}));
  Dir dir = {SondaBloqueadoTelaAcesa, &d};
  confere_linha("{\"ev\":\"diretorio\",\"estado\":\"bloqueado_tela_acesa\",\"truncado\":false,\"itens\":["
                "{\"aid\":\"A0000000041010\",\"rotulo\":\"Mastercard\"},"
                "{\"aid\":\"A0000000031010\",\"rotulo\":\"Visa Credito\"}]}\n", monta_dir, &dir);
  d = ler({});
  dir = {SondaDesbloqueado, &d};
  confere_linha("{\"ev\":\"diretorio\",\"estado\":\"desbloqueado\",\"truncado\":false,\"itens\":[]}\n",
                monta_dir, &dir);
  // Rótulo hostil vindo do alvo, item sem rótulo (sai o AID) e leitura truncada.
  d = ler(junta({tlv({0x61}, junta({tlv({0x4F}, VISA), tlv({0x50}, Bytes(ROTULO_HOSTIL, ROTULO_HOSTIL + 10))})),
                 tlv({0x61}, tlv({0x4F}, MASTERCARD)), {0x61, 0x7F}}));
  dir = {SondaTelaApagada, &d};
  confere_linha("{\"ev\":\"diretorio\",\"estado\":\"tela_apagada\",\"truncado\":true,\"itens\":["
                "{\"aid\":\"A0000000031010\",\"rotulo\":\"" ROTULO_HOSTIL_JSON "\"},"
                "{\"aid\":\"A0000000041010\",\"rotulo\":\"A0000000041010\"}]}\n", monta_dir, &dir);
  // O maior diretório possível (8 itens de 16 bytes, rótulos de 16 aspas) cabe em 1024.
  Bytes cheio;
  for (uint8_t i = 0; i < 8; i++) {
    Bytes e = entrada(Bytes(16, static_cast<uint8_t>(0xF0 + i)), "\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"");
    cheio.insert(cheio.end(), e.begin(), e.end());
  }
  d = ler(cheio);
  TEST_ASSERT_EQUAL_UINT(8, d.n);
  char grande[1024];
  size_t n = sonda_json_diretorio(grande, sizeof grande, SondaBloqueadoTelaAcesa, &d);
  TEST_ASSERT_GREATER_THAN_UINT(0, n);
  TEST_ASSERT_EQUAL_UINT(n, strlen(grande));

  // resumo
  Resumo r = {SondaTelaApagada, &pix, SondaSemResposta};
  confere_linha("{\"ev\":\"resumo\",\"estado\":\"tela_apagada\",\"aid\":\"A000000940BCB000\","
                "\"rotulo\":\"Pix aprox.\",\"resultado\":\"sem_resposta\"}\n", monta_resumo, &r);
  r = {SondaDesbloqueado, &sem_rotulo, SondaRespondeu};
  confere_linha("{\"ev\":\"resumo\",\"estado\":\"desbloqueado\",\"aid\":\"A0000000041010\","
                "\"rotulo\":\"A0000000041010\",\"resultado\":\"respondeu\"}\n", monta_resumo, &r);
  r = {SondaBloqueadoTelaAcesa, &hostil, SondaRecusou};
  confere_linha("{\"ev\":\"resumo\",\"estado\":\"bloqueado_tela_acesa\",\"aid\":\"A0000000031010\","
                "\"rotulo\":\"" ROTULO_HOSTIL_JSON "\",\"resultado\":\"recusou\"}\n", monta_resumo, &r);

  // nota
  Nota nota = {SondaBloqueadoTelaAcesa, "a carteira abriu e mostrou um aviso"};
  confere_linha("{\"ev\":\"nota\",\"estado\":\"bloqueado_tela_acesa\","
                "\"texto\":\"a carteira abriu e mostrou um aviso\"}\n", monta_nota, &nota);
  nota = {SondaDesbloqueado, ROTULO_HOSTIL};
  confere_linha("{\"ev\":\"nota\",\"estado\":\"desbloqueado\",\"texto\":\"" ROTULO_HOSTIL_JSON "\"}\n",
                monta_nota, &nota);
  nota = {SondaTelaApagada, nullptr};
  confere_linha("{\"ev\":\"nota\",\"estado\":\"tela_apagada\",\"texto\":\"\"}\n", monta_nota, &nota);

  // Argumentos fora do domínio: nenhuma linha, nada escrito além de um terminador.
  char dst[400];
  SondaDiretorio vazio = ler({});
  const SondaEstado fora = static_cast<SondaEstado>(SondaEstadosN);
  const SondaClasse classe_fora = static_cast<SondaClasse>(SondaInvalida + 1);
  TEST_ASSERT_EQUAL_UINT(0, sonda_json_medicao(dst, sizeof dst, fora, 0, true, &pix, {SondaRespondeu, 0x9000}));
  TEST_ASSERT_EQUAL_UINT(0, sonda_json_medicao(dst, sizeof dst, SondaDesbloqueado, SONDA_REPETICOES, true,
                                               &pix, {SondaRespondeu, 0x9000}));
  TEST_ASSERT_EQUAL_UINT(0, sonda_json_medicao(dst, sizeof dst, SondaDesbloqueado, 0, true, nullptr,
                                               {SondaRespondeu, 0x9000}));
  TEST_ASSERT_EQUAL_UINT(0, sonda_json_medicao(dst, sizeof dst, SondaDesbloqueado, 0, true, &pix,
                                               {classe_fora, 0x9000}));
  TEST_ASSERT_EQUAL_UINT(0, sonda_json_diretorio(dst, sizeof dst, fora, &vazio));
  TEST_ASSERT_EQUAL_UINT(0, sonda_json_diretorio(dst, sizeof dst, SondaDesbloqueado, nullptr));
  TEST_ASSERT_EQUAL_UINT(0, sonda_json_resumo(dst, sizeof dst, fora, &pix, SondaRespondeu));
  TEST_ASSERT_EQUAL_UINT(0, sonda_json_resumo(dst, sizeof dst, SondaDesbloqueado, nullptr, SondaRespondeu));
  TEST_ASSERT_EQUAL_UINT(0, sonda_json_resumo(dst, sizeof dst, SondaDesbloqueado, &pix, classe_fora));
  TEST_ASSERT_EQUAL_UINT(0, sonda_json_nota(dst, sizeof dst, fora, "x"));
  // Estruturas com contadores corrompidos não fazem ler fora dos vetores.
  SondaAid estragado = pix;
  estragado.aid_n = 200;
  TEST_ASSERT_EQUAL_UINT(0, sonda_json_resumo(dst, sizeof dst, SondaDesbloqueado, &estragado, SondaRespondeu));
  SondaDiretorio dir_estragado = ler(entrada(VISA, "Visa"));
  dir_estragado.n = 200;
  TEST_ASSERT_EQUAL_UINT(0, sonda_json_diretorio(dst, sizeof dst, SondaDesbloqueado, &dir_estragado));
  dir_estragado.n = 1;
  dir_estragado.itens[0].aid_n = 17;
  TEST_ASSERT_EQUAL_UINT(0, sonda_json_diretorio(dst, sizeof dst, SondaDesbloqueado, &dir_estragado));
  // Rótulo sem terminador dentro do campo: a leitura para no fim do campo.
  SondaAid sem_fim = pix;
  memset(sem_fim.rotulo, 'x', sizeof sem_fim.rotulo);
  n = sonda_json_resumo(dst, sizeof dst, SondaDesbloqueado, &sem_fim, SondaRespondeu);
  TEST_ASSERT_GREATER_THAN_UINT(0, n);
  TEST_ASSERT_NOT_NULL(strstr(dst, ("\"rotulo\":\"" + std::string(SONDA_ROTULO_MAX, 'x') + "\",").c_str()));
}

void test_json_sem_palavras_de_juizo() {
  SondaAid pix = faz_aid(AID_PIX, sizeof AID_PIX, "Pix aprox.");
  SondaAid sem_rotulo = faz_aid(AID_NDEF, sizeof AID_NDEF, "");
  SondaDiretorio d = ler(junta({entrada(MASTERCARD, "Mastercard"), tlv({0x61}, tlv({0x4F}, VISA)), {0x61}}));
  const SondaResultado resultados[] = {
      {SondaRespondeu, 0x9000}, {SondaRecusou, 0x6A82}, {SondaSemResposta, 0}, {SondaInvalida, 0}};
  std::string tudo;
  char dst[600];
  unsigned linhas = 0;
  auto junta_linha = [&](size_t n) {
    TEST_ASSERT_GREATER_THAN_UINT(0, n);
    tudo.append(dst, n);
    linhas++;
  };

  junta_linha(sonda_json_sessao(dst, sizeof dst, "Galaxy S24", "0.1", true));
  junta_linha(sonda_json_sessao(dst, sizeof dst, "", "", false));
  for (int e = 0; e < SondaEstadosN; e++) {
    SondaEstado estado = static_cast<SondaEstado>(e);
    for (const auto& r : resultados) {
      for (uint8_t rep = 0; rep < SONDA_REPETICOES; rep++) {
        junta_linha(sonda_json_medicao(dst, sizeof dst, estado, rep, true, &pix, r));
        junta_linha(sonda_json_medicao(dst, sizeof dst, estado, rep, false, &sem_rotulo, r));
      }
      junta_linha(sonda_json_resumo(dst, sizeof dst, estado, &pix, r.classe));
      junta_linha(sonda_json_resumo(dst, sizeof dst, estado, &sem_rotulo, r.classe));
    }
    junta_linha(sonda_json_diretorio(dst, sizeof dst, estado, &d));
    junta_linha(sonda_json_nota(dst, sizeof dst, estado, "a carteira abriu"));
    junta_linha(sonda_json_nota(dst, sizeof dst, estado, ""));
  }
  TEST_ASSERT_EQUAL_UINT(2 + 3 * (4 * (6 + 2) + 3), linhas);

  for (auto& c : tudo)
    if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
  // O relatório diz o que o alvo fez, nunca o que isso significa.
  for (const char* palavra : {"vulner", "insegur", "segur"})
    TEST_ASSERT_EQUAL_UINT_MESSAGE(std::string::npos, tudo.find(palavra), palavra);
  // E a conferência enxerga o texto: as palavras de fato estão lá.
  for (const char* palavra : {"respondeu", "recusou", "sem_resposta", "invalida", "truncado"})
    TEST_ASSERT_NOT_EQUAL_UINT_MESSAGE(std::string::npos, tudo.find(palavra), palavra);
}

// -------------------------------------------------------------- exposição

static SondaAtencao nivel_de(SondaClasse desbloqueado, SondaClasse acesa, SondaClasse apagada) {
  SondaClasse r[SondaEstadosN];
  r[SondaDesbloqueado] = desbloqueado;
  r[SondaBloqueadoTelaAcesa] = acesa;
  r[SondaTelaApagada] = apagada;
  return sonda_atencao_aid(r);
}

void test_atencao_aid() {
  const SondaClasse R = SondaRespondeu, X = SondaRecusou, S = SondaSemResposta, I = SondaInvalida;

  // Esperado: só desbloqueado, ou nunca respondeu.
  TEST_ASSERT_EQUAL(SondaEsperado, nivel_de(R, S, S));
  TEST_ASSERT_EQUAL(SondaEsperado, nivel_de(S, S, S));
  TEST_ASSERT_EQUAL(SondaEsperado, nivel_de(R, X, X));
  // Incomum: respondeu bloqueado com a tela acesa (e não com ela apagada).
  TEST_ASSERT_EQUAL(SondaIncomum, nivel_de(R, R, S));
  TEST_ASSERT_EQUAL(SondaIncomum, nivel_de(S, R, X));
  // Vale investigar: respondeu com a tela apagada, o resto não importa.
  TEST_ASSERT_EQUAL(SondaValeInvestigar, nivel_de(R, R, R));
  TEST_ASSERT_EQUAL(SondaValeInvestigar, nivel_de(S, S, R));
  TEST_ASSERT_EQUAL(SondaValeInvestigar, nivel_de(X, X, R));

  // Recusou com a tela apagada não eleva; sem resposta e inválida também não.
  TEST_ASSERT_EQUAL(SondaEsperado, nivel_de(R, S, X));
  TEST_ASSERT_EQUAL(SondaEsperado, nivel_de(X, X, X));
  TEST_ASSERT_EQUAL(SondaEsperado, nivel_de(R, S, S));
  TEST_ASSERT_EQUAL(SondaEsperado, nivel_de(R, I, I));
  TEST_ASSERT_EQUAL(SondaIncomum, nivel_de(R, R, X));
  TEST_ASSERT_EQUAL(SondaIncomum, nivel_de(R, R, I));

  // As 64 combinações contra a regra escrita de outro jeito.
  const SondaClasse todas[] = {R, X, S, I};
  for (SondaClasse d : todas)
    for (SondaClasse a : todas)
      for (SondaClasse p : todas) {
        SondaAtencao esperado = p == R ? SondaValeInvestigar : a == R ? SondaIncomum : SondaEsperado;
        TEST_ASSERT_EQUAL(esperado, nivel_de(d, a, p));
      }

  // Classe fora do enum não conta como resposta.
  TEST_ASSERT_EQUAL(SondaEsperado,
                    nivel_de(static_cast<SondaClasse>(99), static_cast<SondaClasse>(99),
                             static_cast<SondaClasse>(-1)));

  TEST_ASSERT_EQUAL(SondaEsperado, sonda_atencao_aid(nullptr));
}

void test_atencao_sessao() {
  const SondaAtencao E = SondaEsperado, N = SondaIncomum, V = SondaValeInvestigar;

  const SondaAtencao so_esperado[] = {E, E, E};
  TEST_ASSERT_EQUAL(SondaEsperado, sonda_atencao_sessao(so_esperado, 3));
  const SondaAtencao um_incomum[] = {E, N, E};
  TEST_ASSERT_EQUAL(SondaIncomum, sonda_atencao_sessao(um_incomum, 3));
  const SondaAtencao pior_no_meio[] = {E, V, N, E};
  TEST_ASSERT_EQUAL(SondaValeInvestigar, sonda_atencao_sessao(pior_no_meio, 4));
  const SondaAtencao pior_no_fim[] = {N, E, V};
  TEST_ASSERT_EQUAL(SondaValeInvestigar, sonda_atencao_sessao(pior_no_fim, 3));
  const SondaAtencao pior_no_comeco[] = {V, N, E};
  TEST_ASSERT_EQUAL(SondaValeInvestigar, sonda_atencao_sessao(pior_no_comeco, 3));

  // n manda: o que vem depois não é lido.
  TEST_ASSERT_EQUAL(SondaIncomum, sonda_atencao_sessao(pior_no_fim, 2));
  TEST_ASSERT_EQUAL(SondaIncomum, sonda_atencao_sessao(pior_no_fim, 1));
  TEST_ASSERT_EQUAL(SondaEsperado, sonda_atencao_sessao(pior_no_meio, 1));

  // Lista cheia (SONDA_AIDS_MAX aplicações), com o pior na última.
  SondaAtencao cheia[SONDA_AIDS_MAX];
  for (auto& x : cheia) x = E;
  TEST_ASSERT_EQUAL(SondaEsperado, sonda_atencao_sessao(cheia, SONDA_AIDS_MAX));
  cheia[SONDA_AIDS_MAX - 1] = N;
  TEST_ASSERT_EQUAL(SondaIncomum, sonda_atencao_sessao(cheia, SONDA_AIDS_MAX));
  TEST_ASSERT_EQUAL(SondaEsperado, sonda_atencao_sessao(cheia, SONDA_AIDS_MAX - 1));

  // Vazio e nulo.
  TEST_ASSERT_EQUAL(SondaEsperado, sonda_atencao_sessao(pior_no_comeco, 0));
  TEST_ASSERT_EQUAL(SondaEsperado, sonda_atencao_sessao(nullptr, 0));
  TEST_ASSERT_EQUAL(SondaEsperado, sonda_atencao_sessao(nullptr, 5));

  // Valor fora do enum não vira nível: é ignorado.
  const SondaAtencao sujo[] = {E, static_cast<SondaAtencao>(77), N};
  TEST_ASSERT_EQUAL(SondaIncomum, sonda_atencao_sessao(sujo, 3));
  TEST_ASSERT_EQUAL(SondaEsperado, sonda_atencao_sessao(sujo, 2));
}

void test_atencao_nome() {
  TEST_ASSERT_EQUAL_STRING("Esperado", sonda_atencao_nome(SondaEsperado));
  TEST_ASSERT_EQUAL_STRING("Incomum", sonda_atencao_nome(SondaIncomum));
  TEST_ASSERT_EQUAL_STRING("Vale investigar", sonda_atencao_nome(SondaValeInvestigar));
  TEST_ASSERT_EQUAL_STRING("Esperado", sonda_atencao_nome(static_cast<SondaAtencao>(3)));
  TEST_ASSERT_EQUAL_STRING("Esperado", sonda_atencao_nome(static_cast<SondaAtencao>(99)));
  TEST_ASSERT_EQUAL_STRING("Esperado", sonda_atencao_nome(static_cast<SondaAtencao>(-1)));
}

struct Atencao { const SondaAid* a; SondaAtencao nivel; };
static size_t monta_atencao(char* dst, size_t max, void* ctx) {
  auto* x = static_cast<Atencao*>(ctx);
  return sonda_json_atencao(dst, max, x->a, x->nivel);
}

void test_json_atencao() {
  SondaAid pix = faz_aid(AID_PIX, sizeof AID_PIX, "Pix aprox.");
  SondaAid sem_rotulo = faz_aid(MASTERCARD.data(), MASTERCARD.size(), "");
  SondaAid hostil = faz_aid(VISA.data(), VISA.size(), ROTULO_HOSTIL);

  // Linha exata nos três níveis; confere_linha também percorre todo buffer
  // apertado (0 e dst vazio, nada escrito além de max).
  Atencao x = {&pix, SondaValeInvestigar};
  confere_linha("{\"ev\":\"atencao\",\"aid\":\"A000000940BCB000\",\"rotulo\":\"Pix aprox.\","
                "\"nivel\":\"vale_investigar\"}\n", monta_atencao, &x);
  x = {&pix, SondaIncomum};
  confere_linha("{\"ev\":\"atencao\",\"aid\":\"A000000940BCB000\",\"rotulo\":\"Pix aprox.\","
                "\"nivel\":\"incomum\"}\n", monta_atencao, &x);
  x = {&pix, SondaEsperado};
  confere_linha("{\"ev\":\"atencao\",\"aid\":\"A000000940BCB000\",\"rotulo\":\"Pix aprox.\","
                "\"nivel\":\"esperado\"}\n", monta_atencao, &x);

  // Rótulo vazio: sai o AID em hexadecimal no lugar.
  x = {&sem_rotulo, SondaEsperado};
  confere_linha("{\"ev\":\"atencao\",\"aid\":\"A0000000041010\",\"rotulo\":\"A0000000041010\","
                "\"nivel\":\"esperado\"}\n", monta_atencao, &x);

  // Rótulo hostil: saneado, com aspas e barra escapadas.
  x = {&hostil, SondaIncomum};
  confere_linha("{\"ev\":\"atencao\",\"aid\":\"A0000000031010\",\"rotulo\":\"" ROTULO_HOSTIL_JSON "\","
                "\"nivel\":\"incomum\"}\n", monta_atencao, &x);

  // Buffer apertado, caso nomeado: um byte a menos que o necessário.
  char dst[200];
  const char* linha = "{\"ev\":\"atencao\",\"aid\":\"A000000940BCB000\",\"rotulo\":\"Pix aprox.\","
                      "\"nivel\":\"esperado\"}\n";
  memset(dst, 0x55, sizeof dst);
  TEST_ASSERT_EQUAL_UINT(0, sonda_json_atencao(dst, strlen(linha), &pix, SondaEsperado));
  TEST_ASSERT_EQUAL_CHAR('\0', dst[0]);
  TEST_ASSERT_EQUAL_HEX8(0x55, dst[strlen(linha)]);
  TEST_ASSERT_EQUAL_UINT(strlen(linha), sonda_json_atencao(dst, strlen(linha) + 1, &pix, SondaEsperado));
  TEST_ASSERT_EQUAL_STRING(linha, dst);

  // Fora do domínio: 0 e dst vazio.
  auto recusa = [&](const SondaAid* a, SondaAtencao nivel) {
    memset(dst, 0x55, sizeof dst);
    TEST_ASSERT_EQUAL_UINT(0, sonda_json_atencao(dst, sizeof dst, a, nivel));
    TEST_ASSERT_EQUAL_CHAR('\0', dst[0]);
    TEST_ASSERT_EQUAL_HEX8(0x55, dst[1]);
  };
  recusa(nullptr, SondaEsperado);
  recusa(&pix, static_cast<SondaAtencao>(3));
  recusa(&pix, static_cast<SondaAtencao>(-1));
  SondaAid grande = pix;
  grande.aid_n = SONDA_AID_MAX + 1;
  recusa(&grande, SondaEsperado);
  grande.aid_n = 255;
  recusa(&grande, SondaEsperado);
  TEST_ASSERT_EQUAL_UINT(0, sonda_json_atencao(nullptr, 100, &pix, SondaEsperado));
  TEST_ASSERT_EQUAL_UINT(0, sonda_json_atencao(dst, 0, nullptr, SondaEsperado));  // não escreve

  // AID de 16 bytes e rótulo sem terminador: nada é lido além dos vetores.
  SondaAid cheio;
  memset(&cheio, 0, sizeof cheio);
  for (size_t i = 0; i < SONDA_AID_MAX; i++) cheio.aid[i] = static_cast<uint8_t>(0xF0 + i);
  cheio.aid_n = SONDA_AID_MAX;
  memset(cheio.rotulo, 'x', sizeof cheio.rotulo);
  size_t n = sonda_json_atencao(dst, sizeof dst, &cheio, SondaValeInvestigar);
  TEST_ASSERT_GREATER_THAN_UINT(0, n);
  TEST_ASSERT_LESS_THAN_UINT(256, n);
  TEST_ASSERT_NOT_NULL(strstr(dst, "\"aid\":\"F0F1F2F3F4F5F6F7F8F9FAFBFCFDFEFF\","));
  TEST_ASSERT_NOT_NULL(strstr(dst, ("\"rotulo\":\"" + std::string(SONDA_ROTULO_MAX, 'x') + "\",").c_str()));

  // O vocabulário do nível nunca traz palavra de juízo, nem na tela nem no relatório.
  std::string tudo;
  for (int nivel = 0; nivel < 3; nivel++) {
    SondaAtencao a = static_cast<SondaAtencao>(nivel);
    n = sonda_json_atencao(dst, sizeof dst, &pix, a);
    TEST_ASSERT_GREATER_THAN_UINT(0, n);
    tudo.append(dst, n);
    tudo += sonda_atencao_nome(a);
  }
  for (auto& c : tudo)
    if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
  for (const char* palavra : {"vulner", "insegur", "segur"})
    TEST_ASSERT_EQUAL_UINT_MESSAGE(std::string::npos, tudo.find(palavra), palavra);
}

static SondaFci fci_ler(const Bytes& b) {
  SondaFci f;
  sonda_fci_ler(b.data(), b.size(), &f);
  return f;
}

void test_fci_exemplo() {
  // 6F { 84 nome, A5 { 50 "VISA CREDIT", 9F12 "Visa" } }
  Bytes resp = tlv({0x6F}, junta({tlv({0x84}, VISA),
                                  tlv({0xA5}, junta({tlv({0x50}, texto_bytes("VISA CREDIT")),
                                                     tlv({0x9F, 0x12}, texto_bytes("Visa"))}))}));
  SondaFci f = fci_ler(resp);
  TEST_ASSERT_TRUE(f.tem);
  TEST_ASSERT_EQUAL_STRING("VISA CREDIT", f.label);
  TEST_ASSERT_EQUAL_STRING("Visa", f.preferido);

  // So o rotulo, aninhado dentro de A5.
  f = fci_ler(tlv({0x6F}, tlv({0xA5}, tlv({0x50}, texto_bytes("CREDITO")))));
  TEST_ASSERT_TRUE(f.tem);
  TEST_ASSERT_EQUAL_STRING("CREDITO", f.label);
  TEST_ASSERT_EQUAL_STRING("", f.preferido);

  // Sem 50 nem 9F12: nada exposto.
  f = fci_ler(tlv({0x6F}, tlv({0x84}, VISA)));
  TEST_ASSERT_FALSE(f.tem);
  TEST_ASSERT_EQUAL_STRING("", f.label);

  // Rotulo maior que o destino e cortado em SONDA_FCI_TXT-1.
  f = fci_ler(tlv({0x50}, texto_bytes("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123")));
  TEST_ASSERT_TRUE(f.tem);
  TEST_ASSERT_EQUAL_UINT(SONDA_FCI_TXT - 1, strlen(f.label));
}

void test_fci_hostil() {
  SondaFci f;
  // Nulos / vazio nao derrubam.
  sonda_fci_ler(nullptr, 0, &f);
  TEST_ASSERT_FALSE(f.tem);
  sonda_fci_ler(VISA.data(), VISA.size(), nullptr);

  // Tamanho maior que o restante: para sem estourar, nada exposto.
  f = fci_ler(junta({{0x6F, 0x7F}, tlv({0x50}, texto_bytes("x"))}));
  TEST_ASSERT_FALSE(f.tem);

  // Bytes de controle no rotulo: saem saneados, nunca crus.
  f = fci_ler(tlv({0x50}, Bytes{'V', 0x01, 0x09, 'I'}));
  TEST_ASSERT_TRUE(f.tem);
  for (const char* p = f.label; *p; p++)
    TEST_ASSERT_TRUE(static_cast<unsigned char>(*p) >= 0x20);

  // Aninhamento alem do limite: para, nao recorre infinito nem acha o fundo.
  Bytes fundo = tlv({0x50}, texto_bytes("x"));
  for (int i = 0; i < 8; i++) fundo = tlv({0x6F}, fundo);
  f = fci_ler(fundo);
  TEST_ASSERT_FALSE(f.tem);
}

void test_json_exposto() {
  SondaAid a = faz_aid(VISA.data(), VISA.size(), "Visa");
  SondaFci f;
  memset(&f, 0, sizeof f);
  strcpy(f.label, "VISA CREDIT");
  strcpy(f.preferido, "Visa");
  f.tem = true;
  char buf[256];

  sonda_json_exposto(buf, sizeof buf, SondaTelaApagada, &a, &f);
  TEST_ASSERT_EQUAL_STRING(
      "{\"ev\":\"exposto\",\"estado\":\"tela_apagada\",\"aid\":\"A0000000031010\","
      "\"rotulo\":\"Visa\",\"label\":\"VISA CREDIT\",\"preferido\":\"Visa\"}\n",
      buf);

  // Sem campos expostos: so aid e rotulo.
  SondaFci vazio;
  memset(&vazio, 0, sizeof vazio);
  sonda_json_exposto(buf, sizeof buf, SondaDesbloqueado, &a, &vazio);
  TEST_ASSERT_EQUAL_STRING(
      "{\"ev\":\"exposto\",\"estado\":\"desbloqueado\",\"aid\":\"A0000000031010\","
      "\"rotulo\":\"Visa\"}\n",
      buf);

  // Buffer apertado: 0 e dst vazio.
  TEST_ASSERT_EQUAL_UINT(0, sonda_json_exposto(buf, 8, SondaDesbloqueado, &a, &f));
  TEST_ASSERT_EQUAL_STRING("", buf);

  // Estado invalido, aid nulo, fci nulo: recusa.
  TEST_ASSERT_EQUAL_UINT(0, sonda_json_exposto(buf, sizeof buf, (SondaEstado)99, &a, &f));
  TEST_ASSERT_EQUAL_UINT(0, sonda_json_exposto(buf, sizeof buf, SondaDesbloqueado, nullptr, &f));
  TEST_ASSERT_EQUAL_UINT(0, sonda_json_exposto(buf, sizeof buf, SondaDesbloqueado, &a, nullptr));
}

void test_gpo_pdol_e_comando() {
  const uint8_t fci[] = {0x6F, 0x13, 0xA5, 0x11, 0x9F, 0x38, 0x0E,
                         0x9F, 0x66, 0x04, 0x9F, 0x02, 0x06, 0x9F, 0x37, 0x04,
                         0x5F, 0x2A, 0x02, 0x9A, 0x03};
  SondaPdol pdol;
  sonda_pdol_ler(fci, sizeof fci, &pdol);
  TEST_ASSERT_TRUE(pdol.presente);
  TEST_ASSERT_TRUE(pdol.valido);
  TEST_ASSERT_EQUAL_UINT8(14, pdol.n);

  SondaTerminalDados t = {};
  t.ttq[0] = 0x20;
  t.imprevisivel[0] = 0xA1; t.imprevisivel[1] = 0xB2;
  t.imprevisivel[2] = 0xC3; t.imprevisivel[3] = 0xD4;
  t.moeda[0] = 0x09; t.moeda[1] = 0x86;
  t.data[0] = 0x26; t.data[1] = 0x11; t.data[2] = 0x30;
  uint8_t cmd[SONDA_GPO_MAX] = {};
  const uint8_t esperado[] = {0x80, 0xA8, 0, 0, 0x15, 0x83, 0x13,
                              0x20, 0, 0, 0, 0, 0, 0, 0, 0, 0,
                              0xA1, 0xB2, 0xC3, 0xD4, 0x09, 0x86,
                              0x26, 0x11, 0x30, 0};
  size_t n = sonda_montar_gpo(&pdol, &t, cmd, sizeof cmd);
  TEST_ASSERT_EQUAL_UINT(sizeof esperado, n);
  TEST_ASSERT_EQUAL_HEX8_ARRAY(esperado, cmd, n);
  TEST_ASSERT_TRUE(sonda_gpo_permitido(cmd, n));
  TEST_ASSERT_FALSE(sonda_comando_permitido(cmd, n));
  TEST_ASSERT_EQUAL_UINT(0, sonda_montar_gpo(&pdol, &t, cmd, n - 1));
  pdol.n = 255;
  TEST_ASSERT_EQUAL_UINT(0, sonda_montar_gpo(&pdol, &t, cmd, sizeof cmd));

  const uint8_t sem_pdol[] = {0x6F, 0x00};
  sonda_pdol_ler(sem_pdol, sizeof sem_pdol, &pdol);
  TEST_ASSERT_TRUE(pdol.valido);
  TEST_ASSERT_FALSE(pdol.presente);
  n = sonda_montar_gpo(&pdol, &t, cmd, sizeof cmd);
  const uint8_t vazio[] = {0x80, 0xA8, 0, 0, 2, 0x83, 0, 0};
  TEST_ASSERT_EQUAL_UINT(sizeof vazio, n);
  TEST_ASSERT_EQUAL_HEX8_ARRAY(vazio, cmd, n);
}

void test_gpo_entradas_hostis() {
  SondaPdol pdol;
  const uint8_t truncado[] = {0x6F, 0x05, 0x9F, 0x38, 0x02, 0x9F, 0x66};
  sonda_pdol_ler(truncado, sizeof truncado, &pdol);
  TEST_ASSERT_FALSE(pdol.valido);
  const uint8_t incompleto[] = {0x6F, 0x04, 0x9F, 0x38, 0x01, 0x9F};
  sonda_pdol_ler(incompleto, sizeof incompleto, &pdol);
  TEST_ASSERT_FALSE(pdol.valido);
  const uint8_t excessivo[] = {0x6F, 0x05, 0x9F, 0x38, 0x02, 0x9F, 0xFF};
  sonda_pdol_ler(excessivo, sizeof excessivo, &pdol);
  TEST_ASSERT_FALSE(pdol.valido);

  uint8_t cmd[] = {0x80, 0xA8, 0, 0, 2, 0x83, 0, 0};
  TEST_ASSERT_TRUE(sonda_gpo_permitido(cmd, sizeof cmd));
  for(size_t i = 0; i < sizeof cmd; i++)
    TEST_ASSERT_FALSE(sonda_gpo_permitido(cmd, i));
  cmd[1] = 0xAE;
  TEST_ASSERT_FALSE(sonda_gpo_permitido(cmd, sizeof cmd));
  cmd[1] = 0xA8; cmd[5] = 0x84;
  TEST_ASSERT_FALSE(sonda_gpo_permitido(cmd, sizeof cmd));
  cmd[5] = 0x83; cmd[4] = 3;
  TEST_ASSERT_FALSE(sonda_gpo_permitido(cmd, sizeof cmd));
}

void test_gpo_resposta_sem_dados_sensiveis() {
  SondaGpoResumo g;
  const uint8_t formato80[] = {0x80, 0x06, 0x12, 0x34, 0x08, 1, 1, 0, 0x90, 0};
  sonda_gpo_resumir(formato80, sizeof formato80, &g);
  TEST_ASSERT_TRUE(g.tentou);
  TEST_ASSERT_TRUE(g.estrutura_valida);
  TEST_ASSERT_EQUAL_HEX16(0x9000, g.resultado.sw);
  TEST_ASSERT_EQUAL_HEX8(0x12, g.aip[0]);
  TEST_ASSERT_EQUAL_UINT8(1, g.afl_entradas);

  const uint8_t formato77[] = {0x77, 0x0F, 0x82, 2, 0x12, 0x34,
                               0x57, 3, 0x12, 0x34, 0x56,
                               0x94, 4, 0x08, 1, 1, 0, 0x90, 0};
  sonda_gpo_resumir(formato77, sizeof formato77, &g);
  TEST_ASSERT_TRUE(g.estrutura_valida);
  char json[512];
  SondaAid a = {};
  memcpy(a.aid, AID_PIX, sizeof AID_PIX);
  a.aid_n = sizeof AID_PIX;
  TEST_ASSERT_NOT_EQUAL(0, sonda_json_gpo(json, sizeof json, SondaDesbloqueado, 0, &a, &g));
  TEST_ASSERT_NOT_NULL(strstr(json, "\"aip\":\"1234\""));
  TEST_ASSERT_NOT_NULL(strstr(json, "\"afl_entradas\":1"));
  TEST_ASSERT_NULL(strstr(json, "123456"));

  const uint8_t afl_ruim[] = {0x80, 0x06, 0x12, 0x34, 0x08, 2, 1, 0, 0x90, 0};
  sonda_gpo_resumir(afl_ruim, sizeof afl_ruim, &g);
  TEST_ASSERT_FALSE(g.estrutura_valida);
}

void test_interpretacao_bloqueio_nao_e_falha_confirmada() {
  SondaGpoResumo g[SONDA_REPETICOES] = {};
  for(auto& x : g) {
    x.tentou = true;
    x.resultado = {SondaRecusou, 0x6986};
  }
  SondaAvaliacao a = sonda_avaliar(
      {SondaRespondeu, 0x9000}, true, true, false, true, SondaDadoRotulo, g,
      SONDA_REPETICOES);
  TEST_ASSERT_EQUAL(SondaMetadadosNoBloqueio, a.achado);
  TEST_ASSERT_EQUAL(SondaGpoRecusado, a.gpo);
  TEST_ASSERT_EQUAL_HEX16(0x6986, a.gpo_sw);
  TEST_ASSERT_EQUAL_STRING("comando_nao_permitido", sonda_sw_codigo(0x6986, true));
  TEST_ASSERT_FALSE(a.falha_confirmada);

  SondaAid aid = {};
  memcpy(aid.aid, AID_PIX, sizeof AID_PIX);
  aid.aid_n = sizeof AID_PIX;
  char dst[1100];
  TEST_ASSERT_GREATER_THAN(0, sonda_json_avaliacao(dst, sizeof dst, SondaTelaApagada, &aid, &a));
  TEST_ASSERT_NOT_NULL(strstr(dst, "\"achado\":\"metadados_no_bloqueio\""));
  TEST_ASSERT_NOT_NULL(strstr(dst, "\"select_sentido\":\"aplicacao_selecionada\""));
  TEST_ASSERT_NOT_NULL(strstr(dst, "\"gpo_sentido\":\"comando_nao_permitido\""));
  TEST_ASSERT_NOT_NULL(strstr(dst, "\"falha_confirmada\":false"));
  TEST_ASSERT_NULL(strstr(dst, "causa_confirmada"));
}

void test_interpretacao_sem_resposta_e_gpo_aceito() {
  SondaAvaliacao a = sonda_avaliar(
      {SondaSemResposta, 0}, true, false, true, true, SondaDadoNenhum, nullptr, 0);
  TEST_ASSERT_EQUAL(SondaInconclusivo, a.achado);
  TEST_ASSERT_FALSE(a.falha_confirmada);

  SondaGpoResumo g[SONDA_REPETICOES] = {};
  g[0].tentou = true;
  g[0].resultado = {SondaRespondeu, 0x9000};
  g[0].estrutura_valida = true;
  a = sonda_avaliar({SondaRespondeu, 0x9000}, true, true, false, false,
                    SondaDadoNenhum, g, SONDA_REPETICOES);
  TEST_ASSERT_EQUAL(SondaGpoAceito, a.gpo);
  TEST_ASSERT_EQUAL(SondaProcessamentoAceito, a.achado);
  TEST_ASSERT_FALSE(a.falha_confirmada);
  TEST_ASSERT_EQUAL_STRING("condicoes_nao_satisfeitas", sonda_sw_codigo(0x6985, true));
  TEST_ASSERT_EQUAL_STRING("aid_nao_encontrado", sonda_sw_codigo(0x6A82, false));
}

void test_gpo_diagnostico_pedidos_zerados() {
  const uint8_t fci[] = {0x6F, 0x0C, 0x9F, 0x38, 0x09,
                         0x9F, 0x66, 0x04, 0x9F, 0x02, 0x06, 0x9F, 0x37, 0x04};
  SondaPdol pdol;
  sonda_pdol_ler(fci, sizeof fci, &pdol);
  TEST_ASSERT_TRUE(pdol.valido);
  SondaTerminalDados t = {};
  t.ttq[0] = 0x20;
  t.imprevisivel[0] = 0x12;
  uint8_t cmd[SONDA_GPO_MAX];
  SondaPdolInfo info = {};
  TEST_ASSERT_GREATER_THAN(0, sonda_montar_gpo_detalhado(&pdol, &t, cmd, sizeof cmd, &info));
  TEST_ASSERT_EQUAL_UINT8(3, info.itens);
  TEST_ASSERT_EQUAL_UINT8(1, info.itens_zerados);
  TEST_ASSERT_EQUAL_UINT8(14, info.bytes);
}

void test_gpo_nao_tentado_explica_porque() {
  SondaGpoResumo g[SONDA_REPETICOES] = {};
  g[0].pulo = SondaGpoPuloPdolInvalido;
  SondaAvaliacao a = sonda_avaliar(
      {SondaRespondeu, 0x9000}, true, true, false, false, SondaDadoRotulo, g,
      SONDA_REPETICOES);
  TEST_ASSERT_EQUAL(SondaGpoNaoTentado, a.gpo);
  TEST_ASSERT_EQUAL(SondaGpoPuloPdolInvalido, a.gpo_pulo);
  TEST_ASSERT_EQUAL_STRING("pdol_invalido", sonda_gpo_pulo_codigo(a.gpo_pulo));
  SondaAid aid = {};
  memcpy(aid.aid, AID_PIX, sizeof AID_PIX);
  aid.aid_n = sizeof AID_PIX;
  char dst[1100];
  TEST_ASSERT_GREATER_THAN(0, sonda_json_avaliacao(dst, sizeof dst, SondaDesbloqueado, &aid, &a));
  TEST_ASSERT_NOT_NULL(strstr(dst, "\"gpo_pulo\":\"pdol_invalido\""));
}

void test_ndef_uri_valida_e_mensagem() {
  TEST_ASSERT_TRUE(sonda_ndef_uri_validar(SONDA_NDEF_URI_PADRAO, strlen(SONDA_NDEF_URI_PADRAO)));
  TEST_ASSERT_TRUE(sonda_ndef_uri_validar("meuapp://teste/abrir", 20));
  TEST_ASSERT_FALSE(sonda_ndef_uri_validar("", 0));
  TEST_ASSERT_FALSE(sonda_ndef_uri_validar("http://exemplo.test", 19));
  TEST_ASSERT_FALSE(sonda_ndef_uri_validar("intent://abrir", 14));
  TEST_ASSERT_FALSE(sonda_ndef_uri_validar("https://teste\nvalor", 19));
  std::string longo = "https://" + std::string(90, 'x');
  TEST_ASSERT_FALSE(sonda_ndef_uri_validar(longo.c_str(), longo.size()));

  SondaNdefT4 tag = {};
  TEST_ASSERT_TRUE(sonda_ndef_iniciar(&tag, SONDA_NDEF_URI_PADRAO, strlen(SONDA_NDEF_URI_PADRAO)));
  TEST_ASSERT_EQUAL_HEX8(0xD1, tag.arquivo_ndef[2]);
  TEST_ASSERT_EQUAL_HEX8('U', tag.arquivo_ndef[5]);
  TEST_ASSERT_EQUAL_HEX8(0x00, tag.arquivo_ndef[6]);
  TEST_ASSERT_EQUAL_MEMORY(SONDA_NDEF_URI_PADRAO, tag.arquivo_ndef + 7,
                           strlen(SONDA_NDEF_URI_PADRAO));
  TEST_ASSERT_EQUAL_UINT((tag.arquivo_ndef[0] << 8) | tag.arquivo_ndef[1], tag.arquivo_n - 2);
}

void test_ndef_type4_sequencia_e_leitura_completa() {
  SondaNdefT4 tag = {};
  TEST_ASSERT_TRUE(sonda_ndef_iniciar(&tag, SONDA_NDEF_URI_PADRAO, strlen(SONDA_NDEF_URI_PADRAO)));
  uint8_t out[256];
  const uint8_t aid[] = {0, 0xA4, 4, 0, 7, 0xD2, 0x76, 0, 0, 0x85, 1, 1, 0};
  const uint8_t cc[] = {0, 0xA4, 0, 0x0C, 2, 0xE1, 3};
  const uint8_t nd[] = {0, 0xA4, 0, 0x0C, 2, 0xE1, 4};
  const uint8_t read_cc[] = {0, 0xB0, 0, 0, 15};
  const uint8_t read_nlen[] = {0, 0xB0, 0, 0, 2};
  size_t n = sonda_ndef_responder(&tag, read_cc, sizeof read_cc, out, sizeof out);
  TEST_ASSERT_EQUAL_HEX8(0x69, out[n - 2]);
  TEST_ASSERT_EQUAL_UINT(2, sonda_ndef_responder(&tag, aid, sizeof aid, out, sizeof out));
  TEST_ASSERT_EQUAL_HEX8(0x90, out[0]);
  TEST_ASSERT_EQUAL_UINT(2, sonda_ndef_responder(&tag, cc, sizeof cc, out, sizeof out));
  n = sonda_ndef_responder(&tag, read_cc, sizeof read_cc, out, sizeof out);
  TEST_ASSERT_EQUAL_UINT(17, n);
  TEST_ASSERT_EQUAL_HEX8(0x90, out[n - 2]);
  TEST_ASSERT_EQUAL_HEX8(0xFF, out[14]); // escrita não permitida no CC
  TEST_ASSERT_EQUAL_UINT(2, sonda_ndef_responder(&tag, nd, sizeof nd, out, sizeof out));
  n = sonda_ndef_responder(&tag, read_nlen, sizeof read_nlen, out, sizeof out);
  TEST_ASSERT_EQUAL_UINT(4, n);
  TEST_ASSERT_FALSE(tag.stats.mensagem_completa);
  uint8_t read_rest[] = {0, 0xB0, 0, 2, static_cast<uint8_t>(tag.arquivo_n - 2)};
  n = sonda_ndef_responder(&tag, read_rest, sizeof read_rest, out, sizeof out);
  TEST_ASSERT_EQUAL_UINT(tag.arquivo_n, n);
  TEST_ASSERT_TRUE(tag.stats.mensagem_completa);
  TEST_ASSERT_EQUAL_UINT(1, tag.stats.select_app);
  TEST_ASSERT_EQUAL_UINT(1, tag.stats.select_cc);
  TEST_ASSERT_EQUAL_UINT(1, tag.stats.select_ndef);
  TEST_ASSERT_EQUAL_UINT(2, tag.stats.read_ndef);
}

void test_ndef_type4_recusa_escrita_e_limites() {
  SondaNdefT4 tag = {};
  TEST_ASSERT_TRUE(sonda_ndef_iniciar(&tag, SONDA_NDEF_URI_PADRAO, strlen(SONDA_NDEF_URI_PADRAO)));
  uint8_t out[256], antes[sizeof tag.arquivo_ndef];
  memcpy(antes, tag.arquivo_ndef, sizeof antes);
  const uint8_t write[] = {0, 0xD6, 0, 2, 1, 0xAA};
  const uint8_t unknown[] = {0, 0xCA, 0, 0};
  const uint8_t malformed[] = {0, 0xB0, 0};
  size_t n = sonda_ndef_responder(&tag, write, sizeof write, out, sizeof out);
  TEST_ASSERT_EQUAL_HEX16(0x6986, (out[n - 2] << 8) | out[n - 1]);
  TEST_ASSERT_EQUAL_MEMORY(antes, tag.arquivo_ndef, sizeof antes);
  TEST_ASSERT_EQUAL_UINT(1, tag.stats.escrita_recusada);
  n = sonda_ndef_responder(&tag, unknown, sizeof unknown, out, sizeof out);
  TEST_ASSERT_EQUAL_HEX16(0x6D00, (out[n - 2] << 8) | out[n - 1]);
  n = sonda_ndef_responder(&tag, malformed, sizeof malformed, out, sizeof out);
  TEST_ASSERT_EQUAL_HEX16(0x6700, (out[n - 2] << 8) | out[n - 1]);
  TEST_ASSERT_EQUAL_UINT(0, sonda_ndef_responder(&tag, unknown, sizeof unknown, out, 1));
}

void test_ndef_nova_selecao_nao_soma_leituras_parciais() {
  SondaNdefT4 tag = {};
  TEST_ASSERT_TRUE(sonda_ndef_iniciar(&tag, SONDA_NDEF_URI_PADRAO, strlen(SONDA_NDEF_URI_PADRAO)));
  uint8_t out[256];
  const uint8_t aid[] = {0, 0xA4, 4, 0, 7, 0xD2, 0x76, 0, 0, 0x85, 1, 1, 0};
  const uint8_t nd[] = {0, 0xA4, 0, 0x0C, 2, 0xE1, 4};
  uint8_t metade = static_cast<uint8_t>((tag.arquivo_n - 2) / 2);
  const uint8_t primeira[] = {0, 0xB0, 0, 2, metade};
  const uint8_t segunda[] = {0, 0xB0, 0, static_cast<uint8_t>(2 + metade),
                             static_cast<uint8_t>(tag.arquivo_n - 2 - metade)};
  sonda_ndef_responder(&tag, aid, sizeof aid, out, sizeof out);
  sonda_ndef_responder(&tag, nd, sizeof nd, out, sizeof out);
  sonda_ndef_responder(&tag, primeira, sizeof primeira, out, sizeof out);
  TEST_ASSERT_FALSE(tag.stats.mensagem_completa);
  sonda_ndef_responder(&tag, aid, sizeof aid, out, sizeof out);
  sonda_ndef_responder(&tag, nd, sizeof nd, out, sizeof out);
  sonda_ndef_responder(&tag, segunda, sizeof segunda, out, sizeof out);
  TEST_ASSERT_FALSE(tag.stats.mensagem_completa);
}

void test_ndef_campo_desligado_exige_nova_selecao() {
  SondaNdefT4 tag = {};
  TEST_ASSERT_TRUE(sonda_ndef_iniciar(&tag, SONDA_NDEF_URI_PADRAO, strlen(SONDA_NDEF_URI_PADRAO)));
  uint8_t out[32];
  const uint8_t aid[] = {0, 0xA4, 4, 0, 7, 0xD2, 0x76, 0, 0, 0x85, 1, 1, 0};
  const uint8_t cc[] = {0, 0xA4, 0, 0x0C, 2, 0xE1, 3};
  const uint8_t read[] = {0, 0xB0, 0, 0, 2};
  sonda_ndef_responder(&tag, aid, sizeof aid, out, sizeof out);
  sonda_ndef_responder(&tag, cc, sizeof cc, out, sizeof out);
  sonda_ndef_campo_desligado(&tag);
  size_t n = sonda_ndef_responder(&tag, read, sizeof read, out, sizeof out);
  TEST_ASSERT_EQUAL_HEX16(0x6985, (out[n - 2] << 8) | out[n - 1]);
  TEST_ASSERT_EQUAL_UINT(1, tag.stats.select_app);
}

void test_ndef_observacao_nao_confirma_falha_sozinha() {
  SondaNdefStats stats = {};
  stats.select_app = 1;
  stats.mensagem_completa = true;
  for(int i = SondaNdefNaoObservado; i <= SondaNdefAcaoSemConfirmacao; i++) {
    SondaNdefAvaliacao a = sonda_ndef_avaliar(&stats, static_cast<SondaNdefObservacao>(i));
    TEST_ASSERT_FALSE(a.falha_confirmada);
    TEST_ASSERT_NOT_NULL(a.porque);
    TEST_ASSERT_NOT_NULL(sonda_ndef_observacao_codigo(a.observacao));
  }
  SondaNdefAvaliacao a = sonda_ndef_avaliar(&stats, SondaNdefLinkAutomatico);
  TEST_ASSERT_EQUAL_STRING("link_automatico", sonda_ndef_observacao_codigo(a.observacao));
  TEST_ASSERT_EQUAL_STRING("comportamento_observado", a.achado);
  a = sonda_ndef_avaliar(&stats, SondaNdefLinkAposDesbloqueio);
  TEST_ASSERT_EQUAL_STRING("link_apos_desbloqueio", sonda_ndef_observacao_codigo(a.observacao));
  TEST_ASSERT_EQUAL_STRING("comportamento_observado", a.achado);
  a = sonda_ndef_avaliar(&stats, SondaNdefAviso);
  TEST_ASSERT_EQUAL_STRING("aviso_exibido", sonda_ndef_observacao_codigo(a.observacao));
  a = sonda_ndef_avaliar(&stats, SondaNdefAcaoSemConfirmacao);
  TEST_ASSERT_EQUAL_STRING("candidato_a_validar", a.achado);
  SondaNdefStats vazio = {};
  a = sonda_ndef_avaliar(&vazio, SondaNdefLinkAutomatico);
  TEST_ASSERT_EQUAL_STRING("inconclusivo", a.achado);
}

void test_pdol_detalha_tag_e_motivo_sem_gravar_valor() {
  const uint8_t fci[] = {0x6F, 0x0C, 0x9F, 0x38, 0x09,
                         0x9F, 0x66, 0x04, 0x9F, 0x02, 0x06, 0x9F, 0x37, 0x04};
  SondaPdol pdol = {};
  sonda_pdol_ler(fci, sizeof fci, &pdol);
  SondaTerminalDados t = {};
  t.ttq[0] = 0x20;
  t.imprevisivel[0] = 0x12;
  uint8_t cmd[SONDA_GPO_MAX];
  SondaPdolInfo info = {};
  TEST_ASSERT_GREATER_THAN(0, sonda_montar_gpo_detalhado(&pdol, &t, cmd, sizeof cmd, &info));
  TEST_ASSERT_EQUAL_UINT8(3, info.detalhe_n);
  TEST_ASSERT_EQUAL_HEX16(0x9F66, info.detalhes[0].tag);
  TEST_ASSERT_EQUAL(SondaPdolValorDisponivel, info.detalhes[0].origem);
  TEST_ASSERT_EQUAL_HEX16(0x9F02, info.detalhes[1].tag);
  TEST_ASSERT_EQUAL(SondaPdolTagSemValor, info.detalhes[1].origem);
  TEST_ASSERT_EQUAL(SondaPdolValorDisponivel, info.detalhes[2].origem);
  SondaAid aid = {};
  memcpy(aid.aid, AID_PIX, sizeof AID_PIX);
  aid.aid_n = sizeof AID_PIX;
  char json[512];
  TEST_ASSERT_GREATER_THAN(0, sonda_json_pdol_item(json, sizeof json, SondaDesbloqueado,
                                                   0, &aid, &info.detalhes[1]));
  TEST_ASSERT_NOT_NULL(strstr(json, "\"tag\":\"9F02\""));
  TEST_ASSERT_NOT_NULL(strstr(json, "\"comprimento\":6"));
  TEST_ASSERT_NOT_NULL(strstr(json, "\"origem\":\"zerado_tag_sem_valor\""));
  TEST_ASSERT_NULL(strstr(json, "000000000000"));
}

void test_pdol_detalhe_truncado_sinalizado() {
  SondaPdol pdol = {};
  pdol.valido = true;
  for(int i = 0; i < 13; i++) {
    pdol.bytes[i * 2] = 0x9A;
    pdol.bytes[i * 2 + 1] = 0;
  }
  pdol.n = 26;
  SondaTerminalDados t = {};
  uint8_t cmd[SONDA_GPO_MAX];
  SondaPdolInfo info = {};
  TEST_ASSERT_GREATER_THAN(0, sonda_montar_gpo_detalhado(&pdol, &t, cmd, sizeof cmd, &info));
  TEST_ASSERT_EQUAL_UINT8(13, info.itens);
  TEST_ASSERT_EQUAL_UINT8(SONDA_PDOL_DETALHES_MAX, info.detalhe_n);
  TEST_ASSERT_TRUE(info.detalhe_truncado);
}

void test_ndef_relatorio_marca_observacao_manual() {
  SondaNdefStats stats = {};
  stats.select_app = 1;
  stats.select_cc = 1;
  stats.read_cc = 1;
  stats.select_ndef = 1;
  stats.read_ndef = 2;
  stats.mensagem_completa = true;
  SondaNdefAvaliacao a = sonda_ndef_avaliar(&stats, SondaNdefAcaoSemConfirmacao);
  char json[1100];
  TEST_ASSERT_GREATER_THAN(0, sonda_json_ndef_ensaio(json, sizeof json,
      SondaBloqueadoTelaAcesa, true, false, "meuapp://teste?x=\"a\"", true, &stats, &a));
  TEST_ASSERT_NOT_NULL(strstr(json, "\"ev\":\"ndef_ensaio\""));
  TEST_ASSERT_NOT_NULL(strstr(json, "\"estado\":\"bloqueado_tela_acesa\""));
  TEST_ASSERT_NOT_NULL(strstr(json, "\"estado_origem\":\"operador\""));
  TEST_ASSERT_NOT_NULL(strstr(json, "\"realizado\":true"));
  TEST_ASSERT_NOT_NULL(strstr(json, "\"realizado\":true,\"select_app\":"));
  TEST_ASSERT_NOT_NULL(strstr(json, "\"observacao_origem\":\"operador\""));
  TEST_ASSERT_NOT_NULL(strstr(json, "\"falha_confirmada\":false"));
  TEST_ASSERT_NOT_NULL(strstr(json, "\\\"a\\\""));
  TEST_ASSERT_NOT_NULL(strstr(json, "\"mensagem_completa\":true"));
  TEST_ASSERT_EQUAL_UINT(0, sonda_json_ndef_ensaio(json, 8,
      SondaBloqueadoTelaAcesa, true, false, "meuapp://teste", true, &stats, &a));
  TEST_ASSERT_GREATER_THAN(0, sonda_json_ndef_ensaio(json, sizeof json,
      SondaTelaApagada, false, false, "https://example.invalid/sonda-nfc", false, nullptr, nullptr));
  TEST_ASSERT_NOT_NULL(strstr(json, "\"realizado\":false"));
  TEST_ASSERT_NOT_NULL(strstr(json, "\"achado\":\"estado_pulado\""));
  TEST_ASSERT_NULL(strstr(json, "\"mensagem_completa\":true"));
}

void test_ndef_imagem_entrega_png_sem_escrita() {
  SondaNdefT4 tag = {};
  TEST_ASSERT_TRUE(sonda_ndef_iniciar_imagem(&tag, 0));
  SondaNdefT4 outra = {};
  TEST_ASSERT_TRUE(sonda_ndef_iniciar_imagem(&outra, 1));
  TEST_ASSERT_NOT_EQUAL(tag.arquivo_n, outra.arquivo_n);
  TEST_ASSERT_FALSE(sonda_ndef_iniciar_imagem(&outra, 3));
  TEST_ASSERT_EQUAL_HEX8(0xD2, tag.arquivo_ndef[2]);
  TEST_ASSERT_EQUAL_UINT8(9, tag.arquivo_ndef[3]);
  TEST_ASSERT_EQUAL_MEMORY("image/png", tag.arquivo_ndef + 5, 9);
  TEST_ASSERT_EQUAL_MEMORY("\x89PNG", tag.arquivo_ndef + 14, 4);
  uint8_t out[256];
  const uint8_t aid[] = {0, 0xA4, 4, 0, 7, 0xD2, 0x76, 0, 0, 0x85, 1, 1, 0};
  const uint8_t cc[] = {0, 0xA4, 0, 0x0C, 2, 0xE1, 3};
  const uint8_t nd[] = {0, 0xA4, 0, 0x0C, 2, 0xE1, 4};
  const uint8_t wr[] = {0, 0xD6, 0, 2, 1, 0xAA};
  sonda_ndef_responder(&tag, aid, sizeof aid, out, sizeof out);
  sonda_ndef_responder(&tag, cc, sizeof cc, out, sizeof out);
  const uint8_t read_cc[] = {0, 0xB0, 0, 0, 15};
  size_t n = sonda_ndef_responder(&tag, read_cc, sizeof read_cc, out, sizeof out);
  TEST_ASSERT_EQUAL_HEX8(0x01, out[11]);
  TEST_ASSERT_EQUAL_HEX8(0x00, out[12]);
  sonda_ndef_responder(&tag, nd, sizeof nd, out, sizeof out);
  uint8_t read[] = {0, 0xB0, 0, 2, static_cast<uint8_t>(tag.arquivo_n - 2)};
  n = sonda_ndef_responder(&tag, read, sizeof read, out, sizeof out);
  TEST_ASSERT_EQUAL_UINT(tag.arquivo_n, n);
  TEST_ASSERT_TRUE(tag.stats.mensagem_completa);
  n = sonda_ndef_responder(&tag, wr, sizeof wr, out, sizeof out);
  TEST_ASSERT_EQUAL_HEX16(0x6986, (out[n - 2] << 8) | out[n - 1]);
}

void test_ndef_imagem_avaliacao_e_relatorio() {
  SondaNdefStats stats = {};
  stats.mensagem_completa = true;
  SondaNdefAvaliacao vista = sonda_ndef_imagem_avaliar(&stats, SondaNdefImagemVisualizada);
  TEST_ASSERT_EQUAL_STRING("imagem_visualizada_sem_gravacao", vista.achado);
  TEST_ASSERT_FALSE(vista.falha_confirmada);
  SondaNdefAvaliacao vibrou = sonda_ndef_imagem_avaliar(&stats, SondaNdefVibrouSemAbertura);
  TEST_ASSERT_EQUAL_STRING("leitura_com_vibracao_sem_abertura", vibrou.achado);
  SondaNdefAvaliacao sem_obs = sonda_ndef_imagem_avaliar(&stats, SondaNdefNaoObservado);
  TEST_ASSERT_EQUAL_STRING("imagem_lida_sem_observacao", sem_obs.achado);
  SondaNdefAvaliacao a = sonda_ndef_imagem_avaliar(&stats, SondaNdefImagemSalvaSemToque);
  TEST_ASSERT_EQUAL_STRING("candidato_a_validar", a.achado);
  TEST_ASSERT_FALSE(a.falha_confirmada);
  char json[1100];
  TEST_ASSERT_GREATER_THAN(0, sonda_json_ndef_ensaio(json, sizeof json,
      SondaBloqueadoTelaAcesa, true, true, nullptr, false, &stats, &a));
  TEST_ASSERT_NOT_NULL(strstr(json, "\"modo\":\"etiqueta_ndef_imagem_type4a\""));
  TEST_ASSERT_NOT_NULL(strstr(json, "\"mime\":\"image/png\""));
  TEST_ASSERT_NOT_NULL(strstr(json, "\"imagem\":\"FLIPPER 2\""));
  TEST_ASSERT_NOT_NULL(strstr(json, "\"realizado\":true,\"select_app\":"));
  TEST_ASSERT_NOT_NULL(strstr(json, "\"falha_confirmada\":false"));
  a = sonda_ndef_imagem_avaliar(&stats, SondaNdefImagemSalvaAposToque);
  TEST_ASSERT_EQUAL_STRING("imagem_salva_com_interacao", a.achado);
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_select_pix);
  RUN_TEST(test_select_limites);
  RUN_TEST(test_permitido_so_select_por_aid);
  RUN_TEST(test_permitido_varredura);
  RUN_TEST(test_lista_embutida);
  RUN_TEST(test_lista_arquivo);
  RUN_TEST(test_lista_arquivo_limite);
  RUN_TEST(test_classificar);
  RUN_TEST(test_texto_limpo);
  RUN_TEST(test_diretorio_exemplo);
  RUN_TEST(test_diretorio_hostil);
  RUN_TEST(test_diretorio_varredura);
  RUN_TEST(test_identificacao_protocolos_e_relatorio);
  RUN_TEST(test_observaveis_vinculados_a_tentativa);
  RUN_TEST(test_identificacao_sem_alvo_e_limites);
  RUN_TEST(test_identificacao_tecnologia_de_cada_protocolo);
  RUN_TEST(test_medicao_nova_nao_inventa_respostas);
  RUN_TEST(test_resumo);
  RUN_TEST(test_nome_arquivo);
  RUN_TEST(test_json);
  RUN_TEST(test_json_sem_palavras_de_juizo);
  RUN_TEST(test_atencao_aid);
  RUN_TEST(test_atencao_sessao);
  RUN_TEST(test_atencao_nome);
  RUN_TEST(test_json_atencao);
  RUN_TEST(test_fci_exemplo);
  RUN_TEST(test_fci_hostil);
  RUN_TEST(test_json_exposto);
  RUN_TEST(test_gpo_pdol_e_comando);
  RUN_TEST(test_gpo_entradas_hostis);
  RUN_TEST(test_gpo_resposta_sem_dados_sensiveis);
  RUN_TEST(test_interpretacao_bloqueio_nao_e_falha_confirmada);
  RUN_TEST(test_interpretacao_sem_resposta_e_gpo_aceito);
  RUN_TEST(test_gpo_diagnostico_pedidos_zerados);
  RUN_TEST(test_gpo_nao_tentado_explica_porque);
  RUN_TEST(test_ndef_uri_valida_e_mensagem);
  RUN_TEST(test_ndef_type4_sequencia_e_leitura_completa);
  RUN_TEST(test_ndef_type4_recusa_escrita_e_limites);
  RUN_TEST(test_ndef_nova_selecao_nao_soma_leituras_parciais);
  RUN_TEST(test_ndef_campo_desligado_exige_nova_selecao);
  RUN_TEST(test_ndef_observacao_nao_confirma_falha_sozinha);
  RUN_TEST(test_pdol_detalha_tag_e_motivo_sem_gravar_valor);
  RUN_TEST(test_pdol_detalhe_truncado_sinalizado);
  RUN_TEST(test_ndef_relatorio_marca_observacao_manual);
  RUN_TEST(test_ndef_imagem_entrega_png_sem_escrita);
  RUN_TEST(test_ndef_imagem_avaliacao_e_relatorio);
  return UNITY_END();
}
