// ESP-09 resolucao integral (2026-12-21): instalador OTA assinado A/B
// no aparelho e confirmacao de saude pos-partida com retorno
// automatico. A decisao (assinatura ECDSA P-256, anti-rollback na
// instalacao, tamanho, hash) e a logica pura de esp09_ota_logic.h,
// testada em host; aqui so a fiacao com esp_ota_* do ESP-IDF.
//
// Fluxo do transporte (MQTT, HTTP local ou serial, conforme o canal
// do aparelho): ler os 112 bytes do cabecalho, chamar Iniciar()
// (verifica assinatura e sequencia antes de escrever qualquer byte),
// alimentar a imagem em blocos com Alimentar() e fechar com
// Finalizar(), que so ativa a particao nova se o SHA-256 recebido
// conferir com o assinado. Depois do reinicio, a imagem nova parte
// pendente: Esp09OtaSaudeTick() confirma apos a janela de saude com
// o loop vivo; travamento ou watchdog antes disso faz o bootloader
// retornar a particao anterior (CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE
// no sdkconfig.secureboot.defaults e otadata na tabela A/B).
#pragma once

#include <Arduino.h>
#include <Preferences.h>
#include <esp_ota_ops.h>
#include <esp_partition.h>

#include <cstddef>
#include <cstdint>
#include <cstring>

#include "esp09_ota_logic.h"
#include "esp09_ota_pubkey.h"

namespace vazamentozero {
namespace ota_aparelho {

using namespace ota;

inline constexpr uint32_t kJanelaSaudeMs = 10000;

inline uint32_t SequenciaPersistida() {
  Preferences prefs;
  prefs.begin("esp09", true);
  const uint32_t seq = prefs.getUInt("fw_seq", 0);
  prefs.end();
  return seq;
}

inline void PersistirSequencia(uint32_t seq) {
  Preferences prefs;
  prefs.begin("esp09", false);
  if (seq > prefs.getUInt("fw_seq", 0)) prefs.putUInt("fw_seq", seq);
  prefs.end();
}

class InstaladorOtaAssinado {
 public:
  // Verifica cabecalho (assinatura + anti-rollback + tamanho) e abre
  // a particao inativa. Nada e escrito se a verificacao recusar.
  ResultadoOta Iniciar(const uint8_t cabecalho[kCabecalhoOtaBytes]) {
    Abortar();
    const esp_partition_t* destino = esp_ota_get_next_update_partition(nullptr);
    if (destino == nullptr) return ResultadoOta::kTamanhoInvalido;
    const ResultadoOta decisao = VerificarManifesto(
        cabecalho, kChavePublicaOta, SequenciaPersistida(),
        destino->size, &manifesto_);
    if (decisao != ResultadoOta::kOk) return decisao;
    if (esp_ota_begin(destino, manifesto_.tamanho_imagem, &handle_) != ESP_OK)
      return ResultadoOta::kTamanhoInvalido;
    destino_ = destino;
    recebido_ = 0;
    sha_ = detalhe::Sha256();
    return ResultadoOta::kOk;
  }

  bool Alimentar(const uint8_t* bloco, std::size_t len) {
    if (destino_ == nullptr || recebido_ + len > manifesto_.tamanho_imagem) {
      Abortar();
      return false;
    }
    if (esp_ota_write(handle_, bloco, len) != ESP_OK) {
      Abortar();
      return false;
    }
    sha_.Atualizar(bloco, len);
    recebido_ += static_cast<uint32_t>(len);
    return true;
  }

  // So ativa a particao nova com tamanho e SHA-256 conferindo com o
  // manifesto assinado. Qualquer divergencia aborta e a particao
  // atual continua sendo a de partida.
  ResultadoOta Finalizar() {
    if (destino_ == nullptr) return ResultadoOta::kFormatoInvalido;
    if (recebido_ != manifesto_.tamanho_imagem) {
      Abortar();
      return ResultadoOta::kTamanhoInvalido;
    }
    uint8_t resumo[32];
    sha_.Finalizar(resumo);
    if (!detalhe::IgualConstante(resumo, manifesto_.sha256_imagem, 32)) {
      Abortar();
      return ResultadoOta::kHashDivergente;
    }
    const esp_partition_t* destino = destino_;
    const uint32_t sequencia = manifesto_.sequencia;
    if (esp_ota_end(handle_) != ESP_OK) {
      destino_ = nullptr;
      return ResultadoOta::kFormatoInvalido;
    }
    destino_ = nullptr;
    if (esp_ota_set_boot_partition(destino) != ESP_OK)
      return ResultadoOta::kFormatoInvalido;
    // A sequencia persistida so avanca na confirmacao de saude da
    // nova imagem (Esp09OtaSaudeTick); ate la, o retorno a anterior
    // continua legitimo e nao e downgrade.
    (void)sequencia;
    return ResultadoOta::kOk;
  }

  void Abortar() {
    if (destino_ != nullptr) {
      esp_ota_abort(handle_);
      destino_ = nullptr;
    }
  }

 private:
  const esp_partition_t* destino_ = nullptr;
  esp_ota_handle_t handle_ = 0;
  ManifestoOta manifesto_;
  detalhe::Sha256 sha_;
  uint32_t recebido_ = 0;
};

// Identidade da imagem em execucao para a medicao de atestacao:
// rotulo da particao ativa (ota_0/ota_1) e SHA-256 da imagem nela.
inline bool ParticaoAtiva(char* rotulo, std::size_t rotulo_len) {
  const esp_partition_t* ativa = esp_ota_get_running_partition();
  if (ativa == nullptr || rotulo_len == 0) return false;
  std::strncpy(rotulo, ativa->label, rotulo_len - 1);
  rotulo[rotulo_len - 1] = '\0';
  return true;
}

inline bool HashImagemAtiva(uint8_t hash[32]) {
  const esp_partition_t* ativa = esp_ota_get_running_partition();
  if (ativa == nullptr) return false;
  return esp_partition_get_sha256(ativa, hash) == ESP_OK;
}

// Saude pos-OTA: chamado a cada volta do loop. Se a imagem partiu
// pendente de verificacao e o loop segue vivo apos a janela,
// confirma (cancela o retorno) e avanca a sequencia persistida. Se
// o aparelho travar antes, o watchdog reinicia sem confirmacao e o
// bootloader retorna a particao anterior.
inline void Esp09OtaSaudeTick(uint32_t sequencia_desta_imagem) {
  static bool resolvido = false;
  if (resolvido) return;
  const esp_partition_t* ativa = esp_ota_get_running_partition();
  if (ativa == nullptr) { resolvido = true; return; }
  esp_ota_img_states_t estado;
  if (esp_ota_get_state_partition(ativa, &estado) != ESP_OK ||
      estado != ESP_OTA_IMG_PENDING_VERIFY) {
    // Imagem ja confirmada (ou primeira gravacao): a sequencia
    // persistida acompanha esta imagem, nunca recua.
    PersistirSequencia(sequencia_desta_imagem);
    resolvido = true;
    return;
  }
  const DecisaoSaude decisao = DecidirSaude(
      true, true, static_cast<uint32_t>(millis()), kJanelaSaudeMs);
  if (decisao == DecisaoSaude::kConfirmar) {
    if (esp_ota_mark_app_valid_cancel_rollback() == ESP_OK) {
      PersistirSequencia(sequencia_desta_imagem);
      Serial.println("ESP-09: OTA confirmado apos janela de saude");
    }
    resolvido = true;
  }
}

}  // namespace ota_aparelho
}  // namespace vazamentozero
