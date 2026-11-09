#include "esp.h"
#include "helpers.h"
#include <cstring>

namespace ESP
{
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
        "Enemies", "Player", "AIGraph", "SNetwork", "Localization", "AssetShards"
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
        auto& api = GetDirectIl2Cpp(log);
        auto klass = FindGameClass(className, log);
        if (!klass || !api.ok)
            return nullptr;
        auto type = api.class_get_type(klass);
        if (!type)
            return nullptr;
        return reinterpret_cast<app::Type*>(api.type_get_object(type));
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

        // Never wipe a list because a scan came back empty.
        if (found == 0)
            return;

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

    // Objective items are the ones the game marks with m_isWardenObjective (HSU, generators, carry
    // items); each carries its own solved flag, so no objective data blocks are needed.
    // Throttled on purpose: GetDistanceBetweenToNodes runs a graph search, and doing that per target
    // per frame is what made this expensive on a slow machine. Recompute only when the player's
    // course node changed or every 400ms.
    void UpdateNavAssistant()
    {
        if (!G::navAssistantEnabled || !G::localPlayer)
            return;

        const auto dimension = G::localPlayer->fields._.m_dimensionIndex;
        app::AIG_CourseNode* playerNode = nullptr;
        const bool playerNodeOk =
            app::AIG_CourseNode_TryGetCourseNode(dimension, G::localPlayer->fields._.m_position, 8.0f, &playerNode, NULL)
            && playerNode != nullptr;

        static app::AIG_CourseNode* s_lastPlayerNode = nullptr;
        static ULONGLONG s_lastRun = 0;
        static bool s_loggedMissingNode = false;
        const ULONGLONG now = GetTickCount64();

        if (!playerNodeOk && !s_loggedMissingNode)
        {
            s_loggedMissingNode = true;
            il2cppi_log_write("NavAssist: player course node not found");
        }

        const ULONGLONG interval = (ULONGLONG)(G::navUpdateIntervalMs < 0 ? 0 : G::navUpdateIntervalMs);
        const bool nodeChanged = (playerNode != s_lastPlayerNode);
        if (interval > 0 && !nodeChanged && now - s_lastRun < interval)
            return;
        s_lastRun = now;
        s_lastPlayerNode = playerNode;

        std::vector<NavTarget> targets;

        auto addTarget = [&](const char* kind, const std::string& key, int32_t serial,
                             const app::Vector3& position, bool solved) {
            NavTarget target{};
            target.label = kind;
            if (!key.empty())
                target.label += " " + key;
            if (serial > 0)
                target.label += " #" + std::to_string(serial);
            target.position = position;
            target.solved = solved;
            target.hasNode = false;
            target.nodeDistance = -1;

            if (playerNodeOk)
            {
                app::AIG_CourseNode* node = nullptr;
                if (app::AIG_CourseNode_TryGetCourseNode(dimension, position, 8.0f, &node, NULL) && node)
                {
                    target.hasNode = true;
                    target.nodeDistance = app::AIG_CourseGraph_GetDistanceBetweenToNodes(playerNode, node, NULL);
                }
            }
            targets.push_back(std::move(target));
        };

        {
            std::lock_guard<std::mutex> lock(G::worldHSUMtx);
            for (auto& item : worldHSUItems)
            {
                if (!item.alive() || !item.hsuItem || !item.hsuItem->fields.m_isWardenObjective)
                    continue;
                addTarget("HSU", il2cppi_to_string(item.hsuItem->fields.m_itemKey),
                    item.hsuItem->fields.m_serialNumber, item.position,
                    item.hsuItem->fields._ObjectiveItemSolved_k__BackingField);
            }
        }

        {
            std::lock_guard<std::mutex> lock(G::worldCarryMtx);
            for (auto& item : worldCarryItems)
            {
                if (!item.alive() || !item.carryItem || !item.carryItem->fields.m_isWardenObjective)
                    continue;
                addTarget("Carry", il2cppi_to_string(item.carryItem->fields.m_itemKey),
                    item.carryItem->fields.m_serialNumber, item.state.placement.position,
                    item.carryItem->fields._ObjectiveItemSolved_k__BackingField);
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
                    if (!generator || !generator->fields.m_isWardenObjective)
                        continue;
                    app::Vector3 position;
                    if (!GetGeneratorPosition(cluster, generator, i, position))
                        continue;
                    addTarget("Generator", il2cppi_to_string(generator->fields.m_itemKey),
                        generator->fields.m_serialNumber, position,
                        generator->fields._ObjectiveItemSolved_k__BackingField);
                }
            }
            for (auto& coreRef : worldGenerators)
            {
                auto core = coreRef.core;
                if (!core || !coreRef.alive() || !core->fields.m_isWardenObjective)
                    continue;
                app::Vector3 position;
                if (!GetGeneratorCorePosition(core, position))
                    continue;
                addTarget("Generator", il2cppi_to_string(core->fields.m_itemKey),
                    core->fields.m_serialNumber, position,
                    core->fields._ObjectiveItemSolved_k__BackingField);
            }
        }

        // The exit is an ElevatorShaftLanding; its security scan align is the actual walk-to point.
        {
            std::string log;
            auto type = FindType("ElevatorShaftLanding", log);
            if (type)
            {
                auto objects = app::Object_1_FindObjectsOfType(type, NULL);
                if (objects)
                {
                    for (uint32_t i = 0; i < objects->max_length; i++)
                    {
                        auto landing = reinterpret_cast<app::ElevatorShaftLanding*>(objects->vector[i]);
                        if (!landing || !landing->fields.m_securityScanAlign)
                            continue;
                        const app::Vector3 position =
                            app::Transform_get_position(landing->fields.m_securityScanAlign, NULL);
                        if (position.x == 0.0f && position.y == 0.0f && position.z == 0.0f)
                            continue;
                        addTarget("Exit", "", 0, position, false);
                    }
                }
            }
        }

        std::lock_guard<std::mutex> lock(G::navMtx);
        navTargets = std::move(targets);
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
