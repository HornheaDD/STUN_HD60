-- saves screenshots every STEP frames up to F1 (same scripted player as the recordings); OUT = path prefix
local OUT, F1, STEP = os.getenv("OUT"), tonumber(os.getenv("F1")), tonumber(os.getenv("STEP") or "100")
local LEV, AY, ATT = tonumber(os.getenv("LEV") or "-1"), tonumber(os.getenv("AY") or "128"), os.getenv("ATTRACT")
local mc = manager.machine; local P = mc.ioport.ports
local function F(p, n) return P[p].fields[n] end
local coin, coin2 = F(":mainpcb:jsa:JSAII", "Coin 1"), F(":mainpcb:IN0", "Coin 1")
local start, b1 = F(":mainpcb:a80000", "1 Player Start"), F(":mainpcb:a80000", "P1 Button 1")
local sx, sy
for _, p in pairs(P) do for n, f in pairs(p.fields) do if n == "AD Stick X" then sx = f elseif n == "AD Stick Y" then sy = f end end end
local frame, scr = 0, mc.screens[":mainpcb:screen"]
SUB = emu.add_machine_frame_notifier(function()
  frame = frame + 1; local t = frame
  if not ATT then
    local c = (t >= 600 and t < 620) or (t >= 640 and t < 660); coin:set_value(c and 1 or 0); coin2:set_value(c and 1 or 0)
    start:set_value(((t >= 700 and t < 720) or (t >= 900 and t < 920)) and 1 or 0)
    b1:set_value(t >= 1000 and ((t // 30) % 2) or 0)
    if sy then sy:set_value(t < 1000 and AY or 128) end
    if sx and t > 1100 then sx:set_value(128 + math.floor(60 * math.sin(t / 70))) end
  end
  if t % STEP == 0 then
    local w, h, d = scr.width, scr.height, scr:pixels()
    local p, W, H = scr:pixels(); local f = io.open(string.format("%s%05d.raw", OUT, t), "wb"); f:write(string.pack("<I4I4", W or w, H or h), p); f:close()
  end
  if t >= F1 then SUB = nil; mc:exit() end
end)
