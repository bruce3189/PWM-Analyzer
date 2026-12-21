from pathlib import Path
import subprocess,json,hashlib,sys,time
R=Path(__file__).resolve().parents[1]
import os
BIN = Path(os.environ.get('ARMCLANG_BIN', 'C:/Keil_v5/ARM/ARMCLANG/bin'))
test='--test' in sys.argv
OUT=R/'Output'/('Tests' if test else '')
OUT.mkdir(parents=True,exist_ok=True)
sources=['Main/main.c','Main/capture.c', 'Main/signal.c','Main/bench.c', 'Module/bsp_oled.c', 'Libraries/CMSIS/system_stm32f10x.c', 'Libraries/FWlib/src/stm32f10x_dma.c', 'Libraries/FWlib/src/stm32f10x_gpio.c', 'Libraries/FWlib/src/stm32f10x_rcc.c', 'Libraries/FWlib/src/stm32f10x_tim.c', 'Libraries/FWlib/src/stm32f10x_usart.c', 'Kernel/heap_4.c', 'Kernel/list.c', 'Kernel/portable/GCC/ARM_CM3/port.c', 'Kernel/queue.c', 'Kernel/tasks.c']
if test:sources=['tests/check.c','Main/signal.c','Main/bench.c']
includes=['Main', 'Module', 'Libraries/CMSIS', 'Libraries/FWlib/inc', 'Kernel/include', 'Kernel/portable/GCC/ARM_CM3']
flags=['--target=arm-arm-none-eabi','-mcpu=cortex-m3','-mthumb','-std=c99','-O2','-g','-Wall','-Wextra','-ffunction-sections','-fdata-sections','-DSTM32F10X_MD','-DUSE_STDPERIPH_DRIVER','-D__MICROLIB']
flags+=[x for i in includes for x in ('-I',str(R/i))]
if test:flags+=['-DAPP_HOST_TEST']
log=[]
def run(args):
    p=subprocess.run([str(x) for x in args],cwd=R,capture_output=True,text=True,errors='replace')
    log.append('> '+' '.join(str(x) for x in args)+'\n'+p.stdout+p.stderr)
    (OUT/'build.log').write_text('\n'.join(log),encoding='utf-8')
    if p.returncode:print(p.stdout+p.stderr);raise SystemExit(p.returncode)
objects=[]
for name in sources:
    obj=OUT/(Path(name).stem+'.o');run([BIN/'armclang.exe',*flags,'-c',R/name,'-o',obj]);objects.append(obj)
startup=OUT/'startup_stm32f10x_md.o'
run([BIN/'armasm.exe','--cpu','Cortex-M3','--debug','--pd','__MICROLIB SETA 1',R/'Libraries/CMSIS/startup/startup_stm32f10x_md.s','-o',startup])
image=OUT/'Scope.axf'
run([BIN/'armlink.exe','--cpu','Cortex-M3','--library_type=microlib','--scatter',R/'Project/MDK/Scope.sct','--map','--info=sizes','--list',OUT/'Scope.map','-o',image,startup,*objects])
run([BIN/'fromelf.exe','--i32combined','--output',OUT/'Scope.hex',image])
run([BIN/'fromelf.exe','--bin','--output',OUT/'Scope.bin',image])
import re
warnings='\n'.join(log).lower().count('warning:')
if not test:
    table=subprocess.check_output([str(BIN/'fromelf.exe'),'--text','-s',str(image)],text=True,errors='replace')
    symbols={key:int(re.search(r'\s'+key+r'\s+(0x[0-9a-fA-F]+)',table)[1],16) for key in ('watch','fault_code','key_mask','OLED_GRAM','zf')}
    (OUT/'addresses.json').write_text(json.dumps(symbols,indent=2))
(OUT/'build_result.json').write_text(json.dumps({'compiler':'AC6.21','optimization':'O2','variant':'unit_test' if test else 'complete','status':'built','warnings':warnings,'hardware_verified':False,'sha256_hex':hashlib.sha256((OUT/'Scope.hex').read_bytes()).hexdigest()},indent=2),encoding='utf-8')
print('Built Scope.axf / Scope.hex / Scope.bin; warnings:',warnings)
