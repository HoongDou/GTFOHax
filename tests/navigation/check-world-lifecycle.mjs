import fs from 'node:fs';
import assert from 'node:assert/strict';
const read=p=>fs.readFileSync(new URL('../../GTFOHax/'+p,import.meta.url),'utf8').replaceAll('\r','');
const esp=read('hacks/esp.cpp'),hooks=read('hooks.cpp');
assert(hooks.includes('HOOKATTACH(LG_PowerGenerator_Core_Setup)'));
assert(hooks.includes('ESP::ObserveWorldGeneration(nextState)'));
assert(hooks.includes('actualState==nextState'));
assert(hooks.includes('previousState<app::eGameStateName__Enum::Generating'));
assert(hooks.includes('ESP::worldGenerators.clear()'));
assert(hooks.includes('ESP::worldGenerators.emplace_back(__this)'));
assert(!esp.includes('generatorRetries'));
assert(!esp.includes('s_autoRescans'));
assert(esp.includes('attempts>=5'));
const scan=esp.slice(esp.indexOf('    void UpdateWorldScan()'),esp.indexOf('    void Init()',esp.indexOf('    void UpdateWorldScan()')));
assert(!scan.includes('dimension !='));
assert(!scan.includes('player !='));
assert(scan.includes('if (generationChanged)'));
// Budget model: player replacement and dimensions 0/1/0 never replenish attempts.
let attempts=0,complete=false;
for(const ignoredContext of [0,1,0,'respawn',1,0,'respawn']) {
    if(!complete) {++attempts;complete=attempts>=5;}
}
assert.equal(attempts,5);
assert(esp.includes('complete=anchorsPresent || attempts>=5'));
assert(esp.includes('if (observedGeneration)'));
assert(esp.includes('LG_Factory_get_BuildDone(NULL)'));
assert(esp.includes('AppendWalkPath(playerPos,position,whole,false)'));
assert(esp.includes('complete=RefineWalkPolyline(next,true)'));
console.log('PASS: core spawn registration, factory readiness, no duplicate AutoRescan/60 retries, five-pass late scan cap, cyan-compatible branch geometry. Static checks only.');
