#pragma once
#include "InputUtil.h"
#include "globals.h"
#include <map>
#include <array>

namespace ESP
{
    static std::map<std::string, std::string> espItems = {
        { "Ammo Pack", "Ammo Pack" },
        { "artifact_muted", "Artifact - Muted" },
        { "artifact_bold", "Artifact - Bold" },
        { "artifact_aggressive", "Artifact - Aggressive" },
        { "Bulkhead", "Bulkhead" },
        { "BULKHEAD_KEY", "Bulkhead Key" },
        { "Cargo Crate", "Cargo Crate" },
        { "Cargo Crate High Security", "Cargo Crate HISEC" },
        { "Collection Case", "Collection Case" },
        { "Cryo Hardcase", "Cryogenic Case" },
        { "C-Foam Grenade", "C-Foam Grenade" },
        { "C-Foam Tripmine", "C-Foam Trip Mine" },
        { "DATA_CUBE", "Data Cube" },
        { "DATA SPHERE", "Data Sphere" },
        { "Disinfection Pack", "Disinfection Pack" },
        { "Explosive Trip Mine", "Explosive Trip Mine" },
        { "Fog Repeller", "Fog Repeller" },
        { "Fog Repeller Turbine", "Fog Repeller Turbine" },
        { "GENERATOR", "Power Generator" },
        { "Glow Stick", "Glow Stick" },
        { "GLP Hormone", "GLP Canister" },
        { "Hard drive", "Hard Drive" },
        { "HSU", "HSU" },
        { "I2-LP Syringe", "I2-LP Syringe"},
        { "IIx Syringe", "IIx Syringe"},
        { "IMPRINTED NEONATE HSU", "Imprinted Neonate HSU" },
        { "KEYCARD", "Keycard" },
        { "Lock Melter", "Lock Melter" },
        { "Long Range Flashlight", "Long Range Flashlight" },
        { "MATTER_WAVE_PROJECTOR", "Matter Wave Projector" },
        { "MediPack", "MediPack" },
        { "Micro Drive", "Micro Drive" },
        { "NEONATE_HSU", "Neonate HSU" },
        { "OSIP Hormone", "OSIP Hormone" },
        { "Partial Decoder", "Partial Decoder" },
        { "Personnel ID", "Personnel ID" },
        { "Plant Sample", "Plant Sample" },
        { "Power Cell", "Power Cell" },
        { "Terminal", "Terminal" },
        { "Tool Refill Pack", "Tool Refill Pack" },
    };

    struct WorldESPItem
    {
        bool enabled = false;
        int renderDistance = 250;
        ImVec4 renderColor = ImVec4(1.0f, 1.0f, 1.0f, 1.0f);
        ImVec4 outlineColor = ImVec4(0.0f, 0.0f, 0.0f, 1.0f);
    };

    // True while the wrapped Unity object is still alive (op_Implicit also catches
    // destroyed-but-not-yet-GC'd objects), checked before we dereference it in update().
    template <typename T>
    inline bool IsUnityObjectAlive(T* obj)
    {
        return obj && app::Object_1_op_Implicit(reinterpret_cast<app::Object_1*>(obj), NULL);
    }

    struct WorldPickupItem
    {
        app::LG_PickupItem_Sync* pickupItem;
        app::pPickupItemState state;
        float distance;

        WorldPickupItem(app::LG_PickupItem_Sync* pickupItem, float distance = -1.0f)
        {
            this->pickupItem = pickupItem;
            this->distance = distance;
        }

        void update()
        {
            this->state = app::LG_PickupItem_Sync_GetCurrentState(this->pickupItem, NULL);
            this->distance = app::Vector3_Distance(this->state.placement.position, G::localPlayer->fields.m_goodPosition, NULL);
        }

        bool alive() const
        {
            return IsUnityObjectAlive(pickupItem);
        }

        bool operator>(const WorldPickupItem& rhs) const
        {
            return this->distance > rhs.distance;
        }
    };

    struct WorldArtifactItem
    {
        app::ArtifactPickup_Core* artifactItem;
        app::LG_PickupItem_Sync* pickupItem;
        app::pPickupItemState state;
        float distance;

        WorldArtifactItem(app::ArtifactPickup_Core* artifactItem, float distance = -1.0f)
        {
            this->artifactItem = artifactItem;
            this->distance = distance;
        }

        void update()
        {
            this->pickupItem = reinterpret_cast<app::LG_PickupItem_Sync*>(artifactItem->fields.m_sync);
            this->state = app::LG_PickupItem_Sync_GetCurrentState(this->pickupItem, NULL);
            this->distance = app::Vector3_Distance(this->state.placement.position, G::localPlayer->fields.m_goodPosition, NULL);
        }

        bool alive() const
        {
            return IsUnityObjectAlive(artifactItem) && artifactItem->fields.m_sync;
        }

        bool operator>(const WorldArtifactItem& rhs) const
        {
            return this->distance > rhs.distance;
        }
    };

    struct WorldCarryItem
    {
        app::CarryItemPickup_Core* carryItem;
        app::LG_PickupItem_Sync* pickupItem;
        app::pPickupItemState state;
        float distance;

        WorldCarryItem(app::CarryItemPickup_Core* carryItem, float distance = -1.0f)
        {
            this->carryItem = carryItem;
            this->distance = distance;
        }

        void update()
        {
            this->pickupItem = reinterpret_cast<app::LG_PickupItem_Sync*>(carryItem->fields.m_sync);
            this->state = app::LG_PickupItem_Sync_GetCurrentState(this->pickupItem, NULL);
            this->distance = app::Vector3_Distance(this->state.placement.position, G::localPlayer->fields.m_goodPosition, NULL);
        }

        bool alive() const
        {
            return IsUnityObjectAlive(carryItem) && carryItem->fields.m_sync;
        }

        bool operator>(const WorldCarryItem& rhs) const
        {
            return this->distance > rhs.distance;
        }
    };

    struct WorldKeyItem
    {
        app::KeyItemPickup_Core* keyItem;
        app::LG_PickupItem_Sync* pickupItem;
        app::pPickupItemState state;
        float distance;

        WorldKeyItem(app::KeyItemPickup_Core* keyItem, float distance = -1.0f)
        {
            this->keyItem = keyItem;
            this->distance = distance;
        }
        
        void update()
        {
            this->pickupItem = reinterpret_cast<app::LG_PickupItem_Sync*>(keyItem->fields.m_sync);
            this->state = app::LG_PickupItem_Sync_GetCurrentState(this->pickupItem, NULL);
            this->distance = app::Vector3_Distance(this->state.placement.position, G::localPlayer->fields.m_goodPosition, NULL);
        }

        bool alive() const
        {
            return IsUnityObjectAlive(keyItem) && keyItem->fields.m_sync;
        }

        bool operator>(const WorldKeyItem& rhs) const
        {
            return this->distance > rhs.distance;
        }
    };

    struct WorldGenericItem
    {
        app::GenericSmallPickupItem_Core* genericItem;
        app::LG_PickupItem_Sync* pickupItem;
        app::pPickupItemState state;
        float distance;

        WorldGenericItem(app::GenericSmallPickupItem_Core* genericItem, float distance = -1.0f)
        {
            this->genericItem = genericItem;
            this->distance = distance;
        }
        
        void update()
        {
            this->pickupItem = reinterpret_cast<app::LG_PickupItem_Sync*>(genericItem->fields.m_sync);
            this->state = app::LG_PickupItem_Sync_GetCurrentState(this->pickupItem, NULL);
            this->distance = app::Vector3_Distance(this->state.placement.position, G::localPlayer->fields.m_goodPosition, NULL);
        }

        bool alive() const
        {
            return IsUnityObjectAlive(genericItem) && genericItem->fields.m_sync;
        }

        bool operator>(const WorldGenericItem& rhs) const
        {
            return this->distance > rhs.distance;
        }
    };

    struct WorldResourceItem
    {
        app::ResourcePackPickup* resourceItem;
        app::LG_PickupItem_Sync* pickupItem;
        app::pPickupItemState state;
        float distance;
        
        WorldResourceItem(app::ResourcePackPickup* resourceItem, float distance = -1.0f)
        {
            this->resourceItem = resourceItem;
            this->distance = distance;
        }
        
        void update()
        {
            this->pickupItem = reinterpret_cast<app::LG_PickupItem_Sync*>(resourceItem->fields.m_sync);
            this->state = app::LG_PickupItem_Sync_GetCurrentState(this->pickupItem, NULL);
            this->distance = app::Vector3_Distance(this->state.placement.position, G::localPlayer->fields.m_goodPosition, NULL);
        }

        bool alive() const
        {
            return IsUnityObjectAlive(resourceItem) && resourceItem->fields.m_sync;
        }

        bool operator>(const WorldResourceItem& rhs) const
        {
            return this->distance > rhs.distance;
        }
    };

    struct WorldTerminalItem
    {
        app::LG_ComputerTerminal* terminalItem;
        float distance;

        WorldTerminalItem(app::LG_ComputerTerminal* terminalItem, float distance = -1.0f)
        {
            this->terminalItem = terminalItem;
            this->distance = distance;
        }

        void update()
        {
            this->distance = app::Vector3_Distance(terminalItem->fields.m_position, G::localPlayer->fields.m_goodPosition, NULL);
        }

        bool alive() const
        {
            return IsUnityObjectAlive(terminalItem);
        }

        bool operator>(const WorldTerminalItem& rhs) const
        {
            return this->distance > rhs.distance;
        }
    };

    struct WorldHSUItem
    {
        app::LG_HSU* hsuItem;
        app::LG_GenericTerminalItem* terminalItem;
        app::Vector3 position;
        float distance;

        WorldHSUItem(app::LG_HSU* hsuItem)
        {
            this->hsuItem = hsuItem;
        }

        void update()
        {
            this->terminalItem = reinterpret_cast<app::LG_GenericTerminalItem*>(hsuItem->fields.m_terminalItem);
            this->position = app::LG_GenericTerminalItem_get_LocatorBeaconPosition(this->terminalItem, NULL);
            this->distance = app::Vector3_Distance(this->position, G::localPlayer->fields.m_goodPosition, NULL);
        }

        bool alive() const
        {
            return IsUnityObjectAlive(hsuItem) && hsuItem->fields.m_terminalItem;
        }

        bool operator>(const WorldHSUItem& rhs) const
        {
            return this->distance > rhs.distance;
        }
    };

    struct WorldBulkheadDC
    {
        app::LG_BulkheadDoorController_Core* bulkheadDC;
        app::LG_GenericTerminalItem* terminalItem;
        app::Vector3 position;
        float distance;

        WorldBulkheadDC(app::LG_BulkheadDoorController_Core* bulkheadDC)
        {
            this->bulkheadDC = bulkheadDC;
        }

        void update()
        {
            this->terminalItem = reinterpret_cast<app::LG_GenericTerminalItem*>(bulkheadDC->fields.m_terminalItem);
            this->position = app::LG_GenericTerminalItem_get_LocatorBeaconPosition(this->terminalItem, NULL);
            this->distance = app::Vector3_Distance(this->position, G::localPlayer->fields.m_goodPosition, NULL);
        }

        bool alive() const
        {
            return IsUnityObjectAlive(bulkheadDC) && bulkheadDC->fields.m_terminalItem;
        }

        bool operator>(const WorldBulkheadDC& rhs) const
        {
            return this->distance > rhs.distance;
        }
    };

    // Power generator cluster (the "power up the generators" objective). LG_PowerGenerator_Core has
    // no exported Setup function in the current dump, so hook the cluster instead and read
    // fields.m_generators live at draw time. Re-reading the array every frame survives checkpoint
    // reloads with no cache to invalidate, and a destroyed cluster just fails alive().
    struct WorldGeneratorClusterRef
    {
        app::LG_PowerGeneratorCluster* cluster;

        WorldGeneratorClusterRef(app::LG_PowerGeneratorCluster* cluster)
        {
            this->cluster = cluster;
        }

        bool alive() const
        {
            return IsUnityObjectAlive(cluster);
        }
    };

    struct AgentESPSection
    {
        std::string type;
        bool show = true;
        
        bool showBoxes = true;
        ImVec4 boxesColor = ImVec4(1.0f, 1.0f, 1.0f, 1.0f);
        ImVec4 boxesOutlineColor = ImVec4(0.0f, 0.0f, 0.0f, 1.0f);

        bool showHealthBar = true;
        int healthBarThickness = 3;
        bool healthBarText = true;
        bool healthBarTextFull = true;
        ImVec4 healthBarTextColor = ImVec4(1.0f, 1.0f, 1.0f, 1.0f);
        ImVec4 healthBarTextOutlineColor = ImVec4(0.0f, 0.0f, 0.0f, 1.0f);
        
        bool showInfo = true;
        bool showName = true;
        bool showType = true;
        bool showHealth = true;
        bool showDistance = true;
        ImVec4 textColor = ImVec4(1.0f, 1.0f, 1.0f, 1.0f);
        ImVec4 textOutlineColor = ImVec4(0.0f, 0.0f, 0.0f, 1.0f);
        
        int renderDistance = 250;

        bool showSkeleton = true;
        ImVec4 skeletonColor = ImVec4(1.0f, 1.0f, 1.0f, 1.0f);
        int skeletonRenderDistance = 250;
        float skeletonThickness = 1.0f;

        AgentESPSection(std::string type)
        {
            this->type = type;
        }
    };

    struct AgentESP
    {
        KeyBindToggle toggleKey;
        AgentESPSection visibleSec = AgentESPSection("Visible");
        AgentESPSection nonVisibleSec = AgentESPSection("NonVisible");
    };

    extern std::map<std::string, std::string> espItemsReverse;

    // ItemDataBlock._PublicName is localized, so a non-English client reports e.g. "爆炸绊雷" and the
    // English keys above never match. Maps an observed localized public name to its canonical code.
    // Entries come from real client logs (ERROR: <name> does not exist in espItemsMap), not guesses.
    extern std::map<std::string, std::string> espItemsAliases;
    extern std::map<std::string, WorldESPItem*> espItemsMap;

    extern KeyBindToggle worldESPToggleKey;
    extern AgentESP enemyESP;

    extern std::vector<WorldPickupItem> worldItems;
    extern std::vector<WorldArtifactItem> worldArtifacts;
    extern std::vector<WorldCarryItem> worldCarryItems;
    extern std::vector<WorldKeyItem> worldKeys;
    extern std::vector<WorldGenericItem> worldGenerics;
    extern std::vector<WorldResourceItem> worldResourcePacks;
    extern std::vector<WorldHSUItem> worldHSUItems;

    extern std::vector<WorldBulkheadDC> worldBulkheadDCs;
    extern std::vector<WorldTerminalItem> worldTerminals;
    // A level's generator objective can spawn either a cluster (with m_generators) or standalone
    // LG_PowerGenerator_Core objects. Registered separately so both shapes show up.
    struct WorldGeneratorCoreRef
    {
        app::LG_PowerGenerator_Core* core;

        WorldGeneratorCoreRef(app::LG_PowerGenerator_Core* core)
        {
            this->core = core;
        }

        bool alive() const
        {
            return IsUnityObjectAlive(core);
        }
    };

    extern std::vector<WorldGeneratorClusterRef> worldGeneratorClusters;
    extern std::vector<WorldGeneratorCoreRef> worldGenerators;

    // A far world label captured while a world renderer runs, drawn later as a stacked grid.
    struct WorldStackItem
    {
        std::string text;    // rendered line, e.g. "MediPack [18m]"
        std::string group;   // merge key, e.g. the item code or "Generator"
        float distance;
        ImVec2 screenPos;    // where it would have been drawn unstacked
        ImU32 color;
        ImU32 outline;
    };
    extern std::vector<WorldStackItem> worldStackItems;

    // Rectangles already occupied on screen this frame (near labels are drawn first and have the
    // highest priority, so far labels must be placed around them).
    struct WorldPlacedRect
    {
        float x0, y0, x1, y1;
    };
    extern std::vector<WorldPlacedRect> worldPlacedRects;

    // One warden objective item with its graph distance from the player.
    struct NavTarget
    {
        std::string label;
        app::Vector3 position;
        int32_t nodeDistance;
        bool solved;
        bool hasNode;
        bool held;          // somebody (me or a teammate) is carrying it right now
        bool isCell;        // Physical CELL identity, independent of main objective membership.
        bool mainObjective = true;
        bool generatorTarget = false;
        int layer = 0;
        int chain = 0;
        uintptr_t identity = 0;
        app::AIG_CourseNode* node = nullptr;
    };
    extern std::vector<NavTarget> navTargets;
    extern int navSelectedLayer;
    extern bool fineNavigationEnabled;
    extern std::string fineNavigationStatus;
    extern uintptr_t navManualTarget;
    extern std::vector<NavTarget> navTargetHistory;

    // Rebuilds navTargets from the tracked objective items. Must run on the game thread.
    void UpdateNavAssistant();

    // Round-robin rescan of the object types that appear after injection (cells, generators, terminals).
    void UpdateWorldScan();
    // Called from the game-state hook; records generation versus late injection.
    void ObserveWorldGeneration(app::eGameStateName__Enum state);

    // Objective list read straight from WardenObjectiveManager (static Current), grouped by layer so
    // parallel and side objectives are visible instead of guessed.
    struct ObjectiveInfo
    {
        int layer;
        int chain;
        int type;
        bool chained;
        std::string typeName;
        std::string text;
    };
    extern std::vector<ObjectiveInfo> objectiveInfos;

    // Changed whenever the active objective set changes: the world scan uses it to re-scan right away,
    // because cells and generator clusters appear when their objective or zone activates.
    extern std::string espObjectiveSignature;
    extern std::mutex objMtx;

    // Reads the manager's active + chained objective dictionaries. Game thread only.
    void UpdateObjectives();
    const char* ObjectiveTypeName(int type);

    // Shortest node route from the player to the chosen objective target, as world-space points.
    extern std::vector<app::Vector3> navPathPoints;
    extern std::string navPathLabel;
    extern float navPathLength;
    extern unsigned long long navGeometrySequence;
    extern app::Vector3 navGeometryOrigin;
    extern size_t navGeometryPointCount;
    extern int navPathDoors;
    extern int navPathLockedDoors;

    // Secondary route: a door on the main route needs a generator powered, so the prep route points at
    // the cell to fetch (or at that generator once a cell is already carried).
    extern std::vector<app::Vector3> navPrepPathPoints;
    extern std::string navPrepPathLabel;
    extern float navPrepPathLength;
    // Published independently of the main orange PREP route; guarded by G::navMtx.
    struct BranchRouteDisplay
    {
        std::vector<app::Vector3> points;
        std::string label;
        float length = 0.0f;
        std::vector<app::Vector3> prepPoints;
        std::string prepLabel;
        float prepLength = 0.0f;
        bool objective = false;
    };
    extern std::array<BranchRouteDisplay, 2> branchRoutes;
    extern std::array<uintptr_t, 2> branchManualTargets;
    extern bool navParallelBranches;
    extern int navBranchLayer;
    extern std::vector<app::Vector3> bulkheadPathPoints;
    extern std::string bulkheadPathLabel;
    extern float bulkheadPathLength;

    // Rebuilds navPathPoints. Game thread only; throttled internally.
    void UpdateNavPath();

    // One-shot self check of the course graph: node/portal counts, positions, and whether a path from
    // the player to the exit can actually be walked. Log only - no rendering.
    void DumpNavGraph();

    // Position of a standalone generator: its locator beacon when the terminal item is bound,
    // otherwise the transform of its graphics component.
    bool GetGeneratorCorePosition(app::LG_PowerGenerator_Core* core, app::Vector3& out);

    // Resolve a generator's world position: its bound locator beacon when the terminal item is up,
    // otherwise the cluster's placement transform for that slot.
    bool GetGeneratorPosition(app::LG_PowerGeneratorCluster* cluster, app::LG_PowerGenerator_Core* generator, int index, app::Vector3& out);

    void Init();
    void UpdateInput();

    // Enumerate objects that already exist in the level and rebuild every world list. Required when
    // the DLL is injected while a level is already running: the *_Setup hooks only fire at spawn, so
    // nothing gets registered and the ESP stays empty until the next level load.
    // Must run on the game thread (post it through G::callbacks).
    void Rescan();
}
