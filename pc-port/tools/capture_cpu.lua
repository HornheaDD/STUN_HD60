-- Records every data access of the main CPU (RAM + hardware) and its interrupts, as test vectors for the C game logic.
-- env: OUT  F0/F1 frames  LEV  AY  ATTRACT  (inputs as in capture_jobs.lua)
-- File: u32 regs[20] = D0-7 A0-7 SR PC VBR USP; RAM FF8000-FFFFFF (0x8000 bytes, big-endian);
--       then u32 pairs: (kind<<28 | word address), (mask<<16 | data)   kind 1 = read, 2 = write, 3 = interrupt vector fetch;
--       before each kind 3 pair: 16 x (4<<28 | n), value of D0-7 A0-7 at the interrupt
local OUT, F0, F1 = os.getenv("OUT"), tonumber(os.getenv("F0")), tonumber(os.getenv("F1"))
local LEV, AY, ATT = tonumber(os.getenv("LEV") or "-1"), tonumber(os.getenv("AY") or "128"), os.getenv("ATTRACT")
local mc = manager.machine; local P = mc.ioport.ports
local function F(p, n) return P[p].fields[n] end
local coin, coin2 = F(":mainpcb:jsa:JSAII", "Coin 1"), F(":mainpcb:IN0", "Coin 1")
local start, b1 = F(":mainpcb:a80000", "1 Player Start"), F(":mainpcb:a80000", "P1 Button 1")
local sx, sy
for _, p in pairs(P) do for n, f in pairs(p.fields) do if n == "AD Stick X" then sx = f elseif n == "AD Stick Y" then sy = f end end end
local cpu = mc.devices[":mainpcb:maincpu"]; local sp, S = cpu.spaces["program"], cpu.state
local out, buf, n, total, frame, on = io.open(OUT, "wb"), {}, 0, 0, 0, false
local pack, cat = string.pack, table.concat
local function put(a, v)
  n = n + 1; buf[n] = pack("<I4I4", a, v)
  if n == 65536 then out:write(cat(buf)); total = total + n; n = 0 end
end
local function begin()
  local t = {}
  for i = 0, 7 do t[#t + 1] = pack("<I4", S["D" .. i].value & 0xffffffff) end
  for i = 0, 7 do t[#t + 1] = pack("<I4", (S["A" .. i] or S["SP"]).value & 0xffffffff) end
  local vbr = S["VBR"] and S["VBR"].value or 0
  t[#t + 1] = pack("<I4I4I4I4", S["SR"].value, S["PC"].value, vbr, S["USP"].value)
  for a = 0xff8000, 0xfffffe, 2 do t[#t + 1] = pack(">I2", sp:read_u16(a)) end
  out:write(cat(t)); print(string.format("start PC %X SR %X VBR %X A7 %X", S["PC"].value, S["SR"].value, vbr, S["A7"] and S["A7"].value or S["SP"].value))
  local function r(o, d, m) put(0x10000000 | o, m << 16 | (d & 0xffff)) end

  local last = 0
  local function w(o, d, m) last = 0; put(0x20000000 | o, m << 16 | (d & 0xffff)) end
  T1 = sp:install_read_tap(0x600000, 0xffffff, "r", r)
  T2 = sp:install_write_tap(0x600000, 0xffffff, "w", w)
local live, regs = false, {}
  for i = 0, 15 do regs[i] = i < 8 and S["D" .. i] or S["A" .. (i - 8)] or S["SP"] end
  local function vec(o, d, m)
    local seq = last == o - 2; last = o
    if o & 0xff < 0x64 then return end
    if o & 3 == 0 then if seq or m ~= 0xffff then return end               -- ROM checksum reading through the table
      for i = 0, 15 do put(0x40000000 | i, regs[i].value & 0xffffffff) end; live = true
    elseif not live then return else live = false end
    put(0x30000000 | o, m << 16 | (d & 0xffff))
  end
  T3 = sp:install_read_tap(0x60, 0x7f, "v0", vec); T4 = sp:install_read_tap(0x20060, 0x2007f, "v1", vec)
  on = true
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
    T1:remove(); T2:remove(); T3:remove(); T4:remove()
    out:write(cat(buf, "", 1, n)); out:close(); print("accesses", total + n, "level", sp:read_u16(0xff9578)); SUB = nil; mc:exit()
  end
end)
