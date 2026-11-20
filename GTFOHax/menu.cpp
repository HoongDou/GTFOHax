#include "menu.h"
#include "globals.h"

#include "hacks/esp.h"
#include "hacks/player.h"
#include "hacks/enemy.h"
#include "hacks/aimbot.h"
#include "config/config.h"
#include "ui.h"
#include "i18n/i18n.h"
#include <algorithm>
#include <iostream>
#include <string>
#include <cmath>
#include <chrono>
#include <helpers.h>
#include "utils/math.h"

// Use functions instead of static arrays to support dynamic translation
const char* GetTab(int index) {
    const char* keys[] = {"tab_player", "tab_esp", "tab_aimbot", "tab_misc", "tab_config"};
    if (index >= 0 && index < 5) return I18N::T(keys[index]);
    return "";
}

const char* GetCorner(int index) {
    const char* keys[] = {"corner_top_left", "corner_top_right", "corner_bottom_left", "corner_bottom_right"};
    if (index >= 0 && index < 4) return I18N::T(keys[index]);
    return "";
}

ImVec2 RenderESPText(ImVec2 drawPos, ImU32 color, ImU32 outlineColor, std::string text, bool centered = true, bool swapHeight = false)
{
    ImGui::PushFont(G::espFont);
    ImVec2 textSize = ImGui::CalcTextSize(text.c_str());
    float horizOffset = centered ? textSize.x / 2 : 0.0f;
    float vertOffset = swapHeight ? textSize.y : 0.0f;
    ImGui::GetBackgroundDrawList()->AddText(ImVec2(drawPos.x - horizOffset + 1, drawPos.y - vertOffset + 1), outlineColor, text.c_str());
    ImGui::GetBackgroundDrawList()->AddText(ImVec2(drawPos.x - horizOffset - 1, drawPos.y - vertOffset - 1), outlineColor, text.c_str());
    ImGui::GetBackgroundDrawList()->AddText(ImVec2(drawPos.x - horizOffset + 1, drawPos.y - vertOffset - 1), outlineColor, text.c_str());
    ImGui::GetBackgroundDrawList()->AddText(ImVec2(drawPos.x - horizOffset - 1, drawPos.y - vertOffset + 1), outlineColor, text.c_str());
    ImGui::GetBackgroundDrawList()->AddText(ImVec2(drawPos.x - horizOffset, drawPos.y - vertOffset), color, text.c_str());
    ImGui::PopFont();

    return textSize;
}

// Angle of a screen point away from the crosshair, in degrees, derived from the camera FOV. Used to
// decide whether a far label is "in view" for the stacking column.
static float WorldLabelScreenAngleDeg(ImVec2 pos)
{
    const float halfW = G::screenWidth * 0.5f;
    const float halfH = G::screenHeight * 0.5f;
    if (halfW <= 0.0f || halfH <= 0.0f)
        return 0.0f;

    float vFovDeg = 60.0f;
    if (G::mainCamera)
    {
        const float fov = app::Camera_get_fieldOfView(G::mainCamera, NULL);
        if (fov > 1.0f && fov < 179.0f)
            vFovDeg = fov;
    }

    const float aspect = halfH > 0.0f ? (halfW / halfH) : 1.0f;
    const float tanV = tanf((vFovDeg * 0.5f) * 3.14159265f / 180.0f);
    const float tanH = tanV * aspect;

    const float nx = (pos.x - halfW) / halfW;
    const float ny = (pos.y - halfH) / halfH;

    const float ax = fabsf(atanf(nx * tanH) * 180.0f / 3.14159265f);
    const float ay = fabsf(atanf(ny * tanV) * 180.0f / 3.14159265f);
    return (std::max)(ax, ay);
}

// Near labels are drawn on the object immediately and registered as occupied space (top priority).
// Farther labels are collected and laid out at their own screen position; a label only moves when its
// text rectangle would overlap something already placed.
void QueueWorldLabel(ImVec2 w2sPos, float distance, const char* group, const std::string& text,
                     ImU32 color, ImU32 outline)
{
    if (!G::worldStackEnabled || distance <= G::worldNearRadius)
    {
        RenderESPText(w2sPos, color, outline, text);

        // Reserve the space so stacked labels keep clear of it.
        ImGui::PushFont(G::espFont);
        const ImVec2 size = ImGui::CalcTextSize(text.c_str());
        ImGui::PopFont();

        const float gap = (float)(std::max)(0, G::worldLabelGap);
        const float x = w2sPos.x - size.x * 0.5f;
        const float y = w2sPos.y - size.y * 0.5f;
        ESP::worldPlacedRects.push_back(ESP::WorldPlacedRect{ x - gap, y - gap, x + size.x + gap, y + size.y + gap });
        return;
    }

    if (ESP::worldStackItems.size() >= 160)
        return;

    ESP::worldStackItems.push_back(ESP::WorldStackItem{ text, group ? group : "", distance, w2sPos, color, outline });
}

// Order: type first (the group whose nearest member is closest wins), then distance inside a type.
// X is snapped per column so labels sharing a column stay put instead of jittering.
// Placement slides down, then up, and finally falls back to the original spot - a label is never
// dropped, which is what made entries vanish at some view angles.
void RenderWorldLabelStack()
{
    if (ESP::worldStackItems.empty())
        return;

    auto& items = ESP::worldStackItems;

    std::map<std::string, float> groupNearest;
    for (const auto& item : items)
    {
        auto found = groupNearest.find(item.group);
        if (found == groupNearest.end())
            groupNearest[item.group] = item.distance;
        else if (item.distance < found->second)
            found->second = item.distance;
    }

    std::sort(items.begin(), items.end(),
        [&groupNearest](const ESP::WorldStackItem& a, const ESP::WorldStackItem& b) {
            const float nearestA = groupNearest[a.group];
            const float nearestB = groupNearest[b.group];
            if (nearestA != nearestB)
                return nearestA < nearestB;
            if (a.group != b.group)
                return a.group < b.group;
            return a.distance < b.distance;
        });

    ImGui::PushFont(G::espFont);

    // Column snapping: bucket labels by screen X. A column shares one reference X and one width, so
    // every label in it can be aligned to the same edge.
    std::vector<size_t> byX(items.size());
    for (size_t k = 0; k < items.size(); k++)
        byX[k] = k;
    std::sort(byX.begin(), byX.end(), [&items](size_t a, size_t b) {
        return items[a].screenPos.x < items[b].screenPos.x;
    });

    std::vector<int> bucketOf(items.size(), 0);
    std::vector<float> bucketCenter, bucketMaxW;
    std::vector<int> bucketCount;
    {
        const float tolerance = (float)(std::max)(0, G::worldLabelAlignPx);
        for (size_t k = 0; k < byX.size(); k++)
        {
            const size_t idx = byX[k];
            const float x = items[idx].screenPos.x;
            const float w = ImGui::CalcTextSize(items[idx].text.c_str()).x;

            if (bucketCenter.empty() || fabsf(x - bucketCenter.back()) > tolerance)
            {
                bucketCenter.push_back(x);
                bucketMaxW.push_back(w);
                bucketCount.push_back(1);
                bucketOf[idx] = (int)bucketCenter.size() - 1;
            }
            else
            {
                const int b = (int)bucketCenter.size() - 1;
                bucketCenter[b] = (bucketCenter[b] * (float)bucketCount[b] + x) / (float)(bucketCount[b] + 1);
                bucketCount[b]++;
                bucketMaxW[b] = (std::max)(bucketMaxW[b], w);
                bucketOf[idx] = b;
            }
        }
    }

    std::vector<ESP::WorldPlacedRect> placed = ESP::worldPlacedRects;   // near labels win
    placed.reserve(placed.size() + items.size());

    const float gap = (float)(std::max)(0, G::worldLabelGap);
    const float screenH = (float)G::screenHeight;

    for (size_t idx = 0; idx < items.size(); idx++)
    {
        const auto& label = items[idx];
        const ImVec2 size = ImGui::CalcTextSize(label.text.c_str());
        const float step = size.y + gap + 1.0f;

        const int bucket = bucketOf[idx];
        const float colCenter = bucketCenter[bucket];
        const float colWidth = bucketMaxW[bucket];
        float x = colCenter - colWidth * 0.5f;                    // left aligned inside the column
        if (G::worldLabelAlign == 1)
            x = colCenter - size.x * 0.5f;                        // centered
        else if (G::worldLabelAlign == 2)
            x = colCenter + colWidth * 0.5f - size.x;             // right aligned
        const float startY = label.screenPos.y - size.y * 0.5f;
        float y = startY;

        auto free = [&](float testY) {
            const ESP::WorldPlacedRect rect{ x - gap, testY - gap, x + size.x + gap, testY + size.y + gap };
            for (const auto& other : placed)
            {
                if (!(rect.x1 < other.x0 || rect.x0 > other.x1 || rect.y1 < other.y0 || rect.y0 > other.y1))
                    return false;
            }
            return testY >= 0.0f && testY + size.y <= screenH;
        };

        bool ok = false;
        for (int guard = 0; guard < 96; guard++)          // try downward first
        {
            if (free(y)) { ok = true; break; }
            y += step;
            if (y + size.y > screenH) break;
        }
        if (!ok)                                          // then upward
        {
            y = startY;
            for (int guard = 0; guard < 96; guard++)
            {
                y -= step;
                if (y < 0.0f) break;
                if (free(y)) { ok = true; break; }
            }
        }
        if (!ok)                                          // never drop the label: keep it where it is
        {
            y = startY;
            ok = true;
        }

        placed.push_back(ESP::WorldPlacedRect{ x - gap, y - gap, x + size.x + gap, y + size.y + gap });

        ImGui::GetBackgroundDrawList()->AddRectFilled(
            ImVec2(x - 3.0f, y - 1.0f), ImVec2(x + size.x + 3.0f, y + size.y + 1.0f),
            IM_COL32(0, 0, 0, 70), 2.0f);
        RenderESPText(ImVec2(x + size.x * 0.5f, y), label.color, label.outline, label.text, true, false);
    }

    ImGui::PopFont();
}

void RenderWatermark()
{
    if (!G::watermark)
        return;

    ImGuiWindowFlags window_flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav;
    if (G::watermarkCorner != -1)
    {
        const float PAD = 10.0f;
        const ImGuiViewport* viewport = ImGui::GetMainViewport();
        ImVec2 work_pos = viewport->WorkPos;
        ImVec2 work_size = viewport->WorkSize;
        ImVec2 window_pos, window_pos_pivot;
        window_pos.x = (G::watermarkCorner & 1) ? (work_pos.x + work_size.x - PAD) : (work_pos.x + PAD);
        window_pos.y = (G::watermarkCorner & 2) ? (work_pos.y + work_size.y - PAD) : (work_pos.y + PAD);
        window_pos_pivot.x = (G::watermarkCorner & 1) ? 1.0f : 0.0f;
        window_pos_pivot.y = (G::watermarkCorner & 2) ? 1.0f : 0.0f;
        ImGui::SetNextWindowPos(window_pos, ImGuiCond_Always, window_pos_pivot);
        window_flags |= ImGuiWindowFlags_NoMove;
    }
    ImGui::SetNextWindowBgAlpha(0.35f);
    ImGui::Begin("Watermark", 0, window_flags);
    ImGui::PushFont(G::espFont);
    static const std::string version = LIBRARY_VERSION;
    static const std::string watermarkText = "UnKnoWnCheaTs.me | mankool | V" + version;
    ImGui::Text(watermarkText.c_str());
    ImGui::PopFont();
    ImGui::End();
}

void RenderTabPlayer()
{
    ImGui::Checkbox(I18N::T("player_godmode"), &Player::godmodeToggleKey.toggledOn);
    ImGui::SameLine();
    ImGui::SetCursorPosX(160);
    ImGui::PushID("GodmodeHotkey");
    ImGui::Hotkey("", Player::godmodeToggleKey);
    ImGui::PopID();

    ImGui::Checkbox(I18N::T("player_infinite_ammo"), &Player::infiAmmoToggleKey.toggledOn);
    ImGui::SameLine();
    ImGui::SetCursorPosX(160);
    ImGui::PushID("InfiAmmoHotkey");
    ImGui::Hotkey("", Player::infiAmmoToggleKey);
    ImGui::PopID();

    ImGui::Checkbox(I18N::T("player_gluegun_no_cooldown"), &Player::glueInstantToggleKey.toggledOn);
    ImGui::SameLine();
    ImGui::SetCursorPosX(160);
    ImGui::PushID("GlueInstantHotKey");
    ImGui::Hotkey("", Player::glueInstantToggleKey);
    ImGui::PopID();

    ImGui::Checkbox(I18N::T("player_instant_hack"), &Player::instaHackToggleKey.toggledOn);
    ImGui::SameLine();
    ImGui::SetCursorPosX(160);
    ImGui::PushID("InstaHackHotKey");
    ImGui::Hotkey("", Player::instaHackToggleKey);
    ImGui::PopID();

    ImGui::Checkbox(I18N::T("player_instant_scan"), &Player::instantScanToggleKey.toggledOn);
    ImGui::SameLine();
    ImGui::SetCursorPosX(160);
    ImGui::PushID("InstantScanHotKey");
    ImGui::Hotkey("", Player::instantScanToggleKey);
    ImGui::PopID();

    ImGui::Checkbox(I18N::T("player_solo_scan"), &Player::soloScanToggleKey.toggledOn);
    ImGui::SameLine();
    ImGui::SetCursorPosX(160);
    ImGui::PushID("SoloScanHotKey");
    ImGui::Hotkey("", Player::soloScanToggleKey);
    ImGui::PopID();

    ImGui::Checkbox(I18N::T("player_auto_scan"), &Player::autoScanToggleKey.toggledOn);
    ImGui::SameLine();
    ImGui::SetCursorPosX(160);
    ImGui::PushID("AutoScanHotKey");
    ImGui::Hotkey("", Player::autoScanToggleKey);
    ImGui::PopID();

    ImGui::Checkbox(I18N::T("player_full_auto"), &Player::fullAutoToggleKey.toggledOn);
    ImGui::SameLine();
    ImGui::SetCursorPosX(160);
    ImGui::PushID("FullAutoHotKey");
    ImGui::Hotkey("", Player::fullAutoToggleKey);
    ImGui::PopID();

    ImGui::Checkbox(I18N::T("player_no_recoil"), &Player::noRecoilToggleKey.toggledOn);
    ImGui::SameLine();
    ImGui::SetCursorPosX(160);
    ImGui::PushID("NoRecoilHotkey");
    ImGui::Hotkey("", Player::noRecoilToggleKey);
    ImGui::PopID();

    ImGui::Checkbox(I18N::T("player_no_spread"), &Player::noSpreadToggleKey.toggledOn);
    ImGui::SameLine();
    ImGui::SetCursorPosX(160);
    ImGui::PushID("NoSpreadHotkey");
    ImGui::Hotkey("", Player::noSpreadToggleKey);
    ImGui::PopID();

    ImGui::Checkbox(I18N::T("player_no_shake"), &Player::noShakeToggleKey.toggledOn);
    ImGui::SameLine();
    ImGui::SetCursorPosX(160);
    ImGui::PushID("NoShakeHotkey");
    ImGui::Hotkey("", Player::noShakeToggleKey);
    ImGui::PopID();

    ImGui::Checkbox(I18N::T("player_no_fog"), &Player::noFogToggleKey.toggledOn);
    ImGui::SameLine();
    ImGui::SetCursorPosX(160);
    ImGui::PushID("NoFogHotkey");
    ImGui::Hotkey("", Player::noFogToggleKey);
    ImGui::PopID();

    ImGui::Checkbox(I18N::T("player_speed_modifier"), &Player::speedModToggleKey.toggledOn);
    ImGui::SameLine();
    ImGui::SetCursorPosX(160);
    ImGui::PushID("SpeedModHotkey");
    ImGui::Hotkey("", Player::speedModToggleKey);
    ImGui::PopID();

    if (Player::speedModToggleKey.toggledOn)
    {
        ImGui::Indent();
        ImGui::SliderFloat(I18N::T("player_speed_multiplier"), &Player::speedMulti, 1.0f, 10.0f, "%.2fx");
        ImGui::Unindent();
    }

    ImGui::Checkbox(I18N::T("player_full_bright"), &Player::fullBrightToggleKey.toggledOn);
    ImGui::SameLine();
    ImGui::SetCursorPosX(160);
    ImGui::PushID("FullBrightHotkey");
    ImGui::Hotkey("", Player::fullBrightToggleKey);
    ImGui::PopID();

    if (Player::fullBrightToggleKey.toggledOn)
    {
        ImGui::Indent();
        ImGui::SliderFloat(I18N::T("player_full_bright_range"), &Player::fullBrightRange, 0.0f, 1000.0f);
        ImGui::SliderFloat(I18N::T("player_full_bright_intensity"), &Player::fullBrightIntensity, 0.0f, 2.0f);
        ImGui::SliderFloat(I18N::T("player_full_bright_angle"), &Player::fullBrightAngle, 0.0f, 360.0f);
        ImGui::ColorEdit4(I18N::T("player_full_bright_color"), (float*)&Player::fullBrightColor);
        ImGui::Unindent();
    }

    ImGui::SeparatorText(I18N::T("player_damage_multipliers"));
    ImGui::Checkbox(I18N::T("player_damage_enemy"), &Player::outgoingDamageToggleKey.toggledOn);
    ImGui::SameLine();
    ImGui::PushID("OutgoingDamageHotkey");
    ImGui::Hotkey("", Player::outgoingDamageToggleKey);
    ImGui::PopID();
    if (Player::outgoingDamageToggleKey.isToggled())
    {
        ImGui::Indent();
        ImGui::SliderFloat("##EnemyDmgMulti", &Player::outgoingDamageMulti, 0.1f, 100.0f);
        ImGui::Unindent();
    }
    ImGui::Checkbox(I18N::T("player_damage_received_self"), &Player::localDamageToggleKey.toggledOn);
    ImGui::SameLine();
    ImGui::PushID("LocalDamageHotkey");
    ImGui::Hotkey("", Player::localDamageToggleKey);
    ImGui::PopID();
    if (Player::localDamageToggleKey.isToggled())
    {
        ImGui::Indent();
        ImGui::SliderFloat("##SelfDmgMulti", &Player::localDamageMulti, 0.0f, 100.0f);
        ImGui::Unindent();
    }
    ImGui::Checkbox(I18N::T("player_damage_received_team"), &Player::teamDamageToggleKey.toggledOn);
    ImGui::SameLine();
    ImGui::PushID("TeamDamageHotkey");
    ImGui::Hotkey("", Player::teamDamageToggleKey);
    ImGui::PopID();
    if (Player::teamDamageToggleKey.isToggled())
    {
        ImGui::Indent();
        ImGui::SliderFloat("##TeamDmgMulti", &Player::teamDamageMulti, 0.0f, 100.0f);
        ImGui::Unindent();
    }
    ImGui::Checkbox(I18N::T("player_force_weakspot"), &Player::forceWeakspotToggleKey.toggledOn);
    ImGui::SameLine();
    ImGui::PushID("ForceWeakspotHotkey");
    ImGui::Hotkey("", Player::forceWeakspotToggleKey);
    ImGui::PopID();
    ImGui::Checkbox(I18N::T("player_turret_damage"), &Player::turretDamageToggleKey.toggledOn);
    ImGui::SameLine();
    ImGui::PushID("TurretDamageHotkey");
    ImGui::Hotkey("", Player::turretDamageToggleKey);
    ImGui::PopID();
    if (Player::turretDamageToggleKey.isToggled())
    {
        ImGui::Indent();
        ImGui::SliderFloat("##TurretDmgMulti", &Player::turretDamageMulti, 0.1f, 100.0f);
        ImGui::Checkbox(I18N::T("player_turret_local_only"), &Player::turretLocalOnly);
        ImGui::Unindent();
    }

    ImGui::Separator();
    if (ImGui::Button("Give Health"))
    if (ImGui::Button(I18N::T("player_give_health")))
        Player::GiveLocalHealth();
    ImGui::SameLine();
    ImGui::SetCursorPosX(160);
    ImGui::PushID("GiveHealthHotkey");
    ImGui::Hotkey("", Player::giveHealthKey);
    ImGui::PopID();

    if (ImGui::Button(I18N::T("player_give_disinfection")))
        Player::GiveLocalDisinfection();
    ImGui::SameLine();
    ImGui::SetCursorPosX(160);
    ImGui::PushID("GiveDisinHotkey");
    ImGui::Hotkey("", Player::giveDisinKey);
    ImGui::PopID();

    if (ImGui::Button(I18N::T("player_give_ammo")))
        Player::GiveLocalAmmo();
    ImGui::SameLine();
    ImGui::SetCursorPosX(160);
    ImGui::PushID("GiveAmmoHotkey");
    ImGui::Hotkey("", Player::giveAmmoKey);
    ImGui::PopID();

    ImGui::Separator();
    ImGui::PushID("AutoSelfRevive");
    ImGui::Checkbox(I18N::T("player_auto_self_revive"), &Player::autoSelfReviveToggleKey.toggledOn);
    ImGui::SameLine();
    ImGui::Hotkey("", Player::autoSelfReviveToggleKey);
    ImGui::PopID();

    if (ImGui::Button(I18N::T("player_self_revive")))
        Player::SelfRevive();
    ImGui::SameLine();
    ImGui::SetCursorPosX(160);
    ImGui::PushID("SelfReviveHotkey");
    ImGui::Hotkey("", Player::selfReviveKey);
    ImGui::PopID();

    ImGui::PushID("FullHpRevive");
    ImGui::Checkbox(I18N::T("player_full_hp_revive"), &Player::fullHpReviveToggleKey.toggledOn);
    ImGui::SameLine();
    ImGui::Hotkey("", Player::fullHpReviveToggleKey);
    ImGui::PopID();
}

void RenderAgentESPSection(ESP::AgentESPSection& section)
{
    // Store concatenated strings in local variables to avoid use-after-free with temporaries
    const std::string& type = section.type;
    
    std::string enabledLabel = std::string(I18N::T("esp_enabled")) + "##EnemyCheckbox" + type;
    ImGui::Checkbox(enabledLabel.c_str(), &section.show);

    if (ImGui::TreeNode(I18N::T("esp_boxes")))
    {
        std::string boxesLabel = std::string(I18N::T("esp_2d_boxes")) + "##Enemy" + type;
        std::string boxesColorId = "##EnemyBoxesColor" + type;
        ImGui::Checkbox(boxesLabel.c_str(), &section.showBoxes);
        ImGui::SameLine();
        ImGui::ColorEdit4(boxesColorId.c_str(), (float*)&section.boxesColor, ImGuiColorEditFlags_NoInputs | ImGuiColorEditFlags_NoLabel);
        section.boxesOutlineColor.w = section.boxesColor.w;

        std::string healthBarLabel = std::string(I18N::T("esp_healthbar")) + "##Enemy" + type;
        std::string healthBarThicknessId = "##SliderEnemyHealthBarThickness" + type;
        ImGui::Checkbox(healthBarLabel.c_str(), &section.showHealthBar);
        ImGui::Text(I18N::T("esp_bar_thickness"));
        ImGui::PushItemWidth(-21);
        ImGui::SliderInt(healthBarThicknessId.c_str(), &section.healthBarThickness, 1, 20);

        std::string healthBarTextLabel = std::string(I18N::T("esp_healthbar_text")) + "##Enemy" + type;
        std::string healthBarTextColorId = "##EnemyHealthBarTextColor" + type;
        std::string healthBarFullTextLabel = std::string(I18N::T("esp_healthbar_full_text")) + "##Enemy" + type;
        ImGui::Checkbox(healthBarTextLabel.c_str(), &section.healthBarText);
        ImGui::SameLine();
        ImGui::ColorEdit4(healthBarTextColorId.c_str(), (float*)&section.healthBarTextColor, ImGuiColorEditFlags_NoInputs | ImGuiColorEditFlags_NoLabel);
        section.healthBarTextOutlineColor.w = section.healthBarTextColor.w;
        ImGui::Checkbox(healthBarFullTextLabel.c_str(), &section.healthBarTextFull);
        
        ImGui::TreePop();
    }

    if (ImGui::TreeNode(I18N::T("esp_enemy_info")))
    {
        std::string infoEnabledLabel = std::string(I18N::T("esp_enabled")) + "##EnemyInfo" + type;
        std::string textColorId = "##EnemyTextColor" + type;
        ImGui::Checkbox(infoEnabledLabel.c_str(), &section.showInfo);
        ImGui::SameLine();
        ImGui::ColorEdit4(textColorId.c_str(), (float*)&section.textColor, ImGuiColorEditFlags_NoInputs | ImGuiColorEditFlags_NoLabel);
        section.textOutlineColor.w = section.textColor.w;
                
        std::string nameLabel = std::string(I18N::T("esp_name")) + "##EnemyName" + type;
        std::string typeLabel = std::string(I18N::T("esp_type")) + "##EnemyType" + type;
        std::string healthLabel = std::string(I18N::T("esp_health")) + "##EnemyHealth" + type;
        std::string distanceLabel = std::string(I18N::T("esp_distance")) + "##EnemyDistance" + type;
        ImGui::Checkbox(nameLabel.c_str(), &section.showName);
        ImGui::Checkbox(typeLabel.c_str(), &section.showType);
        ImGui::Checkbox(healthLabel.c_str(), &section.showHealth);
        ImGui::Checkbox(distanceLabel.c_str(), &section.showDistance);

        ImGui::TreePop();
    }

    if (ImGui::TreeNode(I18N::T("esp_skeleton")))
    {
        std::string skeletonEnabledLabel = std::string(I18N::T("esp_enabled")) + "##EnemySkeleton" + type;
        std::string skeletonColorId = "##EnemySkeletonColor" + type;
        std::string skeletonDistanceId = "##SliderEnemySkeletonDistance" + type;
        std::string skeletonThicknessId = "##SliderEnemySkeletonThickness" + type;
        ImGui::Checkbox(skeletonEnabledLabel.c_str(), &section.showSkeleton);
        ImGui::SameLine();
        ImGui::ColorEdit4(skeletonColorId.c_str(), (float*)&section.skeletonColor, ImGuiColorEditFlags_NoInputs | ImGuiColorEditFlags_NoLabel);

        ImGui::Text(I18N::T("esp_render_distance"));
        ImGui::PushItemWidth(-21);
        ImGui::SliderInt(skeletonDistanceId.c_str(), &section.skeletonRenderDistance, 0, 500);

        ImGui::Text(I18N::T("esp_line_thickness"));
        ImGui::PushItemWidth(-21);
        ImGui::SliderFloat(skeletonThicknessId.c_str(), &section.skeletonThickness, 0.0f, 10.0f);

        ImGui::TreePop();
    }

    ImGui::Text(I18N::T("esp_render_distance"));
    ImGui::PushItemWidth(-21);
    std::string renderDistanceId = "##SliderEnemyDistance" + type;
    ImGui::SliderInt(renderDistanceId.c_str(), &section.renderDistance, 0, 500);
}

void RenderTabESP()
{
    ImGui::Checkbox(I18N::T("esp_world_esp"), &ESP::worldESPToggleKey.toggledOn);
    ImGui::SameLine();
    ImGui::SetCursorPosX(160);
    ImGui::PushID("WorldESPHotkey");
    ImGui::Hotkey("", ESP::worldESPToggleKey);
    ImGui::PopID();

    ImGui::Checkbox(I18N::T("esp_enemy_esp"), &ESP::enemyESP.toggleKey.toggledOn);
    ImGui::SameLine();
    ImGui::SetCursorPosX(160);
    ImGui::PushID("EnemyESPHotkey");
    ImGui::Hotkey("", ESP::enemyESP.toggleKey);
    ImGui::PopID();

    if (ImGui::CollapsingHeader(I18N::T("esp_world")))
    {
        ImGui::SetCursorPosX(205);
        ImGui::Text(I18N::T("esp_render_distance"));

        
        for (auto it = ESP::espItemsReverse.begin(); it != ESP::espItemsReverse.end(); ++it)
        {
            std::string name = (*it).first;
            std::string code = (*it).second;
            ESP::WorldESPItem* itemSetting = ESP::espItemsMap[code];
            ImGui::Text(name.c_str());
            ImGui::SameLine();
            ImGui::SetCursorPosX(177);
            ImGui::Checkbox(("##Checkbox" + name).c_str(), &itemSetting->enabled);
            ImGui::SameLine();
            ImGui::PushItemWidth(-25);
            ImGui::SliderInt(("##Slider" + name).c_str(), &itemSetting->renderDistance, 0, 500);
            ImGui::SameLine();
            ImGui::ColorEdit4(("##Color" + name).c_str(), (float*)&itemSetting->renderColor, ImGuiColorEditFlags_NoInputs | ImGuiColorEditFlags_NoLabel);
            itemSetting->outlineColor.w = itemSetting->renderColor.w;
        }

        ImGui::Separator();
        ImGui::Checkbox("Stack overlapping labels", &G::worldStackEnabled);
        ImGui::SliderFloat("Near radius (m)", &G::worldNearRadius, 0.0f, 100.0f, "%.1f");
        ImGui::SliderInt("Label gap (px)", &G::worldLabelGap, 0, 12);
        ImGui::SliderInt("Align X (px)", &G::worldLabelAlignPx, 0, 120);
        {
            const char* alignModes[3] = { "Left", "Center", "Right" };
            ImGui::Combo("Text align", &G::worldLabelAlign, alignModes, 3);
        }
    }
    
    if (ImGui::CollapsingHeader(I18N::T("esp_enemy")))
    {
        // TODO: Add options to show different enemy types:
        //Weakling = 0x00000000,
        //Standard = 0x00000001,
        //Special = 0x00000002,
        //MiniBoss = 0x00000003,
        //Boss = 0x00000004,

        if (ImGui::TreeNode(I18N::T("esp_visible")))
        {
            RenderAgentESPSection(ESP::enemyESP.visibleSec);
            ImGui::TreePop();
        }

        if (ImGui::TreeNode(I18N::T("esp_non_visible")))
        {
            RenderAgentESPSection(ESP::enemyESP.nonVisibleSec);
            ImGui::TreePop();
        }
    }
}

void RenderTabAimbot()
{
    ImGui::Checkbox(I18N::T("aimbot_enemy_aimbot"), &Aimbot::settings.toggleKey.toggledOn);
    ImGui::SameLine();
    ImGui::PushID("EnemyAimbotHotkey");
    ImGui::Hotkey("", Aimbot::settings.toggleKey);
    ImGui::PopID();

    ImGui::Checkbox(I18N::T("aimbot_on_hold"), &Aimbot::settings.holdOnly);
    ImGui::SameLine();
    ImGui::PushID("EnemyAimbotHoldKey");
    ImGui::Hotkey("", Aimbot::settings.holdKey);
    ImGui::PopID();

    // Store concatenated strings in local variables to avoid use-after-free with temporaries
    std::string silentAimLabel = std::string(I18N::T("aimbot_silent_aim")) + "##EnemyAimbot";
    std::string magicBulletLabel = std::string(I18N::T("aimbot_magic_bullet")) + "##EnemyAimbot";
    std::string visibleOnlyLabel = std::string(I18N::T("aimbot_visible_only")) + "##EnemyAimbot";
    std::string aimAtArmorLabel = std::string(I18N::T("aimbot_aim_at_armor")) + "##EnemyAimbot";
    std::string renderFovLabel = std::string(I18N::T("aimbot_render_fov")) + "##EnemyAimbot";
    
    ImGui::Checkbox(silentAimLabel.c_str(), &Aimbot::settings.silentAim);
    ImGui::Checkbox(magicBulletLabel.c_str(), &Aimbot::settings.magicBullet);
    
    // Magic bullet settings (only show when magic bullet is enabled)
    if (Aimbot::settings.magicBullet)
    {
        ImGui::Indent(20.0f);
        
        // Shooting direction selection
        ImGui::Text(I18N::T("aimbot_magic_bullet_direction"));
        ImGui::SameLine();
        int* magicBulletDir = reinterpret_cast<int*>(&Aimbot::settings.magicBulletDirection);
        ImGui::PushItemWidth(150);
        const char* dirItems[] = {
            I18N::T("aimbot_magic_bullet_dir_above"),
            I18N::T("aimbot_magic_bullet_dir_front"),
            I18N::T("aimbot_magic_bullet_dir_behind"),
            I18N::T("aimbot_magic_bullet_dir_player"),
        };
        ImGui::Combo("##MagicBulletDirection", magicBulletDir, dirItems, IM_ARRAYSIZE(dirItems));
        ImGui::PopItemWidth();
        
        // Offset distance
        ImGui::Text(I18N::T("aimbot_magic_bullet_offset"));
        ImGui::SameLine();
        ImGui::PushItemWidth(100);
        ImGui::SliderFloat("##MagicBulletOffset", &Aimbot::settings.magicBulletOffset, 0.1f, 3.0f, "%.1fm");
        ImGui::PopItemWidth();
        
        std::string hitGhostLabel = std::string(I18N::T("aimbot_hit_ghost")) + "##EnemyAimbot";
        ImGui::Checkbox(hitGhostLabel.c_str(), &Aimbot::settings.hitGhostEnabled);
        if (Aimbot::settings.hitGhostEnabled)
        {
            ImGui::SameLine();
            ImGui::ColorEdit4("##HitGhostColor", (float*)&Aimbot::settings.hitGhostColor, 
                ImGuiColorEditFlags_NoInputs | ImGuiColorEditFlags_NoLabel);
            
            ImGui::Text(I18N::T("aimbot_hit_ghost_duration"));
            ImGui::SameLine();
            ImGui::PushItemWidth(100);
            ImGui::SliderFloat("##HitGhostDuration", &Aimbot::settings.hitGhostDuration, 0.1f, 3.0f, "%.2fs");
            ImGui::PopItemWidth();
            
            ImGui::Text(I18N::T("aimbot_hit_ghost_thickness"));
            ImGui::SameLine();
            ImGui::PushItemWidth(100);
            ImGui::SliderFloat("##HitGhostThickness", &Aimbot::settings.hitGhostThickness, 0.5f, 5.0f);
            ImGui::PopItemWidth();
        }
        
        // Bullet ray settings
        std::string bulletRayLabel = std::string(I18N::T("aimbot_bullet_ray")) + "##EnemyAimbot";
        ImGui::Checkbox(bulletRayLabel.c_str(), &Aimbot::settings.bulletRayEnabled);
        if (Aimbot::settings.bulletRayEnabled)
        {
            ImGui::SameLine();
            ImGui::ColorEdit4("##BulletRayColor", (float*)&Aimbot::settings.bulletRayColor, 
                ImGuiColorEditFlags_NoInputs | ImGuiColorEditFlags_NoLabel);
            
            ImGui::Text(I18N::T("aimbot_bullet_ray_duration"));
            ImGui::SameLine();
            ImGui::PushItemWidth(100);
            ImGui::SliderFloat("##BulletRayDuration", &Aimbot::settings.bulletRayDuration, 0.1f, 3.0f, "%.2fs");
            ImGui::PopItemWidth();
            
            ImGui::Text(I18N::T("aimbot_bullet_ray_thickness"));
            ImGui::SameLine();
            ImGui::PushItemWidth(100);
            ImGui::SliderFloat("##BulletRayThickness", &Aimbot::settings.bulletRayThickness, 0.5f, 5.0f);
            ImGui::PopItemWidth();
        }
        ImGui::Unindent(20.0f);
    }
    
    // Target highlight settings (always visible when aimbot enabled)
    std::string targetHighlightLabel = std::string(I18N::T("aimbot_target_highlight")) + "##EnemyAimbot";
    ImGui::Checkbox(targetHighlightLabel.c_str(), &Aimbot::settings.targetHighlight);
    if (Aimbot::settings.targetHighlight)
    {
        ImGui::SameLine();
        ImGui::ColorEdit4("##TargetHighlightColor", (float*)&Aimbot::settings.targetHighlightColor, 
            ImGuiColorEditFlags_NoInputs | ImGuiColorEditFlags_NoLabel);
        ImGui::SameLine();
        std::string targetMarkerLabel = std::string(I18N::T("aimbot_target_marker")) + "##EnemyAimbot";
        ImGui::Checkbox(targetMarkerLabel.c_str(), &Aimbot::settings.targetHighlightMarker);
    }
    
    ImGui::Checkbox(visibleOnlyLabel.c_str(), &Aimbot::settings.visibleOnly);
    ImGui::Checkbox(aimAtArmorLabel.c_str(), &Aimbot::settings.aimAtArmor);
    
    ImGui::Text(I18N::T("aimbot_aim_distance"));
    ImGui::SameLine();
    ImGui::PushItemWidth(-25);
    ImGui::SliderFloat("##AimDistanceSliderEnemyAimbot", &Aimbot::settings.maxDistance, 0.0f, 500.0f);
    
    ImGui::Text(I18N::T("aimbot_smoothing"));
    ImGui::SameLine();
    ImGui::PushItemWidth(-25);
    ImGui::SliderFloat("##SmoothingSliderEnemyAimbot", &Aimbot::settings.smoothing, 0.0f, 0.999f);
    
    ImGui::Checkbox(renderFovLabel.c_str(), &Aimbot::settings.renderFOV);
    ImGui::SameLine();
    ImGui::PushItemWidth(-25);
    ImGui::SliderFloat("##SliderEnemyAimbotFOV", &Aimbot::settings.aimFov, 0.0f, 360.0f);
    ImGui::SameLine();
    ImGui::ColorEdit4("##EnemyAimbotFOVColor", (float*)&Aimbot::settings.aimFovColor, ImGuiColorEditFlags_NoInputs | ImGuiColorEditFlags_NoLabel);
    ImGui::PopItemWidth();

    //int* aimType = reinterpret_cast<int*>(&Aimbot::settings.aimType);
    //ImGui::Text("Aim Type");
    //ImGui::SameLine();
    //ImGui::Combo("##AimTypeEnemyAimbot", aimType, Aimbot::AimTypeItems, IM_ARRAYSIZE(Aimbot::AimTypeItems));
    
    int* aimPriority = reinterpret_cast<int*>(&Aimbot::settings.priority);
    ImGui::Text(I18N::T("aimbot_aim_priority"));
    ImGui::SameLine();
    const char* priorityItems[] = {
        I18N::T("aimbot_priority_health"),
        I18N::T("aimbot_priority_distance"),
        I18N::T("aimbot_priority_fov"),
    };
    ImGui::Combo("##AimPriorityEnemyAimbot", aimPriority, priorityItems, IM_ARRAYSIZE(priorityItems));
}

// Render-thread controls: change only P0; route geometry and clipping stay identical.
static bool useCameraSampledOrigin=true;
static bool smoothNavOrigin = true;
static float navOriginHalfLifeMs = 16.0f;
enum class OriginTraceState { Idle, Armed, Capturing, Finished };
static OriginTraceState originTraceState = OriginTraceState::Idle;
static unsigned long long originTraceSampledFrames = 0;

void RenderTabMisc()
{
    ImGui::Hotkey(I18N::T("misc_toggle_menu_key"), G::menuKey);
    
    if (ImGui::Button(I18N::T("misc_unload_menu")))
        G::running = false;
    ImGui::SameLine();
    ImGui::Text(I18N::T("misc_key"));
    ImGui::SameLine();
    ImGui::PushID("UnloadMenuKey");
    ImGui::Hotkey("", G::unloadKey);
    ImGui::PopID();

    ImGui::Checkbox(I18N::T("misc_watermark"), &G::watermark);
    ImGui::Checkbox("ESP Diagnostic", &G::espDiagnostic);

    // Navigation controls get their own block instead of being squeezed onto one line.
    ImGui::Checkbox("Objective assistant", &G::navAssistantEnabled);
    ImGui::Checkbox("Camera-sampled route start (B)", &useCameraSampledOrigin);
    ImGui::Checkbox("Smooth route start (experimental)", &smoothNavOrigin);
    if (smoothNavOrigin)
        ImGui::SliderFloat("Route start smoothing half-life", &navOriginHalfLifeMs, 8.0f, 200.0f, "%.0f ms");
    if (ImGui::Button("Arm first-segment trace")) {
        originTraceState = OriginTraceState::Armed;
        originTraceSampledFrames = 0;
    }
    if (originTraceState == OriginTraceState::Armed)
        ImGui::TextUnformatted("READY: close menu to start; reopen it to stop");
    else if (originTraceState == OriginTraceState::Finished)
        ImGui::Text("FINISHED: %llu frames recorded", originTraceSampledFrames);
    ImGui::Checkbox("Fine navigation (experimental)", &ESP::fineNavigationEnabled);
    if (ESP::fineNavigationEnabled) {
        std::lock_guard<std::mutex> lock(G::navMtx);
        ImGui::TextUnformatted(ESP::fineNavigationStatus.c_str());
    }
    ImGui::Combo("Navigation objective layer", &ESP::navSelectedLayer, "Main\0Secondary\0Additional\0");
    ImGui::Checkbox("Parallel Secondary / Additional routes", &ESP::navParallelBranches);
    ImGui::Combo("Purple branch layer", &ESP::navBranchLayer, "Off\0Secondary\0Additional\0");
    std::vector<ESP::NavTarget> objectiveChoices;
    uintptr_t selectedTarget = 0;
    {
        std::lock_guard<std::mutex> lock(G::navMtx);
        objectiveChoices = ESP::navTargetHistory;
        selectedTarget = ESP::navManualTarget;
    }
    std::string selectedName = selectedTarget ? "Selected objective" : "Automatic";
    for (const auto& target : objectiveChoices)
        if (target.identity == selectedTarget) selectedName = target.label + (target.solved ? " [DONE]" : "");
    if (ImGui::BeginCombo("Objective target", selectedName.c_str()))
    {
        if (ImGui::Selectable("Automatic", selectedTarget == 0))
            G::callbacks.push([] { ESP::navManualTarget = 0; });
        for (const auto& target : objectiveChoices)
        {
            const auto label = "L" + std::to_string(target.layer) + " " + target.label
                + (target.solved ? " [done / last known]" : " [pending]") + "##" + std::to_string(target.identity);
            if (ImGui::Selectable(label.c_str(), selectedTarget == target.identity))
            {
                const auto id = target.identity;
                G::callbacks.push([id] { ESP::navManualTarget = id; });
            }
        }
        ImGui::EndCombo();
    }
    for(int layer=1;layer<=2;++layer) {
        uintptr_t selected=0;
        { std::lock_guard<std::mutex> lock(G::navMtx); selected=ESP::branchManualTargets[layer-1]; }
        std::string preview="Automatic";
        for(const auto& t:objectiveChoices) if(t.layer==layer && t.identity==selected)
            preview=t.label+(t.solved?" [DONE]":"");
        const char* title=layer==1?"Secondary target":"Additional target";
        if(ImGui::BeginCombo(title,preview.c_str())) {
            if(ImGui::Selectable("Automatic",selected==0))
                G::callbacks.push([layer] {ESP::branchManualTargets[layer-1]=0;});
            for(const auto& t:objectiveChoices) {
                if(t.layer!=layer) continue;
                const auto text="L"+std::to_string(t.layer)+" #"+std::to_string(t.chain)+" "+t.label
                    +(t.solved?" [DONE]":" [pending]")+"##"+std::to_string(t.identity);
                if(ImGui::Selectable(text.c_str(),selected==t.identity)) {
                    const auto id=t.identity;
                    G::callbacks.push([layer,id] {ESP::branchManualTargets[layer-1]=id;});
                }
            }
            ImGui::EndCombo();
        }
    }
    ImGui::PushItemWidth(180.0f);
    ImGui::SliderInt("Nav refresh (ms, 0 = 100ms)##navinterval", &G::navUpdateIntervalMs, 0, 2000);
    ImGui::PopItemWidth();
    if (ImGui::Button("Dump nav graph"))
        G::callbacks.push([] { ESP::DumpNavGraph(); });
    ImGui::SameLine();
    if (ImGui::Button("Rescan world objects"))
        G::callbacks.push([] { ESP::Rescan(); });
    
    // Dynamically generate corner options
    const char* cornerItems[4];
    for (int i = 0; i < 4; i++) {
        cornerItems[i] = GetCorner(i);
    }
    // Store concatenated string in local variable to avoid use-after-free with temporaries
    std::string locationLabel = std::string(I18N::T("misc_location")) + "##Watermark";
    ImGui::Combo(locationLabel.c_str(), &G::watermarkCorner, cornerItems, 4);

    ImGui::Separator();
#if ENABLE_CHINESE
    int currentLang = static_cast<int>(I18N::GetCurrentLanguage());
    if (G::chineseFontAvailable) {
        if (ImGui::Combo(I18N::T("misc_language"), &currentLang, I18N::LanguageNames, I18N::LanguageCount))
            I18N::SetLanguage(static_cast<I18N::Language>(currentLang));
    } else {
        const char* englishOnly[] = {"English"};
        ImGui::Combo(I18N::T("misc_language"), &currentLang, englishOnly, 1);
    }
    ImGui::Separator();
#endif

    static int selectedIndex = 0;
    if (ImGui::BeginCombo("##SpawnEnemyCombo", Enemy::enemyNames[selectedIndex].c_str()))
    {
        for (int i = 0; i < Enemy::enemyNames.size(); ++i)
        {
            const bool isSelected = (selectedIndex == i);
            if (ImGui::Selectable(Enemy::enemyNames[i].c_str(), isSelected))
            {
                selectedIndex = i;
            }
            if (isSelected)
            {
                ImGui::SetItemDefaultFocus();
            }
        }
        ImGui::EndCombo();
    }
    ImGui::SameLine();
    if (ImGui::Button(I18N::T("misc_spawn_enemy")))
        Enemy::SpawnEnemy(Enemy::enemyIDs[Enemy::enemyNames[selectedIndex]], app::AgentMode__Enum::Hibernate); // TODO: Fix map issue
}

void RenderTabConfig()
{
    if (ImGui::Button(I18N::T("config_save")))
        Config::Save();

    ImGui::SameLine();

    if (ImGui::Button(I18N::T("config_load")))
        Config::Load();
}

void RenderPickupItem(app::LG_PickupItem_Sync* pickupItem, app::pPickupItemState itemState, float distance, std::string itemCode, std::string terminalKey)
{
    static std::vector<std::string> nonexistantItems;

    if (itemState.status != app::ePickupItemStatus__Enum::PlacedInLevel)
        return;

    if (!G::mainCamera || (itemState.placement.position.x == 0.0f && itemState.placement.position.y == 0.0f && itemState.placement.position.z == 0.0f))
        return;

    ImVec2 w2sPos;
    if (!Math::WorldToScreen(itemState.placement.position, w2sPos))
        return;

    std::string itemName = il2cppi_to_string(pickupItem->fields.item->fields._PublicName_k__BackingField);
    if (itemName == "NEONATE HSU")
        itemName = "NEONATE_HSU";
    else if (itemName == "GLP Hormone mk 2")
        itemName = "GLP Hormone";

    if (itemCode.empty())
        itemCode = itemName;

    if (itemCode == "BACKUP_DATA_CUBE")
        itemCode = "DATA_CUBE";

    // A localized client reports a translated _PublicName; map it back to the canonical code so the
    // existing espItems entry (its checkbox, colour and render distance) applies.
    auto aliasIt = ESP::espItemsAliases.find(itemCode);
    if (aliasIt != ESP::espItemsAliases.end())
        itemCode = aliasIt->second;

    auto it = ESP::espItemsMap.find(itemCode);
    if (it == ESP::espItemsMap.end())
    {
        if (std::find(nonexistantItems.begin(), nonexistantItems.end(), itemName) == nonexistantItems.end())
        {
            nonexistantItems.push_back(itemName);
            std::string error = "ERROR: " + itemName + " does not exist in espItemsMap. Please report this.";
            il2cppi_log_write(error);
        }
        // Behind the Misc "ESP Diagnostic" toggle: draw unmatched items in yellow together with the
        // language-independent internal name, so a missing entry can be identified in game.
        if (G::espDiagnostic)
        {
            std::string internalName = il2cppi_to_string(app::Object_1_GetName(
                reinterpret_cast<app::Object_1*>(pickupItem->fields.item), NULL));
            std::string espStr = "UNKNOWN: " + itemName + " <" + internalName + "> ["
                + std::to_string(llround(distance)) + "m]";
            ImU32 color = ImGui::GetColorU32(ImVec4(1.0f, 1.0f, 0.0f, 1.0f));
            ImU32 outlineColor = ImGui::GetColorU32(ImVec4(0.0f, 0.0f, 0.0f, 1.0f));
            QueueWorldLabel(w2sPos, distance, itemCode.c_str(), espStr, color, outlineColor);
        }
        return;
    }

    auto espItemSetting = it->second;

    if (!espItemSetting->enabled || distance > espItemSetting->renderDistance)
        return;

    if (itemCode == "Partial Decoder" || itemCode == "Personnel ID")
        itemName = itemCode;
    else if (!terminalKey.empty())
        itemName = terminalKey;
    std::string espStr = itemName + " [" + std::to_string(llround(distance)) + "m]";

    ImU32 color = ImGui::GetColorU32(espItemSetting->renderColor);
    ImU32 outlineColor = ImGui::GetColorU32(espItemSetting->outlineColor);
    QueueWorldLabel(w2sPos, distance, itemCode.c_str(), espStr, color, outlineColor);
}

void RenderWorldItems()
{
    G::worldItemsMtx.lock();
    for (std::vector<ESP::WorldPickupItem>::iterator it = ESP::worldItems.begin(); it != ESP::worldItems.end(); ++it)
    {
        RenderPickupItem((*it).pickupItem, (*it).state, (*it).distance, "", "");
    }
    G::worldItemsMtx.unlock();
}

void RenderArtifacts()
{
    G::worldArtifMtx.lock();
    for (std::vector<ESP::WorldArtifactItem>::iterator it = ESP::worldArtifacts.begin(); it != ESP::worldArtifacts.end(); ++it)
    {
        if ((*it).pickupItem == nullptr) {
            continue;
        }

        std::string itemCode;
        switch ((*it).artifactItem->fields.m_artifactCategory)
        {
            case app::ArtifactCategory__Enum::Common:
                itemCode = "artifact_muted";
                break;
            case app::ArtifactCategory__Enum::Uncommon:
                itemCode = "artifact_bold";
                break;
            case app::ArtifactCategory__Enum::Rare:
                itemCode = "artifact_aggressive";
                break;
            case app::ArtifactCategory__Enum::_COUNT:
                // Should never happen, but we don't want to continue if it's invalid
                return;
        }

        RenderPickupItem((*it).pickupItem, (*it).state, (*it).distance, itemCode, ESP::espItems[itemCode]);
    }
    G::worldArtifMtx.unlock();
}

void RenderCarryItems()
{
    G::worldCarryMtx.lock();
    for (std::vector<ESP::WorldCarryItem>::iterator it = ESP::worldCarryItems.begin(); it != ESP::worldCarryItems.end(); ++it)
    {
        if ((*it).pickupItem == nullptr) {
            continue;
        }
        RenderPickupItem((*it).pickupItem, (*it).state, (*it).distance, "", il2cppi_to_string((*it).carryItem->fields.m_itemKey));
    }
    G::worldCarryMtx.unlock();
}

void RenderKeys()
{
    G::worldKeyMtx.lock();
    for (std::vector<ESP::WorldKeyItem>::iterator it = ESP::worldKeys.begin(); it != ESP::worldKeys.end(); ++it)
    {
        if ((*it).pickupItem == nullptr) {
            continue;
        }
        std::string keyName = il2cppi_to_string((*it).keyItem->fields.m_keyItem->fields.m_keyName);
        std::string terminalName = keyName + "_" + std::to_string((*it).keyItem->fields.m_keyItem->fields.m_keyNum);
        if (keyName.find("KEY_") != std::string::npos)
            keyName = "KEYCARD";
        RenderPickupItem((*it).pickupItem, (*it).state, (*it).distance, keyName, terminalName);
    }
    G::worldKeyMtx.unlock();
}

void RenderGenerics()
{
    G::worldGenericMtx.lock();
    for (std::vector<ESP::WorldGenericItem>::iterator it = ESP::worldGenerics.begin(); it != ESP::worldGenerics.end(); ++it)
    {
        if ((*it).pickupItem == nullptr) {
            continue;
        }
        std::string itemKey = (*it).genericItem->fields.m_itemKey != NULL ? il2cppi_to_string((*it).genericItem->fields.m_itemKey) : "";
        switch ((*it).genericItem->fields.m_type)
        {
            case app::eSmallGenericPickupType__Enum::Generic:
                RenderPickupItem((*it).pickupItem, (*it).state, (*it).distance, "", itemKey);
                break;
            case app::eSmallGenericPickupType__Enum::Personnel_Id:
                RenderPickupItem((*it).pickupItem, (*it).state, (*it).distance, "Personnel ID", itemKey);
                break;
        }
    }
    G::worldGenericMtx.unlock();
}

void RenderResourcePacks()
{
    G::worldResourcePackMtx.lock();
    for (std::vector<ESP::WorldResourceItem>::iterator it = ESP::worldResourcePacks.begin(); it != ESP::worldResourcePacks.end(); ++it)
    {
        if ((*it).pickupItem == nullptr) {
            continue;
        }
        RenderPickupItem((*it).pickupItem, (*it).state, (*it).distance, "", il2cppi_to_string((*it).resourceItem->fields.m_itemKey));
    }
    G::worldResourcePackMtx.unlock();
}

void RenderTerminals()
{
    auto espTerminalSetting = ESP::espItemsMap["Terminal"];
    if (!espTerminalSetting->enabled)
        return;

    G::worldTerminalsMtx.lock();
    for (std::vector<ESP::WorldTerminalItem>::iterator it = ESP::worldTerminals.begin(); it != ESP::worldTerminals.end(); ++it)
    {
        if (!G::mainCamera || ((*it).terminalItem->fields.m_position.x == 0.0f && (*it).terminalItem->fields.m_position.y == 0.0f && (*it).terminalItem->fields.m_position.z == 0.0f))
            continue;

        if ((*it).distance > espTerminalSetting->renderDistance)
            continue;

        ImVec2 w2sPos;
        if (!Math::WorldToScreen((*it).terminalItem->fields.m_position, w2sPos))
            continue;

        std::string terminalName = il2cppi_to_string((*it).terminalItem->fields._ItemKey_k__BackingField);
        std::string terminalPass = (*it).terminalItem->fields._IsPasswordProtected_k__BackingField ? "\n" + std::string(I18N::T("ingame_password")) + ": " + il2cppi_to_string((*it).terminalItem->fields.m_password) : "";
        std::string espStr = terminalName + " [" + std::to_string(llround((*it).distance)) + "m]" + terminalPass;

        ImU32 color = ImGui::GetColorU32(espTerminalSetting->renderColor);
        ImU32 outlineColor = ImGui::GetColorU32(espTerminalSetting->outlineColor);
        QueueWorldLabel(w2sPos, (*it).distance, "Terminal", espStr, color, outlineColor);
    }
    G::worldTerminalsMtx.unlock();
}

void RenderHSUs()
{
    auto espHSUSetting = ESP::espItemsMap["HSU"];
    if (!espHSUSetting->enabled)
        return;

    G::worldHSUMtx.lock();
    for (std::vector<ESP::WorldHSUItem>::iterator it = ESP::worldHSUItems.begin(); it != ESP::worldHSUItems.end(); ++it)
    {
        if (!G::mainCamera || !(*it).hsuItem->fields.m_isWardenObjective || ((*it).position.x == 0.0f && (*it).position.y == 0.0f && (*it).position.z == 0.0f))
            continue;

        if ((*it).distance > espHSUSetting->renderDistance)
            continue;

        ImVec2 w2sPos;
        if (!Math::WorldToScreen((*it).position, w2sPos))
            continue;

        std::string espStr = il2cppi_to_string((*it).hsuItem->fields.m_itemKey) + " [" + std::to_string(llround((*it).distance)) + "m]";

        ImU32 color = ImGui::GetColorU32(espHSUSetting->renderColor);
        ImU32 outlineColor = ImGui::GetColorU32(espHSUSetting->outlineColor);
        QueueWorldLabel(w2sPos, (*it).distance, "HSU", espStr, color, outlineColor);
    }
    G::worldHSUMtx.unlock();
}

void RenderBulkheads()
{
    auto espBulkheadSetting = ESP::espItemsMap["Bulkhead"];
    if (!espBulkheadSetting->enabled)
        return;

    G::worldBulkheadMtx.lock();
    for (std::vector<ESP::WorldBulkheadDC>::iterator it = ESP::worldBulkheadDCs.begin(); it != ESP::worldBulkheadDCs.end(); ++it)
    {
        if (!G::mainCamera || ((*it).position.x == 0.0f && (*it).position.y == 0.0f && (*it).position.z == 0.0f))
            continue;

        if ((*it).distance > espBulkheadSetting->renderDistance)
            continue;

        ImVec2 w2sPos;
        if (!Math::WorldToScreen((*it).position, w2sPos))
            continue;

        std::string espStr = il2cppi_to_string((*it).bulkheadDC->fields.m_itemKey) + " [" + std::to_string(llround((*it).distance)) + "m]";

        ImU32 color = ImGui::GetColorU32(espBulkheadSetting->renderColor);
        ImU32 outlineColor = ImGui::GetColorU32(espBulkheadSetting->outlineColor);
        QueueWorldLabel(w2sPos, (*it).distance, "Bulkhead", espStr, color, outlineColor);
    }
    G::worldBulkheadMtx.unlock();
}

void RenderGenerators()
{
    auto espGeneratorSetting = ESP::espItemsMap["GENERATOR"];
    if (!espGeneratorSetting || !espGeneratorSetting->enabled)
        return;

    if (!G::localPlayer)
        return;

    ImU32 color = ImGui::GetColorU32(espGeneratorSetting->renderColor);
    ImU32 outlineColor = ImGui::GetColorU32(espGeneratorSetting->outlineColor);

    G::worldGeneratorMtx.lock();
    for (auto clusterIt = ESP::worldGeneratorClusters.begin(); clusterIt != ESP::worldGeneratorClusters.end(); ++clusterIt)
    {
        auto cluster = clusterIt->cluster;
        if (!cluster || !clusterIt->alive() || !cluster->fields.m_generators)
            continue;

        int generatorCount = static_cast<int>(cluster->fields.m_generators->max_length);
        for (int i = 0; i < generatorCount; i++)
        {
            auto generator = cluster->fields.m_generators->vector[i];
            if (!generator)
                continue;

            app::Vector3 position;
            if (!ESP::GetGeneratorPosition(cluster, generator, i, position))
                continue;

            float distance = app::Vector3_Distance(position, G::localPlayer->fields.m_goodPosition, NULL);
            if (distance > espGeneratorSetting->renderDistance)
                continue;

            ImVec2 w2sPos;
            if (!Math::WorldToScreen(position, w2sPos))
                continue;

            std::string label = il2cppi_to_string(generator->fields.m_itemKey);
            if (label.empty())
                label = il2cppi_to_string(cluster->fields.m_itemKey);
            if (label.empty())
                label = "Generator";

            std::string espStr = label;
            if (generator->fields.m_serialNumber > 0)
                espStr += " #" + std::to_string(generator->fields.m_serialNumber);
            if (generator->fields.m_isWardenObjective)
                espStr += " (OBJ)";
            espStr += " [" + std::to_string(llround(distance)) + "m]";

            QueueWorldLabel(w2sPos, distance, "Generator", espStr, color, outlineColor);
        }
    }
    // Standalone generators (no cluster wrapper) - a level can use either shape.
    for (auto coreIt = ESP::worldGenerators.begin(); coreIt != ESP::worldGenerators.end(); ++coreIt)
    {
        auto core = coreIt->core;
        if (!core || !coreIt->alive())
            continue;

        app::Vector3 position;
        if (!ESP::GetGeneratorCorePosition(core, position))
            continue;

        float distance = app::Vector3_Distance(position, G::localPlayer->fields.m_goodPosition, NULL);
        if (distance > espGeneratorSetting->renderDistance)
            continue;

        ImVec2 w2sPos;
        if (!Math::WorldToScreen(position, w2sPos))
            continue;

        std::string label = il2cppi_to_string(core->fields.m_itemKey);
        if (label.empty())
            label = "Generator";

        std::string espStr = label;
        if (core->fields.m_serialNumber > 0)
            espStr += " #" + std::to_string(core->fields.m_serialNumber);
        if (core->fields.m_isWardenObjective)
            espStr += " (OBJ)";
        espStr += " [" + std::to_string(llround(distance)) + "m]";

        QueueWorldLabel(w2sPos, distance, "Generator", espStr, color, outlineColor);
    }

    G::worldGeneratorMtx.unlock();
}

void RenderWorldESP()
{
    ESP::worldStackItems.clear();
    ESP::worldPlacedRects.clear();

    RenderWorldItems();
    RenderResourcePacks();
    RenderArtifacts();
    RenderTerminals();
    RenderKeys();
    RenderGenerics();
    RenderCarryItems();
    RenderHSUs();

    RenderBulkheads();
    RenderGenerators();

    RenderWorldLabelStack();
}

void DrawBone(ImU32 color, Enemy::EnemyInfo* info, app::HumanBodyBones__Enum startBone, app::HumanBodyBones__Enum endBone, float thickness)
{
    int startIdx = static_cast<int>(startBone);
    int endIdx = static_cast<int>(endBone);
    
    if (startIdx < 0 || startIdx >= 64 || endIdx < 0 || endIdx >= 64) return;
    if (!info->hasBone[startIdx] || !info->hasBone[endIdx]) return;

    ImVec2 drawPosStart, drawPosEnd;
    
    if (info->screenPositionsValid[startIdx])
        drawPosStart = info->screenPositions[startIdx];
    else {
        if (!Math::WorldToScreen(info->bones[startIdx].position, drawPosStart)) return;
        info->screenPositions[startIdx] = drawPosStart;
        info->screenPositionsValid[startIdx] = true;
    }

    if (info->screenPositionsValid[endIdx])
        drawPosEnd = info->screenPositions[endIdx];
    else {
        if (!Math::WorldToScreen(info->bones[endIdx].position, drawPosEnd)) return;
        info->screenPositions[endIdx] = drawPosEnd;
        info->screenPositionsValid[endIdx] = true;
    }

    ImGui::GetBackgroundDrawList()->AddLine(drawPosStart, drawPosEnd, color, thickness);
}

void DrawSkeleton(Enemy::EnemyInfo* fullInfo)
{
    for (const auto& boneGroup : Enemy::skeletonBones)
    { 
        app::HumanBodyBones__Enum prevBoneType = (app::HumanBodyBones__Enum)-1;
        for (const auto& curBoneType : boneGroup)
        {
            if (prevBoneType == (app::HumanBodyBones__Enum)-1)
            {
                prevBoneType = curBoneType;
                continue;
            }
            
            const Enemy::Bone* prevBone = fullInfo->getBone(prevBoneType);
            const Enemy::Bone* curBone = fullInfo->getBone(curBoneType);
            
            if (!prevBone || !curBone) continue;

            bool isVisible = prevBone->visible || curBone->visible;
            auto& espSec = isVisible ? ESP::enemyESP.visibleSec : ESP::enemyESP.nonVisibleSec;

            if (espSec.showSkeleton && fullInfo->distance <= espSec.skeletonRenderDistance)
            {
                DrawBone(ImGui::GetColorU32(espSec.skeletonColor), fullInfo, prevBoneType, curBoneType, espSec.skeletonThickness);
            }

            prevBoneType = curBoneType;
        }
    }
}

void RenderEnemyAgent(Enemy::EnemyInfo* enemyInfo, ESP::AgentESPSection* espSettings)
{
    if (enemyInfo->distance > espSettings->renderDistance)
        return;

    // Check if this enemy is the current aimbot target
    bool isLockedTarget = Aimbot::settings.targetHighlight && 
                          Aimbot::settings.toggleKey.isToggled() &&
                          Aimbot::IsLockedTarget(enemyInfo->enemyAgent);

    const Enemy::Bone* headBone = enemyInfo->useFallback ? &enemyInfo->fallbackBone : enemyInfo->getBone(app::HumanBodyBones__Enum::Head);
    if (!headBone) return;

    ImVec2 w2sHead;
    if (!Math::WorldToScreen(headBone->position, w2sHead))
        return;

    ImVec2 min = w2sHead, max = w2sHead;
    bool valid = true;
    
    if (!enemyInfo->useFallback)
    {
        min.y = min.x = (std::numeric_limits<float>::max)();
        max.y = max.x = -(std::numeric_limits<float>::max)();

        int validBones = 0;
        for (int i = 0; i < 64; i++)
        {
            if (!enemyInfo->hasBone[i]) continue;
            
            ImVec2 curPos;
            if (enemyInfo->screenPositionsValid[i])
                curPos = enemyInfo->screenPositions[i];
            else {
                if (!Math::WorldToScreen(enemyInfo->bones[i].position, curPos)) {
                    continue; // Skip this bone for bounding box, but keep the enemy
                }
                enemyInfo->screenPositions[i] = curPos;
                enemyInfo->screenPositionsValid[i] = true;
            }
            min.x = (std::min)(min.x, curPos.x);
            min.y = (std::min)(min.y, curPos.y);
            max.x = (std::max)(max.x, curPos.x);
            max.y = (std::max)(max.y, curPos.y);
            validBones++;
        }
        if (validBones == 0) valid = false;
    }

    if (espSettings->showBoxes && !enemyInfo->useFallback && valid)
    {    
        ImU32 boxColor = isLockedTarget ? ImGui::GetColorU32(Aimbot::settings.targetHighlightColor) 
                                        : ImGui::GetColorU32(espSettings->boxesColor);
        ImU32 outlineColor = ImGui::GetColorU32(espSettings->boxesOutlineColor);
        
        ImGui::GetBackgroundDrawList()->AddRect(ImVec2{ min.x - 1.0f, min.y - 1.0f }, ImVec2{ max.x + 1.0f, max.y + 1.0f }, outlineColor);
        ImGui::GetBackgroundDrawList()->AddRect(ImVec2{ min.x + 1.0f, min.y + 1.0f }, ImVec2{ max.x - 1.0f, max.y - 1.0f }, outlineColor);
        ImGui::GetBackgroundDrawList()->AddRect(min, max, boxColor);
    }



    auto enemyDamage = reinterpret_cast<app::Dam_SyncedDamageBase*>(enemyInfo->enemyAgent->fields.Damage);
    std::string enemyHealth = std::to_string(llround(enemyDamage->fields._Health_k__BackingField));
    if (espSettings->showHealthBar && !enemyInfo->useFallback && valid)
    {
        float health = enemyDamage->fields._Health_k__BackingField;
        float healthMax = enemyDamage->fields._HealthMax_k__BackingField;
        float healthRatio = health / healthMax;

        float maxHeight = max.y - min.y;
        float barWidth = espSettings->healthBarThickness + 4.0f;
        ImVec2 barTopRight = { min.x - 2, min.y };
        ImVec2 barBotLeft = { min.x - barWidth, min.y + maxHeight };


        ImVec2 healthBotLeft = { barBotLeft.x + 1, barBotLeft.y };
        float healthHeight = (maxHeight - 2) * healthRatio;
        ImVec2 healthTopRight = { barTopRight.x - 1, healthBotLeft.y - healthHeight - 2.0f};
        ImVec4 healthColor = { (std::min)((2.0f * (100 - (healthRatio * 100.0f))) / 100.0f, 1.0f),
            (std::min)((2.0f * (healthRatio * 100.0f)) / 100.0f, 1.0f),
            0.0f, 1.0f };

        ImGui::GetBackgroundDrawList()->AddRect(barBotLeft, barTopRight, IM_COL32_BLACK); //Draw healthbar outline
        ImGui::GetBackgroundDrawList()->AddRectFilled(healthBotLeft, healthTopRight, ImGui::GetColorU32(healthColor)); //Draw healthbar

        if (espSettings->healthBarText && !(healthRatio == 1.0f && !espSettings->healthBarTextFull))
            RenderESPText(ImVec2(healthTopRight.x - (espSettings->healthBarThickness / 2), healthTopRight.y), ImGui::GetColorU32(espSettings->healthBarTextColor), ImGui::GetColorU32(espSettings->healthBarTextOutlineColor), enemyHealth, true, true);
    }

    if (espSettings->showInfo)
    {
        
        std::string enemyName = "";
        if (espSettings->showName)
        {
            enemyName = std::string(enemyInfo->enemyObjectName);
            auto gPrefabIndex = enemyName.find("GeneratedPrefab");
            if (gPrefabIndex != std::string::npos)
            {
                enemyName = enemyName.substr(0, gPrefabIndex);
                std::replace(enemyName.begin(), enemyName.end(), '_', ' ');
                enemyName.erase(enemyName.find_last_not_of(' ') + 1);
            }
        }

        std::string enemyType = "";
        if (espSettings->showType)
        {
            switch (enemyInfo->enemyAgent->fields.EnemyData->fields._EnemyType_k__BackingField)
            {
            case app::eEnemyType__Enum::Weakling:
                enemyType = I18N::T("ingame_weakling");
                break;
            case app::eEnemyType__Enum::Standard:
                enemyType = I18N::T("ingame_standard");
                break;
            case app::eEnemyType__Enum::Special:
                enemyType = I18N::T("ingame_special");
                break;
            case app::eEnemyType__Enum::MiniBoss:
                enemyType = I18N::T("ingame_miniboss");
                break;
            case app::eEnemyType__Enum::Boss:
                enemyType = I18N::T("ingame_boss");
                break;
            }
        }

        ImU32 color = ImGui::GetColorU32(espSettings->textColor);
        ImU32 outlineColor = ImGui::GetColorU32(espSettings->textOutlineColor);

        float center = (min.x + max.x) / 2.0f;
        ImVec2 topCenter = { center, min.y };
        ImVec2 bottomCenter = { center, max.y };
        
        // Calculate text positions from top of box upward
        float currentY = topCenter.y;
        
        ImVec2 typeTextSize = ImVec2();
        if (espSettings->showType)
        {
            typeTextSize = RenderESPText(ImVec2(topCenter.x, currentY), color, outlineColor, enemyType, true, true);
            currentY -= typeTextSize.y;
        }
        if (espSettings->showName)
        {
            ImVec2 nameTextSize = RenderESPText(ImVec2(topCenter.x, currentY), color, outlineColor, enemyName, true, true);
            currentY -= nameTextSize.y;
        }
        
        // Show [LOCKED] marker above everything else
        if (isLockedTarget && Aimbot::settings.targetHighlightMarker)
        {
            ImU32 lockedColor = ImGui::GetColorU32(Aimbot::settings.targetHighlightColor);
            RenderESPText(ImVec2(topCenter.x, currentY), lockedColor, outlineColor, 
                std::string("[") + I18N::T("esp_locked") + "]", true, true);
        }


        ImVec2 distanceTextSize = ImVec2();
        if (espSettings->showDistance)
            distanceTextSize = RenderESPText(bottomCenter, color, outlineColor, "[" + std::to_string(llround(enemyInfo->distance)) + "m]", true, false);
        if (espSettings->showHealth)
            RenderESPText(ImVec2(bottomCenter.x, bottomCenter.y + distanceTextSize.y), color, outlineColor, std::string(I18N::T("ingame_hp")) + ": " + enemyHealth, true, false);

    }

    DrawSkeleton(enemyInfo);
}

void RenderEnemyESP()
{
    auto enemiesSnap = Enemy::enemiesReady.load();
    if (!enemiesSnap || enemiesSnap->empty()) return;

    // Use a temporary vector of pointers for sorting to avoid copying shared_ptrs
    static std::vector<Enemy::EnemyInfo*> sortedEnemies;
    sortedEnemies.clear();
    sortedEnemies.reserve(enemiesSnap->size());

    for (auto& enemy : *enemiesSnap)
        sortedEnemies.push_back(enemy.get());

    // Sorting by distance ensures enemies further away are drawn first (if we cared about transparency)
    std::sort(sortedEnemies.begin(), sortedEnemies.end(), [](Enemy::EnemyInfo* lhs, Enemy::EnemyInfo* rhs) {
        return lhs->distance > rhs->distance;
    });

    for (auto enemyInfo : sortedEnemies)
    {
        if (!G::mainCamera || !(enemyInfo->enemyAgent->fields.m_alive))
            continue;

        if (enemyInfo->visible && ESP::enemyESP.visibleSec.show)
            RenderEnemyAgent(enemyInfo, &ESP::enemyESP.visibleSec);
        else if (!enemyInfo->visible && ESP::enemyESP.nonVisibleSec.show)
            RenderEnemyAgent(enemyInfo, &ESP::enemyESP.nonVisibleSec);
    }
}

void RenderAimbotESP()
{
    if (Aimbot::settings.renderFOV)
    {
        float vertFOV = app::Camera_get_fieldOfView(G::mainCamera, NULL);
        float vFOVRad = (float)ANG_RAD(vertFOV);
        float camHeight = tanf(vFOVRad * 0.5f);
        float camAspect = app::Camera_get_aspect(G::mainCamera, NULL);
        float hFOVRad = atanf(camHeight * camAspect) * 2.0f;

        float radAimbotFOV = (float)ANG_RAD(Aimbot::settings.aimFov);
        float circleRadius = (tanf(radAimbotFOV / 2.0f) / tanf(hFOVRad / 2.0f)) * (G::screenWidth / 2.0f);
        ImGui::GetBackgroundDrawList()->AddCircle({ G::screenWidth / 2.0f, G::screenHeight / 2.0f }, circleRadius, ImGui::GetColorU32(Aimbot::settings.aimFovColor));
    }
}

// Route drawn as connected world-space segments from the player's node to the objective node.
//
// The previous version clipped the near plane at 0.001, i.e. one millimetre in front of the camera.
// The route's first vertex is the player's own position, which in a first-person camera sits at
// (almost) zero depth along the view axis. So that end of the first segment either survived with a w
// of a few thousandths, or was cut at exactly w = 0.001 - and either way it was then divided by that
// w, which puts it thousands of pixels off screen. Strafing sideways changes the sign and size of
// that near-zero depth constantly, so the visible end of the first segment swung across the screen;
// walking forward barely moves the lateral term, which is why panning left and right looked worse.
//
// Clipping at a usable view depth instead keeps that end on a fixed plane, where it slides smoothly
// out of frame as the route turns away from the camera. This is a display threshold chosen for
// projection stability, not the game camera's true near plane - it is deliberately further out, so
// navigation geometry closer than this to the camera is not drawn at all.
//
// It does not fix camera/position sampling timing: the matrix still comes from the game-thread
// update, and the route's live start point is still read at draw time. If the line keeps jittering
// *relative to the ground* with geometry unchanged, that is the remaining suspect, not this clip.
static constexpr float kNavNearDepth = 0.25f;

struct NavClipPoint { float x, y, z, w; };

// One projection snapshot per frame. The matrix is copied once, so every segment of every route is
// projected against the same camera state instead of re-reading the global mid-frame.
struct NavProjection
{
    app::Matrix4x4 matrix{};
    int width = 0;
    int height = 0;
    bool matrixFinite = false;

    bool usable() const { return matrixFinite && width > 0 && height > 0; }
};

static bool NavMatrixFinite(const app::Matrix4x4& m)
{
    const float v[16] = {m.m00, m.m01, m.m02, m.m03, m.m10, m.m11, m.m12, m.m13,
        m.m20, m.m21, m.m22, m.m23, m.m30, m.m31, m.m32, m.m33};
    for (float f : v)
        if (!std::isfinite(f))
            return false;
    return true;
}

static NavProjection CaptureNavProjection()
{
    NavProjection out;
    {
        std::lock_guard<std::mutex> lock(G::matrixMtx);
        out.matrix = G::renderViewMatrix;
    }
    out.width = G::screenWidth;
    out.height = G::screenHeight;
    // A non-finite matrix makes every clip-plane comparison read false, which silently degrades the
    // clip into an unclipped divide by a NaN w. Reject it once here rather than per segment.
    out.matrixFinite = NavMatrixFinite(out.matrix);
    return out;
}

static bool NavFinite(const app::Vector3& v)
{
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}

static NavClipPoint NavTransform(const NavProjection& projection, const app::Vector3& v)
{
    const auto& m = projection.matrix;
    return NavClipPoint{
        m.m00 * v.x + m.m01 * v.y + m.m02 * v.z + m.m03,
        m.m10 * v.x + m.m11 * v.y + m.m12 * v.z + m.m13,
        m.m20 * v.x + m.m21 * v.y + m.m22 * v.z + m.m23,
        m.m30 * v.x + m.m31 * v.y + m.m32 * v.z + m.m33};
}

static ImVec2 NavToScreen(const NavProjection& projection, const NavClipPoint& c)
{
    return ImVec2((c.x / c.w + 1.0f) * 0.5f * (float)projection.width,
        (1.0f - c.y / c.w) * 0.5f * (float)projection.height);
}

// Sutherland-Hodgman against a single plane, evaluated on the pre-division clip coordinates so the cut
// lands exactly where the edge crosses the plane.
static bool NavClipPlane(NavClipPoint& first, NavClipPoint& last, float fa, float fb)
{
    if (fa < 0.0f && fb < 0.0f) return false;
    if (fa >= 0.0f && fb >= 0.0f) return true;
    const float denom = fa - fb;
    const float t = denom != 0.0f ? fa / denom : 0.0f;
    const NavClipPoint cut{first.x + (last.x - first.x) * t,
        first.y + (last.y - first.y) * t,
        first.z + (last.z - first.z) * t,
        first.w + (last.w - first.w) * t};
    if (fa < 0.0f) first = cut; else last = cut;
    return true;
}

static bool ClipNavSegment(const NavProjection& projection, const app::Vector3& from, const app::Vector3& to,
    NavClipPoint& first, NavClipPoint& last)
{
    if (!NavFinite(from) || !NavFinite(to)) return false;
    first = NavTransform(projection, from);
    last = NavTransform(projection, to);
    // Depth first: this is the plane that keeps every later division finite and positive.
    if (!NavClipPlane(first, last, first.w - kNavNearDepth, last.w - kNavNearDepth)) return false;
    if (!NavClipPlane(first, last, first.x + first.w, last.x + last.w)) return false;
    if (!NavClipPlane(first, last, first.w - first.x, last.w - last.x)) return false;
    if (!NavClipPlane(first, last, first.y + first.w, last.y + last.w)) return false;
    if (!NavClipPlane(first, last, first.w - first.y, last.w - last.y)) return false;
    return true;
}

static bool NavScreenFinite(const ImVec2& p)
{
    return std::isfinite(p.x) && std::isfinite(p.y);
}

// Endcap and label marker. Depth uses the same threshold as the segments so the circle and the line
// disappear together as a target goes behind the camera. The side planes are deliberately NOT applied
// here, matching how the label used to behave: a marker whose centre just left the screen still
// draws, so a label neither pops in and out at the edge nor vanishes while its text is still visible.
// The cost is that the circle can sit slightly outside where the route was clipped to the frame edge.
static bool ProjectNavPoint(const NavProjection& projection, const app::Vector3& world, ImVec2& out)
{
    if (!NavFinite(world)) return false;
    const NavClipPoint c = NavTransform(projection, world);
    // Same side of the depth threshold as the segment clip (w - near >= 0), so a target that sits
    // exactly on the threshold is treated identically by the line and by its marker.
    if (!(c.w >= kNavNearDepth)) return false;
    const ImVec2 screen = NavToScreen(projection, c);
    if (!NavScreenFinite(screen)) return false;
    out = screen;
    return true;
}

static void DrawNavRoute(ImDrawList* draw, const NavProjection& projection,
    const std::vector<app::Vector3>& points, ImU32 color)
{
    for (size_t i = 1; i < points.size(); i++)
    {
        NavClipPoint first, last;
        if (!ClipNavSegment(projection, points[i - 1], points[i], first, last))
            continue;
        const ImVec2 a = NavToScreen(projection, first);
        const ImVec2 b = NavToScreen(projection, last);
        if (!NavScreenFinite(a) || !NavScreenFinite(b))
            continue;
        draw->AddLine(a, b, color, 2.0f);
        // For the first segment, `a` may be a temporary screen-edge/near-plane
        // intersection rather than a real route vertex. Do not mark that
        // transient clip point; P0->P1 and all Partial geometry remain drawn.
        if (i > 1)
            draw->AddCircleFilled(a, 2.0f, color);
    }
}

struct NavOriginSmoother {
    using Clock = std::chrono::steady_clock;
    Clock::time_point lastFrame{};
    const void* owner = nullptr;
    const void* camera = nullptr;
    bool cameraSampled = false;
    bool ready = false;
    app::Vector3 position{};
    app::Vector3 lastRaw{};

    app::Vector3 Update(app::Vector3 raw, const void* nextOwner, const void* nextCamera,
        bool nextCameraSampled, Clock::time_point now)
    {
        if (!NavFinite(raw)) {
            ready = false;
            return raw;
        }
        const float dt = std::chrono::duration<float>(now - lastFrame).count();
        const float dx = raw.x - lastRaw.x, dy = raw.y - lastRaw.y, dz = raw.z - lastRaw.z;
        if (!ready || owner != nextOwner || camera != nextCamera || cameraSampled != nextCameraSampled
            || dt < 0.0f || dt > 0.10f || dx*dx + dy*dy + dz*dz > 2.25f) {
            position = raw;
        } else {
            // Frame-rate-independent smoothing; no extrapolation.
            const float halfLifeSeconds = navOriginHalfLifeMs * 0.001f;
            const float alpha = -std::expm1(-0.69314718f * dt / halfLifeSeconds);
            position.x += alpha * (raw.x - position.x);
            position.y += alpha * (raw.y - position.y);
            position.z += alpha * (raw.z - position.z);
        }
        lastFrame = now;
        lastRaw = raw;
        owner = nextOwner;
        camera = nextCamera;
        cameraSampled = nextCameraSampled;
        ready = true;
        return position;
    }
};

void RenderNavPath()
{
    if (!G::navAssistantEnabled)
        return;

    std::vector<app::Vector3> points;
    std::string label;
    float length = 0.0f;
    int doors = 0;
    int lockedDoors = 0;
    std::vector<app::Vector3> prepPoints;
    std::string prepLabel;
    float prepLength = 0.0f;
    {
        std::lock_guard<std::mutex> lock(G::navMtx);
        points = ESP::navPathPoints;
        label = ESP::navPathLabel;
        length = ESP::navPathLength;
        doors = ESP::navPathDoors;
        lockedDoors = ESP::navPathLockedDoors;
        prepPoints = ESP::navPrepPathPoints;
        prepLabel = ESP::navPrepPathLabel;
        prepLength = ESP::navPrepPathLength;
    }
    std::array<ESP::BranchRouteDisplay,2> branches;
    {
        std::lock_guard<std::mutex> lock(G::navMtx);
        branches=ESP::branchRoutes;
    }
    if (points.size()<2 && prepPoints.size()<2
        && branches[0].points.size()<2 && branches[0].prepPoints.size()<2
        && branches[1].points.size()<2 && branches[1].prepPoints.size()<2) return;

    const NavProjection projection = CaptureNavProjection();
    if (!projection.usable())
        return;

    const auto sample=G::renderNavOrigin;
    const bool valid=sample.sequence && sample.owner==G::localPlayer && sample.camera==G::mainCamera && NavFinite(sample.position);
    const auto live=G::localPlayer->fields._.m_position;
    static app::Vector3 tracePreviousLive{};
    static ULONGLONG tracePreviousTick=0;
    const ULONGLONG traceNow=GetTickCount64();
    const double traceDt=tracePreviousTick ? (traceNow-tracePreviousTick)/1000.0 : 0.0;
    const app::Vector3 traceVelocity = traceDt > 0.0 ? app::Vector3{(live.x-tracePreviousLive.x)/static_cast<float>(traceDt),(live.y-tracePreviousLive.y)/static_cast<float>(traceDt),(live.z-tracePreviousLive.z)/static_cast<float>(traceDt)} : app::Vector3{};
    tracePreviousLive=live; tracePreviousTick=traceNow;
    const bool cameraSampled = useCameraSampledOrigin && valid;
    const auto rawStart = cameraSampled ? sample.position : live;
    static NavOriginSmoother smoother;
    const auto smoothStart = smoother.Update(rawStart, G::localPlayer, G::mainCamera,
        cameraSampled, NavOriginSmoother::Clock::now());
    const auto start = smoothNavOrigin ? smoothStart : rawStart;
    if (!G::showMenu && originTraceState == OriginTraceState::Capturing) {
        ++originTraceSampledFrames;
        auto trace=[&](const char* name,const std::vector<app::Vector3>& route) {
            if(route.size()<2) return;
            auto screen=[&](app::Vector3 p,ImVec2& a,ImVec2& b) {
                NavClipPoint ca,cb;
                if(!ClipNavSegment(projection,p,route[1],ca,cb)) return false;
                a=NavToScreen(projection,ca); b=NavToScreen(projection,cb);
                return NavScreenFinite(a)&&NavScreenFinite(b);
            };
            ImVec2 a{},b{},c{},d{},smoothA{},smoothB{};
            const bool vs = screen(smoothStart, smoothA, smoothB);
            bool va=screen(live,a,b), vb=valid && screen(sample.position,c,d);
            char msg[1024]; snprintf(msg,sizeof(msg),"NavHeadAB: frame=%d route=%s mode=%s sampleSeq=%llu valid=%d geomSeq=%llu geomPoints=%zu geomOrigin=(%.3f,%.3f,%.3f) p0A=(%.3f,%.3f,%.3f) p0B=(%.3f,%.3f,%.3f) v=(%.3f,%.3f,%.3f) p1=(%.3f,%.3f,%.3f) A=%d(%.1f,%.1f)-(%.1f,%.1f) B=%d(%.1f,%.1f)-(%.1f,%.1f) smoothOn=%d p0Smooth=(%.4f,%.4f,%.4f) S=%d(%.1f,%.1f)-(%.1f,%.1f) halfLifeMs=%.1f", ImGui::GetFrameCount(),name,cameraSampled?"B":"A",sample.sequence,valid,ESP::navGeometrySequence,ESP::navGeometryPointCount,ESP::navGeometryOrigin.x,ESP::navGeometryOrigin.y,ESP::navGeometryOrigin.z,live.x,live.y,live.z,sample.position.x,sample.position.y,sample.position.z,traceVelocity.x,traceVelocity.y,traceVelocity.z,route[1].x,route[1].y,route[1].z,va,a.x,a.y,b.x,b.y,vb,c.x,c.y,d.x,d.y, smoothNavOrigin, smoothStart.x,smoothStart.y,smoothStart.z,vs,smoothA.x,smoothA.y,smoothB.x,smoothB.y,navOriginHalfLifeMs);
            il2cppi_log_write(msg);
        };
        trace("main",points);trace("main-prep",prepPoints);
        trace("secondary",branches[0].points);trace("secondary-prep",branches[0].prepPoints);
        trace("additional",branches[1].points);trace("additional-prep",branches[1].prepPoints);
    }
    ImDrawList* draw = ImGui::GetBackgroundDrawList();
    const ImU32 lineColor = IM_COL32(80, 200, 255, 220);

    // The route's stored first vertex is the player position from the last game-thread refresh, which
    // can be a whole frame stale. Feed the live position in at draw time so the line starts at the
    // player, but do it here, on a local copy, so the shared route buffer stays untouched.
    if (G::localPlayer && !points.empty())
        points.front() = start;

    DrawNavRoute(draw, projection, points, lineColor);

    // Secondary route in a different colour: the cell (or generator) that unlocks a door on the way.
    if (!prepLabel.empty() && prepPoints.size() >= 2)
    {
        if (G::localPlayer)
            prepPoints.front() = start;

        const ImU32 prepColor = IM_COL32(255, 170, 60, 220);
        DrawNavRoute(draw, projection, prepPoints, prepColor);

        ImVec2 prepEnd;
        if (ProjectNavPoint(projection, prepPoints.back(), prepEnd))
        {
            draw->AddCircle(prepEnd, 7.0f, prepColor, 12, 2.0f);
            ImGui::PushFont(G::espFont);
            RenderESPText(ImVec2(prepEnd.x, prepEnd.y + 12.0f), prepColor, IM_COL32(0, 0, 0, 255),
                "PREP " + prepLabel + "  " + std::to_string((int)llround(prepLength)) + "m", true, false);
            ImGui::PopFont();
        }
    }

    ImVec2 endScreen;
    if (!points.empty() && ProjectNavPoint(projection, points.back(), endScreen))
    {
        draw->AddCircle(endScreen, 8.0f, lineColor, 12, 2.0f);
        if (!label.empty())
        {
            ImGui::PushFont(G::espFont);
            RenderESPText(ImVec2(endScreen.x, endScreen.y + 12.0f), lineColor, IM_COL32(0, 0, 0, 255),
                label + "  " + std::to_string((int)llround(length)) + "m"
                + (doors > 0 ? "  doors " + std::to_string(doors) + (lockedDoors > 0 ? " (" + std::to_string(lockedDoors) + " locked)" : "") : ""),
                true, false);
            ImGui::PopFont();
        }

    }

    for(size_t i=0;i<branches.size();++i) {
        auto renderBranch=[&](std::vector<app::Vector3>& route,const std::string& text,float metres,ImU32 color) {
            if(route.size()<2) return;
            if(G::localPlayer) route.front()=start;
            DrawNavRoute(draw,projection,route,color);
            ImVec2 endpoint;
            if(ProjectNavPoint(projection,route.back(),endpoint)) {
                draw->AddCircle(endpoint,7.0f,color,12,2.0f);
                ImGui::PushFont(G::espFont);
                RenderESPText(ImVec2(endpoint.x,endpoint.y+12.0f),color,IM_COL32(0,0,0,255),
                    text+"  "+std::to_string(static_cast<int>(llround(metres)))+"m",true,false);
                ImGui::PopFont();
            }
        };
        auto& branch=branches[i];
        const std::string owner=i==0?"Secondary":"Additional";
        renderBranch(branch.points,owner+": "+branch.label,branch.length,
            i==0?IM_COL32(180,100,255,220):IM_COL32(255,100,180,220));
        renderBranch(branch.prepPoints,owner+" PREP: "+branch.prepLabel,branch.prepLength,
            i==0?IM_COL32(70,230,100,220):IM_COL32(170,255,170,220));
    }
}

// Objective assistant HUD: objective items with graph distance from the player, unsolved first.
void RenderNavAssistant()
{
    if (!G::navAssistantEnabled)
        return;

    std::vector<ESP::ObjectiveInfo> objectives;
    {
        std::lock_guard<std::mutex> lock(ESP::objMtx);
        objectives = ESP::objectiveInfos;
    }

    std::vector<ESP::NavTarget> targets;
    {
        std::lock_guard<std::mutex> lock(G::navMtx);
        targets = ESP::navTargets;
    }
    if (targets.empty())
        return;

    std::sort(targets.begin(), targets.end(), [](const ESP::NavTarget& a, const ESP::NavTarget& b) {
        // Exit is the last resort, never the first line of the objective list.
        const bool aExit = a.label == "Exit";
        const bool bExit = b.label == "Exit";
        if (aExit != bExit)
            return !aExit;
        if (a.solved != b.solved)
            return !a.solved;
        if (a.hasNode != b.hasNode)
            return a.hasNode;
        return a.nodeDistance < b.nodeDistance;
    });

    ImGui::PushFont(G::espFont);
    const float lineHeight = ImGui::GetTextLineHeight() + 3.0f;
    float y = 90.0f;                                  // below the watermark

    const float hx = 12.0f;
    if (!objectives.empty())
    {
        ImGui::GetBackgroundDrawList()->AddRectFilled(
            ImVec2(hx - 5.0f, y - 2.0f), ImVec2(hx + 330.0f, y + lineHeight * (float)(objectives.size() + 1)),
            IM_COL32(0, 0, 0, 75), 3.0f);
        RenderESPText(ImVec2(hx, y), IM_COL32(120, 200, 255, 255), IM_COL32(0, 0, 0, 255),
            "Objectives: " + std::to_string(objectives.size()), false, false);
        y += lineHeight;

        for (const auto& objective : objectives)
        {
            const char* layer = objective.layer == 0 ? "Main" : (objective.layer == 1 ? "Second" : (objective.layer == 2 ? "Third" : "?"));
            std::string line = std::string(layer) + " ";
            if (objective.chained)
                line += "#" + std::to_string(objective.chain) + " ";
            line += objective.typeName;
            if (!objective.text.empty())
                line += "  " + objective.text;
            RenderESPText(ImVec2(hx, y), objective.chained ? IM_COL32(180, 180, 255, 255) : IM_COL32(255, 255, 255, 255),
                IM_COL32(0, 0, 0, 255), line, false, false);
            y += lineHeight;
        }
        y += lineHeight * 0.5f;
    }
    const float x = 12.0f;

    const std::string header = "Objectives: " + std::to_string(targets.size());
    ImGui::GetBackgroundDrawList()->AddRectFilled(
        ImVec2(x - 5.0f, y - 2.0f), ImVec2(x + 260.0f, y + lineHeight * (float)(targets.size() + 1)),
        IM_COL32(0, 0, 0, 75), 3.0f);
    RenderESPText(ImVec2(x, y), IM_COL32(255, 255, 255, 255), IM_COL32(0, 0, 0, 255), header, false, false);
    y += lineHeight;

    for (const auto& target : targets)
    {
        std::string line = target.label;
        line += target.hasNode ? ("  nodes " + std::to_string(target.nodeDistance)) : std::string("  nodes ?");
        line += target.solved ? "  [done]" : "  [open]";

        const ImU32 color = target.solved ? IM_COL32(140, 200, 140, 255) : IM_COL32(255, 220, 120, 255);
        RenderESPText(ImVec2(x, y), color, IM_COL32(0, 0, 0, 255), line, false, false);
        y += lineHeight;
    }
    ImGui::PopFont();
}

void RenderESP()
{
    if (!G::showMenu && originTraceState == OriginTraceState::Armed) {
        originTraceState = OriginTraceState::Capturing;
        il2cppi_log_write("NavHeadAB: capture-start menu-closed");
    }

    if (app::GameStateManager_get_CurrentStateName(NULL) != app::eGameStateName__Enum::InLevel)
        return;

    G::localPlayer = app::PlayerManager_2_GetLocalPlayerAgent(nullptr);
    if (!G::localPlayer)
        return;

    // Re-acquire if null or destroyed - the camera is rebuilt on a checkpoint reload, and a
    // stale non-null pointer would crash the render path.
    if (G::mainCamera == NULL || !app::Object_1_op_Implicit(reinterpret_cast<app::Object_1*>(G::mainCamera), NULL))
    {
        G::mainCamera = app::Camera_get_main(NULL);
        return;
    }

    {
        std::lock_guard<std::mutex> lock(G::matrixMtx);
        G::renderViewMatrix = G::viewMatrix;
        G::renderNavOrigin = G::updateNavOrigin;
    }

    G::screenHeight = app::Screen_get_height(NULL);
    G::screenWidth = app::Screen_get_width(NULL);

    if (ESP::enemyESP.toggleKey.isToggled())
        RenderEnemyESP();
    if (ESP::worldESPToggleKey.isToggled())
        RenderWorldESP();
    if (Aimbot::settings.toggleKey.isToggled())
    {
        RenderAimbotESP();
        Aimbot::RenderHitGhosts();   // Render magic bullet hit ghost effects
        Aimbot::RenderBulletRays();  // Render magic bullet trajectory rays

    }

    RenderNavPath();
    RenderNavAssistant();

    // ESP Diagnostic: one line every 2s listing every world list size. Toggle it in Misc; it is the
    // fastest way to tell "list empty" (registration problem) from "list full but nothing drawn".
    if (G::espDiagnostic)
    {
        static ULONGLONG s_lastLog = 0;
        const ULONGLONG nowTick = GetTickCount64();
        if (nowTick - s_lastLog >= 2000)
        {
            s_lastLog = nowTick;

            size_t nEnemies = 0, nItems = 0, nGenerics = 0, nResPack = 0, nCarry = 0, nKey = 0;
            size_t nArtifact = 0, nTerminal = 0, nHSU = 0, nBulkhead = 0, nGenerator = 0, nGenCore = 0;
            auto snap = Enemy::enemiesReady.load();
            if (snap) nEnemies = snap->size();
            { std::lock_guard<std::mutex> lk(G::worldItemsMtx);        nItems     = ESP::worldItems.size(); }
            { std::lock_guard<std::mutex> lk(G::worldGenericMtx);      nGenerics  = ESP::worldGenerics.size(); }
            { std::lock_guard<std::mutex> lk(G::worldResourcePackMtx); nResPack   = ESP::worldResourcePacks.size(); }
            { std::lock_guard<std::mutex> lk(G::worldCarryMtx);        nCarry     = ESP::worldCarryItems.size(); }
            { std::lock_guard<std::mutex> lk(G::worldKeyMtx);          nKey       = ESP::worldKeys.size(); }
            { std::lock_guard<std::mutex> lk(G::worldArtifMtx);        nArtifact  = ESP::worldArtifacts.size(); }
            { std::lock_guard<std::mutex> lk(G::worldTerminalsMtx);    nTerminal  = ESP::worldTerminals.size(); }
            { std::lock_guard<std::mutex> lk(G::worldHSUMtx);          nHSU       = ESP::worldHSUItems.size(); }
            { std::lock_guard<std::mutex> lk(G::worldBulkheadMtx);     nBulkhead  = ESP::worldBulkheadDCs.size(); }
            { std::lock_guard<std::mutex> lk(G::worldGeneratorMtx);    nGenerator = ESP::worldGeneratorClusters.size();
                                                                        nGenCore   = ESP::worldGenerators.size(); }

            il2cppi_log_write(
                "ESP_DIAG enemies=" + std::to_string(nEnemies) +
                " items="           + std::to_string(nItems) +
                " generics="        + std::to_string(nGenerics) +
                " respack="         + std::to_string(nResPack) +
                " carry="           + std::to_string(nCarry) +
                " key="             + std::to_string(nKey) +
                " artifact="        + std::to_string(nArtifact) +
                " terminal="        + std::to_string(nTerminal) +
                " hsu="             + std::to_string(nHSU) +
                " bulkhead="        + std::to_string(nBulkhead) +
                " generator="       + std::to_string(nGenerator) +
                " genCore="         + std::to_string(nGenCore));
        }
    }
}

void DrawMenu()
{
    if (originTraceState == OriginTraceState::Capturing) {
        originTraceState = OriginTraceState::Finished;
        char msg[128];
        snprintf(msg, sizeof(msg), "NavHeadAB: capture-stop menu-opened frames=%llu", originTraceSampledFrames);
        il2cppi_log_write(msg);
    }

    static int page = 0;
    static const int TAB_COUNT = 5;

    ImGui::Begin("GTFO Hax");
    for (int i = 0; i < TAB_COUNT; i++)
    {
        const char* tabName = GetTab(i);
        if (i == page)
        {
            ImGui::PushStyleColor(ImGuiCol_Button, (ImVec4)ImColor::HSV(7.0f, 0.6f, 0.6f));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, (ImVec4)ImColor::HSV(7.0f, 0.7f, 0.7f));
            ImGui::PushStyleColor(ImGuiCol_ButtonActive, (ImVec4)ImColor::HSV(7.0f, 0.8f, 0.8f));
            ImGui::Button(tabName, ImVec2(ImGui::GetWindowSize().x / TAB_COUNT - 9, 0));
            ImGui::PopStyleColor(3);
        }
        else if (ImGui::Button(tabName, ImVec2(ImGui::GetWindowSize().x / TAB_COUNT - 9, 0)))
            page = i;

        if (i < TAB_COUNT - 1)
            ImGui::SameLine();
    }

    ImGui::Separator();

    switch (page)
    {
    case 0:
        RenderTabPlayer();
        break;
    case 1:
        RenderTabESP();
        break;
    case 2:
        RenderTabAimbot();
        break;
    case 3:
        RenderTabMisc();
        break;
    case 4:
        RenderTabConfig();
        break;
    }

    ImGui::End();
}
