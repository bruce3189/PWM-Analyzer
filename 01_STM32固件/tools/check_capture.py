from pathlib import Path
import sys,struct,os
os.chdir(Path(__file__).resolve().parents[1])
from unicorn import *
from unicorn.arm_const import *
from elftools.elf.elffile import ELFFile
u=Uc(UC_ARCH_ARM,UC_MODE_THUMB|UC_MODE_MCLASS)
u.mem_map(0x08000000,0x10000);u.mem_map(0x20000000,0x10000)
with open('Output/Scope.axf','rb') as f:
 elf=ELFFile(f)
 for seg in elf.iter_segments():
  if seg['p_type']=='PT_LOAD' and seg['p_filesz']:u.mem_write(seg['p_paddr'],seg.data())
 sym={s.name:s['st_value'] for s in elf.get_section_by_name('.symtab').iter_symbols()}
print({k:sym[k] for k in ['pulse','advance']})
m=0x20002000
def call(k,*args):
 u.reg_write(UC_ARM_REG_SP,0x2000fff0);u.reg_write(UC_ARM_REG_LR,0x800ff01)
 for reg,x in zip([UC_ARM_REG_R0,UC_ARM_REG_R1,UC_ARM_REG_R2,UC_ARM_REG_R3],args):u.reg_write(reg,x)
 u.emu_start(sym[k]|1,0x800ff00,count=5000)
 assert u.reg_read(UC_ARM_REG_PC)==0x800ff00

# Register snapshots only. No simulation of timers, clock drift or GPIO electronics.
base=0x40012c00
u.mem_map(0x40012000,0x1000)
def put(a,v):u.mem_write(a,struct.pack('<I',v))
def irq(flags,r,d,ms):
 put(sym['millis'],ms)
 put(base+0x10,flags)
 put(base+0x40,r)
 put(base+0x3c,d)
 call('TIM1_CC_IRQHandler')
def get():
 call('pop',m,m+4,m+8)
 if u.reg_read(UC_ARM_REG_R0):
  return struct.unpack('<III',u.mem_read(m,12))
irq(24,50,80,1)
assert get()==(50,1,1) and get()==(80,1,0) and get() is None
irq(24,200,180,2)
assert get()==(180,2,0) and get()==(200,2,1)
irq(16|4096,300,0,3)
assert get()[2]==2
for i in range(32):irq(16,400+i,0,4+i)
for i in range(31):assert get()[0]==400+i
assert get() is None
irq(16,700,0,50)
assert get()[2]&2
print('PASS dual pending order, overcapture, ring full and loss marker')
