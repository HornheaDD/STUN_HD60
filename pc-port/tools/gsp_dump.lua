-- dumps GSP RAM (512 KB, little-endian words) at frame F, plus a disassembly of its program area
local F, OUT = tonumber(os.getenv("F0")), os.getenv("OUT")
local mc = manager.machine; local n = 0
SUB = emu.add_machine_frame_notifier(function()
  n = n + 1; if n ~= F then return end
  local s = mc.memory.shares[":mainpcb:gsp_vram"]; local t = {}
  for i = 0, s.size - 1, 2 do t[#t + 1] = string.pack("<I2", s:read_u16(i)) end
  local f = io.open(OUT, "wb"); f:write(table.concat(t)); f:close()
  if mc.debugger then mc.debugger:command(string.format("dasm %s.asm,FFF40000,%X,1,:mainpcb:gsp", OUT, 0x32000)) end
  local g = mc.devices[":mainpcb:gsp"]; print("start PC", string.format("%X", g.state["PC"].value)); SUB = nil; mc:exit()
end)
