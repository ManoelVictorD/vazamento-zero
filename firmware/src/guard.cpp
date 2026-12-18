// vazamento-zero — guardas de entrada externa (implementação).
#include "guard.h"

#include <cstring>

namespace vazamentozero {
namespace {

bool IsDigit(char c) { return c >= '0' && c <= '9'; }
bool IsAlpha(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); }
char Lower(char c) { return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c; }

// Compara [begin,end) com texto minúsculo, sem diferenciar caixa.
bool EqualsLower(const char* begin, const char* end, const char* text) {
  while (begin < end && *text != '\0') {
    if (Lower(*begin) != *text) return false;
    ++begin;
    ++text;
  }
  return begin == end && *text == '\0';
}

bool EndsWithLower(const char* begin, const char* end, const char* suffix) {
  const size_t len = static_cast<size_t>(end - begin);
  const size_t slen = std::strlen(suffix);
  if (len <= slen) return false;
  return EqualsLower(end - slen, end, suffix);
}

// Rótulo DNS válido: letras/dígitos/hífen, sem hífen nas pontas.
bool ValidLabel(const char* begin, const char* end) {
  if (begin == end || end - begin > 63) return false;
  if (*begin == '-' || *(end - 1) == '-') return false;
  for (const char* p = begin; p < end; ++p) {
    if (!IsAlpha(*p) && !IsDigit(*p) && *p != '-') return false;
  }
  return true;
}

bool ValidHostname(const char* begin, const char* end) {
  const char* label = begin;
  for (const char* p = begin; p <= end; ++p) {
    if (p == end || *p == '.') {
      if (!ValidLabel(label, p)) return false;
      label = p + 1;
    }
  }
  return true;
}

// IPv4 estrito: 4 octetos decimais 0–255, sem zero à esquerda
// (ambiguidade octal), sem sinal, sem espaço.
bool ParseIpv4(const char* begin, const char* end, uint8_t octets[4]) {
  const char* p = begin;
  for (int i = 0; i < 4; i++) {
    if (p >= end || !IsDigit(*p)) return false;
    const char* start = p;
    int value = 0;
    while (p < end && IsDigit(*p)) {
      value = value * 10 + (*p - '0');
      if (value > 255) return false;
      ++p;
    }
    if (p - start > 1 && *start == '0') return false;
    if (p - start > 3) return false;
    octets[i] = static_cast<uint8_t>(value);
    if (i < 3) {
      if (p >= end || *p != '.') return false;
      ++p;
    }
  }
  return p == end;
}

}  // namespace

bool IsLocalUrl(const char* url) {
  if (url == nullptr) return false;
  const size_t len = std::strlen(url);
  if (len == 0 || len > 2048) return false;
  for (size_t i = 0; i < len; i++) {
    const unsigned char c = static_cast<unsigned char>(url[i]);
    if (c <= 0x20 || c == 0x7f || c == '\\') return false;
  }
  const char* scheme_end = std::strstr(url, "://");
  if (scheme_end == nullptr) return false;
  if (!EqualsLower(url, scheme_end, "http") && !EqualsLower(url, scheme_end, "https")) {
    return false;
  }
  const char* authority = scheme_end + 3;
  const char* authority_end = authority;
  while (*authority_end != '\0' && *authority_end != '/' && *authority_end != '?' &&
         *authority_end != '#') {
    ++authority_end;
  }
  if (authority_end == authority) return false;
  // Userinfo (usuario@host ou usuario:senha@host) é recusado sempre:
  // era o contorno URL-com-userinfo
  for (const char* p = authority; p < authority_end; ++p) {
    if (*p == '@' || *p == '%') return false;  // % na autoridade = parser diferencial
  }
  // Porta opcional: :1–65535, só dígitos.
  const char* host_end = authority_end;
  for (const char* p = authority; p < authority_end; ++p) {
    if (*p == ':') {
      host_end = p;
      if (p + 1 == authority_end) return false;
      long port = 0;
      for (const char* q = p + 1; q < authority_end; ++q) {
        if (!IsDigit(*q)) return false;
        port = port * 10 + (*q - '0');
        if (port > 65535) return false;
      }
      if (port == 0) return false;
      break;
    }
  }
  if (host_end == authority) return false;
  if (EqualsLower(authority, host_end, "localhost")) return true;
  uint8_t octets[4] = {};
  if (ParseIpv4(authority, host_end, octets)) {
    if (octets[0] == 10) return true;
    if (octets[0] == 172 && octets[1] >= 16 && octets[1] <= 31) return true;
    if (octets[0] == 192 && octets[1] == 168) return true;
    if (octets[0] == 127) return true;
    return false;
  }
  // Nome só vale como *.local (mDNS da casa) com rótulos válidos:
  // localhost.evil.example e 192.168.evil.example ficam fora.
  if (EndsWithLower(authority, host_end, ".local")) {
    return ValidHostname(authority, host_end);
  }
  return false;
}

bool IsLocalHost(const char* host) {
  if (host == nullptr) return false;
  const size_t len = std::strlen(host);
  if (len == 0 || len > 253) return false;
  const char* end = host + len;
  if (EqualsLower(host, end, "localhost")) return true;
  uint8_t octets[4] = {};
  if (ParseIpv4(host, end, octets)) {
    if (octets[0] == 10) return true;
    if (octets[0] == 172 && octets[1] >= 16 && octets[1] <= 31) return true;
    if (octets[0] == 192 && octets[1] == 168) return true;
    if (octets[0] == 127) return true;
    return false;
  }
  if (EndsWithLower(host, end, ".local")) return ValidHostname(host, end);
  return false;
}

namespace {

// Parser JSON mínimo e estrito para o comando MQTT: objeto plano,
// chaves/valores dos tipos esperados, nada além disso.
struct Parser {
  const char* p;
  const char* end;

  void SkipWs() {
    while (p < end && (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r')) ++p;
  }
  bool Consume(char c) {
    SkipWs();
    if (p < end && *p == c) {
      ++p;
      return true;
    }
    return false;
  }
  // String simples: sem escapes nem controle (ações/chaves são ASCII).
  bool ParseString(const char** begin, const char** str_end) {
    SkipWs();
    if (p >= end || *p != '"') return false;
    ++p;
    *begin = p;
    while (p < end && *p != '"') {
      const unsigned char c = static_cast<unsigned char>(*p);
      if (c < 0x20 || c == '\\') return false;
      ++p;
    }
    if (p >= end) return false;
    *str_end = p;
    ++p;
    return true;
  }
  bool ParseLiteral(const char* literal) {
    SkipWs();
    const size_t n = std::strlen(literal);
    if (static_cast<size_t>(end - p) < n) return false;
    if (std::strncmp(p, literal, n) != 0) return false;
    p += n;
    return true;
  }
  // Inteiro sem sinal/fração/expoente, com teto.
  bool ParseUint(long max, long* value) {
    SkipWs();
    if (p >= end || !IsDigit(*p)) return false;
    long v = 0;
    while (p < end && IsDigit(*p)) {
      v = v * 10 + (*p - '0');
      if (v > max) return false;
      ++p;
    }
    *value = v;
    return true;
  }
};

bool KeyIs(const char* begin, const char* end, const char* key) {
  const size_t n = std::strlen(key);
  return static_cast<size_t>(end - begin) == n && std::strncmp(begin, key, n) == 0;
}

}  // namespace

bool ParseMqttCommand(const char* payload, size_t length, MqttCommand* out) {
  if (payload == nullptr || out == nullptr || length == 0 || length > 512) return false;
  Parser parser{payload, payload + length};
  if (!parser.Consume('{')) return false;

  bool seen_action = false;
  bool seen_confirm = false;
  bool seen_minutes = false;
  bool seen_on = false;
  MqttCommand cmd;

  if (!parser.Consume('}')) {
    while (true) {
      const char* key_begin = nullptr;
      const char* key_end = nullptr;
      if (!parser.ParseString(&key_begin, &key_end)) return false;
      if (!parser.Consume(':')) return false;
      if (KeyIs(key_begin, key_end, "action")) {
        if (seen_action) return false;
        seen_action = true;
        const char* v_begin = nullptr;
        const char* v_end = nullptr;
        if (!parser.ParseString(&v_begin, &v_end)) return false;
        if (KeyIs(v_begin, v_end, "fechar")) {
          cmd.action = MqttAction::kClose;
        } else if (KeyIs(v_begin, v_end, "abrir")) {
          cmd.action = MqttAction::kOpen;
        } else if (KeyIs(v_begin, v_end, "bypass")) {
          cmd.action = MqttAction::kBypass;
        } else if (KeyIs(v_begin, v_end, "ausencia")) {
          cmd.action = MqttAction::kAbsence;
        } else {
          return false;
        }
      } else if (KeyIs(key_begin, key_end, "confirm")) {
        if (seen_confirm) return false;
        seen_confirm = true;
        if (parser.ParseLiteral("true")) {
          cmd.confirm = true;
        } else if (parser.ParseLiteral("false")) {
          cmd.confirm = false;
        } else {
          return false;
        }
      } else if (KeyIs(key_begin, key_end, "minutes")) {
        if (seen_minutes) return false;
        seen_minutes = true;
        long minutes = 0;
        if (!parser.ParseUint(240, &minutes) || minutes < 1) return false;
        cmd.minutes = static_cast<uint16_t>(minutes);
      } else if (KeyIs(key_begin, key_end, "on")) {
        if (seen_on) return false;
        seen_on = true;
        if (parser.ParseLiteral("true")) {
          cmd.on = true;
        } else if (parser.ParseLiteral("false")) {
          cmd.on = false;
        } else {
          return false;
        }
      } else {
        return false;  // chave desconhecida
      }
      if (parser.Consume(',')) continue;
      if (parser.Consume('}')) break;
      return false;
    }
  }
  parser.SkipWs();
  if (parser.p != parser.end) return false;  // lixo depois do objeto
  if (!seen_action) return false;

  // Conjunto exato de chaves por ação (espelha telemetry.ts, mais estrito).
  switch (cmd.action) {
    case MqttAction::kClose:
      if (seen_confirm || seen_minutes || seen_on) return false;
      break;
    case MqttAction::kOpen:
      if (!seen_confirm || !cmd.confirm || seen_minutes || seen_on) return false;
      break;
    case MqttAction::kBypass:
      if (!seen_minutes || seen_confirm || seen_on) return false;
      break;
    case MqttAction::kAbsence:
      if (!seen_on || seen_confirm || seen_minutes) return false;
      break;
    default:
      return false;
  }
  *out = cmd;
  return true;
}

}  // namespace vazamentozero
