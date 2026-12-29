# Offline x86 integration test. Reads the user's local unmodified game file.
# No game process. Artificial unit and map data. World/path solver is a stub.
import argparse, re, struct, hashlib
from pathlib import Path
root=Path(__file__).resolve().parents[1]

import pefile
from unicorn import Uc, UC_ARCH_X86, UC_MODE_32, UC_HOOK_CODE
from unicorn.x86_const import *
if not __debug__:
 raise SystemExit('Tests require Python assertions. Remove -O or PYTHONOPTIMIZE.')
parser=argparse.ArgumentParser(description=__doc__)
parser.add_argument('game', type=Path, help='Path to a local ra3_1.12.game file')
parser.add_argument('--installed', action='store_true', help='Check the installed plugin against dist')
args=parser.parse_args()
raw=args.game.read_bytes()
assert hashlib.sha256(raw).hexdigest()=='bbb20686222678209dd16f11fbd8f2025072fe3f2d851eecefd83639c5aec0fd'
binary=root/'dist/PathfindingFix.asi'
if args.installed:
 binary=args.game.parent/'plugins/PathfindingFix.asi'
 assert binary.read_bytes()==(root/'dist/PathfindingFix.asi').read_bytes()
dll=pefile.PE(str(binary))
assert dll.FILE_HEADER.Machine==332
assert any(x.name==b'InitializeASI' for x in dll.DIRECTORY_ENTRY_EXPORT.symbols)
names=(root/'work/plugin.map').read_text(errors='ignore')
def symbol(name):
 return int(re.search(r'\?'+name+r'@\?\S+\s+([0-9A-Fa-f]+) ',names)[1],16)
mu=Uc(UC_ARCH_X86,UC_MODE_32)
mu.mem_map(0,0x1000)
mu.mem_map(0x400000,0xa00000)
mu.mem_write(0x400000,pefile.PE(data=raw).get_memory_mapped_image())
mu.mem_map(0x10000000,0x100000)
mu.mem_write(0x10000000,dll.get_memory_mapped_image())
mu.mem_map(0x2000000,0x100000)
mu.reg_write(UC_X86_REG_CR4,0x600)
mu.reg_write(UC_X86_REG_FPCW,0x37f)
def w(a,v):mu.mem_write(a,struct.pack('<I',v))
def r(a):return int.from_bytes(mu.mem_read(a,4),'little')
def u8(a,v):mu.mem_write(a,bytes([v]))
def pt(a,x=1100,y=900):mu.mem_write(a,struct.pack('<fff',x,y,0))
s,m,obj,ai,loc,logic,pl,rec,defn,v=range(0x2010000,0x20b0000,0x10000)
stop=0x2001000
def call(addr,ecx):
 stack=0x20fee00
 mu.reg_write(UC_X86_REG_ESP,stack)
 w(stack,stop)
 mu.reg_write(UC_X86_REG_ECX,ecx)
 try:mu.emu_start(addr,stop,count=15000)
 except Exception:
  print('emu fault at',hex(mu.reg_read(UC_X86_REG_EIP)))
  raise
 assert mu.reg_read(UC_X86_REG_EIP)==stop,hex(mu.reg_read(UC_X86_REG_EIP))
 assert mu.reg_read(UC_X86_REG_ESP)==stack+4
 return mu.reg_read(UC_X86_REG_EAX)
for number,label in {4:'IMMOBILE',9:'STRUCTURE',10:'INFANTRY',14:'AIRCRAFT',15:'HUGE_VEHICLE',17:'HARVESTER',26:'PROJECTILE',181:'SHIP',204:'VEHICLE'}.items():
 entry=0xbdf9e8+number*8
 assert r(entry+4)==number and mu.mem_read(r(entry),len(label)+1)==label.encode()+bytes(1)
assert call(symbol('intact'),0)&255
assert r(0xc55a20)==0x817ec0 and r(0xc55a24)==0x8089f0
w(0xc55a20,symbol('onEnter'));w(0xc55a24,symbol('onUpdate'))
mu.mem_write(symbol('note'),b'\xc3')
events=[]
def capture(mu,addr,size,data):
 stack=mu.reg_read(UC_X86_REG_ESP)
 label=bytes(mu.mem_read(r(stack+4),64)).split(b'\0')[0].decode()
 detail=struct.unpack('<IIiI',mu.mem_read(r(stack+8),16))
 if label=='UnitAI idle after failure' and detail[0]==5001:
  assert r(r(stack+8)+96)==9 and r(r(stack+8)+100)==5001
 if label=='tracking interrupted' and detail[0]==4021:
  assert r(r(stack+8)+40)==7
 events.append((label,*detail))
mu.hook_add(UC_HOOK_CODE,capture,begin=symbol('note'),end=symbol('note'))
# Stub just the expensive map search and unrelated audiovisual and steering calls.
# Exercise real state dispatch, original move update including failure, path request,
# and original code that copies the exact current target to the AI module.
calls=[]
sync_failure=False
def solver(mu,addr,size,data):
 calls.append((r(logic+0x50),tuple(struct.unpack('<fff',mu.mem_read(ai+0x168,12)))))
 u8(ai+0x430,0 if sync_failure else 1)
mu.hook_add(UC_HOOK_CODE,solver,begin=0x786940,end=0x786940)
mu.mem_write(0x786940,b'\xc2\x04\x00')
mu.mem_write(0x75d650,b'\xc3')
mu.mem_write(0x4da820,b'\xc2\x04\x00')
mu.mem_write(0x4da7e0,b'\xc2\x04\x00')
mu.mem_write(0x777a40,b'\xd9\xee\xc2\x04\x00')
mu.mem_write(0x78d170,b'\x33\xc0\xc2\x04\x00')
mu.mem_write(0x80d950,b'\xc2\x04\x00')
mu.mem_write(0x2002000,b'\x33\xc0\xc3')
mu.mem_write(0x2002010,b'\xc2\x04\x00')
for slot in (0x25c,0x274,0x270,0x1fc):w(v+slot,0x2002000)
w(v+0x26c,0x2002010)
def reset():
 mu.mem_write(s,bytes(0x90000))
 for a,b in [(0xcd8ce4,logic),(0xce8c9c,pl),(0xce2fd0,rec),(logic+0x148,2),
   (pl+0x28,0x2005000),(obj+0x418,0x2005000),(s,0xc55a10),(s+4,1),
   (s+0x18,m),(m+4,s),(m+0x24,obj),(m+0x6c,1),(obj+0x374,ai),(ai+8,obj),
   (ai,v),(ai+0x3c,m),(obj+4,defn),(obj+0xdc,6),(ai+0x210,1),(ai+0x21c,loc),
   (loc+4,loc+0x200),(loc+0x204,loc+0x400),(defn+0xd4,1<<21),(m+0x54,0x7f7fffff),
   (logic+0x50,1)]:w(a,b)
 pt(obj+0x38,200,200);pt(m+0x2c)
 calls.clear()
 assert call(r(0xc55a20),s)==0
 assert calls==[(1,(1100.,900.,0.))],calls
 calls.clear()
def failed(t,dispatch=False):
 w(logic+0x50,t)
 u8(ai+0x430,0);u8(s+0x4d,1);w(ai+0x150,0)
 return call(0x6039a0,m) if dispatch else call(r(0xc55a24),s)
reset()
assert failed(2,True)==0 and len(calls)==1 and r(m+4)==s
for i in range(3,20):assert failed(i)==0
assert len(calls)==1
for t in range(20,1785):
 assert failed(t)==0
 assert len(calls)==1+(t-2)//18
assert [a for a,b in calls]==list(range(2,1785,18))
assert failed(1785)==0xfffffffe and len(calls)==100
assert {'move enter','move update','tracking local skirmish moves','summary cumulative'} <= {e[0] for e in events}
assert ('retry limit, native exit',1785,6,-2,100) in events
print('100 retries accepted, 101st blocked')
assert all(x[1]==(1100.,900.,0.) for x in calls)
print('Original engine state dispatcher + compiled plugin: failure retried, interval, destination and limit passed')
reset()
for t in range(2,41):
 w(logic+0x50,t)
 assert call(r(0xc55a24),s)==0
assert not calls
assert 'stalled while path pending' in [e[0] for e in events]
assert failed(41)==0 and len(calls)==1
pt(m+0x2c,400,500)
assert call(r(0xc55a20),s)==0
assert failed(42)==0 and calls[-1][1]==(400.,500.,0.) and len(calls)==3
print('In-flight native route protected; new order resets budget and uses its own target')
for name,a,x in [('enemy',obj+0x418,0x2005004),('campaign/network',logic+0x148,1),
 ('replay',rec+0x24,1),('unknown recorder',rec+0x24,3),('stop',m+4,0),('new state',m+4,s+0x600),
 ('new destination',m+0x2c,0),('non-primary',s+4,2),
 ('immobilized',obj+0x84,0x80000),('non-unit',defn+0xd4,0),
 ('plane',defn+0xc0,1<<14),('collector',defn+0xc0,1<<17),('building',defn+0xc0,1<<9),
 ('temporary override',m+0x88,1),('wrong owner',ai+8,obj+1)]:
 reset();w(a,x)
 assert failed(2)==0xfffffffe and not calls,name
reset();pt(obj+0x38,1090,888)
assert failed(2)==0xfffffffe and not calls
print('Exclusions passed: opponent, non-skirmish, replay, cancellation, replacement, control lock, aircraft, collectors, buildings and arrival')
for addr,mask in [(0xd8,1<<12),(0xc0,1<<10),(0xd4,1<<21)]:
 reset();w(defn+0xd4,0);w(defn+addr,mask)
 assert failed(2)==0 and len(calls)==1
print('Vehicle, infantry and ship branches passed')
def following(mode):
 reset()
 u8(ai+0x430,0);u8(s+0x4d,0)
 w(ai+0x150,loc+0x800);w(ai+0x224,mode);pt(ai+0x228)
 w(loc+0x34,0x41a00000); u8(s+0x40,1);pt(s+0x34);w(s+0x48,1)
 w(logic+0x1bc,0x3f800000);w(0xcdbc58,0x42700000)
following(2)
for i in range(1,32):
 w(logic+0x50,i)
 assert call(r(0xc55a24),s)==0
assert calls==[(31,(1100.,900.,0.))],calls
print('30 simulation tick stalled retry passed')

following(0)
assert call(r(0xc55a24),s)==0 and calls==[(1,(1100.,900.,0.))],calls
following(0)
pt(obj+0x38,1090,888)
assert call(r(0xc55a24),s)==0xffffffff and not calls
print('Premature completion far away vs nearby native arrival passed')
following(2)
w(rec+0x24,2)
for i in range(1,130):
 w(logic+0x50,i)
 pt(obj+0x38,200+i,200)
 assert call(r(0xc55a24),s)==0
assert not calls
print('Steadily moving unit left alone for 129 ticks')
following(2)
w(rec+0x24,2)
for i in range(1,31):
 w(logic+0x50,i)
 assert call(r(0xc55a24),s)==0
assert not calls
w(logic+0x50,31)
w(m+4,0)
assert call(r(0xc55a24),s)==0 and not calls
print('Stop at stall deadline suppresses retry')
for address,value,reason in [(logic+0x148,1,'game_mode'),(m+0x88,1,'override'),
 (s+4,2,'state_id'),(ai+0x3c,m+12,'ai_machine'),(defn+0xd4,0,'unknown_kind'),
 (m+0x2c,0,'goal_mismatch')]:
 reset();events.clear();w(address,value)
 assert failed(3000)==0xfffffffe and not calls
 assert 'skip:'+reason in [e[0] for e in events],events
print('Diagnostic entry, summary, limit and six distinct exclusion reasons passed')
# Replay the v1.1 collision with two different states and staggered retry clocks.
def bucket(a):return (((a>>3)*2654435761)&0xffffffff)>>20
first=s
second=next(x for x in range(first+0x100,m,8) if bucket(x)==bucket(first))
reset();events.clear()
assert failed(4000)==0 and len(calls)==1
mu.mem_write(second,bytes(mu.mem_read(first,0x54)))
def select_unit(state,unit):
 global s
 s=state;w(m+4,s);w(obj+0xdc,unit)
select_unit(second,7)
assert call(r(0xc55a20),s)==0
calls.clear()
assert failed(4001)==0 and len(calls)==1
assert ('slot collision resolved',4001,7,-2,0) in events
select_unit(first,6)
assert failed(4017)==0 and len(calls)==1
assert failed(4018)==0 and len(calls)==2
select_unit(second,7)
assert failed(4019)==0 and len(calls)==2
assert failed(4020)==0 and len(calls)==3
assert ('failed path retry',4018,6,-2,2) in events
assert ('failed path retry',4020,7,-2,2) in events
w(m+4,0)
assert failed(4021)==0xfffffffe and len(calls)==3
assert ('tracking interrupted',4021,0,-2,2) in events
select_unit(first,6)
assert failed(4022)==0 and len(calls)==3
print('Former slot collision: both units retried with independent counters and deadlines')
u8(0x7a9580,0)
assert call(symbol('intact'),0)&255==0
print('Change in native movement code detected')
u8(0x7a9580,0x83)
# UnitAI without a verified point-move child must remain observation only.
reset()
inner,create,idle=0x20a2800,0x20a3000,0x20a4000
entries=[(0xc55598,'goal'),(0xc57ee8,'target'),(0xc50f48,'create'),(0xc55360,'path'),(0xc51818,'idle')]
originals={}
for table,name in entries:
 for off,suffix in [(16,'Enter'),(20,'Update')]:
  if name=='idle' and off==20:continue
  originals[table+off]=r(table+off)
  w(table+off,symbol(name+suffix))
def unit_setup(t):
 events.clear();calls.clear()
 mu.mem_write(inner,bytes(0x2000))
 for addr,value in [(m,0xc56da0),(m+4,s),(s,0xc55598),(s+4,1),(s+8,0),(s+12,0),(s+0x20,inner),
 (inner,0xc58120),(inner+4,create),(inner+0x24,obj),(create,0xc50f48),(create+4,0x55),(create+8,0x25),
 (create+12,0x270f),(create+0x18,inner),(ai+0x150,0),(logic+0x50,t),(rec+0x24,2),
 (idle,0xc51818),(idle+0x18,m),(m+0x74,0),(m+0x78,0),(0xce34f0,0)]:
  w(addr,value)
 pt(inner+0x2c);u8(ai+0x430,1)
mu.mem_write(0x6fb400,b'\xc3') # omit unrelated idle bookkeeping
unit_setup(5000)
assert call(r(r(m)+16),m)==0 and r(inner+4)==create and not calls
assert ('UnitAI create update',5000,6,0,0) in events
transitions=[]
def trace(mu,address,size,data):
 machine=mu.reg_read(UC_X86_REG_ECX)
 target=r(mu.reg_read(UC_X86_REG_ESP)+4)
 transitions.append((machine,target))
 if machine==m:mu.emu_stop() # stop before native transition uses the synthetic registry
traceHandle=mu.hook_add(UC_HOOK_CODE,trace,begin=0x609b20,end=0x609b20)
w(logic+0x50,5001);u8(ai+0x430,0)
stack=0x20fee00
mu.reg_write(UC_X86_REG_ESP,stack);w(stack,stop)
mu.reg_write(UC_X86_REG_ECX,m)
mu.emu_start(r(r(m)+16),stop,count=25000)
assert transitions==[(inner,0xf423e),(m,0)],transitions
assert ('UnitAI create failed',5001,6,-2,0) in events and ('UnitAI goal failed',5001,6,-2,0) in events,events
mu.hook_del(traceHandle)
w(m+4,idle)
assert call(r(r(idle)+16),idle)==0
assert ('UnitAI idle after failure',5001,6,0,0) in events and not calls
assert call(r(r(idle)+16),idle)==0
assert sum(e[0]=='UnitAI idle after failure' for e in events)==1
print('UnitAI real dispatch: pending, no route, goal failure and idle request preserved; idle correlation verified')
unit_setup(5500)
u8(ai+0x430,0);w(ai+0x150,loc+0x800);w(loc+0x810,loc+0x900);pt(loc+0x90c,200,200)
assert call(r(r(create)+20),create)==0xffffffff
assert ('UnitAI create succeeded',5500,6,-1,0) in events and not calls
unit_setup(6000)
w(create,0xc55360);w(create+4,0x56);u8(ai+0x430,0)
assert call(r(r(create)+20),create)==0
assert ('UnitAI path missing',6000,6,0,0) in events and not calls
unit_setup(6500)
w(obj+0x418,0x2005004);u8(ai+0x430,0)
assert call(r(r(s)+20),s)==0xfffffffe and not calls
assert any(e[0]=='UnitAI nonlocal callback' for e in events)
assert not any(e[0]=='UnitAI goal failed' for e in events)
w(obj+0x418,0x2005000)
print('UnitAI valid route, missing path and nonlocal observation passed')
# Build synthetic state registry; run the real tree lookup, state switch,
# StartMove, CreatePath and path submission. Steering and world solver are stubs.
mu.mem_write(0x7e3170,b'\xc2\x04\x00')
w(loc+0x458,0x3f800000)
startState,rotate,node1,node2=inner+0x300,inner+0x400,inner+0x500,inner+0x600
ships=[(2104,5740.2,2221.3,5755.8,5768.1,0),(2352,5660.7,2420.2,5761.2,5868.0,0),(2366,5641,2260.2,5750.4,5668.3,1)]
def setup_ship(ship,t=12000):
 ident,x,y,gx,gy,hasPath=ship
 unit_setup(t)
 w(obj+0xdc,ident)
 mu.mem_write(obj+0x38,struct.pack('<fff',x,y,200))
 mu.mem_write(m+0x2c,struct.pack('<fff',gx,gy,130))
 pt(inner+0x2c,450,430)
 w(ai+0x150,loc+0x800 if hasPath else 0);u8(ai+0x430,0)
 for addr,x in [(inner+0x6c,1),(inner+0x68,0x68),(inner+4,rotate),
  (rotate,0xc51a90),(rotate+4,0x57),(rotate+8,0x270e),(rotate+12,0x270f),(rotate+0x18,inner),
  (inner+0x14,node1),(node1+16,0x53),(node1+20,startState),(node1,node2),
  (node2+16,0x55),(node2+20,create),(startState,0xc51c50),(startState+4,0x53),
  (startState+8,0x55),(startState+12,0x270f),(startState+0x18,inner)]:
  w(addr,x)
def tick_goal(t):
 w(logic+0x50,t)
 return call(r(r(s)+20),s)
for idx,ship in enumerate(ships):
 t=12000+idx*600
 setup_ship(ship,t)
 before=bytes(mu.mem_read(obj+0x38,12))
 order=bytes(mu.mem_read(m+0x2c,12))
 assert call(r(r(m)+16),m)==0 and r(m+4)==s and r(inner+4)==create
 assert calls==[(t,struct.unpack('<fff',order))] and bytes(mu.mem_read(obj+0x38,12))==before
 assert bytes(mu.mem_read(m+0x2c,12))==order
 assert ('UnitAI retry far',t,ship[0],-1,1) in events,events
 assert tick_goal(t+1)==0 and len(calls)==1
 # Complete CreatePath with a synthetic route. Leave next state synthetic.
 w(ai+0x150,loc+0x800);w(loc+0x810,loc+0x900)
 mu.mem_write(loc+0x90c,before)
 u8(ai+0x430,0)
 assert call(r(r(create)+20),create)==0xffffffff
 # Normal arrival at the original destination must end the order.
 mu.mem_write(obj+0x38,order)
 w(inner+4,rotate);w(inner+0x54,0)
 assert tick_goal(t+2)==0xffffffff and len(calls)==1
 assert ('UnitAI near after retry',t+2,ship[0],-1,1) in events
print('Three logged ships: same outer state held, exact goal resubmitted, no teleport, arrival allowed')
setup_ship(ships[0],15000)
assert tick_goal(15000)==0
interval=18+ships[0][0]%6
for attempt in range(1,100):
 t=15000+attempt*interval
 u8(ai+0x430,0);w(ai+0x150,0)
 assert tick_goal(t-1)==0 and len(calls)==attempt
 assert tick_goal(t)==0 and len(calls)==attempt+1
assert all(t==15000+i*interval for i,(t,_) in enumerate(calls))
u8(ai+0x430,0)
assert tick_goal(t+1)==0xfffffffe and len(calls)==100
assert ('UnitAI retry limit',t+1,2104,-2,100) in events
print('UnitAI 100 attempts accepted with staggered interval; no 101st attempt')
for idx,(label,addr,change) in enumerate([
 ('cancel',m+4,idle),('new state',m+4,s+128),('override',m+0x88,1),
 ('enemy',obj+0x418,0x2005004),('object target',m+0x28,1),('other AI',ai+0x3c,m+4),
 ('disabled',obj+0x84,0x80000),('owner lost',ai+8,0),('replay',rec+0x24,1),
 ('other mode',logic+0x148,1),('harvester',defn+0xc0,1<<17),('plane',defn+0xc0,1<<14),
 ('building',defn+0xc0,1<<9),('non-primary',s+4,2013),
 ('different order',m+0x2c,0x43990000),('locked',inner+0x78,1)]):
 t=18000+idx*500
 setup_ship((3000+idx,*ships[1][1:]),t)
 assert tick_goal(t)==0 and len(calls)==1,label
 u8(ai+0x430,0)
 assert tick_goal(t+1)==0 and len(calls)==1,label
 save=r(addr);w(addr,change)
 assert tick_goal(t+30)==0xfffffffe and len(calls)==1,label
 w(addr,save)
print('UnitAI cancellation/change during cooldown, invalid owner, exclusions and locks passed')
setup_ship((3102,*ships[0][1:]),27000)
u8(ai+0x430,1)
assert tick_goal(27000)==0 and not calls
assert tick_goal(27010)==0 and not calls
u8(ai+0x430,0)
assert tick_goal(27011)==0 and len(calls)==1
assert ('UnitAI retry far',27011,3102,-1,1) in events
setup_ship((3103,*ships[0][1:]),27500)
u8(ai+0x430,1)
assert tick_goal(27500)==0 and not calls
assert tick_goal(27590)==0xffffffff and not calls
print('UnitAI pending search not duplicated and bounded wait passed')
setup_ship((3300,*ships[0][1:]),28000)
assert tick_goal(28000)==0 and len(calls)==1
pt(obj+0x38,5600,2310)
u8(ai+0x430,0)
assert tick_goal(28001)==0 and len(calls)==1
assert tick_goal(28017)==0 and len(calls)==1
assert tick_goal(28018)==0 and len(calls)==2
assert ('UnitAI retry failed goal',28018,3300,-2,1) in events
setup_ship((3301,*ships[0][1:]),28500)
def replace_order(mu,addr,size,data):
 pt(m+0x2c,727,564)
change=mu.hook_add(UC_HOOK_CODE,replace_order,begin=0x7e3170,end=0x7e3170)
assert tick_goal(28500)==0xffffffff and not calls
mu.hook_del(change)
setup_ship((3302,*ships[0][1:]),29000)
prev=r(0xc50f58);w(0xc50f58,0x801f90)
assert tick_goal(29000)==0xffffffff and not calls
w(0xc50f58,prev)
setup_ship((3303,*ships[0][1:]),29500)
sync_failure=True
for i in range(100):
 t=29500+i*21
 assert tick_goal(t)==(0 if i<99 else 0xfffffffe) and len(calls)==i+1
 if i<99:assert tick_goal(t+20)==0 and len(calls)==i+1
sync_failure=False
assert ('UnitAI retry limit',t,3303,-2,100) in events
print('Progress reset with pacing, same-tick replacement, slot override and synchronous failure cap passed')
# Check forwarding for all wrappers outside the verified recovery case.
for idx,(slot,original) in enumerate(originals.items()):
 unit_setup(7000+500*idx)
 state=slot-(16 if slot%8==0 else 20)
 w(s,state)
 status=[0,1,0xffffffff,0xfffffffe][idx%4]
 mu.mem_write(original,b'\xb8'+struct.pack('<I',status)+b'\xc3')
 mu.ctl_remove_cache(original,original+6)
 assert call(r(slot),s)==status and not calls,(hex(slot),events)
 assert any(e[0].startswith('UnitAI ') for e in events)
print('Out-of-scope UnitAI calls forwarded with no new route requests')
