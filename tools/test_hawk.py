"""Exercise the host utility with stubbed device operations in OpenOCD's Jim Tcl."""
import subprocess,sys,os,pathlib,types,tempfile,re
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parent))
import hawk as h
exe=os.environ.get('OPENOCD', 'openocd')
opts=types.SimpleNamespace(khz=100,dp='2')
def test(body,core=0xc23,density=0x140080,dev=0x410,protection=0,wp=0xffffffff,uid=0x11111111,write=False,success=True,noverify=False):
    s = '''proc qw_init {} {}
proc halt {ms} {}
proc read_memory {address w n} {
 switch $address {
  0xe000ed00 {return %d}
  0x1ffff7e0 {return %d}
  0xe0042000 {return %d}
  0x4002201c {return %d}
  0x40022020 {return %d}
  0x1ffff7e8 {return %d}
  0x1ffff7ec {return 0x22222222}
  0x1ffff7f0 {return 0x33333333}
  0x5c001000 {return 0x450}
  default {error "unknown memory"}
 }
}
proc qw_flash {op args} {if {$op eq "write_image"} {echo QW_STUB_WRITE}}
proc dump_image {name addr len} {}
proc verify_image {name addr type} { %s }
'''%(core<<4,density,dev,protection,wp,uid,'error "Backup differs"' if noverify else '')
    s +=body.replace('\ninit\n','\nqw_init\n').replace('flash probe','qw_flash probe').replace('flash write_image','qw_flash write_image')+'\nshutdown\n'
    with tempfile.TemporaryDirectory() as t:
        f=Path(t)/'test.cfg';f.write_text(s)
        r=subprocess.run([exe,'-f',str(f)],capture_output=True,text=True)
        log=r.stdout+r.stderr
        assert (r.returncode==0)==success and ('QW_STUB_WRITE' in log)==write,log
        if success:assert '_PASS' in log,log
    print('OK', 'write simulated' if write else 'no write', log.splitlines()[4:7])
for h7 in (True,False):
    cmds=h.init_commands(opts,h7)
    r=subprocess.run([exe,'-c','; '.join(cmds+['shutdown'])],capture_output=True,text=True)
    assert r.returncode==0,r.stderr
    print('OpenOCD dry configuration OK','H7' if h7 else 'U2')
uid='111111112222222233333333'
job=h.write_script(uid)
test(h.BACKUP)
test(job,write=True)
test(job,core=0xc27,success=False)
test(job,density=0x140040,success=False)
test(job,dev=0x414,success=False)
test(job,uid=0xdeadbeef,success=False)
test(job,protection=2,success=False)
test(job,protection=1,success=False)
test(job,wp=0xFFFFFFFE,success=False)
test(job,noverify=True,success=False)
test(h.H7,core=0xc27)
test(h.H7,success=False)
image=h.IMAGE.read_bytes(); h.check_image(image)
a=b'x'*h.CAP
b=image.ljust(48*h.PAGE,b'\xff')+a[48*h.PAGE:]
h.confirm_after(a,image,b)
for f,args in [(h.check_image,(image[:-1]+b'X',)),(h.confirm_after,(a,image,b[:-1]+b'?')),(h.confirm_after,(a,image,b'X'+b[1:]))]:
    try:f(*args)
    except ValueError:continue
    raise AssertionError('Unexpected success')
print('PASS corrupt firmware, bad readback and unexpected tail changes rejected')
