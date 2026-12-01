#include "BuiltinModules.h"

#include <gwr/sdk/ModuleBase.h>

#include <imgui.h>
#include <imgui_stdlib.h>

namespace gwr::core {

inline namespace notes_impl {

struct NotesSettings {
    std::string text;
};

class Notes final : public sdk::ModuleBase<NotesSettings> {
public:
    Notes() : ModuleBase("notes") {}

    void __cdecl Draw(bool* visible) override
    {
        if (!*visible) return;
        ImGui::SetNextWindowSize(ImVec2(360, 300), ImGuiCond_FirstUseEver);
        if (ImGui::Begin("Notes##gwr", visible)) {
            if (ImGui::InputTextMultiline("##notes", &settings_.text, ImVec2(-FLT_MIN, -FLT_MIN))) RequestSave();
        }
        ImGui::End();
    }

    void __cdecl DrawSettings() override
    {
        ImGui::TextWrapped("Notes are saved automatically while you type (%zu characters).", settings_.text.size());
        if (ImGui::Button("Clear notes")) ImGui::OpenPopup("clear?");
        if (ImGui::BeginPopup("clear?")) {
            ImGui::TextUnformatted("Delete all notes?");
            if (ImGui::Button("Delete")) {
                settings_.text.clear();
                RequestSave();
                ImGui::CloseCurrentPopup();
            }
            ImGui::SameLine();
            if (ImGui::Button("Cancel")) ImGui::CloseCurrentPopup();
            ImGui::EndPopup();
        }
    }
};

}

sdk::IModule* CreateNotes()
{
    return new Notes();
}

}
