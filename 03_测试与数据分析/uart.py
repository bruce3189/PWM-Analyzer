"""Decode fixed DS01 records from J4 or run offline checks."""
import sys,struct,time,csv,binascii
from pathlib import Path
data=Path(__file__).resolve().parents[1]/"04_实测结果"
fields='ms state page cycles period high shortest longest errors losses last level count hz100 duty10 txerr oled heap monitor_stack tx_stack ui_stack tx valid'.split()
class Decoder:
 def __init__(self):
  self.buf=bytearray()
  self.errors=0
 def feed(self,chunk):
  b=self.buf
  b.extend(chunk)
  while True:
   i=b.find(b'DS01')
   if i<0:
    del b[:-3]
    return
   del b[:i]
   if len(b)<98:return
   if binascii.crc_hqx(b[:96],65535)!=int.from_bytes(b[96:98],'little'):
    self.errors+=1;del b[0];continue
   yield dict(zip(fields,struct.unpack_from('<23I',b,4)))
   del b[:98]
def test():
 from itertools import chain
 def frame(i):
  m=b'DS01'+struct.pack('<23I',i,*([0]*22))
  return m+struct.pack('<H',binascii.crc_hqx(m,65535))
 bad=bytearray(frame(8));bad[11]^=1
 stream=b'DS0xxxDS01'+frame(4)[:35]+b'noise'+frame(5)+bad+frame(6)+frame(7)
 for size in range(1,128):
  d=Decoder()
  assert [v['ms'] for v in chain.from_iterable(d.feed(stream[i:i+size]) for i in range(0,len(stream),size))]==[5,6,7]
  assert d.errors>=1
 print('PASS 127 chunk sizes, corrupt/truncated frames, noise, adjacent frames')
if __name__=='__main__':
 if sys.argv[1:]==['--test']:test()
 elif len(sys.argv)==2:
  import serial
  d=Decoder()
  with serial.Serial(sys.argv[1],115200,timeout=.3) as port, (data/time.strftime('uart_%Y%m%d_%H%M%S.csv')).open('x',newline='') as f:
   w=csv.DictWriter(f,fieldnames=fields);w.writeheader()
   while True:
    for row in d.feed(port.read(max(1,port.in_waiting))):
     w.writerow(row);f.flush();print(row,'crc errors',d.errors)
 else:sys.exit('Specify --test or COM port')

