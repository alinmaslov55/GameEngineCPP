#include "Panels/SceneHierarchyPanel.h"

#include <Engine/Scene/ECS/Transform.h>
#include <Engine/Utils/Logger.h>
#include <imgui.h>
#include <string>
#include <vector>

namespace Sandbox {

namespace {

struct HierarchyRow {
    Engine::GameObject* Go = nullptr;
    uint16_t Depth = 0;
    bool HasChildren = false;
    bool IsPooledGroup = false;
    size_t PooledCount = 0;
};

void CollectVisibleAuthoredRows(Engine::GameObject* go,
                                uint16_t depth,
                                std::vector<HierarchyRow>& outRows) {
    if (!go) return;
    const auto* transform = go->GetTransform();
    const bool hasChildren = transform && !transform->GetChildren().empty();
    outRows.push_back(HierarchyRow{ go, depth, hasChildren, false, 0 });

    if (hasChildren) {
        const void* nodeId = reinterpret_cast<const void*>(static_cast<uintptr_t>(go->GetUUID()));
        const bool isOpen = ImGui::GetStateStorage()->GetBool(ImGui::GetID(nodeId), false);
        if (isOpen) {
            for (auto* childTransform : transform->GetChildren()) {
                if (childTransform && childTransform->GetGameObject()) {
                    CollectVisibleAuthoredRows(childTransform->GetGameObject(), static_cast<uint16_t>(depth + 1), outRows);
                }
            }
        }
    }
}

void DrawEntityRow(const std::shared_ptr<Engine::Scene>& activeScene,
                   const HierarchyRow& row,
                   Engine::GameObject*& selectedEntity,
                   Engine::GameObject*& entityToDelete) {
    Engine::GameObject* go = row.Go;
    if (!go) return;

    const float indentPx = static_cast<float>(row.Depth) * ImGui::GetTreeNodeToLabelSpacing();
    if (indentPx > 0.0f) {
        ImGui::Indent(indentPx);
    }

    ImGuiTreeNodeFlags flags = ((selectedEntity == go) ? ImGuiTreeNodeFlags_Selected : 0)
                             | ImGuiTreeNodeFlags_OpenOnArrow
                             | ImGuiTreeNodeFlags_SpanAvailWidth
                             | ImGuiTreeNodeFlags_NoTreePushOnOpen;
    if (!row.HasChildren) {
        flags |= ImGuiTreeNodeFlags_Leaf;
    }

    const void* nodeId = reinterpret_cast<const void*>(static_cast<uintptr_t>(go->GetUUID()));
    ImGui::TreeNodeEx(nodeId, flags, "%s", go->GetName().c_str());

    if (ImGui::IsItemClicked()) {
        if (selectedEntity != go) {
            ENGINE_DEBUG("Hierarchy: Selected GameObject '{}' (UUID={})", go->GetName(), go->GetUUID());
        }
        selectedEntity = go;
    }

    if (ImGui::BeginPopupContextItem()) {
        if (ImGui::MenuItem("Delete GameObject")) {
            ENGINE_DEBUG("Hierarchy: Queued '{}' for deletion via context menu", go->GetName());
            entityToDelete = go;
        }
        ImGui::EndPopup();
    }

    if (ImGui::BeginDragDropSource()) {
        const uint64_t entityUUID = go->GetUUID();
        ImGui::SetDragDropPayload("HIERARCHY_ENTITY", &entityUUID, sizeof(uint64_t));
        ImGui::Text("%s", go->GetName().c_str());
        ImGui::EndDragDropSource();
    }

    if (ImGui::BeginDragDropTarget()) {
        if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("HIERARCHY_ENTITY")) {
            if (activeScene && payload->DataSize == sizeof(uint64_t)) {
                const uint64_t droppedUUID = *static_cast<const uint64_t*>(payload->Data);
                Engine::GameObject* droppedGo = activeScene->FindGameObjectByUUID(droppedUUID);
                if (droppedGo && droppedGo != go) {
                    if (auto* droppedTransform = droppedGo->GetTransform()) {
                        droppedTransform->SetParent(go->GetTransform(), /*keepWorldTransform=*/true);
                        ENGINE_INFO("Hierarchy: Reparented '{}' under '{}'", droppedGo->GetName(), go->GetName());
                    }
                }
            }
        }
        ImGui::EndDragDropTarget();
    }

    if (indentPx > 0.0f) {
        ImGui::Unindent(indentPx);
    }
}

} // namespace

void SceneHierarchyPanel::OnImGuiRender(const std::shared_ptr<Engine::Scene>& activeScene,
                                         Engine::GameObject*& selectedEntity,
                                         bool* pOpen) {
    if (pOpen && !*pOpen) {
        return;
    }

    ImGui::Begin("Hierarchy", pOpen);
    if (activeScene) {
        Engine::GameObject* entityToDelete = nullptr;

        static std::vector<HierarchyRow> s_VisibleRows;
        static std::vector<Engine::GameObject*> s_PooledRoots;
        s_VisibleRows.clear();
        s_PooledRoots.clear();

        for (const auto& gameObjectPtr : activeScene->GetGameObjects()) {
            Engine::GameObject* go = gameObjectPtr.get();
            if (!go) continue;
            if (const auto* tr = go->GetTransform(); tr && tr->GetParent() != nullptr) {
                continue;
            }
            if (go->IsPooled()) {
                s_PooledRoots.push_back(go);
            } else {
                CollectVisibleAuthoredRows(go, 0, s_VisibleRows);
            }
        }

        if (!s_PooledRoots.empty()) {
            s_VisibleRows.push_back(HierarchyRow{ nullptr, 0, true, true, s_PooledRoots.size() });
            const bool groupOpen = ImGui::GetStateStorage()->GetBool(ImGui::GetID("###ProceduralPooledGroup"), false);
            if (groupOpen) {
                for (Engine::GameObject* pooledGo : s_PooledRoots) {
                    s_VisibleRows.push_back(HierarchyRow{ pooledGo, 1, false, false, 0 });
                }
            }
        }

        ImGuiListClipper clipper;
        clipper.Begin(static_cast<int>(s_VisibleRows.size()));
        while (clipper.Step()) {
            for (int i = clipper.DisplayStart; i < clipper.DisplayEnd; ++i) {
                const HierarchyRow& row = s_VisibleRows[static_cast<size_t>(i)];
                if (row.IsPooledGroup) {
                    ImGuiTreeNodeFlags groupFlags = ImGuiTreeNodeFlags_OpenOnArrow
                                                  | ImGuiTreeNodeFlags_SpanAvailWidth
                                                  | ImGuiTreeNodeFlags_NoTreePushOnOpen;
                    ImGui::TreeNodeEx("###ProceduralPooledGroup", groupFlags,
                                      "Procedural / Pooled (%zu)", row.PooledCount);
                } else {
                    DrawEntityRow(activeScene, row, selectedEntity, entityToDelete);
                }
            }
        }

        // Dropping into remaining space (or bottom drop strip when scrolled) unparents dropped entity to root
        const ImVec2 avail = ImGui::GetContentRegionAvail();
        const float dropWidth = std::max(avail.x, 1.0f);
        const float dropHeight = std::max(avail.y, 24.0f);
        ImGui::Dummy(ImVec2(dropWidth, dropHeight));
        if (ImGui::BeginDragDropTarget()) {
            if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("HIERARCHY_ENTITY")) {
                if (payload->DataSize == sizeof(uint64_t)) {
                    const uint64_t droppedUUID = *static_cast<const uint64_t*>(payload->Data);
                    Engine::GameObject* droppedGo = activeScene->FindGameObjectByUUID(droppedUUID);
                    if (droppedGo && droppedGo->GetTransform()) {
                        droppedGo->GetTransform()->SetParent(nullptr, /*keepWorldTransform=*/true);
                        ENGINE_INFO("Hierarchy: Unparented '{}' to scene root", droppedGo->GetName());
                    }
                }
            }
            ImGui::EndDragDropTarget();
        }

        // Support Delete key when Hierarchy window is focused
        if (!entityToDelete && selectedEntity && ImGui::IsWindowFocused() && ImGui::IsKeyPressed(ImGuiKey_Delete)) {
            ENGINE_DEBUG("Hierarchy: Queued '{}' for deletion via Delete key", selectedEntity->GetName());
            entityToDelete = selectedEntity;
        }

        // Click in empty space to deselect
        if (ImGui::IsMouseClicked(ImGuiMouseButton_Left) && ImGui::IsWindowHovered() && !ImGui::IsAnyItemHovered()) {
            if (selectedEntity) {
                ENGINE_DEBUG("Hierarchy: Cleared selection (was '{}')", selectedEntity->GetName());
            }
            selectedEntity = nullptr;
        }

        // Right-click in empty space to create new GameObjects
        if (ImGui::BeginPopupContextWindow("HierarchyContextMenu", 1 | ImGuiPopupFlags_NoOpenOverItems)) {
            if (ImGui::MenuItem("Create Empty GameObject")) {
                auto* newGo = activeScene->CreateGameObject("New GameObject");
                selectedEntity = newGo;
                ENGINE_INFO("Hierarchy: Created new GameObject '{}'", newGo->GetName());
            }
            ImGui::EndPopup();
        }

        // Perform deferred entity deletion safely outside iteration loop
        if (entityToDelete) {
            const std::string deletedName = entityToDelete->GetName();
            if (selectedEntity == entityToDelete ||
                (selectedEntity && selectedEntity->GetTransform() &&
                 entityToDelete->GetTransform() &&
                 selectedEntity->GetTransform()->IsDescendantOf(entityToDelete->GetTransform()))) {
                selectedEntity = nullptr;
            }
            activeScene->DestroyGameObject(entityToDelete);
            ENGINE_INFO("Hierarchy: Deleted GameObject '{}'", deletedName);
        }
    }
    ImGui::End();
}

} // namespace Sandbox

