#include <catch2/catch_test_macros.hpp>
#include "engine/vk_engine/ui/forest_settings.h"
#include <imgui_internal.h>

namespace {
struct ForestMenu {
    ImGuiContext* previous = ImGui::GetCurrentContext();
    ImGuiContext* context = ImGui::CreateContext();
    bool original = vibe::forest_omm::enabled;
    bool previous_poses = vibe::forest_omm::poses;
    int previous_options = vibe::forest_omm::requested_options;
    vibe::ForestRendererSettings choice;
    ImVec2 classic{}, enhanced{}, apply{}, cancel{};

    explicit ForestMenu(bool running) {
        ImGui::SetCurrentContext(context);
        auto& io = ImGui::GetIO();
        io.IniFilename = nullptr;
        io.DisplaySize = {1280,720};
        io.ConfigFlags &= ~ImGuiConfigFlags_NavEnableKeyboard; // match ui_setup.cpp
        unsigned char* pixels = nullptr;
        int w = 0, h = 0;
        io.Fonts->GetTexDataAsRGBA32(&pixels, &w, &h);
        vibe::forest_omm::enabled = running;
        choice.select(running);
        vibe::forest_omm::requested_options = choice.options;
        vibe::forest_omm::poses = running;
        frame();
        frame();
    }
    ~ForestMenu() {
        vibe::forest_omm::enabled = original;
        vibe::forest_omm::poses = previous_poses;
        vibe::forest_omm::requested_options = previous_options;
        ImGui::DestroyContext(context);
        ImGui::SetCurrentContext(previous);
    }

    bool frame() {
        ImGui::NewFrame();
        ImGui::SetNextWindowPos({40, 40});
        ImGui::SetNextWindowSize({780, 480});
        ImGui::Begin("Settings");
        const auto start = ImGui::GetCursorScreenPos();
        const auto& style = ImGui::GetStyle();
        const float h = ImGui::GetFrameHeight();
        classic = {start.x + ImGui::CalcTextSize("Forest renderer (restart required)").x +
                   style.ItemSpacing.x + h/2, start.y + h/2};
        enhanced = {classic.x + h + style.ItemInnerSpacing.x + ImGui::CalcTextSize("Classic").x +
                    style.ItemSpacing.x, classic.y};
        vibe::forest_settings_ui(choice, false);
        const bool open = ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel);
        if (open) {
            if (const auto* dialog = ImGui::FindWindowByName("Restart required##forest")) {
                apply = {dialog->Pos.x + style.WindowPadding.x + 8,
                         dialog->Pos.y + dialog->Size.y - style.WindowPadding.y - h/2};
                cancel = {apply.x + ImGui::CalcTextSize("Apply on restart").x + 2 * style.FramePadding.x +
                          style.ItemSpacing.x, apply.y};
            }
        }
        ImGui::End();
        ImGui::Render();
        return open;
    }

    bool click(ImVec2 point) {
        auto& io = ImGui::GetIO();
        io.AddMousePosEvent(point.x, point.y);
        frame();
        io.AddMouseButtonEvent(0, true);
        frame();
        io.AddMouseButtonEvent(0, false);
        frame();
        return frame();
    }
    bool press(ImGuiKey key) {
        auto& io = ImGui::GetIO();
        io.AddKeyEvent(key, true);
        frame();
        io.AddKeyEvent(key, false);
        frame();
        return frame();
    }
};
} // namespace

TEST_CASE("a forest switch waits for confirmation and never changes the active renderer", "[veglod]") {
    using namespace vibe;
    for (bool running : {false, true}) {
        ForestMenu menu(running);
        const auto saved = menu.choice;
        const auto current = running ? menu.enhanced : menu.classic;
        const auto other = running ? menu.classic : menu.enhanced;
        const auto bytes = forest_omm::draw_bytes(500, 300);
        if (running) CHECK(bytes > 500 * sizeof(uint32_t));
        else CHECK(bytes == 500 * sizeof(uint32_t));
        CHECK_FALSE(menu.click(current));
        REQUIRE(menu.click(other));
        CHECK(menu.choice == saved);
        CHECK_FALSE(menu.press(ImGuiKey_Escape));
        CHECK(menu.choice == saved);
        REQUIRE(menu.click(other));
        CHECK_FALSE(menu.click(menu.cancel));
        CHECK(menu.choice == saved);
        REQUIRE(menu.click(other));
        CHECK_FALSE(menu.click(menu.apply));
        CHECK(menu.choice.enhanced != running);
        CHECK_FALSE(menu.click(current));
        REQUIRE(menu.click(other));
        CHECK_FALSE(menu.press(ImGuiKey_Enter));
        CHECK(menu.choice.enhanced != running);
        CHECK(menu.choice.needs_restart(forest_omm::enabled, forest_omm::requested_options));
        CHECK(forest_omm::enabled == running);
        CHECK(forest_omm::draw_bytes(500, 300) == bytes);
        CHECK_FALSE(menu.click(current));
        CHECK_FALSE(menu.choice.needs_restart(forest_omm::enabled, forest_omm::requested_options));
    }
}
