#pragma once

#include "engine/forest_renderer.h"
#include "engine/vk_engine/state/forest_omm.h"
#include <imgui.h>

namespace vibe {

// The first settings page and the Graphics tab share the same control.
inline void forest_settings_ui(ForestRendererSettings& choice, bool shading_test) {
    using Forest = ForestRendererSettings;
    ImGui::PushID("forest_renderer");
    ImGui::BeginDisabled(shading_test);
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted("Forest renderer (restart required)");
    ImGui::SameLine();
    const bool classic = ImGui::RadioButton("Classic", !choice.enhanced);
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Original tree meshes, wind and leaf shading.");
    ImGui::SameLine();
    const bool enhanced = ImGui::RadioButton("Enhanced (OMMLOD)", choice.enhanced);
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Distance-based branch motion, progressive tree detail and hardware leaf masks where supported.");

    const char* active = forest_omm::enabled ? "Enhanced" : "Classic";
    // Do not touch the saved choice until confirmed. Selecting the running
    // renderer again simply withdraws a pending switch.
    constexpr auto prompt = "Restart required##forest";
    if ((classic && choice.enhanced) || (enhanced && !choice.enhanced)) {
        if (enhanced == forest_omm::enabled) choice.select(enhanced);
        else ImGui::OpenPopup(prompt);
    }
    if (ImGui::BeginPopupModal(prompt, nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings)) {
        const char* next = forest_omm::enabled ? "Classic" : "Enhanced (OMMLOD)";
        ImGui::Text("Use %s on the next launch?", next);
        ImGui::Spacing();
        ImGui::Text("Keep playing with %s until you quit and reopen Vibe.", active);
        ImGui::TextDisabled("Only the selected forest renderer loads at startup.");
        if (forest_omm::launch_override)
            ImGui::TextDisabled("Remove the launch override before restarting.");
        ImGui::Spacing();
        const bool apply = ImGui::Button("Apply on restart");
        ImGui::SameLine();
        const bool cancel = ImGui::Button("Cancel") || ImGui::IsKeyPressed(ImGuiKey_Escape, false) ||
                            ImGui::IsKeyPressed(ImGuiKey_GamepadFaceRight, false);
        // Keyboard navigation is off in the game. Handle Enter locally and
        // never reuse an activation from the frame that opened the dialog.
        const bool enter = !ImGui::IsWindowAppearing() && !ImGui::IsItemFocused() &&
            (ImGui::IsKeyPressed(ImGuiKey_Enter, false) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter, false));
        if (cancel || apply || enter) {
            if (!cancel) choice.select(!forest_omm::enabled);
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }

    if (shading_test) {
        ImGui::TextDisabled("Finish the shading test to change the forest renderer.");
    } else if (forest_omm::launch_override) {
        ImGui::TextDisabled("Using %s. Restart without launch overrides to use your selection.", active);
    } else if (choice.needs_restart(forest_omm::enabled, forest_omm::requested_options)) {
        if (choice.enhanced != forest_omm::enabled)
            ImGui::TextColored(ImVec4(1.f, .8f, .35f, 1.f), "Using %s. Restart Vibe to switch to %s.", active,
                               choice.enhanced ? "Enhanced" : "Classic");
        else
            ImGui::TextColored(ImVec4(1.f, .8f, .35f, 1.f), "Restart Vibe to apply the new forest options.");
    } else {
        ImGui::TextDisabled("Using %s%s.", active,
            !forest_omm::enabled ? "" : forest_omm::built ? " with hardware leaf masks" : " with shader cutouts");
    }

    if (choice.enhanced && ImGui::TreeNode("Advanced forest options")) {
        if (ImGui::Button("Enable all forest features")) choice.options |= Forest::all;
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Unsupported GPU features fall back automatically.");
        ImGui::CheckboxFlags("Shared crown clusters (NV)", &choice.options, Forest::clusters);
        ImGui::CheckboxFlags("Adaptive ground detail", &choice.options, Forest::ground);
        ImGui::CheckboxFlags("Nearby tree shadows follow wind", &choice.options, Forest::shadows);
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Animate ray-traced shadows on up to 24 nearby trees.");
        ImGui::CheckboxFlags("Partitioned ray scene (NV)", &choice.options, Forest::partitions);
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Rebuild only the changed parts of the scene. Performance varies with the view.");
        ImGui::TreePop();
    }
    ImGui::EndDisabled();
    ImGui::PopID();
}

} // namespace vibe
