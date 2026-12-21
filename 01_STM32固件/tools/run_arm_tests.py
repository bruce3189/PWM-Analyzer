"""Execute the actual AC6-compiled pure-C tests; does not emulate peripherals."""
from pathlib import Path
import sys,struct,json
R=Path(__file__).resolve().parents[1];sys.path.insert(0,str(R/'tools/test_deps'))
from unicorn import Uc,UC_ARCH_ARM,UC_MODE_THUMB,UC_MODE_MCLASS,UC_HOOK_INTR
from unicorn.arm_const import UC_ARM_REG_SP
from elftools.elf.elffile import ELFFile
u=Uc(UC_ARCH_ARM,UC_MODE_THUMB|UC_MODE_MCLASS)
u.mem_map(0x08000000,0x10000);u.mem_map(0x20000000,0x10000)
symbols={}
with (R/'Output/Tests/Scope.axf').open('rb') as f:
    elf=ELFFile(f)
    for seg in elf.iter_segments():
        if seg['p_type']=='PT_LOAD' and seg['p_filesz']:
            u.mem_write(seg['p_paddr'],seg.data())
    for sym in elf.get_section_by_name('.symtab').iter_symbols():symbols[sym.name]=sym['st_value']
sp,entry=struct.unpack('<II',u.mem_read(0x08000000,8));u.reg_write(UC_ARM_REG_SP,sp)
u.hook_add(UC_HOOK_INTR,lambda uc,n,user:uc.emu_stop())
u.emu_start(entry|1,0,count=4000000)
values={name:struct.unpack('<I',u.mem_read(symbols[name],4))[0] for name in ('test_count','test_failed_line','test_done')}
import binascii
raw=bytes(u.mem_read(symbols['msg'],98))
values['wire_compatible']=raw[:4]==b'DS01' and binascii.crc_hqx(raw[:-2],65535)==int.from_bytes(raw[-2:],'little')
values['passed']=values['wire_compatible'] and values['test_done']==0x600d and values['test_failed_line']==0
(R/'Output/Tests/test_result.json').write_text(json.dumps(values,indent=2),encoding='utf-8')
print(values)
if not values['passed']:raise SystemExit(1)

