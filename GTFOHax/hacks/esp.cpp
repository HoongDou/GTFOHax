#include "esp.h"
#include "helpers.h"
#include <cstring>
#include <unordered_map>
#include <functional>
#include <algorithm>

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

    // ---- runtime field helpers: ask il2cpp for offsets instead of compiling them in ----
    static FieldInfo* FieldOf(void* object, const char* fieldName)
    {
        if (!object)
            return nullptr;
        auto klass = il2cpp_object_get_class(reinterpret_cast<Il2CppObject*>(object));
        if (!klass)
            return nullptr;
        return reinterpret_cast<FieldInfo*>(il2cpp_class_get_field_from_name(klass, fieldName));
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

    // Dijkstra is overkill here: the course graph is small and unweighted in hops, so a breadth first
    // walk from the player node with the real segment lengths summed afterwards is both cheaper and
    // simpler. Rebuilt only when the target changes or the player changes node.
    void UpdateNavPath()
    {
        if (!G::navAssistantEnabled || !G::localPlayer)
            return;

        static ULONGLONG s_lastRun = 0;
        static std::string s_lastLabel;
        const ULONGLONG now = GetTickCount64();
        if (now - s_lastRun < 500)
            return;
        s_lastRun = now;

        std::vector<NavTarget> targets;
        {
            std::lock_guard<std::mutex> lock(G::navMtx);
            targets = navTargets;
        }

        // Pick the closest unsolved objective that resolved to a node; fall back to the exit.
        const NavTarget* chosen = nullptr;
        for (const auto& target : targets)
        {
            if (target.solved || !target.hasNode)
                continue;
            if (!chosen || target.nodeDistance < chosen->nodeDistance)
                chosen = &target;
        }
        if (!chosen)
        {
            auto it = std::find_if(targets.begin(), targets.end(),
                [](const NavTarget& t) { return t.label == "Exit"; });
            if (it != targets.end())
                chosen = &*it;
        }

        if (!chosen)
        {
            std::lock_guard<std::mutex> lock(G::navMtx);
            navPathPoints.clear();
            navPathLabel.clear();
            navPathLength = 0.0f;
            return;
        }

        const auto dimension = G::localPlayer->fields._.m_dimensionIndex;
        app::AIG_CourseNode* playerNode = nullptr;
        for (float sample : { 8.0f, 20.0f, 40.0f })
        {
            if (app::AIG_CourseNode_TryGetCourseNode(dimension, G::localPlayer->fields._.m_position, sample, &playerNode, NULL) && playerNode)
                break;
            playerNode = nullptr;
        }

        app::AIG_CourseNode* targetNode = nullptr;
        for (float sample : { 8.0f, 20.0f, 40.0f })
        {
            if (app::AIG_CourseNode_TryGetCourseNode(dimension, chosen->position, sample, &targetNode, NULL) && targetNode)
                break;
            targetNode = nullptr;
        }

        std::vector<app::Vector3> points;
        float length = 0.0f;

        if (playerNode && targetNode)
        {
            std::unordered_map<app::AIG_CourseNode*, app::AIG_CourseNode*> parent;
            std::vector<app::AIG_CourseNode*> frontier{ playerNode };
            parent[playerNode] = nullptr;
            bool found = (playerNode == targetNode);

            for (int level = 0; level < 64 && !found && !frontier.empty(); level++)
            {
                std::vector<app::AIG_CourseNode*> next;
                for (auto* node : frontier)
                {
                    auto portals = FieldPtrOf(node, "m_portals");
                    const int32_t portalCount = ListSizeOf(portals);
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
                        if (other == node || parent.find(other) != parent.end())
                            continue;
                        parent[other] = node;
                        if (other == targetNode) { found = true; break; }
                        next.push_back(other);
                    }
                    if (found)
                        break;
                }
                frontier.swap(next);
            }

            if (found)
            {
                // Walk back to the player, then reverse so points run player -> target.
                std::vector<app::AIG_CourseNode*> chain;
                app::AIG_CourseNode* walk = targetNode;
                while (walk && chain.size() < 256)
                {
                    chain.push_back(walk);
                    if (walk == playerNode)
                        break;
                    walk = parent[walk];
                }
                std::reverse(chain.begin(), chain.end());

                for (auto* node : chain)
                    points.push_back(app::AIG_CourseNode_get_Position(node, NULL));
                // End exactly on the objective, not on its node centre.
                points.push_back(chosen->position);

                for (size_t i = 1; i < points.size(); i++)
                {
                    const float dx = points[i].x - points[i - 1].x;
                    const float dy = points[i].y - points[i - 1].y;
                    const float dz = points[i].z - points[i - 1].z;
                    length += sqrtf(dx * dx + dy * dy + dz * dz);
                }
            }
        }

        if (chosen->label != s_lastLabel || (!points.empty() && points.size() != navPathPoints.size()))
        {
            s_lastLabel = chosen->label;
            char buffer[256];
            snprintf(buffer, sizeof(buffer), "NavPath: target=%s points=%zu len=%.1fm",
                chosen->label.c_str(), points.size(), length);
            il2cppi_log_write(buffer);
        }

        std::lock_guard<std::mutex> lock(G::navMtx);
        navPathPoints = std::move(points);
        navPathLabel = chosen->label;
        navPathLength = length;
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
