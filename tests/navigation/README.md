# Navigation regression fixtures

These fixtures copy the current production search/classification/resolver or UpdateNavPath function into a native test with mocked game boundaries. They are not live-game integration tests. After production edits refresh the copied function before rerunning.

From an x64 MSVC developer prompt:

    cl /nologo /std:c++17 /EHsc prerequisite-regression.cpp /Fe:prerequisite-regression.exe
    prerequisite-regression.exe
    cl /nologo /std:c++17 /EHsc state-regression.cpp /Fe:state-regression.exe
    state-regression.exe

Covered: permanent/conditional/unknown/opening doors, strict prep reachability, missing/carried keys, cycle detection, DC scan target, selected layer, single-generator delivery, transient node loss, refresh cadence, immediate prep retirement.
Uncovered: runtime key registration and inventory ownership, main/secondary/overload scan selection and completion, live map streaming, Before/After UI captures, frame-time performance. Runtime scope remains needs-verification.
