#include "Engine/Scene/Prefab.h"
#include "Engine/Scene/ECS/GameObject.h"
#include "Engine/Scene/ECS/Transform.h"
#include "Engine/Scene/Serialization/SceneSerializer.h"
#include "Engine/Core/Assets/ResourceManager.h"
#include "Engine/Utils/Logger.h"

#include <filesystem>
#include <fstream>
#include <queue>
#include <unordered_map>
#include <vector>

namespace Engine {

Prefab::Prefab(const Prefab& other)
    : m_Json(other.m_Json) {}

Prefab& Prefab::operator=(const Prefab& other) {
    if (this != &other) {
        m_Json = other.m_Json;
        m_CompiledTemplate.reset();
    }
    return *this;
}

Prefab::Prefab(Prefab&& other) noexcept
    : m_Json(std::move(other.m_Json)) {
    other.m_CompiledTemplate.reset();
}

Prefab& Prefab::operator=(Prefab&& other) noexcept {
    if (this != &other) {
        m_Json = std::move(other.m_Json);
        m_CompiledTemplate.reset();
        other.m_CompiledTemplate.reset();
    }
    return *this;
}

Prefab::Prefab(nlohmann::json rootHierarchyJson) {
    if (rootHierarchyJson.contains("Entities") && rootHierarchyJson["Entities"].is_array()) {
        m_Json = std::move(rootHierarchyJson);
    } else if (rootHierarchyJson.is_array()) {
        m_Json["Format"] = "EnginePrefab";
        m_Json["Version"] = 1;
        m_Json["Entities"] = std::move(rootHierarchyJson);
    } else if (rootHierarchyJson.contains("Components")) {
        // Single entity object
        m_Json["Format"] = "EnginePrefab";
        m_Json["Version"] = 1;
        m_Json["Entities"] = nlohmann::json::array({ std::move(rootHierarchyJson) });
    } else {
        m_Json = std::move(rootHierarchyJson);
    }
}

const nlohmann::json& Prefab::GetJson() const noexcept {
    return m_Json;
}

bool Prefab::IsValid() const noexcept {
    return !m_Json.empty() && m_Json.contains("Entities") && m_Json["Entities"].is_array() && !m_Json["Entities"].empty();
}

const Prefab::CompiledTemplate* Prefab::GetCompiledTemplate() const noexcept {
    if (!IsValid()) {
        return nullptr;
    }
    if (!m_CompiledTemplate) {
        CompileTemplate();
    }
    return m_CompiledTemplate.get();
}

void Prefab::CompileTemplate() const {
    ENGINE_CORE_TRACE_FUNC();
    auto tmpl = std::make_shared<CompiledTemplate>();
    const auto& entitiesArray = m_Json["Entities"];
    tmpl->Entities.reserve(entitiesArray.size());

    std::unordered_map<uint64_t, int32_t> uuidToIndex;
    std::vector<uint64_t> parentUUIDs;
    parentUUIDs.reserve(entitiesArray.size());
    int32_t rootIdx = -1;

    for (const auto& entityJson : entitiesArray) {
        if (!entityJson.is_object()) {
            ENGINE_CORE_WARN("Prefab::CompileTemplate: Skipping non-object entry in Entities array");
            continue;
        }
        const int32_t idx = static_cast<int32_t>(tmpl->Entities.size());
        CompiledEntity ce;

        if (entityJson.contains("UUID") && entityJson["UUID"].is_number_unsigned()) {
            ce.OriginalUUID = entityJson["UUID"].get<uint64_t>();
        } else if (entityJson.contains("UUID") && entityJson["UUID"].is_number_integer()) {
            const int64_t signedUuid = entityJson["UUID"].get<int64_t>();
            if (signedUuid > 0) {
                ce.OriginalUUID = static_cast<uint64_t>(signedUuid);
            }
        }
        if (ce.OriginalUUID != 0) {
            uuidToIndex[ce.OriginalUUID] = idx;
        }

        if (entityJson.contains("Name") && entityJson["Name"].is_string()) {
            ce.Name = entityJson["Name"].get<std::string>();
        }
        if (entityJson.contains("Tag")) {
            if (entityJson["Tag"].is_string()) {
                ce.Tag = StringToEntityTag(entityJson["Tag"].get<std::string>());
            } else if (entityJson["Tag"].is_number_integer()) {
                ce.Tag = static_cast<EntityTag>(entityJson["Tag"].get<uint16_t>());
            }
        }
        if (entityJson.contains("LayerMask") && entityJson["LayerMask"].is_number_integer()) {
            ce.LayerMask = entityJson["LayerMask"].get<uint32_t>();
        }
        if (entityJson.contains("Components") && entityJson["Components"].is_object()) {
            ce.ComponentsJson = &entityJson["Components"];
            if (ce.ComponentsJson->contains("UIButtonComponent")) {
                tmpl->NeedsUUIDRemap = true;
            }
        }
        if (entityJson.contains("Active") && entityJson["Active"].is_boolean()) {
            ce.HasActive = true;
            ce.Active = entityJson["Active"].get<bool>();
        }

        uint64_t oldParentUUID = 0ULL;
        if (entityJson.contains("ParentUUID") && entityJson["ParentUUID"].is_number_unsigned()) {
            oldParentUUID = entityJson["ParentUUID"].get<uint64_t>();
        } else if (entityJson.contains("ParentUUID") && entityJson["ParentUUID"].is_number_integer()) {
            const int64_t signedParent = entityJson["ParentUUID"].get<int64_t>();
            if (signedParent > 0) {
                oldParentUUID = static_cast<uint64_t>(signedParent);
            }
        }
        if (oldParentUUID == 0 && rootIdx < 0) {
            rootIdx = idx;
        }
        parentUUIDs.push_back(oldParentUUID);
        tmpl->Entities.push_back(std::move(ce));
    }

    if (rootIdx < 0 && !tmpl->Entities.empty()) {
        rootIdx = 0;
    }
    tmpl->RootIndex = rootIdx;

    for (size_t i = 0; i < tmpl->Entities.size(); ++i) {
        const uint64_t pUuid = parentUUIDs[i];
        if (pUuid != 0) {
            if (auto it = uuidToIndex.find(pUuid); it != uuidToIndex.end()) {
                tmpl->Entities[i].ParentIndex = it->second;
                tmpl->HasParentLinks = true;
            } else {
                ENGINE_CORE_WARN("Prefab::CompileTemplate: Entity '{}' references missing ParentUUID {}",
                                 tmpl->Entities[i].Name, pUuid);
            }
        }
    }

    ENGINE_CORE_DEBUG("Prefab::CompileTemplate: Compiled {} entity(s) (RootIndex={}, HasParentLinks={}, NeedsUUIDRemap={})",
                      tmpl->Entities.size(), tmpl->RootIndex, tmpl->HasParentLinks, tmpl->NeedsUUIDRemap);
    m_CompiledTemplate = std::move(tmpl);
}

std::shared_ptr<Prefab> Prefab::LoadFromFile(const std::string& path) {
    ENGINE_CORE_TRACE_FUNC();
    std::string resolvedPath = ResourceManager::ResolvePath(path);
    std::ifstream file(resolvedPath);
    if (!file.is_open()) {
        ENGINE_CORE_ERROR("Prefab::LoadFromFile failed: Cannot open file '{}'", resolvedPath);
        return nullptr;
    }

    nlohmann::json parsedJson;
    try {
        file >> parsedJson;
    } catch (const std::exception& e) {
        ENGINE_CORE_ERROR("Prefab::LoadFromFile: JSON parse error in '{}': {}", resolvedPath, e.what());
        return nullptr;
    }

    auto prefab = std::make_shared<Prefab>(std::move(parsedJson));
    if (!prefab->IsValid()) {
        ENGINE_CORE_WARN("Prefab::LoadFromFile: Loaded prefab from '{}' is empty or invalid", resolvedPath);
    } else {
        ENGINE_CORE_INFO("Prefab loaded successfully from '{}' ({} entities)",
                         resolvedPath, prefab->GetJson()["Entities"].size());
    }
    return prefab;
}

bool Prefab::SaveToFile(const std::string& path) const {
    ENGINE_CORE_TRACE_FUNC();
    if (!IsValid()) {
        ENGINE_CORE_ERROR("Prefab::SaveToFile failed: Prefab JSON is invalid or empty");
        return false;
    }

    std::string resolvedPath = ResourceManager::ResolvePath(path);
    std::error_code ec;
    auto parentDir = std::filesystem::path(resolvedPath).parent_path();
    if (!parentDir.empty() && !std::filesystem::exists(parentDir, ec)) {
        std::filesystem::create_directories(parentDir, ec);
        if (ec) {
            ENGINE_CORE_WARN("Prefab::SaveToFile: Failed to create parent directory '{}': {}",
                             parentDir.string(), ec.message());
        }
    }

    std::ofstream file(resolvedPath);
    if (!file.is_open()) {
        ENGINE_CORE_ERROR("Prefab::SaveToFile failed: Cannot open file '{}' for writing", resolvedPath);
        return false;
    }

    file << m_Json.dump(4);
    if (!file.good()) {
        ENGINE_CORE_ERROR("Prefab::SaveToFile failed: Write error while saving '{}'", resolvedPath);
        return false;
    }
    file.close();
    ENGINE_CORE_INFO("Prefab saved successfully to '{}'", resolvedPath);
    return true;
}

std::shared_ptr<Prefab> Prefab::CreateFromGameObject(const GameObject* root, bool zeroRootPosition) {
    ENGINE_CORE_TRACE_FUNC();
    if (!root) {
        ENGINE_CORE_ERROR("Prefab::CreateFromGameObject: root GameObject is null");
        return nullptr;
    }

    nlohmann::json prefabJson;
    prefabJson["Format"] = "EnginePrefab";
    prefabJson["Version"] = 1;
    prefabJson["RootUUID"] = root->GetUUID();

    nlohmann::json entitiesArray = nlohmann::json::array();

    // BFS traversal of root and all descendants
    std::vector<const GameObject*> entities;
    std::queue<const GameObject*> queue;
    queue.push(root);

    while (!queue.empty()) {
        const GameObject* curr = queue.front();
        queue.pop();
        entities.push_back(curr);

        if (const auto* tr = curr->GetTransform()) {
            for (const auto* childTr : tr->GetChildren()) {
                if (childTr && childTr->GetGameObject()) {
                    queue.push(childTr->GetGameObject());
                }
            }
        }
    }

    for (const auto* go : entities) {
        nlohmann::json entityJson = SceneSerializer::SerializeEntity(go);
        if (go == root) {
            // Root entity in prefab has no parent within the prefab
            entityJson["ParentUUID"] = 0;
            if (zeroRootPosition && entityJson.contains("Components") && entityJson["Components"].contains("Transform")) {
                entityJson["Components"]["Transform"]["Position"] = { 0.0f, 0.0f, 0.0f };
            }
        }
        entitiesArray.push_back(std::move(entityJson));
    }

    prefabJson["Entities"] = std::move(entitiesArray);
    ENGINE_CORE_DEBUG("Prefab::CreateFromGameObject: Captured '{}' (UUID={}) with {} entity(s) (zeroRootPos={})",
                      root->GetName(), root->GetUUID(), entities.size(), zeroRootPosition);
    return std::make_shared<Prefab>(std::move(prefabJson));
}

} // namespace Engine
