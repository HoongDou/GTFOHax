import fs from 'node:fs';
import assert from 'node:assert/strict';
const text=fs.readFileSync(new URL('../../GTFOHax/hacks/esp.cpp',import.meta.url),'utf8');
const s=text.slice(text.indexOf('static bool ResolveNearbyBulkhead('),text.indexOf('    void UpdateNavPath()'));
assert(s.indexOf('if (chooseAction)\n')<s.indexOf('bool entranceUnlocked=false;'));
assert(s.indexOf('bool entranceUnlocked=false;')<s.indexOf('if (branchManualTargets[layer - 1] || entranceUnlocked)'));
assert(!s.includes('active = nullptr;\n            }'));
assert(s.includes('Distance3(playerPos,position)>3.0f'));
assert(s.includes('"Branch: unlocked Bulkhead door"'));
for(const label of ['KeyLocation::OnGround','Bulkhead DC (key carried)','Branch: Bulkhead scan L','objectiveRoute=true']) assert(s.includes(label));
// Finite state specification; production wiring assertions above bind its entrance gate.
const phase=({manual=false,open=false,inside=false,near=false,key=false,dcStatus=2})=>manual?'objective':open?(!inside&&!near?'entrance':'objective'):dcStatus===2?(key?'dc':'key'):'scan';
assert.equal(phase({}),'key');assert.equal(phase({key:true}),'dc');
assert.equal(phase({dcStatus:3}),'scan');assert.equal(phase({open:true}),'entrance');
assert.equal(phase({open:true,inside:true}),'objective');assert.equal(phase({open:true,near:true}),'objective');
assert.equal(phase({manual:true}),'objective');
console.log('PASS: entrance DC retained, selection precedes gate, key/DC/scan/entrance/objective stages; static/spec checks, not live game.');
