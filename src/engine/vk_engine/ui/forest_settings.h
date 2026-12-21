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
    ImGui::TextUnformatted("Forest renderer");
    ImGui::SameLine();
    if (ImGui::RadioButton("Classic", !choice.enhanced)) choice.select(false);
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Original tree meshes, wind and leaf shading.");
    ImGui::SameLine();
    if (ImGui::RadioButton("Enhanced (OMMLOD)", choice.enhanced)) choice.select(true);
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Distance-based branch motion, progressive tree detail and hardware leaf masks where supported.");

    const char* active = forest_omm::enabled ? "Enhanced" : "Classic";
    if (shading_test) {
        ImGui::TextDisabled("Finish the shading test to change the forest renderer.");
    } else if (forest_omm::launch_override) {
        ImGui::TextDisabled("Using %s. Restart without launch overrides to use your selection.", active);
    } else if (choice.needs_restart(forest_omm::enabled, forest_omm::requested_options)) {
        ImGui::TextColored(ImVec4(1.f, .8f, .35f, 1.f), "Using %s. Restart the game to apply changes.", active);
    } else {
        ImGui::TextDisabled("Using %s%s. Changes require a restart.", active,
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
