// ESP-09 (2026-12-21): anti-rollback de versao e, onde ha comando ou
// segredo remoto, atestacao remota desafio-resposta (IETF RFC 9334,
// RATS). Logica pura e testavel em host, sem Arduino e sem rede.
//
// Anti-rollback: a sequencia de versao do firmware e monotonica e
// persistida em NVS pelo main.cpp. Imagem com sequencia menor que a
// persistida e downgrade e e recusada; upgrade e reinstalacao da
// mesma sequencia sao aceitos. A recusa completa na instalacao exige
// OTA assinado A/B e secure boot em hardware, que nao existem neste
// aparelho hoje: o aberto nomeado esta em docs/ESPECIALISTAS.md.
//
// Atestacao: o verificador envia um nonce unico e crescente; o
// aparelho responde HMAC-SHA256(chave do aparelho, nonce + medicao),
// onde a medicao e o SHA-256 de repo, sequencia e configuracao. O
// verificador recusa nonce repetido ou nao crescente, medicao
// divergente da esperada e assinatura invalida, e so libera comando
// ou segredo com medicao conforme. A chave do aparelho nunca vive
// neste repositorio.
#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>

namespace vazamentozero {

// Decisao anti-rollback (SUIT, RFC 9124): nunca voltar sequencia.
enum class DecisaoVersao { kAceita, kDowngradeRecusado };

inline DecisaoVersao DecidirVersao(uint32_t candidata,
                                   uint32_t persistida) {
  return candidata < persistida ? DecisaoVersao::kDowngradeRecusado
                                : DecisaoVersao::kAceita;
}

// Valor a persistir depois de aceitar: a sequencia so avanca.
inline uint32_t SequenciaPersistidaApos(uint32_t candidata,
                                        uint32_t persistida) {
  return candidata > persistida ? candidata : persistida;
}

// SHA-256 proprio (FIPS 180-4), sem dependencia externa, para a
// medicao e o HMAC rodarem igual no aparelho e no teste de host.
namespace detalhe_esp09 {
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
    // Comprimento sem somar em total: escreve direto no bloco final.
    std::memcpy(bloco + 56, len, 8);
    Comprimir(bloco);
    for (int i = 0; i < 8; ++i) {
      saida[4*i] = uint8_t(h[i] >> 24); saida[4*i+1] = uint8_t(h[i] >> 16);
      saida[4*i+2] = uint8_t(h[i] >> 8); saida[4*i+3] = uint8_t(h[i]);
    }
  }
};
inline void HmacSha256(const uint8_t* chave, std::size_t chave_len,
                       const uint8_t* dados, std::size_t dados_len,
                       uint8_t saida[32]) {
  uint8_t k[64] = {};
  if (chave_len > 64) {
    Sha256 s; s.Atualizar(chave, chave_len); s.Finalizar(k);
  } else if (chave_len > 0) {
    std::memcpy(k, chave, chave_len);
  }
  uint8_t pad[64];
  for (int i = 0; i < 64; ++i) pad[i] = uint8_t(k[i] ^ 0x36);
  Sha256 interno; interno.Atualizar(pad, 64);
  interno.Atualizar(dados, dados_len);
  uint8_t resumo[32]; interno.Finalizar(resumo);
  for (int i = 0; i < 64; ++i) pad[i] = uint8_t(k[i] ^ 0x5c);
  Sha256 externo; externo.Atualizar(pad, 64);
  externo.Atualizar(resumo, 32);
  externo.Finalizar(saida);
}
inline bool IgualConstante(const uint8_t* a, const uint8_t* b, std::size_t n) {
  uint8_t dif = 0;
  for (std::size_t i = 0; i < n; ++i) dif |= uint8_t(a[i] ^ b[i]);
  return dif == 0;
}
}  // namespace detalhe_esp09

// Medicao do estado que o verificador espera conhecer: identidade do
// firmware, sequencia anti-rollback e configuracao declarada.
inline void MedirFirmware(const char* repo, uint32_t sequencia,
                          const char* configuracao, uint8_t medicao[32]) {
  detalhe_esp09::Sha256 s;
  const char* sep = "|";
  s.Atualizar(reinterpret_cast<const uint8_t*>(repo), std::strlen(repo));
  s.Atualizar(reinterpret_cast<const uint8_t*>(sep), 1);
  uint8_t seq[4] = {uint8_t(sequencia >> 24), uint8_t(sequencia >> 16),
                    uint8_t(sequencia >> 8), uint8_t(sequencia)};
  s.Atualizar(seq, 4);
  s.Atualizar(reinterpret_cast<const uint8_t*>(sep), 1);
  s.Atualizar(reinterpret_cast<const uint8_t*>(configuracao),
              std::strlen(configuracao));
  s.Finalizar(medicao);
}

// Resposta do aparelho ao desafio: HMAC sobre nonce e medicao.
inline void AssinarAtestacao(const uint8_t* chave, std::size_t chave_len,
                             uint64_t nonce, const uint8_t medicao[32],
                             uint8_t assinatura[32]) {
  uint8_t dados[8 + 32];
  for (int i = 0; i < 8; ++i) dados[i] = uint8_t(nonce >> (56 - 8*i));
  std::memcpy(dados + 8, medicao, 32);
  detalhe_esp09::HmacSha256(chave, chave_len, dados, sizeof(dados),
                            assinatura);
}

// Lado do verificador (RFC 9334): nonce unico e crescente, medicao
// conforme e assinatura valida. Qualquer apresentacao consome o
// nonce, inclusive a recusada: repetir o desafio nunca libera nada.
class VerificadorAtestacao {
 public:
  bool Verificar(const uint8_t* chave, std::size_t chave_len,
                 uint64_t nonce, const uint8_t medicao_apresentada[32],
                 const uint8_t medicao_esperada[32],
                 const uint8_t assinatura[32]) {
    if (nonce == 0 || (tem_nonce_ && nonce <= ultimo_nonce_)) return false;
    ultimo_nonce_ = nonce;
    tem_nonce_ = true;
    if (!detalhe_esp09::IgualConstante(medicao_apresentada,
                                       medicao_esperada, 32))
      return false;
    uint8_t esperada[32];
    AssinarAtestacao(chave, chave_len, nonce, medicao_apresentada, esperada);
    return detalhe_esp09::IgualConstante(assinatura, esperada, 32);
  }

 private:
  uint64_t ultimo_nonce_ = 0;
  bool tem_nonce_ = false;
};

// Medicao completa de atestacao (resolucao integral 2026-12-21):
// repo, sequencia, configuracao, particao ativa (ota_0/ota_1) e
// SHA-256 da imagem ativa. Trocar de particao ou de imagem muda a
// medicao e exige nova atestacao. Mesmo formato byte a byte do
// verificador em producao (tools/verificador_atestacao.py).
inline void MedirFirmwareCompleta(const char* repo, uint32_t sequencia,
                                  const char* configuracao,
                                  const char* particao,
                                  const uint8_t hash_imagem[32],
                                  uint8_t medicao[32]) {
  detalhe_esp09::Sha256 s;
  const char* sep = "|";
  s.Atualizar(reinterpret_cast<const uint8_t*>(repo), std::strlen(repo));
  s.Atualizar(reinterpret_cast<const uint8_t*>(sep), 1);
  uint8_t seq[4] = {uint8_t(sequencia >> 24), uint8_t(sequencia >> 16),
                    uint8_t(sequencia >> 8), uint8_t(sequencia)};
  s.Atualizar(seq, 4);
  s.Atualizar(reinterpret_cast<const uint8_t*>(sep), 1);
  s.Atualizar(reinterpret_cast<const uint8_t*>(configuracao),
              std::strlen(configuracao));
  s.Atualizar(reinterpret_cast<const uint8_t*>(sep), 1);
  s.Atualizar(reinterpret_cast<const uint8_t*>(particao),
              std::strlen(particao));
  s.Atualizar(reinterpret_cast<const uint8_t*>(sep), 1);
  s.Atualizar(hash_imagem, 32);
  s.Finalizar(medicao);
}

}  // namespace vazamentozero
