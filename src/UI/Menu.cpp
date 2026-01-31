#include "Menu.hpp"
#include <imgui.h>

namespace UI {
    bool Menu::IsOpen = true;

    void Menu::Render() {
        if (IsOpen) {
            ImGui::Begin("Halfsword Trainer", &IsOpen);
            ImGui::Text("Trainer Active");
            ImGui::End();
        }
    }
}
