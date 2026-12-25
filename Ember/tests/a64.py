"""Linux test only. pip install unicorn==2.1.4. No dependency on Android."""
from unicorn import Uc,UC_ARCH_ARM64,UC_MODE_ARM
from unicorn.arm64_const import *
from pathlib import Path
from struct import unpack
import sys
data=Path(sys.argv[1]).read_bytes()
entry=int.from_bytes(data[:4],'little')
machine=Uc(UC_ARCH_ARM64,UC_MODE_ARM)
machine.mem_map(0x10000,0x40000)
machine.mem_write(0x10000,data[4:])
for reg,val in ((UC_ARM64_REG_X0,0x20000),(UC_ARM64_REG_X1,0x30000),(UC_ARM64_REG_X2,0x10000+entry),
                (UC_ARM64_REG_X30,0x11000),(UC_ARM64_REG_SP,0x4ff00),(UC_ARM64_REG_X19,998),(UC_ARM64_REG_X20,997)):
    machine.reg_write(reg,val)
machine.emu_start(0x10000,0x11000,count=500)
regs=unpack('<10I',machine.mem_read(0x20000,40))
assert regs[3:]==(42,4294967294,40,0x12340000,42,42,0),regs
assert machine.reg_read(UC_ARM64_REG_SP)==0x4ff00
assert machine.reg_read(UC_ARM64_REG_X19)==998 and machine.reg_read(UC_ARM64_REG_X20)==997
assert machine.reg_read(UC_ARM64_REG_PC)==0x11000
print("PASS: generated ARM64 code, register writes, forward branch, skipped store, return and preserved native context.")
