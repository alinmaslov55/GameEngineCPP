#ifndef SCENE_PREFAB_H
#define SCENE_PREFAB_H

#include "Engine/Scene/ECS/EntityTag.h"

#include <nlohmann/json.hpp>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace Engine {

class GameObject;

class Prefab {
public:
    struct CompiledEntity {
        std::string Name{ "GameObject" };
        EntityTag Tag{ EntityTag::Untagged };
        uint32_t LayerMask{ EntityLayer::Default };
        bool HasActive{ false };
        bool Active{ true };
        int32_t ParentIndex{ -1 };
        int32_t RootIndex{ 0 };
        uint64_t OriginalUUID{ 0 };
        const nlohmann::json* ComponentsJson{ nullptr };
    };

    struct CompiledTemplate {
        std::vector<CompiledEntity> Entities;
        int32_t RootIndex{ 0 };
        bool HasParentLinks{ false };
        bool NeedsUUIDRemap{ false };
    };

    Prefab() = default;
    ~Prefab() = default;
    Prefab(const Prefab& other);
    Prefab& operator=(const Prefab& other);
    Prefab(Prefab&& other) noexcept;
    Prefab& operator=(Prefab&& other) noexcept;
    explicit Prefab(nlohmann::json rootHierarchyJson);

    static std::shared_ptr<Prefab> LoadFromFile(const std::string& path);
    bool SaveToFile(const std::string& path) const;

    // Snapshot any live scene entity hierarchy (root + all descendants)
    static std::shared_ptr<Prefab> CreateFromGameObject(const GameObject* root, bool zeroRootPosition = true);

    [[nodiscard]] const nlohmann::json& GetJson() const noexcept;
    [[nodiscard]] bool IsValid() const noexcept;
    [[nodiscard]] const CompiledTemplate* GetCompiledTemplate() const noexcept;

private:
    void CompileTemplate() const;

    nlohmann::json m_Json;
    mutable std::shared_ptr<CompiledTemplate> m_CompiledTemplate;
};

} // namespace Engine

#endif // SCENE_PREFAB_H
