#include "Engine/Core/Input/InputActionMap.h"
#include "Engine/Utils/Logger.h"

#include <nlohmann/json.hpp>

#include <fstream>
#include <sstream>
#include <utility>

namespace Engine {

namespace {

nlohmann::json SerializeBinding(const ActionBinding& binding) {
    nlohmann::json j;
    j["primaryKey"] = static_cast<int>(binding.PrimaryKey);
    if (InputActionMap::IsValidScancode(binding.PrimaryKey)) {
        if (const char* name = SDL_GetScancodeName(binding.PrimaryKey); name && name[0] != '\0') {
            j["primaryKeyName"] = name;
        }
    }
    j["secondaryKey"] = static_cast<int>(binding.SecondaryKey);
    if (InputActionMap::IsValidScancode(binding.SecondaryKey)) {
        if (const char* name = SDL_GetScancodeName(binding.SecondaryKey); name && name[0] != '\0') {
            j["secondaryKeyName"] = name;
        }
    }
    j["mouseButton"] = binding.MouseButton;

    const char* padBtnName = InputActionMap::IsValidGamepadButton(binding.PadButton)
        ? SDL_GetGamepadStringForButton(binding.PadButton)
        : nullptr;
    j["padButton"] = (padBtnName && padBtnName[0] != '\0') ? std::string(padBtnName) : std::string();

    const char* secPadBtnName = InputActionMap::IsValidGamepadButton(binding.SecondaryPadButton)
        ? SDL_GetGamepadStringForButton(binding.SecondaryPadButton)
        : nullptr;
    j["secondaryPadButton"] = (secPadBtnName && secPadBtnName[0] != '\0') ? std::string(secPadBtnName) : std::string();

    const char* padAxisName = InputActionMap::IsValidGamepadAxis(binding.PadTriggerAxis)
        ? SDL_GetGamepadStringForAxis(binding.PadTriggerAxis)
        : nullptr;
    j["padTriggerAxis"] = (padAxisName && padAxisName[0] != '\0') ? std::string(padAxisName) : std::string();
    return j;
}

SDL_Scancode ParseScancodeField(const nlohmann::json& j, const char* idKey, const char* nameKey) {
    if (j.contains(idKey)) {
        try {
            const auto& val = j.at(idKey);
            if (val.is_number_integer()) {
                const int64_t code = val.get<int64_t>();
                if (code > 0 && code < SDL_SCANCODE_COUNT) {
                    return static_cast<SDL_Scancode>(code);
                }
                if (code != 0) {
                    ENGINE_CORE_WARN("InputActionMap: Scancode ID {} out of valid range for '{}'", code, idKey);
                }
                // code == 0 (SDL_SCANCODE_UNKNOWN) intentionally falls through to nameKey
            } else if (val.is_string()) {
                const std::string& name = val.get_ref<const std::string&>();
                if (!name.empty()) {
                    const SDL_Scancode sc = SDL_GetScancodeFromName(name.c_str());
                    if (sc != SDL_SCANCODE_UNKNOWN) {
                        return sc;
                    }
                    ENGINE_CORE_WARN("InputActionMap: Unknown scancode name '{}' in '{}'", name, idKey);
                }
            }
        } catch (const std::exception& e) {
            ENGINE_CORE_WARN("InputActionMap: Exception parsing scancode field '{}': {}", idKey, e.what());
        } catch (...) {
            ENGINE_CORE_WARN("InputActionMap: Unknown error parsing scancode field '{}'", idKey);
        }
    }
    if (nameKey && j.contains(nameKey)) {
        try {
            const auto& val = j.at(nameKey);
            if (val.is_string()) {
                const std::string& name = val.get_ref<const std::string&>();
                if (!name.empty()) {
                    return SDL_GetScancodeFromName(name.c_str());
                }
            }
        } catch (const std::exception& e) {
            ENGINE_CORE_WARN("InputActionMap: Exception parsing scancode name '{}': {}", nameKey, e.what());
        } catch (...) {
            ENGINE_CORE_WARN("InputActionMap: Unknown error parsing scancode name '{}'", nameKey);
        }
    }
    return SDL_SCANCODE_UNKNOWN;
}

SDL_GamepadButton ParseGamepadButtonField(const nlohmann::json& j, const char* key = "padButton") {
    if (!j.contains(key)) {
        return SDL_GAMEPAD_BUTTON_INVALID;
    }
    try {
        const auto& val = j.at(key);
        if (val.is_string()) {
            const std::string& str = val.get_ref<const std::string&>();
            if (str.empty()) {
                return SDL_GAMEPAD_BUTTON_INVALID;
            }
            const SDL_GamepadButton btn = SDL_GetGamepadButtonFromString(str.c_str());
            if (btn != SDL_GAMEPAD_BUTTON_INVALID) {
                return btn;
            }
            // Directional face button aliases
            std::string lower = str;
            for (char& c : lower) {
                c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            }
            if (lower == "south" || lower == "a" || lower == "cross") return SDL_GAMEPAD_BUTTON_SOUTH;
            if (lower == "east" || lower == "b" || lower == "circle") return SDL_GAMEPAD_BUTTON_EAST;
            if (lower == "west" || lower == "x" || lower == "square") return SDL_GAMEPAD_BUTTON_WEST;
            if (lower == "north" || lower == "y" || lower == "triangle") return SDL_GAMEPAD_BUTTON_NORTH;
            ENGINE_CORE_WARN("InputActionMap: Unknown gamepad button '{}' in '{}'", str, key);
            return SDL_GAMEPAD_BUTTON_INVALID;
        }
        if (val.is_number_integer()) {
            const int64_t id = val.get<int64_t>();
            if (id >= 0 && id < SDL_GAMEPAD_BUTTON_COUNT) {
                return static_cast<SDL_GamepadButton>(id);
            }
            ENGINE_CORE_WARN("InputActionMap: Gamepad button ID {} out of range in '{}'", id, key);
        }
    } catch (const std::exception& e) {
        ENGINE_CORE_WARN("InputActionMap: Exception parsing gamepad button '{}': {}", key, e.what());
    } catch (...) {
        ENGINE_CORE_WARN("InputActionMap: Unknown error parsing gamepad button '{}'", key);
    }
    return SDL_GAMEPAD_BUTTON_INVALID;
}

SDL_GamepadAxis ParseGamepadAxisField(const nlohmann::json& j) {
    if (!j.contains("padTriggerAxis")) {
        return SDL_GAMEPAD_AXIS_INVALID;
    }
    try {
        const auto& val = j.at("padTriggerAxis");
        if (val.is_string()) {
            const std::string& str = val.get_ref<const std::string&>();
            return str.empty() ? SDL_GAMEPAD_AXIS_INVALID : SDL_GetGamepadAxisFromString(str.c_str());
        }
        if (val.is_number_integer()) {
            const int64_t id = val.get<int64_t>();
            if (id >= 0 && id < SDL_GAMEPAD_AXIS_COUNT) {
                return static_cast<SDL_GamepadAxis>(id);
            }
            ENGINE_CORE_WARN("InputActionMap: Gamepad axis ID {} out of range", id);
        }
    } catch (const std::exception& e) {
        ENGINE_CORE_WARN("InputActionMap: Exception parsing padTriggerAxis: {}", e.what());
    } catch (...) {
        ENGINE_CORE_WARN("InputActionMap: Unknown error parsing padTriggerAxis");
    }
    return SDL_GAMEPAD_AXIS_INVALID;
}

} // namespace

size_t InputActionMap::TransparentStringHash::operator()(std::string_view sv) const noexcept {
    return std::hash<std::string_view>{}(sv);
}

size_t InputActionMap::TransparentStringHash::operator()(const std::string& s) const noexcept {
    return std::hash<std::string_view>{}(s);
}

size_t InputActionMap::TransparentStringHash::operator()(const char* s) const noexcept {
    return std::hash<std::string_view>{}(s);
}

bool InputActionMap::IsValidScancode(SDL_Scancode key) noexcept {
    return key > SDL_SCANCODE_UNKNOWN && static_cast<int>(key) < SDL_SCANCODE_COUNT;
}

bool InputActionMap::IsValidMouseButton(int button) noexcept {
    return button >= 1 && static_cast<size_t>(button) < kMaxMouseButtons;
}

bool InputActionMap::IsValidGamepadButton(SDL_GamepadButton btn) noexcept {
    return btn > SDL_GAMEPAD_BUTTON_INVALID && static_cast<int>(btn) < SDL_GAMEPAD_BUTTON_COUNT;
}

bool InputActionMap::IsValidGamepadAxis(SDL_GamepadAxis axis) noexcept {
    return axis > SDL_GAMEPAD_AXIS_INVALID && static_cast<int>(axis) < SDL_GAMEPAD_AXIS_COUNT;
}

void InputActionMap::BindAction(std::string_view actionName, const ActionBinding& binding) {
    ENGINE_CORE_TRACE_FUNC();
    if (actionName.empty()) {
        ENGINE_CORE_WARN("InputActionMap::BindAction ignored empty action name");
        return;
    }
    auto it = m_Bindings.find(actionName);
    if (it != m_Bindings.end()) {
        it->second = binding;
        ENGINE_CORE_DEBUG("InputActionMap: Updated binding for '{}'", actionName);
    } else {
        m_Bindings.emplace(std::string(actionName), binding);
        ENGINE_CORE_DEBUG("InputActionMap: Added binding for '{}'", actionName);
    }
}

void InputActionMap::UnbindAction(std::string_view actionName) {
    ENGINE_CORE_TRACE_FUNC();
    if (auto it = m_Bindings.find(actionName); it != m_Bindings.end()) {
        m_Bindings.erase(it);
        ENGINE_CORE_DEBUG("InputActionMap: Unbound '{}'", actionName);
    } else {
        ENGINE_CORE_TRACE("InputActionMap::UnbindAction: '{}' was not bound", actionName);
    }
}

void InputActionMap::Clear() noexcept {
    if (!m_Bindings.empty()) {
        ENGINE_CORE_DEBUG("InputActionMap: Cleared {} bindings", m_Bindings.size());
    }
    m_Bindings.clear();
}

void InputActionMap::RegisterDefaults() {
    ENGINE_CORE_TRACE_FUNC();
    BindAction("MoveUp", ActionBinding{ .PrimaryKey = SDL_SCANCODE_W });
    BindAction("MoveDown", ActionBinding{ .PrimaryKey = SDL_SCANCODE_S });
    BindAction("MoveLeft", ActionBinding{ .PrimaryKey = SDL_SCANCODE_A });
    BindAction("MoveRight", ActionBinding{ .PrimaryKey = SDL_SCANCODE_D });

    BindAction("AimUp", ActionBinding{ .PrimaryKey = SDL_SCANCODE_UP });
    BindAction("AimDown", ActionBinding{ .PrimaryKey = SDL_SCANCODE_DOWN });
    BindAction("AimLeft", ActionBinding{ .PrimaryKey = SDL_SCANCODE_LEFT });
    BindAction("AimRight", ActionBinding{ .PrimaryKey = SDL_SCANCODE_RIGHT });

    BindAction("Jump", ActionBinding{
        .PrimaryKey = SDL_SCANCODE_SPACE,
        .PadButton = SDL_GAMEPAD_BUTTON_SOUTH
    });
    BindAction("Attack", ActionBinding{
        .PrimaryKey = SDL_SCANCODE_J,
        .SecondaryKey = SDL_SCANCODE_RETURN,
        .MouseButton = SDL_BUTTON_LEFT,
        .PadButton = SDL_GAMEPAD_BUTTON_WEST,
        .PadTriggerAxis = SDL_GAMEPAD_AXIS_RIGHT_TRIGGER
    });
    BindAction("Dodge", ActionBinding{
        .PrimaryKey = SDL_SCANCODE_SPACE,
        .SecondaryKey = SDL_SCANCODE_LSHIFT,
        .PadButton = SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER,
        .SecondaryPadButton = SDL_GAMEPAD_BUTTON_SOUTH
    });
    BindAction("Interact", ActionBinding{
        .PrimaryKey = SDL_SCANCODE_E,
        .PadButton = SDL_GAMEPAD_BUTTON_EAST
    });
    BindAction("StokeTorch", ActionBinding{
        .PrimaryKey = SDL_SCANCODE_F,
        .PadButton = SDL_GAMEPAD_BUTTON_NORTH
    });
    BindAction("CastRune", ActionBinding{
        .PrimaryKey = SDL_SCANCODE_K,
        .SecondaryKey = SDL_SCANCODE_Q,
        .MouseButton = SDL_BUTTON_RIGHT,
        .PadTriggerAxis = SDL_GAMEPAD_AXIS_LEFT_TRIGGER
    });
    BindAction("DropWheel", ActionBinding{
        .PrimaryKey = SDL_SCANCODE_TAB,
        .PadButton = SDL_GAMEPAD_BUTTON_LEFT_SHOULDER
    });
    BindAction("StrafeLock", ActionBinding{
        .PrimaryKey = SDL_SCANCODE_LALT
    });
    BindAction("Pause", ActionBinding{
        .PrimaryKey = SDL_SCANCODE_ESCAPE,
        .PadButton = SDL_GAMEPAD_BUTTON_START
    });
    BindAction("UICancel", ActionBinding{
        .PrimaryKey = SDL_SCANCODE_ESCAPE,
        .PadButton = SDL_GAMEPAD_BUTTON_EAST
    });
    ENGINE_CORE_INFO("InputActionMap: Registered {} default action bindings", m_Bindings.size());
}

const ActionBinding* InputActionMap::GetBinding(std::string_view actionName) const noexcept {
    const auto it = m_Bindings.find(actionName);
    return (it != m_Bindings.end()) ? &it->second : nullptr;
}

std::string InputActionMap::SerializeToString() const {
    ENGINE_CORE_TRACE_FUNC();
    nlohmann::json root;
    nlohmann::json bindingsJson = nlohmann::json::object();
    for (const auto& [name, binding] : m_Bindings) {
        bindingsJson[name] = SerializeBinding(binding);
    }
    root["bindings"] = std::move(bindingsJson);
    ENGINE_CORE_DEBUG("InputActionMap: Serialized {} action bindings", m_Bindings.size());
    return root.dump(2);
}

bool InputActionMap::DeserializeFromString(std::string_view jsonStr) {
    ENGINE_CORE_TRACE_FUNC();
    if (jsonStr.empty()) {
        ENGINE_CORE_WARN("InputActionMap::DeserializeFromString: Empty JSON input");
        return false;
    }

    nlohmann::json root;
    try {
        root = nlohmann::json::parse(jsonStr.begin(), jsonStr.end());
    } catch (const std::exception& e) {
        ENGINE_CORE_ERROR("Failed to parse input bindings JSON: {}", e.what());
        return false;
    }

    if (!root.is_object() || !root.contains("bindings") || !root.at("bindings").is_object()) {
        ENGINE_CORE_ERROR("Input bindings JSON missing 'bindings' object");
        return false;
    }

    BindingMap parsed;
    for (const auto& [actionName, entry] : root.at("bindings").items()) {
        if (!entry.is_object() || actionName.empty()) {
            continue;
        }
        try {
            ActionBinding binding;
            binding.PrimaryKey = ParseScancodeField(entry, "primaryKey", "primaryKeyName");
            binding.SecondaryKey = ParseScancodeField(entry, "secondaryKey", "secondaryKeyName");
            if (entry.contains("mouseButton") && entry.at("mouseButton").is_number_integer()) {
                const int64_t btn = entry.at("mouseButton").get<int64_t>();
                binding.MouseButton = (btn >= 0 && btn <= 255 && IsValidMouseButton(static_cast<int>(btn)))
                    ? static_cast<int>(btn)
                    : 0;
            }
            binding.PadButton = ParseGamepadButtonField(entry, "padButton");
            binding.SecondaryPadButton = ParseGamepadButtonField(entry, "secondaryPadButton");
            binding.PadTriggerAxis = ParseGamepadAxisField(entry);
            parsed.emplace(actionName, binding);
        } catch (const std::exception& e) {
            ENGINE_CORE_WARN("Skipping malformed input binding '{}': {}", actionName, e.what());
        }
    }

    m_Bindings = std::move(parsed);
    ENGINE_CORE_INFO("InputActionMap: Deserialized {} action bindings", m_Bindings.size());
    return true;
}

bool InputActionMap::SaveToFile(const std::string& filepath) const {
    ENGINE_CORE_TRACE_FUNC();
    std::ofstream out(filepath, std::ios::binary | std::ios::trunc);
    if (!out.is_open()) {
        ENGINE_CORE_ERROR("Failed to open input bindings file for writing: {}", filepath);
        return false;
    }
    const std::string data = SerializeToString();
    out.write(data.data(), static_cast<std::streamsize>(data.size()));
    if (!out.good()) {
        ENGINE_CORE_ERROR("InputActionMap::SaveToFile: Write failure on '{}'", filepath);
        return false;
    }
    ENGINE_CORE_INFO("InputActionMap: Saved {} action bindings to '{}'", m_Bindings.size(), filepath);
    return true;
}

bool InputActionMap::LoadFromFile(const std::string& filepath) {
    ENGINE_CORE_TRACE_FUNC();
    std::ifstream in(filepath, std::ios::binary);
    if (!in.is_open()) {
        ENGINE_CORE_ERROR("Failed to open input bindings file for reading: {}", filepath);
        return false;
    }
    std::ostringstream ss;
    ss << in.rdbuf();
    const bool ok = DeserializeFromString(ss.str());
    if (ok) {
        ENGINE_CORE_INFO("InputActionMap: Loaded action bindings from '{}'", filepath);
    }
    return ok;
}

} // namespace Engine
