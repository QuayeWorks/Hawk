/**
 * QW Hawk Rev 4 read-only transport adapter for QuayeWorks AERO.
 * The native app owns the serial port. Feed only bytes from the QWH1 console
 * in status mode, never a mixture of binary MSP and text.
 */
export const statusRequest = new TextEncoder().encode("QW STATUS\r\n");
const finite = (x: unknown): x is number => typeof x === "number" && Number.isFinite(x);
const u32 = (x: unknown): x is number => finite(x) && Number.isInteger(x) && x >= 0 && x <= 0xffffffff;
type Fields = Record<string, unknown>;
function vector(x: unknown, n: number): number[] {
  if (!Array.isArray(x) || x.length !== n || !x.every(finite)) throw new Error("Invalid vector");
  return x;
}
function pair(x: unknown, n: number) {
  if (!Array.isArray(x) || x.length !== 2) throw new Error("Missing sensor");
  return [vector(x[0], n), vector(x[1], n)];
}
function bits(x: number[], max: number) {
  if (x.some(k => !u32(k) || k > max)) throw new Error("Invalid field");
}
function sensor(r: number[], maxAge: number, expected: number[]) {
  const [id, online, samples, faults, ageMs] = r;
  bits([id],255); bits([online],1); bits([samples,faults,ageMs],0xffffffff);
  const fresh = online === 1 && expected.includes(id) && samples > 0 && ageMs < maxAge;
  return { id, online: !!online, samples, faults, ageMs, fresh, data: fresh ? r.slice(5) : null };
}
function decode(j: Fields) {
  if (j.schema !== 1 || j.board !== "QWH1" || j.mode !== "bench" || j.armed !== false ||
      !u32(j.ms) || !u32(j.seq) || !u32(j.health) || (j.health & 0x300) !== 0 ||
      !u32(j.error) || !u32(j.drops) || !u32(j.loop_us)) throw new Error("Unknown Hawk state");
  const [i,b,g] = vector(j.src,3);
  if (![i,b,g].every(k=>k===0 || k===1 || k===255)) throw new Error("Bad selection");
  const conflict = vector(j.conflict,2); bits(conflict,1);
  const imus = pair(j.imu,11).map(x=>sensor(x,50,[0x6a]));
  const baros = pair(j.baro,7).map(x=>sensor(x,250,[0x50]));
  const compass = sensor(vector(j.mag,8),250,[0x80]);
  const gps = pair(j.gps,12);
  for (const x of gps) {
    bits(x.slice(0,3),0xffffffff); bits(x.slice(3,5),255); bits([x[11]],1);
    if(!Number.isInteger(x[6]) || !Number.isInteger(x[7])) throw new Error("Bad coordinate");
  }
  if (![0,1].includes(Number(j.fence)) || !u32(j.fence) ||
      ![0,1].includes(Number(j.fence_enabled)) || !u32(j.fence_enabled)) throw new Error("Bad fence state");
  const [core,ok,adcV,adcI,v,a,mah,cells,mask] = vector(j.power,9);
  bits([core,ok],1); bits([adcV,adcI],65535); bits([cells],6); bits([mask],15);
  const [inserted,sd,logging,rows,config] = vector(j.sd,5);
  bits([inserted,logging],1); bits([sd],3); bits([rows,config],0xffffffff);
  const [canRunning,frames,lastId] = vector(j.can,3);
  bits([canRunning],1); bits([frames,lastId],0xffffffff);
  const [roll,pitch,yaw] = vector(j.att,3), [validHeading,deg] = vector(j.heading,2);
  const [height,climb] = vector(j.alt,2);
  bits([validHeading],1);
  const nav = gps[g];
  const hasFix = (mask & 8) && (j.health & 8) && nav && nav[0]>0 && nav[2]>=0 && nav[2]<1500 && nav[3]>0 && nav[3]<=5 && nav[4]>0 && nav[5]>0 &&
    Math.abs(nav[6])<=900000000 && Math.abs(nav[7])<=1800000000;
  if(!Array.isArray(j.ppm) || j.ppm.length>12) throw new Error("Bad PPM");
  const pulses = vector(j.ppm,j.ppm.length);
  const echo = vector(j.echo_mm,4);
  bits(echo,65535); bits(pulses,65535);
  const motorUs=vector(j.motor_us,8), servoUs=vector(j.servo_us,4), events=vector(j.events,4);
  bits(motorUs,65535); bits(servoUs,65535); bits(events,0xffffffff);
  const requested = ["12V_AUX","5V_SERVO","5V_SONAR","5V_NAV"].filter((_,k)=>mask&(1<<k));
  const words = vector(j.i2c3,4); bits(words,0xffffffff);
  const addresses = Array.from({length:128},(_,k)=>k).filter(k=>words[k>>5] & (1<<(k&31)));
  return {
    board:"QWH1", firmwareMode:"bench", armed:false, canArm:false, allowWrites:false,
    seq:j.seq, uptimeMs:j.ms, health:j.health, error:j.error, drops:j.drops, loopUs:j.loop_us,
    imus, baros, compass, conflict:conflict.map(Boolean), delta:vector(j.delta,3),
    attitude: !conflict[0] && (j.health&1) && imus[i]?.fresh ? {source:i, roll,pitch,relativeYaw:yaw} : null,
    heading: !conflict[0] && imus[i]?.fresh && (j.health&3)===3 && validHeading===1 && compass.fresh ? deg : null,
    barometer: !conflict[1] && (j.health&128) && baros[b]?.fresh ? {source:b, heightM:height, climbMps:climb} : null,
    gps: hasFix ? {source:g,satellites:nav[4],hdop:nav[5],latitude:nav[6]/1e7,longitude:nav[7]/1e7,altitudeM:nav[8],
      speedMps:nav[11] ? nav[9] : null, courseDeg:nav[11] ? nav[10] : null} : null,
    receivers:gps.map((x,k)=>({source:k,sentences:x[0],errors:x[1],ageMs:x[2],
      quality:x[3], satellites:x[4],hdop:x[5],selected:!!hasFix && k===g})),
    corePower:!!core, adc:[adcV,adcI], railRequests:requested,
    power: core && ok && v>0.5 ? {volts:v,amps:a,mah,cells:cells||null} : null,
    card:{inserted:!!inserted, state:["absent","mounted","fault","ejected"][sd], logging:!!logging, rows, config},
    can:{running:!!canRunning, frames, lastId:frames?lastId:null},
    echoMm:echo.map(mm=>(mask&4) && mm>0 ? mm : null),
    ppmUs:(j.health&16) && pulses.length>=4 && pulses.every(v=>v>=850 && v<=2150) ? pulses : null,
    motorUs,servoUs,events,
    fenceEnabled:!!j.fence_enabled, fenceBreach:hasFix && j.fence_enabled ? j.fence===1 : null, i2c3Addresses:addresses
  } as const;
}
export type HawkStatus = ReturnType<typeof decode>;
export function parseStatus(line: string): HawkStatus | null {
  if(line.length>4096 || line[0]!=="{") return null;
  try { return decode(JSON.parse(line)); } catch { return null; }
}

/** Instantiate once per serial connection. Call reset on disconnect or device change. */
export class HawkReader {
  private line = "";
  private drop = false;
  private last?: HawkStatus;
  private received = 0;
  reset() { this.line=""; this.drop=false; this.last=undefined; this.received=0; }
  push(chunk:Uint8Array, monotonicMs:number) {
    if (!finite(monotonicMs)) return;
    for(const byte of chunk) {
      if(byte===10 || byte===13) {
        const next=this.drop ? null : parseStatus(this.line);
        this.line=""; this.drop=false;
        // Millisecond uptime is a wrapping uint32. Reject old frames and duplicates.
        // A reboot requires a reconnect/reset so old data cannot revive the display.
        if(next && (!this.last || (next.seq!==this.last.seq &&
           ((next.uptimeMs-this.last.uptimeMs)>>>0)<0x80000000 &&
           ((next.seq-this.last.seq)>>>0)<0x80000000))) {
          this.last=next;
          this.received=monotonicMs;
        }
      } else if(byte<32 || byte>126 || this.line.length>=4096) this.drop=true;
      else if(!this.drop) this.line+=String.fromCharCode(byte);
    }
  }
  current(monotonicMs:number) {
    const age=monotonicMs-this.received;
    return this.last && age>=0 && age<1200 ? this.last : null;
  }
}
