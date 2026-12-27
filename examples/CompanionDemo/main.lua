-- Companion Demo (Lua): Tomorrow stays next to Sam, looks around and reacts. It shows characters, who is around, enemies, hits, sounds and messages.
--   L1 + D-pad down,  or Left Ctrl + J: she comes, or leaves.
--   L1 + D-pad right, or Left Ctrl + U: her next gesture. After the last one she hides for 2 seconds.
--   L1 + Create,      or Left Ctrl + H: a click, and writes in Chiral.log what is around, the weather, the orders and the cargo.
-- She is only a body: she walks and runs, but she does not fight and she is never saved. The first time, the game can stop for some seconds.
-- SPDX-License-Identifier: MIT

local MODEL = chiral.config_get("model", "tomorrow")   -- or "tomorrow_hooded"
local NEAR = 2.2                                       -- how close she wants to be, in meters

local her, was                                         -- the number of the character, or nil; and how it was last time
local wanted, gesture, again = false, 0, 0

local function click(...) return chiral.sound_play("sd_sfx_hud_handcuff_menu_unselectable", ...) end

local function come()
  local sam = chiral.entity(0)                         -- 0 = Sam
  if not sam then return end
  local x, y = sam.x + 2 * math.cos(sam.yaw), sam.y + 2 * math.sin(sam.yaw)
  local z, why = chiral.ground(x, y, sam.z) or sam.z     -- on the ground, or at Sam's height
  her, why = chiral.actor(MODEL, x, y, z, sam.yaw + math.pi)
  if her then chiral.log("she was asked for") else chiral.notify("She cannot come now: " .. why) end
  again = chiral.time() + 5
end

local function leave()
  if her then chiral.cancel(her) end
  chiral.text(1)                                       -- without a text, it goes away
  her, was = nil, nil
end

local function toggle()
  wanted = not wanted
  if not wanted then leave(); chiral.notify("She left."); return end
  chiral.notify("She is coming. The first time, the game can stop for some seconds.", 4)
  again = chiral.time() + 0.5                          -- follow() brings her: half a second later, so that the notice is seen first
end

local function next_gesture()
  local s = her and chiral.actor_state(her)
  if not s or s.state ~= "ready" then return end
  gesture = gesture + 1
  if gesture < s.animations then
    chiral.actor_play(her, gesture, false)
    chiral.log("gesture " .. gesture .. " of " .. s.animations - 1)
  else
    gesture = 0
    local me = her
    chiral.actor_play(her, 0, true)
    chiral.log("hidden: " .. tostring(chiral.actor_show(her, false)))
    chiral.timer(2000, 0, function() if her == me then chiral.log("shown: " .. tostring(chiral.actor_show(her, true))) end end)
  end
end

-- She follows Sam. Chiral makes her walk or run, keeps her on the ground and stops her at walls: here we only say where.
local function follow()
  if not wanted then return end
  local s = her and chiral.actor_state(her)
  if s and s.state ~= was then
    was = s.state
    chiral.log("she is " .. was .. (s.reason and " (" .. s.reason .. ")" or ""))
    if was == "ready" then
      click(s.x, s.y, s.z + 1.5)
      chiral.send(nil, "companion-demo.arrived", s.x, s.y, s.z)
      chiral.text(1, "Tomorrow", { actor = her, color = 0xF5B700, max_distance = 25 })         -- her name, over her head
    end
  end
  if s and s.state == "removed" then leave(); again = chiral.time() + 3; return end          -- a cutscene, a loading screen, the ship...
  if not her then if chiral.time() > again and chiral.state("playing") then come() end; return end
  if not s then leave(); return end
  if s.state ~= "ready" or not chiral.state("playing") then return end
  local sx, sy, sz = chiral.sam_position()
  if not sx then return end
  local dx, dy = sx - s.x, sy - s.y
  local far = math.sqrt(dx * dx + dy * dy)
  if far < 0.1 then return end
  local look_at_him = math.atan(dy, dx)
  if far > NEAR + 0.8 or (s.walk == "walking" and far > NEAR) then
    chiral.actor_walk_to(her, sx - dx / far * NEAR, sy - dy / far * NEAR, sz, look_at_him)    -- too far or no way through: she appears there
  elseif s.walk ~= "walking" and s.animation == 0 and math.cos(look_at_him - s.yaw) < 0.7 then
    chiral.actor_walk_to(her, s.x, s.y, s.z, look_at_him)                                     -- she is there already: she only turns
  end
end
chiral.timer(200, 200, follow)
chiral.on("actor", function(number, what, why) if what ~= "arrived" then chiral.log("character " .. number .. ": " .. what .. (why and ", " .. why or "")) end end)

-- What happens around. Everything goes to Chiral.log.
local function name(e) return e.kind .. " " .. (e.faction ~= "" and e.faction or "?") .. "/" .. e.team end
chiral.on("entity", function(what, e) chiral.log(what .. ": " .. name(e) .. string.format(", %.0f m, health %s", e.distance or 0, e.health and string.format("%.0f/%.0f", e.health, e.health_max) or e.asleep and "asleep" or "?")) end)
chiral.on("health", function(what, e, before) if what ~= "healed" then chiral.log(string.format("%s: %s, %.0f -> %.0f", what, name(e), before or -1, e.health or -1)) end end)
chiral.on("order", function(o, before) if o.display then chiral.log("order " .. o.number .. ": " .. tostring(before) .. " -> " .. o.state) end end)
chiral.on("save", function(what) chiral.log("save: " .. what) end)
chiral.on("hit", function(e, hit)
  chiral.log(name(e) .. " was hit by " .. (hit.by_sam and "Sam" or hit.attacker and hit.attacker_kind or "?") .. string.format(", lost %.0f", hit.health_before and e.health and hit.health_before - e.health or 0))
  if hit.on_sam then click() end
end)

local alert, unread = {}, {}                           -- how alert each enemy was; the ones that could not be read, said once
chiral.timer(1000, 1000, function()
  local seen = {}
  for _, e in ipairs(chiral.entities(80) or {}) do
    local mind = chiral.enemy(e.id)                    -- nil if it has no AI that Chiral can read
    if e.team == "enemy" and not (mind and mind.alert) and not unread[e.id] then
      unread[e.id] = true
      chiral.log(name(e) .. ": " .. (mind and "alert not known" .. (mind.at_sam and ", aims at Sam" or "") or e.asleep and "asleep" or "no AI that Chiral can read"))
    end
    if mind and mind.alert then
      seen[e.id] = mind.alert
      if alert[e.id] ~= mind.alert then
        chiral.log(name(e) .. " is now " .. mind.alert .. (mind.at_sam and ", and aims at Sam" or ""))
        if mind.alert == "combat" and her then chiral.actor_play(her, 1, false) end
      end
    end
  end
  alert = seen
end)

local function look()
  click()
  local can = { weather = chiral.world(), orders = chiral.orders(), cargo = chiral.cargo(), entities = chiral.entities(300) }
  for _, f in ipairs{ "weather", "orders", "cargo", "entities" } do if not can[f] then chiral.log(f .. ": not available now") end end
  local w = chiral.world() or {}
  chiral.log(string.format("weather %s, rain %.2f, aurora %s, sandstorm %s, day %s, hour %.2f", w.weather or "?", w.rain or 0, tostring(w.aurora), tostring(w.sandstorm), tostring(w.day), w.hour or -1))
  local inner = 0                                      -- the game keeps hundreds of orders of its own as active: the player only sees the ones with `display`
  for _, o in ipairs(chiral.orders() or {}) do if o.display then chiral.log("active order " .. o.number .. ", shown as " .. o.display) else inner = inner + 1 end end
  chiral.log(inner .. " active orders that the player does not see")
  local kg, towed, list = 0, 0, chiral.cargo() or {}
  for i, c in ipairs(list) do
    if c.towed then towed = towed + c.weight else kg = kg + c.weight end
    if i <= 25 then chiral.log(string.format("cargo: %.1f kg, %s, container %s, contents %s, order %s", c.weight, c.where, tostring(c.container), tostring(c.contents), tostring(c.order))) end
  end
  chiral.log(string.format("%d pieces go with Sam: %.1f kg on him, %.1f kg on his floating carrier", #list, kg, towed))
  local around, n = chiral.entities(300)
  for i = 1, math.min(20, #(around or {})) do chiral.log(name(around[i]) .. string.format(", %.0f m", around[i].distance)) end
  chiral.log((n or 0) .. " around")
  local sam, cam = chiral.sam_info() or {}, chiral.camera()
  local sx, sy = chiral.sam_position()
  chiral.log(string.format("threat %s, load %s of %s, battery %s of %s, camera %s", tostring(w.threat), tostring(sam.weight), tostring(sam.max_weight), tostring(sam.battery), tostring(sam.max_battery), cam and sx and string.format("%.1f m from him, %.0f degrees", math.sqrt((cam.x - sx) ^ 2 + (cam.y - sy) ^ 2), math.deg(cam.fov_y)) or "?"))
  chiral.notify(string.format("%s. %d around. Sam carries %.1f kg%s. More in Chiral.log.", w.weather or "?", n or 0, kg, towed > 0 and string.format(", and %.1f on his carrier", towed) or ""), 5)
end

chiral.bind("companion", "pad L1+DpadDown, key LeftCtrl+J", toggle, "playing", "DpadDown")
chiral.bind("gesture", "pad L1+DpadRight, key LeftCtrl+U", next_gesture, "playing", "DpadRight")
chiral.bind("look", "pad L1+Create, key LeftCtrl+H", look, "playing", "Create")   -- the last one: the game does not see that button

-- Other mods can ask too: chiral.send("CompanionDemo", "companion-demo.toggle", "")
chiral.on_message("companion-demo.toggle", toggle)
chiral.on_message("companion-demo.gesture", next_gesture)
chiral.on_message("companion-demo.look", look)
chiral.on("unload", leave)
