// The editor's public API driven by a byte stream: a small graph (nodes, pins, groups, links) with
// fuzzed positions and sizes, then up to 16 frames of API operations and mouse/keyboard input.
// Only well-formed call sequences are emitted (balanced Begin/End, unique ids, pins inside nodes),
// so an IM_ASSERT that fires is the editor's, not the harness's.
#include "headless.h"
#include <imgui_node_editor.h>
#include <cstdint>
#include <cstring>

namespace ed = ax::NodeEditor;

namespace {
struct Reader {
    const uint8_t* p; size_t n;
    uint8_t  u8()  { if (!n) return 0; n--; return *p++; }
    uint16_t u16() { uint16_t a = u8(); return uint16_t(a | (u8() << 8)); }
    float    pos() { return float(int16_t(u16())) / 8.0f; }        // [-4096, 4096)
    float    len() { return float(u16() % 2048); }                  // [0, 2048)
};

const int MaxNodes = 8, MaxPins = 3, MaxLinks = 12;

struct Node {
    bool   alive, group;
    int    pins;
    ImVec2 position, groupSize;
};
struct Link { bool alive; int from, to; }; // pin ids

inline int NodeId(int n)          { return n + 1; }
inline int PinId(int n, int k)    { return 1000 + n * 10 + k; }      // k < MaxPins: input, k >= MaxPins: output
inline int LinkId(int l)          { return 5000 + l; }
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size)
{
    Reader r{data, size};
    Node nodes[MaxNodes] = {};
    Link links[MaxLinks] = {};
    const int nodeCount = 1 + r.u8() % MaxNodes;
    for (int i = 0; i < nodeCount; ++i) {
        uint8_t b = r.u8();
        nodes[i].alive = true;
        nodes[i].group = (b & 1) != 0;
        nodes[i].pins  = 1 + (b >> 1) % MaxPins;
        nodes[i].position  = ImVec2(r.pos(), r.pos());
        nodes[i].groupSize = ImVec2(r.len(), r.len());
    }
    const int linkCount = r.u8() % (MaxLinks + 1);
    for (int l = 0; l < linkCount; ++l) {
        int a = r.u8() % nodeCount, b = r.u8() % nodeCount;
        links[l].alive = true;
        links[l].from = PinId(a, MaxPins + r.u8() % nodes[a].pins);
        links[l].to   = PinId(b, r.u8() % nodes[b].pins);
    }
    const int frames = 1 + r.u8() % 16;

    ImGuiContext* ctx = HeadlessCreateContext();
    ImGuiIO& io = ImGui::GetIO();
    ed::Config cfg;
    cfg.SettingsFile = nullptr;
    ed::EditorContext* e = ed::CreateEditor(&cfg);

    for (int f = 0; f < frames; ++f) {
        // Input events for this frame.
        const uint8_t in = r.u8();
        io.AddMousePosEvent(float(r.u16() % 1400) - 60.0f, float(r.u16() % 800) - 40.0f);
        if (in & 0x01) io.AddMouseButtonEvent(ImGuiMouseButton_Left,   (in & 0x02) != 0);
        if (in & 0x04) io.AddMouseButtonEvent(ImGuiMouseButton_Right,  (in & 0x08) != 0);
        if (in & 0x10) io.AddMouseButtonEvent(ImGuiMouseButton_Middle, (in & 0x20) != 0);
        if (in & 0x40) io.AddMouseWheelEvent(0.0f, float(int8_t(r.u8())) / 16.0f);
        if (in & 0x80) {
            static const ImGuiKey keys[] = { ImGuiKey_Delete, ImGuiKey_F, ImGuiKey_LeftCtrl, ImGuiKey_LeftShift,
                                             ImGuiKey_LeftAlt, ImGuiKey_Space, ImGuiKey_C, ImGuiKey_V, ImGuiKey_X, ImGuiKey_D };
            uint8_t k = r.u8();
            io.AddKeyEvent(keys[k % (sizeof(keys) / sizeof(keys[0]))], (k & 0x80) != 0);
        }

        ImGui::NewFrame();
        ImGui::Begin("host");
        ed::SetCurrentEditor(e);
        ed::Begin("ed");

        const uint8_t styleOp = r.u8();
        int pushed = 0;
        if (styleOp & 1) { ed::PushStyleVar(ed::StyleVar_NodeRounding, float(styleOp >> 1)); ++pushed; }
        if (styleOp & 2) { ed::PushStyleVar(ed::StyleVar_LinkStrength, float(styleOp >> 2) * 10.0f); ++pushed; }
        if (styleOp & 4) { ed::PushStyleVar(ed::StyleVar_FlowSpeed, float(styleOp >> 3) * 50.0f); ++pushed; }

        for (int i = 0; i < nodeCount; ++i) {
            Node& n = nodes[i];
            if (!n.alive) continue;
            if (f == 0) ed::SetNodePosition(NodeId(i), n.position);
            ed::BeginNode(NodeId(i));
            ImGui::TextUnformatted(n.group ? "Group" : "Node");
            for (int k = 0; k < n.pins; ++k) {
                ed::BeginPin(PinId(i, k), ed::PinKind::Input);  ImGui::TextUnformatted("in");  ed::EndPin();
                ImGui::SameLine();
                ed::BeginPin(PinId(i, MaxPins + k), ed::PinKind::Output); ImGui::TextUnformatted("out"); ed::EndPin();
            }
            if (n.group) ed::Group(n.groupSize);
            ed::EndNode();
        }
        for (int l = 0; l < linkCount; ++l)
            if (links[l].alive) ed::Link(LinkId(l), links[l].from, links[l].to);

        // Up to 4 operations per frame.
        const int ops = r.u8() % 5;
        for (int o = 0; o < ops; ++o) {
            const uint8_t op = r.u8(), arg = r.u8();
            const int ni = arg % nodeCount, li = linkCount ? arg % linkCount : 0;
            const bool nodeOk = nodes[ni].alive, linkOk = linkCount && links[li].alive;
            switch (op % 14) {
                case 0:  if (linkOk) ed::Flow(LinkId(li), (op & 0x80) ? ed::FlowDirection::Backward : ed::FlowDirection::Forward); break;
                case 1:  if (nodeOk) ed::CenterNodeOnScreen(NodeId(ni)); break;
                case 2:  ed::NavigateToContent((op & 0x80) ? 0.0f : -1.0f); break;
                case 3:  ed::NavigateToSelection((op & 0x40) != 0, (op & 0x80) ? 0.0f : -1.0f); break;
                case 4:  if (nodeOk) ed::SelectNode(NodeId(ni), (op & 0x80) != 0); break;
                case 5:  if (linkOk) ed::SelectLink(LinkId(li), (op & 0x80) != 0); break;
                case 6:  if (nodeOk) ed::SetNodePosition(NodeId(ni), ImVec2(r.pos(), r.pos())); break;
                case 7:  if (nodeOk && nodes[ni].group) { nodes[ni].groupSize = ImVec2(r.len(), r.len()); ed::SetGroupSize(NodeId(ni), nodes[ni].groupSize); } break;
                case 8:  if (nodeOk) ed::SetNodeZPosition(NodeId(ni), float(int8_t(r.u8()))); break;
                case 9:  ed::ClearSelection(); break;
                case 10: if (nodeOk) ed::BreakLinks(ed::NodeId(NodeId(ni))); break;
                case 11: if (nodeOk) ed::DeleteNode(NodeId(ni)); break;
                case 12: if (linkOk) ed::DeleteLink(LinkId(li)); break;
                case 13: if (nodeOk) ed::RestoreNodeState(NodeId(ni)); break;
            }
        }

        // Let the application side react to the editor's interaction: creation and deletion.
        if (ed::BeginCreate()) {
            ed::PinId a, b;
            if (ed::QueryNewLink(&a, &b)) ed::RejectNewItem();
            ed::PinId p;
            if (ed::QueryNewNode(&p)) ed::RejectNewItem();
        }
        ed::EndCreate();
        if (ed::BeginDelete()) {
            ed::LinkId dl;
            while (ed::QueryDeletedLink(&dl)) {
                if (ed::AcceptDeletedItem()) {
                    int l = int(dl.Get()) - 5000;
                    if (l >= 0 && l < MaxLinks) links[l].alive = false;
                }
            }
            ed::NodeId dn;
            while (ed::QueryDeletedNode(&dn)) {
                if (ed::AcceptDeletedItem()) {
                    int n = int(dn.Get()) - 1;
                    if (n >= 0 && n < MaxNodes) nodes[n].alive = false;
                }
            }
        }
        ed::EndDelete();
        // A link whose pin belongs to a node that is gone is no longer submitted by the app.
        for (int l = 0; l < linkCount; ++l)
            if (!nodes[(links[l].from - 1000) / 10].alive || !nodes[(links[l].to - 1000) / 10].alive)
                links[l].alive = false;

        if (pushed) ed::PopStyleVar(pushed);
        ed::End();
        ed::SetCurrentEditor(nullptr);
        ImGui::End();
        ImGui::Render();
    }
    ed::DestroyEditor(e);
    ImGui::DestroyContext(ctx);
    return 0;
}
