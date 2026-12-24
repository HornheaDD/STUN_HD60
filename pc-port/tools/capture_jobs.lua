-- Records real 3D (ADSP) jobs from the running arcade game, as test vectors for the C port.
-- env: OUT=file  F0/F1=first/last frame  LEV=force level (-1 = no)  AY=course select stick (255 = Advanced)  ATTRACT=1
-- File = records: tag u32, then: 1 START  DM[0..1FFF] u16, PM[1000..1FFF] u32
--   2 EVENTS n u32, n x u32 (register<<16 | value) = writes to 2001..2007    3 RESUME DM[] u16    4 END DM[] u16, PM[] u32
local OUT, F0, F1 = os.getenv("OUT"), tonumber(os.getenv("F0") or "900"), tonumber(os.getenv("F1") or "2700")
local LEV, AY, ATT = tonumber(os.getenv("LEV") or "-1"), tonumber(os.getenv("AY") or "128"), os.getenv("ATTRACT")
local P, mc = manager.machine.ioport.ports, manager.machine
local function F(p, n) return P[p].fields[n] end
local coin, coin2 = F(":mainpcb:jsa:JSAII", "Coin 1"), F(":mainpcb:IN0", "Coin 1")
local start, b1 = F(":mainpcb:a80000", "1 Player Start"), F(":mainpcb:a80000", "P1 Button 1")
local sx, sy
for _, p in pairs(P) do for n, f in pairs(p.fields) do
  if n == "AD Stick X" then sx = f elseif n == "AD Stick Y" then sy = f end end end
local ad = mc.devices[":mainpcb:adsp"].spaces["data"]
local m68 = mc.devices[":mainpcb:maincpu"].spaces["program"]
local dm, pm = mc.memory.shares[":mainpcb:adsp_data"], mc.memory.shares[":mainpcb:adsp_pgm_memory"]
local out, frame, jobs = io.open(OUT, "wb"), 0, 0
local state, ev = 0, {}            -- 0 idle, 1 running, 2 waiting for the 68010 to send more objects
local function dump_dm(p0)
  local t = {}
  for i = 0, 8191 do t[i + 1] = string.pack("<I2", dm:read_u16(i * 2)) end
  if p0 then t[p0[1] + 1] = string.pack("<I2", p0[2]) end
  out:write(table.concat(t))
end
local function dump_pm()
  local t = {}
  for i = 4096, 8191 do t[#t + 1] = string.pack("<I4", pm:read_u32(i * 4)) end
  out:write(table.concat(t))
end
local function flush()
  out:write(string.pack("<I4I4", 2, #ev), table.concat(ev)); ev = {}
end
T1 = ad:install_write_tap(0x1fff, 0x1fff, "start", function(o, d, m)
  if frame < F0 or frame > F1 or state ~= 0 or d ~= 0xffff then return end
  out:write(string.pack("<I4", 1)); dump_dm(); dump_pm(); state, ev = 1, {}
end)
T2 = ad:install_write_tap(0x2001, 0x2007, "regs", function(o, d, m)
  if state ~= 1 then return end
  ev[#ev + 1] = string.pack("<I4", (o << 16) | (d & 0xffff))
  if o == 0x2006 then
    flush()
    if dm:read_u16(0x1fe3 * 2) ~= 0 then state = 2 else out:write(string.pack("<I4", 4)); dump_dm(); dump_pm(); state = 0; jobs = jobs + 1 end
  end
end)
T3 = ad:install_read_tap(0x1fe3, 0x1fe3, "resume", function(o, d, m)
  if state == 2 and (d & 0xffff) == 0 then out:write(string.pack("<I4", 3)); dump_dm(); state = 1 end
end)
SUB = emu.add_machine_frame_notifier(function()
  frame = frame + 1; local t = frame
  if not ATT then
    local c = (t >= 600 and t < 620) or (t >= 640 and t < 660); coin:set_value(c and 1 or 0); coin2:set_value(c and 1 or 0)
    start:set_value(((t >= 700 and t < 720) or (t >= 900 and t < 920)) and 1 or 0)
    b1:set_value(t >= 1000 and ((t // 30) % 2) or 0)
    if os.getenv("NOSTEER") then elseif sy and t < 1000 then sy:set_value(AY) elseif sy then sy:set_value(128) end
    if sx and t > 1100 and not os.getenv("NOSTEER") then sx:set_value(128 + math.floor(60 * math.sin(t / 70))) end
    if LEV >= 0 and t >= 960 and t < 1100 then m68:write_u16(0xff9578, LEV) end
  end
  if t >= F1 and state == 0 or t > F1 + 60 then
    print("jobs", jobs, "level", m68:read_u16(0xff9578)); out:close(); state = 9; SUB = nil; mc:exit()
  end
end)
