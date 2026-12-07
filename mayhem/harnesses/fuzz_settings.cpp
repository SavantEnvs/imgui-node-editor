// Editor settings document (Config::LoadSettings / Config::LoadNodeSettings) loaded by a headless
// editor with a small graph, then the first frames that apply it (view, selection, node state).
// Input: <editor settings JSON> [ '\0' <per-node settings JSON> ].
#include "headless.h"
#include <imgui_node_editor.h>
#include <cstdint>
#include <cstring>
#include <string>

namespace ed = ax::NodeEditor;

static std::string g_Settings, g_NodeSettings;

static size_t LoadSettings(char* data, void*)
{
    if (data) memcpy(data, g_Settings.data(), g_Settings.size());
    return g_Settings.size();
}
static size_t LoadNodeSettings(ed::NodeId, char* data, void*)
{
    if (data) memcpy(data, g_NodeSettings.data(), g_NodeSettings.size());
    return g_NodeSettings.size();
}
static bool SaveSettings(const char*, size_t, ed::SaveReasonFlags, void*) { return true; }
static bool SaveNodeSettings(ed::NodeId, const char*, size_t, ed::SaveReasonFlags, void*) { return true; }

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size)
{
    const char* p = reinterpret_cast<const char*>(data);
    const void* nul = memchr(p, 0, size);
    if (nul) {
        size_t n = static_cast<const char*>(nul) - p;
        g_Settings.assign(p, n);
        g_NodeSettings.assign(p + n + 1, size - n - 1);
    } else {
        g_Settings.assign(p, size);
        g_NodeSettings.clear();
    }

    ImGuiContext* ctx = HeadlessCreateContext();
    ed::Config cfg;
    cfg.SettingsFile     = nullptr;
    cfg.LoadSettings     = LoadSettings;
    cfg.SaveSettings     = SaveSettings;
    cfg.LoadNodeSettings = nul ? LoadNodeSettings : nullptr;
    cfg.SaveNodeSettings = nul ? SaveNodeSettings : nullptr;
    ed::EditorContext* e = ed::CreateEditor(&cfg);
    for (int f = 0; f < 5; ++f) {
        ImGui::NewFrame();
        ImGui::Begin("host");
        ed::SetCurrentEditor(e);
        ed::Begin("ed");
        for (int n = 1; n <= 3; ++n) {
            ed::BeginNode(n);
            ImGui::TextUnformatted("Node");
            ed::BeginPin(n * 10, ed::PinKind::Input);      ImGui::TextUnformatted("in");  ed::EndPin();
            ImGui::SameLine();
            ed::BeginPin(n * 10 + 1, ed::PinKind::Output); ImGui::TextUnformatted("out"); ed::EndPin();
            if (n == 3) ed::Group(ImVec2(200, 150));
            ed::EndNode();
        }
        ed::Link(100, 11, 20);
        ed::Link(101, 21, 30);
        if (f == 1) { ed::Flow(100); ed::Flow(101); ed::NavigateToContent(0); }
        if (f == 2) { ed::NavigateToSelection(true, 0); ed::CenterNodeOnScreen(3); }
        if (f == 3) { ed::SetNodePosition(1, ImVec2(10, 10)); } // marks settings dirty -> Serialize on save
        ed::End();
        ed::SetCurrentEditor(nullptr);
        ImGui::End();
        ImGui::Render();
    }
    ed::DestroyEditor(e);
    ImGui::DestroyContext(ctx);
    return 0;
}
