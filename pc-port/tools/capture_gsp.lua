-- Records every data access of the drawing processor (GSP), its interrupts and the main CPU's writes into its memory.
-- env: OUT  F0/F1 frames  LEV  AY  ATTRACT
-- File: u32 regs[33] = A0-14 SP B14-B0 ST PC; u16 io[32]; u16 ctl_lo[16]; u32 vram bytes; vram (u16 LE); then u32 pairs
--   (kind<<28 | bit address>>4), value.  kind 1 read, 2 write, 5 write by the main CPU, 4 register value before an interrupt; 15 = end, then final vram
local OUT, F0, F1 = os.getenv("OUT"), tonumber(os.getenv("F0")), tonumber(os.getenv("F1"))
local LEV, AY, ATT = tonumber(os.getenv("LEV") or "-1"), tonumber(os.getenv("AY") or "128"), os.getenv("ATTRACT")
local mc = manager.machine; local P = mc.ioport.ports
local function F(p, n) return P[p].fields[n] end
local coin, coin2 = F(":mainpcb:jsa:JSAII", "Coin 1"), F(":mainpcb:IN0", "Coin 1")
local start, b1 = F(":mainpcb:a80000", "1 Player Start"), F(":mainpcb:a80000", "P1 Button 1")
local sx, sy
for _, p in pairs(P) do for n, f in pairs(p.fields) do if n == "AD Stick X" then sx = f elseif n == "AD Stick Y" then sy = f end end end
local cpu = mc.devices[":mainpcb:maincpu"]; local sp, S = cpu.spaces["program"], cpu.state
local gdev = mc.devices[":mainpcb:gsp"]; local g, GS = gdev.spaces["program"], gdev.state
local vram, ctl = mc.memory.shares[":mainpcb:gsp_vram"], mc.memory.shares[":mainpcb:gsp_control_lo"]
local out, buf, n, total, frame, host = io.open(OUT, "wb"), {}, 0, 0, 0, false
local pack, cat = string.pack, table.concat
local function put(a, v)
  n = n + 1; buf[n] = pack("<I4I4", a, v)
  if n == 65536 then local k = n - 64; out:write(cat(buf, "", 1, k)); total = total + k; for i = 1, 64 do buf[i] = buf[k + i] end; n = 64 end
end
local R = {}
for i = 0, 14 do R[i] = GS["A" .. i]; R[30 - i] = GS["B" .. i] end; R[15] = GS["SP"]
local function dumpv() local t = {}; for i = 0, vram.size - 1, 2 do t[#t + 1] = pack("<I2", vram:read_u16(i)) end; out:write(cat(t)) end
local function begin()
  local t = {}
  for i = 0, 30 do t[#t + 1] = pack("<I4", R[i].value & 0xffffffff) end
  t[#t + 1] = pack("<I4I4", GS["ST"].value & 0xffffffff, GS["PC"].value & 0xffffffff)
  for i = 0, 31 do t[#t + 1] = pack("<I2", g:read_u16(0xc0000000 + i * 16) & 0xffff) end
  for i = 0, 15 do t[#t + 1] = pack("<I2", ctl:read_u16(i * 2)) end
  t[#t + 1] = pack("<I4", vram.size); out:write(cat(t)); dumpv()
  print(string.format("start PC %X ST %X", GS["PC"].value, GS["ST"].value))
  local function r(o, d, m) put(0x10000000 | (o >> 4), d & 0xffff) end
  local function w(o, d, m) if host then host = false; put(0x50000000 | (o >> 4), d & 0xffff) else put(0x20000000 | (o >> 4), d & 0xffff) end end
  local function vec(o, d, m)
    if o & 0x1f == 0 and o < 0xffffffe0 then
      local k = {}; for i = 0, 3 do k[i] = buf[n - i] end; n = n - 4
      for i = 0, 30 do put(0x40000000 | i, R[i].value & 0xffffffff) end
      for i = 3, 0, -1 do n = n + 1; buf[n] = k[i] end
    end
    r(o, d, m)
  end
  T = { g:install_read_tap(0xc0000000, 0xc00001ff, "r1", r), g:install_read_tap(0xf4000000, 0xf5800fff, "r2", r),
    g:install_read_tap(0xff800000, 0xfff3ffff, "r3", r), g:install_read_tap(0xfff5a000, 0xfffffbff, "r4", r), g:install_read_tap(0xfffffc00, 0xffffffff, "r5", vec),
    g:install_write_tap(0x02000000, 0xffffffff, "w", w),
    sp:install_write_tap(0xc0000c, 0xc0000f, "hw", function() host = true end), sp:install_read_tap(0xc0000c, 0xc0000f, "hr", function(o) n = n - 1 end) }
end
SUB = emu.add_machine_frame_notifier(function()
  frame = frame + 1; local t = frame
  if not ATT then
    local c = (t >= 600 and t < 620) or (t >= 640 and t < 660); coin:set_value(c and 1 or 0); coin2:set_value(c and 1 or 0)
    start:set_value(((t >= 700 and t < 720) or (t >= 900 and t < 920)) and 1 or 0)
    b1:set_value(t >= 1000 and ((t // 30) % 2) or 0)
    if sy then sy:set_value(t < 1000 and AY or 128) end
    if sx and t > 1100 then sx:set_value(128 + math.floor(60 * math.sin(t / 70))) end
    if LEV >= 0 and t >= 960 and t < 1100 then sp:write_u16(0xff9578, LEV) end
  end
  if t == F0 then begin() end
  if t == F1 then
    for _, t in ipairs(T) do t:remove() end
    put(0xf0000000, 0); out:write(cat(buf, "", 1, n)); dumpv(); out:close(); print("accesses", total + n, "level", sp:read_u16(0xff9578)); SUB = nil; mc:exit()
  end
end)
