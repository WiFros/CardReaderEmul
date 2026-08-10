#include "credential/credential.hpp"

namespace reader_emulator::credential {

std::size_t Credential::requiredByteCount() const noexcept
{
    return (static_cast<std::size_t>(bitCount) + 7U) / 8U;
}

bool Credential::isWellFormed() const noexcept
{
    return bitCount > 0U && bytes.size() == requiredByteCount();
}

}  // namespace reader_emulator::credential
