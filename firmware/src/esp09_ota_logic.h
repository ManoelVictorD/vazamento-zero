// ESP-09 resolucao integral (2026-12-21): OTA assinado A/B, anti-
// rollback na instalacao, confirmacao de saude com retorno automatico
// e modelo executavel de bancada (partida, watchdog, troca A/B,
// retorno) em logica pura, sem Arduino e sem rede. O mesmo codigo de
// decisao roda no aparelho (esp09_ota.h) e no teste de host.
//
// Formato do pacote OTA (bundle): cabecalho fixo de 112 bytes +
// imagem. Cabecalho: magic "ESP9", versao 1, sequencia monotonica
// (uint32 BE), tamanho da imagem (uint32 BE), SHA-256 da imagem e
// assinatura ECDSA P-256 (r||s) sobre os 48 primeiros bytes. O
// aparelho verifica assinatura e sequencia ANTES de escrever qualquer
// byte na particao inativa e so ativa a nova particao depois que o
// SHA-256 do fluxo recebido confere com o assinado. Downgrade e
// recusado na instalacao, nao so detectado na partida.
#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>

namespace vazamentozero {
namespace ota {

// ---- SHA-256 (FIPS 180-4), proprio, sem dependencia ----
namespace detalhe {
inline uint32_t Rodar(uint32_t x, int n) { return (x >> n) | (x << (32 - n)); }
struct Sha256 {
  uint32_t h[8] = {0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a,
                   0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19};
  uint8_t bloco[64] = {};
  std::size_t usado = 0;
  uint64_t total = 0;
  void Comprimir(const uint8_t* p) {
    static constexpr uint32_t k[64] = {
        0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,
        0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,
        0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,
        0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,
        0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,
        0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,
        0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,
        0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2};
    uint32_t w[64];
    for (int i = 0; i < 16; ++i)
      w[i] = (uint32_t(p[4*i]) << 24) | (uint32_t(p[4*i+1]) << 16) |
             (uint32_t(p[4*i+2]) << 8) | uint32_t(p[4*i+3]);
    for (int i = 16; i < 64; ++i) {
      const uint32_t s0 = Rodar(w[i-15],7) ^ Rodar(w[i-15],18) ^ (w[i-15] >> 3);
      const uint32_t s1 = Rodar(w[i-2],17) ^ Rodar(w[i-2],19) ^ (w[i-2] >> 10);
      w[i] = w[i-16] + s0 + w[i-7] + s1;
    }
    uint32_t a=h[0],b=h[1],c=h[2],d=h[3],e=h[4],f=h[5],g=h[6],hh=h[7];
    for (int i = 0; i < 64; ++i) {
      const uint32_t t1 = hh + (Rodar(e,6)^Rodar(e,11)^Rodar(e,25)) +
          ((e & f) ^ (~e & g)) + k[i] + w[i];
      const uint32_t t2 = (Rodar(a,2)^Rodar(a,13)^Rodar(a,22)) +
          ((a & b) ^ (a & c) ^ (b & c));
      hh=g; g=f; f=e; e=d+t1; d=c; c=b; b=a; a=t1+t2;
    }
    h[0]+=a; h[1]+=b; h[2]+=c; h[3]+=d; h[4]+=e; h[5]+=f; h[6]+=g; h[7]+=hh;
  }
  void Atualizar(const uint8_t* dados, std::size_t n) {
    total += n;
    while (n > 0) {
      const std::size_t cabe = 64 - usado;
      const std::size_t leva = n < cabe ? n : cabe;
      std::memcpy(bloco + usado, dados, leva);
      usado += leva; dados += leva; n -= leva;
      if (usado == 64) { Comprimir(bloco); usado = 0; }
    }
  }
  void Finalizar(uint8_t saida[32]) {
    const uint64_t bits = total * 8;
    const uint8_t um = 0x80, zero = 0;
    Atualizar(&um, 1);
    while (usado != 56) Atualizar(&zero, 1);
    uint8_t len[8];
    for (int i = 0; i < 8; ++i) len[i] = uint8_t(bits >> (56 - 8*i));
    std::memcpy(bloco + 56, len, 8);
    Comprimir(bloco);
    for (int i = 0; i < 8; ++i) {
      saida[4*i] = uint8_t(h[i] >> 24); saida[4*i+1] = uint8_t(h[i] >> 16);
      saida[4*i+2] = uint8_t(h[i] >> 8); saida[4*i+3] = uint8_t(h[i]);
    }
  }
};
inline bool IgualConstante(const uint8_t* a, const uint8_t* b, std::size_t n) {
  uint8_t dif = 0;
  for (std::size_t i = 0; i < n; ++i) dif |= uint8_t(a[i] ^ b[i]);
  return dif == 0;
}

// ---- Aritmetica modular P-256 (8 limbs de 32 bits, little-endian) ----
// Multiplicacao modular por deslocamento e soma: simples, auditavel e
// suficiente para verificar uma assinatura por atualizacao. Nenhum
// segredo passa por aqui (so chave publica e assinatura), entao tempo
// variavel nao vaza nada.
struct Num { uint32_t v[8]; };
inline int Comparar(const Num& a, const Num& b) {
  for (int i = 7; i >= 0; --i) {
    if (a.v[i] != b.v[i]) return a.v[i] > b.v[i] ? 1 : -1;
  }
  return 0;
}
inline bool EhZero(const Num& a) {
  uint32_t acc = 0;
  for (int i = 0; i < 8; ++i) acc |= a.v[i];
  return acc == 0;
}
inline Num SomarCru(const Num& a, const Num& b, uint32_t* carry) {
  Num r; uint64_t c = 0;
  for (int i = 0; i < 8; ++i) {
    c += uint64_t(a.v[i]) + b.v[i];
    r.v[i] = uint32_t(c); c >>= 32;
  }
  *carry = uint32_t(c);
  return r;
}
inline Num SubtrairCru(const Num& a, const Num& b) {
  Num r; uint64_t empresta = 0;
  for (int i = 0; i < 8; ++i) {
    const uint64_t ai = a.v[i];
    const uint64_t sub = uint64_t(b.v[i]) + empresta;
    r.v[i] = uint32_t(ai - sub);
    empresta = ai < sub ? 1 : 0;
  }
  return r;
}
inline Num SomarMod(const Num& a, const Num& b, const Num& mod) {
  uint32_t carry = 0;
  Num r = SomarCru(a, b, &carry);
  if (carry || Comparar(r, mod) >= 0) r = SubtrairCru(r, mod);
  return r;
}
inline Num SubtrairMod(const Num& a, const Num& b, const Num& mod) {
  if (Comparar(a, b) >= 0) return SubtrairCru(a, b);
  uint32_t carry = 0;
  return SomarCru(SubtrairCru(a, b), mod, &carry);
}
inline Num DobrarMod(const Num& a, const Num& mod) {
  return SomarMod(a, a, mod);
}
inline Num MultiplicarMod(const Num& a, const Num& b, const Num& mod) {
  Num r = {{0,0,0,0,0,0,0,0}};
  Num base = a;
  for (int i = 0; i < 256; ++i) {
    if ((b.v[i / 32] >> (i % 32)) & 1u) r = SomarMod(r, base, mod);
    base = DobrarMod(base, mod);
  }
  return r;
}
inline Num PotenciaMod(const Num& a, const Num& exp, const Num& mod) {
  Num r = {{1,0,0,0,0,0,0,0}};
  Num base = a;
  for (int i = 0; i < 256; ++i) {
    if ((exp.v[i / 32] >> (i % 32)) & 1u)
      r = MultiplicarMod(r, base, mod);
    base = MultiplicarMod(base, base, mod);
  }
  return r;
}
inline Num DeBytes(const uint8_t* p) {  // 32 bytes big-endian
  Num r;
  for (int i = 0; i < 8; ++i) {
    const uint8_t* q = p + 4 * (7 - i);
    r.v[i] = (uint32_t(q[0]) << 24) | (uint32_t(q[1]) << 16) |
             (uint32_t(q[2]) << 8) | uint32_t(q[3]);
  }
  return r;
}
// Constantes NIST P-256 (FIPS 186-4 / SEC 2), limbs little-endian.
inline Num PrimoP() {
  return Num{{0xffffffffu,0xffffffffu,0xffffffffu,0x00000000u,
              0x00000000u,0x00000000u,0x00000001u,0xffffffffu}};
}
inline Num OrdemN() {
  return Num{{0xfc632551u,0xf3b9cac2u,0xa7179e84u,0xbce6faadu,
              0xffffffffu,0xffffffffu,0x00000000u,0xffffffffu}};
}
inline Num GeradorX() {
  return Num{{0xd898c296u,0xf4a13945u,0x2deb33a0u,0x77037d81u,
              0x63a440f2u,0xf8bce6e5u,0xe12c4247u,0x6b17d1f2u}};
}
inline Num GeradorY() {
  return Num{{0x37bf51f5u,0xcbb64068u,0x6b315eceu,0x2bce3357u,
              0x7c0f9e16u,0x8ee7eb4au,0xfe1a7f9bu,0x4fe342e2u}};
}
inline Num CurvaB() {
  return Num{{0x27d2604bu,0x3bce3c3eu,0xcc53b0f6u,0x651d06b0u,
              0x769886bcu,0xb3ebbd55u,0xaa3a93e7u,0x5ac635d8u}};
}

struct Ponto { Num x, y, z; bool infinito; };
inline Ponto DobrarPonto(const Ponto& p) {
  const Num mod = PrimoP();
  if (p.infinito || EhZero(p.y)) return Ponto{p.x, p.y, p.z, true};
  const Num y2 = MultiplicarMod(p.y, p.y, mod);
  const Num s = MultiplicarMod(
      Num{{4,0,0,0,0,0,0,0}}, MultiplicarMod(p.x, y2, mod), mod);
  const Num z2 = MultiplicarMod(p.z, p.z, mod);
  const Num m = MultiplicarMod(
      Num{{3,0,0,0,0,0,0,0}},
      MultiplicarMod(SubtrairMod(p.x, z2, mod), SomarMod(p.x, z2, mod), mod),
      mod);
  const Num x3 = SubtrairMod(
      MultiplicarMod(m, m, mod), DobrarMod(s, mod), mod);
  const Num y4 = MultiplicarMod(y2, y2, mod);
  const Num y3 = SubtrairMod(
      MultiplicarMod(m, SubtrairMod(s, x3, mod), mod),
      MultiplicarMod(Num{{8,0,0,0,0,0,0,0}}, y4, mod), mod);
  const Num z3 = DobrarMod(MultiplicarMod(p.y, p.z, mod), mod);
  return Ponto{x3, y3, z3, false};
}
inline Ponto SomarPontos(const Ponto& p, const Ponto& q) {
  const Num mod = PrimoP();
  if (p.infinito) return q;
  if (q.infinito) return p;
  const Num z1z1 = MultiplicarMod(p.z, p.z, mod);
  const Num z2z2 = MultiplicarMod(q.z, q.z, mod);
  const Num u1 = MultiplicarMod(p.x, z2z2, mod);
  const Num u2 = MultiplicarMod(q.x, z1z1, mod);
  const Num s1 = MultiplicarMod(p.y, MultiplicarMod(q.z, z2z2, mod), mod);
  const Num s2 = MultiplicarMod(q.y, MultiplicarMod(p.z, z1z1, mod), mod);
  if (Comparar(u1, u2) == 0) {
    if (Comparar(s1, s2) != 0) return Ponto{p.x, p.y, p.z, true};
    return DobrarPonto(p);
  }
  const Num h = SubtrairMod(u2, u1, mod);
  const Num dois_h = DobrarMod(h, mod);
  const Num i = MultiplicarMod(dois_h, dois_h, mod);
  const Num j = MultiplicarMod(h, i, mod);
  const Num r = DobrarMod(SubtrairMod(s2, s1, mod), mod);
  const Num v = MultiplicarMod(u1, i, mod);
  const Num x3 = SubtrairMod(
      SubtrairMod(MultiplicarMod(r, r, mod), j, mod), DobrarMod(v, mod), mod);
  const Num y3 = SubtrairMod(
      MultiplicarMod(r, SubtrairMod(v, x3, mod), mod),
      DobrarMod(MultiplicarMod(s1, j, mod), mod), mod);
  const Num soma_z = SomarMod(p.z, q.z, mod);
  const Num z3 = MultiplicarMod(
      SubtrairMod(SubtrairMod(MultiplicarMod(soma_z, soma_z, mod), z1z1, mod),
                  z2z2, mod),
      h, mod);
  return Ponto{x3, y3, z3, false};
}
inline Ponto MultiplicarEscalar(const Num& k, const Ponto& p) {
  Ponto r{p.x, p.y, p.z, true};
  Ponto base = p;
  for (int i = 0; i < 256; ++i) {
    if ((k.v[i / 32] >> (i % 32)) & 1u) r = SomarPontos(r, base);
    base = DobrarPonto(base);
  }
  return r;
}
}  // namespace detalhe

// Verifica ECDSA P-256 com SHA-256 sobre os dados, assinatura r||s e
// chave publica X||Y (64 bytes cada). Falso para qualquer entrada
// fora da curva, r/s fora de [1, n-1] ou assinatura divergente.
inline bool VerificarEcdsaP256(const uint8_t chave_publica[64],
                               const uint8_t* dados, std::size_t dados_len,
                               const uint8_t assinatura[64]) {
  using namespace detalhe;
  const Num p = PrimoP();
  const Num n = OrdemN();
  const Num qx = DeBytes(chave_publica);
  const Num qy = DeBytes(chave_publica + 32);
  if (Comparar(qx, p) >= 0 || Comparar(qy, p) >= 0) return false;
  // Q precisa estar na curva y^2 = x^3 - 3x + b (mod p).
  const Num esquerda = MultiplicarMod(qy, qy, p);
  const Num x3 = MultiplicarMod(MultiplicarMod(qx, qx, p), qx, p);
  const Num tres_x = MultiplicarMod(Num{{3,0,0,0,0,0,0,0}}, qx, p);
  const Num direita = SomarMod(SubtrairMod(x3, tres_x, p), CurvaB(), p);
  if (Comparar(esquerda, direita) != 0) return false;
  const Num r = DeBytes(assinatura);
  const Num s = DeBytes(assinatura + 32);
  const Num um = Num{{1,0,0,0,0,0,0,0}};
  if (Comparar(r, um) < 0 || Comparar(r, n) >= 0) return false;
  if (Comparar(s, um) < 0 || Comparar(s, n) >= 0) return false;
  uint8_t resumo[32];
  Sha256 sha;
  sha.Atualizar(dados, dados_len);
  sha.Finalizar(resumo);
  Num e = DeBytes(resumo);
  if (Comparar(e, n) >= 0) e = SubtrairCru(e, n);
  const Num n_menos_2 = SubtrairCru(n, Num{{2,0,0,0,0,0,0,0}});
  const Num w = PotenciaMod(s, n_menos_2, n);
  const Num u1 = MultiplicarMod(e, w, n);
  const Num u2 = MultiplicarMod(r, w, n);
  const Ponto g{GeradorX(), GeradorY(), um, false};
  const Ponto q{qx, qy, um, false};
  const Ponto soma = SomarPontos(MultiplicarEscalar(u1, g),
                                 MultiplicarEscalar(u2, q));
  if (soma.infinito) return false;
  const Num p_menos_2 = SubtrairCru(p, Num{{2,0,0,0,0,0,0,0}});
  const Num z_inv = PotenciaMod(soma.z, p_menos_2, p);
  Num x_afim = MultiplicarMod(
      soma.x, MultiplicarMod(z_inv, z_inv, p), p);
  if (Comparar(x_afim, n) >= 0) x_afim = SubtrairCru(x_afim, n);
  return Comparar(x_afim, r) == 0;
}

// ---- Cabecalho do pacote OTA ----
inline constexpr std::size_t kCabecalhoOtaBytes = 112;
inline constexpr std::size_t kCabecalhoAssinadoBytes = 48;

struct ManifestoOta {
  uint32_t sequencia = 0;
  uint32_t tamanho_imagem = 0;
  uint8_t sha256_imagem[32] = {};
};

enum class ResultadoOta {
  kOk,
  kFormatoInvalido,
  kAssinaturaInvalida,
  kDowngradeRecusado,
  kTamanhoInvalido,
  kHashDivergente,
};

inline uint32_t LerU32Be(const uint8_t* p) {
  return (uint32_t(p[0]) << 24) | (uint32_t(p[1]) << 16) |
         (uint32_t(p[2]) << 8) | uint32_t(p[3]);
}

// Decisao completa antes de escrever: formato, assinatura ECDSA,
// anti-rollback na instalacao (sequencia menor que a persistida e
// recusada aqui) e tamanho dentro da particao de destino.
inline ResultadoOta VerificarManifesto(const uint8_t cabecalho[112],
                                       const uint8_t chave_publica[64],
                                       uint32_t sequencia_persistida,
                                       uint32_t capacidade_particao,
                                       ManifestoOta* manifesto) {
  if (std::memcmp(cabecalho, "ESP9", 4) != 0 || cabecalho[4] != 1)
    return ResultadoOta::kFormatoInvalido;
  ManifestoOta m;
  m.sequencia = LerU32Be(cabecalho + 8);
  m.tamanho_imagem = LerU32Be(cabecalho + 12);
  std::memcpy(m.sha256_imagem, cabecalho + 16, 32);
  if (!VerificarEcdsaP256(chave_publica, cabecalho,
                          kCabecalhoAssinadoBytes, cabecalho + 48))
    return ResultadoOta::kAssinaturaInvalida;
  if (m.sequencia < sequencia_persistida)
    return ResultadoOta::kDowngradeRecusado;
  if (m.tamanho_imagem == 0 || m.tamanho_imagem > capacidade_particao)
    return ResultadoOta::kTamanhoInvalido;
  if (manifesto) *manifesto = m;
  return ResultadoOta::kOk;
}

// ---- Saude pos-OTA: confirmar ou retornar ----
// A nova imagem parte em estado pendente. Se os autotestes passam
// dentro da janela, confirma e ela vira definitiva; se falham ou a
// janela expira sem confirmacao (travamento, watchdog), o aparelho
// retorna a particao anterior. Sem confirmacao, nunca confirma.
enum class DecisaoSaude { kAguardar, kConfirmar, kRetornarAnterior };

inline DecisaoSaude DecidirSaude(bool pendente, bool autotestes_ok,
                                 uint32_t decorrido_ms,
                                 uint32_t janela_ms) {
  if (!pendente) return DecisaoSaude::kAguardar;
  if (!autotestes_ok) return DecisaoSaude::kRetornarAnterior;
  if (decorrido_ms >= janela_ms) return DecisaoSaude::kConfirmar;
  return DecisaoSaude::kAguardar;
}

// ---- Modelo executavel de bancada (host) ----
// Replica o ciclo completo sem hardware: duas particoes, instalacao
// assinada na inativa, troca, partida pendente, confirmacao de saude
// ou retorno automatico, watchdog e sequencia persistida que so
// avanca apos confirmacao. Os testes de host exercitam este modelo
// com as mesmas funcoes de decisao do aparelho.
class MaquinaOta {
 public:
  explicit MaquinaOta(uint32_t capacidade_particao)
      : capacidade_(capacidade_particao) {}

  int ParticaoAtiva() const { return ativa_; }        // 0 = ota_0, 1 = ota_1
  int ParticaoPendente() const { return pendente_; }  // -1 = nenhuma
  uint32_t SequenciaPersistida() const { return sequencia_persistida_; }
  uint32_t SequenciaAtiva() const { return sequencia_[ativa_]; }

  // Instala o pacote (cabecalho + imagem) na particao inativa.
  // Qualquer recusa mantem ativa e sequencia intactas.
  ResultadoOta Instalar(const uint8_t* pacote, std::size_t pacote_len,
                        const uint8_t chave_publica[64]) {
    if (pacote_len < kCabecalhoOtaBytes)
      return ResultadoOta::kFormatoInvalido;
    ManifestoOta m;
    const ResultadoOta decisao = VerificarManifesto(
        pacote, chave_publica, sequencia_persistida_, capacidade_, &m);
    if (decisao != ResultadoOta::kOk) return decisao;
    if (pacote_len - kCabecalhoOtaBytes != m.tamanho_imagem)
      return ResultadoOta::kTamanhoInvalido;
    detalhe::Sha256 sha;
    sha.Atualizar(pacote + kCabecalhoOtaBytes, m.tamanho_imagem);
    uint8_t resumo[32];
    sha.Finalizar(resumo);
    if (!detalhe::IgualConstante(resumo, m.sha256_imagem, 32))
      return ResultadoOta::kHashDivergente;
    const int destino = 1 - ativa_;
    sequencia_[destino] = m.sequencia;
    pendente_ = destino;
    return ResultadoOta::kOk;
  }

  // Partida: se ha pendente, ela parte em verificacao; a anterior
  // continua sendo o retorno ate a confirmacao.
  int Partir() {
    if (pendente_ >= 0) {
      anterior_ = ativa_;
      ativa_ = pendente_;
      em_verificacao_ = true;
    }
    return ativa_;
  }

  // Fim da janela de saude da imagem em verificacao.
  DecisaoSaude AvaliarSaude(bool autotestes_ok, uint32_t decorrido_ms,
                            uint32_t janela_ms) {
    const DecisaoSaude decisao =
        DecidirSaude(em_verificacao_, autotestes_ok, decorrido_ms, janela_ms);
    if (decisao == DecisaoSaude::kConfirmar) {
      if (sequencia_[ativa_] > sequencia_persistida_)
        sequencia_persistida_ = sequencia_[ativa_];
      pendente_ = -1;
      anterior_ = -1;
      em_verificacao_ = false;
    } else if (decisao == DecisaoSaude::kRetornarAnterior) {
      ativa_ = anterior_;
      pendente_ = -1;
      anterior_ = -1;
      em_verificacao_ = false;
    }
    return decisao;
  }

  // Watchdog: sem alimentacao dentro do prazo, reinicia; se a imagem
  // em verificacao travou, a partida seguinte retorna a anterior
  // (a confirmacao nunca aconteceu).
  bool WatchdogExpirou(uint32_t agora_ms) const {
    return agora_ms - ultimo_feed_ms_ > watchdog_ms_;
  }
  void AlimentarWatchdog(uint32_t agora_ms) { ultimo_feed_ms_ = agora_ms; }
  int ReiniciarPorWatchdog() {
    if (em_verificacao_) {
      ativa_ = anterior_;
      pendente_ = -1;
      anterior_ = -1;
      em_verificacao_ = false;
    }
    return ativa_;
  }

 private:
  uint32_t capacidade_;
  int ativa_ = 0;
  int pendente_ = -1;
  int anterior_ = -1;
  bool em_verificacao_ = false;
  uint32_t sequencia_[2] = {1, 0};
  uint32_t sequencia_persistida_ = 1;
  uint32_t watchdog_ms_ = 30000;
  uint32_t ultimo_feed_ms_ = 0;
};

}  // namespace ota
}  // namespace vazamentozero
