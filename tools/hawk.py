#!/usr/bin/env python3
"""QW Hawk v1.0. Python 3.9+ and upstream OpenOCD 0.12.0.
Check the wiring guide first. No automatic unprotect, reset or mass erase.
"""
import argparse, hashlib, json, os, re, shutil, struct, subprocess, sys, tempfile, zlib
from pathlib import Path
from datetime import datetime
ROOT = Path(__file__).resolve().parents[1]
IMAGE = ROOT / 'firmware' / 'QW-Hawk-GD32F103CBT6.bin'
EXPECTED = 'fff42ad48c13603a8a3a046e4276436ccb10fd525f4b9c9da9fa3f39dfd28972'
BASE, CAP, PAGE = 0x08000000, 131072, 1024
def sha(data): return hashlib.sha256(data).hexdigest()
def require(ok, message):
    if not ok: raise ValueError(message)
def check_image(data):
    require(0x4100 <= len(data) <= CAP and len(data)%4==0,'Unexpected image length')
    for off, limit in [(0, 0x3c00), (0x4000, len(data))]:
        sp, start=struct.unpack_from('<II',data,off)
        require(sp==0x20004ff0 and start&1 and BASE+off+236<=start<BASE+limit,'Vector mismatch')
        require(data[off+28:off+32]==b'HLNK','Missing Hybridlink signature')
    require(data[0x3c00:0x4000]==b'\xff'*1024,'Unexpected configuration')
    app=bytearray(data[0x4000:])
    tag,n,crc=struct.unpack_from('<4sII',app,32)
    app[40:44]=bytes(4)
    require(tag==b'QWH4' and len(app)==n and zlib.crc32(app)==crc,'Application tag, size or CRC mismatch')
    require(sha(data)==EXPECTED,'SHA-256 mismatch. Use the unmodified release image.')
    print('IMAGE OK',len(data),'bytes',EXPECTED,flush=True)
def init_commands(opts,h7=False):
    pre=['gdb_port disabled','telnet_port disabled','tcl_port disabled',
         'source [find interface/stlink.cfg]',
         'if {[adapter name] eq "hla"} {transport select hla_swd} else {transport select dapdirect_swd}']
    if h7:
        pre+=['source [find target/stm32h7x.cfg]']
    else:
        pre+=['set CPUTAPID '+('0x2ba01477' if opts.dp=='2' else '0x1ba01477'),
              'source [find target/stm32f1x.cfg]','$_TARGETNAME configure -event examine-end {}']
    return pre+['reset_config none','adapter speed '+str(opts.khz)]
HEAD = r'''
init
halt 3000
proc word {a} { return [lindex [read_memory $a 32 1] 0] }
set core [expr {([word 0xe000ed00] >> 4) & 0xfff}]
echo [format "Core part 0x%03X" $core]
'''
H7=HEAD+r'''
if {$core != 0xc27} {error "Expected the H7 Cortex-M7. Check P1."}
set h7id [expr {[word 0x5c001000] & 0xfff}]
echo [format "H7 device 0x%03X" $h7id]
if {$h7id != 0x450} {error "Unexpected H7 family"}
echo QW_H7_PASS
'''
ID=HEAD+r'''
if {$core != 0xc23} {error "Expected Cortex-M3 only. Check isolation and TP1 / TP2."}
set density [word 0x1ffff7e0]
set dev [expr {[word 0xe0042000] & 0xfff}]
echo [format "Density 0x%08X, device 0x%03X" $density $dev]
if {$density != 0x00140080} {error "Expected CB density, 128 KiB and 20 KiB"}
if {$dev != 0x410} {error "Unexpected medium-density device, stop for review"}
set ob [word 0x4002201c]
if {$ob & 2} {error "Read protection indicated. No unlock attempted."}
if {$ob & 1} {error "Option byte error. Stop for review."}
set wp [word 0x40022020]
set uid [format "%08X%08X%08X" [word 0x1ffff7e8] [word 0x1ffff7ec] [word 0x1ffff7f0]]
if {$uid eq "000000000000000000000000" || $uid eq "FFFFFFFFFFFFFFFFFFFFFFFF"} {error "Invalid UID"}
echo "QW_UID=$uid"
flash probe 0
'''
BACKUP=ID+'''
dump_image before.bin 0x08000000 131072
dump_image second.bin 0x08000000 131072
echo QW_BACKUP_PASS
'''
def write_script(uid):
    require(re.fullmatch('[0-9A-F]{24}',uid),'Invalid UID')
    return ID + '''
if {($wp & 0xffffffff) != 0xffffffff} {error "Write protection indicated. Stop for review."}
if {$uid ne "%s"} {error "Different target. Write refused."}
verify_image before.bin 0x08000000 bin
flash write_image erase install.bin 0x08000000 bin
verify_image install.bin 0x08000000 bin
dump_image after.bin 0x08000000 131072
echo QW_VERIFY_PASS
''' % uid
def ocd(opts,folder,script,success,h7=False):
    exe=shutil.which(opts.openocd)
    require(exe,'OpenOCD missing. Add the bin folder to PATH or use --openocd with the executable path.')
    cmds=init_commands(opts,h7)+[script,'shutdown']
    cfg=folder/'session.cfg'
    cfg.write_text('\n'.join(cmds)+'\n',encoding='ascii')
    args=[str(Path(exe).resolve())]
    if opts.scripts:args+=['-s',str(Path(opts.scripts).resolve())]
    args+=['-f','session.cfg']
    r=subprocess.run(args,cwd=folder,stdout=subprocess.PIPE,stderr=subprocess.STDOUT,timeout=240)
    out=r.stdout.decode('utf-8',errors='replace')
    print(out)
    require(r.returncode==0 and success in out and 'Error:' not in out,
            'OpenOCD did not confirm this step. Stop and check the log. A failed write can leave partial firmware.')
    return out
def get_backup(folder,log):
    ids=re.findall(r'QW_UID=([0-9A-F]{24})',log)
    require(len(ids)==1,'No single valid ID received')
    a=(folder/'before.bin').read_bytes()
    require(len(a)==CAP and a==(folder/'second.bin').read_bytes() and a!=bytes(CAP),'Unreadable or unstable backup')
    return ids[0],a
def confirm_after(before,image,after):
    extent=((len(image)+PAGE-1)//PAGE)*PAGE
    expected=image.ljust(extent,b'\xff')+before[extent:]
    require(after==expected,'Readback failed or unexpected changes outside the image. Keep the backup.')
def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('action',choices=['check','probe','install','h7'])
    p.add_argument('--openocd',default='openocd')
    p.add_argument('--scripts',help='OpenOCD script directory if not found automatically')
    p.add_argument('--khz',type=int,choices=[50,100],default=100)
    p.add_argument('--dp',choices=['1','2'],default='2',help='Use 1 only for a measured 0x1ba01477')
    opts=p.parse_args()
    if opts.action!='h7':
        data=IMAGE.read_bytes()
        check_image(data)
    if opts.action=='check':return
    with tempfile.TemporaryDirectory(prefix='qw-hawk-') as tmp:
        folder=Path(tmp)
        if opts.action=='h7':
            ocd(opts,folder,H7,'QW_H7_PASS',True)
            print('H7 FAMILY CONFIRMED. No flash write. Target halted. Power off before changing jumpers.')
            return
        print('Only the donor probe should be on USB data. This step halts U2.')
        log=ocd(opts,folder,BACKUP,'QW_BACKUP_PASS')
        uid,before=get_backup(folder,log)
        dest=Path.home()/'QW-Hawk-backups'/uid/datetime.now().strftime('%Y%m%d-%H%M%S-%f')
        dest.mkdir(parents=True,exist_ok=False)
        (dest/'before.bin').write_bytes(before)
        (dest/'probe.log').write_text(log,encoding='utf-8')
        require((dest/'before.bin').read_bytes()==before,'Saved backup mismatch')
        (dest/'backup.json').write_text(json.dumps(dict(uid=uid,sha256=sha(before),bytes=CAP),indent=2),encoding='utf-8')
        print('BACKUP OK',dest,'\nSHA-256',sha(before))
        print('UID',uid,'Blank' if before==b'\xff'*CAP else 'Contains programmed bytes')
        if opts.action=='probe':
            print('PROBE ONLY. No flash write. Target halted.')
            return
        print('Confirm PCB1 U2 reads GD32F103CBT6 and your probe UID matches. Keep both boards powered.')
        token='FLASH '+uid[-8:]
        if input('Type '+token+' to overwrite the first 48 pages, or press Enter to cancel. ').strip()!=token:
            print('Cancelled before programming.')
            return
        (folder/'install.bin').write_bytes(data)
        require(sha((folder/'install.bin').read_bytes())==EXPECTED,'Staged image mismatch')
        out=ocd(opts,folder,write_script(uid),'QW_VERIFY_PASS')
        (dest/'install.log').write_text(out,encoding='utf-8')
        after=(folder/'after.bin').read_bytes()
        (dest/'after.bin').write_bytes(after)
        confirm_after(before,data,after)
        print('INSTALL VERIFIED. U2 halted. Power off both boards before disconnecting leads.')
if __name__=='__main__':
    try:main()
    except (ValueError,OSError,EOFError,subprocess.SubprocessError,KeyboardInterrupt) as exc:
        sys.exit('STOP. '+str(exc))
