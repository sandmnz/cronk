// Base64 estándar (RFC 4648) para mostrar cifrados como texto copiable.
#pragma once

#include <string>
#include <string_view>

#include "core/bytes.hpp"

namespace cronk {

std::string base64_encode(const Bytes& data);
Bytes base64_decode(std::string_view text);  // ignora espacios y saltos; lanza CryptoError

}  // namespace cronk
