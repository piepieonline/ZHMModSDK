#include <Editor.h>

#include <utility>

#include <imgui_internal.h>
#include <imgui_stdlib.h>

#include "IconsMaterialDesign.h"
#include "Logging.h"

// The entity can be saved by a client, because it's in a brick that one has open.
bool Editor::IsSavable(const ZEntityRef p_Entity) {
    const auto s_Tblu = EditorServer::GetEntityTblu(p_Entity);
    return s_Tblu && m_Server.IsBrickOpen(*s_Tblu);
}

// The nearest entity containing this one that is savable or was spawned in the editor, or the entity itself.
ZEntityRef Editor::FindSavableEntity(const ZEntityRef p_Entity) {
    static constexpr int c_MaxDepth = 64;

    ZEntityRef s_SpawnedRoot;

    {
        std::shared_lock s_Lock(m_CachedEntityTreeMutex);
        s_SpawnedRoot = FindSpawnedRoot(p_Entity);
    }

    ZEntityRef s_Entity = p_Entity;

    for (int i = 0; s_Entity && i < c_MaxDepth; ++i) {
        if (s_Entity == s_SpawnedRoot || IsSavable(s_Entity)) {
            return s_Entity;
        }

        s_Entity = s_Entity.GetOwningEntity();
    }

    return s_SpawnedRoot ? s_SpawnedRoot : p_Entity;
}

// Needs m_CachedEntityTreeMutex.
bool Editor::CanDeleteEntity(const ZEntityRef p_Entity) {
    return CanDestroyInEditor(p_Entity) || IsSavable(p_Entity);
}

void Editor::DeleteEntity(const ZEntityRef p_Entity) {
    if (IsSavable(p_Entity)) {
        RequestClientAction("delete", p_Entity);
    }
    else {
        OnDestroyEntity(p_Entity, std::nullopt);
    }
}

// Needs m_CachedEntityTreeMutex.
void Editor::DrawEntityActions(const ZEntityRef p_Entity) {
    if (!m_Server.HasOpenBricks() || !DrawPropertySectionHeader("Actions", "")) {
        return;
    }

    const bool s_IsSavable = IsSavable(p_Entity);
    const bool s_IsSpawned = m_SpawnedEntities.contains(p_Entity);

    BeginPanelPadding("##EntityActions");
    PushFrameHeight(20.f);
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(ScaledSize(5.f), ScaledSize(5.f)));
    ImGui::Dummy(ImVec2(0.f, 0.f));

    ImGui::SetNextItemWidth(-FLT_MIN);

    const bool s_IsNameEntered = ImGui::InputTextWithHint(
        "##ActionName", "New name", &m_ActionName, ImGuiInputTextFlags_EnterReturnsTrue
    );

    DrawActionReference(p_Entity);

    const auto s_Button = [](const char* p_Label, const char* p_Tooltip, const bool p_IsEnabled) {
        ImGui::BeginDisabled(!p_IsEnabled);
        const bool s_IsClicked = ImGui::Button(p_Label);
        ImGui::EndDisabled();

        if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
            ImGui::SetTooltip("%s", p_Tooltip);
        }

        ImGui::SameLine();

        return s_IsClicked;
    };

    const bool s_CanRename = !m_ActionName.empty() && (s_IsSavable || s_IsSpawned);

    if (s_Button("Rename", "Give this entity the new name (Enter)", s_CanRename) || (s_IsNameEntered && s_CanRename)) {
        RenameEntity(p_Entity, std::exchange(m_ActionName, {}));
    }

    if (s_Button("Force Save", "Save this entity to its brick as it is now, including changes made while saving was paused", s_IsSavable || s_IsSpawned)) {
        RequestClientAction(
            "forceSave", p_Entity, std::exchange(m_ActionName, {}), std::exchange(m_ActionReference, {})
        );
    }

    if (s_Button("Clone", "Copy this entity and its children in the brick", s_IsSavable)) {
        RequestClientAction("clone", p_Entity, std::exchange(m_ActionName, {}));
    }

    if (s_Button("Reroom", "Move this entity to the room it's in, or to the reference's room", s_IsSavable)) {
        RequestClientAction("reroom", p_Entity, {}, std::exchange(m_ActionReference, {}));
    }

    ImGui::NewLine();
    ImGui::Dummy(ImVec2(0.f, 0.f));
    ImGui::PopStyleVar(2);
    EndPanelPadding();
}

// Needs m_CachedEntityTreeMutex.
void Editor::DrawActionReference(const ZEntityRef p_Entity) {
    const auto s_Node = m_CachedEntityTreeMap.find(m_ActionReference);

    if (s_Node == m_CachedEntityTreeMap.end()) {
        m_ActionReference = {};
    }

    if (IconButton(ICON_MD_PUSH_PIN, "Force save or reroom another entity like the selected one")) {
        m_ActionReference = p_Entity;
    }

    ImGui::SameLine();

    if (s_Node == m_CachedEntityTreeMap.end()) {
        ImGui::TextColored(c_MutedTextColor, "No reference entity");
        return;
    }

    if (IconButton(ICON_MD_CLOSE, "Clear the reference")) {
        m_ActionReference = {};
    }

    ImGui::SameLine();
    ImGui::Text("Like %s", s_Node->second->Name.c_str());
}

void Editor::RenameEntity(const ZEntityRef p_Entity, std::string p_Name) {
    QueueTask([this, p_Entity, p_Name = std::move(p_Name)] {
        if (IsEntityInTree(p_Entity)) {
            SetEntityNameInternal(p_Entity, p_Name, std::nullopt, ChangeMode::Commit);
        }
    });
}

void Editor::RequestClientAction(
    const char* p_Action, const ZEntityRef p_Entity, std::string p_Name, const ZEntityRef p_Reference
) {
    QueueTask([this, p_Action, p_Entity, p_Name = std::move(p_Name), p_Reference] {
        if (!IsEntityInTree(p_Entity) || (p_Reference && !IsEntityInTree(p_Reference))) {
            Logger::Warn("[Editor] Skipped action '{}', because its entity no longer exists.", p_Action);
            return;
        }

        m_Server.OnActionRequested(p_Action, p_Entity, p_Name, p_Reference);
    });
}

void Editor::DrawClientsWindow() {
    const auto s_Clients = m_Server.GetClientBricks();

    if (s_Clients.empty()) {
        return;
    }

    if (const ImGuiWindow* s_AssetBrowser = ImGui::FindWindowByName(c_AssetBrowserWindowName)) {
        ImGui::SetNextWindowDockID(s_AssetBrowser->DockId, ImGuiCond_FirstUseEver);
    }

    if (BeginPanelWindow(c_ClientsWindowName, ImGuiWindowFlags_Docking)) {
        BeginPanelPadding("##ClientSettings");
        PushFrameHeight(20.f);

        for (const auto& s_Client : s_Clients) {
            ImGui::Text(
                "%s: %zu %s open",
                s_Client.ClientName.c_str(),
                s_Client.Bricks.size(),
                s_Client.Bricks.size() == 1 ? "brick" : "bricks"
            );
        }

        const bool s_IsPaused = m_Server.IsSavingPaused();

        if (ImGui::Button(s_IsPaused ? "Saving paused###Pause" : "Saving edits###Pause")) {
            m_Server.SetSavingPaused(!s_IsPaused);
        }

        ImGui::SetItemTooltip("Edits made while saving is paused aren't sent. Actions still are.");
        ImGui::SameLine();

        if (ImGui::Button(
            m_JumpToSavable ? "Jumping to savable entity###Jump" : "Not jumping to savable entity###Jump"
        )) {
            m_JumpToSavable = !m_JumpToSavable;
            SetSettingBool("general", "jump_to_savable", m_JumpToSavable);
        }

        ImGui::SetItemTooltip("Selecting a part inside a template selects the entity in the open brick instead.");

        ImGui::PopStyleVar();
        EndPanelPadding();

        ImGui::BeginChild("##ClientMessages", ImVec2(0.f, 0.f), ImGuiChildFlags_AlwaysUseWindowPadding);
        ImGui::PushTextWrapPos(0.f);

        for (const auto& s_Message : m_Server.GetClientMessages()) {
            ImGui::TextColored(c_MutedTextColor, "%s", s_Message.ClientName.c_str());
            ImGui::SameLine();
            ImGui::PushStyleColor(
                ImGuiCol_Text, s_Message.IsError ? c_ErrorTextColor : ImGui::GetStyleColorVec4(ImGuiCol_Text)
            );
            ImGui::TextUnformatted(s_Message.Text.c_str());
            ImGui::PopStyleColor();
        }

        ImGui::PopTextWrapPos();

        if (ImGui::GetScrollY() >= ImGui::GetScrollMaxY()) {
            ImGui::SetScrollHereY(1.f);
        }

        ImGui::EndChild();
    }

    ImGui::End();
}

void Editor::DrawClientConfirmation() {
    const auto s_Confirmation = m_Server.GetClientConfirmation();

    if (!s_Confirmation) {
        return;
    }

    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(ScaledSize(420.f), 0.f));

    const std::string s_Title = s_Confirmation->ClientName + "###ClientConfirmation";

    if (ImGui::Begin(s_Title.c_str(), nullptr, ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings)) {
        ImGui::PushTextWrapPos(0.f);
        ImGui::TextUnformatted(s_Confirmation->Message.c_str());
        ImGui::PopTextWrapPos();

        if (ImGui::Button("Yes")) {
            m_Server.AnswerConfirmation(*s_Confirmation, true);
        }

        ImGui::SameLine();

        if (ImGui::Button("No")) {
            m_Server.AnswerConfirmation(*s_Confirmation, false);
        }
    }

    ImGui::End();
}
