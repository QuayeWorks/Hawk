#!/usr/bin/env python3
"""Offline Cortex-M3 instruction smoke tests, no hardware or USB bus model.
Run after make all, with unicorn and pyelftools installed.
SPDX-License-Identifier: MIT
"""
from pathlib import Path
from struct import unpack_from,pack
from elftools.elf.elffile import ELFFile
from unicorn import *
from unicorn.arm_const import *
B=Path(__file__).resolve().parents[1]/'build'
BASE=0x08000000
APP=BASE+0x4000
STACK=0x20004ff0
def symbols(name):
    with open(B/(name+'.elf'),'rb') as fh:
        return {s.name:s.entry.st_value for s in ELFFile(fh).get_section_by_name('.symtab').iter_symbols()}
A=symbols('app')
L=symbols('bootloader')
original=(B/'hybridlink-full.bin').read_bytes()
for tab,base in [(A,APP),(L,BASE)]:
    assert tab['_estack']-tab['_ebss']>=3000
    assert unpack_from('<II',original,base-BASE)==(STACK,tab['Reset_Handler']|1)
    assert unpack_from('<I',original,base-BASE+0x34)[0]==0x56000909
    for v in [15,35,36]:
        pc=unpack_from('<I',original,base-BASE+4*v)[0]
        assert pc&1 and base < pc < tab['_flash_end']
    print('Vectors, flash end and static RAM margin OK',hex(base),hex(tab['_flash_end']),tab['_estack']-tab['_ebss'])
def run(case,tab,ids):
    u=Uc(UC_ARCH_ARM, UC_MODE_THUMB|UC_MODE_MCLASS)
    u.ctl_set_cpu_model(UC_CPU_ARM_CORTEX_M3)
    for start,size in [(BASE,0x20000),(0x20000000,0x5000),(0x1ffff000,0x1000),(0x40000000,0x30000),(0xe0000000,0x100000)]:
        u.mem_map(start,size)
    def rd(addr):return unpack_from('<I',u.mem_read(addr,4))[0]
    def wr(addr,x):u.mem_write(addr,pack('<I',x&0xffffffff))
    u.mem_write(BASE,original.ljust(0x20000,b'\xff'))
    wr(0x1ffff7e0,0x00140080)
    u.mem_write(0x1ffff7e8,bytes(range(12)))
    if case=='corrupt':wr(APP+0x200,rd(APP+0x200)^1)
    if case=='missing':wr(APP,0xffffffff)
    if case=='mailbox':wr(STACK,0xd0f0b007);wr(STACK+4,~0xd0f0b007)
    if case in ('dap','jlink'):u.mem_write(BASE+0x3ffc,bytes([0,1 if case=='dap' else 3]))
    for p in [0x40010800,0x40010c00]:wr(p,0x44444444);wr(p+4,0x44444444)
    def rcc(uc,t,a,sz,v,user):
        if a==0x40021000:wr(a,rd(a) | ((rd(a)&0x1010001)<<1))
        if a==0x40021004:wr(a,(rd(a)&~12) | ((rd(a)&3)<<2))
        if a==0xe0001004:wr(a,rd(a)+12000)
        if a==0x40012408:wr(a,rd(a)&~12)
    for x in [0x40021000,0x40021004,0xe0001004,0x40012408]:
        u.hook_add(UC_HOOK_MEM_READ,rcc,begin=x,end=x)
    # Unicorn 2.1.4 has a Thumb IT instrumentation issue with memory write hooks.
    # Check the BOP and BC latch writes after startup in the test register model.
    u.reg_write(UC_ARM_REG_SP,rd(BASE))
    stop=tab['tud_task_ext']&~1
    try:
        u.emu_start(rd(BASE+4),stop,count=6500000)
        assert u.reg_read(UC_ARM_REG_PC)==stop and rd(0xe000ed08)==(APP if tab is A else BASE)
        assert rd(0x40021004)&0xFFFFFF==0x1d840a,hex(rd(0x40021004))
        assert rd(0x40010004)>>24&7==2
        assert rd(0x40010804)>>28==5
        assert rd(0x40010810)==32768 and rd(0x40010814)==4096
        if tab is A:
            assert rd(0x40010c04)>>16 & 0xfff==0x334
            assert rd(0x40010c00)&15==5
            assert rd(0x40010800)&0xff00==0x8b00, hex(rd(0x40010800))
        def call(name,*arg):
            for i,x in enumerate(arg):u.reg_write(UC_ARM_REG_R0+i,x)
            u.reg_write(UC_ARM_REG_LR,0x0801ff01)
            u.emu_start(tab[name]|1,0x0801ff00,count=100000)
            assert u.reg_read(UC_ARM_REG_PC)==0x0801ff00
            return u.reg_read(UC_ARM_REG_R0)
        dev=u.mem_read(call('tud_descriptor_device_cb'),18)
        assert unpack_from('<HH',dev,8)==ids
        ptr=call('tud_descriptor_configuration_cb',0)
        cfg=u.mem_read(ptr,unpack_from('<H',u.mem_read(ptr,4),2)[0])
        assert cfg[4]==(3 if tab is A else 1)
        p=0;eps=[];classes=[]
        while p<len(cfg):
            assert cfg[p]>=2
            if cfg[p+1]==5:eps.append(cfg[p+2])
            if cfg[p+1]==4:classes.append(cfg[p+5])
            p+=cfg[p]
        assert p==len(cfg) and len(set(eps))==len(eps)
        assert classes==([255,2,10] if tab is A else [254])
        for addr in (BASE,BASE+0x20000,0x1ffff800,APP if tab is A else BASE+0x3c00):
            assert call('hal_flash_erase_page',addr)==0
            assert call('hal_flash_write',addr,0x20000000,2)==0
        if case=='default':
            # Test the shipped machine code through its command and GPIO interfaces.
            # Scratch space fits between static data and the active emulated stack.
            cmd,reply,n=0x20004400,0x20004440,0x20004500
            assert tab['_ebss']<=cmd
            def execute(b):
                u.mem_write(cmd,b.ljust(16,b'\0'))
                call('stlink_execute',cmd,reply,n)
                return bytes(u.mem_read(reply,rd(n)))
            ver=execute(bytes([0xf1]))
            assert len(ver)==6 and ver[2:]==bytes.fromhex('83 04 52 37'),ver
            assert execute(bytes([0xf5]))==bytes([1,0])
            call('swd_set_clock',1000000)
            d=call('swd_get_delay')
            call('swd_set_clock',4000000)
            assert d and call('swd_get_delay')==d
            call('swd_set_clock',100000)
            assert call('swd_get_delay')>d
            # Supply bits only on PB12. Each is consumed by a real GPIO read.
            # This is a logic test. There is no physical clock or bus model.
            feed=[]
            def bit(uc,t,addr,size,value,user):
                assert feed and ((rd(0x40010c04)>>24)&15)==4
                wr(addr,feed.pop(0)<<12)
            hook=u.hook_add(UC_HOOK_MEM_READ,bit,begin=0x40010c08,end=0x40010c08)
            word=0x6ba02477
            for ack,corrupt,expected in ((1,0,1),(1,1,8),(2,0,2),(4,0,4),(7,0,7)):
                feed[:]=[(ack>>i)&1 for i in range(3)]
                if ack not in (2,4):
                    feed.extend((word>>i)&1 for i in range(32))
                    feed.append((bin(word).count('1')&1)^corrupt)
                wr(reply,0)
                result=call('swd_raw_transfer',2,reply)
                assert result==expected and not feed,(result,expected,len(feed))
                assert rd(reply)==(word if expected==1 else 0)
                assert (rd(0x40010c04)>>24)&15==3
            u.hook_del(hook)
            print('PASS probe version and mode, clock request cap and PB12 input with OK, parity, WAIT, FAULT and no ACK')
        print('PASS',case, 'USB %04x:%04x' % ids, 'classes',classes,'endpoints',eps,'write bounds OK')
    except Exception:
        print(case,'PC',hex(u.reg_read(UC_ARM_REG_PC)),'where',sorted((v,k)for k,v in tab.items() if v<=u.reg_read(UC_ARM_REG_PC))[-3:], 'GPIOA',hex(rd(0x40010800)),hex(rd(0x40010804)), 'GPIOB',hex(rd(0x40010c04)))
        raise
for case,target,ids in [('default',A,(0x0483,0x3752)),('dap',A,(0x0d28,0x0204)),('jlink',A,(0x1366,0x0105)),('mailbox',L,(0x0483,0x3748)),('missing',L,(0x0483,0x3748)),('corrupt',L,(0x0483,0x3748))]:
    run(case,target,ids)
