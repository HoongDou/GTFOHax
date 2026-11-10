# Fine navigation experiment

Default off; enable Fine navigation (experimental) in Misc. Existing objective/PREP logic remains the canonical task selector. Only cyan geometry is replaced after a successful fine-graph query.

Data: AIG_NodeCluster.AllNodeClusters -> m_nodes -> concrete runtime getters Position, Links, IsTraversable, Gate. All reads on game thread. AI SearchID and shared AI pathfinders are untouched. Snapshot rebuilds when player, dimension, cluster collection or count changes. Links are directed. Enemy special Jump links are excluded, not claimed as player ladder support.

Edge validation: at most four outgoing-link work steps per frame; NavMesh complete paths provide corner geometry and length. Tight endpoint sampling and vertical checks remain. Graph snapshot node discovery is currently synchronous (large-map hitch risk). Unvalidated links are excluded. Door costs are filtered at query time; closed progression gates use existing course/PREP path. Snapshot does not yet detect in-place node/link changes or rebuild previously failed edges when doors open.

Queries: up to eight local verified connectors per endpoint; A* uses chord heuristic, Dijkstra independently checks cost on the same snapshot. This is optimal only for the constructed validated subset and endpoint connectors, NOT continuous whole-level global optimality. Graph copies and Dijkstra run at refresh time on game thread, so runtime profiling is required. No worker thread yet.

Display: status reports graph build progress or successful route verification, including search expansions. Failed fine query preserves course navigation. Fine mode applies to cyan only; orange remains the existing prerequisite system. Stable advanced path-cursor tracking is not delivered in this experiment.

Executed: native solver regression has 1600 deterministic A*/Dijkstra comparisons plus reconstructed costs, directed links, chord contract, invalid endpoint and same-node checks. Build via build_all.bat succeeds. Live game extraction, before/after UI evidence, actual map performance, floor/ladder behavior and runtime gate changes remain unverified.
