#ifndef SANDBOX_FILENAME_UTILS_H
#define SANDBOX_FILENAME_UTILS_H

#include <string>
#include <string_view>

namespace Sandbox {

/// @brief Sanitizes an arbitrary entity or asset name into a safe cross-platform filename stem.
[[nodiscard]] std::string SanitizeFilename(std::string_view name);

} // namespace Sandbox

#endif // SANDBOX_FILENAME_UTILS_H
