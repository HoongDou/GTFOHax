#include "esp.h"
#include "fine-nav.h"
#include "helpers.h"
#include <cstring>
#include <unordered_map>
#include <functional>
#include <algorithm>
#include <queue>
#include <unordered_set>
#include <cfloat>
#include <chrono>
#include <array>
#include <limits>

namespace ESP
{
    enum class DoorRouteState { Passable, Prerequisite, Scan, Unknown, Blocked };
    enum class RouteSearchResult { Found, NoPath, Unknown };
    static DoorRouteState ClassifyPortal(void* portal);
    static app::LG_HSUActivator_Core* HSUPrerequisiteForPortal(void* portal);
    static bool HasPrepAction(DoorRouteState state) { return state == DoorRouteState::Prerequisite || state == DoorRouteState::Scan; }
    static std::string PortalAlarmInfo(void* portal);
    static bool prepHasCoarseSegments = false;
    static bool AppendWalkPath(app::Vector3 from,app::Vector3 to,std::vector<app::Vector3>& points,bool allowPartial);
    static bool RefineWalkPolyline(std::vector<app::Vector3>& points, bool preserveCourseRoute = false);
    static app::AIG_CourseNode* PlayerCourseNode();   // defined with the field helpers below
    static int32_t ListSizeOf(void* list);
    static float   PortalExtraCost(void* portal);
    static std::string HolderOf(void* item);
    static void*   ListItemOf(void* list, int32_t index);
    static bool  FieldBoolOf(void* object, const char* fieldName);
    static int32_t FieldIntOf(void* object, const char* fieldName);
    static app::LG_PowerGenerator_Core* NeededGeneratorForPortal(void* portal);
    static void ReadDoorLockRequirement(void* portal, uint32_t& keyId, uint32_t& bulkheadKeyId, bool& puzzle,
                                      app::LG_BulkheadDoorController_Core** bulkheadOut);
    enum class KeyLocation { NotObserved, OnGround, Carried };
    static KeyLocation FindWorldKeyById(uint32_t dataBlockId, app::Vector3& outPos, std::string& outLabel, app::AIG_CourseNode** outNode = nullptr, const char* familyHint = nullptr);
    static int DoorStatusOf(void* portal, bool& breakable);
    static bool DoorStatusIsPassable(int status);
    static bool IsLockedBulkheadPortal(void* portal);
    static bool GeneratorNeedsPower(app::LG_PowerGenerator_Core* generator);
    static bool BuildPrepPath(app::eDimensionIndex__Enum dimension, app::AIG_CourseNode* fromNode,
                              const app::Vector3& targetPos, std::vector<app::Vector3>& outPoints, float& outLength,
                              app::AIG_CourseNode* knownTarget = nullptr, float* outCost = nullptr);
    static int navSearches = 0;
    static float Distance3(const app::Vector3& a, const app::Vector3& b);
    static void* FieldPtrOf(void* object, const char* fieldName);
    static void ForEachDictEntry(void* dictionary, const std::function<void(uint8_t*)>& callback);

    std::map<std::string, std::string> espItemsReverse;

    std::map<std::string, std::string> espItemsAliases = {
        { "爆炸绊雷",    "Explosive Trip Mine" },   // Explosive Trip Mine
        { "发光棒",        "Glow Stick" },            // Glow Stick
        { "熔锁器",        "Lock Melter" },           // Lock Melter
        { "远程手电筒", "Long Range Flashlight" }, // Long Range Flashlight
        { "结沫榴弹",    "C-Foam Grenade" },        // C-Foam Grenade
        { "驱雾器",        "Fog Repeller" },          // Fog Repeller
        { "IIx注射器",      "IIx Syringe" },           // IIx Syringe
        { "I2-LP注射器",    "I2-LP Syringe" },         // I2-LP Syringe
    };

    std::map<std::string, WorldESPItem*> espItemsMap;

    KeyBindToggle worldESPToggleKey;

    AgentESP enemyESP;

    std::vector<WorldPickupItem> worldItems;
    std::vector<WorldArtifactItem> worldArtifacts;
    std::vector<WorldCarryItem> worldCarryItems;
    std::vector<WorldKeyItem> worldKeys;
    std::vector<WorldGenericItem> worldGenerics;
    std::vector<WorldResourceItem> worldResourcePacks;
    std::vector<WorldHSUItem> worldHSUItems;

    std::vector<WorldBulkheadDC> worldBulkheadDCs;
    std::vector<WorldTerminalItem> worldTerminals;
    std::vector<WorldGeneratorClusterRef> worldGeneratorClusters;
    std::vector<WorldGeneratorCoreRef> worldGenerators;
    std::vector<WorldStackItem> worldStackItems;
    std::vector<WorldPlacedRect> worldPlacedRects;
    std::vector<NavTarget> navTargets;
    int navSelectedLayer = 0;
    bool fineNavigationEnabled = false;
    std::string fineNavigationStatus = "Disabled";
    uintptr_t navManualTarget = 0;
    std::vector<NavTarget> navTargetHistory;
    static app::eDimensionIndex__Enum navTargetDimension = static_cast<app::eDimensionIndex__Enum>(0);

    bool GetGeneratorPosition(app::LG_PowerGeneratorCluster* cluster, app::LG_PowerGenerator_Core* generator, int index, app::Vector3& out)
    {
        if (generator && generator->fields.m_terminalItem)
        {
            auto terminalItem = reinterpret_cast<app::LG_GenericTerminalItem*>(generator->fields.m_terminalItem);
            if (IsUnityObjectAlive(terminalItem))
            {
                out = app::LG_GenericTerminalItem_get_LocatorBeaconPosition(terminalItem, NULL);
                if (out.x != 0.0f || out.y != 0.0f || out.z != 0.0f)
                    return true;
            }
        }

        if (cluster && cluster->fields.m_generatorAligns && index >= 0
            && index < static_cast<int>(cluster->fields.m_generatorAligns->max_length))
        {
            auto align = cluster->fields.m_generatorAligns->vector[index];
            if (IsUnityObjectAlive(align))
            {
                out = app::Transform_get_position(align, NULL);
                return out.x != 0.0f || out.y != 0.0f || out.z != 0.0f;
            }
        }

        return false;
    }

    // Direct GameAssembly.dll exports. GTFOHax resolves the il2cpp API through hardcoded RVAs from
    // the dump; those RVAs happen to still match this build, but taking the pointers from the module
    // itself removes the assumption entirely and makes a mismatch visible instead of silent.
    struct DirectIl2Cpp
    {
        decltype(il2cpp_domain_get)                     domain_get = nullptr;
        decltype(il2cpp_domain_get_assemblies)          domain_get_assemblies = nullptr;
        decltype(il2cpp_assembly_get_image)             assembly_get_image = nullptr;
        decltype(il2cpp_class_from_name)                class_from_name = nullptr;
        decltype(il2cpp_class_get_type)                 class_get_type = nullptr;
        decltype(il2cpp_type_get_object)                type_get_object = nullptr;
        decltype(il2cpp_image_get_name)                 image_get_name = nullptr;
        size_t  (*image_get_class_count)(const Il2CppImage*) = nullptr;
        Il2CppClass* (*image_get_class)(const Il2CppImage*, size_t) = nullptr;
        const char* (*class_get_name)(Il2CppClass*) = nullptr;
        const char* (*class_get_namespace)(Il2CppClass*) = nullptr;
        bool ok = false;
    };

    static DirectIl2Cpp& GetDirectIl2Cpp(std::string& log)
    {
        static DirectIl2Cpp api;
        static bool resolved = false;
        if (resolved)
            return api;
        resolved = true;

        HMODULE module = GetModuleHandleW(L"GameAssembly.dll");
        if (!module)
        {
            log += "[no-gameassembly]";
            return api;
        }

        api.domain_get            = reinterpret_cast<decltype(api.domain_get)>((void*)GetProcAddress(module, "il2cpp_domain_get"));
        api.domain_get_assemblies = reinterpret_cast<decltype(api.domain_get_assemblies)>((void*)GetProcAddress(module, "il2cpp_domain_get_assemblies"));
        api.assembly_get_image    = reinterpret_cast<decltype(api.assembly_get_image)>((void*)GetProcAddress(module, "il2cpp_assembly_get_image"));
        api.class_from_name       = reinterpret_cast<decltype(api.class_from_name)>((void*)GetProcAddress(module, "il2cpp_class_from_name"));
        api.class_get_type        = reinterpret_cast<decltype(api.class_get_type)>((void*)GetProcAddress(module, "il2cpp_class_get_type"));
        api.type_get_object       = reinterpret_cast<decltype(api.type_get_object)>((void*)GetProcAddress(module, "il2cpp_type_get_object"));
        api.image_get_name        = reinterpret_cast<decltype(api.image_get_name)>((void*)GetProcAddress(module, "il2cpp_image_get_name"));
        api.image_get_class_count = reinterpret_cast<decltype(api.image_get_class_count)>((void*)GetProcAddress(module, "il2cpp_image_get_class_count"));
        api.image_get_class       = reinterpret_cast<decltype(api.image_get_class)>((void*)GetProcAddress(module, "il2cpp_image_get_class"));
        api.class_get_name        = reinterpret_cast<decltype(api.class_get_name)>((void*)GetProcAddress(module, "il2cpp_class_get_name"));
        api.class_get_namespace   = reinterpret_cast<decltype(api.class_get_namespace)>((void*)GetProcAddress(module, "il2cpp_class_get_namespace"));

        api.ok = api.domain_get && api.domain_get_assemblies && api.assembly_get_image
            && api.class_from_name && api.class_get_type && api.type_get_object && api.image_get_name;
        log += api.ok ? "[direct-api=ok]" : "[direct-api=INCOMPLETE]";
        return api;
    }

    // One-shot probe: are the images real, and can any class be resolved at all?
    static void ProbeIl2Cpp(std::string& log)
    {
        static bool done = false;
        if (done)
            return;
        done = true;

        auto& api = GetDirectIl2Cpp(log);
        if (!api.ok)
            return;

        auto domain = api.domain_get();
        size_t count = 0;
        const Il2CppAssembly** assemblies = domain ? api.domain_get_assemblies(domain, &count) : nullptr;
        log += " [asm=" + std::to_string(count) + "]";
        if (!assemblies)
            return;

        int named = 0, nullImages = 0, objectHit = 0;
        for (size_t i = 0; i < count; i++)
        {
            auto image = api.assembly_get_image(assemblies[i]);
            if (!image)
            {
                nullImages++;
                continue;
            }
            if (named < 6)
            {
                const char* imageName = api.image_get_name(image);
                log += " [" + std::string(imageName ? imageName : "?") + "]";
                named++;
            }
            if (!objectHit && api.class_from_name(image, "System", "Object"))
                objectHit = 1;
        }
        log += " nullImages=" + std::to_string(nullImages) + " objectHit=" + std::to_string(objectHit);
    }

    static const char* kGameNamespaces[] = {
        "", "GameData", "LevelGeneration", "Globals", "Gear", "ItemSetup",
        "Enemies", "Player", "AIGraph", "SNetwork", "Localization", "AssetShards", "UnityEngine.AI"
    };

    static Il2CppClass* FindGameClass(const char* name, std::string& log)
    {
        auto& api = GetDirectIl2Cpp(log);
        if (!api.ok)
            return nullptr;

        auto domain = api.domain_get();
        if (!domain)
            return nullptr;

        size_t assemblyCount = 0;
        const Il2CppAssembly** assemblies = api.domain_get_assemblies(domain, &assemblyCount);
        if (!assemblies)
            return nullptr;

        for (size_t i = 0; i < assemblyCount; i++)
        {
            auto image = api.assembly_get_image(assemblies[i]);
            if (!image)
                continue;

            for (const char* ns : kGameNamespaces)
            {
                auto klass = api.class_from_name(image, ns, name);
                if (!klass)
                    continue;
                const char* imageName = api.image_get_name(image);
                log += std::string("[") + name + "@" + (imageName ? imageName : "?") + "/" + (*ns ? ns : "empty") + "]";
                return klass;
            }
        }

        // The dump this build was generated from is older than the installed game, so a hardcoded
        // name/namespace pair can simply not exist any more. Fall back to walking every class in
        // every image and matching on the simple name - that needs no namespace at all.
        if (!api.image_get_class_count || !api.image_get_class || !api.class_get_name)
        {
            log += " [no-enum-api]";
            return nullptr;
        }

        size_t scanned = 0;
        for (size_t i = 0; i < assemblyCount; i++)
        {
            auto image = api.assembly_get_image(assemblies[i]);
            if (!image)
                continue;
            const size_t classCount = api.image_get_class_count(image);
            for (size_t k = 0; k < classCount; k++)
            {
                auto klass = api.image_get_class(image, k);
                if (!klass)
                    continue;
                scanned++;
                const char* klassName = api.class_get_name(klass);
                if (!klassName || std::strcmp(klassName, name) != 0)
                    continue;
                const char* imageName = api.image_get_name(image);
                const char* ns = api.class_get_namespace ? api.class_get_namespace(klass) : "";
                log += std::string("[scan ") + name + "@" + (imageName ? imageName : "?")
                    + "/" + (ns && *ns ? ns : "empty") + " after " + std::to_string(scanned) + "]";
                return klass;
            }
        }

        log += std::string(" [scan-miss ") + name + " classes=" + std::to_string(scanned) + "]";
        return nullptr;
    }

    static app::Type* FindType(const char* className, std::string& log)
    {
        // FindGameClass falls back to a full image scan whenever the namespace guess misses, and the log
        // showed that "[asm=103] ..." enumeration on every single scan. A class identity never changes
        // for the lifetime of the process, so cache the resolved Type and pay that cost once.
        static std::unordered_map<std::string, app::Type*> s_cache;
        const auto cached = s_cache.find(className);
        if (cached != s_cache.end())
            return cached->second;

        auto& api = GetDirectIl2Cpp(log);
        auto klass = FindGameClass(className, log);
        if (!klass || !api.ok)
            return nullptr;
        auto type = api.class_get_type(klass);
        if (!type)
            return nullptr;

        auto object = reinterpret_cast<app::Type*>(api.type_get_object(type));
        s_cache.emplace(className, object);
        return object;
    }

    template <typename TCore, typename TItem, typename TMake>
    static void RescanList(const char* className, std::mutex& mtx, std::vector<TItem>& out, TMake makeItem, std::string& log)
    {
        auto type = FindType(className, log);
        if (!type)
        {
            log += std::string(" ") + className + "=NOTYPE";
            return;
        }

        auto objects = app::Object_1_FindObjectsOfType(type, NULL);
        if (!objects)
        {
            log += std::string(" ") + className + "=NOARRAY";
            return;
        }

        const int found = static_cast<int>(objects->max_length);
        log += std::string(" ") + className + "=" + std::to_string(found);

        // A successful empty scan is authoritative; discard objects from the previous map.

        std::lock_guard<std::mutex> lock(mtx);
        out.clear();
        for (uint32_t i = 0; i < objects->max_length; i++)
        {
            auto core = reinterpret_cast<TCore*>(objects->vector[i]);
            if (core)
                out.push_back(makeItem(core));
        }
    }

    bool GetGeneratorCorePosition(app::LG_PowerGenerator_Core* core, app::Vector3& out)
    {
        if (!core)
            return false;

        if (core->fields.m_terminalItem)
        {
            auto terminalItem = reinterpret_cast<app::LG_GenericTerminalItem*>(core->fields.m_terminalItem);
            if (IsUnityObjectAlive(terminalItem))
            {
                out = app::LG_GenericTerminalItem_get_LocatorBeaconPosition(terminalItem, NULL);
                if (out.x != 0.0f || out.y != 0.0f || out.z != 0.0f)
                    return true;
            }
        }

        auto graphics = core->fields.m_graphics;
        if (IsUnityObjectAlive(graphics))
        {
            auto transform = app::Component_1_get_transform(reinterpret_cast<app::Component_1*>(graphics), NULL);
            if (IsUnityObjectAlive(transform))
            {
                out = app::Transform_get_position(transform, NULL);
                return out.x != 0.0f || out.y != 0.0f || out.z != 0.0f;
            }
        }

        return false;
    }

    // A class can resolve and still have zero instances because the game renamed it. Listing every
    // class whose simple name contains the keyword puts the real name in the log instead of a guess.
    static void LogClassesMatching(const char* keyword, std::string& log, int limit)
    {
        auto& api = GetDirectIl2Cpp(log);
        auto domain = api.ok ? api.domain_get() : nullptr;
        if (!domain)
            return;

        size_t assemblyCount = 0;
        const Il2CppAssembly** assemblies = api.domain_get_assemblies(domain, &assemblyCount);
        if (!assemblies)
            return;

        int logged = 0;
        for (size_t i = 0; i < assemblyCount && logged < limit; i++)
        {
            auto image = api.assembly_get_image(assemblies[i]);
            if (!image)
                continue;
            const size_t classCount = api.image_get_class_count(image);
            for (size_t k = 0; k < classCount && logged < limit; k++)
            {
                auto klass = api.image_get_class(image, k);
                if (!klass)
                    continue;
                const char* klassName = api.class_get_name(klass);
                if (!klassName || !std::strstr(klassName, keyword))
                    continue;
                const char* ns = api.class_get_namespace ? api.class_get_namespace(klass) : "";
                log += std::string(" {") + klassName + "/" + (ns && *ns ? ns : "empty") + "}";
                logged++;
            }
        }
        if (logged == 0)
            log += std::string(" {no-class-with-") + keyword + "}";
    }

    // Build targets from active objective registrations; share one distance traversal per refresh.
    void UpdateNavAssistant()
    {
        if (!G::navAssistantEnabled || !G::localPlayer)
            return;

        static ULONGLONG lastPoll = 0;
        static void* lastPlayer = nullptr;
        static auto lastDimension = G::localPlayer->fields._.m_dimensionIndex;
        const bool contextChanged = lastPlayer != G::localPlayer
            || lastDimension != G::localPlayer->fields._.m_dimensionIndex;
        lastPlayer = G::localPlayer;
        lastDimension = G::localPlayer->fields._.m_dimensionIndex;
        const ULONGLONG pollNow = GetTickCount64();
        const ULONGLONG pollInterval = 100; // State polling is independent of path recomputation.
        if (!contextChanged && pollNow - lastPoll < pollInterval)
            return;
        lastPoll = pollNow;
        const auto dimension = G::localPlayer->fields._.m_dimensionIndex;
        app::AIG_CourseNode* playerNode = PlayerCourseNode();
        const bool playerNodeOk = playerNode != nullptr;

        // World discovery is owned by UpdateWorldScan after factory readiness.
        // Empty optional object types are not a reason to scan the whole scene.
        std::string managerLog;
        auto managerClass = FindGameClass("WardenObjectiveManager", managerLog);
        auto managerStatics = managerClass
            ? reinterpret_cast<app::WardenObjectiveManager__StaticFields*>(managerClass->static_fields) : nullptr;
        auto manager = managerStatics ? managerStatics->Current : nullptr;
        std::unordered_set<void*> requiredItems;
        std::unordered_map<void*, std::pair<int, int>> objectiveOwners;
        auto collect = [&](void* dictionary, bool collection) {
            ForEachDictEntry(dictionary, [&](uint8_t* entry) {
                const auto layer = static_cast<app::LG_LayerType__Enum>(entry[8]);
                const int chain = *reinterpret_cast<int32_t*>(entry + 12);
                if (chain != app::WardenObjectiveManager_GetCurrentChainIndex(layer, NULL))
                    return;
                void* value = *reinterpret_cast<void**>(entry + 16);
                if (!collection)
                { requiredItems.insert(value); objectiveOwners[value] = { static_cast<int>(layer), chain }; }
                else
                    for (int i = 0; i < ListSizeOf(value); ++i)
                    {
                        auto item = ListItemOf(value, i);
                        requiredItems.insert(item); objectiveOwners[item] = { static_cast<int>(layer), chain };
                    }
            });
        };
        if (manager)
        {
            collect(manager->fields.m_wardenObjectiveItem, false);
            collect(manager->fields.m_objectiveItemCollection, true);
        }

        // PowerCellDistribution(7) and CentralGeneratorCluster(9) are the "carry cells into the
        // generator" objectives. During those, cells stop being the thing you walk to as soon as
        // somebody picks one up - from then on the generator is the destination.
        bool powerCellObjective = false;
        bool powerCellIsMainObjective = false;
        if (manager)
        {
            ForEachDictEntry(manager->fields.m_activeWardenObjectives, [&](uint8_t* entry) {
                void* block = *reinterpret_cast<void**>(entry + 16);
                if (!block)
                    return;
                const int type = FieldIntOf(block, "<Type>k__BackingField");
                if (type != 7 && type != 9)
                    return;
                powerCellObjective = true;
                // Only the selected active objective layer owns cyan CELL delivery.
                if (*reinterpret_cast<uint8_t*>(entry + 8) == navSelectedLayer)
                    powerCellIsMainObjective = true;
            });
        }

        // Traverse once per refresh, rather than search separately for every target.
        std::unordered_map<app::AIG_CourseNode*, int> hops;
        std::queue<app::AIG_CourseNode*> pending;
        if (playerNode) { hops[playerNode] = 0; pending.push(playerNode); }
        while (!pending.empty() && hops.size() <= 4096)
        {
            auto node = pending.front(); pending.pop();
            auto portals = FieldPtrOf(node, "m_portals");
            for (int i = 0; i < ListSizeOf(portals); ++i)
            {
                auto portal = ListItemOf(portals, i);
                auto a = reinterpret_cast<app::AIG_CourseNode*>(FieldPtrOf(portal, "m_nodeA"));
                auto b = reinterpret_cast<app::AIG_CourseNode*>(FieldPtrOf(portal, "m_nodeB"));
                auto other = a == node ? b : (b == node ? a : nullptr);
                if (other && hops.emplace(other, hops[node] + 1).second)
                    pending.push(other);
            }
        }
        std::vector<NavTarget> targets;

        auto addTarget = [&](const char* kind, const std::string& key, int32_t serial,
                             const app::Vector3& position, bool solved, bool held = false, bool isCell = false,
                             bool mainObjective = true, uintptr_t identity = 0, bool generatorTarget = false) {
            NavTarget target{};
            target.label = kind;
            if (!key.empty())
                target.label += " " + key;
            if (serial > 0)
                target.label += " #" + std::to_string(serial);
            target.position = position;
            target.solved = solved;
            target.held = held;
            target.isCell = isCell;
            target.mainObjective = mainObjective;
            target.identity = identity;
            const auto owner = objectiveOwners.find(reinterpret_cast<void*>(identity));
            if (owner != objectiveOwners.end())
            { target.layer = owner->second.first; target.chain = owner->second.second; }
            target.generatorTarget = generatorTarget;
            if (isCell && mainObjective && owner == objectiveOwners.end()) target.layer = navSelectedLayer;
            target.hasNode = false;
            target.nodeDistance = -1;

            if (playerNodeOk)
            {
                app::AIG_CourseNode* node = identity
                    ? reinterpret_cast<app::AIG_CourseNode*>(FieldPtrOf(reinterpret_cast<void*>(identity), "<SpawnNode>k__BackingField")) : nullptr;
                if (!node && identity) node = reinterpret_cast<app::AIG_CourseNode*>(FieldPtrOf(reinterpret_cast<void*>(identity), "m_courseNode"));
                for (float sample : { 2.0f, 4.0f })
                {
                    if (node) break;
                    if (app::AIG_CourseNode_TryGetCourseNode(dimension, position, sample, &node, NULL) && node)
                        break;
                    node = nullptr;
                }
                if (node)
                {
                    target.node = node;
                    const auto it = hops.find(node);
                    target.hasNode = true;
                    if (it != hops.end()) target.nodeDistance = it->second;
                }
            }
            if (generatorTarget && owner == objectiveOwners.end())
            {
                auto core = reinterpret_cast<app::LG_PowerGenerator_Core*>(identity);
                target.layer = static_cast<int>(app::LG_PowerGenerator_Core_get_OriginLayer(core, NULL));
                target.chain = app::LG_PowerGenerator_Core_get_WardenObjectiveChainIndex(core, NULL);
            }
            targets.push_back(std::move(target));
        };

        {
            std::lock_guard<std::mutex> lock(G::worldHSUMtx);
            for (auto& item : worldHSUItems)
            {
                if (!item.alive() || !item.hsuItem || requiredItems.count(item.hsuItem) == 0)
                    continue;
                addTarget("HSU",
                    il2cppi_to_string(item.hsuItem->fields.m_itemKey) + HolderOf(item.hsuItem),
                    item.hsuItem->fields.m_serialNumber, item.position,
                    FieldBoolOf(item.hsuItem, "_ObjectiveItemSolved_k__BackingField"), false, false, true,
                    reinterpret_cast<uintptr_t>(item.hsuItem));
            }
        }

        {
            std::lock_guard<std::mutex> lock(G::worldCarryMtx);
            for (auto& item : worldCarryItems)
            {
                if (!item.alive() || !item.carryItem)
                    continue;

                item.update();
                const std::string itemKey = il2cppi_to_string(item.carryItem->fields.m_itemKey);
                const bool isCell = itemKey.find("CELL") != std::string::npos;
                const bool registered = requiredItems.count(item.carryItem) != 0;
                const bool mainObjective = !isCell || powerCellIsMainObjective;
                if (!registered && !isCell)
                    continue;
                const bool held = app::CarryItemPickup_Core_get_PickedUpByPlayer(item.carryItem, NULL) != nullptr
                    || static_cast<int>(item.state.status) == 1;
                // A picked-up objective may already report solved; a linked CELL is consumed, a held one is not.
                const bool solved = isCell
                    ? app::CarryItemPickup_Core_get_IsLinkedToMachine(item.carryItem, NULL)
                    : app::CarryItemPickup_Core_get_ObjectiveItemSolved(item.carryItem, NULL);
                addTarget("Carry", itemKey + HolderOf(item.carryItem), item.carryItem->fields.m_serialNumber,
                    item.state.placement.position, solved, held, isCell, mainObjective,
                    reinterpret_cast<uintptr_t>(item.carryItem));
            }
        }

        {
            std::lock_guard<std::mutex> lock(G::worldGeneratorMtx);
            for (auto& clusterRef : worldGeneratorClusters)
            {
                auto cluster = clusterRef.cluster;
                if (!cluster || !clusterRef.alive() || !cluster->fields.m_generators)
                    continue;
                const int count = static_cast<int>(cluster->fields.m_generators->max_length);
                for (int i = 0; i < count; i++)
                {
                    auto generator = cluster->fields.m_generators->vector[i];
                    if (!generator || (!powerCellObjective && requiredItems.count(generator) == 0 && !generator->fields.m_isWardenObjective))
                        continue;
                    app::Vector3 position;
                    if (!GetGeneratorPosition(cluster, generator, i, position))
                        continue;
                    addTarget("Generator", il2cppi_to_string(generator->fields.m_itemKey),
                        generator->fields.m_serialNumber, position,
                        !GeneratorNeedsPower(generator), false, false,
                        powerCellIsMainObjective
                            && (requiredItems.count(generator) != 0 || generator->fields.m_isWardenObjective),
                        reinterpret_cast<uintptr_t>(generator), true);
                }
            }
            for (auto& coreRef : worldGenerators)
            {
                auto core = coreRef.core;
                if (!core || !coreRef.alive() || (!powerCellObjective && requiredItems.count(core) == 0 && !core->fields.m_isWardenObjective))
                    continue;
                app::Vector3 position;
                if (!GetGeneratorCorePosition(core, position))
                    continue;
                addTarget("Generator", il2cppi_to_string(core->fields.m_itemKey),
                    core->fields.m_serialNumber, position,
                    !GeneratorNeedsPower(core), false, false,
                    powerCellIsMainObjective
                        && (requiredItems.count(core) != 0 || core->fields.m_isWardenObjective),
                    reinterpret_cast<uintptr_t>(core), true);
            }
        }

        // The manager owns extraction selection; the spawn elevator is not always the exit.
        if (manager && managerStatics)
        {
            const auto layer = managerStatics->_LocalPlayerLayer_k__BackingField;
            const bool customExit = static_cast<int>(app::WardenObjectiveManager_WinCondition(layer, NULL)) == 1;
            void* exit = customExit ? static_cast<void*>(managerStatics->m_customGeoExitWinConditionItem)
                                    : static_cast<void*>(managerStatics->m_elevatorExitWinConditionItem);
            auto align = reinterpret_cast<app::Transform*>(FieldPtrOf(exit, "m_securityScanAlign"));
            if (align && IsUnityObjectAlive(align))
                addTarget("Exit", "", 0, app::Transform_get_position(align, NULL), false);
        }

        // Terminal objectives (SpecialTerminalCommand and friends) are registered objective items too, but no
        // target was ever created for them, so a branch layer whose objective is "type a command at a terminal"
        // had nothing to point at. Only terminals the objective itself registered are added.
        {
            std::lock_guard<std::mutex> terminalsLock(G::worldTerminalsMtx);
            for (auto& terminal : worldTerminals)
            {
                if (!terminal.alive()) continue;
                auto owner = objectiveOwners.find(reinterpret_cast<void*>(terminal.terminalItem));
                if (owner == objectiveOwners.end()) continue;
                addTarget("Terminal", "", terminal.terminalItem->fields.m_serialNumber,
                    terminal.terminalItem->fields.m_position,
                    app::LG_ComputerTerminal_get_ObjectiveItemSolved(terminal.terminalItem, NULL),
                    false, false, true, reinterpret_cast<uintptr_t>(terminal.terminalItem));
            }
        }

        // A finished layer must stop drawing its route. GTFO keeps the objective items registered after a layer
        // completes, so the per-item flags are not enough: eWardenObjectiveStatus 40 means the item is solved.
        if (manager && manager->fields.m_stateReplicator)
        {
            const auto& wardenState = manager->fields.m_stateReplicator->fields.m_currentState;
            const int layerStatus[3] = { static_cast<int>(wardenState.main_status),
                                        static_cast<int>(wardenState.second_status),
                                        static_cast<int>(wardenState.third_status) };
            for (auto& target : targets)
                if (target.layer >= 0 && target.layer < 3 && layerStatus[target.layer] == 40)
                    target.solved = true;
        }
        std::lock_guard<std::mutex> lock(G::navMtx);
        static void* historyPlayer = nullptr;
        static auto historyDimension = dimension;
        if (historyPlayer != G::localPlayer || historyDimension != dimension)
        { navTargetHistory.clear(); navManualTarget = 0; branchManualTargets={}; historyPlayer = G::localPlayer; historyDimension = dimension; }
        for (const auto& t : targets)
        {
            if (!t.identity || (!t.mainObjective && !t.generatorTarget)) continue;
            auto found = std::find_if(navTargetHistory.begin(), navTargetHistory.end(),
                [&](const NavTarget& old) { return old.identity == t.identity; });
            if (found == navTargetHistory.end()) navTargetHistory.push_back(t); else *found = t;
        }
        navTargets = std::move(targets);
        navTargetDimension = dimension;
    }

    // ---- runtime field helpers: ask il2cpp for offsets instead of compiling them in ----
    // il2cpp_class_get_field_from_name only looks at the given class, so inherited fields (Agent's
    // <CourseNode>k__BackingField, ItemInLevel's m_courseNode, ...) have to be found by walking up.
    static FieldInfo* FieldOf(void* object, const char* fieldName)
    {
        if (!object) return nullptr;
        auto original = il2cpp_object_get_class(reinterpret_cast<Il2CppObject*>(object));
        static std::mutex mutex;
        static std::unordered_map<Il2CppClass*, std::unordered_map<std::string, FieldInfo*>> cache;
        std::lock_guard<std::mutex> lock(mutex);
        auto& fields = cache[original];
        const auto cached = fields.find(fieldName);
        if (cached != fields.end()) return cached->second;
        auto klass = original;
        for (int depth = 0; klass && depth < 12; ++depth, klass = il2cpp_class_get_parent(klass))
        {
            auto field = reinterpret_cast<FieldInfo*>(il2cpp_class_get_field_from_name(klass, fieldName));
            if (field) { fields[fieldName] = field; return field; }
        }
        fields[fieldName] = nullptr;
        return nullptr;
    }

    static void* FieldPtrOf(void* object, const char* fieldName)
    {
        auto field = FieldOf(object, fieldName);
        if (!field)
            return nullptr;
        const size_t offset = il2cpp_field_get_offset(field);
        return *reinterpret_cast<void**>(reinterpret_cast<uint8_t*>(object) + offset);
    }

    static int32_t FieldIntOf(void* object, const char* fieldName)
    {
        auto field = FieldOf(object, fieldName);
        if (!field)
            return 0;
        const size_t offset = il2cpp_field_get_offset(field);
        return *reinterpret_cast<int32_t*>(reinterpret_cast<uint8_t*>(object) + offset);
    }

    // The player's live course node is a field on Agent (<CourseNode>k__BackingField, 0x70 in the
    // current build). Sampling the world position instead snaps to a nearby large node - which is why
    // a route anchored that way never moved away from the spawn area.
    static app::AIG_CourseNode* PlayerCourseNode()
    {
        if (!G::localPlayer)
            return nullptr;

        const auto dimension = G::localPlayer->fields._.m_dimensionIndex;
        const app::Vector3 position = G::localPlayer->fields._.m_position;

        auto field = app::PlayerAgent_get_CourseNode(reinterpret_cast<app::PlayerAgent*>(G::localPlayer), NULL);
        if (!field) field = app::Agent_get_CourseNode(reinterpret_cast<app::Agent*>(G::localPlayer), NULL);
        if (!field) field = reinterpret_cast<app::AIG_CourseNode*>(FieldPtrOf(G::localPlayer, "<CourseNode>k__BackingField"));
        if (!field)
            field = reinterpret_cast<app::AIG_CourseNode*>(FieldPtrOf(G::localPlayer, "_CourseNode_k__BackingField"));

        // Diagnostic: which class is the local player, and how deep the backing field sits. field=0 in the
        // log means the name lookup failed, not that the value was null.
        int fieldDepth = -1;
        const char* playerClassName = "?";
        static int s_logged = 0;
        if (s_logged < 3)
        {
            auto klass = il2cpp_object_get_class(reinterpret_cast<Il2CppObject*>(G::localPlayer));
            playerClassName = klass ? il2cpp_class_get_name(klass) : "?";
            for (int depth = 0; klass && depth < 12; depth++, klass = il2cpp_class_get_parent(klass))
            {
                if (il2cpp_class_get_field_from_name(klass, "<CourseNode>k__BackingField"))
                {
                    fieldDepth = depth;
                    break;
                }
            }
        }
        app::AIG_CourseNode* sampled = nullptr;
        if (!field)
        {
            for (float sample : { 8.0f, 20.0f, 40.0f })
            {
                if (app::AIG_CourseNode_TryGetCourseNode(dimension, position, sample, &sampled, NULL) && sampled)
                    break;
                sampled = nullptr;
            }
        }
        app::AIG_CourseNode* chosen = field ? field : sampled;

        if (s_logged < 3)
        {
            s_logged++;
            char line[256];
            snprintf(line, sizeof(line), "NavNode: cls=%s depth=%d sampled=%d field=%d chosen=%s", playerClassName, fieldDepth, sampled ? 1 : 0, field ? 1 : 0,
                chosen == field ? "field" : (chosen == sampled ? "sampled" : "none"));
            il2cppi_log_write(line);
        }
        return chosen;
    }

    // bool fields are one byte; reading them as int32 picks up padding garbage (which made every
    // objective item look solved and pushed the route back to the exit).
    static bool FieldBoolOf(void* object, const char* fieldName)
    {
        auto field = FieldOf(object, fieldName);
        if (!field)
            return false;
        const size_t offset = il2cpp_field_get_offset(field);
        return *reinterpret_cast<uint8_t*>(reinterpret_cast<uint8_t*>(object) + offset) != 0;
    }

    static float Distance3(const app::Vector3& a, const app::Vector3& b)
    {
        const float dx = a.x - b.x;
        const float dy = a.y - b.y;
        const float dz = a.z - b.z;
        return sqrtf(dx * dx + dy * dy + dz * dz);
    }

    // Dijkstra over the course graph with each edge weighted by the distance between node centres.
    // Breadth first search returned the fewest hops, which in GTFO's big nodes means a long detour -
    // node centres can sit far from the corridor you actually walk.
    static bool FindCoursePath(app::AIG_CourseNode* from, app::AIG_CourseNode* to,
                               std::vector<app::AIG_CourseNode*>& outChain, float& outLength,
                               std::vector<void*>* outPortals = nullptr,
                               int* outVisited = nullptr, bool reachableOnly = false, RouteSearchResult* result = nullptr, bool excludeLockedBulkhead = false)
    {
        ++navSearches;
        if (result) *result = RouteSearchResult::Unknown;
        outChain.clear();
        if (outPortals) outPortals->clear();
        if (!from || !to)
            return false;

        std::unordered_map<app::AIG_CourseNode*, float> dist;
        std::unordered_map<app::AIG_CourseNode*, app::AIG_CourseNode*> parent;
        std::unordered_map<app::AIG_CourseNode*, void*> parentPortal;
        auto worse = [](const std::pair<float, app::AIG_CourseNode*>& a, const std::pair<float, app::AIG_CourseNode*>& b) {
            return a.first > b.first;
        };
        std::priority_queue<std::pair<float, app::AIG_CourseNode*>,
            std::vector<std::pair<float, app::AIG_CourseNode*>>, decltype(worse)> queue(worse);

        dist[from] = 0.0f;
        parent[from] = nullptr;
        queue.push({ 0.0f, from });

        int visited = 0;
        bool found = (from == to);
        bool unknownEdge = false;

        while (!queue.empty() && !found && visited < 4096)
        {
            auto [cost, node] = queue.top();
            queue.pop();
            if (cost > dist[node])
                continue;
            visited++;
            if (node == to) { found = true; break; }

            auto portals = FieldPtrOf(node, "m_portals");
            const int32_t portalCount = ListSizeOf(portals);
            const app::Vector3 nodePos = app::AIG_CourseNode_get_Position(node, NULL);

            for (int32_t i = 0; i < portalCount && i < 64; i++)
            {
                auto portal = ListItemOf(portals, i);
                if (!portal)
                    continue;
                auto nodeA = reinterpret_cast<app::AIG_CourseNode*>(FieldPtrOf(portal, "m_nodeA"));
                auto nodeB = reinterpret_cast<app::AIG_CourseNode*>(FieldPtrOf(portal, "m_nodeB"));
                if (!nodeA || !nodeB)
                    continue;
                app::AIG_CourseNode* other = (nodeA == node) ? nodeB : nodeA;
                if (other == node || (nodeA != node && nodeB != node))
                    continue;

                bool gateBreakable=false;
                if(excludeLockedBulkhead && IsLockedBulkheadPortal(portal)) continue;
                const auto state = ClassifyPortal(portal);
                if (state == DoorRouteState::Unknown) unknownEdge = true;
                if (state == DoorRouteState::Blocked
                    || (reachableOnly && state != DoorRouteState::Passable))
                    continue;
                // Main routing can show prerequisites; prep routing must not cross them.
                const float weight = Distance3(nodePos, app::AIG_CourseNode_get_Position(other, NULL))
                                   + PortalExtraCost(portal);
                const float next = cost + weight;

                auto it = dist.find(other);
                if (it == dist.end() || next < it->second)
                {
                    dist[other] = next;
                    parent[other] = node;
                    parentPortal[other] = portal;
                    queue.push({ next, other });

                }
            }
        }

        if (outVisited)
            *outVisited = visited;
        if (!found)
        {
            if (result) *result = (visited >= 4096 || unknownEdge) ? RouteSearchResult::Unknown : RouteSearchResult::NoPath;
            return false;
        }
        if (result) *result = RouteSearchResult::Found;

        outChain.clear();
        for (auto* walk = to; walk; walk = parent[walk])
        {
            outChain.push_back(walk);
            if (walk == from)
                break;
        }
        std::reverse(outChain.begin(), outChain.end());
        outLength = dist[to];

        if (outPortals)
        {
            outPortals->clear();
            outPortals->push_back(nullptr);
            for (size_t i = 1; i < outChain.size(); i++)
            {
                auto it = parentPortal.find(outChain[i]);
                outPortals->push_back(it == parentPortal.end() ? nullptr : it->second);
            }
        }
        return true;
    }

    // Who is carrying this item right now. The game shows the same information for key cards and
    // bulkhead keys, which matters because the key is often on a teammate, not on the local player.
    static std::string HolderOf(void* item)
    {
        if (!item)
            return std::string();
        auto holder = reinterpret_cast<app::PlayerAgent*>(FieldPtrOf(item, "<PickedUpByPlayer>k__BackingField"));
        if (!holder)
            return std::string();
        std::string name = il2cppi_to_string(app::PlayerAgent_get_PlayerName(holder, NULL));
        if (name.empty())
            name = "someone";
        return " held:" + name;
    }

    static bool FieldByteOf(void* object, const char* fieldName, uint8_t& out)
    {
        auto field = FieldOf(object, fieldName);
        if (!field)
            return false;
        const size_t offset = il2cpp_field_get_offset(field);
        out = *reinterpret_cast<uint8_t*>(reinterpret_cast<uint8_t*>(object) + offset);
        return true;
    }

    // Soft door cost. eLG_DoorType: 0 None, 1 Weak (breakable), 2 Security, 3 Apex.
    // eDoorStatus: 0 None, 1 Closed, 2 Closed_BrokenCantOpen, 3..7 locked variants,
    //              8 ChainedPuzzleActivated, 9 Unlocked, 10 Open, 11 Destroyed,
    //              12 GluedMax, 13 TryOpenStuckInGlue, 14 TryOpenStuckBroken, 15 BulkheadDC.
    // A closed breakable door is a 1.5x detour cost, a closed security door 3x, and the statuses
    // that need a key/puzzle we cannot solve are 6x - still routable, just strongly discouraged.
    // Returns the door status for a portal, or -1 when there is no door object.
    // Breakability comes from the implementing class: only LG_WeakDoor / LG_SecurityDoor exist.
    // Both door classes expose status the same way: <LastStatus>k__BackingField (Security 0x119,
    // Weak 0xEE) and <DoorType>k__BackingField. The earlier names (m_lastStatus / m_currentStatus)
    // do not exist, so weak doors always read as Closed and every one of them was penalised even when
    // standing open - that is what made routes detour around open doors.
    static bool IsLockedBulkheadPortal(void* portal)
    {
        if (!portal)
            return false;
        bool breakable = true;
        const int status = DoorStatusOf(portal, breakable);
        if (status == 15)
            return true;
        auto door = FieldPtrOf(portal, "m_door");
        auto locks = FieldPtrOf(door, "m_locksComp");
        if (!locks)
            locks = FieldPtrOf(door, "m_locks");
        return locks && FieldPtrOf(locks, "m_bulkheadDCNeeded") != nullptr
            && !(status == 9 || status == 10 || status == 11 || status == 16);
    }

    static int DoorStatusOf(void* portal, bool& breakable)
    {
        breakable = true;
        if (!portal)
            return -1;

        auto door = FieldPtrOf(portal, "m_door");
        if (door)
        {
            uint8_t doorType = 0;
            if (FieldByteOf(door, "<DoorType>k__BackingField", doorType))
                breakable = (doorType != 2);          // eLG_DoorType.Security == 2
            else
            {
                auto klass = il2cpp_object_get_class(reinterpret_cast<Il2CppObject*>(door));
                const char* className = klass ? il2cpp_class_get_name(klass) : nullptr;
                if (className && std::strstr(className, "Security"))
                    breakable = false;
            }

            uint8_t value = 0;
            if (FieldByteOf(door, "<LastStatus>k__BackingField", value))
                return value;
            if (FieldByteOf(door, "m_lastStatus", value))
                return value;
            if (FieldByteOf(door, "m_currentStatus", value))
                return value;
            if (FieldBoolOf(door, "IsOpen"))
                return 10;                            // Open
            return -1;                                // unknown: charge nothing
        }

        auto gate = FieldPtrOf(portal, "m_gate");
        if (gate)
        {
            uint8_t value = 0;
            if (FieldByteOf(gate, "doorStatus", value))
                return value;
            return -1;
        }

        return -1;
    }

    static bool DoorStatusIsPassable(int status)
    {
        return status == 1 || status == 9 || status == 10 || status == 11 || status == 16;
    }

    // The key card requirement is deliberately NOT assumed away: a key can sit on a teammate we have
    // not tested with, so a key-locked door only costs as much as a security door. Only the states
    // that cannot be opened by walking up to them keep the heavy penalty.
    static bool DoorStatusNeedsKey(int status)
    {
        return status == 3;
    }

    // Additive instead of multiplicative: a closed door should cost a few metres of equivalent detour,
    // not scale a whole 40 m edge into 60 m, which is what made routes swing wide.
    static float PortalExtraCost(void* portal)
    {
        bool glueBreakable = true;
        const int glueStatus = DoorStatusOf(portal, glueBreakable);
        if (glueStatus == 12 || glueStatus == 13 || glueStatus == 14) return 10.0f;
        // Scan doors remain routable but are not physically open.
        const auto state = ClassifyPortal(portal);
        if (state == DoorRouteState::Passable)
            return 0.0f;
        // Alarm-triggering scan doors get a significant penalty to prefer safer routes
        if (state == DoorRouteState::Scan) {
            const auto alarmInfo = PortalAlarmInfo(portal);
            if (!alarmInfo.empty()) {
                // Persistent alarm is much worse than regular alarm scan
                return alarmInfo.find("Persistent") == 0 ? 35.0f : 20.0f;
            }
            // Non-alarm scan doors are low cost (just the scan time)
            return 3.0f;
        }
        bool breakable = true;
        const int status = DoorStatusOf(portal, breakable);
        if (status < 0 || DoorStatusIsPassable(status))
            return 0.0f;
        if (status == 2 || status == 15)              // broken shut / bulkhead controller
            return 40.0f;
        if (DoorStatusNeedsKey(status))               // may be opened from a teammate's key
            return 15.0f;
        return breakable ? 6.0f : 15.0f;              // shove it / unlock it
    }


















    static bool FieldVector3Of(void* object, const char* fieldName, app::Vector3& out)
    {
        auto field = FieldOf(object, fieldName);
        if (!field)
            return false;
        const size_t offset = il2cpp_field_get_offset(field);
        out = *reinterpret_cast<app::Vector3*>(reinterpret_cast<uint8_t*>(object) + offset);
        return true;
    }

    static bool GeneratorNeedsPower(app::LG_PowerGenerator_Core* generator)
    {
        if (!generator || !IsUnityObjectAlive(generator)) return false;
        auto state = generator->fields.m_stateReplicator;
        return state && static_cast<int>(state->fields.m_currentState.status) == 1;
    }

    // A security door that is waiting on power names the generator it needs. LG_SecurityDoor holds an
    // iLG_Door_Locks component and LG_SecurityDoor_Locks.m_powerGeneratorNeeded points at the core.
    static app::LG_PowerGenerator_Core* NeededGeneratorForPortal(void* portal)
    {
        if (!portal)
            return nullptr;
        auto door = FieldPtrOf(portal, "m_door");
        if (!door)
            return nullptr;

        auto locks = FieldPtrOf(door, "m_locksComp");
        if (!locks)
            locks = FieldPtrOf(door, "m_locks");
        if (!locks)
            return nullptr;

        auto generator = reinterpret_cast<app::LG_PowerGenerator_Core*>(FieldPtrOf(locks, "m_powerGeneratorNeeded"));
        bool breakable = false;
        if (!GeneratorNeedsPower(generator)
            || DoorStatusIsPassable(DoorStatusOf(portal, breakable)))
            return nullptr;
        return generator;
    }

    static bool ScanSolved(void* portal)
    {
        auto door = FieldPtrOf(portal, "m_door");
        auto locks = FieldPtrOf(door, "m_locksComp");
        if (!locks) locks = FieldPtrOf(door, "m_locks");
        auto puzzle = reinterpret_cast<app::ChainedPuzzleInstance*>(FieldPtrOf(locks, "<ChainedPuzzleToSolve>k__BackingField"));
        return puzzle && IsUnityObjectAlive(puzzle) && app::ChainedPuzzleInstance_get_IsSolved(puzzle, NULL);
    }
    // Only recognize an objective-controlled lock when the current objective's
    // explicit unlock event addresses this exact zone entrance gate.
    static app::LG_HSUActivator_Core* HSUPrerequisiteForPortal(void* portal)
    {
        auto door=FieldPtrOf(portal,"m_door");
        if(!door) return nullptr;
        for(int layer=0;layer<3;++layer) {
            const auto kind=static_cast<app::LG_LayerType__Enum>(layer);
            const int chain=app::WardenObjectiveManager_GetCurrentChainIndex(kind,NULL);
            app::IWardenObjective* objective=nullptr;
            if(!app::WardenObjectiveManager_TryGetWardenObjective(kind,chain,&objective,NULL)||!objective) continue;
            auto core=reinterpret_cast<app::LG_HSUActivator_Core*>(FieldPtrOf(objective,"m_hsuActivatorCore"));
            if(!core || !IsUnityObjectAlive(core) || !core->fields.m_stateReplicator) continue;
            auto data=FieldPtrOf(objective,"<WardenObjectiveData>k__BackingField");
            for(const char* field:{"<ActivateHSU_Events>k__BackingField"}) {
                auto events=FieldPtrOf(data,field);
                for(int i=0;i<ListSizeOf(events)&&i<128;++i) {
                    auto event=reinterpret_cast<app::WardenObjectiveEventData*>(ListItemOf(events,i));
                    if(!event)continue;
                    const auto& e=event->fields;
                    if(e._Type_k__BackingField!=app::eWardenObjectiveEventType__Enum::UnlockSecurityDoor
                        && e._Type_k__BackingField!=app::eWardenObjectiveEventType__Enum::OpenSecurityDoor)continue;
                    if(e._Condition_k__BackingField) continue; // conditional mapping needs runtime proof
                    for(const char* side:{"m_nodeA","m_nodeB"}) {
                        auto node=FieldPtrOf(portal,side);
                        auto zone=reinterpret_cast<app::LG_Zone*>(FieldPtrOf(node,"m_zone"));
                        if(!zone || !zone->fields.m_sourceGate)continue;
                        if(app::LG_Gate_get_SpawnedDoor(zone->fields.m_sourceGate,NULL)!=reinterpret_cast<app::iLG_Door_Core*>(door))continue;
                        if(app::LG_Zone_get_DimensionIndex(zone,NULL)==e._DimensionIndex_k__BackingField
                            && zone->fields.m_layer && zone->fields.m_layer->fields.m_type==e._Layer_k__BackingField
                            && app::LG_Zone_get_LocalIndex(zone,NULL)==e._LocalIndex_k__BackingField) {
                            if(G::espDiagnostic) {
                                static std::unordered_set<void*> logged;
                                if(logged.insert(portal).second) il2cppi_log_write("HSUGateMapping: portal="+std::to_string(reinterpret_cast<uintptr_t>(portal))
                                    +" activator="+std::to_string(reinterpret_cast<uintptr_t>(core))+" layer="+std::to_string(layer)
                                    +" chain="+std::to_string(chain)+" eventTrigger="+std::to_string(static_cast<int>(e._Trigger_k__BackingField))
                                    +" delay="+std::to_string(e._Delay_k__BackingField));
                            }
                            return core;
                        }
                    }
                }
            }
        }
        return nullptr;
    }

    static DoorRouteState ClassifyPortal(void* portal)
    {
        if (!portal) return DoorRouteState::Unknown;
        bool breakable = true;
        const int status = DoorStatusOf(portal, breakable);
        if (status == 2) return DoorRouteState::Blocked;
        if (status == 7) return HSUPrerequisiteForPortal(portal)
            ? DoorRouteState::Prerequisite : DoorRouteState::Blocked;
        // A chained-puzzle door only needs a scan at the door itself: you can walk through it, so it must
        // not be a prerequisite (nothing to fetch) nor count as a blocked door on the cyan route.
        if (status == 4 || status == 5 || status == 8)
            return ScanSolved(portal) ? DoorRouteState::Passable : DoorRouteState::Scan;
        if (status == 3 || status == 6 || status == 15)
            return DoorRouteState::Prerequisite;
        if (status == 12 || status == 13 || status == 14)
            return DoorRouteState::Passable;
        if (DoorStatusIsPassable(status)) return DoorRouteState::Passable;
        // A portal with no physical door is an ordinary graph connection.
        if (!FieldPtrOf(portal, "m_door") && !FieldPtrOf(portal, "m_gate"))
            return DoorRouteState::Passable;
        return DoorRouteState::Unknown;
    }

    static std::string PortalAlarmInfo(void* portal)
    {
        auto door = FieldPtrOf(portal, "m_door");
        auto locks = FieldPtrOf(door, "m_locksComp");
        if (!locks) locks = FieldPtrOf(door, "m_locks");
        auto puzzle = FieldPtrOf(locks, "<ChainedPuzzleToSolve>k__BackingField");
        auto data = FieldPtrOf(puzzle, "<Data>k__BackingField");
        if (!data || !FieldBoolOf(data, "<TriggerAlarmOnActivate>k__BackingField")) return {};
        return FieldBoolOf(data, "<DisableSurvivalWaveOnComplete>k__BackingField")
            ? "Alarm scan" : "Persistent alarm: wave continues after scan";
    }

    // What a blocking door still needs, read from LG_SecurityDoor_Locks:
    //   m_gateKeyItemNeeded      -> key card, DataBlockID identifies which one
    //   m_powerGeneratorNeeded   -> a cell has to go into that generator (handled by the caller)
    //   m_bulkheadDCNeeded       -> bulkhead door, the controller's Interact_RequireKeyItem names the key
    //   <ChainedPuzzleToSolve>   -> alarm scan, nothing to fetch, you do it at the door
    static void ReadDoorLockRequirement(void* portal, uint32_t& keyId, uint32_t& bulkheadKeyId, bool& puzzle,
                                      app::LG_BulkheadDoorController_Core** bulkheadOut = nullptr)
    {
        keyId = bulkheadKeyId = 0;
        puzzle = false;
        if (bulkheadOut) *bulkheadOut = nullptr;
        if (!HasPrepAction(ClassifyPortal(portal))) return;
        bool breakable = false;
        const int status = DoorStatusOf(portal, breakable);

        auto door = FieldPtrOf(portal, "m_door");
        if (!door)
            return;

        auto locks = FieldPtrOf(door, "m_locksComp");
        if (!locks)
            locks = FieldPtrOf(door, "m_locks");
        if (!locks)
            return;

        if (auto key = status == 3 ? FieldPtrOf(locks, "m_gateKeyItemNeeded") : nullptr)
            keyId = static_cast<uint32_t>(FieldIntOf(key, "<DataBlockID>k__BackingField"));

        if (auto bulkhead = status == 15 ? FieldPtrOf(locks, "m_bulkheadDCNeeded") : nullptr)
        {
            if (bulkheadOut)
                *bulkheadOut = reinterpret_cast<app::LG_BulkheadDoorController_Core*>(bulkhead);
            if (auto requireKey = FieldPtrOf(bulkhead, "m_intUseKeyItem"))
                bulkheadKeyId = static_cast<uint32_t>(FieldIntOf(requireKey, "m_keyItemDatablockId"));
            auto dc = reinterpret_cast<app::LG_BulkheadDoorController_Core*>(bulkhead);
            if (dc->fields.m_stateReplicator
                && static_cast<int>(dc->fields.m_stateReplicator->fields.m_currentState.status) != 2)
                bulkheadKeyId = 0;
        }

        puzzle = status == 4 || status == 5 || status == 8;
    }

    // Finds the world key item that opens this door. Returns false when no such key is lying around
    // (already taken, or not spawned yet) - the caller then points at the door itself instead.
    static KeyLocation FindWorldKeyById(uint32_t dataBlockId, app::Vector3& outPos, std::string& outLabel,
                                       app::AIG_CourseNode** outNode, const char* familyHint)
    {
        if(outNode)*outNode=nullptr;
        if(!G::localPlayer)return KeyLocation::NotObserved;
        // Pocket keys survive destruction of the world pickup; this also works on mid-level injection.
        if(dataBlockId && app::PlayerBackpackManager_HasPocketItem_Local(dataBlockId,NULL))
        {outPos=G::localPlayer->fields._.m_position;outLabel="Key (local inventory)";return KeyLocation::Carried;}
        if(dataBlockId)
        for(int32_t slot=0;slot<4;++slot) {
            int32_t index=slot;app::PlayerAgent* player=nullptr;
            if(!app::PlayerManager_2_TryGetPlayerAgent(&index,&player,NULL)||!player)continue;
            auto owner=app::PlayerAgent_get_Owner(player,NULL);
            if(owner && app::PlayerBackpackManager_HasPocketItem(dataBlockId,owner,NULL))
            {outPos=player->fields._.m_position;outLabel="Key (team inventory)";return KeyLocation::Carried;}
        }
        auto playerNode=PlayerCourseNode();
        std::lock_guard<std::mutex> lock(G::worldKeyMtx);

        // A key has three states, not two: lying in the world, held by somebody, or already consumed. A
        // consumed bulkhead key keeps reporting PickedUp with no holder and must never be used as a
        // destination - that is what made the prep route point at a key that no longer exists.
        // Priority, highest first: a key somebody already holds (usable immediately) > a key that is
        // reachable without opening anything > a key that is only reachable through a door that still needs
        // something. Within one rank: lower key number first (bulkhead keys are handed out by tier), then the
        // shorter walk. A consumed key never enters the pool at all.
        struct Candidate { WorldKeyItem* key; app::AIG_CourseNode* node; float cost; bool carried; int rank; int keyNum; std::string name; uint32_t id; };
        std::vector<Candidate> pool;
        for(auto& key:worldKeys)
        {
            if(!key.alive())continue;
            key.update();
            auto keyItem=key.keyItem->fields.m_keyItem;
            if(!keyItem)continue;
            const int status=static_cast<int>(key.state.status);
            const bool heldByPlayer=FieldPtrOf(key.keyItem,"<PickedUpByPlayer>k__BackingField")!=nullptr;
            const bool carried=status==1 && heldByPlayer;
            const bool consumed=status==1 && !heldByPlayer;
            auto node=app::KeyItemPickup_Core_get_SpawnNode(key.keyItem,NULL);
            const int keyNum=static_cast<int>(keyItem->fields.m_keyNum);
            std::string name=il2cppi_to_string(keyItem->fields.m_keyName)+"_"+std::to_string(keyNum);
            float cost=0;
            int rank=0;
            if(!carried && !consumed) {
                std::vector<app::AIG_CourseNode*> chain;
                if(!node)continue;
                // rank 0: every portal on the way is already passable. rank 1: reachable only through a door
                // that still wants a key / cell / scan - the usual "next tier" key, kept but ranked lower.
                if(FindCoursePath(playerNode,node,chain,cost,nullptr,nullptr,true,nullptr,true)) rank=0;
                else { rank=1; if(!FindCoursePath(playerNode,node,chain,cost,nullptr,nullptr,false,nullptr,true))continue; }
                cost+=Distance3(key.state.placement.position,app::AIG_CourseNode_get_Position(node,NULL));
            }
            if (G::espDiagnostic)
                il2cppi_log_write("KeyProbe: id="+std::to_string(keyItem->fields._DataBlockID_k__BackingField)
                    +" want="+std::to_string(dataBlockId)+" status="+std::to_string(status)
                    +" holder="+std::to_string(heldByPlayer?1:0)+" carried="+std::to_string(carried?1:0)
                    +" consumed="+std::to_string(consumed?1:0)+" rank="+std::to_string(rank)
                    +" num="+std::to_string(keyNum)+" key="+name);
            if(consumed)continue;
            pool.push_back({&key,node,cost,carried,rank,keyNum,name,keyItem->fields._DataBlockID_k__BackingField});
        }

        auto better=[](const Candidate& c, const Candidate* best)->bool {
            if(!best) return true;
            if(c.carried!=best->carried) return c.carried;
            if(c.rank!=best->rank) return c.rank<best->rank;
            if(c.keyNum!=best->keyNum) return c.keyNum<best->keyNum;
            return c.cost<best->cost;
        };
        auto pick=[&](bool matchExact, const Candidate* keep)->const Candidate* {
            const Candidate* best=keep;
            for(const auto& c:pool)
            {
                if(matchExact && c.id!=dataBlockId) continue;
                if(!matchExact && (!familyHint || c.name.find(familyHint)==std::string::npos)) continue;
                if(better(c,best)) best=&c;
            }
            return best;
        };

        const Candidate* chosen=pick(true,nullptr);
        bool usedFamily=false;
        if(!chosen && familyHint)
        {
            chosen=pick(false,nullptr);
            usedFamily=(chosen!=nullptr);
        }

        if(!chosen)return KeyLocation::NotObserved;

        auto item=chosen->key->keyItem->fields.m_keyItem;
        outPos=chosen->key->state.placement.position;
        outLabel="Key "+il2cppi_to_string(item->fields.m_keyName)+"_"+std::to_string(item->fields.m_keyNum);
        if(usedFamily)outLabel+=" (family)";
        if(outNode)*outNode=chosen->node;
        if (G::espDiagnostic && usedFamily)
            il2cppi_log_write("KeyFamily: want="+std::to_string(dataBlockId)+" used="+outLabel);
        return chosen->carried?KeyLocation::Carried:KeyLocation::OnGround;
    }

    struct PrepRequirement
    {
        void* portal = nullptr;
        app::Vector3 approach{};
        app::AIG_CourseNode* approachNode = nullptr;
        uint32_t key = 0;
        app::LG_PowerGenerator_Core* generator = nullptr;
        app::LG_BulkheadDoorController_Core* controller = nullptr;
        bool puzzle = false;
        app::LG_HSUActivator_Core* hsuActivator = nullptr;
    };

    static PrepRequirement ReadPrepRequirement(void* portal, const app::Vector3& approach)
    {
        PrepRequirement r;
        if (!HasPrepAction(ClassifyPortal(portal))) return r;
        r.portal = portal; r.approach = approach;
        auto door=FieldPtrOf(portal,"m_door");
        auto scan=reinterpret_cast<app::Transform*>(FieldPtrOf(door,"m_bioScanAlign"));
        if(scan && IsUnityObjectAlive(scan))r.approach=app::Transform_get_position(scan,NULL);
        uint32_t bulkheadKey = 0;
        ReadDoorLockRequirement(portal, r.key, bulkheadKey, r.puzzle, &r.controller);
        if (!r.key) r.key = bulkheadKey;
        r.generator = NeededGeneratorForPortal(portal);
        bool breakable=false;
        if(DoorStatusOf(portal,breakable)==7) r.hsuActivator=HSUPrerequisiteForPortal(portal);
        return r;
    }

    static bool ResolvePrep(app::eDimensionIndex__Enum dimension, app::AIG_CourseNode* from,
        const PrepRequirement& r, const std::vector<NavTarget>& targets,
        std::vector<app::Vector3>& points, std::string& label, std::unordered_set<void*>& visiting, int depth = 0)
    {
        if (!r.portal) { label="PREP missing portal"; return false; }
        if (depth >= 8) { label="PREP dependency depth limit"; return false; }
        if (!visiting.insert(r.portal).second) { label="PREP dependency cycle"; return false; }
        // Each recursive branch releases its portal; sibling CELL candidates may share prerequisites.
        struct Release { std::unordered_set<void*>& set; void* p; ~Release() { set.erase(p); } } release{visiting, r.portal};
        auto routeTo = [&](const app::Vector3& pos, const std::string& name, app::AIG_CourseNode* known) {
            app::AIG_CourseNode* node = known;
            if (!node)
                for (float sample : {8.0f,20.0f,40.0f})
                    if (app::AIG_CourseNode_TryGetCourseNode(dimension, pos, sample, &node, NULL) && node) break;
            if (!node) { label="PREP target node unavailable: "+name; return false; }
            std::vector<app::AIG_CourseNode*> chain;
            std::vector<void*> portals;
            float cost = 0;
            if (!FindCoursePath(from,node,chain,cost,&portals,nullptr,true)
                && !FindCoursePath(from,node,chain,cost,&portals))
            {label="PREP no planned path: "+name;return false;}
            for (size_t i = 1; i < portals.size(); ++i)
            {
                const auto state = ClassifyPortal(portals[i]);
                // Unknown metadata is not proof of blockage; keep the planned geometry marked coarse.
                if (HasPrepAction(state))
                {
                    const auto approach = app::AIG_CourseNode_get_Position(chain[i-1], NULL);
                    auto nested = ReadPrepRequirement(portals[i], approach);
                    nested.approachNode = chain[i-1];
                    return ResolvePrep(dimension, from, nested, targets, points, label, visiting, depth + 1);
                }
            }
            // Use the same ordered per-segment refinement as cyan, including partial corners.
            float length = 0;
            if (!BuildPrepPath(dimension,from,pos,points,length,node)) {
                points={G::localPlayer->fields._.m_position};
                for(size_t i=1;i<portals.size();++i) {
                    app::Vector3 point;
                    if(!FieldBoolOf(portals[i],"m_hasPosition") || !FieldVector3Of(portals[i],"m_position",point))
                        point=app::AIG_CourseNode_get_Position(chain[i],NULL);
                    points.push_back(point);
                }
                points.push_back(pos);
                // Same refinement as the successful branch: without it these portal anchors stay off the
                // walkable surface and the leading one is never consumed.
                if(!RefineWalkPolyline(points,true))
                    prepHasCoarseSegments=true;
            }
            label = name; return points.size()>=2;
        };
        if(r.hsuActivator) {
            auto core=r.hsuActivator;
            if(!IsUnityObjectAlive(core)) {label="HSU activator unavailable";return false;}
            if(core->fields.m_stateReplicator && static_cast<int>(core->fields.m_stateReplicator->fields.m_currentState.status)!=0) {
                auto align=core->fields.m_itemGoingInAlign;
                if(!align || !IsUnityObjectAlive(align))return false;
                return routeTo(app::Transform_get_position(align,NULL),"HSU processing / wait for door event",
                    app::LG_HSUActivator_Core_get_SpawnNode(core,NULL));
            }
            auto item=core->fields.m_linkedItemGoingIn;
            if(!item || !IsUnityObjectAlive(item)) {label="HSU input item not observed";return false;}
            const bool carried=app::CarryItemPickup_Core_get_PickedUpByPlayer(item,NULL)!=nullptr;
            if(!carried) {
                auto transform=app::Component_1_get_transform(reinterpret_cast<app::Component_1*>(item),NULL);
                if(!transform || !IsUnityObjectAlive(transform))return false;
                return routeTo(app::Transform_get_position(transform,NULL),"Neonate HSU (fetch)",
                    app::CarryItemPickup_Core_get_SpawnNode(item,NULL));
            }
            auto align=core->fields.m_itemGoingInAlign;
            if(!align || !IsUnityObjectAlive(align))return false;
            return routeTo(app::Transform_get_position(align,NULL),"HSU activator (insert Neonate)",
                app::LG_HSUActivator_Core_get_SpawnNode(core,NULL));
        }
        if (r.key)
        {
            app::Vector3 pos{}; std::string name;
            app::AIG_CourseNode* keyNode=nullptr;
            const auto state = FindWorldKeyById(r.key,pos,name,&keyNode);
            // Keep going to the controller/door; the label below says whether a key is in hand.
            if (state == KeyLocation::OnGround) return routeTo(pos,name,keyNode);
            // The key is carried; continue at the exact controller or this side of the door.
        }
        if (r.controller)
        {
            if (!IsUnityObjectAlive(r.controller)) {label="PREP controller unavailable";return false;}
            auto terminal = reinterpret_cast<app::LG_GenericTerminalItem*>(r.controller->fields.m_terminalItem);
            if (!terminal || !IsUnityObjectAlive(terminal)) {label="PREP controller locator unavailable";return false;}
            auto pos=app::LG_GenericTerminalItem_get_LocatorBeaconPosition(terminal,NULL);
            const bool waitingForKey=!r.controller->fields.m_stateReplicator
                || static_cast<int>(r.controller->fields.m_stateReplicator->fields.m_currentState.status)==2;
            if(!waitingForKey) {
                int linkedLayer=-1;
                auto door=FieldPtrOf(r.portal,"m_door");
                ForEachDictEntry(r.controller->fields.m_connectedBulkheadDoors,[&](uint8_t* entry){
                    if(*reinterpret_cast<void**>(entry+16)==door)linkedLayer=entry[8];
                });
                auto scan=linkedLayer==0?r.controller->fields.m_mainLayerScanHolder
                    :linkedLayer==1?r.controller->fields.m_secondaryLayerScanHolder
                    :linkedLayer==2?r.controller->fields.m_thirdLayerScanHolder:nullptr;
                if(scan&&IsUnityObjectAlive(scan))pos=app::Transform_get_position(scan,NULL);
            }
            return routeTo(pos, waitingForKey ? "Bulkhead DC (insert key)" : "Bulkhead DC (scan)",
                app::LG_BulkheadDoorController_Core_get_SpawnNode(r.controller, NULL));
        }
        if (r.generator && GeneratorNeedsPower(r.generator))
        {
            bool carried = false;
            for (const auto& t : targets) if (t.isCell && t.held && !t.solved) carried = true;
            if (carried)
            {
                app::Vector3 pos{};
                return GetGeneratorCorePosition(r.generator, pos) && routeTo(pos, "Generator (door)", nullptr);
            }
            const NavTarget* best = nullptr;
            int bestClass = 3; float bestCost = FLT_MAX;
            for (const auto& t : targets)
            {
                if (!t.isCell || t.solved || t.held || !t.node) continue;
                std::vector<app::AIG_CourseNode*> chain; float cost = 0;
                int category = 0;
                if (!FindCoursePath(from, t.node, chain, cost, nullptr, nullptr, true))
                { category = 1; if (!FindCoursePath(from, t.node, chain, cost)) continue; }
                cost += Distance3(t.position, app::AIG_CourseNode_get_Position(t.node, NULL));
                if (category < bestClass || (category == bestClass && cost < bestCost))
                { best = &t; bestCost = cost; bestClass = category; }
            }
            return best && routeTo(best->position, best->label, best->node);
        }
        return routeTo(r.approach, r.puzzle ? "Door scan" : "Door (key carried)", r.approachNode);
    }

    struct NavWorkMetrics
    {
        int localCalls = 0, localHits = 0, localDeferred = 0, searches = 0;
        double localMs = 0;
    };
    static NavWorkMetrics navWork;
    struct NavigationFrameScope
    {
        std::chrono::steady_clock::time_point start = std::chrono::steady_clock::now();
        NavigationFrameScope() { navWork = {}; navSearches = 0; }
        ~NavigationFrameScope()
        {
            const double ms = std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
            static ULONGLONG last = 0;
            const auto now = GetTickCount64();
            if (ms >= 8 && now - last >= 2000)
            {
                last=now;
                char line[256];
                snprintf(line,sizeof(line),"NavPerf: total=%.2fms local=%.2fms calls=%d cached=%d deferred=%d searches=%d fine=%d",
                    ms,navWork.localMs,navWork.localCalls,navWork.localHits,navWork.localDeferred,navSearches,fineNavigationEnabled?1:0);
                if (G::espDiagnostic) il2cppi_log_write(line);
            }
        }
    };

    // Cache a rooted managed path; reuse it only from the game thread.
    static bool AppendWalkPath(app::Vector3 from, app::Vector3 to, std::vector<app::Vector3>& points, bool allowPartial = false)
    {
        struct Entry { app::Vector3 from, to; std::vector<app::Vector3> corners; bool ok; ULONGLONG stamp; void* player; bool partial; };
        static std::vector<Entry> cache;
        const auto now = GetTickCount64();
        auto exact=[](const app::Vector3& a,const app::Vector3& b) { return a.x==b.x && a.y==b.y && a.z==b.z; };
        for (const auto& entry:cache)
            if (entry.player==G::localPlayer && entry.partial==allowPartial && now-entry.stamp<500 && exact(entry.from,from) && exact(entry.to,to))
            {
                ++navWork.localHits;
                if (entry.ok || allowPartial) for (const auto& point:entry.corners)
                    if (points.empty() || Distance3(points.back(),point)>0.05f) points.push_back(point);
                return entry.ok;
            }
        if (navWork.localCalls>=10 || navWork.localMs>=3.0)
        {
            ++navWork.localDeferred;
            static ULONGLONG lastBudgetLog=0;
            if(now-lastBudgetLog>5000){lastBudgetLog=now;il2cppi_log_write("NavLocalDeferred: budget before local corner query");}
            return false;
        }
        ++navWork.localCalls;
        const auto started=std::chrono::steady_clock::now();
        struct LocalTimer { std::chrono::steady_clock::time_point start; ~LocalTimer() {
            navWork.localMs+=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
        } } timer{started};
        const auto remember=[&](bool ok,const std::vector<app::Vector3>& corners) {
            if(cache.size()>=512) cache.erase(cache.begin());
            cache.push_back({from,to,corners,ok,now,G::localPlayer,allowPartial});
            return ok;
        };
        auto unavailable=[&](const char* stage) {
            static ULONGLONG last=0;
            if(now-last>5000){last=now;il2cppi_log_write(std::string("NavLocalUnavailable: ")+stage);}
            return false;
        };
        using NewObject = Il2CppObject* (*)(Il2CppClass*);
        using NewHandle = uint32_t (*)(Il2CppObject*, bool);
        using GetHandle = Il2CppObject* (*)(uint32_t);
        static auto module = GetModuleHandleW(L"GameAssembly.dll");
        static auto allocate = reinterpret_cast<NewObject>(GetProcAddress(module, "il2cpp_object_new"));
        static auto root = reinterpret_cast<NewHandle>(GetProcAddress(module, "il2cpp_gchandle_new"));
        static auto target = reinterpret_cast<GetHandle>(GetProcAddress(module, "il2cpp_gchandle_get_target"));
        static uint32_t handle = 0;
        if (!allocate || !root || !target) return unavailable("il2cpp exports missing");
        if (!handle)
        {
            std::string log;
            auto klass = FindGameClass("NavMeshPath", log);
            if (!klass) return unavailable("UnityEngine.AI.NavMeshPath type missing");
            auto object = allocate(klass);
            if (!object) return unavailable("path allocation failed");
            app::NavMeshPath__ctor(reinterpret_cast<app::NavMeshPath*>(object), NULL);
            handle = root(object, false);
        }
        auto path = reinterpret_cast<app::NavMeshPath*>(target(handle));
        app::NavMeshHit start{}, goal{};
        auto sampleFloor = [&](const app::Vector3& position, app::NavMeshHit& hit) {
            if(app::NavMesh_SamplePosition(position,&hit,1.5f,-1,NULL)
                && fabsf(hit.m_Position.y-position.y)<=1.25f)return true;
            auto lower=position;lower.y-=1.0f;
            return app::NavMesh_SamplePosition(lower,&hit,1.5f,-1,NULL)
                && hit.m_Position.y<=position.y+0.25f && position.y-hit.m_Position.y<=2.0f;
        };
        bool sampled=path && sampleFloor(from,start) && sampleFloor(to,goal);
        const bool calculated=sampled && app::NavMesh_CalculatePath(start.m_Position,goal.m_Position,-1,path,NULL);
        const int pathStatus=calculated?static_cast<int>(app::NavMeshPath_get_status(path,NULL)):2;
        const bool complete=calculated && pathStatus==0;
        if(!complete)
        {
            static ULONGLONG lastFailure=0;
            if(now-lastFailure>2000) {
                lastFailure=now;char line[256];
                snprintf(line,sizeof(line),"NavLocalFail: sample=%d status=%d from=%.1f,%.1f,%.1f to=%.1f,%.1f,%.1f calls=%d",
                    sampled?1:0,sampled?static_cast<int>(app::NavMeshPath_get_status(path,NULL)):-1,
                    from.x,from.y,from.z,to.x,to.y,to.z,navWork.localCalls);
                il2cppi_log_write(line);
            }
            if(!allowPartial || !calculated || pathStatus!=1)return remember(false,{});
        }
        auto corners = app::NavMeshPath_get_corners(path, NULL);
        if (!corners || corners->max_length < 2 || corners->max_length > 4096) return false;
        for (size_t i = 0; i < corners->max_length; ++i)
            if (points.empty() || Distance3(points.back(), corners->vector[i]) > 0.05f)
                points.push_back(corners->vector[i]);
        std::vector<app::Vector3> saved;
        for(size_t i=0;i<corners->max_length;++i) saved.push_back(corners->vector[i]);
        remember(complete,saved);
        return complete;
    }

    struct FineRuntime
    {
        std::vector<FineNav::Vertex> graph;
        std::vector<void*> objects;
        std::unordered_map<void*, uint32_t> index;
        std::unordered_map<void*, void*> portalByGate;
        std::vector<uintptr_t> gates;
        std::vector<bool> traversable;
        size_t edgeNode = 0;
        int edgeOffset = 0;
        bool ready = false, incomplete = false;
        void* player = nullptr;
        void* clusters = nullptr;
        int clusterCount = 0;
        app::eDimensionIndex__Enum dimension{};
    };
    static FineRuntime fineRuntime;

    // Dispatch the concrete managed getter: never write AI SearchID or reuse its pathfinder.
    static void* FineGetter(void* object, const char* name)
    {
        if (!object) return nullptr;
        auto klass = il2cpp_object_get_class(reinterpret_cast<Il2CppObject*>(object));
        const MethodInfo* method = nullptr;
        for (int depth=0; klass && depth<12; ++depth,klass=il2cpp_class_get_parent(klass))
            if ((method = reinterpret_cast<const MethodInfo*>(il2cpp_class_get_method_from_name(klass,name,0)))) break;
        if (!method) return nullptr;
        Il2CppException* exception = nullptr;
        auto value = il2cpp_runtime_invoke(method,object,nullptr,&exception);
        return exception ? nullptr : value;
    }
    static bool FineBool(void* object, const char* name)
    {
        auto boxed = reinterpret_cast<Il2CppObject*>(FineGetter(object,name));
        return boxed && *reinterpret_cast<bool*>(il2cpp_object_unbox(boxed));
    }
    static bool FinePosition(void* object, app::Vector3& position)
    {
        auto boxed = reinterpret_cast<Il2CppObject*>(FineGetter(object,"get_Position"));
        if (!boxed) return false;
        position = *reinterpret_cast<app::Vector3*>(il2cpp_object_unbox(boxed));
        return std::isfinite(position.x) && std::isfinite(position.y) && std::isfinite(position.z);
    }
    static FineNav::Point FinePoint(app::Vector3 p) { return {p.x,p.y,p.z}; }
    static app::Vector3 WorldPoint(FineNav::Point p) { return {p.x,p.y,p.z}; }

    static void UpdateFineSnapshot()
    {
        if (!fineNavigationEnabled || !G::localPlayer) return;
        auto clusters = app::AIG_NodeCluster_get_AllNodeClusters(NULL);
        const int count = ListSizeOf(clusters);
        auto& f=fineRuntime;
        const auto dimension=G::localPlayer->fields._.m_dimensionIndex;
        if (!PlayerCourseNode()) return;
        if (f.player!=G::localPlayer || f.dimension!=dimension || f.clusters!=clusters || f.clusterCount!=count)
        {
            f={};f.player=G::localPlayer;f.dimension=dimension;f.clusters=clusters;f.clusterCount=count;
            auto playerNode=PlayerCourseNode();
            void* playerDimension=FieldPtrOf(playerNode,"m_dimension");
            for(int i=0;i<count && i<4096;++i)
            {
                auto cluster=ListItemOf(clusters,i);
                auto room=FieldPtrOf(cluster,"m_courseNode");
                if(!room || FieldPtrOf(room,"m_dimension")!=playerDimension) continue;
                auto portals=FieldPtrOf(room,"m_portals");
                for(int j=0;j<ListSizeOf(portals);++j) {
                    auto portal=ListItemOf(portals,j);auto gate=FieldPtrOf(portal,"m_gate");
                    if(gate) f.portalByGate[gate]=portal;
                }
                auto nodes=FieldPtrOf(cluster,"m_nodes");
                for(int j=0;j<ListSizeOf(nodes);++j)
                {
                    auto object=ListItemOf(nodes,j);
                    if(!object || f.index.count(object)) continue;
                    if(f.graph.size()>=65536) {f.incomplete=true;break;}
                    // Jump is the sole special traversal in this dump. Enemy jump links are not player links.
                    if(FineBool(object,"get_HasSpecialTraversal")) continue;
                    app::Vector3 pos{};if(!FinePosition(object,pos)) continue;
                    f.index[object]=static_cast<uint32_t>(f.graph.size());
                    f.objects.push_back(object);f.graph.push_back({FinePoint(pos),reinterpret_cast<uintptr_t>(room),{}});
                    f.gates.push_back(reinterpret_cast<uintptr_t>(FineGetter(object,"get_Gate")));
                    f.traversable.push_back(FineBool(object,"get_IsTraversable"));
                }
            }
            if(count>4096) f.incomplete=true;
        }
        // Native path calculations are budgeted per frame, never a full-map blocking loop.
        for(int budget=0; budget<4 && f.edgeNode<f.objects.size();++budget)
        {
            auto links=FineGetter(f.objects[f.edgeNode],"get_Links");
            if(f.edgeOffset>=ListSizeOf(links)) {++f.edgeNode;f.edgeOffset=0;continue;}
            auto linked=ListItemOf(links,f.edgeOffset++);auto found=f.index.find(linked);
            if(found==f.index.end()) continue;
            const auto a=static_cast<uint32_t>(f.edgeNode), b=found->second;
            const auto gate=f.gates[b]?f.gates[b]:f.gates[a];
            if((!f.traversable[a] || !f.traversable[b]) && !gate) continue;
            if(gate && !f.portalByGate.count(reinterpret_cast<void*>(gate))) continue;
            std::vector<app::Vector3> corners{WorldPoint(f.graph[a].position)};
            if(!AppendWalkPath(corners.front(),WorldPoint(f.graph[b].position),corners)) continue;
            FineNav::Edge edge;edge.to=b;edge.cost=0;edge.gate=gate;
            for(size_t k=0;k<corners.size();++k) {
                edge.corners.push_back(FinePoint(corners[k]));
                if(k) edge.cost+=Distance3(corners[k-1],corners[k]);
            }
            edge.cost=(std::max)(edge.cost,FineNav::Distance(f.graph[a].position,f.graph[b].position));
            f.graph[a].edges.push_back(std::move(edge));
        }
        f.ready=f.edgeNode>=f.objects.size() && !f.graph.empty() && !f.incomplete;
        std::lock_guard<std::mutex> lock(G::navMtx);
        if (f.ready && fineNavigationStatus.find("Fine route verified:")==0) return;
        fineNavigationStatus=(f.ready?"Ready (validated subset) ":f.incomplete?"Capped / incomplete ":"Building ")
            +std::to_string(f.graph.size())+" nodes, "+std::to_string(f.edgeNode)+" processed";
    }

    static bool FindFineRoute(app::AIG_CourseNode* from, app::AIG_CourseNode* goal,
        const app::Vector3& startPos,const app::Vector3& goalPos,std::vector<app::Vector3>& points)
    {
        auto& f=fineRuntime;
        if(!f.ready || !from || !goal) return false;
        auto graph=f.graph;
        for(auto& vertex:graph)
            for(auto& edge:vertex.edges)
                if(edge.gate) {
                    const auto entry=f.portalByGate.find(reinterpret_cast<void*>(edge.gate));
                    auto portal=entry==f.portalByGate.end()?nullptr:entry->second;
                    if(ClassifyPortal(portal)!=DoorRouteState::Passable) edge.cost=INFINITY;
                    else edge.cost+=PortalExtraCost(portal);
                }
        const uint32_t start=static_cast<uint32_t>(graph.size()), end=start+1;
        graph.push_back({FinePoint(startPos),reinterpret_cast<uintptr_t>(from),{}});
        graph.push_back({FinePoint(goalPos),reinterpret_cast<uintptr_t>(goal),{}});
        // Several locally verified endpoint links avoid blindly choosing the nearest voxel across a wall.
        auto attach=[&](uint32_t endpoint,app::AIG_CourseNode* room,bool outgoing) {
            std::vector<std::pair<float,uint32_t>> candidates;
            for(uint32_t i=0;i<start;++i)
                if(graph[i].room==reinterpret_cast<uintptr_t>(room))
                    candidates.push_back({FineNav::Distance(graph[i].position,graph[endpoint].position),i});
            std::sort(candidates.begin(),candidates.end());
            int accepted=0;
            for(const auto& candidate:candidates) {
                if(accepted>=8) break;
                const auto a=outgoing?endpoint:candidate.second,b=outgoing?candidate.second:endpoint;
                std::vector<app::Vector3> corners{WorldPoint(graph[a].position)};
                if(!AppendWalkPath(corners.front(),WorldPoint(graph[b].position),corners)) continue;
                FineNav::Edge edge;edge.to=b;edge.cost=0;
                for(size_t k=0;k<corners.size();++k) {edge.corners.push_back(FinePoint(corners[k]));if(k)edge.cost+=Distance3(corners[k-1],corners[k]);}
                edge.cost=(std::max)(edge.cost,FineNav::Distance(graph[a].position,graph[b].position));
                graph[a].edges.push_back(std::move(edge));++accepted;
            }
        };
        attach(start,from,true);attach(end,goal,false);
        auto astar=FineNav::Search(graph,start,end,true);
        auto oracle=FineNav::Search(graph,start,end,false);
        if(!FineNav::Equivalent(astar,oracle) || !astar.found) {
            std::lock_guard<std::mutex> lock(G::navMtx);
            fineNavigationStatus="No verified fine route; using course navigation";
            return false;
        }
        std::vector<app::Vector3> result{startPos};
        for(size_t i=0;i<astar.edges.size();++i)
            for(const auto& corner:graph[astar.vertices[i]].edges[astar.edges[i]].corners)
                if(Distance3(result.back(),WorldPoint(corner))>0.05f) result.push_back(WorldPoint(corner));
        points=std::move(result);
        { std::lock_guard<std::mutex> lock(G::navMtx);
          fineNavigationStatus="Fine route verified: cost="+std::to_string(astar.cost)
            +", A* expanded="+std::to_string(astar.expanded)+", Dijkstra="+std::to_string(oracle.expanded); }
        return points.size()>=2;
    }

    // Refinement is optional geometry, not authority to discard the global course route.
    static bool FiniteRoutePoint(const app::Vector3& p)
    { return std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z); }
    static app::Vector3 RouteGap()
    { const float n=std::numeric_limits<float>::quiet_NaN();return {n,n,n}; }
    static float WalkPolylineLength(const std::vector<app::Vector3>& points)
    {
        float length=0;
        for(size_t i=1;i<points.size();++i)
            if(FiniteRoutePoint(points[i-1])&&FiniteRoutePoint(points[i]))length+=Distance3(points[i-1],points[i]);
        return length;
    }

    static bool RefineWalkPolyline(std::vector<app::Vector3>& points, bool preserveCourseRoute)
    {
        if (points.size() < 2) return false;
        // The course chain owns portal order. Never attach a global partial endpoint to a nearby
        // later portal: vertically adjacent doors may be spatially close but topologically distinct.
        bool complete = true;
        std::vector<app::Vector3> refined{points.front()};
        for (size_t i = 1; i < points.size(); ++i)
        {
            if (!FiniteRoutePoint(points[i])) { refined.push_back(points[i]);complete=false;continue; }
            if (!FiniteRoutePoint(refined.back())) {refined.push_back(points[i]);continue;}
            const size_t before = refined.size();
            if (!AppendWalkPath(refined.back(), points[i], refined,preserveCourseRoute))
            {
                // Partial results contain valid corners up to the disconnected/closed boundary.
                if(!preserveCourseRoute)refined.resize(before);
                complete = false;
                if (!preserveCourseRoute) return false;
                refined.push_back(points[i]);
                continue;
            }
            // NavMesh endpoints may be projected onto the floor. Keep the exact graph anchor/OBJ.
            if (FiniteRoutePoint(refined.back()) && Distance3(refined.back(), points[i]) <= 0.2f)
                refined.push_back(points[i]);
            else if (Distance3(refined.back(), points[i]) > 0.05f)
            {
                refined.push_back(points[i]);
            }

        }
        points = std::move(refined);
        return complete;
    }

    // Same shape as the main route: player -> portal doorways -> node centres -> the object itself.
    static bool BuildPrepPath(app::eDimensionIndex__Enum dimension, app::AIG_CourseNode* fromNode,
                              const app::Vector3& targetPos, std::vector<app::Vector3>& outPoints, float& outLength,
                              app::AIG_CourseNode* knownTarget, float* outCost)
    {
        outPoints.clear();
        outLength = 0.0f;
        if (!fromNode)
            return false;

        app::AIG_CourseNode* targetNode = knownTarget;
        for (float sample : { 8.0f, 20.0f, 40.0f })
        {
            if (targetNode) break;
            if (app::AIG_CourseNode_TryGetCourseNode(dimension, targetPos, sample, &targetNode, NULL) && targetNode)
                break;
            targetNode = nullptr;
        }
        if (!targetNode)
            return false;

        std::vector<app::AIG_CourseNode*> chain;
        std::vector<void*> portals;
        float cost = 0.0f;
        if (!FindCoursePath(fromNode, targetNode, chain, cost, &portals, nullptr, true))
            return false;

        if (outCost) *outCost = cost;
        outPoints.push_back(G::localPlayer ? G::localPlayer->fields._.m_position : targetPos);
        for (size_t k = 1; k < chain.size(); k++)
        {
            if (portals.size() > k && portals[k])
            {
                app::Vector3 portalPos;
                if (FieldBoolOf(portals[k], "m_hasPosition") && FieldVector3Of(portals[k], "m_position", portalPos))
                    outPoints.push_back(portalPos);
                else
                    outPoints.push_back(app::AIG_CourseNode_get_Position(chain[k], NULL));
            }
            else
                outPoints.push_back(app::AIG_CourseNode_get_Position(chain[k], NULL));
        }
        outPoints.push_back(targetPos);
        prepHasCoarseSegments = false; if (!RefineWalkPolyline(outPoints, true)) prepHasCoarseSegments = true;
        if (outPoints.size() < 2 || Distance3(outPoints.back(), targetPos) > 2.0f) return false;

        outLength = WalkPolylineLength(outPoints);
        return true;
    }

    static int32_t ListSizeOf(void* list)
    {
        return list ? FieldIntOf(list, "_size") : 0;
    }

    static void* ListItemOf(void* list, int32_t index)
    {
        auto items = reinterpret_cast<uint8_t*>(FieldPtrOf(list, "_items"));
        if (!items)
            return nullptr;
        return *reinterpret_cast<void**>(items + 0x20 + (size_t)index * 8);
    }

    // Dictionary entries are { int hashCode; int next; TKey key; TValue value; }. Both dictionaries we
    // read pack to 24 bytes with the value at +16 (byte key and 8-byte LayerChainIndex key alike).
    static void ForEachDictEntry(void* dictionary, const std::function<void(uint8_t*)>& callback)
    {
        if (!dictionary)
            return;
        auto entries = reinterpret_cast<uint8_t*>(FieldPtrOf(dictionary, "entries"));
        const int32_t count = FieldIntOf(dictionary, "count");
        if (!entries || count <= 0)
            return;

        const uint8_t* base = entries + 0x20;
        for (int32_t i = 0; i < count && i < 512; i++)
        {
            uint8_t* entry = const_cast<uint8_t*>(base) + (size_t)i * 24;
            if (*reinterpret_cast<void**>(entry + 16) == nullptr)
                continue;
            callback(entry);
        }
    }

    const char* ObjectiveTypeName(int type)
    {
        switch (type)
        {
        case 0:  return "HSU_FindTakeSample";
        case 1:  return "Reactor_Startup";
        case 2:  return "Reactor_Shutdown";
        case 3:  return "GatherSmallItems";
        case 4:  return "ClearAPath";
        case 5:  return "SpecialTerminalCommand";
        case 6:  return "RetrieveBigItems";
        case 7:  return "PowerCellDistribution";
        case 8:  return "TerminalUplink";
        case 9:  return "CentralGeneratorCluster";
        case 10: return "ActivateSmallHSU";
        case 11: return "Survival";
        case 12: return "GatherTerminal";
        case 13: return "CorruptedTerminalUplink";
        case 14: return "Empty";
        case 15: return "TimedTerminalSequence";
        default: return "Unknown";
        }
    }

    std::vector<ObjectiveInfo> objectiveInfos;
    std::string espObjectiveSignature;
    std::mutex objMtx;

    static std::string BlockText(void* block)
    {
        // LocalizedText is { string UntranslatedText; uint Id; uint OldId; }; first pointer is the text.
        auto header = FieldPtrOf(block, "<Header>k__BackingField");
        if (!header)
            return std::string();
        return il2cppi_to_string(reinterpret_cast<Il2CppString*>(header));
    }

    // AIG_CourseNode is a plain managed object, so FindObjectsOfType never sees it. Walk from the
    // player's own node through m_portals instead: that is also exactly what a route needs.
    void DumpNavGraph()
    {
        if (!G::localPlayer)
        {
            il2cppi_log_write("NavGraph: no local player");
            return;
        }

        const auto dimension = G::localPlayer->fields._.m_dimensionIndex;
        const app::Vector3 playerPos = G::localPlayer->fields._.m_position;

        app::AIG_CourseNode* playerNode = nullptr;
        for (float sample : { 8.0f, 20.0f, 40.0f })
        {
            if (app::AIG_CourseNode_TryGetCourseNode(dimension, playerPos, sample, &playerNode, NULL) && playerNode)
                break;
            playerNode = nullptr;
        }
        if (!playerNode)
        {
            il2cppi_log_write("NavGraph: player course node not found (8/20/40m)");
            return;
        }

        std::unordered_map<app::AIG_CourseNode*, app::AIG_CourseNode*> parent;
        std::vector<app::AIG_CourseNode*> frontier{ playerNode };
        parent[playerNode] = nullptr;

        int visited = 0, portalsSeen = 0, edges = 0, posOk = 0;

        for (int level = 0; level < 64 && !frontier.empty(); level++)
        {
            std::vector<app::AIG_CourseNode*> next;
            for (auto* node : frontier)
            {
                visited++;
                const app::Vector3 position = app::AIG_CourseNode_get_Position(node, NULL);
                if (position.x != 0.0f || position.y != 0.0f || position.z != 0.0f)
                    posOk++;

                auto portals = FieldPtrOf(node, "m_portals");
                const int32_t portalCount = ListSizeOf(portals);
                for (int32_t i = 0; i < portalCount && i < 64; i++)
                {
                    auto portal = ListItemOf(portals, i);
                    if (!portal)
                        continue;
                    portalsSeen++;

                    auto nodeA = reinterpret_cast<app::AIG_CourseNode*>(FieldPtrOf(portal, "m_nodeA"));
                    auto nodeB = reinterpret_cast<app::AIG_CourseNode*>(FieldPtrOf(portal, "m_nodeB"));
                    if (!nodeA || !nodeB)
                        continue;

                    app::AIG_CourseNode* other = (nodeA == node) ? nodeB : nodeA;
                    if (other == node)
                        continue;

                    edges++;
                    if (parent.find(other) != parent.end())
                        continue;
                    parent[other] = node;
                    next.push_back(other);
                }
            }
            frontier.swap(next);
        }

        int hops = -1;
        float length = 0.0f;
        std::string targetLabel = "(none)";
        app::Vector3 targetPos{ 0.0f, 0.0f, 0.0f };
        bool haveTarget = false;
        {
            std::vector<NavTarget> targets;
            {
                std::lock_guard<std::mutex> lock(G::navMtx);
                targets = navTargets;
            }
            for (const auto& target : targets)
            {
                if (target.label == "Exit") { targetLabel = target.label; targetPos = target.position; haveTarget = true; break; }
            }
            if (!haveTarget && !targets.empty())
            {
                targetLabel = targets.front().label;
                targetPos = targets.front().position;
                haveTarget = true;
            }
        }

        if (haveTarget)
        {
            app::AIG_CourseNode* targetNode = nullptr;
            for (float sample : { 8.0f, 20.0f, 40.0f })
            {
                if (app::AIG_CourseNode_TryGetCourseNode(dimension, targetPos, sample, &targetNode, NULL) && targetNode)
                    break;
                targetNode = nullptr;
            }

            if (targetNode && parent.find(targetNode) != parent.end())
            {
                hops = 0;
                app::AIG_CourseNode* walk = targetNode;
                app::Vector3 previous = app::AIG_CourseNode_get_Position(walk, NULL);
                while (walk && walk != playerNode && hops < 512)
                {
                    walk = parent[walk];
                    if (!walk)
                        break;
                    const app::Vector3 current = app::AIG_CourseNode_get_Position(walk, NULL);
                    const float dx = current.x - previous.x;
                    const float dy = current.y - previous.y;
                    const float dz = current.z - previous.z;
                    length += sqrtf(dx * dx + dy * dy + dz * dz);
                    previous = current;
                    hops++;
                }
            }
        }

        char buffer[512];
        snprintf(buffer, sizeof(buffer),
            "NavGraph: visited=%d portals=%d edges=%d posOk=%d target=%s hops=%d len=%.1fm",
            visited, portalsSeen, edges, posOk, targetLabel.c_str(), hops, length);
        il2cppi_log_write(buffer);
    }

    std::vector<app::Vector3> navPathPoints;
    std::string navPathLabel;
    float navPathLength = 0.0f;
    unsigned long long navGeometrySequence = 0;
    app::Vector3 navGeometryOrigin{};
    size_t navGeometryPointCount = 0;
    int navPathDoors = 0;
    int navPathLockedDoors = 0;
    std::vector<app::Vector3> bulkheadPathPoints;
    std::string bulkheadPathLabel;
    float bulkheadPathLength = 0.0f;
    int navBranchLayer = 1;
    bool navParallelBranches = true;
    std::array<BranchRouteDisplay, 2> branchRoutes;
    std::array<uintptr_t, 2> branchManualTargets{};
    std::vector<app::Vector3> navPrepPathPoints;
    std::string navPrepPathLabel;
    float navPrepPathLength = 0.0f;

    // Rebuild the weighted route at a bounded rate; rendering uses the last published polyline.
    // Opportunistic DC tasks never preempt a prerequisite of the selected OBJ.
    static bool ResolveNearbyBulkhead(app::eDimensionIndex__Enum dimension, app::AIG_CourseNode* from,
        app::LG_BulkheadDoorController_Core*& active, const std::vector<NavTarget>& targets,
        std::vector<app::Vector3>& points, std::string& label, PrepRequirement& branchRequirement,
        int layer, bool& objectiveRoute)
    {
        objectiveRoute = false;
        if (layer < 1 || layer > 2) return false;
        const auto playerPos = G::localPlayer->fields._.m_position;
        struct RootContext {
            void* player=nullptr; int layer=-1; app::eDimensionIndex__Enum dimension{};
            app::LG_BulkheadDoorController_Core* controller=nullptr;
            uintptr_t identity=0, manual=0; int chain=-1; bool observed=false; NavTarget last;
            app::LG_SecurityDoor* visitedDoor=nullptr;
        };
        static std::array<RootContext, 2> roots;
        auto& root = roots[layer - 1];
        if(root.player!=G::localPlayer || root.layer!=layer || root.dimension!=dimension)
        {
            root={};
            root.player=G::localPlayer;
            root.layer=layer;
            root.dimension=dimension;
        }
        root.controller=active;
        if (layer < 1 || layer > 2) return false;
        auto connectedDoor = [&](app::LG_BulkheadDoorController_Core* dc) {
            app::LG_SecurityDoor* door = nullptr;
            ForEachDictEntry(dc->fields.m_connectedBulkheadDoors, [&](uint8_t* entry) {
                if (entry[8] == layer) door = *reinterpret_cast<app::LG_SecurityDoor**>(entry + 16);
            });
            return door;
        };
        if (active && (!IsUnityObjectAlive(active) || !connectedDoor(active))) active = nullptr;
        // Retain the entrance DC as task context after activation. It must not be
        // discarded before its associated objective can be resolved.
        auto routeTo = [&](const app::Vector3& position, app::AIG_CourseNode* node, const std::string& name, bool objectivePlan=false, bool dcAction=false) {
            if (!node)
                for (float sample:{2.0f,4.0f,8.0f})
                    if(app::AIG_CourseNode_TryGetCourseNode(dimension,position,sample,&node,NULL)&&node)break;
            if(!node) {label="Branch: waiting for target node";return false;}
            std::vector<app::AIG_CourseNode*> chain;std::vector<void*> portals;float cost=0;
            if(!FindCoursePath(from,node,chain,cost,&portals,nullptr,dcAction,nullptr,!objectivePlan))
            {label=objectivePlan?"Branch: root objective blocked / route unknown":"Branch: no reachable key/DC route";return false;}
            std::vector<app::Vector3> next{G::localPlayer->fields._.m_position};

            for(size_t i=1;i<chain.size();++i) {
                app::Vector3 point;
                if(!FieldBoolOf(portals[i],"m_hasPosition")||!FieldVector3Of(portals[i],"m_position",point))
                    point=app::AIG_CourseNode_get_Position(chain[i],NULL);
                if(!branchRequirement.portal && HasPrepAction(ClassifyPortal(portals[i]))) {
                    branchRequirement=ReadPrepRequirement(portals[i],app::AIG_CourseNode_get_Position(chain[i-1],NULL));
                    branchRequirement.approachNode=chain[i-1];

                }
                next.push_back(point);
            }
            next.push_back(position);
            const auto anchors=next; // diagnostic comparison before local corner expansion
            // Match cyan geometry: optional verified fine route, otherwise portal-ordered
            // partial NavMesh corners plus the exact objective point.
            // DC action topology stays strictly reachable; geometry remains continuous.
            // Prefer a complete local corridor only when every course edge is already
            // passable. This avoids forcing a walk out to an approximate portal anchor
            // and back into the same room. Partial whole-route results are discarded.
            bool passableCorridor=true;
            for(size_t i=1;i<portals.size();++i)
                if(ClassifyPortal(portals[i])!=DoorRouteState::Passable) passableCorridor=false;
            std::vector<app::Vector3> whole{playerPos};
            bool complete=passableCorridor && AppendWalkPath(playerPos,position,whole,false);
            if(complete) {
                if(Distance3(whole.back(),position)>0.05f) whole.push_back(position);
                next=std::move(whole);
            } else {
                complete=RefineWalkPolyline(next,true);
            }
            if (G::espDiagnostic) {
                static std::array<std::string,2> lastCorridor;
                static std::array<ULONGLONG,2> lastGeometryAt{};
                std::string corridor="layer="+std::to_string(layer)+" dc="+std::to_string(reinterpret_cast<uintptr_t>(active))
                    +" fromNode="+std::to_string(reinterpret_cast<uintptr_t>(from))+" toNode="+std::to_string(reinterpret_cast<uintptr_t>(node))
                    +" target="+std::to_string(position.x)+","+std::to_string(position.y)+","+std::to_string(position.z)
                    +" complete="+std::to_string(complete);
                for(size_t i=1;i<portals.size();++i) {
                    bool breakable=false;
                    corridor+=" [portal="+std::to_string(reinterpret_cast<uintptr_t>(portals[i]))
                        +" status="+std::to_string(DoorStatusOf(portals[i],breakable))+"]";
                }
                if(lastCorridor[layer-1]!=corridor || GetTickCount64()-lastGeometryAt[layer-1]>=3000) {
                    lastCorridor[layer-1]=corridor;lastGeometryAt[layer-1]=GetTickCount64();
                    auto dumpPoints=[](const std::vector<app::Vector3>& list) {
                        std::string out;const size_t count=(std::min)(list.size(),static_cast<size_t>(96));
                        for(size_t i=0;i<count;++i) {
                            char value[112];snprintf(value,sizeof(value)," [%zu:%.2f,%.2f,%.2f]",i,list[i].x,list[i].y,list[i].z);out+=value;
                        }
                        return out;
                    };
                    il2cppi_log_write("BranchGeometry: action="+name+" "+corridor+" anchors="+dumpPoints(anchors)+" output="+dumpPoints(next));
                }
            }
            points=std::move(next);label=name+(complete?"":" [course segments: local path unverified]");
            return points.size()>=2;
        };
        // Key reachability never proves DC reachability. Re-rank all waiting DCs
        // on every branch refresh, including the transition to carried/team inventory.
        // Once insertion starts, retain the controller for scan/entrance/objective context.
        bool chooseAction = !active;
        if (active && active->fields.m_stateReplicator) {
            uint8_t status=0;
            const bool open=FieldByteOf(connectedDoor(active),"<LastStatus>k__BackingField",status)
                && (status==9 || status==10 || status==11 || status==16);
            chooseAction=!open && static_cast<int>(active->fields.m_stateReplicator->fields.m_currentState.status)==2;
        }
        if (chooseAction)
        {
            std::lock_guard<std::mutex> lock(G::worldBulkheadMtx);
            app::LG_BulkheadDoorController_Core* best=nullptr;
            int bestClass=3;float bestCost=FLT_MAX;
            int seen=0,connected=0,keyMissing=0,nodeMissing=0,noRoute=0;
            std::string rejected;
            for(auto& dc:worldBulkheadDCs)
            {
                ++seen;
                if(!dc.alive()||!connectedDoor(dc.bulkheadDC)||!dc.bulkheadDC->fields.m_stateReplicator)continue;
                ++connected;
                auto node=app::LG_BulkheadDoorController_Core_get_SpawnNode(dc.bulkheadDC,NULL);
                // A DC may be beyond a locked Bulkhead while its key is already reachable.
                // Resolve the next action before testing its dimension and path.
                dc.update();auto position=dc.position;
                auto linkedDoor=connectedDoor(dc.bulkheadDC);
                uint8_t linkedStatus=0;
                const bool alreadyOpen=FieldByteOf(linkedDoor,"<LastStatus>k__BackingField",linkedStatus)
                    && (linkedStatus==9||linkedStatus==10||linkedStatus==11||linkedStatus==16);
                auto state=static_cast<int>(dc.bulkheadDC->fields.m_stateReplicator->fields.m_currentState.status);
                // Do not let an old unlocked entrance outrank a pending insertion action.
                if (active && alreadyOpen) continue;
                bool carriedKey=false;
                if(state==2 && !alreadyOpen) {
                    auto interaction=dc.bulkheadDC->fields.m_intUseKeyItem;if(!interaction)continue;
                    auto keyId=static_cast<uint32_t>(FieldIntOf(interaction,"m_keyItemDatablockId"));
                    std::string name;
                    app::AIG_CourseNode* keyNode=nullptr;
                    const auto key=FindWorldKeyById(keyId,position,name,&keyNode,"BULKHEAD");
                    rejected += " [dc="+std::to_string(reinterpret_cast<uintptr_t>(dc.bulkheadDC))+" keyId="+std::to_string(keyId)+" "+name+"]";
                    // No key data is not the same as "no destination": keep the controller so the branch line
                    // still points at the door that needs the key.
                    if(key==KeyLocation::OnGround) {
                        node=keyNode;
                        for(float radius:{2.0f,4.0f,8.0f})
                        {
                            if(node)break;
                            if(app::AIG_CourseNode_TryGetCourseNode(dimension,position,radius,&node,NULL)&&node)break;
                        }
                        if(!node){++nodeMissing;continue;}
                    } else {
                        carriedKey=true;
                        auto terminal=reinterpret_cast<app::LG_GenericTerminalItem*>(dc.bulkheadDC->fields.m_terminalItem);
                        if(!terminal || !IsUnityObjectAlive(terminal)) {++nodeMissing;continue;}
                        position=app::LG_GenericTerminalItem_get_LocatorBeaconPosition(terminal,NULL);
                    }
                }
                if(!node || FieldPtrOf(node,"m_dimension")!=FieldPtrOf(from,"m_dimension")){++nodeMissing;continue;}
                std::vector<app::AIG_CourseNode*> chain;float cost=0;int category=alreadyOpen?-2:carriedKey?-1:0;
                if(!FindCoursePath(from,node,chain,cost,nullptr,nullptr,true,nullptr,true)){++noRoute;continue;}
                std::vector<app::Vector3> walk{playerPos};
                if(category<=0 && AppendWalkPath(playerPos,position,walk)) cost=WalkPolylineLength(walk);
                else cost+=Distance3(position,app::AIG_CourseNode_get_Position(node,NULL));
                if(category<bestClass||(category==bestClass&&cost<bestCost))
                {best=dc.bulkheadDC;bestClass=category;bestCost=cost;}
            }
            active=best;
            root.controller=active;
            static ULONGLONG lastDiagnostic=0;
            if(!best && GetTickCount64()-lastDiagnostic>5000){
                lastDiagnostic=GetTickCount64();
                il2cppi_log_write("BranchReject: seen="+std::to_string(seen)+" linked="+std::to_string(connected)
                    +" keyMissing="+std::to_string(keyMissing)+" nodeMissing="+std::to_string(nodeMissing)+" routeBlocked="+std::to_string(noRoute)+rejected);
            }
        }
        bool entranceUnlocked=false;
        if(active) {
            uint8_t entranceStatus=0;
            auto entrance=connectedDoor(active);
            entranceUnlocked=entrance && IsUnityObjectAlive(entrance)
                && FieldByteOf(entrance,"<LastStatus>k__BackingField",entranceStatus)
                && (entranceStatus==9 || entranceStatus==10 || entranceStatus==11 || entranceStatus==16);
        }
        // Auto follows key -> DC -> scan -> unlocked entrance -> objective.
        // Manual selections preserve the existing ability to inspect a selected target.
        std::string managerLog;
        auto managerClass = FindGameClass("WardenObjectiveManager", managerLog);
        auto statics = managerClass ? reinterpret_cast<app::WardenObjectiveManager__StaticFields*>(managerClass->static_fields) : nullptr;
        auto manager = statics ? statics->Current : nullptr;
        int layerStatus = -1;
        if (manager && manager->fields.m_stateReplicator) {
            const auto& state = manager->fields.m_stateReplicator->fields.m_currentState;
            layerStatus = layer == 1 ? static_cast<int>(state.second_status) : static_cast<int>(state.third_status);
        }
        if (G::espDiagnostic && active && active->fields.m_stateReplicator) {
            uint8_t doorState=0;
            auto door=connectedDoor(active);
            const bool known=door && FieldByteOf(door,"<LastStatus>k__BackingField",doorState);
            const auto state="layer="+std::to_string(layer)+" dc="+std::to_string(reinterpret_cast<uintptr_t>(active))
                +" dcStatus="+std::to_string(static_cast<int>(active->fields.m_stateReplicator->fields.m_currentState.status))
                +" door="+std::to_string(reinterpret_cast<uintptr_t>(door))+" doorStatus="+(known?std::to_string(doorState):"unknown")
                +" objectiveStatus="+std::to_string(layerStatus);
            static std::array<std::string,2> previous;
            if(previous[layer-1]!=state) {previous[layer-1]=state;il2cppi_log_write("BulkheadState: "+state);}
        }
        if (entranceUnlocked && !branchManualTargets[layer - 1]) {
            auto zone=reinterpret_cast<app::LG_Zone*>(FieldPtrOf(from,"m_zone"));
            auto currentLayer=zone?zone->fields.m_layer:nullptr;
            const bool inside=currentLayer && static_cast<int>(currentLayer->fields.m_type)==layer;
            auto entrance=connectedDoor(active);
            if(inside) root.visitedDoor=entrance;
            if(root.visitedDoor!=entrance && entrance->fields.m_bioScanAlign && IsUnityObjectAlive(entrance->fields.m_bioScanAlign)) {
                const auto position=app::Transform_get_position(entrance->fields.m_bioScanAlign,NULL);
                if(Distance3(playerPos,position)>3.0f)
                    return routeTo(position,nullptr,"Branch: unlocked Bulkhead door");
                root.visitedDoor=entrance;
            }
        }
        if(!entranceUnlocked) root.visitedDoor=nullptr; // checkpoint/door reset re-arms entry
        // A layer whose objective is "type a command at a terminal" has no bulkhead controller of its own:
        // the registered terminal IS the next step, so point at it before the entrance/DC logic runs.
        if (!branchManualTargets[layer - 1])
        {
            const int chainNow = app::WardenObjectiveManager_GetCurrentChainIndex(static_cast<app::LG_LayerType__Enum>(layer), NULL);
            const NavTarget* terminalTarget = nullptr;
            for (const auto& t : targets)
            {
                if (t.layer != layer || t.chain != chainNow || t.solved || t.held) continue;
                if (t.label.rfind("Terminal", 0) != 0) continue;
                terminalTarget = &t; break;
            }
            if (terminalTarget && terminalTarget->node
                && FieldPtrOf(terminalTarget->node, "m_dimension") == FieldPtrOf(from, "m_dimension"))
                return routeTo(terminalTarget->position, terminalTarget->node, terminalTarget->label);
        }
        if (branchManualTargets[layer - 1] || entranceUnlocked)
        {
            const int currentChain=app::WardenObjectiveManager_GetCurrentChainIndex(static_cast<app::LG_LayerType__Enum>(layer),NULL);
            if(root.chain!=currentChain) {root.identity=0;root.observed=false;root.chain=currentChain;}
            const uintptr_t manual = branchManualTargets[layer - 1];
            if (root.manual != manual) { root.identity=0; root.observed=false; root.manual=manual; }
            const NavTarget* best=nullptr;
            bool completed=false,missingNode=false;
            for(const auto& t:targets) {
                if(t.identity!=(manual ? manual : root.identity) || t.layer!=layer || (!manual && t.chain!=currentChain))continue;
                if(!manual && (t.solved || t.held)){completed=true;root.identity=0;root.observed=false;break;}
                best=&t;break;
            }
            if(root.identity && !best) {
                label="Branch L"+std::to_string(layer)+" #"+std::to_string(currentChain)
                    +": waiting for previously observed objective "+root.last.label;
                return false; // Do not reinterpret lost data as completion or use a stale scene pointer.
            }
            float bestCost=FLT_MAX;int bestClass=3;
            if(!best && !manual) for(const auto& t:targets) {
                if(t.layer!=layer || t.chain!=currentChain || t.solved || t.held
                    || (!t.mainObjective && !t.generatorTarget))continue;
                if(!t.node){missingNode=true;continue;}
                if(FieldPtrOf(t.node,"m_dimension")!=FieldPtrOf(from,"m_dimension"))continue;
                std::vector<app::AIG_CourseNode*> chain;float cost=0;int category=0;
                if(!FindCoursePath(from,t.node,chain,cost,nullptr,nullptr,true)) {
                    category=1;
                    if(!FindCoursePath(from,t.node,chain,cost))continue;
                }
                cost+=Distance3(t.position,app::AIG_CourseNode_get_Position(t.node,NULL));
                if(category<bestClass || (category==bestClass && cost<bestCost))
                {best=&t;bestCost=cost;bestClass=category;}
            }
            if(!best) {
                label="Branch L"+std::to_string(layer)+" #"+std::to_string(currentChain)
                    +(completed?": objective completed; waiting for next task":missingNode?": waiting for objective node / dimension":": no observed unfinished objective or route");
                return false;
            }
            if(!best->node || FieldPtrOf(best->node,"m_dimension")!=FieldPtrOf(from,"m_dimension"))
            {label="Branch: root objective node unavailable in this dimension";return false;}
            root.identity=best->identity;root.observed=true;root.last=*best;
            objectiveRoute=true;
            const bool ok=routeTo(best->position,best->node,"Branch L"+std::to_string(layer)
                +" #"+std::to_string(best->chain)+" "+best->label+(best->solved?" [DONE]":""),true);
            if(branchRequirement.portal) label+=" [waiting for route prerequisite]";
            return ok;
        }
        if (!active) {label="Branch: no eligible next action for L"+std::to_string(layer);return false;}
        auto door=connectedDoor(active);
        if(!door || !IsUnityObjectAlive(door)) return false;
        uint8_t doorStatus=0;
        if(FieldByteOf(door,"<LastStatus>k__BackingField",doorStatus)
            && (doorStatus==9 || doorStatus==10 || doorStatus==11 || doorStatus==16)) {
            if(door->fields.m_bioScanAlign && IsUnityObjectAlive(door->fields.m_bioScanAlign))
                return routeTo(app::Transform_get_position(door->fields.m_bioScanAlign,NULL),nullptr,
                    "Branch: unlocked Bulkhead door");
            label="Branch: entrance unlocked; waiting for objective state";
            return false;
        }
        auto replicator=active->fields.m_stateReplicator;
        if(!replicator)return false;
        const int status=static_cast<int>(replicator->fields.m_currentState.status);
        if(status==2) {
            auto interaction=active->fields.m_intUseKeyItem;if(!interaction)return false;
            const auto id=static_cast<uint32_t>(FieldIntOf(interaction,"m_keyItemDatablockId"));
            app::Vector3 position{};std::string name;
            app::AIG_CourseNode* keyNode=nullptr;
            const auto key=FindWorldKeyById(id,position,name,&keyNode,"BULKHEAD");
            // Keep the line: without key data the controller is still the next thing to walk to.
            if(key==KeyLocation::OnGround)return routeTo(position,keyNode,"Branch: "+name);
            auto terminal=reinterpret_cast<app::LG_GenericTerminalItem*>(active->fields.m_terminalItem);
            if(!terminal||!IsUnityObjectAlive(terminal))return false;
            position=app::LG_GenericTerminalItem_get_LocatorBeaconPosition(terminal,NULL);
            return routeTo(position,app::LG_BulkheadDoorController_Core_get_SpawnNode(active,NULL),
                key==KeyLocation::Carried ? "Branch: Bulkhead DC (key in hand)" : "Branch: Bulkhead DC (needs key)",false,true);
        }
        auto scan=layer==1?active->fields.m_secondaryLayerScanHolder:active->fields.m_thirdLayerScanHolder;
        if(!scan||!IsUnityObjectAlive(scan))return false;
        return routeTo(app::Transform_get_position(scan,NULL),nullptr,"Branch: Bulkhead scan L"+std::to_string(layer));
    }

    void UpdateNavPath()
    {
        if (!G::navAssistantEnabled || !G::localPlayer)
            return;
        NavigationFrameScope frameScope;
        UpdateFineSnapshot();
        const auto dimension = G::localPlayer->fields._.m_dimensionIndex;
        const auto playerPos = G::localPlayer->fields._.m_position;
        auto playerNode = PlayerCourseNode();
        const ULONGLONG now = GetTickCount64();
        const ULONGLONG interval = static_cast<ULONGLONG>((std::max)(100, G::navUpdateIntervalMs));
        static ULONGLONG stamp = 0;
        static ULONGLONG validPathStamp = 0;
        static ULONGLONG retryStamp = 0;
        static bool previousCarry = false;
        static uintptr_t previousManualTarget = 0;
        static bool previousFineEnabled = false;
        static int selectedLayer = -1;
        static app::eDimensionIndex__Enum lastDimension = dimension;
        static std::string mainLabel, prepLabel;
        static uintptr_t mainIdentity = 0, prepIdentity = 0;
        static std::vector<app::Vector3> mainPoints, prepPoints;
        static app::LG_PowerGenerator_Core* needed = nullptr;
        static void* owner = nullptr;
        static int doors = 0, locked = 0;
        static std::string alarmInfo;
        static bool coarseSegments = false;
        static ULONGLONG lastRouteDiagnostic=0;
        static std::vector<void*> geometryPortals;
        static app::Vector3 geometryTarget{};
        static app::AIG_CourseNode* geometryPlayerNode = nullptr;
        static ULONGLONG geometryStamp = 0;
        static app::Vector3 geometryOrigin{};
        static unsigned long long geometrySequence = 0;
        // Door on the current route that still needs something before it opens.
        static PrepRequirement requirement;
        static ULONGLONG prepPoll = 0;
        static ULONGLONG prepFingerprint = 0;
        static ULONGLONG prepAttempt = 0;
        static ULONGLONG optionalPoll = 0;
        const bool dimensionChanged = dimension != lastDimension || owner != G::localPlayer
            || selectedLayer != navSelectedLayer;
        selectedLayer = navSelectedLayer;
        owner = G::localPlayer;
        std::vector<NavTarget> targets;
        app::eDimensionIndex__Enum targetDimension;
        {
            std::lock_guard<std::mutex> lock(G::navMtx);
            targets = navTargets;
            if (navManualTarget)
                for (const auto& t : navTargetHistory)
                    if (t.identity == navManualTarget
                        && std::none_of(targets.begin(), targets.end(), [&](const NavTarget& live) { return live.identity == t.identity; }))
                        targets.push_back(t);
            targetDimension = navTargetDimension;
        }
        if (targetDimension != dimension) targets.clear();
        auto same = [](const NavTarget& t, uintptr_t id, const std::string& label) {
            return id ? t.identity == id : t.label == label;
        };
        const NavTarget* previous = nullptr;
        for (const auto& t : targets)
            if (same(t, mainIdentity, mainLabel) && (!t.solved || t.identity == navManualTarget) && !t.held && t.hasNode
                && ((navManualTarget && t.identity == navManualTarget) || (!navManualTarget && t.mainObjective && t.layer == navSelectedLayer)))
                previous = &t;
        const bool invalid = !mainLabel.empty() && !previous;
        const bool powered = needed && !GeneratorNeedsPower(needed);
        bool teamCarry = false;
        for (const auto& t : targets) if (t.isCell && t.held && !t.solved) teamCarry = true;
        const bool carryChanged = teamCarry != previousCarry;
        const bool manualChanged = previousManualTarget != navManualTarget
            || previousFineEnabled != fineNavigationEnabled;
        const bool rebuild = dimensionChanged || manualChanged || powered || carryChanged || now - stamp >= interval
            || (invalid && now - retryStamp >= (std::max)(interval, static_cast<ULONGLONG>(500)));
        if (dimensionChanged || (invalid && playerNode && rebuild))
        {
            needed = nullptr; requirement = {};
            mainPoints.clear(); prepPoints.clear();
            alarmInfo.clear();
            doors = locked = 0;
            if (dimensionChanged) { mainLabel.clear(); prepLabel.clear(); }
        }
        if (rebuild && playerNode)
        {
            stamp = now;
            retryStamp = now;
            previousCarry = teamCarry;
            previousManualTarget = navManualTarget;
            previousFineEnabled = fineNavigationEnabled;
            lastDimension = dimension;

            bool mainPower = false;
            for (const auto& t : targets)
                if (t.generatorTarget && t.mainObjective && t.layer == navSelectedLayer && !t.solved)
                    mainPower = true;
            const NavTarget* chosen = nullptr;
            int bestClass = 4;
            float bestCost = FLT_MAX;
            const bool retainCurrent = previous && !mainPoints.empty() && !mainPower && !carryChanged && !manualChanged && !dimensionChanged;
            if (retainCurrent) chosen = previous;
            for (const auto& t : targets)
            {
                if (retainCurrent) break;
                if (t.label == "Exit") continue;
                if (!t.node || t.held) continue;
                if (navManualTarget)
                { if (t.identity != navManualTarget) continue; }
                else
                {
                    if (t.solved || !t.mainObjective || t.layer != navSelectedLayer) continue;
                    if (mainPower && (teamCarry ? !t.generatorTarget : !t.isCell)) continue;
                }
                std::vector<app::AIG_CourseNode*> candidateChain;
                float cost = 0;
                int category = 0;
                RouteSearchResult search = RouteSearchResult::Unknown;
                if (!FindCoursePath(playerNode, t.node, candidateChain, cost, nullptr, nullptr, true, &search))
                {
                    category = 1;
                    if (!FindCoursePath(playerNode, t.node, candidateChain, cost, nullptr, nullptr, false, &search))
                    {
                        if (search == RouteSearchResult::NoPath) continue;
                        category = 2; cost = FLT_MAX / 4;
                    }
                }
                cost += Distance3(t.position, app::AIG_CourseNode_get_Position(t.node, NULL));
                const bool retain = previous == &t;
                if (category < bestClass || (category == bestClass && (cost < bestCost
                    || (retain && cost <= bestCost * 1.1f + 2))))
                { chosen = &t; bestClass = category; bestCost = cost; }
            }
            bool pendingObjective = false;
            for (const auto& t : targets)
                if (t.label != "Exit" && t.mainObjective && t.layer == navSelectedLayer && !t.solved) pendingObjective = true;
            if (!chosen && !navManualTarget && !mainPower && !pendingObjective)
                for (const auto& t : targets)
                    if (t.label == "Exit" && t.hasNode) { chosen = &t; break; }
            if (!chosen)
            {
                mainPoints.clear(); prepPoints.clear(); mainLabel.clear(); prepLabel.clear(); needed = nullptr; requirement = {}; alarmInfo.clear();
                doors = locked = 0;
            }
            else
            {
                const bool changed = !same(*chosen, mainIdentity, mainLabel);
                if (changed || powered)
                { needed = nullptr; requirement = {}; prepIdentity = 0; prepPoints.clear(); prepLabel.clear(); }
                mainLabel = chosen->label; mainIdentity = chosen->identity;
                auto targetNode = chosen->node;
                std::vector<app::AIG_CourseNode*> chain;
                std::vector<void*> portals;
                float cost = 0;
                RouteSearchResult searchResult = RouteSearchResult::Unknown;
                const bool haveGraphPath = targetNode && FindCoursePath(playerNode, targetNode, chain, cost, &portals, nullptr, false, &searchResult);
                if (haveGraphPath)
                {
                    std::vector<app::Vector3> next{playerPos};
                    doors = locked = 0;
                    alarmInfo.clear();
                    for (size_t k = 1; k < chain.size(); ++k)
                    {
                        auto portal = portals[k];
                        const auto alarm = PortalAlarmInfo(portal);
                        if (alarmInfo.empty() || alarm.find("Persistent") == 0)
                            if (!alarm.empty()) alarmInfo = alarm;
                        app::Vector3 point;
                        if (!FieldBoolOf(portal, "m_hasPosition") || !FieldVector3Of(portal, "m_position", point))
                            point = app::AIG_CourseNode_get_Position(chain[k], NULL);
                        next.push_back(point);
                        bool breakable = true;
                        const int status = DoorStatusOf(portal, breakable);
                        if (status >= 0) { ++doors; if (ClassifyPortal(portal) == DoorRouteState::Prerequisite) ++locked; }
                        if (!requirement.portal && HasPrepAction(ClassifyPortal(portal)))
                        {
                            requirement = ReadPrepRequirement(portal, app::AIG_CourseNode_get_Position(chain[k-1], NULL));
                            requirement.approachNode = chain[k-1];
                            needed = requirement.generator;
                        }
                    }
                    next.push_back(chosen->position);
                    const bool sameGeometry = !changed && !manualChanged && geometryPlayerNode == playerNode
                        && geometryPortals == portals && Distance3(geometryTarget,chosen->position)<0.05f
                        && now-geometryStamp<1000 && Distance3(geometryOrigin,playerPos)<0.5f && mainPoints.size()>=2;


                    if (sameGeometry) next=mainPoints;
                    else {
                        coarseSegments = false;
                        if (!fineNavigationEnabled || !FindFineRoute(playerNode,targetNode,playerPos,chosen->position,next)) {
                            // A prerequisite earlier in the route must not veto a complete
                            // walking corridor inside the later rooms. Preserve its prefix.
                            size_t suffixStart=0;
                            for(size_t i=1;i<portals.size();++i)
                                if(ClassifyPortal(portals[i])!=DoorRouteState::Passable) suffixStart=i;
                            std::vector<app::Vector3> suffix{next[suffixStart]};
                            if(AppendWalkPath(next[suffixStart],chosen->position,suffix,false)) {
                                if(Distance3(suffix.back(),chosen->position)>0.05f) suffix.push_back(chosen->position);
                                std::vector<app::Vector3> prefix(next.begin(),next.begin()+suffixStart+1);
                                const bool prefixComplete=prefix.size()<2 || RefineWalkPolyline(prefix,true);
                                prefix.insert(prefix.end(),suffix.begin()+1,suffix.end());
                                next=std::move(prefix);coarseSegments=!prefixComplete;
                            } else coarseSegments = !RefineWalkPolyline(next, true);
                        }
                        geometryPortals=portals;geometryTarget=chosen->position;geometryPlayerNode=playerNode;geometryStamp=now;geometryOrigin=playerPos;
                        ++geometrySequence;
                    }
                    // Do not discard the first NavMesh corner just because it is near the player.
                    mainPoints = std::move(next);
                    validPathStamp = now;
                    if(coarseSegments && now-lastRouteDiagnostic>3000){
                        lastRouteDiagnostic=now;std::string line="NavCoarse: target="+chosen->label+" playerNode="+std::to_string(reinterpret_cast<uintptr_t>(playerNode));
                        for(size_t i=1;i<portals.size();++i){bool breakable=false;app::Vector3 portalPoint{};FieldVector3Of(portals[i],"m_position",portalPoint);
                            line+=" [portal="+std::to_string(reinterpret_cast<uintptr_t>(portals[i]))+" status="+std::to_string(DoorStatusOf(portals[i],breakable))+" y="+std::to_string(portalPoint.y)+"]";}
                        il2cppi_log_write(line);
                    }
                }
                else
                {
                    // A sampled node with no graph route is unreachable, not a straight-line path.
                    if (searchResult == RouteSearchResult::NoPath || changed || now - validPathStamp > 750) mainPoints.clear();
                    doors = locked = 0;
                }


            }
        }
        // Keep prerequisite identity across node changes; retire only the satisfied condition.
        if (requirement.portal && !HasPrepAction(ClassifyPortal(requirement.portal)))
        {
            bool breakable=false;
            il2cppi_log_write("PrepResolved: portal="+std::to_string(reinterpret_cast<uintptr_t>(requirement.portal))
                +" status="+std::to_string(DoorStatusOf(requirement.portal,breakable))+" scanSolved="+(ScanSolved(requirement.portal)?"1":"0"));
            requirement = {}; needed = nullptr; prepPoints.clear(); prepLabel.clear();
        }
        if (playerNode && now - prepPoll >= 100)
        {
            prepPoll = now;
            ULONGLONG fingerprint = reinterpret_cast<uintptr_t>(requirement.portal);
            for (const auto& t : targets)
                if (t.isCell) fingerprint ^= (t.identity * 31) + (t.held ? 7 : 0) + (t.solved ? 13 : 0);
            if (requirement.key)
            {
                app::Vector3 pos{}; std::string name;
                fingerprint ^= static_cast<ULONGLONG>(FindWorldKeyById(requirement.key, pos, name)) << 4;
            }
            if (requirement.portal && (rebuild || fingerprint != prepFingerprint
                || (prepPoints.empty() && now - prepAttempt >= 1000)))
            {
                std::unordered_set<void*> visiting;
                std::vector<app::Vector3> next; std::string label;
                prepAttempt = now;
                prepHasCoarseSegments = false;
                ResolvePrep(dimension, playerNode, requirement, targets, next, label, visiting);
                if (prepHasCoarseSegments && !next.empty()) label += " [course segments: local path unverified]";
                prepPoints = std::move(next); prepLabel = label;
                prepFingerprint = fingerprint;
            }
            else if (!requirement.portal) { prepPoints.clear(); prepLabel.clear(); }
        }
        static std::array<app::LG_BulkheadDoorController_Core*, 2> branchDCs{};
        static std::array<BranchRouteDisplay, 2> branchPlans;
        static void* branchPlayer = nullptr;
        static auto branchDimension = dimension;
        const bool resetBranches = branchPlayer != G::localPlayer || branchDimension != dimension;
        if (resetBranches) {
            branchPlayer=G::localPlayer; branchDimension=dimension;
            branchDCs={}; branchPlans={}; optionalPoll=0;
        }
        if (playerNode && now - optionalPoll >= (std::max)(interval,static_cast<ULONGLONG>(500)))
        {
            optionalPoll=now;
            for (int layer=1; layer<=2; ++layer) {
                auto& plan=branchPlans[layer-1];
                plan={};
                if (!navParallelBranches && navBranchLayer!=layer) continue;
                PrepRequirement nextRequirement{};
                auto branchTargets=targets;
                {
                    std::lock_guard<std::mutex> lock(G::navMtx);
                    for(const auto& t:navTargetHistory)
                        if(t.layer==layer && t.identity==branchManualTargets[layer-1]
                            && std::none_of(branchTargets.begin(),branchTargets.end(),[&](const NavTarget& live){return live.identity==t.identity;}))
                            branchTargets.push_back(t);
                }
                ResolveNearbyBulkhead(dimension,playerNode,branchDCs[layer-1],branchTargets,
                    plan.points,plan.label,nextRequirement,layer,plan.objective);
                if (nextRequirement.portal) {
                    std::unordered_set<void*> visiting;
                    prepHasCoarseSegments=false;
                    ResolvePrep(dimension,playerNode,nextRequirement,targets,plan.prepPoints,plan.prepLabel,visiting);
                    if(prepHasCoarseSegments && !plan.prepPoints.empty()) plan.prepLabel+=" [course segments: local path unverified]";
                }
                static std::array<std::string,2> lastDecision;
                const auto decision="layer="+std::to_string(layer)+" objective="+std::to_string(plan.objective)
                    +" target="+plan.label+" prep="+plan.prepLabel+" dc="+std::to_string(reinterpret_cast<uintptr_t>(branchDCs[layer-1]));
                if(lastDecision[layer-1]!=decision) {
                    lastDecision[layer-1]=decision;
                    il2cppi_log_write("RouteDecision: "+decision);
                }
            }
        }
        if (!playerNode && now - validPathStamp > 750)
        {
            mainPoints.clear(); prepPoints.clear(); branchPlans={};
        }
        auto advance = [&](std::vector<app::Vector3>& points) {
            if (points.empty()) return 0.0f;
            points.front() = playerPos;
            // Consume the leading anchor when the player stands on it, or when the player has already walked
            // past it and is on the following leg. The second rule matters for the prep route: its course
            // anchors come from portal positions and can sit slightly off the walkable surface, so the
            // 0.25 m rule alone never fires and the head of the line becomes a straight cut through walls.
            while (points.size() > 2)
            {
                const float leadDistance = Distance3(points[1], playerPos);
                bool consumed = leadDistance < 0.25f;
                if (!consumed && leadDistance > Distance3(points[2], playerPos))
                {
                    const app::Vector3 a = points[1], b = points[2];
                    const float leg = Distance3(a, b);
                    if (leg > 0.01f)
                    {
                        const app::Vector3 dir{ (b.x-a.x)/leg, (b.y-a.y)/leg, (b.z-a.z)/leg };
                        const app::Vector3 rel{ playerPos.x-a.x, playerPos.y-a.y, playerPos.z-a.z };
                        const float along = rel.x*dir.x + rel.y*dir.y + rel.z*dir.z;
                        const float perpSq = rel.x*rel.x + rel.y*rel.y + rel.z*rel.z - along*along;
                        // Beyond the anchor and still beside the following leg: the anchor is behind us.
                        consumed = along > 0.5f && perpSq < 9.0f;
                    }
                }
                if (!consumed)
                    break;
                if (G::espDiagnostic)
                    il2cppi_log_write("NavConsume: point=(" + std::to_string(points[1].x) + "," +
                        std::to_string(points[1].y) + "," + std::to_string(points[1].z) +
                        ") lead=" + std::to_string(leadDistance));
                points.erase(points.begin() + 1);
            }
            return WalkPolylineLength(points);
        };
        // One line per change, so a prep route that goes to the wrong place is visible immediately.
        static std::string s_lastPrepLog;
        if (prepLabel != s_lastPrepLog)
        {
            s_lastPrepLog = prepLabel;
            il2cppi_log_write("Prep: " + (prepLabel.empty() ? std::string("(none)") : prepLabel)
                +" portal="+std::to_string(reinterpret_cast<uintptr_t>(requirement.portal)));
        }

        const float length = advance(mainPoints), prepLength = advance(prepPoints);
        for(auto& plan:branchPlans) {
            plan.length=advance(plan.points);
            plan.prepLength=advance(plan.prepPoints);
        }
        std::lock_guard<std::mutex> lock(G::navMtx);
        const auto selectedState=std::find_if(targets.begin(),targets.end(),[&](const NavTarget& t){return t.identity==mainIdentity;});
        const bool selectedDone=navManualTarget && selectedState!=targets.end() && selectedState->solved;
        navPathPoints = mainPoints; navPathLabel = mainLabel + (selectedDone ? " [DONE]" : "") + (coarseSegments ? " [course segments: local path unverified]" : "") + (alarmInfo.empty() ? "" : " [" + alarmInfo + "]"); navPathLength = length;
        navGeometrySequence = geometrySequence; navGeometryOrigin = geometryOrigin; navGeometryPointCount = mainPoints.size();
        navPathDoors = doors; navPathLockedDoors = locked;
        navPrepPathPoints = prepPoints; navPrepPathLabel = prepLabel; navPrepPathLength = prepLength;
        branchRoutes=branchPlans;
        // Legacy display slot is retired: the renderer consumes the two independent plans.
        bulkheadPathPoints.clear(); bulkheadPathLabel.clear(); bulkheadPathLength=0;
    }

    static void CollectDataBlock(void* block, int layer, int chain, bool chained, std::vector<ObjectiveInfo>& out)
    {
        if (!block)
            return;
        ObjectiveInfo info{};
        info.layer = layer;
        info.chain = chain;
        info.chained = chained;
        info.type = FieldIntOf(block, "<Type>k__BackingField");
        info.typeName = ObjectiveTypeName(info.type);
        info.text = BlockText(block);
        out.push_back(std::move(info));
    }

    void UpdateObjectives()
    {
        static ULONGLONG s_lastRun = 0;
        const ULONGLONG now = GetTickCount64();
        if (now - s_lastRun < 1000)
            return;
        s_lastRun = now;

        std::vector<ObjectiveInfo> result;
        std::string classLog;
        auto managerClass = FindGameClass("WardenObjectiveManager", classLog);
        bool managerOk = false;

        if (managerClass)
        {
            auto currentField = reinterpret_cast<FieldInfo*>(il2cpp_class_get_field_from_name(managerClass, "Current"));
            if (currentField)
            {
                void* manager = nullptr;
                il2cpp_field_static_get_value(currentField, &manager);
                managerOk = manager != nullptr;

                if (manager)
                {
                    if(G::espDiagnostic) {
                        auto typed=reinterpret_cast<app::WardenObjectiveManager*>(manager);
                        std::string summary;
                        for(int layer=0;layer<3;++layer) {
                            const auto kind=static_cast<app::LG_LayerType__Enum>(layer);
                            summary+=" [L"+std::to_string(layer)+" current="+std::to_string(app::WardenObjectiveManager_GetCurrentChainIndex(kind,NULL))
                                +" count="+std::to_string(app::WardenObjectiveManager_GetWardenObjectiveCountForLayer(kind,NULL))
                                +" last="+std::to_string(app::WardenObjectiveManager_GetLastChainIndex(kind,NULL));
                            if(typed->fields.m_stateReplicator) {
                                const auto& st=typed->fields.m_stateReplicator->fields.m_currentState;
                                summary+=" status="+std::to_string(layer==0?static_cast<int>(st.main_status):layer==1?static_cast<int>(st.second_status):static_cast<int>(st.third_status));
                                summary+=" sub="+std::to_string(layer==0?static_cast<int>(st.main_subObj):layer==1?static_cast<int>(st.second_subObj):static_cast<int>(st.third_subObj));
                            }
                            summary+="]";
                        }
                        static std::string previousState;
                        if(previousState!=summary) {previousState=summary;il2cppi_log_write("ObjectiveState:"+summary);}
                        std::string catalog;
                        ForEachDictEntry(FieldPtrOf(manager,"m_chainedWardenObjectives"),[&](uint8_t* entry) {
                            const int layer=entry[8]; auto list=*reinterpret_cast<void**>(entry+16);
                            for(int i=0;i<ListSizeOf(list)&&i<64;++i) {
                                auto data=ListItemOf(list,i);
                                catalog+=" [L"+std::to_string(layer)+" #"+std::to_string(i)
                                    +" id="+std::to_string(FieldIntOf(data,"persistentID"))
                                    +" type="+std::to_string(FieldIntOf(data,"<Type>k__BackingField"))+"]";
                            }
                        });
                        static std::string previousCatalog;
                        if(catalog!=previousCatalog) {previousCatalog=catalog;il2cppi_log_write("ObjectiveCatalog:"+catalog);}
                        auto progression=FieldPtrOf(manager,"<ProgressionObjectiveManager>k__BackingField");
                        auto list=FieldPtrOf(progression,"m_allProgressionObjectives");
                        std::string stages;
                        for(int i=0;i<ListSizeOf(list)&&i<256;++i) {
                            auto item=ListItemOf(list,i);if(!item)continue;
                            auto klass=il2cpp_object_get_class(reinterpret_cast<Il2CppObject*>(item));
                            const char* name=klass?il2cpp_class_get_name(klass):nullptr;
                            stages+=" [type="+std::string(name?name:"unknown")+" sync="+std::to_string(FieldIntOf(item,"<SyncID>k__BackingField"))
                                +" state="+std::to_string(FieldIntOf(item,"<CurrentStateIndex>k__BackingField"))
                                +" started="+std::to_string(FieldBoolOf(item,"<IsStarted>k__BackingField"))
                                +" finished="+std::to_string(FieldBoolOf(item,"<IsFinished>k__BackingField"))
                                +" hidden="+std::to_string(FieldBoolOf(item,"<IsHidden>k__BackingField"))+"]";
                        }
                        static std::string previousStages;
                        if(stages!=previousStages) {previousStages=stages;il2cppi_log_write("ProgressionState:"+stages);}
                    }

                    ForEachDictEntry(FieldPtrOf(manager, "m_activeWardenObjectives"), [&](uint8_t* entry) {
                        const int layer = *reinterpret_cast<uint8_t*>(entry + 8);
                        CollectDataBlock(*reinterpret_cast<void**>(entry + 16), layer, -1, false, result);
                    });

                    ForEachDictEntry(FieldPtrOf(manager, "m_chainedWardenObjectives"), [&](uint8_t* entry) {
                        const int layer = *reinterpret_cast<uint8_t*>(entry + 8);
                        auto list = *reinterpret_cast<void**>(entry + 16);
                        const int32_t size = ListSizeOf(list);
                        for (int32_t i = 0; i < size && i < 32; i++)
                            CollectDataBlock(ListItemOf(list, i), layer, i, true, result);
                    });
                }
            }
        }

        std::sort(result.begin(), result.end(), [](const ObjectiveInfo& a, const ObjectiveInfo& b) {
            if (a.layer != b.layer) return a.layer < b.layer;
            if (a.chain != b.chain) return a.chain < b.chain;
            return a.type < b.type;
        });

        {
            std::lock_guard<std::mutex> lock(objMtx);
            objectiveInfos = result;
            std::string signature;
            for (const auto& info : result)
                signature += std::to_string(info.layer) + ":" + std::to_string(info.chain) + ":" +
                             std::to_string(info.type) + "|";
            espObjectiveSignature = signature;
        }

        std::string signature;
        for (const auto& info : result)
            signature += std::to_string(info.layer) + "/" + std::to_string(info.chain) + "/" + std::to_string(info.type) + ";";
        static std::string s_lastSignature = "\x01";
        if (signature != s_lastSignature)
        {
            s_lastSignature = signature;
            std::string line = "ObjectivesDebug: manager=" + std::to_string(managerOk ? 1 : 0) +
                               " count=" + std::to_string(result.size());
            int shown = 0;
            for (const auto& info : result)
            {
                if (shown++ >= 4)
                    break;
                line += " [L" + std::to_string(info.layer) + (info.chained ? "#" + std::to_string(info.chain) : "") +
                        " " + info.typeName + "]";
            }
            if (result.empty())
                line += " (empty)";
            il2cppi_log_write(line);
        }
    }

    void Rescan()
    {
        std::string log = "Rescan:";
        ProbeIl2Cpp(log);

        RescanList<app::ConsumablePickup_Core, WorldPickupItem>("ConsumablePickup_Core",
            G::worldItemsMtx, worldItems, [](app::ConsumablePickup_Core* c) {
                return WorldPickupItem(reinterpret_cast<app::LG_PickupItem_Sync*>(c->fields.m_sync));
            }, log);

        RescanList<app::GenericSmallPickupItem_Core, WorldGenericItem>("GenericSmallPickupItem_Core",
            G::worldGenericMtx, worldGenerics, [](app::GenericSmallPickupItem_Core* c) {
                return WorldGenericItem(c);
            }, log);

        RescanList<app::ResourcePackPickup, WorldResourceItem>("ResourcePackPickup",
            G::worldResourcePackMtx, worldResourcePacks, [](app::ResourcePackPickup* c) {
                return WorldResourceItem(c);
            }, log);

        RescanList<app::CarryItemPickup_Core, WorldCarryItem>("CarryItemPickup_Core",
            G::worldCarryMtx, worldCarryItems, [](app::CarryItemPickup_Core* c) {
                return WorldCarryItem(c);
            }, log);

        RescanList<app::KeyItemPickup_Core, WorldKeyItem>("KeyItemPickup_Core",
            G::worldKeyMtx, worldKeys, [](app::KeyItemPickup_Core* c) {
                return WorldKeyItem(c);
            }, log);

        RescanList<app::ArtifactPickup_Core, WorldArtifactItem>("ArtifactPickup_Core",
            G::worldArtifMtx, worldArtifacts, [](app::ArtifactPickup_Core* c) {
                return WorldArtifactItem(c);
            }, log);

        RescanList<app::LG_HSU, WorldHSUItem>("LG_HSU",
            G::worldHSUMtx, worldHSUItems, [](app::LG_HSU* c) {
                return WorldHSUItem(c);
            }, log);

        RescanList<app::LG_BulkheadDoorController_Core, WorldBulkheadDC>("LG_BulkheadDoorController_Core",
            G::worldBulkheadMtx, worldBulkheadDCs, [](app::LG_BulkheadDoorController_Core* c) {
                return WorldBulkheadDC(c);
            }, log);

        RescanList<app::LG_ComputerTerminal, WorldTerminalItem>("LG_ComputerTerminal",
            G::worldTerminalsMtx, worldTerminals, [](app::LG_ComputerTerminal* c) {
                return WorldTerminalItem(c);
            }, log);

        RescanList<app::LG_PowerGeneratorCluster, WorldGeneratorClusterRef>("LG_PowerGeneratorCluster",
            G::worldGeneratorMtx, worldGeneratorClusters, [](app::LG_PowerGeneratorCluster* c) {
                return WorldGeneratorClusterRef(c);
            }, log);

        RescanList<app::LG_PowerGenerator_Core, WorldGeneratorCoreRef>("LG_PowerGenerator_Core",
            G::worldGeneratorMtx, worldGenerators, [](app::LG_PowerGenerator_Core* core) {
                return WorldGeneratorCoreRef(core);
            }, log);

        if (worldGeneratorClusters.empty() && worldGenerators.empty())
            LogClassesMatching("Generator", log, 12);
        if (worldBulkheadDCs.empty())
            LogClassesMatching("Bulkhead", log, 14);

        il2cppi_log_write(log);
    }

    // Mid-level injection: a one-shot Rescan only sees what already existed at inject time. Cells spawn
    // when a cell objective starts, generator clusters and terminals when their zone builds - none of
    // those are picked up afterwards, which is why a manual Rescan was needed every time.
    // This sweeps one dynamic type per tick so they appear on their own: full cycle is six steps.
    // Scans one dynamic world type and returns how many objects the list holds afterwards. The list of
    // types mirrors Rescan(); keeping it in one place means the periodic sweep can never silently skip a
    // type the way the previous six-type version skipped bulkhead controllers and small pickups.
    static int ScanWorldType(int type, std::string& log)
    {
        switch (type)
        {
        case 0:
            RescanList<app::ConsumablePickup_Core, WorldPickupItem>("ConsumablePickup_Core",
                G::worldItemsMtx, worldItems,
                [](app::ConsumablePickup_Core* c) { return WorldPickupItem(reinterpret_cast<app::LG_PickupItem_Sync*>(c->fields.m_sync)); }, log);
            { std::lock_guard<std::mutex> lk(G::worldItemsMtx); return static_cast<int>(worldItems.size()); }
        case 1:
            RescanList<app::GenericSmallPickupItem_Core, WorldGenericItem>("GenericSmallPickupItem_Core",
                G::worldGenericMtx, worldGenerics,
                [](app::GenericSmallPickupItem_Core* c) { return WorldGenericItem(c); }, log);
            { std::lock_guard<std::mutex> lk(G::worldGenericMtx); return static_cast<int>(worldGenerics.size()); }
        case 2:
            RescanList<app::ResourcePackPickup, WorldResourceItem>("ResourcePackPickup",
                G::worldResourcePackMtx, worldResourcePacks,
                [](app::ResourcePackPickup* c) { return WorldResourceItem(c); }, log);
            { std::lock_guard<std::mutex> lk(G::worldResourcePackMtx); return static_cast<int>(worldResourcePacks.size()); }
        case 3:
            RescanList<app::CarryItemPickup_Core, WorldCarryItem>("CarryItemPickup_Core",
                G::worldCarryMtx, worldCarryItems,
                [](app::CarryItemPickup_Core* c) { return WorldCarryItem(c); }, log);
            { std::lock_guard<std::mutex> lk(G::worldCarryMtx); return static_cast<int>(worldCarryItems.size()); }
        case 4:
            RescanList<app::KeyItemPickup_Core, WorldKeyItem>("KeyItemPickup_Core",
                G::worldKeyMtx, worldKeys,
                [](app::KeyItemPickup_Core* c) { return WorldKeyItem(c); }, log);
            { std::lock_guard<std::mutex> lk(G::worldKeyMtx); return static_cast<int>(worldKeys.size()); }
        case 5:
            RescanList<app::ArtifactPickup_Core, WorldArtifactItem>("ArtifactPickup_Core",
                G::worldArtifMtx, worldArtifacts,
                [](app::ArtifactPickup_Core* c) { return WorldArtifactItem(c); }, log);
            { std::lock_guard<std::mutex> lk(G::worldArtifMtx); return static_cast<int>(worldArtifacts.size()); }
        case 6:
            RescanList<app::LG_HSU, WorldHSUItem>("LG_HSU",
                G::worldHSUMtx, worldHSUItems,
                [](app::LG_HSU* c) { return WorldHSUItem(c); }, log);
            { std::lock_guard<std::mutex> lk(G::worldHSUMtx); return static_cast<int>(worldHSUItems.size()); }
        case 7:
            RescanList<app::LG_BulkheadDoorController_Core, WorldBulkheadDC>("LG_BulkheadDoorController_Core",
                G::worldBulkheadMtx, worldBulkheadDCs,
                [](app::LG_BulkheadDoorController_Core* c) { return WorldBulkheadDC(c); }, log);
            { std::lock_guard<std::mutex> lk(G::worldBulkheadMtx); return static_cast<int>(worldBulkheadDCs.size()); }
        case 8:
            RescanList<app::LG_ComputerTerminal, WorldTerminalItem>("LG_ComputerTerminal",
                G::worldTerminalsMtx, worldTerminals,
                [](app::LG_ComputerTerminal* c) { return WorldTerminalItem(c); }, log);
            { std::lock_guard<std::mutex> lk(G::worldTerminalsMtx); return static_cast<int>(worldTerminals.size()); }
        case 9:
            RescanList<app::LG_PowerGeneratorCluster, WorldGeneratorClusterRef>("LG_PowerGeneratorCluster",
                G::worldGeneratorMtx, worldGeneratorClusters,
                [](app::LG_PowerGeneratorCluster* c) { return WorldGeneratorClusterRef(c); }, log);
            { std::lock_guard<std::mutex> lk(G::worldGeneratorMtx); return static_cast<int>(worldGeneratorClusters.size()); }
        default:
            RescanList<app::LG_PowerGenerator_Core, WorldGeneratorCoreRef>("LG_PowerGenerator_Core",
                G::worldGeneratorMtx, worldGenerators,
                [](app::LG_PowerGenerator_Core* core) { return WorldGeneratorCoreRef(core); }, log);
            { std::lock_guard<std::mutex> lk(G::worldGeneratorMtx); return static_cast<int>(worldGenerators.size()); }
        }
    }

    namespace
    {
        constexpr int kWorldScanTypes = 11;
        constexpr ULONGLONG kWorldScanFastMs = 400;      // during the initial/objective pass
        constexpr ULONGLONG kWorldScanSlowMs = 1500;     // steady state: one type per 1.5 s, 11 types ~16 s
        const char* const kWorldScanNames[kWorldScanTypes] = {
            "ConsumablePickup_Core", "GenericSmallPickupItem_Core", "ResourcePackPickup",
            "CarryItemPickup_Core", "KeyItemPickup_Core", "ArtifactPickup_Core",
            "LG_HSU", "LG_BulkheadDoorController_Core", "LG_ComputerTerminal",
            "LG_PowerGeneratorCluster", "LG_PowerGenerator_Core" };
    }

    // One line per level: how many generator objects exist, how many resolve to a position, and their keys.
    // A generator the ESP cannot draw is otherwise indistinguishable from one that was never scanned.
    static void LogGeneratorDiagnostics()
    {
        static void* s_lastPlayer = nullptr;
        static auto s_lastDimension = static_cast<app::eDimensionIndex__Enum>(-1);
        if (!G::localPlayer)
            return;
        const auto dimension = G::localPlayer->fields._.m_dimensionIndex;
        if (s_lastPlayer == G::localPlayer && s_lastDimension == dimension)
            return;
        s_lastPlayer = G::localPlayer;
        s_lastDimension = dimension;

        int clusters = 0, cores = 0, positioned = 0;
        std::string keys;
        {
            std::lock_guard<std::mutex> lk(G::worldGeneratorMtx);
            clusters = static_cast<int>(worldGeneratorClusters.size());
            cores = static_cast<int>(worldGenerators.size());
            for (auto& entry : worldGenerators)
            {
                app::Vector3 position;
                if (!entry.core || !entry.alive())
                    continue;
                if (GetGeneratorCorePosition(entry.core, position))
                    ++positioned;
                if (keys.size() < 120)
                {
                    std::string key = il2cppi_to_string(entry.core->fields.m_itemKey);
                    if (!key.empty())
                        keys += (keys.empty() ? "" : ",") + key;
                }
            }
        }
        il2cppi_log_write("GenDiag: clusters=" + std::to_string(clusters) + " cores=" + std::to_string(cores) +
                          " positioned=" + std::to_string(positioned) + " keys=[" + keys + "]");
    }

    namespace {
        bool observedGeneration = false;
        bool generationChanged = false;
    }

    void ObserveWorldGeneration(app::eGameStateName__Enum state)
    {
        if (state == app::eGameStateName__Enum::Generating) {
            observedGeneration = true;
            generationChanged = true;
        } else if (state < app::eGameStateName__Enum::Generating) {
            observedGeneration = false;
            generationChanged = true;
        }
    }

    void UpdateWorldScan()
    {
        static int attempts = 0;
        static ULONGLONG due = 0;
        static bool complete = false;
        if (!G::localPlayer) return;
        // Budget belongs to the world, not player/Dimension; moving or respawning
        // must never start another full-scene scan cycle.
        if (generationChanged) {
            attempts=0; due=0; complete=false; generationChanged=false;
        }
        if (complete) return;
        if (app::GameStateManager_get_CurrentStateName(NULL) != app::eGameStateName__Enum::InLevel
            || !app::LG_Factory_get_BuildDone(NULL) || app::Global_get_IsGenerating(NULL)) return;
        if (observedGeneration) {
            // Setup/OnBuildDone hooks collected objects during generation, including standalone cores.
            complete=true;
            il2cppi_log_write("WorldDiscovery: source=spawn-hooks factoryReady=1");
            LogGeneratorDiagnostics();
            return;
        }
        if (GetTickCount64()<due) return;
        const auto started=std::chrono::steady_clock::now();
        Rescan();
        ++attempts;
        bool anchorsPresent;
        { std::lock_guard<std::mutex> lock(G::worldTerminalsMtx);
            anchorsPresent=!worldTerminals.empty(); }
        // Do not retry because a map legitimately has no generator/cluster/pickup category.
        complete=anchorsPresent || attempts>=5;
        due=GetTickCount64()+2000;
        const auto ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-started).count();
        il2cppi_log_write("WorldDiscovery: source=late-injection attempt="+std::to_string(attempts)
            +" anchors="+std::to_string(anchorsPresent)+" done="+std::to_string(complete)+" ms="+std::to_string(ms));
        if(complete) LogGeneratorDiagnostics();
    }

    void Init()
    {
        for (auto it = espItems.begin(); it != espItems.end(); ++it)
        {
            WorldESPItem* temp = new WorldESPItem();
            espItemsMap.insert(std::pair<std::string, WorldESPItem*>((*it).first, temp));

            espItemsReverse.insert(std::pair<std::string, std::string>((*it).second, (*it).first));
        }
    }

    void UpdateInput()
    {
        worldESPToggleKey.handleToggle();
        enemyESP.toggleKey.handleToggle();
    }
}
