-- Records the sound board (6502) from power-on: its RAM writes, chip accesses and interrupts with cycle times, and the samples both chips and the speaker mix make.
-- env: OUT  F1 last frame  LEV  AY  ATTRACT  (inputs as in capture_jobs.lua)   AUDIO=0: no samples
-- File OUT: u32 pairs (kind<<24 | address<<8 | value), time in 1/916363520 s = 1/512 CPU cycle (wraps every 4.7 s)   kind 1 read, 2 write, 3 vector read, 4 = A,X,Y (address 0,1,2) at an interrupt
-- OUT.ym: i16 left,right at 55930 Hz   OUT.oki: float32 at the chip's own rate   OUT.mix: float32 at 48000 Hz
local OUT, F1 = os.getenv("OUT"), tonumber(os.getenv("F1"))
local LEV, AY, ATT = tonumber(os.getenv("LEV") or "-1"), tonumber(os.getenv("AY") or "128"), os.getenv("ATTRACT")
local mc = manager.machine; local P = mc.ioport.ports
local function F(p, n) return P[p].fields[n] end
local coin, coin2 = F(":mainpcb:jsa:JSAII", "Coin 1"), F(":mainpcb:IN0", "Coin 1")
local start, b1 = F(":mainpcb:a80000", "1 Player Start"), F(":mainpcb:a80000", "P1 Button 1")
local sx, sy
for _, p in pairs(P) do for n, f in pairs(p.fields) do if n == "AD Stick X" then sx = f elseif n == "AD Stick Y" then sy = f end end end
local main = mc.devices[":mainpcb:maincpu"].spaces["program"]
local cpu = mc.devices[":mainpcb:jsa:cpu"]; local sp, S = cpu.spaces["program"], cpu.state
local out, buf, n, total, frame = io.open(OUT, "wb"), {}, 0, 0, 0
local pack, cat = string.pack, table.concat
local A, X, Y = S["A"], S["X"], S["Y"]
local function put(a)
  n = n + 1; buf[n] = pack("<I4I4", a, mc.time:as_ticks(916363520) & 0xffffffff)
  if n == 65536 then out:write(cat(buf)); total = total + n; n = 0 end
end
T1 = sp:install_read_tap(0x2000, 0x2fff, "r", function(o, d, m) put(0x1000000 | o << 8 | d) end)
T2 = sp:install_write_tap(0x0000, 0x2fff, "w", function(o, d, m) put(0x2000000 | o << 8 | d) end)
T3 = sp:install_read_tap(0xfffa, 0xffff, "v", function(o, d, m)
  if o & 1 == 0 and o ~= 0xfffc then put(0x4000000 | A.value); put(0x4000100 | X.value); put(0x4000200 | Y.value) end
  put(0x3000000 | o << 8 | d) end)
local fs = {}
if os.getenv("AUDIO") ~= "0" then
  for t, k in pairs({ [":mainpcb:jsa:ym2151"] = "ym", [":mainpcb:jsa:oki1"] = "oki", [":mainpcb:mono"] = "mix" }) do
    for tag, s in pairs(mc.sounds) do if tag == t then s.hook = true; fs[t] = { io.open(OUT .. "." .. k, "wb"), k } end end end
  emu.register_sound_update(function(b)
    for t, f in pairs(fs) do local d = b[t]
      if d and d[1] then local r, c1, c2 = {}, d[1], d[2]
        if f[2] == "ym" then for i = 1, #c1 do r[i] = pack("<i2i2", math.floor(c1[i] * 32768 + 0.5), math.floor(c2[i] * 32768 + 0.5)) end
        elseif f[2] == "oki" then for i = 1, #c1 do r[i] = pack("<f", c1[i]) end
        else for i = 1, #c1 do r[i] = pack("<f", c1[i]) end end
        f[1]:write(cat(r)) end end end)
end
SUB = emu.add_machine_frame_notifier(function()
  frame = frame + 1; local t = frame
  if not ATT then
    local c = (t >= 600 and t < 620) or (t >= 640 and t < 660); coin:set_value(c and 1 or 0); coin2:set_value(c and 1 or 0)
    start:set_value(((t >= 700 and t < 720) or (t >= 900 and t < 920)) and 1 or 0)
    b1:set_value(t >= 1000 and ((t // 30) % 2) or 0)
    if sy then sy:set_value(t < 1000 and AY or 128) end
    if sx and t > 1100 then sx:set_value(128 + math.floor(60 * math.sin(t / 70))) end
    if LEV >= 0 and t >= 960 and t < 1100 then main:write_u16(0xff9578, LEV) end
  end
  if t == F1 then
    T1:remove(); T2:remove(); T3:remove()
    out:write(cat(buf, "", 1, n)); out:close(); for _, f in pairs(fs) do f[1]:close() end
    print("accesses", total + n, "level", main:read_u16(0xff9578)); SUB = nil; mc:exit()
  end
end)
