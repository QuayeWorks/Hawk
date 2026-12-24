// Node 24. Run against a fresh H7 C serializer fixture or the bundled sample.
import assert from "node:assert/strict";
import { readFileSync } from "node:fs";
import { HawkReader, parseStatus, statusRequest } from "./hawk.ts";
const sample=readFileSync(new URL("sample.json",import.meta.url),"utf8").trim();
const line=process.argv[2]? readFileSync(process.argv[2],"utf8").trim():sample;
assert.deepEqual(JSON.parse(line),JSON.parse(sample),"H7 schema or fixture drift");
const wire=s=>new TextEncoder().encode(s+"\r\n");
const edit=fn=>{const j=JSON.parse(line);fn(j);return JSON.stringify(j);};
assert.equal(new TextDecoder().decode(statusRequest),"QW STATUS\r\n");
const board=parseStatus(line);
assert.equal(board.board,"QWH1");
assert.deepEqual([board.armed,board.canArm,board.allowWrites],[false,false,false]);
assert.equal(board.attitude.roll,-1.2);
assert.equal(board.heading,24.55);
assert.equal(board.barometer.heightM,208.97);
assert.ok(board.imus.concat(board.baros,[board.compass]).every(d=>d.fresh));
assert.deepEqual(board.railRequests,["5V_NAV"]);
assert.equal(board.power.volts,12.5);
assert.equal(board.card.state,"mounted");
assert.equal(board.gps.latitude,12);
assert.equal(board.gps.longitude,-34);
assert.equal(board.gps.speedMps,2.5);
assert.equal(board.fenceBreach,false);
assert.equal(parseStatus(edit(d=>d.fence_enabled=0)).fenceBreach,null);
assert.equal(parseStatus(edit(d=>d.fence=1)).fenceBreach,true);
assert.equal(parseStatus(edit(d=>d.gps[0][2]=1500)).gps,null);
assert.equal(parseStatus(edit(d=>d.src[2]=1)).gps.speedMps,null);
assert.equal(parseStatus(edit(d=>d.power[8]=0)).gps,null);
assert.equal(parseStatus(edit(d=>d.power[1]=0)).power,null);
assert.equal(parseStatus(edit(d=>d.imu[0][4]=50)).attitude,null);
assert.equal(parseStatus(edit(d=>d.mag[0]=0)).heading,null);
assert.equal(parseStatus(edit(d=>d.conflict[0]=1)).attitude,null);
assert.equal(parseStatus(edit(d=>d.conflict[1]=1)).barometer,null);
assert.equal(parseStatus(edit(d=>d.src[0]=255)).attitude,null);
assert.equal(parseStatus(edit(d=>d.baro[0][4]=250)).barometer,null);
assert.deepEqual(parseStatus(edit(d=>d.i2c3[1]=0x80000000)).i2c3Addresses,[63]);
for (const invalid of [d=>d.schema++,d=>d.armed=true,d=>d.board="OTHER", d=>d.mode="flight",
  d=>d.health|=512,d=>d.imu[0].pop(),d=>d.gps[0].pop(),d=>d.baro[1][4]=null,d=>d.src[0]=5,
  d=>d.power[8]=16,d=>d.imu[0][0]="106",d=>d.motor_us[2]=-1,d=>d.fence="0"]) {
  assert.equal(parseStatus(edit(invalid)),null);
}
for (const text of ["null","$M>","{}",line.slice(0,-1),"QW STATUS","x".repeat(4097)]) assert.equal(parseStatus(text),null);
const r=new HawkReader(), bytes=wire(line);
for (let cut=0;cut<=bytes.length;cut++) {
  r.reset();
  r.push(bytes.slice(0,cut),10); r.push(bytes.slice(cut),11);
  assert.deepEqual(r.current(12),board);
}
r.reset(); r.push(wire("A".repeat(5000)),0); r.push(wire("\0"+line),0);
assert.equal(r.current(0),null);
r.push(bytes,100);r.push(bytes,1100);
r.push(wire(edit(d=>{d.ms--;d.seq--})),1150);
assert.deepEqual(r.current(1299),board);
assert.equal(r.current(1300),null);
r.push(wire(edit(d=>{d.ms++;d.seq++})),1600);
assert.equal(r.current(1600).seq,board.seq+1);
r.reset();assert.equal(r.current(1700),null);
r.push(wire(edit(d=>{d.ms=d.seq=0xffffffff})),1900);
r.push(wire(edit(d=>{d.ms=d.seq=0})),2000);
assert.equal(r.current(2000).seq,0);
console.log("PASS QWH1 status, source validity, GPS and power, stale data, split frames, disconnects and rollover");
