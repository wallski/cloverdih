#include "menu.h"
#include "style.h"
#include "widgets.h"
#include "overlay.h"
#include "blur.h"
#include "../game/state.h"
#include "../mono/wrappers.h"

#include "imgui.h"
#include "imgui_internal.h"

#include <windows.h>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <cctype>
#include <string>

namespace Menu {

    enum Page {
        PAGE_DASHBOARD,
        PAGE_COINS,
        PAGE_STORE,
        PAGE_DEBT,
        PAGE_RUN,
        PAGE_SYMBOLS,
        PAGE_POWERUPS,
        PAGE_LUCK,
        PAGE_RNG,
        PAGE_UNLOCKS,
        PAGE_STATS,
        PAGE_EXPLORER,
        PAGE_SETTINGS,
        PAGE_COUNT
    };

    struct NavSection {
        const char* name;
        int first;
        int last;
    };

    static const char* kPageTitles[] = {
        "Dashboard",
        "Coins", "Store", "Debt",
        "Run", "Symbols", "Powerups",
        "Luck", "RNG",
        "Unlocks", "Stats",
        "Explorer",
        "Settings"
    };

    static const NavSection kSections[] = {
        { "OVERVIEW", PAGE_DASHBOARD, PAGE_DASHBOARD },
        { "ECONOMY",  PAGE_COINS,     PAGE_DEBT },
        { "SLOTS",    PAGE_RUN,       PAGE_POWERUPS },
        { "LUCK",     PAGE_LUCK,      PAGE_RNG },
        { "PROGRESS", PAGE_UNLOCKS,   PAGE_STATS },
        { "SYSTEM",   PAGE_EXPLORER,  PAGE_SETTINGS },
    };

    static int g_page = PAGE_DASHBOARD;
    static int g_openSection = 0;
    static float g_sectionAnim[IM_ARRAYSIZE(kSections)] = {};
    static bool g_navInit = false;
    static ImGuiWindow* g_rootWindow = nullptr;

    static double g_moneyAmount = 100000.0;
    static char g_search[64] = "";
    static int g_explorerTarget = 0;
    static float g_accent[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
    static bool g_accentInit = false;

    static int SectionOfPage(int page) {
        for (int s = 0; s < IM_ARRAYSIZE(kSections); ++s) {
            if (page >= kSections[s].first && page <= kSections[s].last) return s;
        }
        return -1;
    }

    static MonoObject* GD() { return Game::GameplayData(); }
    static MonoObject* GM() { return Game::GameplayMaster(); }
    static MonoObject* GG() { return Game::GameDataInstance(); }

    static const Game::ObjectView& VD() { return *Game::ViewGameplayData(); }
    static const Game::ObjectView& VM() { return *Game::ViewGameplayMaster(); }
    static const Game::ObjectView& VG() { return *Game::ViewGameData(); }

    static bool NumRowOn(MonoObject* obj, const Game::ObjectView& view, const char* label,
        const char* field, double min, double max, const char* fmt) {
        if (!obj) return false;
        double value = 0.0;
        if (!Game::ReadNumber(obj, view, field, value)) return false;
        if (Widgets::InputDoubleRow(label, &value, min, max, fmt)) {
            Game::WriteNumber(obj, view, field, value);
            return true;
        }
        return false;
    }

    static bool FloatRowOn(MonoObject* obj, const Game::ObjectView& view, const char* label,
        const char* field, float min, float max, const char* fmt) {
        if (!obj) return false;
        double raw = 0.0;
        if (!Game::ReadNumber(obj, view, field, raw)) return false;
        float value = static_cast<float>(raw);
        if (Widgets::SliderFloat(label, &value, min, max, fmt)) {
            Game::WriteNumber(obj, view, field, value);
            return true;
        }
        return false;
    }

    static bool BoolRowOn(MonoObject* obj, const Game::ObjectView& view, const char* label, const char* field) {
        if (!obj) return false;
        const Game::FieldNode* node = Game::Find(view, field);
        if (!node || node->kind != Game::Kind::Bool) return false;
        bool value = false;
        if (!Game::ReadBool(obj, *node, value)) return false;
        if (Widgets::Toggle(label, &value)) {
            Game::WriteBool(obj, *node, value);
            return true;
        }
        return false;
    }

    static bool NumRow(const char* label, const char* field, double min, double max) {
        return NumRowOn(GD(), VD(), label, field, min, max, "%.0f");
    }

    static bool FloatRow(const char* label, const char* field, float min, float max, const char* fmt = "%.2f") {
        return FloatRowOn(GD(), VD(), label, field, min, max, fmt);
    }

    static bool MasterNumRow(const char* label, const char* field, double min, double max) {
        return NumRowOn(GM(), VM(), label, field, min, max, "%.0f");
    }

    static bool GameNumRow(const char* label, const char* field, double min, double max) {
        return NumRowOn(GG(), VG(), label, field, min, max, "%.0f");
    }

    static bool GameBoolRow(const char* label, const char* field) {
        return BoolRowOn(GG(), VG(), label, field);
    }

    static void StatNum(const char* label, MonoObject* obj, const Game::ObjectView& view,
        const char* field, bool accent = false, const char* fmt = "%.0f") {
        double value = 0.0;
        char buffer[64];
        if (Game::ReadNumber(obj, view, field, value)) {
            snprintf(buffer, sizeof(buffer), fmt, value);
            Widgets::StatRow(label, buffer, accent);
        }
        else {
            Widgets::StatRow(label, "n/a", false);
        }
    }

    static bool WideButton(const char* label) {
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, Style::RoundingControl);
        bool clicked = ImGui::Button(label, ImVec2(ImGui::GetContentRegionAvail().x, 30.0f));
        ImGui::PopStyleVar();
        return clicked;
    }

    static void TwoButtons(const char* left, const char* right, bool& leftClicked, bool& rightClicked) {
        const float avail = ImGui::GetContentRegionAvail().x;
        const float width = (avail - 8.0f) * 0.5f;
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, Style::RoundingControl);
        leftClicked = ImGui::Button(left, ImVec2(width, 30.0f));
        ImGui::SameLine(0.0f, 8.0f);
        rightClicked = ImGui::Button(right, ImVec2(width, 30.0f));
        ImGui::PopStyleVar();
    }

    static bool g_gridOpen = false;

    static void BeginGrid() {
        ImGui::PushStyleVar(ImGuiStyleVar_CellPadding, ImVec2(5.0f, 0.0f));
        g_gridOpen = ImGui::BeginTable("##cards", 2, ImGuiTableFlags_SizingStretchSame);
        if (g_gridOpen) {
            ImGui::TableNextColumn();
        }
    }

    static void NextCell() {
        if (g_gridOpen) {
            ImGui::TableNextColumn();
        }
    }

    static void EndGrid() {
        if (g_gridOpen) {
            ImGui::EndTable();
            g_gridOpen = false;
        }
        ImGui::PopStyleVar();
    }

    static void MaxUnlockSteps() {
        MonoObject* obj = GG();
        if (!obj) return;
        const Game::ObjectView& view = VG();
        for (const Game::FieldNode& field : view.fields) {
            const char* name = field.name.c_str();
            if (strncmp(name, "unlockSteps_", 12) != 0) continue;
            std::string maxName = "UNLSTEPS_MAX_";
            maxName += (name + 12);
            double maxValue = 0.0;
            if (!Game::ReadNumber(obj, view, maxName.c_str(), maxValue)) continue;
            Game::WriteNumber(obj, view, name, maxValue);
        }
    }

    static void ZeroUnlockSteps() {
        MonoObject* obj = GG();
        if (!obj) return;
        const Game::ObjectView& view = VG();
        for (const Game::FieldNode& field : view.fields) {
            const char* name = field.name.c_str();
            if (strncmp(name, "unlockSteps_", 12) != 0) continue;
            Game::WriteNumber(obj, view, name, 0.0);
        }
    }

    static void FillSpins() {
        MonoObject* obj = GD();
        if (!obj) return;
        double maxSpins = 0.0;
        if (Game::ReadNumber(obj, VD(), "maxSpins", maxSpins) && maxSpins > 0.0) {
            Game::WriteNumber(obj, VD(), "spinsLeft", maxSpins);
        }
    }

    static void MaxLuck() {
        MonoObject* obj = GD();
        if (!obj) return;
        Game::WriteNumber(obj, VD(), "powerupLuck", 100.0);
        Game::WriteNumber(obj, VD(), "activationLuck", 100.0);
        Game::WriteNumber(obj, VD(), "storeLuck", 100.0);
    }

    static void DrawDashboard() {
        MonoObject* obj = GD();
        Widgets::SectionHeader("LIVE STATE");

        BeginGrid();

        Widgets::BeginCard("CURRENT RUN", 6);
        StatNum("Coins", obj, VD(), "coins", true);
        StatNum("Clover tickets", obj, VD(), "cloverTickets");
        StatNum("Spins left", obj, VD(), "spinsLeft");
        StatNum("Debt index", obj, VD(), "debtIndex");
        StatNum("Interest rate", obj, VD(), "interestRate", false, "%.3f");
        Widgets::StatRow("Link", obj ? "connected" : "waiting", obj != nullptr);
        Widgets::EndCard();
        NextCell();

        Widgets::BeginCard("QUICK MONEY", 2);
        Widgets::InputDoubleRow("Amount", &g_moneyAmount, 0.0, 1.0e15, "%.0f");
        bool setClicked = false;
        bool addClicked = false;
        TwoButtons("Set", "Add", setClicked, addClicked);
        if (setClicked) Game::SetCoins(g_moneyAmount);
        if (addClicked) {
            double current = 0.0;
            if (Game::GetCoins(current)) Game::SetCoins(current + g_moneyAmount);
        }
        Widgets::EndCard();
        NextCell();

        Widgets::BeginCard("QUICK ACTIONS", 3);
        if (WideButton("Max all unlock steps")) MaxUnlockSteps();
        if (WideButton("Fill spins to max")) FillSpins();
        if (WideButton("Max all luck")) MaxLuck();
        Widgets::EndCard();

        EndGrid();
    }

    static void DrawCoins() {
        MonoObject* obj = GD();
        Widgets::SectionHeader("WALLET");

        BeginGrid();

        Widgets::BeginCard("BALANCES", 4);
        NumRow("Coins", "coins", -1.0e18, 1.0e18);
        NumRow("Deposited", "depositedCoins", -1.0e18, 1.0e18);
        NumRow("Interest earned", "interestEarned", -1.0e18, 1.0e18);
        NumRow("Round earned", "roundEarnedCoins", -1.0e18, 1.0e18);
        Widgets::EndCard();
        NextCell();

        Widgets::BeginCard("TICKETS", 4);
        NumRow("Clover tickets", "cloverTickets", -1.0e18, 1.0e18);
        NumRow("Bonus little bet", "cloverTickets_BonusFor_LittleBet", -1.0e18, 1.0e18);
        NumRow("Bonus big bet", "cloverTickets_BonusFor_BigBet", -1.0e18, 1.0e18);
        NumRow("Bonus rounds left", "cloverTickets_BonusFor_RoundsLeft", -1.0e18, 1.0e18);
        Widgets::EndCard();
        NextCell();

        Widgets::BeginCard("INTEREST", 1);
        FloatRow("Interest rate", "interestRate", 0.0f, 10.0f, "%.3f");
        Widgets::EndCard();

        EndGrid();
    }

    static void DrawStore() {
        Widgets::SectionHeader("STORE");

        BeginGrid();

        Widgets::BeginCard("PRICING", 3);
        NumRow("Temporary discount", "temporaryDiscount", -1.0e18, 1.0e18);
        NumRow("Free restocks", "_storeFreeRestocks", -1.0e18, 1.0e18);
        NumRow("Restock extra cost", "_storeRestockExtraCost", -1.0e18, 1.0e18);
        Widgets::EndCard();
        NextCell();

        Widgets::BeginCard("STOCK ROLL", 2);
        FloatRow("Store luck", "storeLuck", 0.0f, 100.0f, "%.2f");
        NumRow("Last random index", "storeLastRandomIndex", -100000.0, 100000.0);
        Widgets::EndCard();

        EndGrid();
    }

    static void DrawDebt() {
        Widgets::SectionHeader("DEBT");

        BeginGrid();

        Widgets::BeginCard("DEBT INDEX", 4);
        NumRow("Debt index", "debtIndex", -1.0e18, 1.0e18);
        NumRow("Out of range mult", "debtOutOfRangeMult", -1.0e18, 1.0e18);
        NumRow("Round of deadline", "roundOfDeadline", -100000.0, 100000.0);
        NumRow("Rounds really played", "roundsReallyPlayed", -100000.0, 100000.0);
        Widgets::EndCard();
        NextCell();

        Widgets::BeginCard("DEADLINE TRAIL", 3);
        NumRow("Deadline trail", "roundDeadlineTrail", -100000.0, 100000.0);
        BoolRowOn(GD(), VD(), "Door key defined", "doorKeyDeadlineDefined");
        NumRow("Reward box debt", "rewardBoxDebtIndex", -1.0e18, 1.0e18);
        Widgets::EndCard();

        EndGrid();
    }

    static void DrawRun() {
        Widgets::SectionHeader("RUN");

        BeginGrid();

        Widgets::BeginCard("SPINS", 5);
        NumRow("Spins left", "spinsLeft", -100000.0, 100000.0);
        NumRow("Extra spins", "extraSpins", -100000.0, 100000.0);
        NumRow("Max spins", "maxSpins", -100000.0, 100000.0);
        NumRow("Spins done in run", "spinsDoneInARun", -100000.0, 100000.0);
        NumRow("Spins without reward", "spinsWithoutReward", -100000.0, 100000.0);
        Widgets::EndCard();
        NextCell();

        Widgets::BeginCard("BET", 3);
        BoolRowOn(GD(), VD(), "Last bet small", "lastBetIsSmall");
        NumRow("Small bets picked", "_smallBetsPickedCounter", -1.0e18, 1.0e18);
        NumRow("Big bets picked", "_bigBetsPickedCounter", -1.0e18, 1.0e18);
        Widgets::EndCard();
        NextCell();

        Widgets::BeginCard("QUICK", 2);
        if (WideButton("Fill spins to max")) FillSpins();
        if (WideButton("Clear spins without reward")) Game::WriteNumber(GD(), VD(), "spinsWithoutReward", 0.0);
        Widgets::EndCard();

        EndGrid();
    }

    static void DrawSymbols() {
        Widgets::SectionHeader("SYMBOLS");

        BeginGrid();

        Widgets::BeginCard("MULTIPLIERS", 3);
        NumRow("All symbols mult", "allSymbolsMultiplier", -1.0e18, 1.0e18);
        NumRow("All patterns mult", "allPatternsMultiplier", -1.0e18, 1.0e18);
        NumRow("Coin extra value", "SYMBOL_COINS_EXTRA_VALUE_DEFAULT", -100000.0, 100000.0);
        Widgets::EndCard();
        NextCell();

        Widgets::BeginCard("SIX SIX SIX", 5);
        FloatRow("666 chance", "_666Chance", 0.0f, 1.0f, "%.4f");
        FloatRow("666 max absolute", "_666ChanceMaxAbsolute", 0.0f, 1.0f, "%.4f");
        NumRow("Booked spin", "_666BookedSpin", -100000.0, 100000.0);
        NumRow("Suppressed spins", "_666SuppressedSpinsLeft", -100000.0, 100000.0);
        BoolRowOn(GD(), VD(), "Last round had 666", "_lastRoundHadA666");
        Widgets::EndCard();

        EndGrid();
    }

    static void DrawPowerups() {
        Widgets::SectionHeader("POWERUPS");

        BeginGrid();

        Widgets::BeginCard("POWERUPS", 3);
        FloatRow("Coins multiplier", "powerupCoinsMultiplier", 0.0f, 1000.0f, "%.2f");
        NumRow("Max equippable", "maxEquippablePowerups", -100000.0, 100000.0);
        FloatRow("Luck default", "POWERUP_LUCK_DEFAULT", 0.0f, 100.0f, "%.2f");
        Widgets::EndCard();
        NextCell();

        Widgets::BeginCard("JIMBO AND PHONE", 5);
        NumRow("Jimbo rounds left", "jimboRoundsLeft", -100000.0, 100000.0);
        NumRow("Phone abilities", "_phoneAbilitiesNumber", -100000.0, 100000.0);
        NumRow("Phone reroll cost", "_phoneRerollCost", -1.0e18, 1.0e18);
        NumRow("Phone pick mult", "_phonePickMultiplier", -100000.0, 100000.0);
        NumRow("Red button mult", "_redButtonActivationsMultiplier", -100000.0, 100000.0);
        Widgets::EndCard();

        EndGrid();
    }

    static void DrawLuck() {
        Widgets::SectionHeader("LUCK");

        BeginGrid();

        Widgets::BeginCard("LUCK", 3);
        FloatRow("Powerup luck", "powerupLuck", 0.0f, 100.0f, "%.2f");
        FloatRow("Activation luck", "activationLuck", 0.0f, 100.0f, "%.2f");
        FloatRow("Store luck", "storeLuck", 0.0f, 100.0f, "%.2f");
        Widgets::EndCard();
        NextCell();

        Widgets::BeginCard("TUNING", 5);
        FloatRow("Base luck min", "BASE_LUCK_MIN", 0.0f, 100.0f, "%.3f");
        FloatRow("Luck decrease per spin", "BASE_LUCK_DECREASE_PER_SPIN", 0.0f, 10.0f, "%.4f");
        NumRow("Extra luck max", "EXTRA_LUCK_MAX_ENTRIES", -100000.0, 100000.0);
        NumRow("Initial luck offset", "_slotInitialLuckRndOffset", -100000.0, 100000.0);
        NumRow("Occasional luck spin", "_slotOccasionalLuckSpinN", -100000.0, 100000.0);
        Widgets::EndCard();
        NextCell();

        Widgets::BeginCard("QUICK", 1);
        if (WideButton("Max all luck")) MaxLuck();
        Widgets::EndCard();

        EndGrid();
    }

    static void DrawRng() {
        Widgets::SectionHeader("RANDOM");

        BeginGrid();

        Widgets::BeginCard("SEED", 2);
        NumRow("Seed", "seed", -2147483648.0, 2147483647.0);
        if (WideButton("Randomize seed")) {
            int value = static_cast<int>(ImGui::GetTime() * 100000.0) ^ GetTickCount();
            Game::WriteNumber(GD(), VD(), "seed", static_cast<double>(value));
        }
        Widgets::EndCard();
        NextCell();

        Widgets::BeginCard("STREAMS", 1);
        Widgets::TextMuted("Fourteen named System.Random streams live on GameplayData (rngRunMod, rng666, rngSlotMachineLuck, ...).");
        Widgets::EndCard();

        EndGrid();
    }

    static void DrawUnlocks() {
        Widgets::SectionHeader("PROGRESS");

        BeginGrid();

        Widgets::BeginCard("PROFILE", 7);
        GameNumRow("Runs done", "runsDone", -100000.0, 100000.0);
        GameNumRow("Deaths done", "deathsDone", -100000.0, 100000.0);
        GameBoolRow("Drawers unlocked", "drawersUnlocked");
        GameBoolRow("Demo voucher", "demoVoucherUnlocked");
        GameBoolRow("All powerups", "allPowerupsUnlockedChacheResult");
        GameBoolRow("All cards unlocked", "_allCardsUnlocked");
        GameBoolRow("All cards holographic", "_allCardsHolographic");
        Widgets::EndCard();
        NextCell();

        Widgets::BeginCard("UNLOCK STEPS", 2);
        if (WideButton("Max every unlock step")) MaxUnlockSteps();
        if (WideButton("Zero every unlock step")) ZeroUnlockSteps();
        Widgets::EndCard();

        EndGrid();
    }

    static void DrawStats() {
        Widgets::SectionHeader("STATISTICS");

        BeginGrid();

        Widgets::BeginCard("RUN STATS", 8);
        StatNum("Play time seconds", GD(), VD(), "stats_PlayTime_Seconds");
        StatNum("Deadlines completed", GD(), VD(), "stats_DeadlinesCompleted");
        StatNum("Coins earned", GD(), VD(), "stats_CoinsEarned", true);
        StatNum("Tickets earned", GD(), VD(), "stats_TicketsEarned");
        StatNum("Restocks bought", GD(), VD(), "stats_RestocksBoughtN");
        StatNum("Restocks performed", GD(), VD(), "stats_RestocksPerformed");
        StatNum("Charms bought", GD(), VD(), "stats_CharmsBought");
        StatNum("666 seen", GD(), VD(), "sixSixSixSeen");
        Widgets::EndCard();
        NextCell();

        Widgets::BeginCard("SESSION", 4);
        StatNum("Spins since start", GM(), VM(), "spinsDoneSinceStartup");
        StatNum("Deaths since start", GM(), VM(), "deathsNumSinceStartup");
        StatNum("Data opened times", GG(), VG(), "dataOpenedTimes");
        StatNum("Good endings", GG(), VG(), "goodEndingCounter");
        Widgets::EndCard();

        EndGrid();
    }

    static bool ContainsNoCase(const std::string& haystack, const char* needle) {
        if (!needle || !needle[0]) return true;
        std::string hay = haystack;
        std::string filter = needle;
        for (char& c : hay) c = static_cast<char>(tolower(static_cast<unsigned char>(c)));
        for (char& c : filter) c = static_cast<char>(tolower(static_cast<unsigned char>(c)));
        return hay.find(filter) != std::string::npos;
    }

    static void DrawExplorerNode(MonoObject* obj, const Game::FieldNode& node, int depth) {
        ImGui::PushID(&node);

        if (node.kind == Game::Kind::Value && !node.children.empty() && !node.isBigInteger) {
            ImGui::SetNextItemOpen(depth < 1);
            bool open = ImGui::TreeNodeEx("##group", ImGuiTreeNodeFlags_SpanAvailWidth,
                "%s  %s", node.name.c_str(), node.typeName.c_str());
            if (open) {
                for (const Game::FieldNode& child : node.children) {
                    DrawExplorerNode(obj, child, depth + 1);
                }
                ImGui::TreePop();
            }
            ImGui::PopID();
            return;
        }

        if (node.kind == Game::Kind::Object || node.kind == Game::Kind::Array) {
            ImGui::TextDisabled("%s  %s", node.name.c_str(), node.typeName.c_str());
            ImGui::PopID();
            return;
        }

        if (node.kind == Game::Kind::String) {
            ImGui::Text("%s  (string)", node.name.c_str());
            ImGui::PopID();
            return;
        }

        if (node.isBigInteger) {
            double value = 0.0;
            Game::BigIntGet(obj, node, value);
            if (Widgets::InputDoubleRow(node.name.c_str(), &value, -1.0e18, 1.0e18, "%.0f")) {
                Game::BigIntSet(obj, node, static_cast<long long>(value));
            }
            ImGui::PopID();
            return;
        }

        if (node.kind == Game::Kind::Bool) {
            bool value = false;
            if (Game::ReadBool(obj, node, value)) {
                if (Widgets::Toggle(node.name.c_str(), &value)) {
                    Game::WriteBool(obj, node, value);
                }
            }
            ImGui::PopID();
            return;
        }

        double value = 0.0;
        if (!Game::ReadNodeValue(obj, node, value)) {
            ImGui::PopID();
            return;
        }

        const char* fmt = (node.kind == Game::Kind::Float || node.kind == Game::Kind::Double) ? "%.4f" : "%.0f";
        if (Widgets::InputDoubleRow(node.name.c_str(), &value, -1.0e18, 1.0e18, fmt)) {
            Game::WriteNodeValue(obj, node, value);
        }
        ImGui::PopID();
    }

    static void DrawExplorer() {
        Widgets::SectionHeader("FIELD EXPLORER");

        const char* targets[] = { "GameplayData", "GameplayMaster", "GameData" };
        Widgets::Combo("Target", &g_explorerTarget, targets, IM_ARRAYSIZE(targets));
        ImGui::InputTextWithHint("##search", "Filter fields", g_search, sizeof(g_search));

        MonoObject* obj = g_explorerTarget == 0 ? GD() : (g_explorerTarget == 1 ? GM() : GG());
        const Game::ObjectView& view = g_explorerTarget == 0 ? VD() : (g_explorerTarget == 1 ? VM() : VG());

        ImGui::Dummy(ImVec2(0, 4));

        if (!obj) {
            Widgets::TextMuted("Target is not available right now.");
            return;
        }

        ImGui::BeginChild("##explorer_scroll", ImVec2(0, 0), false);
        for (const Game::FieldNode& field : view.fields) {
            if (!ContainsNoCase(field.name, g_search)) continue;
            DrawExplorerNode(obj, field, 0);
        }
        ImGui::EndChild();
    }

    static void DrawSettings() {
        Widgets::SectionHeader("MENU");

        if (!g_accentInit) {
            g_accent[0] = Style::Accent.x;
            g_accent[1] = Style::Accent.y;
            g_accent[2] = Style::Accent.z;
            g_accent[3] = 1.0f;
            g_accentInit = true;
        }

        BeginGrid();

        Widgets::BeginCard("INTERFACE", 3);
        int menuKey = Overlay::MenuKey();
        if (Widgets::Keybind("Menu key", &menuKey)) Overlay::SetMenuKey(menuKey);
        int unloadKey = Overlay::UnloadKey();
        if (Widgets::Keybind("Unload key", &unloadKey)) Overlay::SetUnloadKey(unloadKey);
        if (Widgets::ColorPicker("Accent", g_accent)) {
            Style::SetAccent(g_accent[0], g_accent[1], g_accent[2]);
        }
        Widgets::EndCard();
        NextCell();

        Widgets::BeginCard("ABOUT", 1);
        Widgets::TextMuted("cloverdih internal - CloverPit singleplayer trainer");
        Widgets::EndCard();

        EndGrid();
    }

    static void DrawWindowShadow(ImVec2 pos, ImVec2 size) {
        ImDrawList* d = ImGui::GetBackgroundDrawList();
        for (int i = 18; i >= 1; i--) {
            const float pad = static_cast<float>(i);
            const float t = 1.0f - static_cast<float>(i) / 19.0f;
            const float alpha = 0.02f * t;
            d->AddRectFilled(
                ImVec2(pos.x - pad, pos.y - pad + 4.0f),
                ImVec2(pos.x + size.x + pad, pos.y + size.y + pad + 4.0f),
                ImGui::GetColorU32(ImVec4(0.0f, 0.0f, 0.0f, alpha)),
                Style::Rounding + pad);
        }
    }

    static void DrawContentHeader(const char* title) {
        ImGui::PushID("##content_header");

        const ImVec2 pos = ImGui::GetCursorScreenPos();
        const float avail = ImGui::GetContentRegionAvail().x;
        const float headerH = 36.0f;

        ImGui::InvisibleButton("##drag", ImVec2(avail, headerH));
        if (ImGui::IsItemActive() && ImGui::IsMouseDragging(ImGuiMouseButton_Left) && g_rootWindow) {
            const ImVec2 delta = ImGui::GetIO().MouseDelta;
            ImGui::SetWindowPos(g_rootWindow,
                ImVec2(g_rootWindow->Pos.x + delta.x, g_rootWindow->Pos.y + delta.y));
        }

        ImDrawList* d = ImGui::GetWindowDrawList();

        ImGui::PushFont(Style::Title());
        const ImVec2 titleSize = ImGui::CalcTextSize(title);
        d->AddText(ImVec2(pos.x + 2.0f, pos.y + headerH * 0.5f - titleSize.y * 0.5f),
            ImGui::GetColorU32(Style::Text), title);
        ImGui::PopFont();

        const char* status = Game::Ready() && GD() ? "LINKED" : "WAITING FOR GAME";
        const ImVec2 statusSize = ImGui::CalcTextSize(status);
        d->AddText(ImVec2(pos.x + avail - statusSize.x - 2.0f, pos.y + headerH * 0.5f - statusSize.y * 0.5f),
            ImGui::GetColorU32(Game::Ready() && GD() ? Style::Accent : Style::TextDim), status);

        d->AddLine(ImVec2(pos.x, pos.y + headerH),
            ImVec2(pos.x + avail, pos.y + headerH),
            ImGui::GetColorU32(Style::Separator), 1.0f);

        ImGui::SetCursorScreenPos(ImVec2(pos.x, pos.y + headerH + 6.0f));
        ImGui::PopID();
    }

    static void DrawPageContent(int page) {
        switch (page) {
        case PAGE_DASHBOARD: DrawDashboard(); break;
        case PAGE_COINS:     DrawCoins();     break;
        case PAGE_STORE:     DrawStore();     break;
        case PAGE_DEBT:      DrawDebt();      break;
        case PAGE_RUN:       DrawRun();       break;
        case PAGE_SYMBOLS:   DrawSymbols();   break;
        case PAGE_POWERUPS:  DrawPowerups();  break;
        case PAGE_LUCK:      DrawLuck();      break;
        case PAGE_RNG:       DrawRng();       break;
        case PAGE_UNLOCKS:   DrawUnlocks();   break;
        case PAGE_STATS:     DrawStats();     break;
        case PAGE_EXPLORER:  DrawExplorer();  break;
        case PAGE_SETTINGS:  DrawSettings();  break;
        default: break;
        }
    }

    void Draw(float alpha) {
        ImGui::PushStyleVar(ImGuiStyleVar_Alpha, alpha);

        ImGuiIO& io = ImGui::GetIO();
        ImGui::SetNextWindowPos(
            ImVec2(io.DisplaySize.x * 0.5f, io.DisplaySize.y * 0.5f),
            ImGuiCond_FirstUseEver, ImVec2(0.5f, 0.5f));
        ImGui::SetNextWindowSize(
            ImVec2(Style::WindowWidth, Style::WindowHeight),
            ImGuiCond_FirstUseEver);
        ImGui::SetNextWindowSizeConstraints(ImVec2(1000.0f, 560.0f), ImVec2(4000.0f, 4000.0f));

        ImGuiWindowFlags flags =
            ImGuiWindowFlags_NoTitleBar |
            ImGuiWindowFlags_NoCollapse |
            ImGuiWindowFlags_NoScrollbar |
            ImGuiWindowFlags_NoScrollWithMouse |
            ImGuiWindowFlags_NoBringToFrontOnFocus |
            ImGuiWindowFlags_NoSavedSettings;

        ImGui::Begin("##cloverdih_root", nullptr, flags);
        g_rootWindow = ImGui::GetCurrentWindow();

        const ImVec2 winPos = ImGui::GetWindowPos();
        const ImVec2 winSize = ImGui::GetWindowSize();
        DrawWindowShadow(winPos, winSize);

        ImDrawList* rootDraw = ImGui::GetWindowDrawList();
        const ImVec2 winEnd(winPos.x + winSize.x, winPos.y + winSize.y);

        ID3D11ShaderResourceView* blurSrv = Blur::SRV();
        if (Blur::Ready() && blurSrv && io.DisplaySize.x > 1.0f && io.DisplaySize.y > 1.0f)
        {
            const ImVec2 uv0(winPos.x / io.DisplaySize.x, winPos.y / io.DisplaySize.y);
            const ImVec2 uv1(winEnd.x / io.DisplaySize.x, winEnd.y / io.DisplaySize.y);
            const int alphaByte = static_cast<int>(alpha * 255.0f + 0.5f);
            rootDraw->AddImageRounded(reinterpret_cast<ImTextureID>(blurSrv), winPos, winEnd,
                uv0, uv1, IM_COL32(255, 255, 255, alphaByte), Style::Rounding);
        }

        rootDraw->AddRectFilled(winPos, winEnd,
            ImGui::GetColorU32(Style::WindowTint), Style::Rounding);
        rootDraw->AddRectFilled(winPos,
            ImVec2(winPos.x + Style::SidebarWidth, winEnd.y),
            ImGui::GetColorU32(Style::SidebarTint),
            Style::Rounding, ImDrawFlags_RoundCornersLeft);
        rootDraw->AddRectFilled(
            ImVec2(winPos.x + Style::SidebarWidth, winPos.y), winEnd,
            ImGui::GetColorU32(Style::Panel),
            Style::Rounding, ImDrawFlags_RoundCornersRight);

        rootDraw->AddRect(
            ImVec2(winPos.x + 0.5f, winPos.y + 0.5f),
            ImVec2(winEnd.x - 0.5f, winEnd.y - 0.5f),
            ImGui::GetColorU32(Style::Border),
            Style::Rounding, 0, 1.0f);
        rootDraw->AddLine(
            ImVec2(winPos.x + Style::Rounding, winPos.y + 0.5f),
            ImVec2(winEnd.x - Style::Rounding, winPos.y + 0.5f),
            ImGui::GetColorU32(ImVec4(1.0f, 1.0f, 1.0f, 0.22f)), 1.0f);

        ImGui::BeginChild("##sidebar", ImVec2(Style::SidebarWidth - Style::Padding * 2.0f, 0), false);
        {
            const float sidePad = 16.0f;
            ImDrawList* sd = ImGui::GetWindowDrawList();
            const float sideW = ImGui::GetContentRegionAvail().x;
            const ImVec4 accent = Style::Accent;

            ImGui::Dummy(ImVec2(0, 14));

            const ImVec2 logoStart = ImGui::GetCursorScreenPos();
            ImGui::Dummy(ImVec2(0, 30));

            const float logoX = logoStart.x + sidePad + 6.0f;
            const float logoY = logoStart.y + 16.0f;

            sd->AddQuadFilled(
                ImVec2(logoX, logoY - 6.0f),
                ImVec2(logoX + 6.0f, logoY),
                ImVec2(logoX, logoY + 6.0f),
                ImVec2(logoX - 6.0f, logoY),
                ImGui::GetColorU32(accent));

            sd->AddText(Style::Title(), 19.0f,
                ImVec2(logoX + 15.0f, logoY - 9.5f),
                ImGui::GetColorU32(Style::Text), "CLOVERPIT");

            if (!g_navInit) {
                g_openSection = SectionOfPage(g_page);
                g_navInit = true;
            }

            const float kNavDur = 0.13f;
            const float navDt = ImGui::GetIO().DeltaTime;

            for (int s = 0; s < IM_ARRAYSIZE(kSections); ++s) {
                const NavSection& section = kSections[s];
                const int childCount = section.last - section.first + 1;
                const bool single = (childCount == 1);
                const bool open = (g_openSection == s);
                const bool activeSection = (g_page >= section.first && g_page <= section.last);

                const float target = (single || open) ? 1.0f : 0.0f;
                float& anim = g_sectionAnim[s];
                const float step = navDt / kNavDur;
                if (target > anim)      anim = ImMin(target, anim + step);
                else if (target < anim) anim = ImMax(target, anim - step);

                const float ease = anim;

                ImGui::Dummy(ImVec2(0, 8));

                if (Widgets::SidebarMain(section.name, activeSection, !single, ease)) {
                    if (single) {
                        g_page = section.first;
                        g_openSection = -1;
                    }
                    else if (open) {
                        g_openSection = -1;
                    }
                    else {
                        g_openSection = s;
                        if (!activeSection) g_page = section.first;
                    }
                }

                if (!single) {
                    for (int p = section.first; p <= section.last; ++p) {
                        Widgets::SidebarItem(kPageTitles[p], "", &g_page, p, ease);
                    }
                }
            }

            const float footerH = 70.0f;
            const float footerY = ImGui::GetWindowHeight() - footerH;
            const float footerGap = footerY - ImGui::GetCursorPosY();
            if (footerGap > 0.0f) {
                ImGui::Dummy(ImVec2(0, footerGap));
            }

            const ImVec2 footerPos = ImGui::GetCursorScreenPos();
            sd->AddLine(
                ImVec2(footerPos.x + sidePad, footerPos.y),
                ImVec2(footerPos.x + sideW - sidePad, footerPos.y),
                ImGui::GetColorU32(Style::Separator), 1.0f);

            const float dotR = 5.0f;
            const ImVec2 dotCenter(footerPos.x + sidePad + 6.0f, footerPos.y + 24.0f);
            const bool linked = Game::Ready() && GD() != nullptr;
            sd->AddCircleFilled(dotCenter, dotR,
                ImGui::GetColorU32(linked ? Style::Accent : Style::TextDim));

            sd->AddText(Style::Regular(), 11.0f,
                ImVec2(footerPos.x + sidePad, footerPos.y + 38.0f),
                ImGui::GetColorU32(Style::TextDim),
                linked ? "Game linked" : "Waiting for game");
            sd->AddText(Style::Regular(), 11.0f,
                ImVec2(footerPos.x + sidePad, footerPos.y + 52.0f),
                ImGui::GetColorU32(Style::TextDim), "Insert to toggle");

            ImGui::Dummy(ImVec2(0, footerH - 6.0f));
        }
        ImGui::EndChild();

        ImGui::SameLine(Style::SidebarWidth + Style::Padding);

        ImGui::BeginChild("##content", ImVec2(0, 0), false, ImGuiWindowFlags_NoScrollWithMouse);
        {
            Widgets::SmoothScroll();
            ImGui::Dummy(ImVec2(0, 4));
            DrawContentHeader(kPageTitles[g_page]);
            DrawPageContent(g_page);
        }
        ImGui::EndChild();

        ImGui::End();
        ImGui::PopStyleVar();
    }
}