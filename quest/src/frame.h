// The window around the pages, and what both Quest programs draw the same way.
#pragma once
#include "app/widgets.h"
#include "quest.h"
#include <shellapi.h>
#include <shlobj.h>
namespace anarchy::ui {
struct Page { const char* name; void (*draw)(); };
inline ImU32 colorOf(quest::Grade g) { return g >= quest::Grade::Strong ? kBad : g == quest::Grade::Look ? kWarn : g == quest::Grade::Ok ? kGood : kDim; }
inline void window(const Page* p, int n, int& page, const char* sub, bool on, const std::string& state) {
    auto* vp = ImGui::GetMainViewport(); ImGui::SetNextWindowPos(vp->Pos); ImGui::SetNextWindowSize(vp->Size); ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, { 0, 0 }); ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, { 0, 0 }); ImGui::Begin("main", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoSavedSettings); ImGui::PopStyleVar(2);
    ImGui::PushStyleColor(ImGuiCol_ChildBg, v4(kSide)); ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 0); ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, { px(14), px(18) }); ImGui::BeginChild("side", { px(216), 0 }, ImGuiChildFlags_AlwaysUseWindowPadding); auto c = ImGui::GetCursorScreenPos(); logo({ c.x + px(20), c.y + px(20) }, px(17), kBlue); ImGui::SetCursorPos({ px(62), px(18) }); ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, { 0, 0 }); ImGui::BeginGroup(); text(fBold, kText, "Anarchy"); text(fSmall, kDim, sub); ImGui::EndGroup(); ImGui::PopStyleVar(); ImGui::Dummy({ 0, px(14) });
    ImGui::PushStyleVar(ImGuiStyleVar_ButtonTextAlign, { 0, .5f }); for (int i = 0; i < n; i++) { bool sel = i == page; ImGui::PushStyleColor(ImGuiCol_Button, sel ? v4(rgb(0x173463)) : ImVec4(0, 0, 0, 0)); ImGui::PushStyleColor(ImGuiCol_Text, v4(sel ? kText : kDim)); auto q = ImGui::GetCursorScreenPos(); if (ImGui::Button(p[i].name, { ImGui::GetContentRegionAvail().x, px(38) })) page = i; if (sel) ImGui::GetWindowDrawList()->AddRectFilled({ q.x, q.y + px(9) }, { q.x + px(3), q.y + px(29) }, kBlueHi, px(2)); ImGui::PopStyleColor(2); } ImGui::PopStyleVar();
    ImGui::SetCursorPosY(ImGui::GetWindowHeight() - px(44)); dot(on ? kGood : kDim); text(fSmall, kDim, state.c_str()); ImGui::EndChild(); ImGui::PopStyleVar(2); ImGui::PopStyleColor(); ImGui::SameLine(0, 0);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, { px(26), px(20) }); ImGui::PushStyleVar(ImGuiStyleVar_ChildBorderSize, 0); ImGui::BeginChild(fmt("page%d", page).c_str(), { 0, 0 }, ImGuiChildFlags_AlwaysUseWindowPadding); ImGui::PopStyleVar(2); p[page].draw(); ImGui::EndChild(); ImGui::End();
}
/// One finding. Returns true when its button was pressed.
inline bool finding(const quest::Item& i, const char* action = nullptr) {
    bool hit = false; dot(colorOf(i.grade)); text(fBody, kText, (i.name + ": " + i.verdict).c_str()); if (i.when) { ImGui::SameLine(); text(fSmall, kDim, (timeText(i.when) + " UTC").c_str()); } if (action) { ImGui::SameLine(ImGui::GetContentRegionAvail().x - px(90)); hit = ImGui::SmallButton(action); } ImGui::Indent(px(17)); wrap(kDim, i.why, fSmall); ImGui::Unindent(px(17)); return hit;
}
inline std::wstring desktop() { PWSTR p = nullptr; std::wstring r = dataDir(); if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Desktop, 0, nullptr, &p))) r = p; CoTaskMemFree(p); return r; }
inline void hero(ImU32 c, bool moving, const char* head, const std::string& sub) { auto p = ImGui::GetCursorScreenPos(); auto d = ImGui::GetWindowDrawList(); ImVec2 o{ p.x + px(52), p.y + px(56) }; if (moving) { float t = (float)fmod(ImGui::GetTime(), 2.2) / 2.2f; d->AddCircle(o, px(42 + t * 14), (c & 0xFFFFFF) | (u32)((1 - t) * 120) << 24, 64, px(2)); } logo(o, px(40), c); ImGui::SetCursorPos({ px(130), px(26) }); ImGui::BeginGroup(); text(fTitle, kText, head); ImGui::PushTextWrapPos(ImGui::GetWindowWidth() - px(250)); ImGui::PushStyleColor(ImGuiCol_Text, v4(kDim)); ImGui::TextUnformatted(sub.c_str()); ImGui::PopStyleColor(); ImGui::PopTextWrapPos(); ImGui::EndGroup(); }
}
